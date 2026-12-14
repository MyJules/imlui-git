// The half of a Source that asks the `git` program what there is. It only reads: git is kept from writing (even its
// index), asking, paging and running the programs a repository's config names, and the user's config doesn't change
// what it prints.
export module git.git_reader;

import std;

import git.parse;
import git.path_text;
import git.pick_lines;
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
    LastCommit lastCommit(std::stop_token stop) override;

protected:
    using Arguments = std::vector<std::string>;
    struct Repository {
        std::filesystem::path git; ///< the program
        std::filesystem::path root;
        std::filesystem::path own; ///< the folder git keeps this work tree's state in
        /// Options that name the two, "" where git finds them from `root` by itself.
        Arguments named{};
    };

    Repository repository(const std::stop_token& stop);
    /// Runs git at the repository's root. `read`: wrap::Program's.
    wrap::Output run(Arguments arguments, const std::stop_token& stop, std::function<bool(std::string_view)> read = {});
    /// All it prints; throws the error it gave.
    std::string text(Arguments arguments, const std::stop_token& stop);
    /// Whether git waits for a merge's commit.
    bool merging(const std::stop_token& stop);
    bool rebasing(const std::stop_token& stop = {});
    struct RebaseState {
        std::string branch; ///< the ref's whole name
        int step = 0, steps = 0;
    };
    /// Of the rebase that waits.
    RebaseState rebaseState(const std::stop_token& stop);
    /// Whether `revision` names a commit.
    bool exists(const std::string& revision, const std::stop_token& stop = {});
    /// The commit an amend would replace; throws when one isn't to be made now.
    std::string commitToAmend(const std::stop_token& stop);
    struct WorkPatch {
        Diff diff;
        std::string text; ///< git's
        bool untracked = false;
    };
    /// workDiff() of git's `path`, with what it was made from.
    WorkPatch workPatch(const std::string& path, bool staged, const std::stop_token& stop);
    /// The work tree's files, with git's paths. `untracked`: all, normal (by folder) or no.
    std::vector<WorkFile> workFiles(std::string_view untracked, const std::stop_token& stop);
    /// Whether there are so many untracked files that they are shown by folder.
    static bool manyUntracked(const std::vector<WorkFile>& files);
    /// The commit that has a stash's untracked files, "" when there is none or `id` isn't a stash.
    std::string untrackedOf(const std::string& id, std::size_t parents, const std::stop_token& stop);
    /// The names of the remotes.
    std::vector<std::string> remotes(const std::stop_token& stop);


    template <class To, class Texts>
    static void append(To& to, const Texts& texts) {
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
    WorkPatch untracked(const std::string& path, const std::stop_token& stop);
    /// The settings of withoutFilters().
    std::vector<std::pair<std::string, std::string>> filtersOff(const Repository& at, const std::stop_token& stop);
    /// Whether `git add` would run a filter on the file that isn't run here.
    bool lacksFilter(const std::string& path, const std::stop_token& stop);

    const std::filesystem::path m_folder;
    const wrap::Environment m_environment;
    std::mutex m_mutex;
    std::optional<Repository> m_repository;
};

/// git's bytes as the path of a file, and back.
[[nodiscard]] std::filesystem::path pathOf(std::string_view bytes);
[[nodiscard]] std::string textOf(const std::filesystem::path& path);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t maxPatch = 8 * 1024 * 1024; ///< what is read of a diff
constexpr std::ptrdiff_t maxUntracked = 1000;     ///< more are shown by folder
constexpr std::pair oldestGit{2, 31};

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

/// The first word of a file of git's own, "" without one.
std::string wordIn(const fs::path& file) {
    std::string word;
    std::ifstream{file, std::ios::binary} >> word;
    return word;
}
int numberIn(const fs::path& file) {
    int number = 0;
    std::ifstream{file, std::ios::binary} >> number;
    return number;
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

std::string_view firstLine(std::string_view text) { return text.substr(0, text.find('\n')); }

} // namespace

