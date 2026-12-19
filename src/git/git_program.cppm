// The Source that asks the `git` program. Other modules know how; here each call goes to the one that does, and the
// changes are made one at a time.
export module git.git_program;

import std;

import git.branching;
import git.change_lock;
import git.committing;
import git.file_diffs;
import git.history;
import git.joining;
import git.path_text;
import git.pushing;
import git.reverting;
import git.runner;
import git.source;
import git.staging;
import git.stash_list;
import git.stashing;
import git.types;
import git.work_tree;
import wrap.process;

export namespace git {

/// When git is to take note of the files it only thought changed (Git::refreshIndex()): after a slow status, and only
/// when that may be why, as it locks the index, which other git commands may want meanwhile.
class Freshness {
public:
    using Clock = std::chrono::steady_clock;
    /// Whether that is to be done now, after a status that took `took`. When it is, done() or undone() follows.
    [[nodiscard]] bool isDue(Clock::duration took, Clock::time_point now);
    /// It was: the next status says how long one takes with an index that is fresh. Only then is that measured.
    void done();
    /// It wasn't, or failed: the next slow status tries again.
    void undone();

private:
    std::mutex m_mutex;
    std::optional<Clock::time_point> m_last, m_before; ///< when it was done; before isDue() said it was due
    std::optional<Clock::duration> m_fresh;            ///< how long a status took right after
    bool m_measures = false;                           ///< the next status is that one
};

/// What these do is told in Source.
class GitProgram final : public Source {
public:
    explicit GitProgram(std::filesystem::path folder, wrap::Environment environment = wrap::environment());

    Info info(std::stop_token stop) override;
    std::vector<Commit> log(const LogQuery& query, std::stop_token stop) override;
    CommitDetails commit(const std::string& id, std::stop_token stop) override;
    Diff commitDiff(const std::string& id, const std::string& path, std::stop_token stop) override;
    std::vector<WorkFile> status(std::stop_token stop) override;
    Diff workDiff(const std::string& path, bool staged, std::stop_token stop) override;
    std::vector<Ref> refs(std::stop_token stop) override;
    LastCommit lastCommit(std::stop_token stop) override;
    Signs signs(std::stop_token stop) override;

    void stage(const std::vector<std::string>& paths, std::stop_token stop) override;
    void stageWithMarkers(const std::vector<std::string>& paths, std::stop_token stop) override;
    void unstage(const std::vector<std::string>& paths, std::stop_token stop) override;
    std::vector<std::string> stageAll(std::stop_token stop) override;
    void unstageAll(std::stop_token stop) override;
    RevertPlan revertPlan(const std::vector<std::string>& paths, bool staged, std::stop_token stop) override;
    void revert(const RevertPlan& plan, std::stop_token stop) override;
    std::string makeCommit(const std::string& message, std::stop_token stop) override;
    void stageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                    std::stop_token stop) override;
    void unstageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                      std::stop_token stop) override;
    std::string amend(const std::string& id, const std::string& message, std::stop_token stop) override;
    std::string preparedMessage(std::stop_token stop) override;
    void stash(const StashRequest& request, std::stop_token stop) override;
    Unstashed unstash(const std::string& id, bool keep, std::stop_token stop) override;
    void dropStash(const std::string& id, std::stop_token stop) override;
    void fetch(bool all, const Progress& progress, std::stop_token stop) override;
    Pulled integrate(PullWay way, const Checkout& asked, std::stop_token stop) override;
    void abortMerge(std::stop_token stop) override;
    Distance distance(RefKind kind, const std::string& name, std::stop_token stop) override;
    Pulled mergeIn(RefKind kind, const std::string& name, const Checkout& into, std::stop_token stop) override;
    Pulled rebaseOnto(RefKind kind, const std::string& name, const Checkout& rebased, std::stop_token stop) override;
    Pulled continueRebase(bool skip, int step, std::stop_token stop) override;
    void abortRebase(std::stop_token stop) override;
    PushPlan pushPlan(std::stop_token stop) override;
    void push(const PushPlan& plan, const Progress& progress, std::stop_token stop) override;
    std::string switchTo(RefKind kind, const std::string& name, std::stop_token stop) override;
    void createBranch(const std::string& name, const std::string& from, std::stop_token stop) override;
    int onlyIn(RefKind kind, const std::string& name, std::stop_token stop) override;
    void deleteBranch(RefKind kind, const std::string& name, const std::string& id, const Progress& progress,
                      std::stop_token stop) override;

    /// ChangeLock::finish().
    std::string finish(const std::function<void()>& waits) { return m_changes.finish(waits); }

