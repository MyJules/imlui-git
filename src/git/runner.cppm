// Runs the `git` program in one repository, in two ways: locked down to look at something, and as the user's own
// command to change something.
export module git.runner;

import std;

import git.disk;
import git.messages;
import git.parse;
import git.text_pieces;
import git.types;
import wrap.process;

export namespace git {

using Arguments = std::vector<std::string>;

/// For a command that talks to a remote over http: settings that end it once the remote has sent nothing for a
/// minute, as it would wait for ever. None when the user's config has either, as `git config --get-regexp` printed
/// them in `configured`: the user's are kept.
[[nodiscard]] std::vector<std::string> stallSettings(std::string_view configured);

/// What Git for Windows' cmd\git.exe starts, which is the git that does the work.
struct RealGit {
    std::filesystem::path program;
    wrap::Environment variables; ///< those the wrapper sets for it
};
/// Where `found` is Git for Windows' cmd\git.exe: the git it starts, and what it would set of `environment`. That one
/// is run instead, which saves a process each time. nullopt for any other, as Scoop's: that is run.
[[nodiscard]] std::optional<RealGit> realGit(const std::filesystem::path& found, const wrap::Environment& environment);

/// The folder of what all of a repository's work trees share, from the folder `own` that git keeps one of them in.
[[nodiscard]] std::filesystem::path commonFolder(const std::filesystem::path& own);

/// Adds `more` to the end of `to`.
template <class To, class More>
void append(To& to, const More& more) {
    for (const auto& element : more)
        to.emplace_back(element);
}

class Git {
public:
    struct Repository {
        std::filesystem::path root; ///< its work tree
        std::filesystem::path own;  ///< the folder git keeps this work tree's state in
    };

    /// The repository around `folder`. It is looked for when it is first asked something: there may be none yet.
    Git(std::filesystem::path folder, wrap::Environment environment);

    Repository repository(const std::stop_token& stop = {});
    /// Whether it is this version or a newer one, for what an older one that will do can't.
    bool isAtLeast(int major, int minor, const std::stop_token& stop = {});

    /// Only looks: git is kept from writing (even its index), asking, paging, fetching and running the programs that a
    /// repository's config names, and the user's config doesn't change what it prints. `take`: wrap::Program::read.
    wrap::Output read(Arguments arguments, const std::stop_token& stop = {},
                      std::function<bool(std::string_view)> take = {});
    /// All it prints; throws the error it gave.
    std::string readText(Arguments arguments, const std::stop_token& stop = {});
    /// The one thing read() keeps git from that is worth doing now and then: files whose times have changed and
    /// nothing else (a folder copied, a build that touched them) are compared once, and the index knows them again.
    /// Without it every status would read each of them, every time. Runs no filter; what goes wrong is left alone.
    /// Nothing stops it: git killed while it writes its index leaves the lock behind, and no git command works then.
    /// Returns whether it was done: not while another git holds the index's lock.
    bool refreshIndex();
    /// The settings that keep it from running a filter that the repository's config names.
    std::vector<std::pair<std::string, std::string>> filtersOff(const std::stop_token& stop);

    /// Does what git does on the user's command line, with the hooks, filters, signing and credential helpers of the
    /// user and of the repository. Only the terminal is the app's: whatever would ask there fails instead. It runs to
    /// its end, whatever happens to the app. Also for what only looks but gets an `input`. `extra`: more variables.
    wrap::Output change(Arguments arguments, std::string_view input = {}, wrap::Errors errors = wrap::Errors::Together,
                        const wrap::Environment& extra = {});
    /// The same, and throws what it says went wrong.
    void changeOrThrow(Arguments arguments, std::string_view input = {});
    /// The same, and returns all it prints but its errors.
    std::string changeText(Arguments arguments, std::string_view input = {}, const wrap::Environment& extra = {});
    /// The same for a command that talks to a remote: killed by `stop`. Output::err comes without the progress.
    wrap::Output talk(Arguments arguments, const Progress& progress, const std::stop_token& stop);

    /// For git.work_tree: what tells the untracked files and folders, listed by folder, that were found to be too many
    /// to list each. 0: they weren't.
    std::atomic<std::size_t> manyUntracked{0};

private:
    /// What the config says that a command reading the work tree's files depends on.
    struct ConfigSays {
        std::vector<std::pair<std::string, std::string>> filtersOff;
        bool monitor = false; ///< git's own file system monitor is the user's
    };
    /// The bytes of files, each nullopt when it isn't there: what tells whether they have changed since.
    using FileBytes = std::vector<std::optional<std::string>>;
    struct KeptConfig {
        ConfigSays says;
        FileBytes bytes; ///< of the repository's config files, and of those that say where they are
        std::chrono::steady_clock::time_point asked;
    };

