// What a revert does with each file, decided from git's status and from what is on the disk: git itself would remove
// whatever is in the way.
export module git.revert;

import std;

import git.git_reader;
import git.parse;
import git.types;

export namespace git {

using Names = std::set<std::string, std::less<>>;

/// The files of a work tree as they are, whatever git thinks of them. Folders are looked at once.
class Disk {
public:
    explicit Disk(const std::filesystem::path& root);

    [[nodiscard]] std::filesystem::path pathTo(std::string_view path) const;
    [[nodiscard]] std::filesystem::file_type type(std::string_view path) const;
    /// What tells a file from another one, or from itself before a change.
    [[nodiscard]] std::string stamp(std::string_view path) const;
    /// Its path in the letters the disk has, which may be of another case; "" if that can't be found out.
    [[nodiscard]] std::string nameOf(const std::string& path) const;
    /// Whether one of its folders is another repository, whose files those are.
    bool isInRepository(std::string_view path);
    /// Whether nothing is lost when a file is written there, once the files `gone` are.
    bool canHold(std::string_view path, const Names& gone);

private:
    bool isRepository(const std::string& folder);
    bool holdsOnly(const std::string& folder, const Names& gone) const;

    std::filesystem::path m_root;
    std::map<std::string, bool, std::less<>> m_repositories;
    std::map<std::string, std::filesystem::file_type, std::less<>> m_folders;
};

/// git's answers for revertFiles(), with its paths.
struct GitSays {
    std::string status; ///< status --porcelain=v2 -z --no-renames --untracked-files=all
    std::string flags;  ///< ls-files -v -z
    /// Those of some paths that it is told to ignore, tracked or not.
    std::function<std::vector<std::string>(const std::vector<std::string>&)> ignored;
    /// All that the index has and HEAD hasn't, those that `git add --intent-to-add` named included.
    std::function<std::vector<std::string>()> added;
};

/// What reverting does with the files `paths` and those in its folders ("new/").
[[nodiscard]] std::vector<RevertFile> revertFiles(const GitSays& git, const std::vector<std::string>& paths,
                                                  bool staged, const std::filesystem::path& root);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;
using enum fs::file_type;

/// Calls `visit` with each folder of `path`, "a/b" and "a" for "a/b/c", until it returns true. Returns whether it did.
template <class Visit>
bool anyFolder(std::string_view path, Visit visit) {
    for (std::size_t at = path.rfind('/'); at != std::string_view::npos; at = path.rfind('/')) {
        path = path.substr(0, at);
        if (visit(path)) return true;
    }
    return false;
}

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

} // namespace

Disk::Disk(const fs::path& root) : m_root{root} {
#if defined(_WIN32)
    // Paths of more than 260 characters, and names as they are.
    std::wstring name = m_root.make_preferred().native();
    if (name.starts_with(LR"(\\)"))
        name = LR"(\\?\UNC)" + name.substr(1);
    else
        name = LR"(\\?\)" + name;
    if (!name.ends_with(L'\\')) name += L'\\';
    m_root = name;
#endif
}

fs::path Disk::pathTo(std::string_view path) const {
#if defined(_WIN32)
    return m_root.native() + pathOf(path).make_preferred().native();
#else
    return m_root / pathOf(path);
#endif
}

fs::file_type Disk::type(std::string_view path) const {
    std::error_code ec;
    return fs::symlink_status(pathTo(path), ec).type();
}

std::string Disk::stamp(std::string_view path) const {
    const fs::path file = pathTo(path);
    const fs::file_type type = this->type(path);
    std::error_code ec;
    if (type == regular)
        return std::format("file {} {}", fs::file_size(file, ec),
                           fs::last_write_time(file, ec).time_since_epoch().count());
    if (type == symlink) {
        const std::u8string to = fs::read_symlink(file, ec).u8string();
        return "link " + std::string{to.begin(), to.end()};
    }
    return std::format("{}", static_cast<int>(type));
}

std::string Disk::nameOf(const std::string& path) const {
    if (type(path) == symlink) return path; // canonical() would follow it
    std::error_code ec;
    const std::u8string whole = fs::canonical(pathTo(path), ec).generic_u8string();
    std::size_t start = whole.size();
    for (auto names = std::ranges::count(path, '/') + 1; names > 0 && start != std::u8string::npos && start > 0;
         --names)
        start = whole.rfind(u8'/', start - 1);
    return ec || start == std::u8string::npos
               ? std::string{}
               : std::string{whole.begin() + static_cast<std::ptrdiff_t>(start) + 1, whole.end()};
}

bool Disk::isRepository(const std::string& folder) {
    const auto [at, isNew] = m_repositories.try_emplace(folder);
    const auto has = [&](std::string_view name) { return type(std::format("{}/{}", folder, name)) != not_found; };
    if (isNew) at->second = has(".git") || (has("HEAD") && has("objects") && has("refs"));
    return at->second;
}

bool Disk::isInRepository(std::string_view path) {
    return anyFolder(path, [&](std::string_view folder) { return isRepository(std::string{folder}); });
}

bool Disk::canHold(std::string_view path, const Names& gone) {
    const bool blocked = anyFolder(path, [&](std::string_view folder) {
        auto known = m_folders.find(folder);
        if (known == m_folders.end()) known = m_folders.emplace(folder, type(folder)).first;
        return known->second != directory && known->second != not_found && !gone.contains(folder);
    });
    if (blocked) return false;
    const fs::file_type is = type(path);
    return is == not_found || is == regular || is == symlink || (is == directory && holdsOnly(std::string{path}, gone));
}

