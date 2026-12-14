// Module wrapper around the OS's processes: runs a program and takes its output. No shell, no window, and nothing of
// the program reaches the app's terminal. OS APIs only in this file.
module;

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <crt_externs.h>
#endif
#endif

export module wrap.process;

import std;

export namespace wrap {

/// Environment variables: name and value, in UTF-8 (elsewhere than on Windows the bytes there are).
using Environment = std::vector<std::pair<std::string, std::string>>;

/// This process's.
[[nodiscard]] Environment environment();

/// The program `name` in `environment`'s PATH, or nullopt. Never one in the current folder, where Windows would look
/// first, nor in a relative folder of PATH: whoever made the folder the app is started in would choose what runs.
[[nodiscard]] std::optional<std::filesystem::path> findProgram(std::string_view name, const Environment& environment);

struct Program {
    std::filesystem::path file;
    std::vector<std::string> arguments; ///< UTF-8, without the program's name
    std::filesystem::path folder;       ///< where it runs
    Environment environment;            ///< all of it
    /// Gets the output as it comes; false: that is enough, the program is killed. Without one it goes to Output::out.
    std::function<bool(std::string_view)> read;
    /// Gets the error output as it comes, besides Output::err. Maybe on another thread than `read`, never after run().
    std::function<void(std::string_view)> readError;
};

struct Output {
    int exitCode = 0;     ///< 128 + the signal's number when one ended it
    std::string out;      ///< empty with Program::read
    std::string err;      ///< its first 64 KB
    bool enough = false;  ///< killed because Program::read had enough
    bool stopped = false; ///< killed by the stop token
};

/// Runs `program`, without input, and waits for it. Once `stop` is requested it is killed, with the programs it
/// started, and waited for. Throws std::runtime_error when it can't be started, and whatever Program::read throws.
Output run(const Program& program, const std::stop_token& stop);

/// Runs `program` with `input`, and waits for it alone, not for what it started. Nothing ends it early: it goes on when
/// this process ends. Output::out has both of its outputs in order, unless `apart` sends the errors to Output::err.
Output runToEnd(const Program& program, std::string_view input, bool apart = false);

} // namespace wrap

module :private;

