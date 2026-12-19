// What git prints, as the app's values. No git is run here. Texts come out as valid UTF-8; paths stay the bytes git
// gave: git.path_text makes texts of them.
export module git.parse;

import std;

import git.messages;
import git.status_entries;
import git.text_pieces;
import git.types;
import imlui.platform.utf8;

export namespace git {

/// What the whole names of refs start with.
constexpr std::string_view branchRefs = "refs/heads/", remoteRefs = "refs/remotes/", tagRefs = "refs/tags/";

/// What `git log -z` is asked to print of a commit: fields that end with a zero each (`-z` ends the last).
constexpr std::string_view commitFormat = "tformat:%H%x00%h%x00%aN%x00%aE%x00%at%x00%P%x00%D%x00%s";
constexpr std::size_t commitFields = 8;
/// With the whole message after them, for CommitSearch.
constexpr std::string_view searchFormat = "tformat:%H%x00%h%x00%aN%x00%aE%x00%at%x00%P%x00%D%x00%s%x00%B";
/// With the message's body after them, for parseCommit().
constexpr std::string_view detailsFormat = "tformat:%H%x00%h%x00%aN%x00%aE%x00%at%x00%P%x00%D%x00%s%x00%b%x00";
/// `git for-each-ref`'s, for parseRefs(). The starred fields are those of what an annotated tag names. The names are
/// whole: git takes long to find the short ones, looking for each whether other refs have it too.
constexpr std::string_view refFormat =
    "%(refname)%00%(refname)%00%(symref)%00%(HEAD)%00%(upstream)%00%(upstream:track,nobracket)%00"
    "%(objecttype)%00%(objectname)%00%(committerdate:unix)%00%(contents:subject)%00"
    "%(*objecttype)%00%(*objectname)%00%(*committerdate:unix)%00%(*contents:subject)%00";

/// `git log -z` with commitFormat.
[[nodiscard]] std::vector<Commit> parseLog(std::string_view text);
/// `git show -z --raw --numstat` with detailsFormat.
[[nodiscard]] CommitDetails parseCommit(std::string_view text);
/// `--raw --numstat -z`, or one of the two.
[[nodiscard]] std::vector<CommitFile> parseFiles(std::string_view text);

struct Status {
    Info info; ///< without its root and name
    std::vector<WorkFile> files;
    bool operator==(const Status&) const = default;
};

/// The first two numbers of "git version 2.31.1"; zeros when it says something else.
[[nodiscard]] std::pair<int, int> parseVersion(std::string_view text);

/// `git status --porcelain=v2 --branch -z`.
[[nodiscard]] Status parseStatus(std::string_view text);

/// `git for-each-ref` with refFormat: branches, remote branches, tags, the newest first in each. Only what names a
/// commit, and without the remotes' HEAD. `shorten`: what makes the names and the upstreams' short ones.
[[nodiscard]] std::vector<Ref> parseRefs(std::string_view text,
                                         const std::function<std::string(std::string_view)>& shorten = {});

/// The name `git for-each-ref` prints of the ref `full` with `%(refname:short)` and core.warnAmbiguousRefs: the
/// shortest that no other ref has too, else the whole one. `exists`: whether there is a ref of that whole name.
[[nodiscard]] std::string shortRefName(std::string_view full, const std::function<bool(std::string_view)>& exists);

struct DiffLimits {
    std::size_t lines = 20'000;
    std::size_t lineBytes = 2'000; ///< a longer line is cut, and ends with an ellipsis
};
/// A patch of one file. `cut`: the text ends early. `raw` gets for each line what it is in `text`.
[[nodiscard]] Diff parseDiff(std::string_view text, bool cut = false, const DiffLimits& limits = {},
                             std::vector<std::string_view>* raw = nullptr);
/// Whether the patch is of a file that wasn't there: new, or renamed from a path the patch wasn't asked for.
[[nodiscard]] bool addsFile(std::string_view patch);

/// Names that end with a zero each (`git ls-files -z`).
[[nodiscard]] std::vector<std::string> parseNames(std::string_view text);

/// `git config -z --show-scope --get-regexp "^filter\."`: the settings that keep the repository's own config from
/// naming programs for git to run. What it says of a driver is replaced by what the user's or the system's says, or
/// nothing.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> safeFilters(std::string_view text);
/// Whether the same text's last core.fsmonitor, the one git takes, is git's own daemon rather than a program.
[[nodiscard]] bool isBuiltInMonitor(std::string_view text);

} // namespace git

