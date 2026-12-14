// A Source that asks the `git` program, and the half of it that changes the repository. These are the user's own
// actions, so here git does what it does on a command line: the hooks, filters, signing and credential helpers of the
// user and of the repository run. Only the terminal is the app's: whatever would ask there fails instead.
export module git.git_program;

import std;

import git.git_reader;
import git.parse;
import git.source;
import git.types;
import wrap.process;

export namespace git {

class GitProgram final : public GitReader {
public:
    explicit GitProgram(std::filesystem::path folder, wrap::Environment environment = wrap::environment());

    void stage(const std::vector<std::string>& paths, std::stop_token stop) override;
    void unstage(const std::vector<std::string>& paths, std::stop_token stop) override;
    void stageAll(std::stop_token stop) override;
    void unstageAll(std::stop_token stop) override;
    std::string makeCommit(const std::string& message, std::stop_token stop) override;
    std::string preparedMessage(std::stop_token stop) override;

    /// Waits for the change that is being made, after the app has ended. `waits` is called if there is one. Returns
    /// what nobody could be told anymore: why it failed.
    std::string finish(const std::function<void()>& waits);

private:
    /// Does `change` once no other is being made. It is finished although `stop` is requested; the error it gives
    /// then is for finish().
    template <class Change>
    auto changing(const std::stop_token& stop, Change change);
    /// Runs git to its end, whatever happens to the app.
    wrap::Output write(Arguments arguments, std::string_view input = {});
    /// The same; throws what it says went wrong.
    void writeOrThrow(Arguments arguments, std::string_view input = {});

    void add(const std::vector<std::string>& names);
    void reset(const std::vector<std::string>& names);
    std::vector<std::string> conflicts();

