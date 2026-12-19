// What there is in a repository, as far as what the app does depends on it. Paths are git's here, not shownPath()'s.
export module git.queries;

import std;

import git.changed;
import git.messages;
import git.parse;
import git.path_text;
import git.runner;
import git.text_pieces;
import git.types;
import wrap.process;

export namespace git {

/// The commit `revision` names, "" when there is none.
[[nodiscard]] std::string commitAt(Git& git, const std::string& revision, const std::stop_token& stop = {});
[[nodiscard]] bool exists(Git& git, const std::string& revision, const std::stop_token& stop = {});
/// How many there are. `revisions`: `git rev-list`'s arguments.
[[nodiscard]] int countCommits(Git& git, Arguments revisions, const std::stop_token& stop = {});

/// The branch that is checked out; throws without one.
[[nodiscard]] std::string currentBranch(Git& git, const std::stop_token& stop = {});
/// "refs/heads/" and the like.
[[nodiscard]] std::string_view prefixOf(RefKind kind);
/// A ref's whole name; throws when there is none.
[[nodiscard]] std::string fullName(Git& git, RefKind kind, const std::string& name);
/// "origin/topic" as the remote and the branch's name there.
[[nodiscard]] std::pair<std::string, std::string> splitRemote(Git& git, const std::string& name);
/// The names of the remotes.
[[nodiscard]] std::vector<std::string> remotes(Git& git, const std::stop_token& stop = {});

/// Whether git waits for a merge's commit.
[[nodiscard]] bool merging(Git& git, const std::stop_token& stop = {});
[[nodiscard]] bool rebasing(Git& git, const std::stop_token& stop = {});
/// Info::underWay.
[[nodiscard]] std::string underWay(Git& git, const std::stop_token& stop = {});
struct RebaseState {
    std::string branch;      ///< the ref's whole name
    int step = 0, steps = 0; ///< of the commits in its list of steps, not of the others (`exec`, `break`, `label`)
    bool paused = false;     ///< Info::paused
};
/// Of the rebase that waits.
[[nodiscard]] RebaseState rebaseState(Git& git, const std::stop_token& stop = {});
/// The steps of the rebase that waits, without git's comments: those it has done, the one it has stopped at last, or
/// those still to do. Empty for one of `git rebase --apply`, which has no such list.
enum class RebaseSteps { Done, ToDo };
[[nodiscard]] std::vector<std::string> rebaseSteps(Git& git, RebaseSteps which, const std::stop_token& stop = {});
/// The commit an amend would replace; throws when one isn't to be made now.
[[nodiscard]] std::string commitToAmend(Git& git, const std::stop_token& stop = {});

/// The untracked files a list of files is to have.
enum class Untracked { Each, ByFolder, None };
/// `git status`'s option for it.
[[nodiscard]] std::string untrackedOption(Untracked untracked);
/// The work tree's files.
[[nodiscard]] std::vector<WorkFile> workFiles(Git& git, Untracked untracked, const std::stop_token& stop = {});
/// What has a command look at the files `paths` and those in them alone: `--` and the paths, but "". Nothing, which is
/// all files, when they are too many for a command line. Not for no paths.
[[nodiscard]] Arguments onlyThese(const std::vector<std::string>& paths);
/// The changed files, each with its own change: a rename is two of them. `only`: onlyThese()'s, or all of them.
[[nodiscard]] std::vector<Changed> changedFiles(Git& git, const Arguments& only = {});
/// What two commits or trees have different.
[[nodiscard]] std::vector<Changed> changesBetween(Git& git, const std::string& before, const std::string& after);
[[nodiscard]] std::vector<std::string> conflicts(Git& git);
/// Throws with a list of them when there are any.
void requireNoConflicts(Git& git);
[[nodiscard]] bool nothingStaged(Git& git);
/// Whether git, in what it `said` when it stopped for conflicts, resolved some as the user did before (rerere). With
/// none left in conflict then, it has staged them all (rerere.autoUpdate).
[[nodiscard]] bool resolvedAsBefore(std::string_view said);
/// Those of `names` that git is told to ignore, whether it tracks them or not.
[[nodiscard]] std::vector<std::string> ignoredOf(Git& git, const std::vector<std::string>& names);

/// The commit that has a stash's untracked files, "" when there is none or `id` isn't a stash.
[[nodiscard]] std::string untrackedOf(Git& git, const std::string& id, std::size_t parents,
                                      const std::stop_token& stop = {});

/// The value of a setting in lower case; "" without one.
[[nodiscard]] std::string setting(Git& git, const std::string& name, const std::stop_token& stop = {});
/// Whether that value is one of git's words for false.
[[nodiscard]] bool isOff(std::string_view setting);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// The first word of a file of git's own, "" without one.
std::string wordIn(const fs::path& file) {
    std::string word;
    std::ifstream{file, std::ios::binary} >> word;
    return word;
}

int numberIn(const fs::path& file) {
    int number = 0;
    std::ifstream{file, std::ios::binary} >> number;
    return number;
}

} // namespace

