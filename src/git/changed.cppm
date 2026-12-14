// The changed files as the last commit, the index and the disk have them, for putting some of these changes elsewhere.
export module git.changed;

import std;

import git.parse;
import git.status_entries;
import git.text_pieces;

export namespace git {

/// A changed file. `staged` and `unstaged` are git's letters: M, A, D or T, '.' for no change, '?' for an untracked
/// one.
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

std::vector<Changed> parseChanged(std::string_view status) {
    std::vector<Changed> files;
    for (StatusEntry& entry : parseStatusEntries(status)) {
        if (entry.kind != EntryKind::Changed && entry.kind != EntryKind::Untracked) continue;
        files.push_back({.path = std::move(entry.path),
                         .staged = entry.staged,
                         .unstaged = entry.kind == EntryKind::Untracked ? '?' : entry.unstaged,
                         .before = std::move(entry.before),
                         .after = std::move(entry.after),
                         .diskMode = std::move(entry.diskMode)});
    }
    return files;
}

std::vector<Changed> parseTrees(std::string_view diff) {
    std::vector<Changed> files;
    const std::vector<std::string> names = parseNames(diff);
    for (std::size_t i = 0; i + 1 < names.size(); i += 2) { // `:mode mode id id M`, path
        TextReader words{std::string_view{names[i]}.substr(1)};
        const auto word = [&] { return std::string{words.until(' ')}; };
        Changed file;
        file.path = names[i + 1];
        file.before.mode = word();
        file.after.mode = word();
        file.before.id = word();
        file.after.id = word();
        if (const std::string letter = word(); !letter.empty()) file.staged = letter[0];
        files.push_back(std::move(file));
    }
    return files;
}

std::string indexLines(const std::vector<Changed>& files, Version Changed::* version) {
    std::string gone, there; // in this order: a file may take the place of a folder
    for (const Changed& file : files) {
        const Version& is = file.*version;
        (is.isThere() ? there : gone) +=
            std::format("{} {}\t{}", is.isThere() ? is.mode : "0", is.id, file.path) + '\0';
    }
    return gone + there;
}

} // namespace git
