// The user's own files that git would lose: to merge, rebase or apply a stash it takes an ignored file for one that
// nobody needs, and overwrites or deletes it without a word. It has no option against that, so they are looked for
// before. No git is run here.
export module git.in_the_way;

import std;

import git.parse;
import git.revert;
import imlui.platform.utf8;

export namespace git {

/// What commits bring into the files.
struct Arrivals {
    std::vector<std::string> paths;                            ///< added or changed; a submodule ends with a slash
    std::vector<std::pair<std::string, std::string>> renames; ///< from, to
};

/// `git diff-tree -r -z --raw --find-renames`, of one commit or of several.
[[nodiscard]] Arrivals parseArrivals(std::string_view raw);

/// Where else git may put these: when one side has moved the files of a folder, it puts those that the other side adds
/// to that folder into the new one.
[[nodiscard]] std::vector<std::string> alongRenames(const Arrivals& arrivals);

/// The files on the disk that git doesn't know and that one of `paths` would replace: itself, a file where a folder of
/// it has to be, or one inside of a folder that is in its place. `tracked`: all files of the index.
[[nodiscard]] std::vector<std::string> inTheWay(const Disk& disk, const std::vector<std::string>& paths,
                                                const std::vector<std::string>& tracked);

} // namespace git

module :private;

namespace git {

namespace {

using enum std::filesystem::file_type;

/// One text for all names that the disk takes for the same.
std::string diskName(std::string_view path) {
#if defined(_WIN32) || defined(__APPLE__)
    std::string folded;
    imlui::platform::foldCase(path, folded);
    return folded;
#else
    return std::string{path};
#endif
}

std::string_view folderOf(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? std::string_view{} : path.substr(0, slash);
}

/// The first file in `folder`, or in a folder in it, that isn't one of `tracked`; "" without one.
std::string foreignFile(const Disk& disk, const std::string& folder, const Names& tracked) {
    std::error_code ec;
    for (auto entry = std::filesystem::directory_iterator{disk.pathTo(folder), ec};
         !ec && entry != std::filesystem::directory_iterator{}; entry.increment(ec)) {
        const std::u8string name = entry->path().filename().u8string();
        std::string path = folder + "/" + std::string{name.begin(), name.end()};
        if (disk.type(path) == directory)
            path = foreignFile(disk, path, tracked);
        else if (tracked.contains(diskName(path)))
            path.clear();
        if (!path.empty()) return path;
    }
    return ec ? folder : std::string{}; // what can't be looked at isn't deleted either
}

} // namespace

Arrivals parseArrivals(std::string_view raw) {
    Arrivals arrivals;
    const std::vector<std::string> names = parseNames(raw);
    for (std::size_t i = 0; i + 1 < names.size(); ++i) { // `:mode mode id id M`, path; of a rename (`R100`) both
        const std::string& entry = names[i];
        if (!entry.starts_with(':')) continue;
        const char letter = entry[entry.rfind(' ') + 1];
        const std::string& from = names[++i];
        const bool moved = (letter == 'R' || letter == 'C') && i + 1 < names.size();
        const std::string& path = moved ? names[++i] : from;
        if (letter == 'D') continue;
        if (letter == 'R') arrivals.renames.emplace_back(from, path);
        arrivals.paths.push_back(entry.substr(entry.find(' ') + 1).starts_with("160000") ? path + "/" : path);
    }
    return arrivals;
}

std::vector<std::string> alongRenames(const Arrivals& arrivals) {
    std::set<std::pair<std::string_view, std::string_view>> moved; // folders
    for (const auto& [from, to] : arrivals.renames) {
        // "a/x/f" to "b/x/f" moves "a/x" to "b/x", and "a" to "b".
        std::string_view old = folderOf(from), now = folderOf(to);
        while (old != now) {
            moved.emplace(old, now);
            if (old.substr(old.rfind('/') + 1) != now.substr(now.rfind('/') + 1) || old.empty() || now.empty()) break;
            old = folderOf(old);
            now = folderOf(now);
        }
    }
    std::set<std::string> places;
    for (const std::string& path : arrivals.paths)
        for (const auto& [from, to] : moved) {
            if (!from.empty() && !(path.starts_with(from) && path.substr(from.size()).starts_with('/'))) continue;
            const std::string_view rest = std::string_view{path}.substr(from.empty() ? 0 : from.size() + 1);
            places.insert(to.empty() ? std::string{rest} : std::format("{}/{}", to, rest));
        }
    return {places.begin(), places.end()};
}

std::vector<std::string> inTheWay(const Disk& disk, const std::vector<std::string>& paths,
                                  const std::vector<std::string>& tracked) {
    Names known;
    for (const std::string& path : tracked)
        known.insert(diskName(path));
    std::map<std::string, std::filesystem::file_type, std::less<>> folders; // each is looked at once
    const auto typeOf = [&](const std::string& folder) {
        const auto [at, isNew] = folders.try_emplace(folder);
        if (isNew) at->second = disk.type(folder);
        return at->second;
    };
    std::set<std::string> found;
    const auto add = [&](const std::string& path) {
        if (known.contains(diskName(path))) return;
        const std::string name = disk.nameOf(path);
        found.insert(name.empty() ? path : name);
    };
    for (const std::string& path : paths) {
        if (known.contains(diskName(path))) continue;
        bool canBe = true; // its folder is there
        for (std::size_t at = 0; canBe && (at = path.find('/', at)) != std::string::npos; ++at) {
            const std::string folder = path.substr(0, at);
            const std::filesystem::file_type type = typeOf(folder);
            canBe = type == directory;
            if (!canBe && type != not_found) add(folder);
        }
        if (!canBe || path.ends_with('/')) continue;
        const std::filesystem::file_type type = disk.type(path);
        if (type == directory) {
            if (std::string file = foreignFile(disk, path, known); !file.empty()) found.insert(std::move(file));
        } else if (type != not_found) {
            add(path);
        }
    }
    return {found.begin(), found.end()};
}

} // namespace git