    struct Found {
        std::filesystem::path program;
        std::pair<int, int> version{};
        Repository repository;
        /// Options that name the repository, where git wouldn't find it from its root.
        Arguments options{};
        /// What is set for it in every environment, as Git for Windows' wrapper would.
        wrap::Environment variables{};
    };
    Found find(const std::stop_token& stop);
    wrap::Output look(const Found& at, Arguments arguments, wrap::Environment environment, const std::stop_token& stop,
                      std::function<bool(std::string_view)> take = {});
    /// Asked for again once the repository's config files have changed, and now and then.
    ConfigSays configSays(const Found& at, const std::stop_token& stop);
    /// For a command that reads the work tree's files.
    wrap::Environment withoutFilters(const ConfigSays& says);
    /// Whether git's own file system monitor watches the work tree now. Asked each time.
    bool monitorRuns(const Found& at, const std::stop_token& stop);

    const std::filesystem::path m_folder;
    const wrap::Environment m_toLook, m_toChange;
    std::mutex m_mutex;
    std::optional<Found> m_found; ///< guarded by m_mutex
    std::mutex m_keptMutex;
    std::optional<KeptConfig> m_config; ///< guarded by m_keptMutex
};

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

constexpr std::pair oldestGit{2, 31};
constexpr std::pair monitorGit{2, 36};     ///< with a file system monitor of its own: true named a program before
constexpr std::size_t maxTalk = 64 * 1024; ///< what is kept of the errors of a fetch or a push

/// Empty: before git 2.36 "false" would be the name of a program.
constexpr std::string_view noMonitor = "core.fsmonitor=";

/// Settings that keep git from running programs, writing, or printing by the user's taste.
constexpr std::string_view settings[] = {
    "core.quotePath=false",
    noMonitor,
    "core.hooksPath=/dev/null",
    "core.abbrev=auto",
    "core.warnAmbiguousRefs=true", // a branch and a tag of one name get longer ones
    "diff.autoRefreshIndex=false", // or `git diff` writes the index
    "i18n.logOutputEncoding=UTF-8",
    "log.diffMerges=first-parent",
    "log.follow=false",
    "log.mailmap=true",
    "log.showRoot=true",
    "log.showSignature=false",
};

/// How long what the config says is kept while the repository's config files are as they were: the user's and the
/// system's may have changed meanwhile.
constexpr std::chrono::seconds configKept{30};

/// The GIT_ variables kept to look: how git and its config are found. The others say which repository, or what to run.
constexpr std::string_view keptToLook[] = {"GIT_EXEC_PATH",           "GIT_CONFIG_GLOBAL",
                                           "GIT_CONFIG_SYSTEM",       "GIT_CONFIG_NOSYSTEM",
                                           "GIT_CEILING_DIRECTORIES", "GIT_DISCOVERY_ACROSS_FILESYSTEM"};

/// Those dropped to change: which repository, what the output looks like, or which program shows or edits a text.
constexpr std::string_view droppedToChange[] = {"GIT_DIR",
                                                "GIT_WORK_TREE",
                                                "GIT_INDEX_FILE",
                                                "GIT_OBJECT_DIRECTORY",
                                                "GIT_ALTERNATE_OBJECT_DIRECTORIES",
                                                "GIT_COMMON_DIR",
                                                "GIT_NAMESPACE",
                                                "GIT_PREFIX",
                                                "GIT_QUARANTINE_PATH",
                                                "GIT_SHALLOW_FILE",
                                                "GIT_GRAFT_FILE",
                                                "GIT_LITERAL_PATHSPECS",
                                                "GIT_GLOB_PATHSPECS",
                                                "GIT_NOGLOB_PATHSPECS",
                                                "GIT_ICASE_PATHSPECS",
                                                "GIT_EDITOR",
                                                "GIT_SEQUENCE_EDITOR",
                                                "GIT_PAGER",
                                                "GIT_TERMINAL_PROMPT",
                                                "GPG_TTY",
                                                "LANGUAGE",
                                                "SSH_ASKPASS_REQUIRE"};

/// A variable's name as Windows compares it.
std::string upper(std::string_view text) {
    std::string out;
    for (const char c : text)
        out += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    return out;
}

wrap::Environment environmentToLook(wrap::Environment environment) {
    std::erase_if(environment, [](const auto& variable) {
        const std::string name = upper(variable.first);
        return name == "LC_ALL" || name == "LANGUAGE" ||
               (name.starts_with("GIT_") && !std::ranges::contains(keptToLook, name));
    });
    environment.emplace_back("LC_ALL", "C"); // its messages are read
    environment.emplace_back("GIT_TERMINAL_PROMPT", "0");
    // A partial clone must not fetch what it lacks: that writes, and runs what the remote's address names.
    environment.emplace_back("GIT_NO_LAZY_FETCH", "1");
    environment.emplace_back("GIT_ALLOW_PROTOCOL", "none");
    return environment;
}

wrap::Environment environmentToChange(wrap::Environment environment) {
    bool asks = false; // the user has a program that asks in a window
    std::erase_if(environment, [&](const auto& variable) {
        const std::string name = upper(variable.first);
        asks |= name == "SSH_ASKPASS" && !variable.second.empty();
        return name.starts_with("GIT_TRACE") || std::ranges::contains(droppedToChange, name);
    });
    environment.emplace_back("LANGUAGE", "en"); // its messages are read
    environment.emplace_back("GIT_EDITOR", "false");
    environment.emplace_back("GIT_TERMINAL_PROMPT", "0");
    environment.emplace_back("SSH_ASKPASS_REQUIRE", "force"); // ssh would ask in the terminal
    if (!asks) {
        std::erase_if(environment, [](const auto& variable) { return upper(variable.first) == "SSH_ASKPASS"; });
        environment.emplace_back("SSH_ASKPASS", "false");
    }
    return environment;
}

/// The longest a remote may send nothing, in seconds.
constexpr int stallTime = 60;

/// The first line of a file of git's, "" without one.
std::string lineIn(const fs::path& file) {
    std::string line;
    std::getline(std::ifstream{file, std::ios::binary}, line);
    while (line.ends_with('\r'))
        line.pop_back();
    return line;
}

/// The folder git keeps the work tree's state in now. A `.git` file at the root names it, and may have been rewritten
/// to name another one since the repository was found. `named`: git is told the folder each time.
fs::path ownNow(const Git::Repository& found, bool named) {
    if (named) return found.own;
    const fs::path link = found.root / ".git";
    std::error_code ec;
    if (fs::is_directory(link, ec)) return link;
    constexpr std::string_view prefix = "gitdir: ";
    const std::string line = lineIn(link);
    if (!line.starts_with(prefix)) return found.own;
    return (found.root / pathOf(std::string_view{line}.substr(prefix.size()))).lexically_normal();
}

/// How many of configSources() say where the others are.
constexpr std::size_t configPointers = 2;

/// The files that what the repository's config says depends on: the `.git` file that names the work tree's folder
/// and that folder's `commondir`, which names the one of all its work trees; then its own config files, which may
/// name programs: of all its work trees, and of this one.
std::vector<fs::path> configSources(const Git::Repository& found, bool named) {
    const fs::path own = ownNow(found, named);
    return {found.root / ".git", own / "commondir", commonFolder(own) / "config", own / "config.worktree"};
}

std::vector<std::optional<std::string>> bytesOf(const std::vector<fs::path>& files) {
    std::vector<std::optional<std::string>> out;
    for (const fs::path& file : files) {
        std::error_code ec;
        std::ifstream in;
        if (fs::is_regular_file(file, ec)) in.open(file, std::ios::binary);
        out.push_back(in ? std::optional{std::string{std::istreambuf_iterator{in}, {}}} : std::nullopt);
    }
    return out;
}

/// Whether a config file's text brings in others, whose changes it wouldn't show: [include] or [includeIf].
bool includes(std::string text) {
    for (char& c : text)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text.contains("include");
}

/// `environment` with `variables` instead of those of their names.
wrap::Environment withVariables(wrap::Environment environment, const wrap::Environment& variables) {
    for (const auto& [name, value] : variables) {
        std::erase_if(environment, [&](const auto& variable) { return upper(variable.first) == upper(name); });
        environment.emplace_back(name, value);
    }
    return environment;
}

/// A path as Windows writes it, in UTF-8.
std::string nativeText(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

/// What the user would type for it: "git commit".
std::string commandOf(const Arguments& arguments) {
    for (auto argument = arguments.begin(); argument != arguments.end(); ++argument)
        if (*argument == "-c")
            ++argument;
        else if (!argument->starts_with('-'))
            return "git " + *argument;
    return "git";
}

} // namespace

fs::path commonFolder(const fs::path& own) {
    // A work tree's own folder says where the one of all of them is.
    const std::string common = lineIn(own / "commondir");
    return common.empty() ? own : (own / pathOf(common)).lexically_normal();
}

std::vector<std::string> stallSettings(std::string_view configured) {
    if (!configured.empty()) return {};
    // Fewer bytes than 1 a second for that long.
    return {"-c", "http.lowSpeedLimit=1", "-c", std::format("http.lowSpeedTime={}", stallTime)};
}

std::optional<RealGit> realGit(const fs::path& found, const wrap::Environment& environment) {
    const auto lower = [](const fs::path& name) {
        std::string text = nativeText(name);
        for (char& c : text)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return text;
    };
    const fs::path root = found.parent_path().parent_path();
    std::error_code ec;
    if (lower(found.filename()) != "git.exe" || lower(found.parent_path().filename()) != "cmd" ||
        !fs::is_directory(root / "usr" / "bin", ec))
        return {};
    const auto valueOf = [&](std::string_view name) -> std::optional<std::string> {
        const auto variable = std::ranges::find(environment, upper(name), [](const auto& v) { return upper(v.first); });
        if (variable == environment.end()) return {};
        return variable->second;
    };
    // Its folder of programs, and what MSYSTEM says of it, by the computer it is made for.
    constexpr std::pair<std::string_view, std::string_view> systems[] = {
        {"mingw64", "MINGW64"}, {"clangarm64", "CLANGARM64"}, {"mingw32", "MINGW32"}};
    for (const auto& [folder, system] : systems) {
        const fs::path bin = root / folder / "bin";
        if (!fs::is_regular_file(bin / "git.exe", ec)) continue;
        // What the wrapper does: git finds its shell for hooks, ssh, credential helpers and gpg through PATH.
        RealGit real{.program = bin / "git.exe", .variables = {{"MSYSTEM", std::string{system}}}};
        if (!valueOf("PLINK_PROTOCOL")) real.variables.emplace_back("PLINK_PROTOCOL", "ssh");
        std::optional<std::string> home = valueOf("HOME");
        if (!home) {
            const std::string profile = valueOf("HOMEDRIVE").value_or("") + valueOf("HOMEPATH").value_or("");
            const bool there = !valueOf("HOMEDRIVE").value_or("").empty() &&
                               !valueOf("HOMEPATH").value_or("").empty() && fs::is_directory(pathOf(profile), ec);
            home = there ? profile : valueOf("USERPROFILE").value_or("");
            if (!home->empty()) real.variables.emplace_back("HOME", *home);
        }
        std::string path = std::format("{};{};", nativeText(bin), nativeText(root / "usr" / "bin"));
        // Not a folder relative to where it runs: the repository's.
        if (const fs::path mine = pathOf(*home) / "bin"; mine.is_absolute()) path += nativeText(mine) + ";";
        real.variables.emplace_back("PATH", path + valueOf("PATH").value_or(""));
        return real;
    }
    return {};
}

Git::Git(fs::path folder, wrap::Environment environment)
    : m_folder{std::move(folder)}, m_toLook{environmentToLook(environment)},
      m_toChange{environmentToChange(std::move(environment))} {}

Git::Found Git::find(const std::stop_token& stop) {
    const std::scoped_lock lock{m_mutex};
    if (m_found) return *m_found;

    const auto program = wrap::findProgram("git", m_toLook);
    if (!program) throw std::runtime_error{"git isn't installed, or isn't in PATH"};

    Found found{.program = *program, .repository = {.root = m_folder, .own = {}}};
    if (std::optional<RealGit> real = realGit(*program, m_toLook)) {
        found.program = std::move(real->program);
        found.variables = std::move(real->variables);
    }
    const auto ask = [&](Arguments arguments) { return look(found, std::move(arguments), m_toLook, stop); };
    // An older one doesn't know GIT_CONFIG_COUNT, and would run the filters that a repository's config names.
    const wrap::Output version = ask({"version"});
    found.version = parseVersion(version.out);
    if (found.version < oldestGit)
        throw std::runtime_error{std::format("This needs git {}.{} or newer, and there is {}", oldestGit.first,
                                             oldestGit.second, cleanText(firstLine(version.out)))};
    // One by one: a folder's name may have a newline in it.
    const wrap::Output top = ask({"rev-parse", "--show-toplevel"});
    if (top.exitCode != 0) {
        if (top.err.contains("not a git repository"))
            throw std::runtime_error{cleanText(textOf(m_folder)) + " isn't in a git repository"};
        if (top.err.contains("must be run in a work tree"))
            throw std::runtime_error{"This repository has no work tree: it is a bare one, or the .git folder itself"};
        throw std::runtime_error{errorText(top.err)};
    }
    const auto folder = [](const wrap::Output& output) {
        return pathOf(std::string_view{output.out}.substr(0, output.out.size() - (output.out.ends_with('\n') ? 1 : 0)));
    };
    Repository& repository = found.repository;
    repository.own = folder(ask({"rev-parse", "--absolute-git-dir"}));
    repository.root = folder(top);
    if (repository.root != m_folder) {
        // With core.worktree the files may be where git finds no repository, or another one.
        const wrap::Output there = ask({"rev-parse", "--absolute-git-dir"});
        if (there.exitCode != 0 || folder(there) != repository.own)
            found.options = {"--git-dir=" + textOf(repository.own), "--work-tree=" + textOf(repository.root)};
    }
    m_found = std::move(found);
    return *m_found;
}

Git::Repository Git::repository(const std::stop_token& stop) { return find(stop).repository; }

bool Git::isAtLeast(int major, int minor, const std::stop_token& stop) {
    return find(stop).version >= std::pair{major, minor};
}

wrap::Output Git::look(const Found& at, Arguments arguments, wrap::Environment environment, const std::stop_token& stop,
                       std::function<bool(std::string_view)> take) {
    std::error_code ec;
    if (!fs::is_directory(at.repository.root, ec))
        throw std::runtime_error{"There is no folder " + cleanText(textOf(at.repository.root))};
    arguments.insert_range(arguments.begin(), at.options);
    wrap::Output output = wrap::run({.file = at.program,
                                     .arguments = std::move(arguments),
                                     .folder = at.repository.root,
                                     .environment = withVariables(std::move(environment), at.variables),
                                     .read = std::move(take)},
                                    stop);
    if (output.stopped) throw std::runtime_error{"Stopped"};
    return output;
}

std::vector<std::pair<std::string, std::string>> Git::filtersOff(const std::stop_token& stop) {
    return configSays(find(stop), stop).filtersOff;
}

Git::ConfigSays Git::configSays(const Found& at, const std::stop_token& stop) {
    const std::vector<fs::path> files = configSources(at.repository, !at.options.empty());
    const auto now = std::chrono::steady_clock::now();
    const FileBytes before = bytesOf(files);
    {
        // A filter that the repository's config names now is never run because of what was kept: its files are read
        // each time, all of them, as one may be rewritten with as many bytes and its old time.
        const std::scoped_lock lock{m_keptMutex};
        if (m_config && m_config->bytes == before && now - m_config->asked < configKept) return m_config->says;
    }
    const wrap::Output said =
        look(at, {"config", "-z", "--show-scope", "--get-regexp", "^filter\\.|^core\\.fsmonitor$"}, m_toLook, stop);
    if (said.exitCode > 1) throw std::runtime_error{errorText(said.err)}; // 1: there are none
    ConfigSays says{.filtersOff = safeFilters(said.out),
                    .monitor = at.version >= monitorGit && isBuiltInMonitor(said.out)};
    // Kept only when what was read is what the files have: none that brings in others, and all of them the same
    // after git has read them as before.
    const bool keep = std::ranges::none_of(before | std::views::drop(configPointers),
                                           [](const auto& text) { return text && includes(*text); });
    if (keep && bytesOf(files) == before) {
        const std::scoped_lock lock{m_keptMutex};
        m_config = KeptConfig{.says = says, .bytes = before, .asked = now};
    }
    return says;
}

bool Git::monitorRuns(const Found& at, const std::stop_token& stop) {
    // Only one that runs is used: a status would start one, which goes on after the app. So it is asked right before
    // each command: the user may have stopped it. One stopped in the few milliseconds between the two is started
    // again by that command; git has no setting that keeps a status from starting it.
    return look(at, {"fsmonitor--daemon", "status"}, m_toLook, stop).exitCode == 0;
}

wrap::Environment Git::withoutFilters(const ConfigSays& says) {
    // In the environment rather than with `-c`: a driver's name may hold a `=`.
    const auto& safe = says.filtersOff;
    wrap::Environment environment = m_toLook;
    environment.emplace_back("GIT_CONFIG_COUNT", std::to_string(safe.size()));
    for (std::size_t i = 0; i < safe.size(); ++i) {
        environment.emplace_back(std::format("GIT_CONFIG_KEY_{}", i), safe[i].first);
        environment.emplace_back(std::format("GIT_CONFIG_VALUE_{}", i), safe[i].second);
    }
    return environment;
}

wrap::Output Git::read(Arguments arguments, const std::stop_token& stop, std::function<bool(std::string_view)> take) {
    const Found at = find(stop);
    const bool readsFiles =
        arguments.front() == "status" || arguments.front() == "diff" || arguments.front() == "update-index";
    std::optional<ConfigSays> says;
    if (readsFiles) says = configSays(at, stop);
    // Where the user has git's own monitor, and it runs: it tells which files have changed, and runs no program.
    const bool monitor = says && says->monitor && monitorRuns(at, stop);
    Arguments all{"--no-pager", "--no-optional-locks", "--literal-pathspecs"};
    for (const std::string_view setting : settings) {
        all.emplace_back("-c");
        all.emplace_back(setting == noMonitor && monitor ? "core.fsmonitor=true" : setting);
    }
    append(all, arguments);
    return look(at, std::move(all), says ? withoutFilters(*says) : m_toLook, stop, std::move(take));
}

bool Git::refreshIndex() {
    // 1: some files are in conflict, and the others are taken note of all the same. 128: the index couldn't be
    // written, as another git holds its lock.
    const int exitCode = read({"update-index", "-q", "--refresh"}, {}).exitCode;
    return exitCode == 0 || exitCode == 1;
}

std::string Git::readText(Arguments arguments, const std::stop_token& stop) {
    wrap::Output output = read(std::move(arguments), stop);
    if (output.exitCode != 0) throw std::runtime_error{errorText(output.err)};
    return std::move(output.out);
}

wrap::Output Git::change(Arguments arguments, std::string_view input, wrap::Errors errors,
                         const wrap::Environment& extra) {
    const Found at = find({});
    arguments.insert_range(arguments.begin(), at.options);
    wrap::Environment environment = withVariables(m_toChange, at.variables);
    for (const auto& [name, value] : extra) {
        std::erase_if(environment, [&](const auto& variable) { return variable.first == name; });
        environment.emplace_back(name, value);
    }
    return wrap::runToEnd({.file = at.program,
                           .arguments = std::move(arguments),
                           .folder = at.repository.root,
                           .environment = std::move(environment)},
                          input, errors);
}

void Git::changeOrThrow(Arguments arguments, std::string_view input) {
    const std::string command = commandOf(arguments);
    const wrap::Output output = change(std::move(arguments), input);
    if (output.exitCode != 0) throw std::runtime_error{failureText(output.out, command)};
}

std::string Git::changeText(Arguments arguments, std::string_view input, const wrap::Environment& extra) {
    const std::string command = commandOf(arguments);
    wrap::Output output = change(std::move(arguments), input, wrap::Errors::Apart, extra);
    if (output.exitCode != 0) throw std::runtime_error{failureText(output.err, command)};
    return std::move(output.out);
}

wrap::Output Git::talk(Arguments arguments, const Progress& progress, const std::stop_token& stop) {
    const Found at = find(stop);
    // Key names come in small letters.
    const wrap::Output configured =
        look(at, {"config", "--get-regexp", "^http\\.lowspeed(limit|time)$"}, m_toChange, stop);
    arguments.insert_range(arguments.begin(), stallSettings(configured.out));
    arguments.insert_range(arguments.begin(), at.options);
    std::string line, last, errors;
    const auto endLine = [&] {
        if (std::string news = progressText(line); news.empty()) {
            (errors += line) += '\n';
            // The last ones are kept: they say how it ended.
            if (errors.size() > 2 * maxTalk) errors.erase(0, errors.size() - maxTalk);
        } else if (news != last) {
            last = std::move(news);
            progress(last);
        }
        line.clear();
    };
    const auto read = [&](std::string_view bytes) {
        for (const char c : bytes)
            if (c == '\r' || c == '\n')
                endLine();
            else
                line += c;
    };
    wrap::Output output = wrap::run({.file = at.program,
                                     .arguments = std::move(arguments),
                                     .folder = at.repository.root,
                                     .environment = withVariables(m_toChange, at.variables),
                                     .readError = read},
                                    stop);
    if (output.stopped) throw std::runtime_error{"Stopped"};
    endLine();
    output.err = std::move(errors);
    return output;
}

} // namespace git
