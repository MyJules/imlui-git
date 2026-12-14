// The half of a Source that asks the `git` program what there is. It only reads: git is kept from writing (even its
// index), asking, paging and running the programs a repository's config names, and the user's config doesn't change
// what it prints.
export module git.git_reader;

import std;

import git.parse;
import git.source;
import git.types;
import imlui.platform.utf8;
import wrap.process;

export namespace git {

class GitReader : public Source {
public:
    /// The repository around `folder`. It is looked for when it is first asked something: there may be none yet.
    GitReader(std::filesystem::path folder, wrap::Environment environment);

    Info info(std::stop_token stop) override;
    std::vector<Commit> log(const LogQuery& query, std::stop_token stop) override;
    CommitDetails commit(const std::string& id, std::stop_token stop) override;
    Diff commitDiff(const std::string& id, const std::string& path, std::stop_token stop) override;
    std::vector<WorkFile> status(std::stop_token stop) override;
    Diff workDiff(const std::string& path, bool staged, std::stop_token stop) override;
    std::vector<Ref> refs(std::stop_token stop) override;

protected:
    using Arguments = std::vector<std::string>;
    struct Repository {
        std::filesystem::path git; ///< the program
        std::filesystem::path root;
        std::filesystem::path own; ///< the folder git keeps this work tree's state in
    };

    Repository repository(const std::stop_token& stop);
    /// Runs git at the repository's root. `read`: wrap::Program's.
    wrap::Output run(Arguments arguments, const std::stop_token& stop, std::function<bool(std::string_view)> read = {});
    /// All it prints; throws the error it gave.
    std::string text(Arguments arguments, const std::stop_token& stop);
    /// Whether git waits for a merge's commit.
    bool merging(const std::stop_token& stop);
    /// The work tree's files, with git's paths. `untracked`: all, normal (by folder) or no.
    std::vector<WorkFile> workFiles(std::string_view untracked, const std::stop_token& stop);
    /// The names of the remotes.
    std::vector<std::string> remotes(const std::stop_token& stop);

    /// git's `path` as text for the app, and back.
    std::string shown(std::string path);
    std::string bytes(const std::string& path);

    template <class Texts>
    static void append(Arguments& to, const Texts& texts) {
        for (const auto& text : texts)
            to.emplace_back(text);
    }

private:
    struct Patch {
        std::string text;
        bool cut = false;
    };
    /// `arguments` as they are.
    wrap::Output runIn(const Repository& at, Arguments arguments, wrap::Environment environment,
                       const std::stop_token& stop, std::function<bool(std::string_view)> read = {});
    /// The environment for a command that reads the work tree's files: the filters the repository's config names don't
    /// run in it. Asked for each time, as the config may change.
    wrap::Environment withoutFilters(const Repository& at, const std::stop_token& stop);
    Patch patch(Arguments arguments, const std::stop_token& stop);
    /// What `command` and `revision` say changed in the file `path`, with the file it was renamed from if it was.
    Patch filePatch(const Arguments& command, const Arguments& revision, const std::string& path,
                    const std::stop_token& stop);
    Diff untracked(const std::string& path, const std::stop_token& stop);