module :private;

namespace git {

namespace {

constexpr std::size_t refFields = 14;

/// The number `text` starts with, or 0.
template <class Number = int>
Number number(std::string_view text) {
    Number out{};
    std::from_chars(text.data(), text.data() + text.size(), out);
    return out;
}

/// The number after `word` in `text`, or 0.
int numberAfter(std::string_view text, std::string_view word) {
    const std::size_t at = text.find(word);
    return at == std::string_view::npos ? 0 : number(text.substr(at + word.size()));
}

std::optional<Label> label(std::string_view ref) {
    if (takePrefix(ref, branchRefs)) return Label{RefKind::Branch, cleanText(ref)};
    if (takePrefix(ref, remoteRefs)) return Label{RefKind::Remote, cleanText(ref)};
    if (takePrefix(ref, tagRefs)) return Label{RefKind::Tag, cleanText(ref)};
    return std::nullopt;
}

/// `%D` with full names: "HEAD -> refs/heads/main, tag: refs/tags/v1". No name holds a space.
std::vector<Label> parseLabels(std::string_view text) {
    std::vector<Label> labels;
    for (const auto part : std::views::split(text, std::string_view{", "})) {
        std::string_view name{part};
        if (name == "HEAD") labels.push_back({RefKind::Head, "HEAD"});
        takePrefix(name, "HEAD -> "); // the branch that is checked out, which Info names
        takePrefix(name, "tag: ");
        auto found = label(name);
        if (found && !(found->kind == RefKind::Remote && name.ends_with("/HEAD"))) labels.push_back(*std::move(found));
    }
    return labels;
}

Commit readCommit(TextReader& reader) {
    Commit commit;
    commit.id = reader.until();
    commit.shortId = reader.until();
    commit.author = cleanText(reader.until());
    commit.email = cleanText(reader.until());
    commit.time = number<std::int64_t>(reader.until());
    for (TextReader parents{reader.until()}; !parents.done();)
        commit.parents.emplace_back(parents.until(' '));
    commit.labels = parseLabels(reader.until());
    commit.subject = cleanText(reader.until());
    return commit;
}

Change change(char letter) {
    switch (letter) {
    case 'A': return Change::Added;
    case 'D': return Change::Deleted;
    case 'R': return Change::Renamed;
    case 'C': return Change::Copied;
    case 'T': return Change::TypeChanged;
    case 'U': return Change::Conflicted;
    default: return Change::Modified;
    }
}

/// A diff's line as text: without its line end, and cut between two characters.
std::string lineText(std::string_view line, std::size_t limit) {
    if (line.ends_with('\r')) line.remove_suffix(1);
    if (line.size() <= limit) return imlui::platform::repairUtf8(line);
    while (limit > 0 && (static_cast<unsigned char>(line[limit]) & 0xC0) == 0x80)
        --limit;
    return imlui::platform::repairUtf8(line.substr(0, limit)) + "…";
}

/// `@@ -oldLine,oldCount +newLine,newCount @@ text`.
struct Hunk {
    int oldLine = 0, oldCount = 1, newLine = 0, newCount = 1;
    std::string_view text;
};

std::optional<Hunk> parseHunk(std::string_view line) {
    Hunk hunk;
    const auto range = [&](std::string_view before, int& start, int& count) {
        if (!takePrefix(line, before)) return false;
        const char* const end = line.data() + line.size();
        auto result = std::from_chars(line.data(), end, start);
        if (result.ec == std::errc{} && result.ptr != end && *result.ptr == ',')
            result = std::from_chars(result.ptr + 1, end, count);
        line.remove_prefix(static_cast<std::size_t>(result.ptr - line.data()));
        return result.ec == std::errc{};
    };
    if (!range("@@ -", hunk.oldLine, hunk.oldCount) || !range(" +", hunk.newLine, hunk.newCount)) return std::nullopt;
    if (!takePrefix(line, " @@")) return std::nullopt;
    takePrefix(line, " ");
    hunk.text = line;
    return hunk;
}

} // namespace

std::vector<Commit> parseLog(std::string_view text) {
    std::vector<Commit> commits;
    for (TextReader reader{text}; reader.has(commitFields);)
        commits.push_back(readCommit(reader));
    return commits;
}

std::vector<CommitFile> parseFiles(std::string_view text) {
    std::vector<CommitFile> files;
    std::unordered_map<std::string_view, std::size_t> byPath; // the keys are parts of `text`
    const auto file = [&](std::string_view path) -> CommitFile& {
        const auto [at, isNew] = byPath.try_emplace(path, files.size());
        if (isNew) files.emplace_back().path = path;
        return files[at->second];
    };
    TextReader reader{text};
    for (reader.skip({"\0\n", 2}); !reader.done();) {
        const std::string_view entry = reader.until();
        if (entry.starts_with(':')) { // `:100644 100644 1234 5678 M`, then the path; of a rename (`R100`) both
            const std::string_view letter = entry.substr(entry.rfind(' ') + 1);
            const bool moved = letter.starts_with('R') || letter.starts_with('C');
            const std::string_view oldPath = moved ? reader.until() : std::string_view{};
            CommitFile& changed = file(reader.until());
            changed.oldPath = oldPath;
            changed.change = change(letter.empty() ? 'M' : letter[0]);
        } else { // `12<tab>3<tab>path`, `-<tab>-` when binary; of a rename no path, and both after it
            TextReader line{entry};
            const std::string_view added = line.until('\t'), deleted = line.until('\t');
            std::string_view path = line.rest(), oldPath;
            if (path.empty()) {
                oldPath = reader.until();
                path = reader.until();
            }
            if (path.empty()) continue;
            CommitFile& changed = file(path);
            changed.oldPath = oldPath;
            changed.added = number(added);
            changed.deleted = number(deleted);
            changed.binary = added == "-";
        }
    }
    return files;
}

CommitDetails parseCommit(std::string_view text) {
    TextReader reader{text};
    CommitDetails details;
    details.commit = readCommit(reader);
    details.body = cleanText(reader.until());
    details.body.erase(details.body.find_last_not_of('\n') + 1);
    details.files = parseFiles(reader.rest());
    return details;
}

std::pair<int, int> parseVersion(std::string_view text) {
    if (!takePrefix(text, "git version ")) return {};
    return {number(text), numberAfter(text, ".")};
}

Status parseStatus(std::string_view text) {
    Status status;
    TextReader reader{text};
    bool apart = false; // it says how far the two are apart, or that it wasn't to count: not of an upstream that is gone
    while (reader.rest().starts_with('#')) {
        std::string_view entry = reader.until();
        if (takePrefix(entry, "# branch.oid ")) {
            if (entry != "(initial)") status.info.head = entry;
        } else if (takePrefix(entry, "# branch.head ")) {
            if (entry != "(detached)") status.info.branch = cleanText(entry);
        } else if (takePrefix(entry, "# branch.upstream ")) {
            status.info.upstream = cleanText(entry);
        } else if (takePrefix(entry, "# branch.ab ")) { // `+1 -2`
            apart = true;
            status.info.ahead = numberAfter(entry, "+");
            status.info.behind = numberAfter(entry, "-");
        } else if (takePrefix(entry, "# stash ")) {
            status.info.stashes = numberAfter(entry, "");
        }
    }
    status.info.upstreamGone = !status.info.upstream.empty() && !apart;
    for (StatusEntry& entry : parseStatusEntries(reader.rest())) {
        WorkFile& file = status.files.emplace_back();
        file.path = std::move(entry.path);
        file.oldPath = std::move(entry.oldPath);
        if (entry.kind == EntryKind::Untracked || entry.kind == EntryKind::Conflicted) {
            file.unstaged = entry.kind == EntryKind::Untracked ? Change::Untracked : Change::Conflicted;
            continue;
        }
        if (entry.staged != '.') file.staged = change(entry.staged);
        if (entry.unstaged != '.') file.unstaged = change(entry.unstaged);
    }
    return status;
}

std::vector<Ref> parseRefs(std::string_view text, const std::function<std::string(std::string_view)>& shorten) {
    const auto shortened = [&](std::string_view name) {
        return shorten && !name.empty() ? shorten(name) : std::string{name};
    };
    std::vector<Ref> refs;
    TextReader reader{text};
    for (reader.skip("\n"); reader.has(refFields); reader.skip("\n")) {
        std::array<std::string_view, refFields> fields;
        for (std::string_view& field : fields)
            field = reader.until();
        const auto [full, name, symbolic, head, upstream, track, type, id, time, subject, tagType, tagId, tagTime,
                    tagSubject] = fields;
        const auto named = label(full);
        if (!named || (named->kind == RefKind::Remote && !symbolic.empty())) continue;
        const bool annotated = type == "tag";
        if ((annotated ? tagType : type) != "commit") continue;
        refs.push_back({.kind = named->kind,
                        .name = cleanText(shortened(name)),
                        .id = std::string{annotated ? tagId : id},
                        .current = head == "*",
                        .upstream = cleanText(shortened(upstream)),
                        .ahead = numberAfter(track, "ahead "),
                        .behind = numberAfter(track, "behind "),
                        .time = number<std::int64_t>(annotated ? tagTime : time),
                        .subject = cleanText(annotated ? tagSubject : subject),
                        .upstreamGone = track == "gone"});
    }
    std::ranges::stable_sort(
        refs, [](const Ref& a, const Ref& b) { return a.kind != b.kind ? a.kind < b.kind : a.time > b.time; });
    return refs;
}

std::string shortRefName(std::string_view full, const std::function<bool(std::string_view)>& exists) {
    // How git finds a ref by a short name, in this order: the short name goes between the two.
    constexpr std::pair<std::string_view, std::string_view> rules[] = {{"", ""},
                                                                       {"refs/", ""},
                                                                       {"refs/tags/", ""},
                                                                       {"refs/heads/", ""},
                                                                       {"refs/remotes/", ""},
                                                                       {"refs/remotes/", "/HEAD"}};
    // The first rule would take any name, so it is left out; the last ones give the shortest.
    for (std::size_t rule = std::size(rules) - 1; rule > 0; --rule) {
        const auto [before, after] = rules[rule];
        if (full.size() <= before.size() + after.size() || !full.starts_with(before) || !full.ends_with(after))
            continue;
        const std::string_view name = full.substr(before.size(), full.size() - before.size() - after.size());
        const auto isOther = [&](const auto& other) {
            return &other != &rules[rule] && exists(std::format("{}{}{}", other.first, name, other.second));
        };
        if (std::ranges::none_of(rules, isOther)) return std::string{name};
    }
    return std::string{full};
}

Diff parseDiff(std::string_view text, bool cut, const DiffLimits& limits, std::vector<std::string_view>* raw) {
    Diff diff;
    diff.truncated = cut;
    // The last line of a text that ends early is dropped, unless what is there of it would be cut anyway.
    if (const std::size_t last = text.rfind('\n'); cut && last != std::string_view::npos)
        if (text.size() - last - 1 <= limits.lineBytes) text = text.substr(0, last + 1);

    Hunk at;
    int oldLeft = 0, newLeft = 0; // lines of the hunk still to come: they may look like any other part of a patch
    std::string_view oldMode;
    for (TextReader reader{text}; !reader.done();) {
        std::string_view line = reader.until('\n');
        const std::string_view whole = line;
        DiffLine out;
        if (takePrefix(line, "\\ ")) { // no newline at end of file
            out.kind = LineKind::Note;
            out.text = lineText(line, limits.lineBytes);
        } else if (oldLeft > 0 || newLeft > 0) {
            const char mark = line.empty() ? ' ' : line[0];
            out.kind = mark == '+' ? LineKind::Added : mark == '-' ? LineKind::Deleted : LineKind::Context;
            out.text = lineText(line.substr(std::min<std::size_t>(1, line.size())), limits.lineBytes);
            if (mark != '+') {
                out.oldLine = at.oldLine++;
                --oldLeft;
            }
            if (mark != '-') {
                out.newLine = at.newLine++;
                --newLeft;
            }
        } else if (const auto hunk = parseHunk(line)) {
            at = *hunk;
            oldLeft = at.oldCount;
            newLeft = at.newCount;
            out.kind = LineKind::Hunk;
            out.text = lineText(at.text, limits.lineBytes);
            if (oldLeft > 0) out.oldLine = at.oldLine;
            if (newLeft > 0) out.newLine = at.newLine;
        } else if (takePrefix(line, "old mode ")) {
            oldMode = line;
            continue;
        } else if (takePrefix(line, "new mode ")) {
            out.kind = LineKind::Note;
            out.text = cleanText(std::format("Mode {}, was {}", line, oldMode));
        } else { // the rest of a file's header
            if (line.starts_with("Binary files ")) diff.binary = true;
            continue;
        }
        if (diff.lines.size() >= limits.lines) {
            diff.truncated = true;
            break;
        }
        diff.lines.push_back(std::move(out));
        if (raw) raw->push_back(whole);
    }
    return diff;
}

bool addsFile(std::string_view patch) { return patch.substr(0, patch.find("\n@@ ")).contains("\nnew file mode "); }

std::vector<std::string> parseNames(std::string_view text) {
    std::vector<std::string> names;
    for (TextReader reader{text}; !reader.done();)
        names.emplace_back(reader.until());
    return names;
}

std::vector<std::pair<std::string, std::string>> safeFilters(std::string_view text) {
    std::map<std::string, std::string> trusted; // of one given twice the last counts, as it does for git
    std::set<std::string> untrusted;            // the repository's
    for (TextReader reader{text}; !reader.done();) {
        const std::string_view scope = reader.until();
        TextReader entry{reader.until()};
        std::string key{entry.until('\n')};
        if (!key.starts_with("filter.")) continue;
        if (scope == "system" || scope == "global")
            trusted[std::move(key)] = entry.rest();
        else
            untrusted.insert(std::move(key));
    }
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string& key : untrusted) {
        const auto found = trusted.find(key);
        out.emplace_back(key, found != trusted.end() ? found->second : key.ends_with(".required") ? "false" : "");
    }
    return out;
}

bool isBuiltInMonitor(std::string_view text) {
    std::optional<std::string> value;
    for (TextReader reader{text}; !reader.done();) {
        reader.until(); // the scope
        const std::string_view entry = reader.until();
        if (entry.starts_with("core.fsmonitor\n"))
            value = entry.substr(entry.find('\n') + 1);
        else if (entry == "core.fsmonitor")
            value = "true"; // a name alone is true
    }
    if (!value) return false;
    std::string word = *value;
    for (char& c : word)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    // git's words for true, or a number other than 0. Anything else names a program.
    long long number = 0;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), number);
    const bool isNumber = !word.empty() && error == std::errc{} && end == word.data() + word.size();
    return word == "true" || word == "yes" || word == "on" || (isNumber && number != 0);
}

} // namespace git