private:
    /// After a status that took `took`: has git take note of the files it only thought changed, if that may be why.
    void freshen(std::chrono::steady_clock::duration took, const std::stop_token& stop);

    Git m_git;
    ChangeLock m_changes;
    Freshness m_freshness;
};

} // namespace git

module :private;

namespace git {

GitProgram::GitProgram(std::filesystem::path folder, wrap::Environment environment)
    : m_git{std::move(folder), std::move(environment)} {}

Info GitProgram::info(std::stop_token stop) { return repositoryInfo(m_git, stop); }
std::vector<Commit> GitProgram::log(const LogQuery& query, std::stop_token stop) {
    return listCommits(m_git, query, stop);
}
CommitDetails GitProgram::commit(const std::string& id, std::stop_token stop) { return commitDetails(m_git, id, stop); }
Diff GitProgram::commitDiff(const std::string& id, const std::string& path, std::stop_token stop) {
    return git::commitDiff(m_git, id, path, stop);
}
std::vector<WorkFile> GitProgram::status(std::stop_token stop) { return listWorkFiles(m_git, stop); }
Diff GitProgram::workDiff(const std::string& path, bool staged, std::stop_token stop) {
    return workPatch(m_git, gitPath(path), sectionOf(staged), stop).diff;
}
std::vector<Ref> GitProgram::refs(std::stop_token stop) { return listRefs(m_git, stop); }
LastCommit GitProgram::lastCommit(std::stop_token stop) { return git::lastCommit(m_git, stop); }
Signs GitProgram::signs(std::stop_token stop) {
    const auto began = std::chrono::steady_clock::now();
    Signs signs = signsOf(m_git, stop);
    freshen(std::chrono::steady_clock::now() - began, stop);
    return signs;
}

bool Freshness::isDue(Clock::duration took, Clock::time_point now) {
    using namespace std::chrono_literals;
    constexpr auto slow = 300ms;        // a status of a repository that git knows well is faster, of a big one too
    constexpr auto apart = 5min;        // and when that isn't why it is slow, it is seldom tried again
    constexpr int slower = 3, than = 2; // than one right after: files have changed since, or look so to git
    const std::scoped_lock lock{m_mutex};
    if (m_measures) {
        m_measures = false;
        m_fresh = took;
        return false;
    }
    if (took < slow || (m_last && now - *m_last < apart) || (m_fresh && took * than < *m_fresh * slower)) return false;
    m_before = std::exchange(m_last, now);
    return true;
}

void Freshness::done() {
    const std::scoped_lock lock{m_mutex};
    m_measures = true;
}

void Freshness::undone() {
    const std::scoped_lock lock{m_mutex};
    m_last = m_before;
}

void GitProgram::freshen(std::chrono::steady_clock::duration took, const std::stop_token& stop) {
    if (!m_freshness.isDue(took, std::chrono::steady_clock::now())) return;
    bool done = false;
    try {
        // It writes the index, as a change does: not while one is made, and to its end once it has begun. `stop`
        // only ends the wait for its turn; the app waits for it when it quits, as for a change.
        m_changes.runStoppable(stop, [&] { done = m_git.refreshIndex(); });
    } catch (const std::exception&) { // stopped
        done = false;
    }
    // Stopped, or another git held the index: the next slow one tries again, and the status after a refresh that
    // wasn't done isn't taken for one with a fresh index.
    if (done)
        m_freshness.done();
    else
        m_freshness.undone();
}

void GitProgram::stage(const std::vector<std::string>& paths, std::stop_token stop) {
    m_changes.run(stop, "staging", [&] { git::stage(m_git, paths); });
}
void GitProgram::stageWithMarkers(const std::vector<std::string>& paths, std::stop_token stop) {
    m_changes.run(stop, "staging", [&] { git::stage(m_git, paths, Markers::Allow); });
}
void GitProgram::unstage(const std::vector<std::string>& paths, std::stop_token stop) {
    m_changes.run(stop, "unstaging", [&] { git::unstage(m_git, paths); });
}
std::vector<std::string> GitProgram::stageAll(std::stop_token stop) {
    return m_changes.run(stop, "staging", [&] { return git::stageAll(m_git); });
}
void GitProgram::unstageAll(std::stop_token stop) {
    m_changes.run(stop, "unstaging", [&] { git::unstageAll(m_git); });
}
void GitProgram::stageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                            std::stop_token stop) {
    m_changes.run(stop, "staging", [&] { pickLinesOf(m_git, path, stamp, lines, Section::Unstaged); });
}
void GitProgram::unstageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                              std::stop_token stop) {
    m_changes.run(stop, "unstaging", [&] { pickLinesOf(m_git, path, stamp, lines, Section::Staged); });
}