std::string_view prefixOf(RefKind kind) {
    return kind == RefKind::Remote ? remoteRefs : kind == RefKind::Tag ? tagRefs : branchRefs;
}

std::string untrackedOption(Untracked untracked) {
    const std::string_view files = untracked == Untracked::Each       ? "all"
                                   : untracked == Untracked::ByFolder ? "normal"
                                                                      : "no";
    return std::format("--untracked-files={}", files);
}

bool isOff(std::string_view setting) {
    return setting == "false" || setting == "no" || setting == "off" || setting == "0";
}

bool exists(Git& git, const std::string& revision, const std::stop_token& stop) {
    return !commitAt(git, revision, stop).empty();
}

std::string commitAt(Git& git, const std::string& revision, const std::stop_token& stop) {
    return firstLine(
        git.read({"rev-parse", "--verify", "--quiet", "--end-of-options", revision + "^{commit}"}, stop).out);
}

int countCommits(Git& git, Arguments revisions, const std::stop_token& stop) {
    revisions.insert(revisions.begin(), {"rev-list", "--count"});
    const std::string out = git.readText(std::move(revisions), stop);
    int number = 0;
    std::from_chars(out.data(), out.data() + out.size(), number);
    return number;
}

std::string currentBranch(Git& git, const std::stop_token& stop) {
    const wrap::Output output = git.read({"symbolic-ref", "--quiet", "HEAD"}, stop);
    const std::string name = firstLine(output.out);
    if (output.exitCode != 0 || !name.starts_with(branchRefs)) throw std::runtime_error{"HEAD is on no branch"};
    return name.substr(branchRefs.size());
}

std::vector<std::string> remotes(Git& git, const std::stop_token& stop) {
    std::vector<std::string> names;
    for (const auto line : std::views::split(git.readText({"remote"}, stop), '\n'))
        if (!line.empty()) names.push_back(cleanText(std::string_view{line}));
    return names;
}

bool merging(Git& git, const std::stop_token& stop) {
    std::error_code ec;
    return fs::exists(git.repository(stop).own / "MERGE_HEAD", ec);
}

bool rebasing(Git& git, const std::stop_token& stop) {
    const fs::path own = git.repository(stop).own;
    std::error_code ec;
    // `git am` uses the second one too.
    return fs::exists(own / "rebase-merge", ec) ||
           (fs::exists(own / "rebase-apply", ec) && !fs::exists(own / "rebase-apply" / "applying", ec));
}

std::string underWay(Git& git, const std::stop_token& stop) {
    const fs::path own = git.repository(stop).own;
    std::error_code ec;
    if (fs::exists(own / "rebase-apply" / "applying", ec)) return "am";
    // Of several commits, between two of them: only the list of the others tells.
    std::string next;
    std::ifstream{own / "sequencer" / "todo"} >> next;
    if (fs::exists(own / "CHERRY_PICK_HEAD", ec) || next == "pick" || next == "p") return "cherry-pick";
    if (fs::exists(own / "REVERT_HEAD", ec) || next == "revert") return "revert";
    return fs::exists(own / "BISECT_LOG", ec) ? "bisect" : "";
}

