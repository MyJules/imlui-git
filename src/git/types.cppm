// What the app knows about a repository: plain values, which scripts get as tables.
export module git.types;

import std;

import imlui;

export namespace git {

enum class RefKind { Head /* only while it is detached */, Branch, Remote, Tag };
enum class Change { Added, Modified, Deleted, Renamed, Copied, TypeChanged, Untracked, Conflicted };
enum class LineKind { Hunk, Context, Added, Deleted, Note };

/// Told how far a long call is ("Receiving objects: 42%"), from any thread.
using Progress = std::function<void(std::string)>;

/// The repository and where its HEAD is.
struct Info {
    std::string root;     ///< its work tree's folder
    std::string name;     ///< the folder's name
    std::string branch;   ///< "" when HEAD is detached
    std::string head;     ///< HEAD's commit id; "" before the first commit
    std::string upstream; ///< "origin/main"; "" without one
    int ahead = 0, behind = 0;
    bool merging = false;    ///< a merge waits for its commit
    bool rebasing = false;   ///< a rebase waits: for resolved conflicts, or for what it was told to stop for
    std::string rebased;     ///< the branch it is of; "" without one. `branch` is "" meanwhile
    int step = 0, steps = 0; ///< where it is: the 2nd commit of 5
    int stashes = 0;
    std::vector<std::string> remotes;
    bool upstreamGone = false; ///< it has one by its config, which isn't there: deleted on the remote, or never fetched
    /// What else git is in the middle of, begun in a terminal and finished there: "am", "cherry-pick", "revert",
    /// "bisect"; "" for nothing.
    std::string underWay;
    /// The rebase has stopped where its list of steps says so (`edit`, `break`, an `exec` that failed), not for
    /// conflicts: there is no commit to leave out.
    bool paused = false;
    bool operator==(const Info&) const = default;
};

/// A name on a commit: a label in the list of commits.
struct Label {
    RefKind kind = RefKind::Branch;
    std::string name; ///< short: "main", "origin/main", "v1.0"
    bool operator==(const Label&) const = default;
};

struct Commit {
    std::string id; ///< whole
    std::string shortId;
    std::string author, email;
    std::int64_t time = 0; ///< the author's, Unix seconds
    std::string subject;
    std::vector<std::string> parents;
    std::vector<Label> labels;
    bool operator==(const Commit&) const = default;
};

/// A file of a commit, against its first parent.
struct CommitFile {
    std::string path;
    std::string oldPath; ///< of a rename or a copy, else ""
    Change change = Change::Modified;
    int added = 0, deleted = 0; ///< lines
    bool binary = false;
    bool operator==(const CommitFile&) const = default;
};

struct CommitDetails {
    Commit commit;
    std::string body; ///< the message without its subject
    std::vector<CommitFile> files;
    /// What the files lack, for the user: "" for nothing. In a partial clone their lines aren't counted, nor renames
    /// found, when git has no texts of them.
    std::string note;
    bool operator==(const CommitDetails&) const = default;
};

/// A changed file of the work tree. It has both changes when it was staged and then changed again.
struct WorkFile {
    std::string path;
    std::string oldPath;
    std::optional<Change> staged;   ///< between HEAD and the index
    std::optional<Change> unstaged; ///< between the index and the disk; Untracked, Conflicted
    /// An untracked folder that is a repository of its own, which `stageAll` leaves out. Known while the untracked
    /// files are listed each, not by folder.
    bool repository = false;
    bool operator==(const WorkFile&) const = default;
};

struct DiffLine {
    LineKind kind = LineKind::Context;
    std::optional<int> oldLine, newLine; ///< 1-based, where the line is in each
    std::string text;                    ///< without the +, - or space; a hunk's is what follows its second @@
    bool operator==(const DiffLine&) const = default;
};

struct Diff {
    std::vector<DiffLine> lines;
    bool binary = false;
    bool truncated = false; ///< longer than is shown
    std::string stamp;      ///< names this very diff, for staging lines of it; "" when that can't be done
    bool operator==(const Diff&) const = default;
};

/// The commit an amend would replace.
struct LastCommit {
    std::string id;
    std::string shortId;
    std::string message; ///< whole
    std::string pushed;  ///< a remote's branch that has it already, "origin/main"; "" when none does
    bool operator==(const LastCommit&) const = default;
};

/// The part of a file's changes that something is about.
enum class Section {
    Unstaged, ///< between the index and the disk
    Staged    ///< between the last commit and the index
};
/// The app's word for it: whether what is staged is meant.
[[nodiscard]] constexpr Section sectionOf(bool staged) { return staged ? Section::Staged : Section::Unstaged; }

/// What tells that something was changed, by whomever: another text than before.
struct Signs {
    std::string history; ///< of HEAD, the branches, the tags, a merge
    std::string files;   ///< of the index and the work tree
    bool operator==(const Signs&) const = default;
};

/// A branch or a tag.
struct Ref {
    RefKind kind = RefKind::Branch;
    std::string name;
    std::string id; ///< its commit
    bool current = false;
    std::string upstream;
    int ahead = 0, behind = 0;
    std::int64_t time = 0; ///< its commit's
    std::string subject;
    bool upstreamGone = false; ///< as Info's
    bool operator==(const Ref&) const = default;
};

/// Which commits to list.
struct LogQuery {
    std::string ref;      ///< a branch, a tag or an id; "": HEAD
    std::string search;   ///< in the message or the author, any case; "": all
    std::string path;     ///< only commits that changed it; "": all
    bool stashes = false; ///< the stashes instead of a ref's commits: each is one
    int skip = 0;
    int count = 200;
    bool operator==(const LogQuery&) const = default;
};

/// What a revert does with a file.
enum class RevertWay {
    Restore, ///< the version of the last commit comes back, or the staged one
    Delete,  ///< the file goes for good: git has no other version of it
    Unstage, ///< the file itself stays, as it is ignored, or isn't there; only git forgets what is staged
    Leave    ///< nothing: `why` says what could go wrong
};

struct RevertFile {
    std::string path;
    RevertWay way = RevertWay::Leave;
    std::string why; ///< of Leave: "a submodule"
    Change change = Change::Modified;
    bool there = false; ///< it is on the disk
    bool both = false;  ///< it has staged changes and others; only one of the two is reverted
    std::string stamp;  ///< another one means that the file has changed since
    bool operator==(const RevertFile&) const = default;
};

/// What a revert does, with every file it is about.
struct RevertPlan {
    bool staged = false; ///< back to the last commit, else to what is staged
    std::vector<RevertFile> files;
    bool operator==(const RevertPlan&) const = default;
};

/// What of the changes goes in a stash.
enum class StashPart {
    Everything, ///< all that is staged or not, and the untracked files if they are asked for
    Staged,     ///< what is staged, and nothing else
    File        ///< one file, what is staged of it and what isn't
};

struct StashRequest {
    StashPart part = StashPart::Everything;
    std::string path;       ///< of File's; "new/" for the untracked files in it
    bool untracked = false; ///< with Everything: the untracked files too
    std::string message;    ///< "": git's own
    bool operator==(const StashRequest&) const = default;
};

/// What came of bringing a stash back.
struct Unstashed {
    std::vector<std::string> conflicts; ///< the files in conflict; with any the stash is still there
    bool resolved = false; ///< git resolved its conflicts as the user did before (rerere): the stash is still there
    bool operator==(const Unstashed&) const = default;
};

/// How a pull brings the upstream's commits in, once both sides have some.
enum class PullWay {
    Ask,
    Merge,
    Rebase,
    Forward ///< as Ask, and nothing but a fast-forward either: not the merge commit the user's config may ask for
};
enum class PullResult {
    UpToDate,
    FastForward,
    Merged,
    Rebased,
    Diverged,        ///< both sides have commits, and the way was Ask: nothing was done
    Conflicts,       ///< a merge with conflicts, left to be resolved
    RebaseConflicts, ///< a rebase that waits for them to be resolved
    NotForward       ///< the way was Forward, and the user's config asks for a merge commit: nothing was done
};

struct Pulled {
    PullResult result = PullResult::UpToDate;
    int ahead = 0, behind = 0;      ///< before it
    std::vector<std::string> files; ///< in conflict
    PullWay usual = PullWay::Merge; ///< what the user's config says
    /// It has stopped as for conflicts, and git resolved them all as the user did before (rerere): `files` is empty
    bool resolved = false;
    bool operator==(const Pulled&) const = default;
};

/// What was checked out when the user was asked about a change of it: nothing is to be done with anything else.
struct Checkout {
    std::string branch; ///< Info::branch
    std::string id;     ///< Info::head
    bool operator==(const Checkout&) const = default;
};

/// How far the checked out branch and another one are apart.
struct Distance {
    int ours = 0, theirs = 0; ///< commits only it has, and only the other one
    int pushed = 0;           ///< of ours those a remote has already, as far as is known
    bool operator==(const Distance&) const = default;
};

/// What a push would do.
struct PushPlan {
    std::string branch;
    std::string remote;
    std::string target;               ///< the branch's name there
    bool publish = false;             ///< the branch has no upstream yet: the push makes it one
    int commits = 0;                  ///< that the remote doesn't have, as far as is known
    std::vector<std::string> remotes; ///< to publish it to
    std::string id;                   ///< the branch's commit
    /// Commits only the remote's branch has, as far as is known: with some the push is a forced one, that replaces
    /// them. None of a branch that is published.
    int replaced = 0;
    int foreign = 0;   ///< of those the ones that were never in this branch, as far as its reflog says
    std::string there; ///< the commit the remote's branch is at then
    /// The branch follows a local one (`git switch --track -c next main`), which stays its upstream when it is
    /// published.
    bool followsLocal = false;
    /// The remote has no branch of that name yet, as far as is known: the push makes one there. Also one that isn't
    /// published, which goes to another remote than its upstream's.
    bool isNew = false;
    bool operator==(const PushPlan&) const = default;
};

/// One of several repositories in a folder, as their list shows it.
struct RepoLine {
    std::string name;     ///< its folder's
    bool known = false;   ///< it was read: what follows is of then
    std::string problem;  ///< why it couldn't be read; "" when it could
    std::string branch;   ///< "" when HEAD is detached
    std::string head;     ///< HEAD's commit id
    std::string upstream; ///< "" without one
    int ahead = 0, behind = 0;
    bool upstreamGone = false;
    std::string waits; ///< what waits to be finished: "merge", "rebase", "am", "cherry-pick", "revert", "bisect"; ""
    int changed = 0;   ///< files
    int conflicts = 0; ///< of them
    std::string doing; ///< what is done to it now, with all of them: "Fetching", "Pulling", "Pushing"; "" for nothing
    std::string progress; ///< how far that is: "Receiving objects: 42%"
    /// Of the last one: "done", "left" (nothing was done, `result` says why), "failed", "none" (there was nothing to
    /// do, as without a remote); ""
    std::string outcome;
    std::string result; ///< in a few words: "3 new commits"
    std::string detail; ///< of a failed one: all git said
    int stashes = 0;
    bool remote = false; ///< it has a remote: a branch without an upstream isn't on it yet
    /// What the summary of all of them counts the last one as: "moved forward", "went apart", "failed"; "" for nothing
    std::string kind;
    bool operator==(const RepoLine&) const = default;
};

/// What pushing one of several repositories would do.
struct PushOffer {
    int index = 0; ///< the repository's place in their list, from 1
    std::string name;
    PushPlan plan;
    std::string left; ///< why it isn't pushed with the others; "" when it is
    bool operator==(const PushOffer&) const = default;
};

} // namespace git