namespace wrap {

namespace {

constexpr std::size_t maxError = 64 * 1024;
constexpr std::size_t pipeChunk = 64 * 1024;

void appendError(std::string& err, std::string_view bytes) {
    err += bytes.substr(0, maxError - std::min(maxError, err.size()));
}

/// Gives `bytes` to who wants them; false: enough.
bool take(const Program& program, Output& output, std::string_view bytes) {
    if (program.read) return program.read(bytes);
    output.out += bytes;
    return true;
}

void checkArguments(const Program& program) {
    for (const std::string& argument : program.arguments)
        if (argument.contains('\0')) throw std::runtime_error{"A name with a zero byte can't be given to a program"};
}

bool isFile(const std::filesystem::path& path) {
    std::error_code ec;
    return std::filesystem::is_regular_file(path, ec);
}

#if defined(_WIN32)

std::wstring wide(std::string_view text) {
    if (text.empty()) return {};
    const int size = static_cast<int>(text.size());
    std::wstring out(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), size, out.data(), static_cast<int>(out.size()));
    return out;
}

std::string narrow(std::wstring_view text) {
    if (text.empty()) return {};
    const int size = static_cast<int>(text.size());
    std::string out(
        static_cast<std::size_t>(WideCharToMultiByte(CP_UTF8, 0, text.data(), size, nullptr, 0, nullptr, nullptr)),
        '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), size, out.data(), static_cast<int>(out.size()), nullptr, nullptr);
    return out;
}

struct CloseHandleOnce {
    using pointer = HANDLE;
    void operator()(HANDLE handle) const { CloseHandle(handle); }
};
using Handle = std::unique_ptr<HANDLE, CloseHandleOnce>;

[[noreturn]] void fail(std::string_view what) {
    throw std::runtime_error{std::format("{} (Windows error {})", what, GetLastError())};
}

/// Adds `argument` to a command line so that the C runtime's parser gives it back: quoted, with the backslashes before
/// a quote doubled.
void quote(std::wstring& line, std::wstring_view argument) {
    if (!line.empty()) line += L' ';
    if (!argument.empty() && argument.find_first_of(L" \t\n\v\"") == std::wstring_view::npos) {
        line += argument;
        return;
    }
    line += L'"';
    std::size_t backslashes = 0;
    for (const wchar_t c : argument) {
        if (c == L'"') line.append(backslashes + 1, L'\\');
        backslashes = c == L'\\' ? backslashes + 1 : 0;
        line += c;
    }
    line.append(backslashes, L'\\');
    line += L'"';
}

std::wstring upper(std::wstring text) {
    for (wchar_t& c : text)
        if (c >= L'a' && c <= L'z') c = static_cast<wchar_t>(c - L'a' + L'A');
    return text;
}

/// CreateProcessW's form: `name=value` each ended by a zero, sorted by name, and one more zero.
std::wstring environmentBlock(const Environment& environment) {
    std::vector<std::pair<std::wstring, std::wstring>> variables;
    for (const auto& [name, value] : environment)
        variables.emplace_back(upper(wide(name)), wide(name + "=" + value));
    std::ranges::stable_sort(variables, {}, &std::pair<std::wstring, std::wstring>::first);
    std::wstring block;
    for (const auto& [name, variable] : variables) {
        block += variable;
        block += L'\0';
    }
    block += L'\0';
    return block;
}

/// An empty file for a program's input or output, gone once nobody has it open.
Handle temporaryFile() {
    std::array<wchar_t, MAX_PATH + 1> folder{}, name{};
    if (GetTempPathW(static_cast<DWORD>(folder.size()), folder.data()) == 0 ||
        GetTempFileNameW(folder.data(), L"git", 0, name.data()) == 0)
        fail("Can't make a temporary file");
    SECURITY_ATTRIBUTES inherited{
        .nLength = sizeof(SECURITY_ATTRIBUTES), .lpSecurityDescriptor = nullptr, .bInheritHandle = TRUE};
    HANDLE file = CreateFileW(name.data(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE,
                              &inherited, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE) fail("Can't make a temporary file");
    return Handle{file};
}

void rewind(HANDLE file) { SetFilePointerEx(file, {}, nullptr, FILE_BEGIN); }

/// A pipe whose writing end the program inherits.
struct Pipe {
    Handle read, write;
    Pipe() {
        SECURITY_ATTRIBUTES inherited{
            .nLength = sizeof(SECURITY_ATTRIBUTES), .lpSecurityDescriptor = nullptr, .bInheritHandle = TRUE};
        HANDLE ends[2]{};
        if (!CreatePipe(&ends[0], &ends[1], &inherited, 0)) fail("Can't make a pipe");
        read.reset(ends[0]);
        write.reset(ends[1]);
        SetHandleInformation(read.get(), HANDLE_FLAG_INHERIT, 0);
    }
};

/// Calls `take` with what comes out of `pipe` until it ends or `take` returns false.
void readAll(HANDLE pipe, const std::function<bool(std::string_view)>& take) {
    std::vector<char> buffer(pipeChunk);
    DWORD count = 0;
    while (ReadFile(pipe, buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr))
        if (!take({buffer.data(), count})) return;
}

/// What a new process gets besides its command line. Keeps pointers to the handles it is given.
class Attributes {
public:
    explicit Attributes(DWORD count) {
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, count, 0, &size);
        m_bytes.resize(size);
        if (!InitializeProcThreadAttributeList(list(), count, 0, &size)) fail("Can't start a program");
    }
    ~Attributes() { DeleteProcThreadAttributeList(list()); }
    Attributes(const Attributes&) = delete;
    Attributes& operator=(const Attributes&) = delete;

    void set(DWORD_PTR attribute, std::span<HANDLE> handles) {
        if (!UpdateProcThreadAttribute(list(), 0, attribute, handles.data(), handles.size_bytes(), nullptr, nullptr))
            fail("Can't start a program");
    }
    /// The handles of the new process: its input, its output and its error output.
    void setStandard(std::array<HANDLE, 3>& handles) {
        // Only these, once each: several programs start at once.
        const std::size_t count = handles[1] == handles[2] ? 2 : 3;
        set(PROC_THREAD_ATTRIBUTE_HANDLE_LIST, std::span{handles}.first(count));
        m_standard = handles;
    }
    [[nodiscard]] const std::array<HANDLE, 3>& standard() const { return m_standard; }
    LPPROC_THREAD_ATTRIBUTE_LIST list() {
        return static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(static_cast<void*>(m_bytes.data()));
    }

private:
    std::vector<std::byte> m_bytes;
    std::array<HANDLE, 3> m_standard{};
};

/// Starts `program`.
Handle start(const Program& program, Attributes& attributes) {
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof startup;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = attributes.standard()[0];
    startup.StartupInfo.hStdOutput = attributes.standard()[1];
    startup.StartupInfo.hStdError = attributes.standard()[2];
    startup.lpAttributeList = attributes.list();

    std::wstring line;
    quote(line, program.file.native());
    for (const std::string& argument : program.arguments)
        quote(line, wide(argument));
    std::wstring block = environmentBlock(program.environment);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(program.file.c_str(), line.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT, block.data(),
                        program.folder.empty() ? nullptr : program.folder.c_str(), &startup.StartupInfo, &info))
        fail("Can't start " + narrow(program.file.filename().native()));
    CloseHandle(info.hThread);
    return Handle{info.hProcess};
}

int exitCode(HANDLE process) {
    WaitForSingleObject(process, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(process, &code);
    return static_cast<int>(code);
}

#else

/// A file descriptor, closed once.
class Descriptor {
public:
    Descriptor() = default;
    ~Descriptor() { reset(); }
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    void reset(int fd = -1) {
        if (m_fd >= 0) ::close(m_fd);
        m_fd = fd;
    }
    [[nodiscard]] int get() const { return m_fd; }

private:
    int m_fd = -1;
};

[[noreturn]] void fail(std::string_view what, int error) {
    throw std::runtime_error{std::format("{}: {}", what, std::generic_category().message(error))};
}

/// Both ends are closed in the programs started: one gets copies, as its output.
struct Pipe {
    Descriptor read, write;
    Pipe() {
        int ends[2]{};
#if defined(__APPLE__) // no pipe2(): POSIX_SPAWN_CLOEXEC_DEFAULT closes what another thread starts in between
        if (::pipe(ends) != 0) fail("Can't make a pipe", errno);
        ::fcntl(ends[0], F_SETFD, FD_CLOEXEC);
        ::fcntl(ends[1], F_SETFD, FD_CLOEXEC);
#else
        if (::pipe2(ends, O_CLOEXEC) != 0) fail("Can't make a pipe", errno);
#endif
        read.reset(ends[0]);
        write.reset(ends[1]);
    }
};

/// How a program starts: in a folder, in a session of its own (so it can't reach the app's terminal, and is killed with
/// what it started), and with the signals as a program expects them.
struct SpawnSetup {
    posix_spawn_file_actions_t actions{};
    posix_spawnattr_t attributes{};
    explicit SpawnSetup(const std::filesystem::path& folder) {
        posix_spawn_file_actions_init(&actions);
        posix_spawnattr_init(&attributes);
        if (!folder.empty())
            if (const int error = posix_spawn_file_actions_addchdir_np(&actions, folder.c_str()); error != 0)
                fail("Can't start a program", error);
        sigset_t none{}, broken{};
        sigemptyset(&none);
        sigemptyset(&broken);
        sigaddset(&broken, SIGPIPE);
        posix_spawnattr_setsigmask(&attributes, &none);
        posix_spawnattr_setsigdefault(&attributes, &broken);
        int flags = POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
#if defined(__APPLE__)
        flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#endif
        posix_spawnattr_setflags(&attributes, static_cast<short>(flags));
    }
    ~SpawnSetup() {
        posix_spawn_file_actions_destroy(&actions);
        posix_spawnattr_destroy(&attributes);
    }
    SpawnSetup(const SpawnSetup&) = delete;
    SpawnSetup& operator=(const SpawnSetup&) = delete;

    void use(int fd, int as) { posix_spawn_file_actions_adddup2(&actions, fd, as); }
};

/// A started program, waited for on every way out.
class Child {
public:
    explicit Child(pid_t pid) : m_pid{pid} {}
    ~Child() {
        if (m_pid <= 0) return;
        kill();
        wait();
    }
    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;

    /// It and what it started (a session of their own). Only before wait(): its id is another's afterwards.
    void kill() const { ::kill(-m_pid, SIGKILL); }
    /// Until it has ended, keeping its id.
    void waitForEnd() const {
        siginfo_t info{};
        while (::waitid(P_PID, static_cast<id_t>(m_pid), &info, WEXITED | WNOWAIT) != 0 && errno == EINTR) {}
    }
    int wait() {
        int status = 0;
        while (::waitpid(m_pid, &status, 0) < 0 && errno == EINTR) {}
        m_pid = 0;
        return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
    }

private:
    pid_t m_pid;
};

std::vector<char*> pointers(std::vector<std::string>& strings) {
    std::vector<char*> out;
    for (std::string& s : strings)
        out.push_back(s.data());
    out.push_back(nullptr);
    return out;
}

pid_t start(const Program& program, const SpawnSetup& setup) {
    std::vector<std::string> arguments{program.file.native()};
    arguments.insert(arguments.end(), program.arguments.begin(), program.arguments.end());
    std::vector<std::string> variables;
    for (const auto& [name, value] : program.environment)
        variables.push_back(name + "=" + value);
    pid_t pid = 0;
    if (const int error = ::posix_spawn(&pid, program.file.c_str(), &setup.actions, &setup.attributes,
                                        pointers(arguments).data(), pointers(variables).data());
        error != 0)
        fail("Can't start " + program.file.filename().native(), error);
    return pid;
}

/// A file for a program's input or output, gone once nobody has it open.
using File = std::unique_ptr<std::FILE, decltype([](std::FILE* file) { std::fclose(file); })>;

File temporaryFile(std::string_view text = {}) {
    File file{std::tmpfile()};
    if (!file || std::fwrite(text.data(), 1, text.size(), file.get()) != text.size() || std::fflush(file.get()) != 0)
        fail("Can't make a temporary file", errno);
    std::rewind(file.get());
    ::fcntl(::fileno(file.get()), F_SETFD, FD_CLOEXEC);
    return file;
}

#endif

} // namespace

#if defined(_WIN32)

Environment environment() {
    Environment out;
    wchar_t* const block = GetEnvironmentStringsW();
    if (!block) return out;
    for (const wchar_t* at = block; *at != L'\0';) {
        const std::wstring_view variable{at};
        // From the second character: `=C:=C:\folder` is a variable named `=C:`.
        if (const std::size_t equals = variable.find(L'=', 1); equals != std::wstring_view::npos)
            out.emplace_back(narrow(variable.substr(0, equals)), narrow(variable.substr(equals + 1)));
        at += variable.size() + 1;
    }
    FreeEnvironmentStringsW(block);
    return out;
}

std::optional<std::filesystem::path> findProgram(std::string_view name, const Environment& environment) {
    const auto path =
        std::ranges::find(environment, L"PATH", [](const auto& variable) { return upper(wide(variable.first)); });
    if (path == environment.end()) return std::nullopt;
    for (const auto part : std::views::split(path->second, ';')) {
        std::string folder{std::string_view{part}};
        std::erase(folder, '"');
        const std::filesystem::path file = std::filesystem::path{wide(folder)} / wide(std::string{name} + ".exe");
        if (file.is_absolute() && isFile(file)) return file;
    }
    return std::nullopt;
}

Output run(const Program& program, const std::stop_token& stop) {
    checkArguments(program);
    Output output;
    if (stop.stop_requested()) {
        output.stopped = true;
        return output;
    }

    // A job, so that killing it ends what the program started too: Git for Windows' git.exe starts the real one.
    const Handle job{CreateJobObjectW(nullptr, nullptr)};
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof limits))
        fail("Can't start a program");

    Pipe out, err;
    SECURITY_ATTRIBUTES inherited{
        .nLength = sizeof(SECURITY_ATTRIBUTES), .lpSecurityDescriptor = nullptr, .bInheritHandle = TRUE};
    HANDLE nul =
        CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherited, OPEN_EXISTING, 0, nullptr);
    if (nul == INVALID_HANDLE_VALUE) fail("Can't open NUL");
    Handle in{nul};

    std::array<HANDLE, 3> handles{in.get(), out.write.get(), err.write.get()};
    std::array<HANDLE, 1> jobs{job.get()};
    Attributes attributes{2};
    attributes.setStandard(handles);
    attributes.set(PROC_THREAD_ATTRIBUTE_JOB_LIST, jobs);
    const Handle process = start(program, attributes);
    // Ours closed, or the pipes would never end.
    in.reset();
    out.write.reset();
    err.write.reset();

    const auto kill = [&] { TerminateJobObject(job.get(), 1); };
    const std::stop_callback onStop{stop, kill};
    {
        // Both read at once: a program that fills the one nobody reads would wait forever.
        const std::jthread errors{[&] {
            readAll(err.read.get(), [&](std::string_view bytes) {
                appendError(output.err, bytes);
                if (program.readError) program.readError(bytes);
                return true;
            });
        }};
        try {
            readAll(out.read.get(), [&](std::string_view bytes) {
                output.enough = !take(program, output, bytes);
                return !output.enough;
            });
        } catch (...) {
            kill(); // before `errors` is joined
            throw;
        }
        if (output.enough) kill();
    }
    output.exitCode = exitCode(process.get());
    output.stopped = stop.stop_requested();
    if (!output.enough && !output.stopped) {
        // What it left running on purpose stays, as git's credential cache.
        limits.BasicLimitInformation.LimitFlags = 0;
        SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof limits);
    }
    return output;
}

