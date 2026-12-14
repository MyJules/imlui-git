// The half of a Source that asks the `git` program what there is. It only reads: git is kept from writing (even its
// index), asking, paging and running the programs a repository's config names, and the user's config doesn't change
// what it prints.
export module git.git_reader;

import std;

import git.commit_search;
import git.disk;
import git.messages;
import git.parse;
import git.path_text;
import git.pick_lines;
import git.queries;
import git.runner;
import git.source;
import git.text_pieces;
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
    Git m_git;

    struct WorkPatch {
        Diff diff;
        std::string text; ///< git's
        bool untracked = false;
    };
    /// workDiff() of git's `path`, with what it was made from.
    WorkPatch workPatch(const std::string& path, bool staged, const std::stop_token& stop);
    /// Whether there are so many untracked files that they are shown by folder.
    static bool manyUntracked(const std::vector<WorkFile>& files);
    /// The commit that has a stash's untracked files, "" when there is none or `id` isn't a stash.
    std::string untrackedOf(const std::string& id, std::size_t parents, const std::stop_token& stop);

private:
    struct Patch {
        std::string text;
        bool cut = false;
    };
    Patch patch(Arguments arguments, const std::stop_token& stop);
    /// What `command` and `revision` say changed in the file `path`, with the file it was renamed from if it was.
    Patch filePatch(const Arguments& command, const Arguments& revision, const std::string& path,
                    const std::stop_token& stop);
    WorkPatch untracked(const std::string& path, const std::stop_token& stop);
    /// Whether `git add` would run a filter on the file that isn't run here.
    bool lacksFilter(const std::string& path, const std::stop_token& stop);
};

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t maxPatch = 8 * 1024 * 1024; ///< what is read of a diff
constexpr std::ptrdiff_t maxUntracked = 1000;     ///< more are shown by folder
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
constexpr std::string_view labelOptions[] = {"--decorate=full", "--decorate-refs=HEAD",
                                             "--decorate-refs=refs/heads/", "--decorate-refs=refs/remotes/",
                                             "--decorate-refs=refs/tags/"};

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

GitReader::GitReader(fs::path folder, wrap::Environment environment)
    : m_git{std::move(folder), std::move(environment)} {}

Info GitReader::info(std::stop_token stop) {
    Info info = parseStatus(m_git.readText({"status", "--porcelain=v2", "--branch", "--ahead-behind", "--show-stash",
                                            "-z", "--untracked-files=no", "--ignore-submodules=all"},
                                           stop))
                    .info;
    const fs::path root = m_git.repository(stop).root;
    info.root = pathText(root);
    info.name = root.has_filename() ? pathText(root.filename()) : info.root;
    info.merging = merging(m_git, stop);
    info.rebasing = rebasing(m_git, stop);
    if (info.rebasing) {
        const RebaseState state = rebaseState(m_git, stop);
        info.step = state.step;
        info.steps = state.steps;
        if (state.branch.starts_with(branchRefs))
            info.rebased = cleanText(state.branch.substr(branchRefs.size()));
    }
    info.remotes = remotes(m_git, stop);
    return info;
}

std::vector<Commit> GitReader::log(const LogQuery& query, std::stop_token stop) {
    const int skip = std::max(0, query.skip), count = std::max(0, query.count);
    if (count == 0 || (query.stashes && !exists(m_git, "refs/stash", stop))) return {};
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
                                query.stashes       ? "refs/stash"
                                : query.ref.empty() ? "HEAD"
                                                    : query.ref,
                                "--"});
    if (!query.path.empty()) arguments.push_back(gitPath(query.path));

    CommitSearch search{query.search, skip, count};
    std::function<bool(std::string_view)> read;
    if (searches) read = [&](std::string_view more) { return search.read(more); };
    const wrap::Output output = m_git.read(std::move(arguments), stop, std::move(read));
    if (output.exitCode != 0 && !output.enough) {
        // HEAD may be a branch without commits yet.
        if (query.ref.empty() && m_git.read({"rev-parse", "--verify", "--quiet", "HEAD"}, stop).exitCode != 0)
            return {};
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
    CommitDetails details = parseCommit(m_git.readText(std::move(arguments), stop));
    if (const std::string untracked = untrackedOf(id, details.commit.parents.size(), stop); !untracked.empty()) {
        Arguments more{"show", "-z", "--raw", "--numstat", "--format="};
        append(more, diffOptions);
        append(more, Arguments{"--end-of-options", untracked, "--"});
        append(details.files, parseFiles(m_git.readText(std::move(more), stop)));
    }
    for (CommitFile& file : details.files) {
        file.path = shownPath(file.path);
        file.oldPath = shownPath(file.oldPath);
    }
    return details;
}

