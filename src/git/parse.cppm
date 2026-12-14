// What git prints, as the app's values. No git is run here. Texts come out as valid UTF-8; paths stay the bytes git
// gave, which name the file to git again (git_program.cppm makes them text).
export module git.parse;

import std;

import git.types;
import imlui.platform.utf8;

export namespace git {

/// What `git log -z` is asked to print of a commit: fields that end with a zero each (`-z` ends the last).
constexpr std::string_view commitFormat = "tformat:%H%x00%h%x00%aN%x00%aE%x00%at%x00%P%x00%D%x00%s";
/// With the whole message after them, for CommitSearch.
constexpr std::string_view searchFormat = "tformat:%H%x00%h%x00%aN%x00%aE%x00%at%x00%P%x00%D%x00%s%x00%B";
/// With the message's body after them, for parseCommit().
constexpr std::string_view detailsFormat = "tformat:%H%x00%h%x00%aN%x00%aE%x00%at%x00%P%x00%D%x00%s%x00%b%x00";
/// `git for-each-ref`'s, for parseRefs(). The starred fields are those of what an annotated tag names.
constexpr std::string_view refFormat =
    "%(refname)%00%(refname:short)%00%(symref)%00%(HEAD)%00%(upstream:short)%00%(upstream:track,nobracket)%00"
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
/// commit, and without the remotes' HEAD.
[[nodiscard]] std::vector<Ref> parseRefs(std::string_view text);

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

/// The line of git's error output that says what went wrong, for the user.
[[nodiscard]] std::string errorText(std::string_view text);

/// What a command that changes something, or a hook it ran, says went wrong, for the user: all its lines but git's
/// advice and progress. `command`: what to run in a terminal if it had something to ask.
[[nodiscard]] std::string failureText(std::string_view text, std::string_view command);

/// How far git is, from a line of its progress: "Receiving objects: 42%"; "" if it is another line.
[[nodiscard]] std::string progressText(std::string_view line);

/// `text` without the user, the password and the query of the addresses in it.
[[nodiscard]] std::string withoutCredentials(std::string_view text);

/// Valid UTF-8, with \n as its line ends.
[[nodiscard]] std::string cleanText(std::string_view text);

/// Finds commits by a text in their message or author, in any case, in the output of `git log -z` with searchFormat.
/// (git's own --grep and --author, given together, want both.)
class CommitSearch {
public:
    CommitSearch(std::string_view search, int skip, int count);
    /// More of the output; false: there are enough.
    bool read(std::string_view bytes);
    [[nodiscard]] std::vector<Commit>& found() { return m_found; }

private:
    bool holds(std::string_view text);

    std::string m_search;
    int m_skip;
    std::size_t m_count;
    std::string m_buffer;
    std::size_t m_scanned = 0; ///< of m_buffer
    std::size_t m_zeros = 0;   ///< in what was scanned
    std::string m_folded;
    std::vector<Commit> m_found;
};

} // namespace git

module :private;