std::vector<std::string> rebaseSteps(Git& git, RebaseSteps which, const std::stop_token& stop) {
    const fs::path list =
        git.repository(stop).own / "rebase-merge" / (which == RebaseSteps::Done ? "done" : "git-rebase-todo");
    std::vector<std::string> steps;
    std::ifstream file{list, std::ios::binary};
    for (std::string line; std::getline(file, line);) {
        const std::size_t start = line.find_first_not_of(" \t");
        if (start == std::string::npos || line[start] == '#') continue;
        line.erase(0, start);
        if (line.ends_with('\r')) line.pop_back();
        steps.push_back(std::move(line));
    }
    return steps;
}

RebaseState rebaseState(Git& git, const std::stop_token& stop) {
    const fs::path own = git.repository(stop).own, folder = own / "rebase-merge", older = own / "rebase-apply";
    std::string branch = wordIn(folder / "head-name");
    if (branch.empty()) // with --apply, which stops for conflicts alone
        return {
            .branch = wordIn(older / "head-name"), .step = numberIn(older / "next"), .steps = numberIn(older / "last")};
    // git counts every step; the user's are the commits. Short names too: `git rebase -i` keeps what it is given.
    const auto commits = [](const std::vector<std::string>& steps) {
        return static_cast<int>(std::ranges::count_if(steps, [](std::string_view step) {
            static constexpr std::string_view makers[] = {"pick",   "p", "reword", "r", "edit",  "e",
                                                          "squash", "s", "fixup",  "f", "merge", "m"};
            return std::ranges::contains(makers, step.substr(0, step.find_first_of(" \t")));
        }));
    };
    const int done = commits(rebaseSteps(git, RebaseSteps::Done, stop));
    std::error_code ec;
    // At conflicts git notes the commit it stopped at. At an `edit` it notes that one too, and the commit to amend; at
    // a `break` or an `exec` that failed neither. Conflicts in a `squash` or a `fixup` have a commit to amend as well,
    // the one the chain is joined into, and the list of the chain's commits beside it.
    const bool paused = !fs::exists(folder / "stopped-sha", ec) ||
                        (fs::exists(folder / "amend", ec) && !fs::exists(folder / "current-fixups", ec));
    return {.branch = std::move(branch),
            .step = done,
            .steps = done + commits(rebaseSteps(git, RebaseSteps::ToDo, stop)),
            .paused = paused};
}

std::string commitToAmend(Git& git, const std::stop_token& stop) {
    const std::string head = commitAt(git, "HEAD", stop);
    if (head.empty()) throw std::runtime_error{"There is no commit yet"};
    if (merging(git, stop)) throw std::runtime_error{"A merge isn't finished: commit it first, or abort it"};
    if (underWay(git, stop) == "am") throw std::runtime_error{"`git am` isn't finished: continue it in a terminal"};
    if (exists(git, "CHERRY_PICK_HEAD", stop))
        throw std::runtime_error{"A cherry-pick isn't finished: continue it in a terminal"};
    if (exists(git, "REVERT_HEAD", stop))
        throw std::runtime_error{"A revert isn't finished: continue it in a terminal"};
    if (rebasing(git, stop)) {
        // Fine where git has stopped for just that. In a conflict the last commit isn't the one it has stopped at, but
        // in the conflict of a `squash` or a `fixup` it is: the one the chain is joined into.
        const fs::path folder = git.repository(stop).own / "rebase-merge";
        std::string edited;
        std::ifstream{folder / "amend"} >> edited;
        std::error_code ec;
        if (edited != head || fs::exists(folder / "current-fixups", ec))
            throw std::runtime_error{"A rebase isn't finished: continue it first, or abort it"};
    }
    return head;
}

std::vector<WorkFile> workFiles(Git& git, Untracked untracked, const std::stop_token& stop) {
    std::vector<WorkFile> files = parseStatus(git.readText({"status", "--porcelain=v2", "-z", "--find-renames",
                                                            "--ignore-submodules=dirty", untrackedOption(untracked)},
                                                           stop))
                                      .files;
    // Listed each, untracked files are never folders: but for a repository, whose files git doesn't look at.
    if (untracked == Untracked::Each)
        for (WorkFile& file : files)
            file.repository = file.unstaged == Change::Untracked && file.path.ends_with('/');
    return files;
}

