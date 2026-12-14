// Where a repository's data comes from: the git program in the app, made-up data in the screens' tests.
export module git.source;

import std;

import git.types;

export namespace git {

/// Read only. Every call is on a worker thread, several at once, and may take long: it returns early once `stop` is
/// requested. Failures throw std::runtime_error with a message for the user.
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
};

} // namespace git
