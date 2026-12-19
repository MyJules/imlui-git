// Where a repository's data comes from: the git program in the app, made-up data in the screens' tests.
export module git.source;

import std;

import git.types;

export namespace git {

/// Every call is on a worker thread, several at once, and may take long: it returns early once `stop` is requested.
/// Failures throw std::runtime_error with a message for the user.
class Source {
public:
    Source() = default;
    virtual ~Source() = default;
    Source(const Source&) = delete;
    Source& operator=(const Source&) = delete;

    [[nodiscard]] virtual Info info(std::stop_token stop) = 0;
    [[nodiscard]] virtual std::vector<Commit> log(const LogQuery& query, std::stop_token stop) = 0;
    [[nodiscard]] virtual CommitDetails commit(const std::string& id, std::stop_token stop) = 0;
    /// What the commit changed in `path`, against its first parent.
    [[nodiscard]] virtual Diff commitDiff(const std::string& id, const std::string& path, std::stop_token stop) = 0;
    [[nodiscard]] virtual std::vector<WorkFile> status(std::stop_token stop) = 0;
    /// What is staged in `path`, or what isn't yet. An untracked file is all added.
    [[nodiscard]] virtual Diff workDiff(const std::string& path, bool staged, std::stop_token stop) = 0;
    /// Branches, remote branches and tags.
    [[nodiscard]] virtual std::vector<Ref> refs(std::stop_token stop) = 0;
    /// Cheap enough to be asked again and again, and leaves no trace in the repository.
    [[nodiscard]] virtual Signs signs(std::stop_token stop) = 0;
    /// Throws when there is none, or a merge has to be committed first.
    [[nodiscard]] virtual LastCommit lastCommit(std::stop_token stop) = 0;

    // These change the repository, one at a time: the others wait. `stop` ends one that waits, or that talks to a
    // remote. Any other one is finished once it has begun, also when the app quits.

    /// The files as they are on the disk, gone ones too. One in conflict is resolved, unless it has conflict markers.
    virtual void stage(const std::vector<std::string>& paths, std::stop_token stop) = 0;
    /// The same, also for one in conflict that has such markers: it may be a text about conflicts.
    virtual void stageWithMarkers(const std::vector<std::string>& paths, std::stop_token stop) = 0;
    virtual void unstage(const std::vector<std::string>& paths, std::stop_token stop) = 0;
    /// Only these lines of workDiff(path, false): places in Diff::lines from 1 on, of added and deleted ones. Throws
    /// when the diff isn't the one with this `stamp` any more.
    virtual void stageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                            std::stop_token stop) = 0;
    /// The same with workDiff(path, true).
    virtual void unstageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                              std::stop_token stop) = 0;
    /// All but the files in conflict, and the untracked folders that are repositories of their own: those it returns,
    /// "nested/".
    virtual std::vector<std::string> stageAll(std::stop_token stop) = 0;
    virtual void unstageAll(std::stop_token stop) = 0;
    /// What reverting these would do: what isn't staged in them goes, or what is. A folder ("new/") is for what is
    /// untracked in it now.
    [[nodiscard]] virtual RevertPlan revertPlan(const std::vector<std::string>& paths, bool staged,
                                                std::stop_token stop) = 0;
    /// The files `plan` names that are still as it says, and nothing else. Throws when some weren't, or couldn't be.
    virtual void revert(const RevertPlan& plan, std::stop_token stop) = 0;
    /// What is staged, or the merge that waits for it. Returns the commit's short id.
    virtual std::string makeCommit(const std::string& message, std::stop_token stop) = 0;
    /// Replaces the last commit, which has to be `id` still, by one with this message and with what is staged too.
    /// Returns the new one's short id.
    virtual std::string amend(const std::string& id, const std::string& message, std::stop_token stop) = 0;
    /// The message git has ready, as for a merge; "" without one.
    [[nodiscard]] virtual std::string preparedMessage(std::stop_token stop) = 0;

    /// Puts what isn't committed aside, all of it or a part, as a new stash: that is as in the last commit then, and
    /// all else as it was. Throws before anything is changed when the part can't be taken apart from the rest.
    virtual void stash(const StashRequest& request, std::stop_token stop) = 0;
    /// Brings what the stash `id` has back into the files, beside changes in other lines of them, and stages what was
    /// staged of it, but not where something else is now. The stash goes then, unless it is to be kept or there are
    /// conflicts.
    virtual Unstashed unstash(const std::string& id, bool keep, std::stop_token stop) = 0;
    virtual void dropStash(const std::string& id, std::stop_token stop) = 0;

    /// `all`: from every remote, else from the one of the branch's upstream.
    virtual void fetch(bool all, const Progress& progress, std::stop_token stop) = 0;
    /// Brings in what was fetched of the branch's upstream. `asked`: what was checked out when the user chose to merge
    /// or to rebase, and has to be still; PullWay::Ask comes before that and doesn't look at it, nor does Forward.
    virtual Pulled integrate(PullWay way, const Checkout& asked, std::stop_token stop) = 0;
    virtual void abortMerge(std::stop_token stop) = 0;
    /// How far the checked out branch and another branch or tag are apart.
    [[nodiscard]] virtual Distance distance(RefKind kind, const std::string& name, std::stop_token stop) = 0;
    /// Brings another branch's commits into the checked out one, which has to be `into` still. Without commits of its
    /// own that one just moves forward.
    virtual Pulled mergeIn(RefKind kind, const std::string& name, const Checkout& into, std::stop_token stop) = 0;
    /// Makes the commits of the checked out branch, which has to be `rebased` still, again on top of another branch.
    virtual Pulled rebaseOnto(RefKind kind, const std::string& name, const Checkout& rebased, std::stop_token stop) = 0;
    /// Goes on with a rebase whose conflicts are resolved and staged, or, with `skip`, without the commit it is at. It
    /// has to be at this `step` still, Info's.
    virtual Pulled continueRebase(bool skip, int step, std::stop_token stop) = 0;
    /// The branch is as before the rebase then. What was changed in its files since is lost, as with abortMerge().
    virtual void abortRebase(std::stop_token stop) = 0;
    [[nodiscard]] virtual PushPlan pushPlan(std::stop_token stop) = 0;
    /// The branch `plan` names, and nothing else, if it is at the same commit still. Commits on the remote are replaced
    /// only if the plan says so, and only the ones it was made for.
    virtual void push(const PushPlan& plan, const Progress& progress, std::stop_token stop) = 0;

    /// To a branch, or to the local one of a remote's, which is made if there is none. Returns its name.
    virtual std::string switchTo(RefKind kind, const std::string& name, std::stop_token stop) = 0;
    /// A new branch at the commit `from`, and to it.
    virtual void createBranch(const std::string& name, const std::string& from, std::stop_token stop) = 0;
    /// How many commits a branch has that no other branch or tag has, as far as is known: they are lost with it.
    [[nodiscard]] virtual int onlyIn(RefKind kind, const std::string& name, std::stop_token stop) = 0;
    /// Deletes a branch that is still at the commit `id`, whether it is merged or not; a remote's one there, for
    /// everybody, and nothing here but what is known of it.
    virtual void deleteBranch(RefKind kind, const std::string& name, const std::string& id, const Progress& progress,
                              std::stop_token stop) = 0;
};

} // namespace git
