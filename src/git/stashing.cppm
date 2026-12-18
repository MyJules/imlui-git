// Putting changes aside as a stash, and bringing them back.
export module git.stashing;

import std;

import git.changed;
import git.disk;
import git.in_the_way;
import git.messages;
import git.overwriting;
import git.own_index;
import git.parse;
import git.part_stashing;
import git.path_text;
import git.queries;
import git.reverting;
import git.rewriting;
import git.runner;
import git.staging;
import git.stash_list;
import git.types;
import wrap.process;

export namespace git {

/// Puts what isn't committed aside, all of it or a part, as a new stash: that is as in the last commit then, and all
/// else as it was. Throws before anything is changed when the part can't be taken apart from the rest.
void stash(Git& git, const StashRequest& request);

enum class StashAfter { Drop, Keep };
/// Brings what the stash `id` has back into the files, beside changes in other lines of them, and stages what was
/// staged of it, but not where something else is now. The stash is kept when there are conflicts, whatever `after`
/// says.
Unstashed unstash(Git& git, const std::string& id, StashAfter after);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// The untracked files of the stash `id`. Throws when some are there again: git would find them in the way only after
/// it has brought others back.
std::vector<std::string> untrackedFiles(Git& git, const std::string& id) {
    if (!exists(git, id + "^3")) return {};
    std::vector<std::string> files = parseNames(git.readText({"ls-tree", "-r", "-z", "--name-only", id + "^3"}));
    const Disk disk{git.repository().root};
    std::vector<std::string> there;
    for (const std::string& path : files)
        if (disk.type(path) != fs::file_type::not_found) there.push_back(shownPath(path));
    if (!there.empty()) throw std::runtime_error{listed("The stash has untracked files that are there again:", there)};
    return files;
}

/// The stash `id` with the files `left` unchanged; `files`: all it changes.
std::string stashWithout(Git& git, const std::string& id, std::vector<Changed> files, const Rewrites& left) {
    std::erase_if(files, [&](const Changed& file) { return !left.contains(file.path); });
    OwnIndex index{git, id};
    index.put(files, &Changed::before);
    std::vector<std::string> parents{id + "^1", id + "^2"};
    if (exists(git, id + "^3")) parents.push_back(id + "^3");
    return commitTree(git, index.writeTree(), parents, "A part of " + id);
}

/// What of the stash is to be staged again.
struct StagedAgain {
    /// Here, file by file, as git does it only for the whole index, so not beside what is staged now.
    std::vector<Changed> files;
    bool others = false; ///< there are more, committed anew since or with something else staged now
};
StagedAgain stagedAgain(Git& git, const std::string& id, const std::vector<Changed>& here) {
    const std::string base = id + "^1";
    StagedAgain again{.files = changesBetween(git, base, id + "^2")};
    const std::vector<Changed> committed = changesBetween(git, base, "HEAD");
    const std::size_t left = std::erase_if(again.files, [&](const Changed& file) {
        const auto isIt = [&](const Changed& other) { return other.path == file.path; };
        return std::ranges::any_of(committed, isIt) ||
               std::ranges::any_of(here, [&](const Changed& other) { return isIt(other) && other.staged != '.'; });
    });
    again.others = left > 0;
    return again;
}

/// `git stash apply`, with --index if `section` is Staged.
wrap::Output applyStash(Git& git, const std::string& id, Section section) {
    // A new file belongs where it was, also when all others of its folder were moved.
    Arguments arguments{"-c", "merge.directoryRenames=false", "stash", "apply", "--quiet"};
    if (section == Section::Staged) arguments.emplace_back("--index");
    arguments.push_back(id);
    return git.change(std::move(arguments));
}

} // namespace

