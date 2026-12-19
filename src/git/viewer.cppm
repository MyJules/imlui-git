// The `git` global: a Source's calls as futures, run on the background pool, and how far a fetch or a push is.
export module git.viewer;

import std;

import imlui;
import git.change_lock;
import git.source;
import git.types;

export namespace git {

/// The app's: "0.2.0", the project's version in CMakeLists.txt.
inline constexpr std::string_view appVersion = IMLUI_GIT_VERSION;

class Viewer final : public imlui::ScriptObject {
public:
    static void declare(imlui::TypeBuilder<Viewer>& type);

    /// Registers the Lua global `git`. `host`: the imlui::Engine, or a UI test's imlui::testing::TestHost.
    template <class Host>
    static std::shared_ptr<Viewer> install(Host& host, std::shared_ptr<Source> source) {
        auto viewer = std::make_shared<Viewer>();
        viewer->m_source = std::move(source);
        host.registerSingleton("git", viewer);
        return viewer;
    }

    /// Another repository from here on. What was asked of the one before is answered by it.
    void show(std::shared_ptr<Source> source) { m_source = std::move(source); }

    imlui::Future<Info> info();
    imlui::Future<std::vector<Commit>> log(LogQuery query);
    imlui::Future<CommitDetails> commit(std::string id);
    imlui::Future<Diff> commitDiff(std::string id, std::string path);
    imlui::Future<std::vector<WorkFile>> status();
    imlui::Future<Diff> workDiff(std::string path, bool staged);
    imlui::Future<std::vector<Ref>> refs();
    imlui::Future<Signs> signs();
    imlui::Future<LastCommit> lastCommit();

    imlui::Future<void> stage(std::vector<std::string> paths);
    imlui::Future<void> stageWithMarkers(std::vector<std::string> paths);
    imlui::Future<void> unstage(std::vector<std::string> paths);
    imlui::Future<void> stageLines(std::string path, std::string stamp, std::vector<int> lines);
    imlui::Future<void> unstageLines(std::string path, std::string stamp, std::vector<int> lines);
    imlui::Future<std::vector<std::string>> stageAll();
    imlui::Future<void> unstageAll();
    imlui::Future<RevertPlan> revertPlan(std::vector<std::string> paths, bool staged);
    imlui::Future<void> revert(RevertPlan plan);
    imlui::Future<std::string> makeCommit(std::string message);
    imlui::Future<std::string> amend(std::string id, std::string message);
    imlui::Future<std::string> preparedMessage();
    imlui::Future<void> stash(StashRequest request);
    imlui::Future<Unstashed> unstash(std::string id, bool keep);
    imlui::Future<void> dropStash(std::string id);
    imlui::Future<void> fetch(bool all);
    imlui::Future<Pulled> integrate(PullWay way, Checkout asked);
    imlui::Future<void> abortMerge();
    imlui::Future<Distance> distance(RefKind kind, std::string name);
    imlui::Future<Pulled> mergeIn(RefKind kind, std::string name, Checkout into);
    imlui::Future<Pulled> rebaseOnto(RefKind kind, std::string name, Checkout rebased);
    imlui::Future<Pulled> continueRebase(bool skip, int step);
    imlui::Future<void> abortRebase();
    imlui::Future<PushPlan> pushPlan();
    imlui::Future<void> push(PushPlan plan);
    imlui::Future<std::string> switchTo(RefKind kind, std::string name);
    imlui::Future<void> createBranch(std::string name, std::string from);
    imlui::Future<int> onlyIn(RefKind kind, std::string name);
    imlui::Future<void> deleteBranch(RefKind kind, std::string name, std::string id);

    [[nodiscard]] std::string progress() const { return m_progress; }
    [[nodiscard]] std::string version() const { return std::string{appVersion}; }