Output runToEnd(const Program& program, std::string_view input, bool apart) {
    checkArguments(program);
    const Handle in = temporaryFile(), out = temporaryFile(), err = apart ? temporaryFile() : Handle{};
    DWORD count = 0;
    if (!WriteFile(in.get(), input.data(), static_cast<DWORD>(input.size()), &count, nullptr))
        fail("Can't write a temporary file");
    rewind(in.get());
    std::array<HANDLE, 3> handles{in.get(), out.get(), apart ? err.get() : out.get()};
    Attributes attributes{1};
    attributes.setStandard(handles);
    const Handle process = start(program, attributes);

    Output output;
    output.exitCode = exitCode(process.get());
    const auto read = [](const Handle& file, std::string& text) {
        rewind(file.get());
        readAll(file.get(), [&](std::string_view bytes) {
            text += bytes;
            return !bytes.empty();
        });
    };
    read(out, output.out);
    if (apart) read(err, output.err);
    return output;
}

#else

Environment environment() {
    Environment out;
#if defined(__APPLE__)
    char** variables = *_NSGetEnviron();
#else
    char** variables = ::environ;
#endif
    for (; variables && *variables; ++variables) {
        const std::string_view variable{*variables};
        if (const std::size_t equals = variable.find('='); equals != std::string_view::npos)
            out.emplace_back(variable.substr(0, equals), variable.substr(equals + 1));
    }
    return out;
}

