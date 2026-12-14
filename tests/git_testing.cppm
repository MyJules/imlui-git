// What the tests of the git side share: checks that print what failed, and repositories made in temporary folders.
export module git_testing;

import std;

import git.git_program;
import git.types;
import wrap.process;

namespace git_testing {

namespace fs = std::filesystem;
using git::Change;

export {

    int failures = 0, checks = 0;
    /// git without the config of this computer and user.
    wrap::Environment testEnvironment;
    fs::path gitFile;

    void check(bool ok, std::string_view what, std::source_location where = std::source_location::current()) {
        ++checks;
        if (ok) return;
        ++failures;
        std::cerr << std::format("FAIL line {}: {}\n", where.line(), what);
    }

    template <class T>
    void same(const T& got, const std::type_identity_t<T>& wanted, std::string_view what,
              std::source_location where = std::source_location::current()) {
        check(got == wanted, std::format("{}: got '{}', not '{}'", what, got, wanted), where);
    }

    /// Changes as text, to compare at once: " " for context, "@", "+", "-", "\" for a note, and the line numbers.
    std::string draw(const git::Diff& diff) {
        std::string out;
        for (const git::DiffLine& line : diff.lines) {
            out += "@ +-\\"[static_cast<int>(line.kind)];
            const auto number = [](std::optional<int> n) { return n ? std::to_string(*n) : "."; };
            out += number(line.oldLine) + "," + number(line.newLine) + "|" + line.text + "\n";
        }
        return out;
    }

    std::string draw(const std::optional<Change>& change) {
        return change ? std::string{"AMDRCT?U"[static_cast<int>(*change)]} : ".";
    }

    std::string draw(const std::vector<git::WorkFile>& files) {
        std::string out;
        for (const git::WorkFile& f : files)
            out +=
                draw(f.staged) + draw(f.unstaged) + " " + f.path + (f.oldPath.empty() ? "" : " < " + f.oldPath) + "\n";
        return out;
    }

    std::string draw(const std::vector<git::CommitFile>& files) {
        std::string out;
        for (const git::CommitFile& f : files)
            out +=
                std::format("{} {}{} +{} -{}{}\n", draw(f.change), f.path, f.oldPath.empty() ? "" : " < " + f.oldPath,
                            f.added, f.deleted, f.binary ? " binary" : "");
        return out;
    }

    std::string draw(const std::vector<git::Label>& labels) {
        std::string out;
        for (const git::Label& l : labels)
            out += std::format("{}:{} ", "HBRT"[static_cast<int>(l.kind)], l.name);
        return out;
    }

    std::string subjects(const std::vector<git::Commit>& commits) {
        std::string out;
        for (const git::Commit& c : commits)
            out += (out.empty() ? "" : ", ") + c.subject;
        return out;
    }

    fs::path pathOf(std::string_view text) { return fs::path{std::u8string{text.begin(), text.end()}}; }

    /// A folder that is removed with its files.
    struct Folder {
        fs::path path;
        explicit Folder(std::string_view name) {
            static std::random_device random;
            path =
                fs::canonical(fs::temp_directory_path()) / pathOf(std::format("imlui_git {} {:08x}", name, random()));
            fs::create_directories(path);
        }
        ~Folder() {
            std::error_code ec;
            // git's object files are read-only, which keeps Windows from removing them.
            for (auto it = fs::recursive_directory_iterator{path, ec}; !ec && it != fs::recursive_directory_iterator{};
                 it.increment(ec))
                if (!it->is_symlink(ec)) fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add, ec);
            fs::remove_all(path, ec);
        }
        Folder(const Folder&) = delete;
        Folder& operator=(const Folder&) = delete;
    };

    wrap::Output runGit(const fs::path& folder, std::vector<std::string> arguments,
                        const wrap::Environment& extra = {}) {
        wrap::Environment environment = testEnvironment;
        environment.insert(environment.end(), extra.begin(), extra.end());
        return wrap::run({.file = gitFile,
                          .arguments = std::move(arguments),
                          .folder = folder,
                          .environment = std::move(environment)},
                         {});
    }

    struct Repo {
        Folder folder;
        int seconds = 0; ///< each commit is a day newer
        explicit Repo(std::string_view name) : folder{name} { git({"init", "-q", "-b", "main"}); }

        std::string git(std::vector<std::string> arguments,
                        std::source_location where = std::source_location::current()) {
            const std::string date = std::format("{} +0000", 1'700'000'000 + seconds);
            const std::string what = arguments.front();
            wrap::Output output =
                runGit(folder.path, std::move(arguments), {{"GIT_AUTHOR_DATE", date}, {"GIT_COMMITTER_DATE", date}});
            check(output.exitCode == 0, std::format("git {}: {}", what, output.err), where);
            while (output.out.ends_with('\n'))
                output.out.pop_back();
            return output.out;
        }
        void write(std::string_view name, std::string_view text) const {
            const fs::path file = folder.path / pathOf(name);
            fs::create_directories(file.parent_path());
            std::ofstream{file, std::ios::binary} << text;
        }
        std::string commit(std::string_view message, std::source_location where = std::source_location::current()) {
            seconds += 86'400;
            git({"add", "-A"}, where);
            git({"commit", "-q", "--allow-empty", "-m", std::string{message}}, where);
            return git({"rev-parse", "HEAD"}, where);
        }
        [[nodiscard]] git::GitProgram source() const { return git::GitProgram{folder.path, testEnvironment}; }
    };

    std::string read(const Repo& repo, std::string_view name) {
        std::ifstream file{repo.folder.path / pathOf(name), std::ios::binary};
        return file ? std::string{std::istreambuf_iterator{file}, {}} : "(none)";
    }

