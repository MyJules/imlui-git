// What a revert does with each file, decided from git's status and from what is on the disk.
export module git.revert;

import std;

import git.git_reader;
import git.parse;

export namespace git {

/// git's paths, by what happens to each.
struct RevertFiles {
    std::vector<std::string> restored; ///< back to the index, or to HEAD when what is staged is reverted
    std::vector<std::string> deleted;  ///< that git has no other version of
    std::vector<std::string> kept;     ///< ignored files: only what the index has of them is undone
    std::vector<std::string> left;     ///< submodules, other repositories and what is behind a link: not touched
    std::vector<std::string> edited;   ///< staged ones with changes that aren't
    std::vector<std::string> single;   ///< of `restored` and `deleted`: only the index has them, or only HEAD
    std::vector<std::string> added;    ///< all that are added in the index, whether they were asked for or not
};

/// What `git status --porcelain=v2 -z --no-renames --untracked-files=all` says of the files `paths` and of those in its
/// folders ("new/"). A file in conflict is in none of them.
[[nodiscard]] RevertFiles revertFiles(std::string_view status, const std::vector<std::string>& paths, bool staged);

/// Whether something else is where a file is or will be. Without a look git would remove it: files that are in no
/// commit, or those a link leads to. What is found is remembered.
class Places {
public:
    explicit Places(std::filesystem::path root) : m_root{std::move(root)} {}

    /// Whether its folders are folders of this work tree, or aren't there.
    bool reaches(const std::string& path);
    /// Whether a file can be written there.
    bool isFree(const std::string& path) { return reaches(path) && !isFolder(path); }
    [[nodiscard]] bool isFolder(const std::string& path) const;
    [[nodiscard]] bool exists(const std::string& path) const;

private:
    [[nodiscard]] std::filesystem::file_type type(const std::string& path) const;

    std::filesystem::path m_root;
    std::unordered_map<std::string, bool> m_folders;
};

/// Takes those of `paths` away that can't come back into the index without pushing one of `others` out of it: a file
/// and a folder of the same name. Returns them.
std::vector<std::string> takePushing(std::vector<std::string>& paths, const std::vector<std::string>& others);

/// Takes those away for which `is(path)`, and returns them.
template <class Is>
std::vector<std::string> take(std::vector<std::string>& paths, Is is) {
    const auto taken = std::ranges::stable_partition(paths, [&](const std::string& path) { return !is(path); });
    std::vector<std::string> out{std::move_iterator{taken.begin()}, std::move_iterator{taken.end()}};
    paths.erase(taken.begin(), taken.end());
    return out;
}

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

using Names = std::set<std::string, std::less<>>;

/// Calls `visit` with each folder of `path`, "a/b" and "a" for "a/b/c", until it returns true. Returns whether it did.
template <class Visit>
bool anyFolder(std::string_view path, Visit visit) {
    for (std::size_t at = path.rfind('/'); at != std::string_view::npos; at = path.rfind('/')) {
        path = path.substr(0, at);
        if (visit(path)) return true;
    }
    return false;
}

} // namespace

RevertFiles revertFiles(std::string_view status, const std::vector<std::string>& paths, bool staged) {
    const Names asked{paths.begin(), paths.end()};
    const auto isAsked = [&](std::string_view path) {
        return asked.contains(path) ||
               anyFolder(path, [&](std::string_view folder) { return asked.contains(std::format("{}/", folder)); });
    };
    RevertFiles files;
    Names untracked;
    for (const std::string& entry : parseNames(status)) {
        if (entry.starts_with("? ")) {
            std::string path = entry.substr(2);
            if (!isAsked(path)) continue;
            if (staged)
                untracked.insert(std::move(path));
            else
                (path.ends_with('/') ? files.left : files.deleted).push_back(std::move(path)); // a repository
        }
        if (!entry.starts_with("1 ")) continue; // in conflict
        // `1 XY sub mH mI mW hH hI path`: the modes in HEAD, the index and the work tree.
        std::array<std::string_view, 8> fields;
        std::string_view rest = entry;
        for (std::string_view& field : fields) {
            const std::size_t space = std::min(rest.find(' '), rest.size() - 1);
            field = rest.substr(0, space);
            rest.remove_prefix(space + 1);
        }
        std::string path{rest};
        const char inIndex = fields[1].front(), onDisk = fields[1].back();
        if (inIndex == 'A') files.added.push_back(path);
        const char change = staged ? inIndex : onDisk;
        if (change == '.' || !isAsked(path)) continue;
        if (std::ranges::contains(fields | std::views::drop(3) | std::views::take(3), "160000")) {
            files.left.push_back(std::move(path));
            continue;
        }
        if (staged && onDisk != '.' && onDisk != 'D') files.edited.push_back(path);
        // Not staged: what `git add --intent-to-add` named.
        if (change == 'A' || (change == 'D' && staged)) files.single.push_back(path);
        (change == 'A' ? files.deleted : files.restored).push_back(std::move(path));
    }
    // Deleted in the index, but there.
    for (const std::string& path : files.restored)
        if (untracked.contains(path)) files.edited.push_back(path);
    return files;
}

fs::file_type Places::type(const std::string& path) const {
    std::error_code ec;
    return fs::symlink_status(m_root / pathOf(path), ec).type();
}

bool Places::isFolder(const std::string& path) const { return type(path) == fs::file_type::directory; }

bool Places::exists(const std::string& path) const { return type(path) != fs::file_type::not_found; }

bool Places::reaches(const std::string& path) {
    const std::size_t slash = path.rfind('/');
    if (slash == std::string::npos) return true;
    const std::string folder = path.substr(0, slash);
    if (const auto known = m_folders.find(folder); known != m_folders.end()) return known->second;
    const bool is = reaches(folder) && (isFolder(folder) || !exists(folder));
    m_folders[folder] = is;
    return is;
}

std::vector<std::string> takePushing(std::vector<std::string>& paths, const std::vector<std::string>& others) {
    const Names files{others.begin(), others.end()};
    return take(paths, [&](const std::string& path) {
        const std::string folder = path + "/";
        const auto inside = files.lower_bound(folder);
        return (inside != files.end() && inside->starts_with(folder)) ||
               anyFolder(path, [&](std::string_view above) { return files.contains(above); });
    });
}

} // namespace git