namespace git {

namespace {

constexpr std::size_t commitFields = 8;
constexpr std::size_t refFields = 14;

/// Takes pieces off the front of a text.
class Reader {
public:
    explicit Reader(std::string_view text) : m_rest{text} {}
    /// Up to the next `end`, which is dropped; the rest without one.
    std::string_view until(char end = '\0') {
        const std::size_t at = m_rest.find(end);
        const std::string_view out = m_rest.substr(0, at);
        m_rest.remove_prefix(at == std::string_view::npos ? m_rest.size() : at + 1);
        return out;
    }
    /// Drops any of `characters`.
    void skip(std::string_view characters) {
        m_rest.remove_prefix(std::min(m_rest.find_first_not_of(characters), m_rest.size()));
    }
    [[nodiscard]] std::string_view rest() const { return m_rest; }
    [[nodiscard]] bool done() const { return m_rest.empty(); }
    /// Whether `count` more pieces that end with a zero are there.
    [[nodiscard]] bool has(std::size_t count) const {
        std::size_t at = 0;
        for (; count > 0 && (at = m_rest.find('\0', at)) != std::string_view::npos; ++at)
            --count;
        return count == 0;
    }

private:
    std::string_view m_rest;
};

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

bool takePrefix(std::string_view& text, std::string_view prefix) {
    if (!text.starts_with(prefix)) return false;
    text.remove_prefix(prefix.size());
    return true;
}

std::optional<Label> label(std::string_view ref) {
    if (takePrefix(ref, "refs/heads/")) return Label{RefKind::Branch, cleanText(ref)};
    if (takePrefix(ref, "refs/remotes/")) return Label{RefKind::Remote, cleanText(ref)};
    if (takePrefix(ref, "refs/tags/")) return Label{RefKind::Tag, cleanText(ref)};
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

Commit readCommit(Reader& reader) {
    Commit commit;
    commit.id = reader.until();
    commit.shortId = reader.until();
    commit.author = cleanText(reader.until());
    commit.email = cleanText(reader.until());
    commit.time = number<std::int64_t>(reader.until());
    for (Reader parents{reader.until()}; !parents.done();)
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

std::string cleanText(std::string_view text) {
    std::string out = imlui::platform::repairUtf8(text);
    if (!out.contains("\r\n")) return out;
    std::string lines;
    for (std::size_t i = 0; i < out.size(); ++i)
        if (out[i] != '\r' || i + 1 == out.size() || out[i + 1] != '\n') lines += out[i];
    return lines;
}

std::vector<Commit> parseLog(std::string_view text) {
    std::vector<Commit> commits;
    for (Reader reader{text}; reader.has(commitFields);)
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
    Reader reader{text};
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
            Reader line{entry};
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
    Reader reader{text};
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
    for (Reader reader{text}; !reader.done();) {
        std::string_view entry = reader.until();
        if (takePrefix(entry, "# branch.oid ")) {
            if (entry != "(initial)") status.info.head = entry;
        } else if (takePrefix(entry, "# branch.head ")) {
            if (entry != "(detached)") status.info.branch = cleanText(entry);
        } else if (takePrefix(entry, "# branch.upstream ")) {
            status.info.upstream = cleanText(entry);
        } else if (takePrefix(entry, "# branch.ab ")) { // `+1 -2`
            status.info.ahead = numberAfter(entry, "+");
            status.info.behind = numberAfter(entry, "-");
        } else if (takePrefix(entry, "# stash ")) {
            status.info.stashes = numberAfter(entry, "");
        } else if (takePrefix(entry, "? ")) {
            WorkFile& file = status.files.emplace_back();
            file.path = entry;
            file.unstaged = Change::Untracked;
        } else if (entry.size() > 5 && (entry[0] == '1' || entry[0] == '2' || entry[0] == 'u')) {
            // `1 XY` and 6 more fields, `2 XY` and 7, `u XY` and 8; then the path, and after a zero 2's old one.
            Reader fields{entry.substr(5)};
            for (int left = entry[0] == '1' ? 6 : entry[0] == '2' ? 7 : 8; left > 0; --left)
                fields.until(' ');
            WorkFile& file = status.files.emplace_back();
            file.path = fields.rest();
            if (entry[0] == '2') file.oldPath = reader.until();
            if (entry[0] == 'u') {
                file.unstaged = Change::Conflicted;
            } else {
                if (entry[2] != '.') file.staged = change(entry[2]);
                if (entry[3] != '.') file.unstaged = change(entry[3]);
            }
        }
    }
    return status;
}

std::vector<Ref> parseRefs(std::string_view text) {
    std::vector<Ref> refs;
    Reader reader{text};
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
                        .name = cleanText(name),
                        .id = std::string{annotated ? tagId : id},
                        .current = head == "*",
                        .upstream = cleanText(upstream),
                        .ahead = numberAfter(track, "ahead "),
                        .behind = numberAfter(track, "behind "),
                        .time = number<std::int64_t>(annotated ? tagTime : time),
                        .subject = cleanText(annotated ? tagSubject : subject)});
    }
    std::ranges::stable_sort(
        refs, [](const Ref& a, const Ref& b) { return a.kind != b.kind ? a.kind < b.kind : a.time > b.time; });
    return refs;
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
    for (Reader reader{text}; !reader.done();) {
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
    for (Reader reader{text}; !reader.done();)
        names.emplace_back(reader.until());
    return names;
}

std::vector<std::pair<std::string, std::string>> safeFilters(std::string_view text) {
    std::map<std::string, std::string> trusted; // of one given twice the last counts, as it does for git
    std::set<std::string> untrusted;            // the repository's
    for (Reader reader{text}; !reader.done();) {
        const std::string_view scope = reader.until();
        Reader entry{reader.until()};
        std::string key{entry.until('\n')};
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

std::string errorText(std::string_view text) {
    std::string_view found;
    for (Reader reader{text}; !reader.done();) {
        std::string_view line = reader.until('\n');
        if (takePrefix(line, "fatal: ") || takePrefix(line, "error: ")) {
            found = line;
            break;
        }
        if (found.empty() && !line.starts_with("warning: ") && !line.starts_with("hint: ")) found = line;
    }
    found = found.substr(0, found.find_last_not_of("\r ") + 1);
    return found.empty() ? "git failed" : "git: " + withoutCredentials(cleanText(found));
}

std::string withoutCredentials(std::string_view text) {
    std::string out;
    while (!text.empty()) {
        const std::size_t scheme = text.find("://");
        if (scheme == std::string_view::npos) break;
        out += text.substr(0, scheme + 3);
        text.remove_prefix(scheme + 3);
        const std::string_view address = text.substr(0, text.find_first_of(" \t\r\n'\"<>"));
        const std::size_t query = address.find('?');
        const std::string_view host = address.substr(0, address.find_first_of("/?"));
        const std::size_t user = host.rfind('@');
        const std::size_t from = user == std::string_view::npos ? 0 : user + 1;
        out += address.substr(from, query == std::string_view::npos ? query : query - from);
        text.remove_prefix(address.size());
    }
    out += text;
    return out;
}

std::string progressText(std::string_view line) {
    takePrefix(line, "remote: ");
    const std::size_t percent = line.find('%'), colon = line.find(": ");
    if (percent == std::string_view::npos || colon > percent) return {};
    const std::string_view number = line.substr(0, percent).substr(colon + 1);
    const std::size_t digits = number.find_first_not_of(' ');
    if (digits == std::string_view::npos || number.find_first_not_of("0123456789", digits) != std::string_view::npos)
        return {};
    return std::format("{}: {}%", cleanText(line.substr(0, colon)), number.substr(digits));
}

std::string failureText(std::string_view text, std::string_view command) {
    constexpr std::string_view prompts[] = {"Host key verification failed", "Permission denied (",
                                            "could not read Username",      "could not read Password",
                                            "Authentication failed",        "terminal prompts disabled",
                                            "failed to sign the data"};
    constexpr std::string_view notReasons[] = {"hint:",
                                               "To ",
                                               "Enumerating objects: ",
                                               "Delta compression using ",
                                               "Total ",
                                               "error: failed to push some refs to "};
    const bool asked = std::ranges::any_of(prompts, [&](std::string_view p) { return text.contains(p); });
    std::string out;
    for (Reader reader{text}; !reader.done();) {
        std::string_view line = reader.until('\n');
        line = line.substr(0, line.find_last_not_of("\r \t") + 1);
        line.remove_prefix(line.rfind('\r') + 1); // what the terminal would show of it
        const bool lineEnds = line.starts_with("warning: ") && line.contains("LF will be replaced by ");
        std::string_view news = line;
        takePrefix(news, "remote: ");
        const auto isNews = [&](std::string_view start) { return news.starts_with(start); };
        if (lineEnds || !progressText(line).empty() || std::ranges::any_of(notReasons, isNews) ||
            line.contains("unable to read askpass response"))
            continue;
        if (!takePrefix(line, "fatal: ")) takePrefix(line, "error: ");
        // Without colors: a hook may think it has a terminal.
        while (!line.empty()) {
            const std::size_t escape = line.find("\x1b[");
            out += line.substr(0, escape);
            if (escape == std::string_view::npos) break;
            const std::size_t end = line.find_first_not_of("0123456789;?", escape + 2);
            line.remove_prefix(end == std::string_view::npos ? line.size() : end + 1);
        }
        out += '\n';
    }
    const std::size_t first = out.find_first_not_of('\n');
    out = first == std::string::npos ? "git failed, and doesn't say why"
                                     : out.substr(first, out.find_last_not_of('\n') + 1 - first);
    if (asked) out += std::format("\n\nRun `{}` once in a terminal: there it can ask.", command);
    for (std::size_t tab = 0; (tab = out.find('\t', tab)) != std::string::npos;)
        out.replace(tab, 1, "  ");
    return withoutCredentials(cleanText(out));
}

CommitSearch::CommitSearch(std::string_view search, int skip, int count)
    : m_skip{skip}, m_count{static_cast<std::size_t>(std::max(0, count))} {
    imlui::platform::foldCase(search, m_search);
}

bool CommitSearch::holds(std::string_view text) {
    imlui::platform::foldCase(text, m_folded);
    return m_folded.contains(m_search);
}

bool CommitSearch::read(std::string_view bytes) {
    m_buffer += bytes;
    const std::string_view buffer = m_buffer;
    std::size_t start = 0; // of the commit being read
    while (m_scanned < buffer.size() && m_found.size() < m_count) {
        const std::size_t zero = buffer.find('\0', m_scanned);
        m_scanned = std::min(zero, buffer.size() - 1) + 1;
        if (zero == std::string_view::npos || ++m_zeros <= commitFields) continue;
        m_zeros = 0;
        Reader record{buffer.substr(start, zero - start)};
        start = m_scanned;
        Commit commit = readCommit(record);
        if (!holds(cleanText(record.rest())) && !holds(std::format("{} <{}>", commit.author, commit.email))) continue;
        if (m_skip > 0)
            --m_skip;
        else
            m_found.push_back(std::move(commit));
    }
    m_buffer.erase(0, start);
    m_scanned -= start;
    return m_found.size() < m_count;
}

} // namespace git
