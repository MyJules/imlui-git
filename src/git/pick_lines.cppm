// Some lines of a patch of one file: what the file is once only these are staged, or unstaged. Made from the bytes of
// the old version and of the patch, so that it needn't be found out again where they belong, as `git apply` would. No
// git is run here.
export module git.pick_lines;

import std;

import git.parse;
import git.types;

export namespace git {

/// What a patch says of its file.
struct PatchFile {
    std::string oldId, newId;     ///< its two versions
    std::string oldMode, newMode; ///< "" where there is no file
    bool renamed = false;
    bool operator==(const PatchFile&) const = default;
};

/// Of a patch made with `--full-index`; nullopt when it isn't one of lines in one plain file: it is binary, in
/// conflict, a link, a submodule, or only its mode has changed.
[[nodiscard]] std::optional<PatchFile> patchFile(std::string_view patch);

/// Diff::stamp for the whole patch; "" when its lines can't be picked.
[[nodiscard]] std::string patchStamp(std::string_view patch, Section section);

/// The version to have in the index. `lines`: places in parseDiff(patch).lines, from 1 on. `staged`: these are taken
/// back from what is staged, else they are added to it. `old`: the version before the patch. Throws when a line isn't
/// an added or a deleted one.
[[nodiscard]] std::string pickLines(std::string_view old, std::string_view patch, const std::vector<int>& lines,
                                    Section section);

} // namespace git

module :private;

namespace git {

namespace {

constexpr std::string_view noNewline = "\\ "; ///< what git writes after a line without a line end

bool isPlainFile(std::string_view mode) { return mode.empty() || mode == "100644" || mode == "100755"; }

/// A file that is put together from lines, each with its line end. Only the last one may be without.
class Lines {
public:
    void add(std::string_view line) {
        if (line.empty()) return;
        if (!m_text.empty() && !m_text.ends_with('\n')) {
            const std::size_t before = m_text.rfind('\n');
            const std::string_view like =
                before == std::string::npos ? line : std::string_view{m_text}.substr(0, before + 1);
            m_text += like.ends_with("\r\n") ? "\r\n" : "\n";
        }
        m_text += line;
    }
    void add(std::vector<std::string_view>& lines) {
        for (const std::string_view line : std::exchange(lines, {}))
            add(line);
    }
    std::string take() { return std::move(m_text); }

private:
    std::string m_text;
};

} // namespace

std::optional<PatchFile> patchFile(std::string_view patch) {
    // A file's own lines start with another character. Where the type has changed there are two patches.
    if (!patch.starts_with("diff --git ") || patch.contains("\ndiff --git ")) return std::nullopt;
    const std::size_t header = patch.find("\n@@ ");
    if (header == std::string_view::npos) return std::nullopt;
    PatchFile file;
    for (const auto part : std::views::split(patch.substr(0, header), '\n')) {
        const std::string_view line{part};
        const auto after = [&](std::string_view word, std::string& value) {
            if (line.starts_with(word)) value = line.substr(word.size());
        };
        after("old mode ", file.oldMode);
        after("deleted file mode ", file.oldMode);
        after("new mode ", file.newMode);
        after("new file mode ", file.newMode);
        if (line.starts_with("rename from ")) file.renamed = true;
        std::string ids; // "old..new", and the mode when both have the same
        after("index ", ids);
        if (const std::size_t dots = ids.find(".."); dots != std::string::npos) {
            const std::size_t space = std::min(ids.find(' '), ids.size());
            file.oldId = ids.substr(0, dots);
            file.newId = ids.substr(dots + 2, space - dots - 2);
            if (space < ids.size()) file.oldMode = file.newMode = ids.substr(space + 1);
        }
    }
    if (file.oldId.empty() || !isPlainFile(file.oldMode) || !isPlainFile(file.newMode)) return std::nullopt;
    return file;
}

std::string patchStamp(std::string_view patch, Section section) {
    const auto file = patchFile(patch);
    // A file that was only named to git may look like another one's new name. That one's lines would be staged too.
    if (!file || (file->renamed && section == Section::Unstaged)) return {};
    return std::format("{}{}..{} {:x}", section == Section::Staged ? "staged " : "", file->oldId, file->newId,
                       std::hash<std::string_view>{}(patch));
}

std::string pickLines(std::string_view old, std::string_view patch, const std::vector<int>& lines, Section section) {
    std::vector<std::string_view> raw;
    const Diff diff = parseDiff(patch, false, {}, &raw);
    std::vector<bool> picked(diff.lines.size());
    if (lines.empty()) throw std::runtime_error{"No lines are picked"};
    for (const int line : lines) {
        const std::size_t at = line > 0 ? static_cast<std::size_t>(line) - 1 : picked.size();
        if (at >= picked.size() || (diff.lines[at].kind != LineKind::Added && diff.lines[at].kind != LineKind::Deleted))
            throw std::runtime_error{"Only added and deleted lines can be picked"};
        picked[at] = true;
    }

    const bool staged = section == Section::Staged;
    Lines text;
    int next = 1; // the line `old` goes on with
    const auto take = [&] {
        const std::size_t end = old.find('\n');
        const std::string_view line = old.substr(0, end == std::string_view::npos ? end : end + 1);
        old.remove_prefix(line.size());
        ++next;
        return line;
    };
    // As in `git gui` a line that is staged comes before the deleted ones that aren't yet: in the next diff it is above
    // the change that is left, not within it. Only one left out before it shows that it belongs further down.
    std::vector<std::string_view> waiting;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const DiffLine& line = diff.lines[i];
        if (line.kind == LineKind::Note) continue;
        if (line.kind == LineKind::Hunk || line.kind == LineKind::Context) text.add(waiting);
        while (line.oldLine && next < *line.oldLine && !old.empty())
            text.add(take());
        if (line.kind == LineKind::Hunk) continue;

        // With its line end, but without the mark, which git may leave out before an empty line.
        const bool marked = !raw[i].empty();
        const bool ends = i + 1 == raw.size() || !raw[i + 1].starts_with(noNewline);
        const std::size_t start = static_cast<std::size_t>(raw[i].data() - patch.data()) + (marked ? 1 : 0);
        const std::string_view bytes = patch.substr(start, raw[i].size() - (marked ? 1 : 0) + (ends ? 1 : 0));
        if (line.oldLine && take() != bytes) throw std::runtime_error{"git's diff isn't one of this file"};

        const bool changes = picked[i] != staged;
        if (line.kind == LineKind::Context)
            text.add(bytes);
        else if (changes == (line.kind == LineKind::Deleted)) // it isn't in the new file
            text.add(waiting);
        else if (line.kind == LineKind::Deleted && !staged)
            waiting.push_back(bytes);
        else
            text.add(bytes);
    }
    text.add(waiting);
    text.add(old);
    return text.take();
}

} // namespace git