Arguments onlyThese(const std::vector<std::string>& paths) {
    // Of a command line Windows allows 32,767 characters, and read() adds its settings.
    constexpr std::size_t most = 16'000;
    std::size_t size = 0;
    Arguments arguments{"--"};
    for (const std::string& path : paths) {
        if ((size += path.size() + 3) > most) return {}; // a space and quotes
        if (!path.empty()) arguments.push_back(path);
    }
    return arguments;
}

std::vector<Changed> changedFiles(Git& git, const Arguments& only) {
    Arguments arguments{"status",       "--porcelain=v2",        "-z",
                        "--no-renames", "--untracked-files=all", "--ignore-submodules=dirty"};
    append(arguments, only);
    return parseChanged(git.readText(std::move(arguments)));
}

std::vector<Changed> changesBetween(Git& git, const std::string& before, const std::string& after) {
    return parseTrees(git.readText({"diff-tree", "-r", "-z", "--raw", "--no-abbrev", "--no-renames",
                                    "--ignore-submodules=none", "--end-of-options", before, after}));
}

std::vector<std::string> conflicts(Git& git) {
    std::vector<std::string> paths;
    // Up to three entries for each: "mode id stage\tpath".
    for (const std::string& entry : parseNames(git.readText({"ls-files", "--unmerged", "-z"})))
        if (std::string path = entry.substr(entry.find('\t') + 1); paths.empty() || paths.back() != path)
            paths.push_back(std::move(path));
    return paths;
}

void requireNoConflicts(Git& git) {
    if (const auto files = conflicts(git); !files.empty())
        throw std::runtime_error{listed("There are unresolved conflicts:", shownPaths(files))};
}

bool resolvedAsBefore(std::string_view said) { return said.contains("using previous resolution"); }

bool nothingStaged(Git& git) {
    // Not by a program that the config names for diffs: with diff.trustExitCode its exit code would be the answer.
    return git.read({"diff", "--cached", "--quiet", "--no-ext-diff", "--ignore-submodules=none"}).exitCode == 0;
}

std::vector<std::string> ignoredOf(Git& git, const std::vector<std::string>& names) {
    if (names.empty()) return {};
    // It takes no --literal-pathspecs. With the "./" no name is magic, and patterns aren't looked for.
    std::vector<std::string> here;
    for (const std::string& name : names)
        here.push_back("./" + name);
    const wrap::Output output =
        git.change({"check-ignore", "--no-index", "-z", "--stdin"}, pathspecs(here), wrap::Errors::Apart);
    if (output.exitCode > 1) throw std::runtime_error{failureText(output.err, "git check-ignore")}; // 1: none
    std::vector<std::string> found = parseNames(output.out);
    for (std::string& name : found)
        name.erase(0, 2);
    return found;
}

std::string setting(Git& git, const std::string& name, const std::stop_token& stop) {
    const wrap::Output output = git.read({"config", "--get", name}, stop);
    if (output.exitCode != 0) return {};
    std::string value = firstLine(output.out);
    if (value.empty()) // "name" alone is true, "name =" is false
        return firstLine(git.read({"config", "--bool", "--get", name}, stop).out);
    for (char& c : value)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return value;
}

std::string fullName(Git& git, RefKind kind, const std::string& name) {
    std::string full =
        firstLine(git.read({"rev-parse", "--verify", "--quiet", "--symbolic-full-name", "--end-of-options", name}).out);
    if (!full.starts_with(prefixOf(kind)))
        throw std::runtime_error{std::format("There is no {} {}", kind == RefKind::Tag ? "tag" : "branch", name)};
    return full;
}

std::pair<std::string, std::string> splitRemote(Git& git, const std::string& name) {
    std::size_t length = name.find('/');
    for (const std::string& remote : remotes(git)) // a remote's name may have a slash
        if (name.starts_with(remote + "/")) length = std::max(length, remote.size());
    return {name.substr(0, length), name.substr(length + 1)};
}

std::string untrackedOf(Git& git, const std::string& id, std::size_t parents, const std::stop_token& stop) {
    if (parents != 3) return {};
    const std::string third = git.readText(
        {"log", "-1", "--no-color", "--no-decorate", "--format=%H %s", "--end-of-options", id + "^3", "--"}, stop);
    const std::size_t end = third.find(' ');
    return third.substr(std::min(end, third.size())).starts_with(" untracked files on ") ? third.substr(0, end) : "";
}

} // namespace git
