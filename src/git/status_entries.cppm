// The files that `git status --porcelain=v2 -z` lists, with all it says of each.
export module git.status_entries;

import std;

import git.text_pieces;

export namespace git {

/// One version of a file in git. `mode` is "000000" where there is no file.
struct Version {
    std::string mode, id;
    [[nodiscard]] bool isThere() const { return !mode.empty() && mode != "000000"; }
    [[nodiscard]] bool isFile() const { return mode.starts_with("100"); } ///< no link, no submodule
    bool operator==(const Version&) const = default;
};

enum class EntryKind { Changed, Renamed /* or copied */, Conflicted, Untracked };

struct StatusEntry {
    EntryKind kind = EntryKind::Changed;
    char staged = '.', unstaged = '.'; ///< git's letters: M, A, D, R, C or T, '.' for no change
    Version before;                    ///< in the last commit. Neither this nor the next two of one in conflict
    Version after;                     ///< in the index
    std::string diskMode;              ///< on the disk
    std::string path, oldPath;
    std::string fields; ///< all git says before the path
};

/// Without the lines about HEAD and the stashes, which are before the files: "# branch.head main".
[[nodiscard]] std::vector<StatusEntry> parseStatusEntries(std::string_view status);

} // namespace git

module :private;

namespace git {

std::vector<StatusEntry> parseStatusEntries(std::string_view status) {
    std::vector<StatusEntry> entries;
    for (TextReader reader{status}; !reader.done();) {
        // `1 XY sub mH mI mW hH hI path`: the modes in HEAD, the index and the work tree, and the ids in the first two.
        // `2` has one more field, and after the path's zero the old one. `u`: in conflict. `? path`.
        const std::string_view text = reader.until();
        if (text.size() < 2 || text[1] != ' ') continue;
        StatusEntry entry;
        std::size_t count = 0;
        switch (text[0]) {
        case '1': entry.kind = EntryKind::Changed, count = 8; break;
        case '2': entry.kind = EntryKind::Renamed, count = 9; break;
        case 'u': entry.kind = EntryKind::Conflicted, count = 10; break;
        case '?': entry.kind = EntryKind::Untracked, count = 1; break;
        default: continue;
        }
        if (entry.kind == EntryKind::Renamed) entry.oldPath = reader.until();

        std::vector<std::string> fields;
        TextReader rest{text};
        while (fields.size() < count && !rest.done())
            fields.emplace_back(rest.until(' '));
        if (rest.rest().empty()) continue;
        entry.path = rest.rest();
        entry.fields = text.substr(0, text.size() - entry.path.size());
        if (count > 1 && fields[1].size() == 2) {
            entry.staged = fields[1][0];
            entry.unstaged = fields[1][1];
        }
        if (count == 8 || count == 9) {
            entry.before = {fields[3], fields[6]};
            entry.after = {fields[4], fields[7]};
            entry.diskMode = fields[5];
        }
        entries.push_back(std::move(entry));
    }
    return entries;
}

} // namespace git
