// The files a stash is about, as the last commit, the index and the disk have them, for stashing only some of the
// changes: git has no command for that which leaves all else as it is. No git is run here.
export module git.stash_part;

import std;

import git.parse;

export namespace git {

/// One version of a file in git. `mode` is "000000" where there is no file.
struct Version {
    std::string mode, id;
    [[nodiscard]] bool isThere() const { return !mode.empty() && mode != "000000"; }
    [[nodiscard]] bool isFile() const { return mode.starts_with("100"); } ///< no link, no submodule
    bool operator==(const Version&) const = default;
};

/// A changed file. `staged` and `unstaged` are git's letters: M, A, D or T, '.' for no change, '?' for an untracked one.
struct Changed {
    std::string path;
    char staged = '.', unstaged = '.';
    Version before;       ///< in the last commit, or the older of two trees
    Version after;        ///< in the index, or the newer one
    std::string diskMode; ///< on the disk
    bool operator==(const Changed&) const = default;

    /// Whether git knows only its name at most: neither the commit nor the index has its text.
    [[nodiscard]] bool isNew() const { return unstaged == '?' || unstaged == 'A'; }
    /// Whether only its text is another one on the disk than in the index.
    [[nodiscard]] bool hasNewText() const { return unstaged == 'M' && after.isFile() && after.mode == diskMode; }
};

/// `git status --porcelain=v2 -z --no-renames`, without the files in conflict.
[[nodiscard]] std::vector<Changed> parseChanged(std::string_view status);
/// `git diff-tree -r -z --raw --no-abbrev --no-renames`.
[[nodiscard]] std::vector<Changed> parseTrees(std::string_view diff);

/// For `git update-index -z --index-info`: puts the version of each file in the index that `version` gives.
[[nodiscard]] std::string indexLines(const std::vector<Changed>& files, Version Changed::* version);

} // namespace git

module :private;

namespace git {

namespace {

/// Takes the first `count` words off `text`, with the space after each.
std::vector<std::string> takeWords(std::string_view& text, std::size_t count) {
    std::vector<std::string> words;
    while (words.size() < count && text.contains(' ')) {
        words.emplace_back(text.substr(0, text.find(' ')));
        text.remove_prefix(words.back().size() + 1);
    }
    words.resize(count);
    return words;
}

} // namespace

std::vector<Changed> parseChanged(std::string_view status) {
    std::vector<Changed> files;
    for (const std::string& entry : parseNames(status)) {
        std::string_view rest = entry;
        Changed file;
        if (entry.starts_with("? ")) {
            rest.remove_prefix(2);
            file.unstaged = '?';
        } else if (entry.starts_with("1 ")) { // `1 XY sub mH mI mW hH hI path`
            const std::vector<std::string> words = takeWords(rest, 8);
            if (words[1].size() != 2) continue;
            file.staged = words[1][0];
            file.unstaged = words[1][1];
            file.before = {words[3], words[6]};
            file.after = {words[4], words[7]};
            file.diskMode = words[5];
        } else {
            continue;
        }
        file.path = rest;
        files.push_back(std::move(file));
    }
    return files;
}

std::vector<Changed> parseTrees(std::string_view diff) {
    std::vector<Changed> files;
    const std::vector<std::string> names = parseNames(diff);
    for (std::size_t i = 0; i + 1 < names.size(); i += 2) { // `:mode mode id id M`, path
        std::string_view rest = names[i];
        const std::vector<std::string> words = takeWords(rest, 4);
        Changed file;
        file.path = names[i + 1];
        file.staged = rest.empty() ? '.' : rest[0];
        file.before = {words[0].substr(std::min(words[0].size(), 1uz)), words[2]};
        file.after = {words[1], words[3]};
        files.push_back(std::move(file));
    }
    return files;
}

std::string indexLines(const std::vector<Changed>& files, Version Changed::* version) {
    std::string gone, there; // in this order: a file may take the place of a folder
    for (const Changed& file : files) {
        const Version& is = file.*version;
        (is.isThere() ? there : gone) += std::format("{} {}\t{}", is.isThere() ? is.mode : "0", is.id, file.path) + '\0';
    }
    return gone + there;
}

} // namespace git