    /// `hooks`: the folder they are in.
    void hook(const fs::path& hooks, std::string_view name, std::string_view script) {
        fs::create_directories(hooks);
        std::ofstream{hooks / name, std::ios::binary} << "#!/bin/sh\n" << script << "\n";
        fs::permissions(hooks / name, fs::perms::owner_exec, fs::perm_options::add);
    }
    void hook(const Repo& repo, std::string_view name, std::string_view script) {
        hook(repo.folder.path / ".git/hooks", name, script);
    }

    /// testEnvironment with another file as the user's config.
    wrap::Environment environmentWith(const std::string& config) {
        wrap::Environment environment = testEnvironment;
        std::erase_if(environment, [](const auto& variable) { return variable.first == "GIT_CONFIG_GLOBAL"; });
        environment.emplace_back("GIT_CONFIG_GLOBAL", config);
        return environment;
    }

    /// Waits until the file is there. Not for ever: what comes next fails then.
    void waitFor(const fs::path& file) {
        for (int i = 0; i < 600 && !fs::exists(file); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds{50});
        check(fs::exists(file), "in time: " + file.filename().string());
    }

    /// Where a hook waits for the test, and the test for the hook.
    class Gate {
    public:
        explicit Gate(const Repo& repo) : m_folder{repo.folder.path / ".git"} {}
        /// For the hook's script. It gives up after a minute.
        static constexpr std::string_view wait =
            "touch .git/begun; for i in $(seq 600); do [ -e .git/open ] && break; sleep 0.1; done; ";

        void waitForHook() const { waitFor(m_folder / "begun"); }
        void open() const { std::ofstream{m_folder / "open"}; }
        void close() const {
            fs::remove(m_folder / "open");
            fs::remove(m_folder / "begun");
        }

    private:
        fs::path m_folder;
    };

    /// git's own short status: what a source's calls have to lead to.
    std::string status(Repo& repo) { return repo.git({"-c", "core.quotePath=false", "status", "--short"}); }

    /// main and topic both changed `f`, and topic is being merged.
    void startMerge(Repo& repo) {
        repo.write("f", "base\n");
        repo.write("g", "base\n");
        repo.commit("Base");
        repo.git({"switch", "-q", "-c", "topic"});
        repo.write("f", "theirs\n");
        repo.write("g", "theirs\n");
        repo.commit("Theirs");
        repo.git({"switch", "-q", "main"});
        repo.write("f", "ours\n");
        repo.commit("Ours");
        check(runGit(repo.folder.path, {"merge", "-q", "topic"}).exitCode != 0, "a conflict");
    }

    /// The calls for what is checked out, or waits, now: as when the user was asked just before.
    git::Pulled mergeIn(git::GitProgram& source, git::RefKind kind, const std::string& name) {
        const git::Info info = source.info({});
        return source.mergeIn(kind, name, {info.branch, info.head}, {});
    }
    git::Pulled rebaseOnto(git::GitProgram& source, git::RefKind kind, const std::string& name) {
        const git::Info info = source.info({});
        return source.rebaseOnto(kind, name, {info.branch, info.head}, {});
    }
    git::Pulled integrate(git::GitProgram& source, git::PullWay way) {
        const git::Info info = source.info({});
        return source.integrate(way, {info.branch, info.head}, {});
    }
    git::Pulled continueRebase(git::GitProgram& source, bool skip) {
        return source.continueRebase(skip, source.info({}).step, {});
    }

    /// What `call` throws, or "".
    std::string errorOf(const std::function<void()>& call) {
        try {
            call();
        } catch (const std::exception& error) {
            return error.what();
        }
        return {};
    }

    std::string lines(int from, int to) {
        std::string out;
        for (int i = from; i <= to; ++i)
            out += std::format("line {}\n", i);
        return out;
    }

    /// Every file under `folder` with its size, time and text.
    std::map<std::string, std::string> snapshot(const fs::path& folder) {
        std::map<std::string, std::string> out;
        for (const auto& entry : fs::recursive_directory_iterator{folder}) {
            if (!entry.is_regular_file()) continue;
            std::ifstream file{entry.path(), std::ios::binary};
            std::string text{std::istreambuf_iterator{file}, {}};
            text += std::format("{}", entry.last_write_time().time_since_epoch().count());
            const std::u8string path = entry.path().generic_u8string();
            out[{path.begin(), path.end()}] = std::move(text);
        }
        return out;
    }

    bool startGitTests() {
        static const Folder home{"home"};
        std::ofstream{home.path / "config"} << "[user]\nname = Test Person\nemail = test@example.org\n"
                                               "[core]\nautocrlf = false\n[advice]\ndetachedHead = false\n";
        testEnvironment = wrap::environment();
        std::erase_if(testEnvironment, [](const auto& variable) {
            return variable.first.starts_with("GIT_") || variable.first == "XDG_CONFIG_HOME";
        });
        testEnvironment.emplace_back("GIT_CONFIG_GLOBAL", (home.path / "config").string());
        testEnvironment.emplace_back("GIT_CONFIG_NOSYSTEM", "1");
        testEnvironment.emplace_back("XDG_CONFIG_HOME", home.path.string());
        const auto found = wrap::findProgram("git", testEnvironment);
        if (!found) {
            std::cerr << "these tests need git in PATH\n";
            return false;
        }
        gitFile = *found;
        return true;
    }

    /// Runs each, and returns the exit code.
    int runTests(std::span<const std::pair<std::string_view, void (*)()>> tests) {
        for (const auto& [name, test] : tests)
            if (const std::string error = errorOf(test); !error.empty())
                check(false, std::format("{} threw: {}", name, error));
        std::cout << std::format("{} of {} checks passed\n", checks - failures, checks);
        return failures == 0 ? 0 : 1;
    }

} // export

} // namespace git_testing