fs::path pathOf(std::string_view bytes) {
#if defined(_WIN32)
    return fs::path{std::u8string{bytes.begin(), bytes.end()}};
#else
    return fs::path{bytes};
#endif
}

std::string textOf(const fs::path& path) {
#if defined(_WIN32)
    const std::u8string text = path.generic_u8string();
    return {text.begin(), text.end()};
#else
    return path.native();
#endif
}

GitReader::GitReader(fs::path folder, wrap::Environment environment)
    : m_folder{std::move(folder)}, m_environment{cleanEnvironment(std::move(environment))} {}

GitReader::Repository GitReader::repository(const std::stop_token& stop) {
    const std::scoped_lock lock{m_mutex};
    if (m_repository) return *m_repository;

    const auto program = wrap::findProgram("git", m_environment);
    if (!program) throw std::runtime_error{"git isn't installed, or isn't in PATH"};

    Repository found{.git = *program, .root = m_folder, .own = {}, .named = {}};
    const auto ask = [&](Arguments arguments) { return runIn(found, std::move(arguments), m_environment, stop); };
    // An older one doesn't know GIT_CONFIG_COUNT, and would run the filters that a repository's config names.
    if (const wrap::Output version = ask({"version"}); parseVersion(version.out) < oldestGit)
        throw std::runtime_error{std::format("This needs git {}.{} or newer, and there is {}", oldestGit.first,
                                             oldestGit.second, cleanText(firstLine(version.out)))};
    // One by one: a folder's name may have a newline in it.
    const wrap::Output top = ask({"rev-parse", "--show-toplevel"});
    if (top.exitCode != 0) {
        if (top.err.contains("not a git repository"))
            throw std::runtime_error{pathText(m_folder) + " isn't in a git repository"};
        if (top.err.contains("must be run in a work tree"))
            throw std::runtime_error{"This repository has no work tree: it is a bare one, or the .git folder itself"};
        throw std::runtime_error{errorText(top.err)};
    }
    const auto folder = [](const wrap::Output& output) {
        return pathOf(std::string_view{output.out}.substr(0, output.out.size() - (output.out.ends_with('\n') ? 1 : 0)));
    };
    found.own = folder(ask({"rev-parse", "--absolute-git-dir"}));
    found.root = folder(top);
    if (found.root != m_folder) {
        // With core.worktree the files may be where git finds no repository, or another one.
        const wrap::Output there = ask({"rev-parse", "--absolute-git-dir"});
        if (there.exitCode != 0 || folder(there) != found.own)
            found.named = {"--git-dir=" + textOf(found.own), "--work-tree=" + textOf(found.root)};
    }
    m_repository = std::move(found);
    return *m_repository;
}