RevertPlan GitProgram::revertPlan(const std::vector<std::string>& paths, bool staged, std::stop_token stop) {
    return git::revertPlan(m_git, paths, sectionOf(staged), stop);
}
void GitProgram::revert(const RevertPlan& plan, std::stop_token stop) {
    m_changes.run(stop, "reverting", [&] { git::revert(m_git, plan); });
}

std::string GitProgram::makeCommit(const std::string& message, std::stop_token stop) {
    return m_changes.run(stop, "the commit", [&] { return git::makeCommit(m_git, message); }, message);
}
std::string GitProgram::amend(const std::string& id, const std::string& message, std::stop_token stop) {
    return m_changes.run(stop, "the commit", [&] { return git::amend(m_git, id, message); }, message);
}
std::string GitProgram::preparedMessage(std::stop_token stop) { return git::preparedMessage(m_git, stop); }

void GitProgram::stash(const StashRequest& request, std::stop_token stop) {
    m_changes.run(stop, "the stash", [&] { git::stash(m_git, request); });
}
Unstashed GitProgram::unstash(const std::string& id, bool keep, std::stop_token stop) {
    return m_changes.run(stop, "bringing a stash back",
                         [&] { return git::unstash(m_git, id, keep ? StashAfter::Keep : StashAfter::Drop); });
}
void GitProgram::dropStash(const std::string& id, std::stop_token stop) {
    m_changes.run(stop, "deleting a stash", [&] { git::dropStash(m_git, id); });
}

void GitProgram::fetch(bool all, const Progress& progress, std::stop_token stop) {
    m_changes.runStoppable(
        stop, [&] { git::fetch(m_git, all ? FetchFrom::EveryRemote : FetchFrom::Upstream, progress, stop); });
}
PushPlan GitProgram::pushPlan(std::stop_token stop) { return git::pushPlan(m_git, stop); }
void GitProgram::push(const PushPlan& plan, const Progress& progress, std::stop_token stop) {
    m_changes.runStoppable(stop, [&] { git::push(m_git, plan, progress, stop); });
}

Pulled GitProgram::integrate(PullWay way, const Checkout& asked, std::stop_token stop) {
    return m_changes.run(stop, "the pull", [&] { return git::integrate(m_git, way, asked); });
}
Distance GitProgram::distance(RefKind kind, const std::string& name, std::stop_token stop) {
    return git::distance(m_git, kind, name, stop);
}
Pulled GitProgram::mergeIn(RefKind kind, const std::string& name, const Checkout& into, std::stop_token stop) {
    return m_changes.run(stop, "the merge", [&] { return git::mergeIn(m_git, kind, name, into); });
}
Pulled GitProgram::rebaseOnto(RefKind kind, const std::string& name, const Checkout& rebased, std::stop_token stop) {
    return m_changes.run(stop, "the rebase", [&] { return git::rebaseOnto(m_git, kind, name, rebased); });
}
Pulled GitProgram::continueRebase(bool skip, int step, std::stop_token stop) {
    return m_changes.run(stop, "the rebase",
                         [&] { return git::continueRebase(m_git, skip ? NextStep::Skip : NextStep::Continue, step); });
}
void GitProgram::abortMerge(std::stop_token stop) {
    m_changes.run(stop, "aborting the merge", [&] { git::abortMerge(m_git); });
}
void GitProgram::abortRebase(std::stop_token stop) {
    m_changes.run(stop, "aborting the rebase", [&] { git::abortRebase(m_git); });
}

std::string GitProgram::switchTo(RefKind kind, const std::string& name, std::stop_token stop) {
    return m_changes.run(stop, "switching the branch", [&] { return git::switchTo(m_git, kind, name); });
}
void GitProgram::createBranch(const std::string& name, const std::string& from, std::stop_token stop) {
    m_changes.run(stop, "making a branch", [&] { git::createBranch(m_git, name, from); });
}
int GitProgram::onlyIn(RefKind kind, const std::string& name, std::stop_token stop) {
    return git::onlyIn(m_git, kind, name, stop);
}
void GitProgram::deleteBranch(RefKind kind, const std::string& name, const std::string& id, const Progress& progress,
                              std::stop_token stop) {
    if (kind == RefKind::Remote)
        m_changes.runStoppable(stop, [&] { deleteRemoteBranch(m_git, name, id, progress, stop); });
    else if (kind == RefKind::Branch)
        m_changes.run(stop, "deleting a branch", [&] { git::deleteBranch(m_git, name, id); });
    else
        throw std::runtime_error{"A tag is no branch"};
}

} // namespace git