std::optional<std::filesystem::path> findProgram(std::string_view name, const Environment& environment) {
    const auto path = std::ranges::find(environment, "PATH", &std::pair<std::string, std::string>::first);
    if (path == environment.end()) return std::nullopt;
    for (const auto part : std::views::split(path->second, ':')) {
        const std::filesystem::path file = std::filesystem::path{std::string_view{part}} / name;
        if (file.is_absolute() && isFile(file) && ::access(file.c_str(), X_OK) == 0) return file;
    }
    return std::nullopt;
}

Output run(const Program& program, const std::stop_token& stop) {
    checkArguments(program);
    Output output;
    if (stop.stop_requested()) {
        output.stopped = true;
        return output;
    }

    Pipe out, err;
    SpawnSetup setup{program.folder};
    posix_spawn_file_actions_addopen(&setup.actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    setup.use(out.write.get(), STDOUT_FILENO);
    setup.use(err.write.get(), STDERR_FILENO);
    Child child{start(program, setup)};
    // Ours closed, or the pipes would never end.
    out.write.reset();
    err.write.reset();

    {
        const std::stop_callback onStop{stop, [&] { child.kill(); }};
        std::vector<char> buffer(pipeChunk);
        std::array<pollfd, 2> pipes{pollfd{.fd = out.read.get(), .events = POLLIN, .revents = 0},
                                    pollfd{.fd = err.read.get(), .events = POLLIN, .revents = 0}};
        // A closed pipe's descriptor is made negative, which poll() leaves out.
        while (!output.enough && (pipes[0].fd >= 0 || pipes[1].fd >= 0)) {
            if (::poll(pipes.data(), pipes.size(), -1) < 0) {
                if (errno == EINTR) continue;
                fail("Can't read a program's output", errno);
            }
            for (pollfd& pipe : pipes) {
                if (pipe.fd < 0 || pipe.revents == 0) continue;
                const ssize_t count = ::read(pipe.fd, buffer.data(), buffer.size());
                if (count < 0 && errno == EINTR) continue;
                if (count <= 0) {
                    pipe.fd = -1;
                    continue;
                }
                const std::string_view bytes{buffer.data(), static_cast<std::size_t>(count)};
                if (&pipe == &pipes[1]) {
                    appendError(output.err, bytes);
                    if (program.readError) program.readError(bytes);
                } else if (!take(program, output, bytes))
                    output.enough = true;
            }
        }
        if (output.enough) child.kill();
        child.waitForEnd(); // `stop` still kills it here
    }
    output.exitCode = child.wait();
    output.stopped = stop.stop_requested();
    return output;
}

Output runToEnd(const Program& program, std::string_view input, bool apart) {
    checkArguments(program);
    const File in = temporaryFile(input), out = temporaryFile(), err = temporaryFile();
    SpawnSetup setup{program.folder};
    setup.use(::fileno(in.get()), STDIN_FILENO);
    setup.use(::fileno(out.get()), STDOUT_FILENO);
    setup.use(::fileno(apart ? err.get() : out.get()), STDERR_FILENO);
    Child child{start(program, setup)};
    Output output;
    output.exitCode = child.wait();
    std::vector<char> buffer(pipeChunk);
    const auto read = [&](const File& file, std::string& text) {
        std::rewind(file.get());
        while (const std::size_t count = std::fread(buffer.data(), 1, buffer.size(), file.get()))
            text.append(buffer.data(), count);
    };
    read(out, output.out);
    read(err, output.err);
    return output;
}

#endif

} // namespace wrap