void stash(Git& git, const StashRequest& request) {
    // What keeps a commit from being amended keeps it from this too: git would forget that a merge is going on.
    const std::string head = commitToAmend(git);
    requireNoConflicts(git);
    if (request.part != StashPart::Everything) return stashPart(git, request, head);
    const std::string before = newestStash(git);
    Arguments arguments{"-c",      "i18n.commitEncoding=UTF-8",
                        "stash",   "push",
                        "--quiet", request.untracked ? "--include-untracked" : "--no-include-untracked"};
    if (!request.message.empty()) arguments.push_back("--message=" + request.message);
    const wrap::Output output = git.change(std::move(arguments));
    const bool made = newestStash(git) != before;
    if (output.exitCode != 0 && !made) throw std::runtime_error{failureText(output.out, "git stash")};
    // git stores the stash first, then takes the changes from the files: a file another program holds stops it there.
    if (output.exitCode != 0)
        throw std::runtime_error{std::format("The stash is made, but git couldn't take all of it from the files:\n\n{}"
                                             "\n\nWhat is still in Changes is in the stash too.",
                                             failureText(output.out, "git stash"))};
    if (!made) throw std::runtime_error{"There is nothing to stash"}; // no error for git
}

Unstashed unstash(Git& git, const std::string& id, StashAfter after) {
    std::ignore = stashName(git, id); // throws when it is gone
    requireNoConflicts(git);
    const std::vector<std::string> untracked = untrackedFiles(git, id);
    const std::vector<Changed> here = changedFiles(git), stashed = changesBetween(git, id + "^1", id);
    Arrivals back{.paths = untracked, .renames = {}};
    for (const Changed& file : stashed)
        if (file.after.isThere()) back.paths.push_back(file.path);
    refuseToOverwrite(git, std::move(back));

    // git refuses to change a file that is changed here already, so it is told of the others alone.
    const Rewrites rewrites = besideChanges(git, stashed, here);
    const std::string others = rewrites.empty() ? id : stashWithout(git, id, stashed, rewrites);
    const StagedAgain again = stagedAgain(git, id, here);
    // Only when nothing is staged: git empties the index first, and leaves it so if the files can't be brought back.
    bool byGit = again.others && nothingStaged(git);
    // It also refuses with a file of which it knows only the name.
    std::vector<std::string> named;
    for (const Changed& file : here)
        if (file.unstaged == 'A') named.push_back(file.path);
    resetFiles(git, named);
    wrap::Output output = applyStash(git, others, byGit ? Section::Staged : Section::Unstaged);
    if (byGit && output.exitCode != 0 && output.out.contains("without --index")) {
        byGit = false;
        output = applyStash(git, others, Section::Unstaged);
    }
    if (!named.empty())
        git.changeOrThrow({"--literal-pathspecs", "add", "--intent-to-add", "--force", "--pathspec-from-file=-",
                           "--pathspec-file-nul"},
                          pathspecs(named));
    if (output.exitCode == 0 && !byGit && !again.files.empty())
        git.changeOrThrow({"update-index", "-z", "--index-info"}, indexLines(again.files, &Changed::after));

    Unstashed unstashed;
    if (output.exitCode != 0) unstashed.conflicts = shownPaths(conflicts(git));
    // With rerere.autoUpdate git says that it failed although all is back: the user is to look at it.
    unstashed.resolved = output.exitCode != 0 && unstashed.conflicts.empty() && resolvedAsBefore(output.out);
    // These are there although the others couldn't be brought back. They weren't before, and the stash has them.
    if (output.exitCode != 0 && unstashed.conflicts.empty() && !unstashed.resolved)
        throw std::runtime_error{failureText(output.out + deleteFiles(git, untracked), "git stash apply")};
    if (const std::vector<std::string> failed = writeRewrites(git, rewrites); !failed.empty())
        throw std::runtime_error{
            listed("The stash is kept, as what it has of these files couldn't be written. The rest "
                   "of it is back:",
                   shownPaths(failed))};
    if (unstashed.conflicts.empty() && !unstashed.resolved && after == StashAfter::Drop) dropStash(git, id);
    return unstashed;
}

} // namespace git