    /// Of a change that never reached the repository, as the app was quit before its turn: no ChangeLock knows it, so
    /// main.cpp says it after the app has ended. `what`: "Committing"; `text`: what the user wrote for it.
    void leaveUndone(std::string what, std::string text);
    /// What leaveUndone() was told of the changes of the repository shown now, said as ChangeLock::finish() says it.
    [[nodiscard]] std::string undone() const { return undoneIn(*m_source); }
    /// The same of any repository.
    [[nodiscard]] std::string undoneIn(const Source& source) const;

private:
    void setProgress(std::string text);
    /// Starts at an empty `progress`, and sets it from any thread.
    Progress tellProgress();

    std::shared_ptr<Source> m_source;
    std::string m_progress;
    std::vector<std::pair<const Source*, std::string>> m_undone;
};

} // namespace git

module :private;

namespace git {

void Viewer::declare(imlui::TypeBuilder<Viewer>& type) {
    type.doc("The repository the app shows. Every call answers with a future, which fails with a message.")
        .method("info", &Viewer::info)
        .doc("The repository and where its HEAD is.")
        .method("log", &Viewer::log, {"query"})
        .doc(
            "Commits, the newest first: `git:log { search = \"fix\", skip = 200 }`; with `stashes = true` the stashes.")
        .method("commit", &Viewer::commit, {"id"})
        .doc("A commit's message and files.")
        .method("commitDiff", &Viewer::commitDiff, {"id", "path"})
        .doc("What a commit changed in a file.")
        .method("status", &Viewer::status)
        .doc("The work tree's changed files.")
        .method("workDiff", &Viewer::workDiff, {"path", "staged"})
        .doc("What is staged in a file, or what isn't yet.")
        .method("refs", &Viewer::refs)
        .doc("Branches, remote branches and tags.")
        .method("signs", &Viewer::signs)
        .doc("Texts that are others once something has changed in the history or in the files.")
        .method("lastCommit", &Viewer::lastCommit)
        .doc("The commit `amend` would replace. Fails when there is none, or while a merge waits for its commit.")
        .method("stage", &Viewer::stage, {"paths"})
        .doc("Stages files as they are on the disk, which also says that a conflict is resolved. The calls that change "
             "the repository wait for each other, and one that has begun is finished, also when the app quits.")
        .method("stageWithMarkers", &Viewer::stageWithMarkers, {"paths"})
        .doc("The same, also for a file in conflict that still has conflict markers, which `stage` refuses.")
        .method("unstage", &Viewer::unstage, {"paths"})
        .doc("Puts files back in the index as they were committed.")
        .method("stageLines", &Viewer::stageLines, {"path", "stamp", "lines"})
        .doc("Stages some of the added and deleted lines of `workDiff(path, false)`, by their places in its `lines`. "
             "Fails when the file has changed since: `stamp` is that diff's.")
        .method("unstageLines", &Viewer::unstageLines, {"path", "stamp", "lines"})
        .doc("The same with `workDiff(path, true)`: they are only in the file then.")
        .method("stageAll", &Viewer::stageAll)
        .doc("Stages all but the files in conflict, and the untracked folders that are repositories of their own: "
             "those it gives, \"nested/\".")
        .method("unstageAll", &Viewer::unstageAll)
        .doc("Leaves nothing staged.")
        .method("revertPlan", &Viewer::revertPlan, {"paths", "staged"})
        .doc("What reverting files would do, for `revert`: they go back to what is staged of them, or with `staged` to "
             "the last commit, and what is in neither is deleted. A folder stands for the untracked files in it.")
        .method("revert", &Viewer::revert, {"plan"})
        .doc("Does what the plan says with its files, and with no others. What they had can't be got back.")
        .method("makeCommit", &Viewer::makeCommit, {"message"})
        .doc("Commits what is staged; answers with the new commit's short id.")
        .method("amend", &Viewer::amend, {"id", "message"})
        .doc("Replaces the last commit, if it is still the one with this id, by one with this message and what is "
             "staged; answers with its short id.")
        .method("preparedMessage", &Viewer::preparedMessage)
        .doc("The message git has ready for the next commit, as for a merge; an empty one without.")
        .method("stash", &Viewer::stash, {"request"})
        .doc("Puts what isn't committed aside as a stash: `git:stash { message = \"Half done\" }` all of it, with "
             "`untracked = true` the untracked files too; with `part = \"staged\"` only what is staged, with "
             "`part = \"file\"` only the file `path`.")
        .method("unstash", &Viewer::unstash, {"id", "keep"})
        .doc("Brings a stash back into the files and, unless `keep`, removes it. After conflicts it is still there.")
        .method("dropStash", &Viewer::dropStash, {"id"})
        .doc("Deletes a stash.")
        .method("fetch", &Viewer::fetch, {"all"})
        .doc("Fetches from all remotes, or only from the branch's upstream. Cancelling it stops git.")
        .method("integrate", &Viewer::integrate, {"way", "asked"})
        .doc("Brings the upstream's commits, as they were fetched, into the branch. With \"ask\" nothing is done when "
             "both have some.")
        .method("abortMerge", &Viewer::abortMerge)
        .doc("Ends a merge that isn't committed yet: all is as before it.")
        .method("distance", &Viewer::distance, {"kind", "name"})
        .doc("How many commits only the checked out branch has, and how many only another branch or a tag.")
        .method("mergeIn", &Viewer::mergeIn, {"kind", "name", "into"})
        .doc("Merges a branch into the checked out one: `git:mergeIn(\"branch\", \"topic\", { branch = \"main\", id = "
             "id "
             "})`. Fails when another branch or commit than `into` is checked out by now.")
        .method("rebaseOnto", &Viewer::rebaseOnto, {"kind", "name", "rebased"})
        .doc("Makes the checked out branch's commits again on top of another branch. Fails when another branch or "
             "commit than `rebased` is checked out by now.")
        .method("continueRebase", &Viewer::continueRebase, {"skip", "step"})
        .doc("Goes on with a rebase once its conflicts are resolved, or with `skip` without the commit it is at. Fails "
             "when it is at another `step` by now than the one `info` told.")
        .method("abortRebase", &Viewer::abortRebase)
        .doc("Ends a rebase: all is as before it.")
        .method("pushPlan", &Viewer::pushPlan)
        .doc("What a push would do, for `push`.")
        .method("push", &Viewer::push, {"plan"})
        .doc("Pushes the plan's branch and nothing else. It is a forced push when the plan has `replaced` commits. "
             "Cancelling it stops git.")
        .method("switchTo", &Viewer::switchTo, {"kind", "name"})
        .doc("Switches to a branch, or to the local one of a remote's; answers with its name.")
        .method("createBranch", &Viewer::createBranch, {"name", "from"})
        .doc("Makes a branch at a commit and switches to it.")
        .method("onlyIn", &Viewer::onlyIn, {"kind", "name"})
        .doc("How many commits a branch has that are in no other branch or tag.")
        .method("deleteBranch", &Viewer::deleteBranch, {"kind", "name", "id"})
        .doc("Deletes a branch, merged or not, if it is still at the commit `id`; a remote's one on the remote. "
             "Cancelling that stops git.")
        .property("progress", &Viewer::progress)
        .doc("How far the last fetch or push is: \"Receiving objects: 42%\".")
        .property("version", &Viewer::version)
        .doc("The app's version: \"0.2.0\".")
        .method("leaveUndone", &Viewer::leaveUndone, {"what", "text"})
        .doc("Of a change that waited for its turn when the app was quit at once: it is said in the terminal after the "
             "app has ended. `what`: \"Committing\"; `text`: the message the user wrote for it, \"\" for none.")
        .property("undone", &Viewer::undone)
        .doc("What leaveUndone() was told of this repository's changes, as the terminal is told it.");
}

imlui::Future<Info> Viewer::info() {
    return runAsync([source = m_source](std::stop_token stop) { return source->info(stop); });
}
imlui::Future<std::vector<Commit>> Viewer::log(LogQuery query) {
    return runAsync(
        [source = m_source, query = std::move(query)](std::stop_token stop) { return source->log(query, stop); });
}
imlui::Future<CommitDetails> Viewer::commit(std::string id) {
    return runAsync([source = m_source, id = std::move(id)](std::stop_token stop) { return source->commit(id, stop); });
}
imlui::Future<Diff> Viewer::commitDiff(std::string id, std::string path) {
    return runAsync([source = m_source, id = std::move(id), path = std::move(path)](std::stop_token stop) {
        return source->commitDiff(id, path, stop);
    });
}
imlui::Future<std::vector<WorkFile>> Viewer::status() {
    return runAsync([source = m_source](std::stop_token stop) { return source->status(stop); });
}
imlui::Future<Diff> Viewer::workDiff(std::string path, bool staged) {
    return runAsync([source = m_source, path = std::move(path), staged](std::stop_token stop) {
        return source->workDiff(path, staged, stop);
    });
}
imlui::Future<std::vector<Ref>> Viewer::refs() {
    return runAsync([source = m_source](std::stop_token stop) { return source->refs(stop); });
}
imlui::Future<Signs> Viewer::signs() {
    return runAsync([source = m_source](std::stop_token stop) { return source->signs(stop); });
}
imlui::Future<LastCommit> Viewer::lastCommit() {
    return runAsync([source = m_source](std::stop_token stop) { return source->lastCommit(stop); });
}

imlui::Future<void> Viewer::stage(std::vector<std::string> paths) {
    return runAsync(
        [source = m_source, paths = std::move(paths)](std::stop_token stop) { source->stage(paths, stop); });
}
imlui::Future<void> Viewer::stageWithMarkers(std::vector<std::string> paths) {
    return runAsync(
        [source = m_source, paths = std::move(paths)](std::stop_token stop) { source->stageWithMarkers(paths, stop); });
}
imlui::Future<void> Viewer::unstage(std::vector<std::string> paths) {
    return runAsync(
        [source = m_source, paths = std::move(paths)](std::stop_token stop) { source->unstage(paths, stop); });
}
imlui::Future<void> Viewer::stageLines(std::string path, std::string stamp, std::vector<int> lines) {
    return runAsync([source = m_source, path = std::move(path), stamp = std::move(stamp),
                     lines = std::move(lines)](std::stop_token stop) { source->stageLines(path, stamp, lines, stop); });
}
imlui::Future<void> Viewer::unstageLines(std::string path, std::string stamp, std::vector<int> lines) {
    return runAsync([source = m_source, path = std::move(path), stamp = std::move(stamp), lines = std::move(lines)](
                        std::stop_token stop) { source->unstageLines(path, stamp, lines, stop); });
}
imlui::Future<std::vector<std::string>> Viewer::stageAll() {
    return runAsync([source = m_source](std::stop_token stop) { return source->stageAll(stop); });
}
imlui::Future<void> Viewer::unstageAll() {
    return runAsync([source = m_source](std::stop_token stop) { source->unstageAll(stop); });
}
imlui::Future<RevertPlan> Viewer::revertPlan(std::vector<std::string> paths, bool staged) {
    return runAsync([source = m_source, paths = std::move(paths), staged](std::stop_token stop) {
        return source->revertPlan(paths, staged, stop);
    });
}
imlui::Future<void> Viewer::revert(RevertPlan plan) {
    return runAsync([source = m_source, plan = std::move(plan)](std::stop_token stop) { source->revert(plan, stop); });
}
imlui::Future<std::string> Viewer::makeCommit(std::string message) {
    return runAsync([source = m_source, message = std::move(message)](std::stop_token stop) {
        return source->makeCommit(message, stop);
    });
}
imlui::Future<std::string> Viewer::amend(std::string id, std::string message) {
    return runAsync([source = m_source, id = std::move(id), message = std::move(message)](std::stop_token stop) {
        return source->amend(id, message, stop);
    });
}
imlui::Future<std::string> Viewer::preparedMessage() {
    return runAsync([source = m_source](std::stop_token stop) { return source->preparedMessage(stop); });
}

imlui::Future<void> Viewer::stash(StashRequest request) {
    return runAsync(
        [source = m_source, request = std::move(request)](std::stop_token stop) { source->stash(request, stop); });
}
imlui::Future<Unstashed> Viewer::unstash(std::string id, bool keep) {
    return runAsync([source = m_source, id = std::move(id), keep](std::stop_token stop) {
        return source->unstash(id, keep, stop);
    });
}
imlui::Future<void> Viewer::dropStash(std::string id) {
    return runAsync([source = m_source, id = std::move(id)](std::stop_token stop) { source->dropStash(id, stop); });
}

void Viewer::leaveUndone(std::string what, std::string text) {
    m_undone.emplace_back(m_source.get(), notDoneText(what, text));
}

std::string Viewer::undoneIn(const Source& source) const {
    std::string out;
    for (const auto& [of, text] : m_undone)
        if (of == &source) out += (out.empty() ? "" : "\n\n") + text;
    return out;
}

void Viewer::setProgress(std::string text) {
    m_progress = std::move(text);
    notify("progress");
}
Progress Viewer::tellProgress() {
    setProgress({});
    return [this, viewer = handle()](std::string text) {
        viewer.post([this, text = std::move(text)] { setProgress(text); }); // only while it lives
    };
}

imlui::Future<void> Viewer::fetch(bool all) {
    return runAsync([source = m_source, all, progress = tellProgress()](std::stop_token stop) {
        source->fetch(all, progress, stop);
    });
}
imlui::Future<Pulled> Viewer::integrate(PullWay way, Checkout asked) {
    return runAsync([source = m_source, way, asked = std::move(asked)](std::stop_token stop) {
        return source->integrate(way, asked, stop);
    });
}
imlui::Future<void> Viewer::abortMerge() {
    return runAsync([source = m_source](std::stop_token stop) { source->abortMerge(stop); });
}
imlui::Future<Distance> Viewer::distance(RefKind kind, std::string name) {
    return runAsync([source = m_source, kind, name = std::move(name)](std::stop_token stop) {
        return source->distance(kind, name, stop);
    });
}
imlui::Future<Pulled> Viewer::mergeIn(RefKind kind, std::string name, Checkout into) {
    return runAsync([source = m_source, kind, name = std::move(name), into = std::move(into)](std::stop_token stop) {
        return source->mergeIn(kind, name, into, stop);
    });
}
imlui::Future<Pulled> Viewer::rebaseOnto(RefKind kind, std::string name, Checkout rebased) {
    return runAsync([source = m_source, kind, name = std::move(name), rebased = std::move(rebased)](
                        std::stop_token stop) { return source->rebaseOnto(kind, name, rebased, stop); });
}
imlui::Future<Pulled> Viewer::continueRebase(bool skip, int step) {
    return runAsync(
        [source = m_source, skip, step](std::stop_token stop) { return source->continueRebase(skip, step, stop); });
}
imlui::Future<void> Viewer::abortRebase() {
    return runAsync([source = m_source](std::stop_token stop) { source->abortRebase(stop); });
}
imlui::Future<PushPlan> Viewer::pushPlan() {
    return runAsync([source = m_source](std::stop_token stop) { return source->pushPlan(stop); });
}
imlui::Future<void> Viewer::push(PushPlan plan) {
    return runAsync([source = m_source, plan = std::move(plan), progress = tellProgress()](std::stop_token stop) {
        source->push(plan, progress, stop);
    });
}
imlui::Future<std::string> Viewer::switchTo(RefKind kind, std::string name) {
    return runAsync([source = m_source, kind, name = std::move(name)](std::stop_token stop) {
        return source->switchTo(kind, name, stop);
    });
}
imlui::Future<void> Viewer::createBranch(std::string name, std::string from) {
    return runAsync([source = m_source, name = std::move(name), from = std::move(from)](std::stop_token stop) {
        source->createBranch(name, from, stop);
    });
}
imlui::Future<int> Viewer::onlyIn(RefKind kind, std::string name) {
    return runAsync([source = m_source, kind, name = std::move(name)](std::stop_token stop) {
        return source->onlyIn(kind, name, stop);
    });
}
imlui::Future<void> Viewer::deleteBranch(RefKind kind, std::string name, std::string id) {
    return runAsync([source = m_source, kind, name = std::move(name), id = std::move(id), progress = tellProgress()](
                        std::stop_token stop) { source->deleteBranch(kind, name, id, progress, stop); });
}

} // namespace git