export template <>
struct imlui::EnumNames<git::PullWay> {
    static constexpr std::string_view name = "GitPullWay";
    static constexpr std::pair<git::PullWay, std::string_view> values[] = {
        {git::PullWay::Ask, "ask"},
        {git::PullWay::Merge, "merge"},
        {git::PullWay::Rebase, "rebase"},
        {git::PullWay::Forward, "forward"},
    };
};
export template <>
struct imlui::EnumNames<git::PullResult> {
    static constexpr std::string_view name = "GitPullResult";
    static constexpr std::pair<git::PullResult, std::string_view> values[] = {
        {git::PullResult::UpToDate, "upToDate"},
        {git::PullResult::FastForward, "fastForward"},
        {git::PullResult::Merged, "merged"},
        {git::PullResult::Rebased, "rebased"},
        {git::PullResult::Diverged, "diverged"},
        {git::PullResult::Conflicts, "conflicts"},
        {git::PullResult::RebaseConflicts, "rebaseConflicts"},
        {git::PullResult::NotForward, "notForward"},
    };
};
export template <>
struct imlui::EnumNames<git::RevertWay> {
    static constexpr std::string_view name = "GitRevertWay";
    static constexpr std::pair<git::RevertWay, std::string_view> values[] = {
        {git::RevertWay::Restore, "restore"},
        {git::RevertWay::Delete, "delete"},
        {git::RevertWay::Unstage, "unstage"},
        {git::RevertWay::Leave, "leave"},
    };
};
export template <>
struct imlui::EnumNames<git::StashPart> {
    static constexpr std::string_view name = "GitStashPart";
    static constexpr std::pair<git::StashPart, std::string_view> values[] = {
        {git::StashPart::Everything, "everything"},
        {git::StashPart::Staged, "staged"},
        {git::StashPart::File, "file"},
    };
};
export template <>
struct imlui::EnumNames<git::RefKind> {
    static constexpr std::string_view name = "GitRefKind";
    static constexpr std::pair<git::RefKind, std::string_view> values[] = {
        {git::RefKind::Head, "head"},
        {git::RefKind::Branch, "branch"},
        {git::RefKind::Remote, "remote"},
        {git::RefKind::Tag, "tag"},
    };
};
export template <>
struct imlui::EnumNames<git::Change> {
    static constexpr std::string_view name = "GitChange";
    static constexpr std::pair<git::Change, std::string_view> values[] = {
        {git::Change::Added, "added"},         {git::Change::Modified, "modified"},
        {git::Change::Deleted, "deleted"},     {git::Change::Renamed, "renamed"},
        {git::Change::Copied, "copied"},       {git::Change::TypeChanged, "typeChanged"},
        {git::Change::Untracked, "untracked"}, {git::Change::Conflicted, "conflicted"},
    };
};
export template <>
struct imlui::EnumNames<git::LineKind> {
    static constexpr std::string_view name = "GitLineKind";
    static constexpr std::pair<git::LineKind, std::string_view> values[] = {
        {git::LineKind::Hunk, "hunk"},       {git::LineKind::Context, "context"}, {git::LineKind::Added, "added"},
        {git::LineKind::Deleted, "deleted"}, {git::LineKind::Note, "note"},
    };
};