wrap::Output GitReader::runIn(const Repository& at, Arguments arguments, wrap::Environment environment,
                              const std::stop_token& stop, std::function<bool(std::string_view)> read) {
    std::error_code ec;
    if (!fs::is_directory(at.root, ec)) throw std::runtime_error{"There is no folder " + pathText(at.root)};
    arguments.insert_range(arguments.begin(), at.named);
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

std::vector<std::pair<std::string, std::string>> GitReader::filtersOff(const Repository& at,
                                                                       const std::stop_token& stop) {
    const wrap::Output filters =
        runIn(at, {"config", "-z", "--show-scope", "--get-regexp", "^filter\\."}, m_environment, stop);
    if (filters.exitCode > 1) throw std::runtime_error{errorText(filters.err)}; // 1: there are none
    return safeFilters(filters.out);
}

wrap::Environment GitReader::withoutFilters(const Repository& at, const std::stop_token& stop) {
    // In the environment rather than with `-c`: a driver's name may hold a `=`.
    const auto safe = filtersOff(at, stop);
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


Info GitReader::info(std::stop_token stop) {
    Info info = parseStatus(text({"status", "--porcelain=v2", "--branch", "--ahead-behind", "--show-stash", "-z",
                                  "--untracked-files=no", "--ignore-submodules=all"},
                                 stop))
                    .info;
    const fs::path root = repository(stop).root;
    info.root = pathText(root);
    info.name = root.has_filename() ? pathText(root.filename()) : info.root;
    info.merging = merging(stop);
    info.rebasing = rebasing(stop);
    if (info.rebasing) {
        const RebaseState state = rebaseState(stop);
        info.step = state.step;
        info.steps = state.steps;
        if (constexpr std::string_view heads = "refs/heads/"; state.branch.starts_with(heads))
            info.rebased = cleanText(state.branch.substr(heads.size()));
    }
    info.remotes = remotes(stop);
    return info;
}

bool GitReader::merging(const std::stop_token& stop) {
    std::error_code ec;
    return fs::exists(repository(stop).own / "MERGE_HEAD", ec);
}

bool GitReader::rebasing(const std::stop_token& stop) {
    const fs::path own = repository(stop).own;
    std::error_code ec;
    // `git am` uses the second one too.
    return fs::exists(own / "rebase-merge", ec) ||
           (fs::exists(own / "rebase-apply", ec) && !fs::exists(own / "rebase-apply" / "applying", ec));
}

GitReader::RebaseState GitReader::rebaseState(const std::stop_token& stop) {
    const fs::path own = repository(stop).own, folder = own / "rebase-merge", older = own / "rebase-apply";
    if (std::string branch = wordIn(folder / "head-name"); !branch.empty())
        return {std::move(branch), numberIn(folder / "msgnum"), numberIn(folder / "end")};
    return {wordIn(older / "head-name"), numberIn(older / "next"), numberIn(older / "last")}; // with --apply
}

bool GitReader::exists(const std::string& revision, const std::stop_token& stop) {
    return run({"rev-parse", "--verify", "--quiet", "--end-of-options", revision + "^{commit}"}, stop).exitCode == 0;
}

std::vector<std::string> GitReader::remotes(const std::stop_token& stop) {
    std::vector<std::string> names;
    for (const auto line : std::views::split(text({"remote"}, stop), '\n'))
        if (!line.empty()) names.push_back(cleanText(std::string_view{line}));
    return names;
}

std::vector<Commit> GitReader::log(const LogQuery& query, std::stop_token stop) {
    const int skip = std::max(0, query.skip), count = std::max(0, query.count);
    if (count == 0 || (query.stashes && !exists("refs/stash", stop))) return {};
    const bool searches = !query.search.empty();
    Arguments arguments{"log", "-z", "--no-color", std::format("--format={}", searches ? searchFormat : commitFormat)};
    append(arguments, labelOptions);
    if (!searches) {
        arguments.push_back(std::format("--skip={}", skip));
        arguments.push_back(std::format("--max-count={}", count));
    }
    // git keeps them as one ref's earlier values.
    if (query.stashes) arguments.emplace_back("--walk-reflogs");
    append(arguments, Arguments{"--end-of-options",
                                query.stashes ? "refs/stash"
                                : query.ref.empty() ? "HEAD"
                                                    : query.ref,
                                "--"});
    if (!query.path.empty()) arguments.push_back(gitPath(query.path));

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
    if (const std::string untracked = untrackedOf(id, details.commit.parents.size(), stop); !untracked.empty()) {
        Arguments more{"show", "-z", "--raw", "--numstat", "--format="};
        append(more, diffOptions);
        append(more, Arguments{"--end-of-options", untracked, "--"});
        append(details.files, parseFiles(text(std::move(more), stop)));
    }
    for (CommitFile& file : details.files) {
        file.path = shownPath(file.path);
        file.oldPath = shownPath(file.oldPath);
    }
    return details;
}

std::string GitReader::untrackedOf(const std::string& id, std::size_t parents, const std::stop_token& stop) {
    if (parents != 3) return {};
    const std::string third = text({"log", "-1", "--no-color", "--no-decorate", "--format=%H %s", "--end-of-options",
                                    id + "^3", "--"}, stop);
    const std::size_t end = third.find(' ');
    return third.substr(std::min(end, third.size())).starts_with(" untracked files on ") ? third.substr(0, end) : "";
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
    Patch patch = filePatch({"show", "-m", "--first-parent", "--format="}, {"--end-of-options", commitName(id)},
                            gitPath(path), stop);
    if (patch.text.empty() && exists(id + "^3", stop))
        if (const std::string untracked = untrackedOf(id, 3, stop); !untracked.empty())
            patch = filePatch({"show", "--format="}, {"--end-of-options", untracked}, gitPath(path), stop);
    return parseDiff(patch.text, patch.cut);
}

std::vector<WorkFile> GitReader::workFiles(std::string_view untracked, const std::stop_token& stop) {
    return parseStatus(text({"status", "--porcelain=v2", "-z", "--find-renames", "--ignore-submodules=dirty",
                             std::format("--untracked-files={}", untracked)},
                            stop))
        .files;
}

bool GitReader::manyUntracked(const std::vector<WorkFile>& files) {
    return std::ranges::count(files, Change::Untracked, &WorkFile::unstaged) > maxUntracked;
}

std::vector<WorkFile> GitReader::status(std::stop_token stop) {
    std::vector<WorkFile> files = workFiles("all", stop);
    if (manyUntracked(files)) files = workFiles("normal", stop);
    for (WorkFile& file : files) {
        file.path = shownPath(file.path);
        file.oldPath = shownPath(file.oldPath);
    }
    return files;
}

GitReader::WorkPatch GitReader::untracked(const std::string& path, const std::stop_token& stop) {
    const bool folder = path.ends_with('/');
    Arguments list{"ls-files", "-z", "--others"};
    if (folder) list.emplace_back("--exclude-standard");
    append(list, Arguments{"--", path});
    const std::vector<std::string> names = parseNames(text(std::move(list), stop));
    if (names.empty()) return {}; // it isn't changed, or gone meanwhile
    if (folder) {
        if (names.front() == path) return {.diff = note("Another git repository"), .text = {}};
        const std::size_t shown = DiffLimits{}.lines;
        Diff files;
        files.truncated = names.size() > shown;
        for (const std::string& name : names | std::views::take(shown))
            files.lines.push_back(noteLine(cleanText(name)));
        return {.diff = std::move(files), .text = {}};
    }
    // git would look into the folder a link leads to.
    std::error_code ec;
    if (const fs::path link = fs::read_symlink(repository(stop).root / pathOf(path), ec); !ec)
        return {.diff = note("A link to " + pathText(link)), .text = {}};
    Arguments arguments{"diff", "--no-index", "--patch"};
    append(arguments, diffOptions);
    append(arguments, Arguments{"--", "/dev/null", "./" + path}); // "./": a file named "-" isn't the input
    Patch added = patch(std::move(arguments), stop);
    return {.diff = parseDiff(added.text, added.cut), .text = std::move(added.text), .untracked = true};
}

bool GitReader::lacksFilter(const std::string& path, const std::stop_token& stop) {
    const std::vector<std::string> says = parseNames(text({"check-attr", "-z", "filter", "--", path}, stop));
    if (says.size() < 3 || says[2] == "unspecified" || says[2] == "unset") return false;
    return std::ranges::any_of(filtersOff(repository(stop), stop), [&](const auto& setting) {
        return setting.first == std::format("filter.{}.clean", says[2]) ||
               setting.first == std::format("filter.{}.process", says[2]);
    });
}

GitReader::WorkPatch GitReader::workPatch(const std::string& path, bool staged, const std::stop_token& stop) {
    // --ours: a file in conflict is compared with our side.
    Patch changed = filePatch({"diff", "--full-index", staged ? "--cached" : "--ours"}, {}, path, stop);
    WorkPatch work;
    if (changed.text.empty() && !staged)
        work = untracked(path, stop);
    else
        work = {.diff = parseDiff(changed.text, changed.cut), .text = std::move(changed.text)};
    if (!staged && work.diff.lines.empty() && work.text.starts_with("* Unmerged path"))
        work.diff = note("In conflict: our side has no such file, or the file is as our side has it");
    if (!work.diff.truncated) work.diff.stamp = patchStamp(work.text, staged);
    // What is shown isn't what would be staged then.
    if (!staged && !work.diff.stamp.empty() && lacksFilter(path, stop)) work.diff.stamp.clear();
    return work;
}

Diff GitReader::workDiff(const std::string& path, bool staged, std::stop_token stop) {
    return workPatch(gitPath(path), staged, stop).diff;
}

std::vector<Ref> GitReader::refs(std::stop_token stop) {
    return parseRefs(
        text({"for-each-ref", std::format("--format={}", refFormat), "refs/heads", "refs/remotes", "refs/tags"}, stop));
}

std::string GitReader::commitToAmend(const std::stop_token& stop) {
    const std::string head{firstLine(run({"rev-parse", "--verify", "--quiet", "HEAD^{commit}"}, stop).out)};
    if (head.empty()) throw std::runtime_error{"There is no commit yet"};
    if (merging(stop)) throw std::runtime_error{"A merge isn't finished: commit it first, or abort it"};
    if (exists("CHERRY_PICK_HEAD", stop))
        throw std::runtime_error{"A cherry-pick isn't finished: continue it in a terminal"};
    if (exists("REVERT_HEAD", stop)) throw std::runtime_error{"A revert isn't finished: continue it in a terminal"};
    if (rebasing(stop)) {
        // Fine where git has stopped for just that. In a conflict the last commit isn't the one it has stopped at.
        std::string edited;
        std::ifstream{repository(stop).own / "rebase-merge" / "amend"} >> edited;
        if (edited != head) throw std::runtime_error{"A rebase isn't finished: continue it first, or abort it"};
    }
    return head;
}

LastCommit GitReader::lastCommit(std::stop_token stop) {
    LastCommit last;
    last.id = commitToAmend(stop);
    const auto fields = parseNames(
        text({"log", "-1", "-z", "--no-color", "--no-decorate", "--format=tformat:%h%x00%B", last.id}, stop));
    if (!fields.empty()) last.shortId = fields[0];
    if (fields.size() > 1) last.message = cleanText(fields[1]);

    // One walk for all the branches; most often that is all.
    if (!text({"rev-list", "--max-count=1", last.id, "--not", "--remotes"}, stop).empty()) return last;
    constexpr std::string_view remoteRefs = "refs/remotes/";
    const auto shortName = [&](std::string_view ref) { return cleanText(ref.substr(remoteRefs.size())); };
    const std::string upstream{
        firstLine(run({"rev-parse", "--verify", "--quiet", "--symbolic-full-name", "@{upstream}"}, stop).out)};
    if (upstream.starts_with(remoteRefs) &&
        run({"merge-base", "--is-ancestor", last.id, upstream}, stop).exitCode == 0) {
        last.pushed = shortName(upstream);
        return last;
    }
    // "remotes/origin/main~2". It is fast, but goes by the commits' times, which may be wrong.
    std::string name =
        text({"name-rev", "--name-only", "--refs=refs/remotes/*", "--exclude=refs/remotes/*/HEAD", last.id}, stop);
    name = "refs/" + name.substr(0, name.find_first_of("~^\n"));
    if (!name.starts_with(remoteRefs))
        name = firstLine(
            text({"for-each-ref", "--count=1", "--format=%(refname)", "--contains=" + last.id, std::string{remoteRefs}},
                 stop));
    if (name.starts_with(remoteRefs)) last.pushed = shortName(name);
    return last;
}

} // namespace git
