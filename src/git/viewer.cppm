// The `git` global: a Source's calls as futures, run on the background pool.
export module git.viewer;

import std;

import imlui;
import git.source;
import git.types;

export namespace git {

class Viewer final : public imlui::ScriptObject {
public:
    static void declare(imlui::TypeBuilder<Viewer>& type);

    /// Registers the Lua global `git`. `host`: the imlui::Engine, or a UI test's imlui::testing::TestHost.
    template <class Host> static void install(Host& host, std::shared_ptr<Source> source) {
        auto viewer = std::make_shared<Viewer>();
        viewer->m_source = std::move(source);
        host.registerSingleton("git", viewer);
    }

    imlui::Future<Info> info();
    imlui::Future<std::vector<Commit>> log(LogQuery query);
    imlui::Future<CommitDetails> commit(std::string id);
    imlui::Future<Diff> commitDiff(std::string id, std::string path);
    imlui::Future<std::vector<WorkFile>> status();
    imlui::Future<Diff> workDiff(std::string path, bool staged);
    imlui::Future<std::vector<Ref>> refs();

    imlui::Future<void> stage(std::vector<std::string> paths);
    imlui::Future<void> unstage(std::vector<std::string> paths);
    imlui::Future<void> stageAll();
    imlui::Future<void> unstageAll();
    imlui::Future<std::string> makeCommit(std::string message);
    imlui::Future<std::string> preparedMessage();

private:
    std::shared_ptr<Source> m_source;
};

} // namespace git

module :private;

namespace git {

void Viewer::declare(imlui::TypeBuilder<Viewer>& type) {
    type.doc("The repository the app shows. Every call answers with a future, which fails with a message.")
        .method("info", &Viewer::info)
        .doc("The repository and where its HEAD is.")
        .method("log", &Viewer::log, {"query"})
        .doc("Commits, the newest first: `git:log { search = \"fix\", skip = 200 }`.")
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
        .method("stage", &Viewer::stage, {"paths"})
        .doc("Stages files as they are on the disk, which also says that a conflict is resolved. The calls that change "
             "the repository wait for each other, and one that has begun is finished, also when the app quits.")
        .method("unstage", &Viewer::unstage, {"paths"})
        .doc("Puts files back in the index as they were committed.")
        .method("stageAll", &Viewer::stageAll)
        .doc("Stages all but the files in conflict.")
        .method("unstageAll", &Viewer::unstageAll)
        .doc("Leaves nothing staged.")
        .method("makeCommit", &Viewer::makeCommit, {"message"})
        .doc("Commits what is staged; answers with the new commit's short id.")
        .method("preparedMessage", &Viewer::preparedMessage)
        .doc("The message git has ready for the next commit, as for a merge; an empty one without.");
}

imlui::Future<Info> Viewer::info() {
    return runAsync([source = m_source](std::stop_token stop) { return source->info(stop); });
}
imlui::Future<std::vector<Commit>> Viewer::log(LogQuery query) {
    return runAsync([source = m_source, query = std::move(query)](std::stop_token stop) { return source->log(query, stop); });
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

imlui::Future<void> Viewer::stage(std::vector<std::string> paths) {
    return runAsync([source = m_source, paths = std::move(paths)](std::stop_token stop) { source->stage(paths, stop); });
}
imlui::Future<void> Viewer::unstage(std::vector<std::string> paths) {
    return runAsync([source = m_source, paths = std::move(paths)](std::stop_token stop) { source->unstage(paths, stop); });
}
imlui::Future<void> Viewer::stageAll() {
    return runAsync([source = m_source](std::stop_token stop) { source->stageAll(stop); });
}
imlui::Future<void> Viewer::unstageAll() {
    return runAsync([source = m_source](std::stop_token stop) { source->unstageAll(stop); });
}
imlui::Future<std::string> Viewer::makeCommit(std::string message) {
    return runAsync([source = m_source, message = std::move(message)](std::stop_token stop) {
        return source->makeCommit(message, stop);
    });
}
imlui::Future<std::string> Viewer::preparedMessage() {
    return runAsync([source = m_source](std::stop_token stop) { return source->preparedMessage(stop); });
}

} // namespace git