    const wrap::Environment m_environment;
    std::mutex m_changing;
    std::string m_lost; ///< guarded by m_changing
};

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// Git's variables that say which repository, what its output looks like, or which program shows or edits a text.
constexpr std::string_view dropped[] = {"GIT_DIR",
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

std::string upper(std::string_view text) {
    std::string out;
    for (const char c : text)
        out += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    return out;
}

wrap::Environment writeEnvironment(wrap::Environment environment) {
    bool asks = false; // the user has a program that asks in a window
    std::erase_if(environment, [&](const auto& variable) {
        const std::string name = upper(variable.first);
        asks |= name == "SSH_ASKPASS" && !variable.second.empty();
        return name.starts_with("GIT_TRACE") || std::ranges::contains(dropped, name);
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

/// For `--pathspec-from-file=-`.
std::string pathspecs(const std::vector<std::string>& paths) {
    std::string out;
    for (const std::string& path : paths)
        (out += path) += '\0';
    return out;
}

/// Whether a file has lines as git writes them around a conflict.
bool hasMarkers(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(path, ec))) return false;
    std::ifstream file{path, std::ios::binary};
    for (std::string line; std::getline(file, line);)
        if (line.starts_with("<<<<<<< ") || line.starts_with("||||||| ") || line.starts_with(">>>>>>> ")) return true;
    return false;
}

std::string listed(std::string text, const std::vector<std::string>& paths) {
    constexpr std::size_t most = 20;
    for (const std::string& path : paths | std::views::take(most))
        text += "\n  " + cleanText(path);
    if (paths.size() > most) text += std::format("\n  and {} more", paths.size() - most);
    return text;
}

std::string firstLine(std::string_view text) { return std::string{text.substr(0, text.find('\n'))}; }

} // namespace

GitProgram::GitProgram(fs::path folder, wrap::Environment environment)
    : GitReader{std::move(folder), environment}, m_environment{writeEnvironment(std::move(environment))} {}

template <class Change>
auto GitProgram::changing(const std::stop_token& stop, Change change) {
    const std::scoped_lock lock{m_changing};
    if (stop.stop_requested()) throw std::runtime_error{"Stopped"};
    try {
        return change();
    } catch (const std::exception& error) {
        if (stop.stop_requested()) m_lost = error.what();
        throw;
    }
}

std::string GitProgram::finish(const std::function<void()>& waits) {
    std::unique_lock lock{m_changing, std::try_to_lock};
    if (!lock) {
        waits();
        lock.lock();
    }
    return std::exchange(m_lost, {});
}

wrap::Output GitProgram::write(Arguments arguments, std::string_view input) {
    const Repository at = repository({});
    return wrap::runToEnd({.file = at.git,
                           .arguments = std::move(arguments),
                           .folder = at.root,
                           .environment = m_environment,
                           .read = {},
                           .readError = {}},
                          input);
}

void GitProgram::writeOrThrow(Arguments arguments, std::string_view input) {
    const std::vector<std::string> names{"add", "reset", "commit"};
    const auto name = std::ranges::find_first_of(arguments, names);
    const std::string command = "git " + (name == arguments.end() ? arguments.front() : *name);
    const wrap::Output output = write(std::move(arguments), input);
    if (output.exitCode != 0) throw std::runtime_error{failureText(output.out, command)};
}

std::vector<std::string> GitProgram::conflicts() {
    std::vector<std::string> paths;
    // Up to three entries for each: "mode id stage\tpath".
    for (const std::string& entry : parseNames(text({"ls-files", "--unmerged", "-z"}, {})))
        if (std::string path = entry.substr(entry.find('\t') + 1); paths.empty() || paths.back() != path)
            paths.push_back(std::move(path));
    return paths;
}

void GitProgram::stage(const std::vector<std::string>& paths, std::stop_token stop) {
    changing(stop, [&] {
        const std::vector<std::string> conflicted = conflicts();
        std::vector<std::string> names;
        for (const std::string& path : paths) {
            names.push_back(bytes(path));
            if (std::ranges::contains(conflicted, names.back()) &&
                hasMarkers(repository({}).root / pathOf(names.back())))
                throw std::runtime_error{path + " still has conflict markers"};
        }
        add(names);
    });
}

void GitProgram::unstage(const std::vector<std::string>& paths, std::stop_token stop) {
    changing(stop, [&] {
        const std::vector<std::string> conflicted = conflicts();
        std::vector<std::string> names;
        for (const std::string& path : paths) {
            names.push_back(bytes(path));
            // The versions to choose from would be gone.
            if (std::ranges::contains(conflicted, names.back())) throw std::runtime_error{path + " is in conflict"};
        }
        reset(names);
    });
}

void GitProgram::stageAll(std::stop_token stop) {
    changing(stop, [&] {
        if (conflicts().empty()) return writeOrThrow({"add", "--all"});
        std::vector<std::string> names;
        for (const WorkFile& file : workFiles("normal", {}))
            if (file.unstaged && file.unstaged != Change::Conflicted) names.push_back(file.path);
        add(names);
    });
}

void GitProgram::unstageAll(std::stop_token stop) {
    changing(stop, [&] {
        std::vector<std::string> names;
        for (const WorkFile& file : workFiles("no", {})) {
            if (!file.staged || file.unstaged == Change::Conflicted) continue;
            names.push_back(file.path);
            if (!file.oldPath.empty()) names.push_back(file.oldPath);
        }
        reset(names);
    });
}

void GitProgram::add(const std::vector<std::string>& names) {
    if (!names.empty())
        writeOrThrow({"--literal-pathspecs", "add", "--all", "--pathspec-from-file=-", "--pathspec-file-nul"},
                     pathspecs(names));
}

void GitProgram::reset(const std::vector<std::string>& names) {
    // Never without names: git would forget that a merge is going on.
    if (!names.empty())
        writeOrThrow({"--literal-pathspecs", "reset", "--quiet", "--pathspec-from-file=-", "--pathspec-file-nul"},
                     pathspecs(names));
}

std::string GitProgram::makeCommit(const std::string& message, std::stop_token stop) {
    return changing(stop, [&] {
        try {
            if (const auto files = conflicts(); !files.empty())
                throw std::runtime_error{listed("There are unresolved conflicts:", files)};
            // The message is UTF-8, whatever the user's config says of those typed elsewhere.
            writeOrThrow({"-c", "i18n.commitEncoding=UTF-8", "commit", "--quiet", "--file=-", "--cleanup=whitespace"},
                         message);
            return firstLine(text({"rev-parse", "--short", "HEAD"}, {}));
        } catch (const std::exception& error) {
            if (!stop.stop_requested()) throw;
            throw std::runtime_error{std::format("{}\n\nThe message was:\n\n{}", error.what(), message)};
        }
    });
}

std::string GitProgram::preparedMessage(std::stop_token stop) {
    const Repository at = repository(stop);
    for (const std::string_view name : {"MERGE_MSG", "SQUASH_MSG"}) {
        std::ifstream file{at.own / name, std::ios::binary};
        if (!file) continue;
        const std::string message{std::istreambuf_iterator{file}, {}};
        // Without the lines that only explain.
        return cleanText(write({"stripspace", "--strip-comments"}, message).out);
    }
    return {};
}

} // namespace git
