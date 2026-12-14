// What changed in one file, as lines to show and as the patch they were made from.
export module git.file_diffs;

import std;

import git.disk;
import git.messages;
import git.parse;
import git.path_text;
import git.pick_lines;
import git.queries;
import git.runner;
import git.types;
import imlui.platform.utf8;
import wrap.process;

export namespace git {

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

/// What names the commit `id`, or HEAD's for "", and nothing that isn't a commit.
[[nodiscard]] std::string commitRevision(const std::string& id);

/// What the commit changed in `path`, against its first parent. Of a stash also in an untracked file.
[[nodiscard]] Diff commitDiff(Git& git, const std::string& id, const std::string& path, const std::stop_token& stop);

struct WorkPatch {
    Diff diff;
    std::string text; ///< git's
    bool untracked = false;
};
/// What is staged in `path`, or what isn't yet. An untracked file is all added. `path` is git's.
[[nodiscard]] WorkPatch workPatch(Git& git, const std::string& path, Section section, const std::stop_token& stop = {});

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t maxPatch = 8 * 1024 * 1024; ///< what is read of a diff

struct Patch {
    std::string text;
    bool cut = false;
};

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

Patch patchOf(Git& git, Arguments arguments, const std::stop_token& stop) {
    Patch patch;
    const wrap::Output output = git.read(std::move(arguments), stop, [&](std::string_view more) {
        patch.text += more.substr(0, maxPatch - patch.text.size());
        return patch.text.size() < maxPatch;
    });
    // 1: --no-index found differences.
    if (!output.enough && output.exitCode > 1) throw std::runtime_error{errorText(output.err)};
    patch.cut = output.enough;
    return patch;
}

/// What `command` and `revision` say changed in the file `path`, with the file it was renamed from if it was.
Patch filePatch(Git& git, const Arguments& command, const Arguments& revision, const std::string& path,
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
    Patch alone = patchOf(git, arguments({"--patch"}, {path}), stop);
    if (!addsFile(alone.text)) return alone;
    // Asked for one path git can't see a rename, so one is looked for among all that changed.
    const std::vector<CommitFile> renamed =
        parseFiles(git.readText(arguments({"--raw", "-z", "--diff-filter=R"}, {}), stop));
    const auto from = std::ranges::find(renamed, path, &CommitFile::path);
    return from == renamed.end() ? alone : patchOf(git, arguments({"--patch"}, {from->oldPath, path}), stop);
}

WorkPatch untrackedPatch(Git& git, const std::string& path, const std::stop_token& stop) {
    const bool folder = path.ends_with('/');
    Arguments list{"ls-files", "-z", "--others"};
    if (folder) list.emplace_back("--exclude-standard");
    append(list, Arguments{"--", path});
    const std::vector<std::string> names = parseNames(git.readText(std::move(list), stop));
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
    if (const fs::path link = fs::read_symlink(git.repository(stop).root / pathOf(path), ec); !ec)
        return {.diff = note("A link to " + pathText(link)), .text = {}};
    Arguments arguments{"diff", "--no-index", "--patch"};
    append(arguments, diffOptions);
    append(arguments, Arguments{"--", "/dev/null", "./" + path}); // "./": a file named "-" isn't the input
    Patch added = patchOf(git, std::move(arguments), stop);
    return {.diff = parseDiff(added.text, added.cut), .text = std::move(added.text), .untracked = true};
}

/// Whether `git add` would run a filter on the file that isn't run here.
bool lacksFilter(Git& git, const std::string& path, const std::stop_token& stop) {
    const std::vector<std::string> says = parseNames(git.readText({"check-attr", "-z", "filter", "--", path}, stop));
    if (says.size() < 3 || says[2] == "unspecified" || says[2] == "unset") return false;
    return std::ranges::any_of(git.filtersOff(stop), [&](const auto& setting) {
        return setting.first == std::format("filter.{}.clean", says[2]) ||
               setting.first == std::format("filter.{}.process", says[2]);
    });
}

} // namespace

std::string commitRevision(const std::string& id) { return (id.empty() ? "HEAD" : id) + "^{commit}"; }

Diff commitDiff(Git& git, const std::string& id, const std::string& path, const std::stop_token& stop) {
    Patch patch = filePatch(git, {"show", "-m", "--first-parent", "--format="},
                            {"--end-of-options", commitRevision(id)}, gitPath(path), stop);
    if (patch.text.empty() && exists(git, id + "^3", stop))
        if (const std::string untracked = untrackedOf(git, id, 3, stop); !untracked.empty())
            patch = filePatch(git, {"show", "--format="}, {"--end-of-options", untracked}, gitPath(path), stop);
    return parseDiff(patch.text, patch.cut);
}

WorkPatch workPatch(Git& git, const std::string& path, Section section, const std::stop_token& stop) {
    // --ours: a file in conflict is compared with our side.
    Patch changed =
        filePatch(git, {"diff", "--full-index", section == Section::Staged ? "--cached" : "--ours"}, {}, path, stop);
    WorkPatch work;
    if (changed.text.empty() && section == Section::Unstaged)
        work = untrackedPatch(git, path, stop);
    else
        work = {.diff = parseDiff(changed.text, changed.cut), .text = std::move(changed.text)};
    if (section == Section::Unstaged && work.diff.lines.empty() && work.text.starts_with("* Unmerged path"))
        work.diff = note("In conflict: our side has no such file, or the file is as our side has it");
    if (!work.diff.truncated) work.diff.stamp = patchStamp(work.text, section);
    // What is shown isn't what would be staged then.
    if (section == Section::Unstaged && !work.diff.stamp.empty() && lacksFilter(git, path, stop))
        work.diff.stamp.clear();
    return work;
}

} // namespace git
