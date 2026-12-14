// The names of files as text for the app, and back. For git, and on Linux, a name is any bytes but zero; a text has to
// be valid UTF-8.
export module git.path_text;

import std;

import imlui.platform.utf8;

export namespace git {

/// git's `path` as valid UTF-8, another one for each: a byte that can't be shown is written as git does, "caf\351".
/// So is a backslash that would look like the start of one.
[[nodiscard]] std::string shownPath(std::string_view path);
/// What `text`, one of shownPath(), is for git.
[[nodiscard]] std::string gitPath(std::string_view text);
[[nodiscard]] std::vector<std::string> shownPaths(const std::vector<std::string>& paths);
[[nodiscard]] std::vector<std::string> gitPaths(const std::vector<std::string>& texts);

/// The name of a file on the disk.
[[nodiscard]] std::string pathText(const std::filesystem::path& path);

/// For `--pathspec-from-file=-` and `-z --stdin`: git's paths, with a zero after each.
[[nodiscard]] std::string pathspecs(const std::vector<std::string>& paths);

} // namespace git

module :private;

namespace git {

namespace {

/// Whether `text` starts with a byte as shownPath() writes it, "\351".
bool startsWithByte(std::string_view text) {
    const auto digit = [&](std::size_t at, char last) { return text[at] >= '0' && text[at] <= last; };
    return text.size() >= 4 && text[0] == '\\' && digit(1, '3') && digit(2, '7') && digit(3, '7');
}

/// How many bytes the character has that `text` starts with; 0 when that isn't UTF-8.
std::size_t characterSize(std::string_view text) {
    const auto first = static_cast<unsigned char>(text.front());
    const std::size_t size = first < 0x80 ? 1 : first < 0xE0 ? 2 : first < 0xF0 ? 3 : 4;
    return size <= text.size() && imlui::platform::validUtf8(text.substr(0, size)) ? size : 0;
}

} // namespace

std::string shownPath(std::string_view path) {
    if (imlui::platform::validUtf8(path) && !path.contains('\\')) return std::string{path};
    std::string text;
    while (!path.empty()) {
        const std::size_t size = startsWithByte(path) ? 0 : characterSize(path);
        if (size == 0) text += std::format("\\{:03o}", static_cast<unsigned char>(path.front()));
        text += path.substr(0, size);
        path.remove_prefix(std::max(size, 1uz));
    }
    return text;
}

std::string gitPath(std::string_view text) {
    std::string path;
    while (!text.empty()) {
        const bool isByte = startsWithByte(text);
        path += isByte ? static_cast<char>((text[1] - '0') * 64 + (text[2] - '0') * 8 + (text[3] - '0')) : text.front();
        text.remove_prefix(isByte ? 4 : 1);
    }
    return path;
}

std::vector<std::string> shownPaths(const std::vector<std::string>& paths) {
    return paths | std::views::transform(shownPath) | std::ranges::to<std::vector>();
}

std::vector<std::string> gitPaths(const std::vector<std::string>& texts) {
    return texts | std::views::transform(gitPath) | std::ranges::to<std::vector>();
}

std::string pathspecs(const std::vector<std::string>& paths) {
    std::string out;
    for (const std::string& path : paths)
        (out += path) += '\0';
    return out;
}

std::string pathText(const std::filesystem::path& path) {
    const std::u8string text = path.generic_u8string();
    return imlui::platform::repairUtf8(std::string{text.begin(), text.end()});
}

} // namespace git