export template <>
struct imlui::LuaFields<git::Info> {
    static constexpr std::string_view name = "GitInfo";
    static constexpr std::tuple fields{
        imlui::field("root", &git::Info::root),         imlui::field("name", &git::Info::name),
        imlui::field("branch", &git::Info::branch),     imlui::field("head", &git::Info::head),
        imlui::field("upstream", &git::Info::upstream), imlui::field("ahead", &git::Info::ahead),
        imlui::field("behind", &git::Info::behind),     imlui::field("merging", &git::Info::merging),
        imlui::field("remotes", &git::Info::remotes),   imlui::field("stashes", &git::Info::stashes),
        imlui::field("rebasing", &git::Info::rebasing), imlui::field("rebased", &git::Info::rebased),
        imlui::field("step", &git::Info::step),         imlui::field("steps", &git::Info::steps),
        imlui::field("upstreamGone", &git::Info::upstreamGone), imlui::field("underWay", &git::Info::underWay),
        imlui::field("paused", &git::Info::paused)};
};
export template <>
struct imlui::LuaFields<git::Checkout> {
    static constexpr std::string_view name = "GitCheckout";
    static constexpr std::tuple fields{imlui::field("branch", &git::Checkout::branch),
                                       imlui::field("id", &git::Checkout::id)};
};
export template <>
struct imlui::LuaFields<git::Distance> {
    static constexpr std::string_view name = "GitDistance";
    static constexpr std::tuple fields{imlui::field("ours", &git::Distance::ours),
                                       imlui::field("theirs", &git::Distance::theirs),
                                       imlui::field("pushed", &git::Distance::pushed)};
};
export template <>
struct imlui::LuaFields<git::StashRequest> {
    static constexpr std::string_view name = "GitStashRequest";
    static constexpr std::tuple fields{
        imlui::field("part", &git::StashRequest::part), imlui::field("path", &git::StashRequest::path),
        imlui::field("untracked", &git::StashRequest::untracked), imlui::field("message", &git::StashRequest::message)};
};
export template <>
struct imlui::LuaFields<git::Unstashed> {
    static constexpr std::string_view name = "GitUnstashed";
    static constexpr std::tuple fields{imlui::field("conflicts", &git::Unstashed::conflicts),
                                       imlui::field("resolved", &git::Unstashed::resolved)};
};
export template <>
struct imlui::LuaFields<git::Pulled> {
    static constexpr std::string_view name = "GitPulled";
    static constexpr std::tuple fields{
        imlui::field("result", &git::Pulled::result), imlui::field("ahead", &git::Pulled::ahead),
        imlui::field("behind", &git::Pulled::behind), imlui::field("files", &git::Pulled::files),
        imlui::field("usual", &git::Pulled::usual), imlui::field("resolved", &git::Pulled::resolved)};
};
export template <>
struct imlui::LuaFields<git::RevertFile> {
    static constexpr std::string_view name = "GitRevertFile";
    static constexpr std::tuple fields{
        imlui::field("path", &git::RevertFile::path),   imlui::field("way", &git::RevertFile::way),
        imlui::field("why", &git::RevertFile::why),     imlui::field("change", &git::RevertFile::change),
        imlui::field("there", &git::RevertFile::there), imlui::field("both", &git::RevertFile::both),
        imlui::field("stamp", &git::RevertFile::stamp)};
};
export template <>
struct imlui::LuaFields<git::RevertPlan> {
    static constexpr std::string_view name = "GitRevertPlan";
    static constexpr std::tuple fields{imlui::field("staged", &git::RevertPlan::staged),
                                       imlui::field("files", &git::RevertPlan::files)};
};
export template <>
struct imlui::LuaFields<git::PushPlan> {
    static constexpr std::string_view name = "GitPushPlan";
    static constexpr std::tuple fields{
        imlui::field("branch", &git::PushPlan::branch),   imlui::field("remote", &git::PushPlan::remote),
        imlui::field("target", &git::PushPlan::target),   imlui::field("publish", &git::PushPlan::publish),
        imlui::field("commits", &git::PushPlan::commits), imlui::field("remotes", &git::PushPlan::remotes),
        imlui::field("id", &git::PushPlan::id),           imlui::field("replaced", &git::PushPlan::replaced),
        imlui::field("foreign", &git::PushPlan::foreign), imlui::field("there", &git::PushPlan::there),
        imlui::field("followsLocal", &git::PushPlan::followsLocal), imlui::field("isNew", &git::PushPlan::isNew)};
};
export template <>
struct imlui::LuaFields<git::Label> {
    static constexpr std::string_view name = "GitLabel";
    static constexpr std::tuple fields{imlui::field("kind", &git::Label::kind),
                                       imlui::field("name", &git::Label::name)};
};
export template <>
struct imlui::LuaFields<git::Commit> {
    static constexpr std::string_view name = "GitCommit";
    static constexpr std::tuple fields{
        imlui::field("id", &git::Commit::id),           imlui::field("shortId", &git::Commit::shortId),
        imlui::field("author", &git::Commit::author),   imlui::field("email", &git::Commit::email),
        imlui::field("time", &git::Commit::time),       imlui::field("subject", &git::Commit::subject),
        imlui::field("parents", &git::Commit::parents), imlui::field("labels", &git::Commit::labels)};
};
export template <>
struct imlui::LuaFields<git::CommitFile> {
    static constexpr std::string_view name = "GitCommitFile";
    static constexpr std::tuple fields{
        imlui::field("path", &git::CommitFile::path),       imlui::field("oldPath", &git::CommitFile::oldPath),
        imlui::field("change", &git::CommitFile::change),   imlui::field("added", &git::CommitFile::added),
        imlui::field("deleted", &git::CommitFile::deleted), imlui::field("binary", &git::CommitFile::binary)};
};
export template <>
struct imlui::LuaFields<git::CommitDetails> {
    static constexpr std::string_view name = "GitCommitDetails";
    static constexpr std::tuple fields{imlui::field("commit", &git::CommitDetails::commit),
                                       imlui::field("body", &git::CommitDetails::body),
                                       imlui::field("files", &git::CommitDetails::files),
                                       imlui::field("note", &git::CommitDetails::note)};
};
export template <>
struct imlui::LuaFields<git::WorkFile> {
    static constexpr std::string_view name = "GitWorkFile";
    static constexpr std::tuple fields{
        imlui::field("path", &git::WorkFile::path), imlui::field("oldPath", &git::WorkFile::oldPath),
        imlui::field("staged", &git::WorkFile::staged), imlui::field("unstaged", &git::WorkFile::unstaged),
        imlui::field("repository", &git::WorkFile::repository)};
};
export template <>
struct imlui::LuaFields<git::DiffLine> {
    static constexpr std::string_view name = "GitDiffLine";
    static constexpr std::tuple fields{
        imlui::field("kind", &git::DiffLine::kind), imlui::field("oldLine", &git::DiffLine::oldLine),
        imlui::field("newLine", &git::DiffLine::newLine), imlui::field("text", &git::DiffLine::text)};
};
export template <>
struct imlui::LuaFields<git::Diff> {
    static constexpr std::string_view name = "GitDiff";
    static constexpr std::tuple fields{
        imlui::field("lines", &git::Diff::lines), imlui::field("binary", &git::Diff::binary),
        imlui::field("truncated", &git::Diff::truncated), imlui::field("stamp", &git::Diff::stamp)};
};
export template <>
struct imlui::LuaFields<git::LastCommit> {
    static constexpr std::string_view name = "GitLastCommit";
    static constexpr std::tuple fields{
        imlui::field("id", &git::LastCommit::id), imlui::field("shortId", &git::LastCommit::shortId),
        imlui::field("message", &git::LastCommit::message), imlui::field("pushed", &git::LastCommit::pushed)};
};
export template <>
struct imlui::LuaFields<git::Signs> {
    static constexpr std::string_view name = "GitSigns";
    static constexpr std::tuple fields{imlui::field("history", &git::Signs::history),
                                       imlui::field("files", &git::Signs::files)};
};
export template <>
struct imlui::LuaFields<git::Ref> {
    static constexpr std::string_view name = "GitRef";
    static constexpr std::tuple fields{imlui::field("kind", &git::Ref::kind),
                                       imlui::field("name", &git::Ref::name),
                                       imlui::field("id", &git::Ref::id),
                                       imlui::field("current", &git::Ref::current),
                                       imlui::field("upstream", &git::Ref::upstream),
                                       imlui::field("upstreamGone", &git::Ref::upstreamGone),
                                       imlui::field("ahead", &git::Ref::ahead),
                                       imlui::field("behind", &git::Ref::behind),
                                       imlui::field("time", &git::Ref::time),
                                       imlui::field("subject", &git::Ref::subject)};
};
export template <>
struct imlui::LuaFields<git::LogQuery> {
    static constexpr std::string_view name = "GitLogQuery";
    static constexpr std::tuple fields{
        imlui::field("ref", &git::LogQuery::ref),     imlui::field("search", &git::LogQuery::search),
        imlui::field("path", &git::LogQuery::path),   imlui::field("skip", &git::LogQuery::skip),
        imlui::field("count", &git::LogQuery::count), imlui::field("stashes", &git::LogQuery::stashes)};
};
export template <>
struct imlui::LuaFields<git::RepoLine> {
    static constexpr std::string_view name = "GitRepoLine";
    static constexpr std::tuple fields{
        imlui::field("name", &git::RepoLine::name),         imlui::field("known", &git::RepoLine::known),
        imlui::field("problem", &git::RepoLine::problem),   imlui::field("branch", &git::RepoLine::branch),
        imlui::field("head", &git::RepoLine::head),         imlui::field("upstream", &git::RepoLine::upstream),
        imlui::field("ahead", &git::RepoLine::ahead),       imlui::field("behind", &git::RepoLine::behind),
        imlui::field("upstreamGone", &git::RepoLine::upstreamGone), imlui::field("waits", &git::RepoLine::waits),
        imlui::field("changed", &git::RepoLine::changed),   imlui::field("conflicts", &git::RepoLine::conflicts),
        imlui::field("doing", &git::RepoLine::doing),       imlui::field("progress", &git::RepoLine::progress),
        imlui::field("outcome", &git::RepoLine::outcome),   imlui::field("result", &git::RepoLine::result),
        imlui::field("detail", &git::RepoLine::detail),     imlui::field("stashes", &git::RepoLine::stashes),
        imlui::field("remote", &git::RepoLine::remote),     imlui::field("kind", &git::RepoLine::kind)};
};
export template <>
struct imlui::LuaFields<git::PushOffer> {
    static constexpr std::string_view name = "GitPushOffer";
    static constexpr std::tuple fields{imlui::field("index", &git::PushOffer::index),
                                       imlui::field("name", &git::PushOffer::name),
                                       imlui::field("plan", &git::PushOffer::plan),
                                       imlui::field("left", &git::PushOffer::left)};
};
