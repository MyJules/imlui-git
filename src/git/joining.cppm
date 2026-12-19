// Bringing another branch's commits into the one that is checked out: pulls, merges, rebases, and what goes on with
// them after conflicts.
export module git.joining;

import std;

import git.in_the_way;
import git.messages;
import git.overwriting;
import git.path_text;
import git.queries;
import git.runner;
import git.text_pieces;
import git.types;
import wrap.process;

export namespace git {

/// How far the checked out branch and another branch or tag are apart.
[[nodiscard]] Distance distance(Git& git, RefKind kind, const std::string& name, const std::stop_token& stop = {});

/// Brings in what was fetched of the branch's upstream. `asked` has to be checked out still, unless `way` is Ask or
/// Forward.
Pulled integrate(Git& git, PullWay way, const Checkout& asked);
/// Brings another branch's commits into the checked out one, which has to be `into` still. Without commits of its own
/// that one just moves forward.
Pulled mergeIn(Git& git, RefKind kind, const std::string& name, const Checkout& into);
/// Makes the commits of the checked out branch, which has to be `rebased` still, again on top of another branch.
Pulled rebaseOnto(Git& git, RefKind kind, const std::string& name, const Checkout& rebased);

enum class NextStep {
    Continue, ///< with the commit the rebase is at: its conflicts are resolved and staged
    Skip      ///< without it
};
/// Goes on with the rebase that waits, which has to be at this `step` still, Info's.
Pulled continueRebase(Git& git, NextStep next, int step);

/// They bring the branch back as it was before. What was changed in its files since is lost.
void abortMerge(Git& git);
void abortRebase(Git& git);

} // namespace git

module :private;