bool Disk::holdsOnly(const std::string& folder, const Names& gone) const {
    std::error_code ec;
    for (auto entry = fs::directory_iterator{pathTo(folder), ec}; !ec && entry != fs::directory_iterator{};
         entry.increment(ec)) {
        const std::u8string name = entry->path().filename().u8string();
        const std::string path = folder + "/" + std::string{name.begin(), name.end()};
        if (type(path) == directory ? !holdsOnly(path, gone) : !gone.contains(path)) return false;
    }
    return !ec;
}

std::vector<RevertFile> revertFiles(const GitSays& git, const std::vector<std::string>& paths, bool staged,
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

    std::vector<RevertFile> files;
    Names added; // in the index
    std::optional<Names> intended;
    Disk disk{root};
    for (const std::string& entry : parseNames(git.status)) {
        // `1 XY sub mH mI mW hH hI path`: the modes in HEAD, the index and the work tree. `u`: in conflict.
        const std::size_t count = entry[0] == '?' ? 1 : entry[0] == '1' ? 8 : entry[0] == 'u' ? 10 : 0;
        std::vector<std::string_view> fields;
        std::string_view rest = entry;
        while (fields.size() < count && rest.contains(' ')) {
            fields.push_back(rest.substr(0, rest.find(' ')));
            rest.remove_prefix(fields.back().size() + 1);
        }
        if (count == 0 || fields.size() < count) continue;
        RevertFile file;
        file.path = rest;
        file.way = RevertWay::Restore;
        const auto leave = [&](std::string_view why) {
            if (file.way != RevertWay::Leave) file.why = why;
            file.way = RevertWay::Leave;
        };
        if (count == 1) {
            if (staged || !isAsked(file.path)) continue;
            file.change = Change::Untracked;
            file.way = RevertWay::Delete;
            if (file.path.ends_with('/')) leave("another repository");
        } else if (count == 10) {
            if (!isAsked(file.path)) continue;
            file.change = Change::Conflicted;
            leave("in conflict");
        } else {
            const char inIndex = fields[1][0], onDisk = fields[1][1];
            if (inIndex == 'A') added.insert(file.path);
            const char change = staged ? inIndex : onDisk;
            if (change == '.' || !isAsked(file.path)) continue;
            file.both = (staged ? onDisk : inIndex) != '.';
            file.change = change == 'A' ? Change::Added : change == 'D' ? Change::Deleted : Change::Modified;
            // Once its file is gone, one that was only named to git looks as an empty one.
            if (change == 'D' && inIndex == '.' &&
                (fields[7].starts_with("e69de29b") || fields[7].starts_with("473a0f4c"))) {
                if (!intended) intended.emplace(std::from_range, git.added());
                if (intended->contains(file.path)) file.change = Change::Added;
            }
            file.way = file.change == Change::Added ? RevertWay::Delete : RevertWay::Restore;
            if (std::ranges::contains(fields | std::views::drop(3) | std::views::take(3), "160000"))
                leave("a submodule");
            if (hidden.contains(file.path)) leave("git is told not to look at it");
        }
        if (isRenamedByWindows(file.path)) leave("Windows can't name it");
        if (disk.isInRepository(file.path)) leave("in another repository");
        const fs::file_type type = disk.type(file.path);
        if (type == none || type == unknown) leave("it can't be looked at");
        file.there = type != not_found && type != directory;
        file.stamp = entry.substr(0, entry.size() - file.path.size()) + disk.stamp(file.path);
        if (file.way == RevertWay::Delete) {
            if (type != regular && type != symlink) { // only the index has it
                if (count == 1) continue;
                file.there = false;
                file.way = RevertWay::Unstage;
            } else if (!disk.canHold(file.path, {})) {
                leave("behind a link");
            }
        }
        files.push_back(std::move(file));
    }

    // Only what the index has of them, or had, keeps git from ignoring these.
    std::vector<std::string> doubtful;
    for (RevertFile& file : files)
        if (file.there && ((file.way == RevertWay::Delete && file.change == Change::Added) ||
                           (file.way == RevertWay::Restore && file.change == Change::Deleted && staged)))
            doubtful.push_back(file.path);
    const Names ignored{std::from_range, git.ignored(doubtful)};
    Names gone;
    for (RevertFile& file : files) {
        if (ignored.contains(file.path)) file.way = RevertWay::Unstage;
        if (file.way == RevertWay::Delete) gone.insert(file.path);
        if (file.way != RevertWay::Leave && file.change == Change::Added) added.erase(file.path);
    }
    for (RevertFile& file : files) {
        const bool returns = staged && file.change == Change::Deleted && file.way != RevertWay::Leave; // to the index
        std::string_view why;
        if (returns && pushes(file.path, added)) why = "something else is staged in its place";
        if (file.way == RevertWay::Restore && !disk.canHold(file.path, gone)) why = "something else is in its place";
        if (file.way == RevertWay::Restore && returns && file.there) {
            const std::string name = disk.nameOf(file.path);
            file.both = name == file.path;
            file.there = !gone.contains(name); // a rename to other letters
            if (!file.both && file.there) why = "a file has its name in other letters";
        }
        if (why.empty()) continue;
        file.way = RevertWay::Leave;
        file.why = why;
    }
    return files;
}

} // namespace git