std::string GitReader::untrackedOf(const std::string& id, std::size_t parents, const std::stop_token& stop) {
    if (parents != 3) return {};
    const std::string third = m_git.readText(
        {"log", "-1", "--no-color", "--no-decorate", "--format=%H %s", "--end-of-options", id + "^3", "--"}, stop);
    const std::size_t end = third.find(' ');
    return third.substr(std::min(end, third.size())).starts_with(" untracked files on ") ? third.substr(0, end) : "";
}

GitReader::Patch GitReader::patch(Arguments arguments, const std::stop_token& stop) {
    Patch patch;
    const wrap::Output output = m_git.read(std::move(arguments), stop, [&](std::string_view more) {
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
    const std::vector<CommitFile> renamed =
        parseFiles(m_git.readText(arguments({"--raw", "-z", "--diff-filter=R"}, {}), stop));
    const auto from = std::ranges::find(renamed, path, &CommitFile::path);
    return from == renamed.end() ? alone : patch(arguments({"--patch"}, {from->oldPath, path}), stop);
}

Diff GitReader::commitDiff(const std::string& id, const std::string& path, std::stop_token stop) {
    Patch patch = filePatch({"show", "-m", "--first-parent", "--format="}, {"--end-of-options", commitName(id)},
                            gitPath(path), stop);
    if (patch.text.empty() && exists(m_git, id + "^3", stop))
        if (const std::string untracked = untrackedOf(id, 3, stop); !untracked.empty())
            patch = filePatch({"show", "--format="}, {"--end-of-options", untracked}, gitPath(path), stop);
    return parseDiff(patch.text, patch.cut);
}

bool GitReader::manyUntracked(const std::vector<WorkFile>& files) {
    return std::ranges::count(files, Change::Untracked, &WorkFile::unstaged) > maxUntracked;
}

std::vector<WorkFile> GitReader::status(std::stop_token stop) {
    std::vector<WorkFile> files = workFiles(m_git, Untracked::Each, stop);
    if (manyUntracked(files)) files = workFiles(m_git, Untracked::ByFolder, stop);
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
    const std::vector<std::string> names = parseNames(m_git.readText(std::move(list), stop));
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
    if (const fs::path link = fs::read_symlink(m_git.repository(stop).root / pathOf(path), ec); !ec)
        return {.diff = note("A link to " + pathText(link)), .text = {}};
    Arguments arguments{"diff", "--no-index", "--patch"};
    append(arguments, diffOptions);
    append(arguments, Arguments{"--", "/dev/null", "./" + path}); // "./": a file named "-" isn't the input
    Patch added = patch(std::move(arguments), stop);
    return {.diff = parseDiff(added.text, added.cut), .text = std::move(added.text), .untracked = true};
}

bool GitReader::lacksFilter(const std::string& path, const std::stop_token& stop) {
    const std::vector<std::string> says = parseNames(m_git.readText({"check-attr", "-z", "filter", "--", path}, stop));
    if (says.size() < 3 || says[2] == "unspecified" || says[2] == "unset") return false;
    return std::ranges::any_of(m_git.filtersOff(stop), [&](const auto& setting) {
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
    return parseRefs(m_git.readText(
        {"for-each-ref", std::format("--format={}", refFormat), "refs/heads", "refs/remotes", "refs/tags"}, stop));
}

LastCommit GitReader::lastCommit(std::stop_token stop) {
    LastCommit last;
    last.id = commitToAmend(m_git, stop);
    const auto fields = parseNames(
        m_git.readText({"log", "-1", "-z", "--no-color", "--no-decorate", "--format=tformat:%h%x00%B", last.id}, stop));
    if (!fields.empty()) last.shortId = fields[0];
    if (fields.size() > 1) last.message = cleanText(fields[1]);

    // One walk for all the branches; most often that is all.
    if (!m_git.readText({"rev-list", "--max-count=1", last.id, "--not", "--remotes"}, stop).empty()) return last;
    const auto shortName = [&](std::string_view ref) { return cleanText(ref.substr(remoteRefs.size())); };
    const std::string upstream{
        firstLine(m_git.read({"rev-parse", "--verify", "--quiet", "--symbolic-full-name", "@{upstream}"}, stop).out)};
    if (upstream.starts_with(remoteRefs) &&
        m_git.read({"merge-base", "--is-ancestor", last.id, upstream}, stop).exitCode == 0) {
        last.pushed = shortName(upstream);
        return last;
    }
    // "remotes/origin/main~2". It is fast, but goes by the commits' times, which may be wrong.
    std::string name = m_git.readText(
        {"name-rev", "--name-only", "--refs=refs/remotes/*", "--exclude=refs/remotes/*/HEAD", last.id}, stop);
    name = "refs/" + name.substr(0, name.find_first_of("~^\n"));
    if (!name.starts_with(remoteRefs))
        name = firstLine(m_git.readText(
            {"for-each-ref", "--count=1", "--format=%(refname)", "--contains=" + last.id, std::string{remoteRefs}},
            stop));
    if (name.starts_with(remoteRefs)) last.pushed = shortName(name);
    return last;
}

} // namespace git
