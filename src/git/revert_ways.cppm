// What a revert does with each file, decided from git's status and from what is on the disk: git itself would remove
// whatever is in the way.
export module git.revert_ways;

import std;

import git.disk;
import git.parse;
import git.status_entries;
import git.types;

export namespace git {

/// git's answers for decideRevert(), with its paths.
struct GitSays {
    std::string status; ///< status --porcelain=v2 -z --no-renames --untracked-files=all
    std::string flags;  ///< ls-files -v -z
    /// Those of some paths that it is told to ignore, tracked or not.
    std::function<std::vector<std::string>(const std::vector<std::string>&)> ignored;
    /// All that the index has and HEAD hasn't, those that `git add --intent-to-add` named included.
    std::function<std::vector<std::string>()> added;
    /// When `status` is of the paths asked for alone: what is staged as new of some folders and the files in them,
    /// which `status` doesn't have then. It may give more.
    std::function<std::vector<std::string>(const std::vector<std::string>&)> addedIn{};
};

/// What reverting does with the files `paths` and those in its folders ("new/").
[[nodiscard]] std::vector<RevertFile> decideRevert(const GitSays& git, const std::vector<std::string>& paths,
                                                   Section section, const std::filesystem::path& root);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;
using enum fs::file_type;

/// Whether Windows takes the path for another one: it drops these at the end of a name.
bool isRenamedByWindows([[maybe_unused]] const std::string& path) {
#if defined(_WIN32)
    const auto drops = [](std::string_view name) { return name.ends_with('.') || name.ends_with(' '); };
    return drops(path) || anyFolder(path, drops);
#else
    return false;
#endif
}

/// Whether a file and a folder of one name would have to be in the index.
bool pushes(const std::string& path, const Names& others) {
    const std::string folder = path + "/";
    const auto inside = others.lower_bound(folder);
    return (inside != others.end() && inside->starts_with(folder)) ||
           anyFolder(path, [&](std::string_view above) { return others.contains(above); });
}

/// What an empty file's id starts with, with SHA-1 and with SHA-256.
constexpr std::string_view emptyFileIds[] = {"e69de29b", "473a0f4c"};

/// `why` counts unless there was a reason before.
void leave(RevertFile& file, std::string_view why) {
    if (file.way != RevertWay::Leave) file.why = why;
    file.way = RevertWay::Leave;
}

/// What a revert does with a file, going by git's status alone; nullopt when nothing of it is reverted.
/// `isIntended`: whether `git add --intent-to-add` has named it.
std::optional<RevertFile> wayByStatus(const StatusEntry& entry, Section section,
                                      const std::function<bool(const std::string&)>& isIntended) {
    RevertFile file;
    file.path = entry.path;
    file.way = RevertWay::Restore;
    if (entry.kind == EntryKind::Conflicted) {
        file.change = Change::Conflicted;
        leave(file, "in conflict");
        return file;
    }
    const bool staged = section == Section::Staged;
    if (entry.kind == EntryKind::Untracked) {
        if (staged) return {};
        file.change = Change::Untracked;
        file.way = RevertWay::Delete;
        if (file.path.ends_with('/')) leave(file, "another repository");
        return file;
    }
    const char change = staged ? entry.staged : entry.unstaged;
    if (change == '.') return {};
    file.both = (staged ? entry.unstaged : entry.staged) != '.';
    file.change = change == 'A' ? Change::Added : change == 'D' ? Change::Deleted : Change::Modified;
    // Once its file is gone, one that was only named to git looks as an empty one.
    const auto isEmpty = [&](std::string_view id) { return entry.after.id.starts_with(id); };
    if (change == 'D' && entry.staged == '.' && std::ranges::any_of(emptyFileIds, isEmpty) && isIntended(file.path))
        file.change = Change::Added;
    file.way = file.change == Change::Added ? RevertWay::Delete : RevertWay::Restore;
    for (const std::string& mode : {entry.before.mode, entry.after.mode, entry.diskMode})
        if (mode == "160000") leave(file, "a submodule");
    return file;
}

/// The same once the disk was looked at; nullopt when the file is gone meanwhile.
std::optional<RevertFile> wayByDisk(RevertFile file, const StatusEntry& entry, Disk& disk) {
    if (isRenamedByWindows(file.path)) leave(file, "Windows can't name it");
    if (disk.isInRepository(file.path)) leave(file, "in another repository");
    const fs::file_type type = disk.type(file.path);
    if (type == none || type == unknown) leave(file, "it can't be looked at");
    file.there = type != not_found && type != directory;
    file.stamp = entry.fields + disk.stamp(file.path);
    if (file.way != RevertWay::Delete) return file;
    if (type != regular && type != symlink) { // only the index has it
        if (entry.kind == EntryKind::Untracked) return {};
        file.there = false;
        file.way = RevertWay::Unstage;
    } else if (!disk.canHold(file.path, {})) {
        leave(file, "behind a link");
    }
    return file;
}

/// What is ignored stays on the disk. Only what the index has of these files, or had, keeps git from ignoring them.
void keepIgnored(std::vector<RevertFile>& files, const GitSays& git, Section section) {
    std::vector<std::string> doubtful;
    for (const RevertFile& file : files)
        if (file.there &&
            ((file.way == RevertWay::Delete && file.change == Change::Added) ||
             (file.way == RevertWay::Restore && file.change == Change::Deleted && section == Section::Staged)))
            doubtful.push_back(file.path);
    const Names ignored{std::from_range, git.ignored(doubtful)};
    for (RevertFile& file : files)
        if (ignored.contains(file.path)) file.way = RevertWay::Unstage;
}

/// Leaves the files alone whose place something else has. `added`: the files that the index has and HEAD hasn't.
void leaveDisplaced(std::vector<RevertFile>& files, Names added, Disk& disk, Section section) {
    Names gone;
    for (const RevertFile& file : files) {
        if (file.way == RevertWay::Delete) gone.insert(file.path);
        if (file.way != RevertWay::Leave && file.change == Change::Added) added.erase(file.path);
    }
    for (RevertFile& file : files) {
        // To the index.
        const bool returns =
            section == Section::Staged && file.change == Change::Deleted && file.way != RevertWay::Leave;
        std::string_view why;
        if (returns && pushes(file.path, added)) why = "something else is staged in its place";
        if (file.way == RevertWay::Restore && !disk.canHold(file.path, gone)) why = "something else is in its place";
        if (file.way == RevertWay::Restore && returns && file.there) {
            const std::string name = disk.nameOf(file.path);
            file.both = name == file.path;
            file.there = !gone.contains(name); // a rename to other letters
            if (!file.both && file.there) why = "a file has its name in other letters";
        }
        if (!why.empty()) leave(file, why);
    }
}

} // namespace

