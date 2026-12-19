// Stashing only some of the changes: what is staged, or one file. git has no command for that which leaves all else as
// it is.
export module git.part_stashing;

import std;

import git.changed;
import git.disk;
import git.messages;
import git.own_index;
import git.parse;
import git.path_text;
import git.queries;
import git.reverting;
import git.rewriting;
import git.runner;
import git.stash_list;
import git.text_pieces;
import git.types;

export namespace git {

/// Stashes what `request` names, which isn't everything. `head`: the last commit. Throws before anything is changed
/// when that can't be taken apart from the rest.
void stashPart(Git& git, const StashRequest& request, const std::string& head);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// What goes in the stash.
struct Part {
    bool staged = false; ///< only what is staged, else also what isn't
    std::vector<std::string> asked;
    std::vector<RevertFile> ways; ///< what a revert of these would do
    std::vector<Changed> files;   ///< those that are changed
    Rewrites rewrites;            ///< the files that keep what isn't staged
};

/// What a revert leaves alone can't be taken out of the files here either.
std::vector<RevertFile> partWays(Git& git, const Part& part) {
    std::vector<RevertFile> ways = revertWays(git, part.asked, Section::Staged);
    if (!part.staged) append(ways, revertWays(git, part.asked, Section::Unstaged));
    return ways;
}

Part findPart(Git& git, const StashRequest& request) {
    Part part;
    part.staged = request.part == StashPart::Staged;
    if (part.staged) {
        for (Changed& file : changedFiles(git))
            if (file.staged != '.') part.asked.push_back(std::move(file.path));
    } else {
        part.asked.push_back(gitPath(request.path));
    }
    part.ways = partWays(git, part);
    // A file renamed comes with its old one. git finds the rename only when it looks at all tracked files, so that is
    // done only for a new one.
    const auto isNew = [&](const RevertFile& file) {
        return file.path == part.asked.front() && file.change == Change::Added;
    };
    if (!part.staged && std::ranges::any_of(part.ways, isNew)) {
        for (const WorkFile& file : workFiles(git, Untracked::None))
            if (file.path == part.asked.front() && (file.staged == Change::Renamed || file.unstaged == Change::Renamed))
                part.asked.push_back(file.oldPath);
        if (part.asked.size() > 1) part.ways = partWays(git, part);
    }
    Names names;
    for (const RevertFile& file : part.ways)
        names.insert(file.path);
    if (names.empty()) return part;
    part.files = changedFiles(git, onlyThese({names.begin(), names.end()}));
    std::erase_if(part.files, [&](const Changed& file) { return !names.contains(file.path); });
    return part;
}

/// The file's text without what is staged of it; nullopt when the two can't be told apart.
std::optional<Rewrite> withoutStaged(Git& git, const Changed& file, const Disk& disk) {
    if (file.staged != 'M' || !file.hasNewText() || file.before.mode != file.after.mode) return {};
    if (!isFile(disk.pathTo(file.path))) return {}; // as a FIFO, which has no text
    std::string now = readFile(disk.pathTo(file.path));
    std::optional<std::string> rest = mergedText(git, file.path, now, file.after.id, file.before.id);
    // It has to come together again.
    if (!rest || mergedText(git, file.path, *rest, file.before.id, file.after.id) != now) return {};
    return Rewrite{.was = std::move(now), .now = std::move(*rest)};
}

/// Finds the part's rewrites. Throws when some of it can't be stashed.
void requireStashable(Git& git, Part& part, const StashRequest& request) {
    const Disk disk{git.repository().root};
    std::map<std::string, std::string> obstacles;
    for (const RevertFile& file : part.ways)
        if (file.way == RevertWay::Leave) obstacles.emplace(file.path, file.why);
    for (const Changed& file : part.files) {
        const fs::file_type type = disk.type(file.path);
        if (file.staged == 'D' && type != fs::file_type::not_found && type != fs::file_type::directory)
            obstacles.emplace(file.path, "staged as deleted, but the file is there");
        if (file.staged != 'D' && file.unstaged == 'D' && !file.before.isThere())
            obstacles.emplace(file.path, "only git has it, the file is gone");
        if (!part.staged || file.unstaged == '.' || obstacles.contains(file.path)) continue;
        if (std::optional<Rewrite> rewrite = withoutStaged(git, file, disk))
            part.rewrites[file.path] = std::move(*rewrite);
        else
            obstacles.emplace(file.path, "what isn't staged of it can't be told apart from what is");
    }
    if (!obstacles.empty()) {
        std::vector<std::string> why;
        for (const auto& [path, reason] : obstacles)
            why.push_back(shownPath(path) + ": " + reason);
        throw std::runtime_error{
            listed(part.staged ? "What is staged can't be stashed alone:" : "This can't be stashed alone:", why)};
    }
    if (part.files.empty())
        throw std::runtime_error{part.staged ? "Nothing is staged"
                                             : "There is nothing of " + request.path + " to stash"};
}

/// A stash that isn't in the list yet.
struct Made {
    std::string id, message;
};

/// Puts the stash together beside the index, the files and the stashes, which aren't touched.
Made makeStash(Git& git, const Part& part, const std::string& head, const std::string& text) {
    std::vector<Changed> staged = part.files;
    std::erase_if(staged, [](const Changed& file) { return file.staged == '.'; });
    std::vector<std::string> tracked, untracked;
    for (const Changed& file : part.files)
        (file.isNew() ? untracked : tracked).push_back(file.path);

    OwnIndex index{git, head};
    index.put(staged, &Changed::after);
    const std::string inIndex = index.writeTree();
    std::string inFiles = inIndex;
    if (!part.staged && !tracked.empty()) {
        index.addFromDisk(tracked);
        inFiles = index.writeTree();
    }
    // With the messages `git stash` would write: it goes by them, and so does untrackedOf().
    const std::string ref = firstLine(git.read({"symbolic-ref", "--quiet", "HEAD"}).out);
    const std::string branch = ref.starts_with(branchRefs) ? ref.substr(branchRefs.size()) : "(no branch)";
    const std::string on =
        branch + ": " +
        firstLine(git.readText({"log", "-1", "--no-color", "--no-decorate", "--format=%h %s", head, "--"}));
    std::vector<std::string> parents{head, commitTree(git, inIndex, {head}, "index on " + on)};
    if (!part.staged && !untracked.empty()) {
        OwnIndex others{git, ""};
        others.addFromDisk(untracked);
        parents.push_back(commitTree(git, others.writeTree(), {}, "untracked files on " + on));
    }
    std::string message = text.empty() ? "WIP on " + on : "On " + branch + ": " + text;
    std::string id = commitTree(git, inFiles, parents, message);
    return {.id = std::move(id), .message = std::move(message)};
}

/// Puts the stash in the list, and brings the index back to the last commit.
void storeStash(Git& git, const Part& part, const Made& stash) {
    git.changeOrThrow({"update-index", "--force-write-index"}); // while it can't be written nothing is begun
    const std::string before = newestStash(git);
    git.changeOrThrow({"stash", "store", "--quiet", "--message", stash.message, stash.id});
    std::vector<Changed> staged = part.files;
    std::erase_if(staged, [](const Changed& file) { return file.staged == '.' && file.unstaged != 'A'; });
    if (staged.empty()) return;
    try {
        git.changeOrThrow({"update-index", "-z", "--index-info"}, indexLines(staged, &Changed::before));
    } catch (const std::exception&) {
        if (newestStash(git) != before) dropStash(git, stash.id);
        throw;
    }
}

/// Brings the files back to the last commit, or to what they have beside what was staged.
void takeOutOfFiles(Git& git, const Part& part) {
    const Disk disk{git.repository().root};
    std::vector<std::string> failed, restored;
    for (const Changed& file : part.files) {
        std::error_code ec;
        if (part.rewrites.contains(file.path)) continue;
        if (file.before.isThere())
            restored.push_back(file.path);
        else if (fs::remove(disk.pathTo(file.path), ec); ec)
            failed.push_back(file.path);
        else
            disk.removeEmptyFolders(file.path);
    }
    const std::string said = restoreFiles(git, restored, Section::Unstaged);
    if (!said.empty()) // git goes on after a file it can't write
        for (const RevertFile& file : revertWays(git, restored, Section::Unstaged))
            failed.push_back(file.path);
    append(failed, writeRewrites(git, part.rewrites));
    if (failed.empty()) return;
    std::string problem =
        listed("The stash is made, but these files couldn't be written, so they still have what is in "
               "it too:",
               shownPaths(failed));
    if (!said.empty()) problem += "\n\n" + failureText(said, "git restore");
    throw std::runtime_error{problem};
}

} // namespace

void stashPart(Git& git, const StashRequest& request, const std::string& head) {
    Part part = findPart(git, request);
    requireStashable(git, part, request);
    const Made stash = makeStash(git, part, head, request.message);
    if (partWays(git, part) != part.ways)
        throw std::runtime_error{"The files have changed meanwhile: nothing was stashed. Try again."};
    storeStash(git, part, stash);
    // Only now, as all of it can be had back.
    takeOutOfFiles(git, part);
}

} // namespace git
