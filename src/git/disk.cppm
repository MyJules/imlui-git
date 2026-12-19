// The files of a work tree as they are on the disk, whatever git thinks of them.
export module git.disk;

import std;

import git.messages;

export namespace git {

using Names = std::set<std::string, std::less<>>;

/// A work tree's files, by git's paths. Folders are looked at once.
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
    /// Removes the folders of a file that is gone, as long as they are empty.
    void removeEmptyFolders(std::string_view path) const;

private:
    bool isRepository(const std::string& folder);
    bool holdsOnly(const std::string& folder, const Names& gone) const;

    std::filesystem::path m_root;
    std::map<std::string, bool, std::less<>> m_repositories;
    std::map<std::string, std::filesystem::file_type, std::less<>> m_folders;
};

/// git's bytes as the path of a file, and back.
[[nodiscard]] std::filesystem::path pathOf(std::string_view bytes);
[[nodiscard]] std::string textOf(const std::filesystem::path& path);

/// Whether `path` is a file whose text can be read: a link to one too, but no folder, no device and no FIFO, which
/// could keep a reader waiting for ever.
[[nodiscard]] bool isFile(const std::filesystem::path& path);
/// A whole file. Both throw when it can't be done; reading also when isFile() says it isn't one.
[[nodiscard]] std::string readFile(const std::filesystem::path& path);
void writeFile(const std::filesystem::path& path, std::string_view text);

/// Calls `visit` with each folder of `path`, "a/b" and "a" for "a/b/c", until it returns true. Returns whether it did.
template <class Visit>
bool anyFolder(std::string_view path, Visit visit) {
    for (std::size_t at = path.rfind('/'); at != std::string_view::npos; at = path.rfind('/')) {
        path = path.substr(0, at);
        if (visit(path)) return true;
    }
    return false;
}

} // namespace git

module :private;

namespace git {

namespace fs = std::filesystem;
using enum fs::file_type;

fs::path pathOf(std::string_view bytes) {
#if defined(_WIN32)
    return fs::path{std::u8string{bytes.begin(), bytes.end()}};
#else
    return fs::path{bytes};
#endif
}

std::string textOf(const fs::path& path) {
#if defined(_WIN32)
    const std::u8string text = path.generic_u8string();
    return {text.begin(), text.end()};
#else
    return path.native();
#endif
}

bool isFile(const fs::path& path) {
    std::error_code ec;
    return fs::status(path, ec).type() == regular;
}

std::string readFile(const fs::path& path) {
    if (!isFile(path)) throw std::runtime_error{cleanText(textOf(path)) + " isn't a file that can be read"};
    std::ifstream file{path, std::ios::binary};
    if (!file) throw std::runtime_error{cleanText(textOf(path)) + " can't be read"};
    return {std::istreambuf_iterator{file}, {}};
}

void writeFile(const fs::path& path, std::string_view text) {
    std::ofstream file{path, std::ios::binary};
    file << text;
    file.close();
    if (!file) throw std::runtime_error{cleanText(textOf(path)) + " can't be written"};
}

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
    if (type == symlink) return "link " + textOf(fs::read_symlink(file, ec));
    return std::format("{}", static_cast<int>(type));
}

std::string Disk::nameOf(const std::string& path) const {
    if (type(path) == symlink) return path; // canonical() would follow it
    std::error_code ec;
    const std::string whole = textOf(fs::canonical(pathTo(path), ec));
    std::size_t start = whole.size();
    for (auto names = std::ranges::count(path, '/') + 1; names > 0 && start != std::string::npos && start > 0; --names)
        start = whole.rfind('/', start - 1);
    return ec || start == std::string::npos ? "" : whole.substr(start + 1);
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
        const std::string path = folder + "/" + textOf(entry->path().filename());
        if (type(path) == directory ? !holdsOnly(path, gone) : !gone.contains(path)) return false;
    }
    return !ec;
}

void Disk::removeEmptyFolders(std::string_view path) const {
    // One that has something in it isn't removed. Nor is a file or a link that has taken a folder's place.
    anyFolder(path, [&](std::string_view folder) {
        std::error_code ec;
        return type(folder) != directory || !fs::remove(pathTo(folder), ec);
    });
}

} // namespace git