    const std::filesystem::path m_folder;
    const wrap::Environment m_environment;
    std::mutex m_mutex;
    std::optional<Repository> m_repository;
    std::map<std::string, std::string> m_paths; ///< those that aren't valid UTF-8, by how they are shown
};

/// git's bytes as the path of a file.
[[nodiscard]] std::filesystem::path pathOf(std::string_view bytes);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t maxPatch = 8 * 1024 * 1024; ///< what is read of a diff
constexpr std::ptrdiff_t maxUntracked = 1000;     ///< more are shown by folder

/// Settings that keep git from running programs, writing, or printing by the user's taste.
constexpr std::string_view settings[] = {
    "core.quotePath=false",
    "core.fsmonitor=false",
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

/// For every diff. Uncommitted work in a submodule isn't looked for: git would run in it, by its own config.
constexpr std::string_view diffOptions[] = {
    "--no-color",
    "--no-ext-diff",
    "--no-textconv",
    "--find-renames",
    "-O/dev/null",
    "--submodule=short",
    "--ignore-submodules=dirty",
    "--src-prefix=a/",
    "--dst-prefix=b/",
    "--unified=3",
    "--inter-hunk-context=0",
};

/// For the labels of commits: the same names refs() has.
constexpr std::string_view labelOptions[] = {"--decorate=full", "--decorate-refs=HEAD", "--decorate-refs=refs/heads/",
                                             "--decorate-refs=refs/remotes/", "--decorate-refs=refs/tags/"};

/// The GIT_ variables kept: how git and its config are found. The others say which repository, or what to run.
constexpr std::string_view keptVariables[] = {"GIT_EXEC_PATH",           "GIT_CONFIG_GLOBAL",
                                              "GIT_CONFIG_SYSTEM",       "GIT_CONFIG_NOSYSTEM",
                                              "GIT_CEILING_DIRECTORIES", "GIT_DISCOVERY_ACROSS_FILESYSTEM"};

wrap::Environment cleanEnvironment(wrap::Environment environment) {
    std::erase_if(environment, [](const auto& variable) {
        std::string name;
        for (const char c : variable.first)
            name += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        return name == "LC_ALL" || name == "LANGUAGE" ||
               (name.starts_with("GIT_") && !std::ranges::contains(keptVariables, name));
    });
    environment.emplace_back("LC_ALL", "C"); // its messages are read
    environment.emplace_back("GIT_TERMINAL_PROMPT", "0");
    // A partial clone must not fetch what it lacks: that writes, and runs what the remote's address names.
    environment.emplace_back("GIT_NO_LAZY_FETCH", "1");
    environment.emplace_back("GIT_ALLOW_PROTOCOL", "none");
    return environment;
}

std::string pathText(const fs::path& path) {
    const std::u8string text = path.generic_u8string();
    return imlui::platform::repairUtf8(std::string{text.begin(), text.end()});
}

std::string commitName(const std::string& id) { return (id.empty() ? "HEAD" : id) + "^{commit}"; }

DiffLine noteLine(std::string text) {
    DiffLine line;
    line.kind = LineKind::Note;
    line.text = std::move(text);
    return line;
}

Diff note(std::string text) {
    Diff diff;
    diff.lines.push_back(noteLine(std::move(text)));
    return diff;
}

} // namespace

fs::path pathOf(std::string_view bytes) {
#if defined(_WIN32)
    return fs::path{std::u8string{bytes.begin(), bytes.end()}};
#else
    return fs::path{bytes};
#endif
}

GitReader::GitReader(fs::path folder, wrap::Environment environment)
    : m_folder{std::move(folder)}, m_environment{cleanEnvironment(std::move(environment))} {}

GitReader::Repository GitReader::repository(const std::stop_token& stop) {
    const std::scoped_lock lock{m_mutex};
    if (m_repository) return *m_repository;

    const auto program = wrap::findProgram("git", m_environment);
    if (!program) throw std::runtime_error{"git isn't installed, or isn't in PATH"};

    const wrap::Output top = runIn({.git = *program, .root = m_folder, .own = {}},
                                   {"rev-parse", "--show-toplevel", "--absolute-git-dir"}, m_environment, stop);
    if (top.exitCode != 0) {
        if (top.err.contains("not a git repository"))
            throw std::runtime_error{pathText(m_folder) + " isn't in a git repository"};
        if (top.err.contains("must be run in a work tree"))
            throw std::runtime_error{"This repository has no work tree: it is a bare one, or the .git folder itself"};
        throw std::runtime_error{errorText(top.err)};
    }
    std::string_view folders = top.out;
    if (folders.ends_with('\n')) folders.remove_suffix(1);
    const std::size_t line = folders.rfind('\n');
    m_repository = {.git = *program, .root = pathOf(folders.substr(0, line)), .own = pathOf(folders.substr(line + 1))};
    return *m_repository;
}

wrap::Output GitReader::runIn(const Repository& at, Arguments arguments, wrap::Environment environment,
                              const std::stop_token& stop, std::function<bool(std::string_view)> read) {
    std::error_code ec;
    if (!fs::is_directory(at.root, ec)) throw std::runtime_error{"There is no folder " + pathText(at.root)};
    wrap::Output output = wrap::run({.file = at.git,
                                     .arguments = std::move(arguments),
                                     .folder = at.root,
                                     .environment = std::move(environment),
                                     .read = std::move(read),
                                     .readError = {}},
                                    stop);
    if (output.stopped) throw std::runtime_error{"Stopped"};
    return output;
}

wrap::Environment GitReader::withoutFilters(const Repository& at, const std::stop_token& stop) {
    const wrap::Output filters =
        runIn(at, {"config", "-z", "--show-scope", "--get-regexp", "^filter\\."}, m_environment, stop);
    if (filters.exitCode > 1) throw std::runtime_error{errorText(filters.err)}; // 1: there are none
    // In the environment rather than with `-c`: a driver's name may hold a `=`.
    const auto safe = safeFilters(filters.out);
    wrap::Environment environment = m_environment;
    environment.emplace_back("GIT_CONFIG_COUNT", std::to_string(safe.size()));
    for (std::size_t i = 0; i < safe.size(); ++i) {
        environment.emplace_back(std::format("GIT_CONFIG_KEY_{}", i), safe[i].first);
        environment.emplace_back(std::format("GIT_CONFIG_VALUE_{}", i), safe[i].second);
    }
    return environment;
}

wrap::Output GitReader::run(Arguments arguments, const std::stop_token& stop,
                            std::function<bool(std::string_view)> read) {
    const Repository at = repository(stop);
    const bool readsFiles = arguments.front() == "status" || arguments.front() == "diff";
    Arguments all{"--no-pager", "--no-optional-locks", "--literal-pathspecs"};
    for (const std::string_view setting : settings) {
        all.emplace_back("-c");
        all.emplace_back(setting);
    }
    append(all, arguments);
    return runIn(at, std::move(all), readsFiles ? withoutFilters(at, stop) : m_environment, stop, std::move(read));
}

std::string GitReader::text(Arguments arguments, const std::stop_token& stop) {
    wrap::Output output = run(std::move(arguments), stop);
    if (output.exitCode != 0) throw std::runtime_error{errorText(output.err)};
    return std::move(output.out);
}

std::string GitReader::shown(std::string path) {
    if (imlui::platform::validUtf8(path)) return path;
    std::string text = imlui::platform::repairUtf8(path);
    const std::scoped_lock lock{m_mutex};
    m_paths[text] = std::move(path);
    return text;
}

std::string GitReader::bytes(const std::string& path) {
    const std::scoped_lock lock{m_mutex};
    const auto found = m_paths.find(path);
    return found != m_paths.end() ? found->second : path;
}

Info GitReader::info(std::stop_token stop) {
    Info info = parseStatus(text({"status", "--porcelain=v2", "--branch", "--ahead-behind", "-z",
                                  "--untracked-files=no", "--ignore-submodules=all"},
                                 stop))
                    .info;
    const fs::path root = repository(stop).root;
    info.root = pathText(root);
    info.name = root.has_filename() ? pathText(root.filename()) : info.root;
    info.merging = merging(stop);
    info.remotes = remotes(stop);
    return info;
}

bool GitReader::merging(const std::stop_token& stop) {
    std::error_code ec;
    return fs::exists(repository(stop).own / "MERGE_HEAD", ec);
}

std::vector<std::string> GitReader::remotes(const std::stop_token& stop) {
    std::vector<std::string> names;
    for (const auto line : std::views::split(text({"remote"}, stop), '\n'))
        if (!line.empty()) names.push_back(cleanText(std::string_view{line}));
    return names;
}

std::vector<Commit> GitReader::log(const LogQuery& query, std::stop_token stop) {
    const int skip = std::max(0, query.skip), count = std::max(0, query.count);
    if (count == 0) return {};
    const bool searches = !query.search.empty();
    Arguments arguments{"log", "-z", "--no-color", std::format("--format={}", searches ? searchFormat : commitFormat)};
    append(arguments, labelOptions);
    if (!searches) {
        arguments.push_back(std::format("--skip={}", skip));
        arguments.push_back(std::format("--max-count={}", count));
    }
    append(arguments, Arguments{"--end-of-options", query.ref.empty() ? "HEAD" : query.ref, "--"});
    if (!query.path.empty()) arguments.push_back(bytes(query.path));

    CommitSearch search{query.search, skip, count};
    std::function<bool(std::string_view)> read;
    if (searches) read = [&](std::string_view more) { return search.read(more); };
    const wrap::Output output = run(std::move(arguments), stop, std::move(read));
    if (output.exitCode != 0 && !output.enough) {
        // HEAD may be a branch without commits yet.
        if (query.ref.empty() && run({"rev-parse", "--verify", "--quiet", "HEAD"}, stop).exitCode != 0) return {};
        throw std::runtime_error{errorText(output.err)};
    }
    return searches ? std::move(search.found()) : parseLog(output.out);
}

CommitDetails GitReader::commit(const std::string& id, std::stop_token stop) {
    Arguments arguments{
        "show", "-z", "-m", "--first-parent", "--raw", "--numstat", std::format("--format={}", detailsFormat)};
    append(arguments, labelOptions);
    append(arguments, diffOptions);
    append(arguments, Arguments{"--end-of-options", commitName(id), "--"});
    CommitDetails details = parseCommit(text(std::move(arguments), stop));
    for (CommitFile& file : details.files) {
        file.path = shown(std::move(file.path));
        file.oldPath = shown(std::move(file.oldPath));
    }
    return details;
}

GitReader::Patch GitReader::patch(Arguments arguments, const std::stop_token& stop) {
    Patch patch;
    const wrap::Output output = run(std::move(arguments), stop, [&](std::string_view more) {
        patch.text += more.substr(0, maxPatch - patch.text.size());
        return patch.text.size() < maxPatch;
    });
    // 1: --no-index found differences.
    if (!output.enough && output.exitCode > 1) throw std::runtime_error{errorText(output.err)};
    patch.cut = output.enough;
    return patch;
}

GitReader::Patch GitReader::filePatch(const Arguments& command, const Arguments& revision, const std::string& path,
                                      const std::stop_token& stop) {
    const auto arguments = [&](const Arguments& format, const Arguments& paths) {
        Arguments all = command;
        append(all, format);
        append(all, diffOptions);
        append(all, revision);
        all.emplace_back("--");
        append(all, paths);
        return all;
    };
    Patch alone = patch(arguments({"--patch"}, {path}), stop);
    if (!addsFile(alone.text)) return alone;
    // Asked for one path git can't see a rename, so one is looked for among all that changed.
    const std::vector<CommitFile> renamed = parseFiles(text(arguments({"--raw", "-z", "--diff-filter=R"}, {}), stop));
    const auto from = std::ranges::find(renamed, path, &CommitFile::path);
    return from == renamed.end() ? alone : patch(arguments({"--patch"}, {from->oldPath, path}), stop);
}

Diff GitReader::commitDiff(const std::string& id, const std::string& path, std::stop_token stop) {
    const Patch patch = filePatch({"show", "-m", "--first-parent", "--format="}, {"--end-of-options", commitName(id)},
                                  bytes(path), stop);
    return parseDiff(patch.text, patch.cut);
}

std::vector<WorkFile> GitReader::workFiles(std::string_view untracked, const std::stop_token& stop) {
    return parseStatus(text({"status", "--porcelain=v2", "-z", "--find-renames", "--ignore-submodules=dirty",
                             std::format("--untracked-files={}", untracked)},
                            stop))
        .files;
}

std::vector<WorkFile> GitReader::status(std::stop_token stop) {
    std::vector<WorkFile> files = workFiles("all", stop);
    if (std::ranges::count(files, Change::Untracked, &WorkFile::unstaged) > maxUntracked)
        files = workFiles("normal", stop);
    for (WorkFile& file : files) {
        file.path = shown(std::move(file.path));
        file.oldPath = shown(std::move(file.oldPath));
    }
    return files;
}

Diff GitReader::untracked(const std::string& path, const std::stop_token& stop) {
    const bool folder = path.ends_with('/');
    Arguments list{"ls-files", "-z", "--others"};
    if (folder) list.emplace_back("--exclude-standard");
    append(list, Arguments{"--", path});
    const std::vector<std::string> names = parseNames(text(std::move(list), stop));
    if (names.empty()) return {}; // it isn't changed, or gone meanwhile
    if (folder) {
        if (names.front() == path) return note("Another git repository");
        const std::size_t shown = DiffLimits{}.lines;
        Diff files;
        files.truncated = names.size() > shown;
        for (const std::string& name : names | std::views::take(shown))
            files.lines.push_back(noteLine(cleanText(name)));
        return files;
    }
    // git would look into the folder a link leads to.
    std::error_code ec;
    if (const fs::path link = fs::read_symlink(repository(stop).root / pathOf(path), ec); !ec)
        return note("A link to " + pathText(link));
    Arguments arguments{"diff", "--no-index", "--patch"};
    append(arguments, diffOptions);
    append(arguments, Arguments{"--", "/dev/null", "./" + path}); // "./": a file named "-" isn't the input
    const Patch added = patch(std::move(arguments), stop);
    return parseDiff(added.text, added.cut);
}

Diff GitReader::workDiff(const std::string& path, bool staged, std::stop_token stop) {
    const std::string file = bytes(path);
    // --ours: a file in conflict is compared with our side.
    const Patch changed = filePatch({"diff", staged ? "--cached" : "--ours"}, {}, file, stop);
    if (changed.text.empty() && !staged) return untracked(file, stop);
    Diff diff = parseDiff(changed.text, changed.cut);
    if (!staged && diff.lines.empty() && changed.text.starts_with("* Unmerged path"))
        return note("In conflict: our side has no such file, or the file is as our side has it");
    return diff;
}

std::vector<Ref> GitReader::refs(std::stop_token stop) {
    return parseRefs(
        text({"for-each-ref", std::format("--format={}", refFormat), "refs/heads", "refs/remotes", "refs/tags"}, stop));
}

} // namespace git