namespace git {

namespace {

enum class MergeKind {
    FastForward, ///< the branch has no commits of its own, and just moves forward
    Commit
};
/// What a rebase does with the branch's own merge commits.
enum class MergeCommits { Keep, Flatten };

/// Throws when another commit can't be brought into the checked out branch now. Returns that one's name.
std::string branchToChange(Git& git) {
    if (merging(git)) throw std::runtime_error{"A merge isn't finished: commit it first, or abort it"};
    if (rebasing(git)) throw std::runtime_error{"A rebase isn't finished: continue it first, or abort it"};
    return currentBranch(git);
}

/// The same when it isn't the branch the user was asked about, at the same commit.
void requireCheckout(Git& git, const Checkout& asked) {
    if (cleanText(branchToChange(git)) != asked.branch)
        throw std::runtime_error{"Another branch is checked out by now, so nothing was done. Look at it again."};
    if (commitAt(git, "HEAD") != asked.id)
        throw std::runtime_error{asked.branch + " has other commits by now, so nothing was done. Look at it again."};
}

/// Whether a branch without commits of its own may just move forward, by the user's config. `forward`: the setting that
/// counts before merge.ff.
bool movesForward(Git& git, std::string forward = {}) {
    if (forward.empty()) forward = setting(git, "merge.ff");
    return !isOff(forward);
}

/// `command`: for messages, what one types for it.
Pulled merge(Git& git, Pulled pulled, const std::string& other, MergeKind kind, std::string_view command) {
    if (kind == MergeKind::Commit) refuseToOverwrite(git, arrivalsOfMerge(git, other));
    // What isn't committed isn't stashed. The last option is heeded only when the branch just moves forward.
    const wrap::Output output =
        git.change({"merge", kind == MergeKind::FastForward ? "--ff-only" : "--no-ff", "--no-edit", "--no-autostash",
                    "--no-overwrite-ignore", "--end-of-options", other});
    if (output.exitCode != 0) {
        if (merging(git)) pulled.files = shownPaths(conflicts(git));
        pulled.resolved = pulled.files.empty() && merging(git) && resolvedAsBefore(output.out);
        if (pulled.files.empty() && !pulled.resolved) {
            if (!merging(git)) throw std::runtime_error{failureText(output.out, command)};
            // Merged, but not committed: a key git can't sign with here, a hook that refuses. `command` again would
            // only say that a merge is going on.
            throw std::runtime_error{std::format("{}\n\nThe merge is made, but not committed: it waits in Changes, "
                                                 "where c commits it and x aborts it.",
                                                 failureText(output.out, "git commit"))};
        }
    }
    pulled.result = !pulled.files.empty() || pulled.resolved ? PullResult::Conflicts
                    : kind == MergeKind::FastForward         ? PullResult::FastForward
                                                             : PullResult::Merged;
    return pulled;
}

Pulled rebase(Git& git, Pulled pulled, const std::string& other, MergeCommits merges, std::string_view command) {
    refuseToOverwrite(git, arrivalsOfRebase(git, other));
    Arguments arguments{"rebase", "--no-autostash"};
    if (merges == MergeCommits::Keep) arguments.emplace_back("--rebase-merges");
    append(arguments, Arguments{"--end-of-options", other});
    const wrap::Output output = git.change(std::move(arguments));
    pulled.result = PullResult::Rebased;
    if (output.exitCode == 0) return pulled;

    const std::string reason = failureText(output.out, command);
    if (!rebasing(git)) {
        std::vector<std::string> changed;
        for (const WorkFile& file : workFiles(git, Untracked::None))
            changed.push_back(shownPath(file.path));
        if (!output.out.contains("cannot rebase") || changed.empty()) throw std::runtime_error{reason};
        throw std::runtime_error{listed("A rebase needs these to be committed or stashed first:", changed)};
    }
    pulled.files = shownPaths(conflicts(git));
    pulled.result = PullResult::RebaseConflicts;
    // With rerere.autoUpdate git stops although nothing is left to resolve: the user is to look at it.
    pulled.resolved = pulled.files.empty() && resolvedAsBefore(output.out);
    if (!pulled.files.empty() || pulled.resolved) return pulled;
    git.changeOrThrow({"rebase", "--abort"});
    throw std::runtime_error{reason + "\n\nThe rebase was undone: all is as before."};
}

/// Whether a step of a rebase's list has git ask for a commit's message: `reword`, `squash`, `fixup -c`, and `merge`
/// unless it is told to take the message of a commit (`merge -C`).
bool needsEditor(std::string_view step) {
    const std::size_t end = step.find_first_of(" \t");
    const std::string_view command = step.substr(0, end);
    std::string_view rest = end == std::string_view::npos ? "" : step.substr(end);
    rest.remove_prefix(std::min(rest.find_first_not_of(" \t"), rest.size()));
    if (command == "reword" || command == "r" || command == "squash" || command == "s") return true;
    if (command == "fixup" || command == "f") return rest.starts_with("-c");
    if (command == "merge" || command == "m") return !rest.starts_with("-C");
    return false;
}

/// Whether a step of a rebase's list joins its commit to the one before: `squash`, `fixup`.
bool joinsMessages(std::string_view step) {
    const std::string_view command = step.substr(0, step.find_first_of(" \t"));
    return command == "squash" || command == "s" || command == "fixup" || command == "f";
}

/// Throws when going on would have git ask for a message. Here it would take the one it has, without a word: the
/// user's wish would be lost. `paused`: RebaseState's.
void requireNoEditor(Git& git, NextStep next, bool paused) {
    std::vector<std::string> steps = rebaseSteps(git, RebaseSteps::ToDo);
    if (const std::vector<std::string> done = rebaseSteps(git, RebaseSteps::Done); !paused && !done.empty()) {
        // At conflicts the commit it stopped at is made too, unless it is left out.
        if (next == NextStep::Continue) steps.push_back(done.back());
        // In a chain of `squash` and `fixup` git writes the joined message at the chain's last commit: with an editor
        // when one of them asked for it, also one that is done already.
        std::error_code ec;
        if (std::filesystem::exists(git.repository().own / "rebase-merge" / "current-fixups", ec))
            for (auto step = std::next(done.rbegin()); step != done.rend() && joinsMessages(*step); ++step)
                steps.push_back(*step);
    }
    if (std::ranges::any_of(steps, needsEditor))
        throw std::runtime_error{std::format(
            "The rebase is to reword a commit or to join messages (reword, squash), which needs an editor: go on with "
            "it in a terminal, with `git rebase {}`.",
            next == NextStep::Skip ? "--skip" : "--continue")};
}

} // namespace

Distance distance(Git& git, RefKind kind, const std::string& name, const std::stop_token& stop) {
    const std::string other = fullName(git, kind, name);
    if (!exists(git, "HEAD", stop)) throw std::runtime_error{"There is no commit yet"};
    return {.ours = countCommits(git, {other + "..HEAD"}, stop),
            .theirs = countCommits(git, {"HEAD.." + other}, stop),
            .pushed = countCommits(git, {other + "..HEAD"}, stop) -
                      countCommits(git, {"HEAD", "--not", other, "--remotes"}, stop)};
}

Pulled integrate(Git& git, PullWay way, const Checkout& asked) {
    const bool asks = way == PullWay::Ask || way == PullWay::Forward;
    if (!asks) requireCheckout(git, asked);
    const std::string name = branchToChange(git);
    const std::string upstream = "@{upstream}";
    if (!exists(git, upstream)) throw std::runtime_error{name + " has no upstream, or it is gone"};

    std::string rebases = setting(git, "branch." + name + ".rebase");
    if (rebases.empty()) rebases = setting(git, "pull.rebase");
    const bool hasCommits = exists(git, "HEAD");
    Pulled pulled;
    pulled.usual = rebases.empty() || isOff(rebases) ? PullWay::Merge : PullWay::Rebase;
    pulled.behind = countCommits(git, hasCommits ? Arguments{"HEAD.." + upstream} : Arguments{upstream});
    pulled.ahead = hasCommits ? countCommits(git, {upstream + "..HEAD"}) : 0;
    if (pulled.behind == 0) return pulled;
    if (pulled.ahead == 0) {
        const bool forward =
            !hasCommits || pulled.usual == PullWay::Rebase || movesForward(git, setting(git, "pull.ff"));
        if (!forward && way == PullWay::Forward) {
            pulled.result = PullResult::NotForward;
            return pulled;
        }
        return merge(git, std::move(pulled), upstream, forward ? MergeKind::FastForward : MergeKind::Commit,
                     "git pull");
    }
    if (asks) {
        pulled.result = PullResult::Diverged;
        return pulled;
    }
    return way == PullWay::Merge
               ? merge(git, std::move(pulled), upstream, MergeKind::Commit, "git pull")
               : rebase(git, std::move(pulled), upstream,
                        rebases == "merges" || rebases == "m" ? MergeCommits::Keep : MergeCommits::Flatten,
                        "git pull --rebase");
}

Pulled mergeIn(Git& git, RefKind kind, const std::string& name, const Checkout& into) {
    requireCheckout(git, into);
    const std::string other = fullName(git, kind, name);
    const Distance apart = distance(git, kind, name, {});
    Pulled pulled;
    pulled.ahead = apart.ours;
    pulled.behind = apart.theirs;
    if (apart.theirs == 0) return pulled;
    // The message has the name as it is given: the short one, unless something else has that too.
    const std::string called = firstLine(git.readText({"rev-parse", "--abbrev-ref", other}));
    return merge(git, std::move(pulled), called,
                 apart.ours == 0 && movesForward(git) ? MergeKind::FastForward : MergeKind::Commit, "git merge");
}

Pulled rebaseOnto(Git& git, RefKind kind, const std::string& name, const Checkout& rebased) {
    requireCheckout(git, rebased);
    const std::string other = fullName(git, kind, name);
    const Distance apart = distance(git, kind, name, {});
    Pulled pulled;
    pulled.ahead = apart.ours;
    pulled.behind = apart.theirs;
    if (apart.theirs == 0) return pulled;
    if (apart.ours == 0) return merge(git, std::move(pulled), other, MergeKind::FastForward, "git merge");
    return rebase(git, std::move(pulled), other, MergeCommits::Flatten, "git rebase");
}

Pulled continueRebase(Git& git, NextStep next, int step) {
    if (!rebasing(git)) throw std::runtime_error{"There is no rebase to go on with"};
    const RebaseState state = rebaseState(git);
    if (state.step != step)
        throw std::runtime_error{"The rebase is at another commit by now, so nothing was done. Look at it again."};
    // There git would throw away what isn't committed, and go on.
    if (next == NextStep::Skip && state.paused)
        throw std::runtime_error{"The rebase has stopped where its list of steps says so, not at a commit with "
                                 "conflicts: there is nothing to leave out. c goes on."};
    if (next == NextStep::Continue) requireNoConflicts(git);
    requireNoEditor(git, next, state.paused);
    Arrivals left = arrivalsLeft(git);
    if (next == NextStep::Skip) append(left.paths, takenOut(git));
    refuseToOverwrite(git, std::move(left));
    // The messages stay as they are: git takes this for an editor that changes nothing, without running it.
    const wrap::Output output = git.change({"rebase", next == NextStep::Skip ? "--skip" : "--continue"}, {},
                                           wrap::Errors::Together, {{"GIT_EDITOR", ":"}});
    Pulled pulled;
    pulled.result = PullResult::Rebased;
    // It also stops, as for no error, where the user's own list of steps says so.
    if (output.exitCode == 0 && !rebasing(git)) return pulled;
    pulled.files = shownPaths(conflicts(git));
    pulled.result = PullResult::RebaseConflicts;
    pulled.resolved = output.exitCode != 0 && pulled.files.empty() && rebasing(git) && resolvedAsBefore(output.out);
    if (output.exitCode != 0 && pulled.files.empty() && !pulled.resolved)
        throw std::runtime_error{failureText(output.out, "git rebase --continue")};
    return pulled;
}

void abortRebase(Git& git) {
    if (!rebasing(git)) throw std::runtime_error{"There is no rebase to abort"};
    refuseToOverwrite(git, arrivalsOfAbort(git));
    git.changeOrThrow({"rebase", "--abort"});
}

void abortMerge(Git& git) {
    if (!merging(git)) throw std::runtime_error{"There is no merge to abort"};
    refuseToOverwrite(git, {.paths = takenOut(git), .renames = {}});
    git.changeOrThrow({"merge", "--abort"});
}

} // namespace git
