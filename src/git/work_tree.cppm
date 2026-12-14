// How the repository is now: where its HEAD is, which files are changed, and whether any of it is as it was before.
export module git.work_tree;

import std;

import git.disk;
import git.messages;
import git.parse;
import git.path_text;
import git.queries;
import git.runner;
import git.types;
import imlui.platform.utf8;

export namespace git {

[[nodiscard]] Info repositoryInfo(Git& git, const std::stop_token& stop);
/// The changed files, as the app shows them: untracked ones by folder when they are very many.
[[nodiscard]] std::vector<WorkFile> listWorkFiles(Git& git, const std::stop_token& stop);
/// Another value once something has changed. Cheap enough to be asked again and again.
[[nodiscard]] Signs signsOf(Git& git, const std::stop_token& stop);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

constexpr std::ptrdiff_t maxUntracked = 1000; ///< more are shown by folder

bool manyUntracked(const std::vector<WorkFile>& files) {
    return std::ranges::count(files, Change::Untracked, &WorkFile::unstaged) > maxUntracked;
}

/// What tells a long text from another one.
std::string digest(std::string_view text) {
    return std::format("{:x} {:x}", text.size(), std::hash<std::string_view>{}(text));
}

} // namespace

Info repositoryInfo(Git& git, const std::stop_token& stop) {
    Info info = parseStatus(git.readText({"status", "--porcelain=v2", "--branch", "--ahead-behind", "--show-stash",
                                          "-z", "--untracked-files=no", "--ignore-submodules=all"},
                                         stop))
                    .info;
    const fs::path root = git.repository(stop).root;
    info.root = pathText(root);
    info.name = root.has_filename() ? pathText(root.filename()) : info.root;
    info.merging = merging(git, stop);
    info.rebasing = rebasing(git, stop);
    if (info.rebasing) {
        const RebaseState state = rebaseState(git, stop);
        info.step = state.step;
        info.steps = state.steps;
        if (state.branch.starts_with(branchRefs)) info.rebased = cleanText(state.branch.substr(branchRefs.size()));
    }
    info.remotes = remotes(git, stop);
    if (!git.isAtLeast(2, 35, stop) && exists(git, "refs/stash", stop)) // `git status` doesn't count them yet
        info.stashes = countCommits(git, {"--walk-reflogs", "refs/stash"}, stop);
    return info;
}

std::vector<WorkFile> listWorkFiles(Git& git, const std::stop_token& stop) {
    std::vector<WorkFile> files = workFiles(git, Untracked::Each, stop);
    if (manyUntracked(files)) files = workFiles(git, Untracked::ByFolder, stop);
    for (WorkFile& file : files) {
        file.path = shownPath(file.path);
        file.oldPath = shownPath(file.oldPath);
    }
    return files;
}

Signs signsOf(Git& git, const std::stop_token& stop) {
    const auto status = [&](std::string_view untracked) {
        return git.readText({"status", "--porcelain=v2", "--branch", "--no-ahead-behind", "--show-stash", "-z",
                             "--no-renames", "--ignore-submodules=dirty",
                             std::format("--untracked-files={}", untracked)},
                            stop);
    };
    std::string says = status("all");
    std::vector<WorkFile> files = parseStatus(says).files;
    if (manyUntracked(files)) files = parseStatus(says = status("normal")).files;

    std::string history;
    while (says.starts_with("# ")) { // HEAD, its branch and the upstream
        const std::size_t end = says.find('\0') + 1;
        history += says.substr(0, end);
        says.erase(0, end);
    }
    history += git.readText({"for-each-ref", "--format=%(refname) %(objectname) %(upstream)", "refs/heads",
                             "refs/remotes", "refs/tags", "refs/stash"},
                            stop);
    const fs::path own = git.repository(stop).own;
    std::error_code ec;
    for (const char* state : {"MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "rebase-merge", "rebase-apply"})
        if (fs::exists(own / state, ec)) history += state;
    for (const char* step : {"rebase-merge/msgnum", "rebase-apply/next"}) {
        std::ifstream file{own / step, std::ios::binary};
        history.append(std::istreambuf_iterator{file}, {});
    }

    // What changes in a file that is listed already.
    const Disk disk{git.repository(stop).root};
    for (const WorkFile& file : files) {
        if (!file.unstaged || file.unstaged == Change::Deleted) continue;
        if (stop.stop_requested()) throw std::runtime_error{"Stopped"};
        const bool folder = file.path.ends_with('/');
        says += folder ? std::format("{}", fs::last_write_time(disk.pathTo(file.path), ec).time_since_epoch().count())
                       : disk.stamp(file.path);
        says += '\0';
    }
    return {.history = digest(history), .files = digest(says)};
}

} // namespace git