std::vector<RevertFile> decideRevert(const GitSays& git, const std::vector<std::string>& paths, Section section,
                                     const fs::path& root) {
    const Names asked{paths.begin(), paths.end()};
    const auto isAsked = [&](std::string_view path) {
        return asked.contains(path) ||
               anyFolder(path, [&](std::string_view folder) { return asked.contains(std::format("{}/", folder)); });
    };
    Names hidden;
    for (const std::string& entry : parseNames(git.flags)) // "S path": skip-worktree, a small letter: assume-unchanged
        if (entry.size() > 2 && (entry[0] == 'S' || (entry[0] >= 'a' && entry[0] <= 'z')))
            hidden.insert(entry.substr(2));
    std::optional<Names> intended; // asked for only when a file needs it
    const auto isIntended = [&](const std::string& path) {
        if (!intended) intended.emplace(std::from_range, git.added());
        return intended->contains(path);
    };

    std::vector<RevertFile> files;
    Names added;
    Disk disk{root};
    for (const StatusEntry& entry : parseStatusEntries(git.status)) {
        if (entry.kind == EntryKind::Changed && entry.staged == 'A') added.insert(entry.path);
        if (!isAsked(entry.path)) continue;
        std::optional<RevertFile> file = wayByStatus(entry, section, isIntended);
        if (!file) continue;
        if (entry.kind == EntryKind::Changed && hidden.contains(entry.path))
            leave(*file, "git is told not to look at it");
        if (file = wayByDisk(std::move(*file), entry, disk); file) files.push_back(std::move(*file));
    }
    keepIgnored(files, git, section);
    // A file that goes back to the index can't while a folder of it is a new file there. Each folder once: many
    // files share them.
    Names folders;
    for (const RevertFile& file : files)
        if (section == Section::Staged && file.change == Change::Deleted && file.way != RevertWay::Leave)
            anyFolder(file.path, [&](std::string_view folder) {
                folders.emplace(folder);
                return false;
            });
    if (git.addedIn && !folders.empty()) added.insert_range(git.addedIn({folders.begin(), folders.end()}));
    leaveDisplaced(files, std::move(added), disk, section);
    return files;
}

} // namespace git
