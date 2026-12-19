// What changed in one file, as lines to show and as the patch they were made from.
export module git.file_diffs;

import std;

import git.disk;
import git.messages;
import git.parse;
import git.path_text;
import git.pick_lines;
import git.queries;
import git.runner;
import git.text_pieces;
import git.types;
import imlui.platform.utf8;
import wrap.process;

export namespace git {

/// For every diff. Uncommitted work in a submodule isn't looked for: git would run in it, by its own config.
constexpr std::string_view diffOptions[] = {
    "--no-color",
    "--no-ext-diff",
    "--no-textconv",
    "--find-renames",
    "-O/dev/null",
    "--submodule=short",
    "--ignore-submodules=dirty",
    "--src-prefix=a/",
    "--dst-prefix=b/",
    "--unified=3",
    "--inter-hunk-context=0",
};

/// What names the commit `id`, or HEAD's for "", and nothing that isn't a commit.
[[nodiscard]] std::string commitRevision(const std::string& id);

/// What the commit changed in `path`, against its first parent. Of a stash also in an untracked file.
[[nodiscard]] Diff commitDiff(Git& git, const std::string& id, const std::string& path, const std::stop_token& stop);

struct WorkPatch {
    Diff diff;
    std::string text; ///< git's
    bool untracked = false;
};
/// How much of a file is read.
struct ReadLimits {
    std::size_t patch = 8 * 1024 * 1024; ///< of a diff
    /// An untracked file that is bigger isn't given to git, which would read all of it at once: its first part is
    /// read here instead, and shown as git would.
    std::uintmax_t untracked = 2 * patch;
};

/// What is staged in `path`, or what isn't yet. An untracked file is all added. `path` is git's.
[[nodiscard]] WorkPatch workPatch(Git& git, const std::string& path, Section section, const std::stop_token& stop = {},
                                  const ReadLimits& limits = {});

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// What git looks at for a zero byte, which makes a file binary.
constexpr std::size_t binaryLook = 8000;
/// core.bigFileThreshold's: git takes a bigger file for binary.
constexpr std::uintmax_t defaultBigFile = 512 * 1024 * 1024;

struct Patch {
    std::string text;
    bool cut = false;
};

DiffLine noteLine(std::string text) {
    DiffLine line;
    line.kind = LineKind::Note;
    line.text = std::move(text);
    return line;
}

Diff note(std::string text) {
    Diff diff;
    diff.lines.push_back(noteLine(std::move(text)));
    return diff;
}

Patch patchOf(Git& git, Arguments arguments, const std::stop_token& stop, std::size_t most = ReadLimits{}.patch) {
    Patch patch;
    const wrap::Output output = git.read(std::move(arguments), stop, [&](std::string_view more) {
        patch.text += more.substr(0, most - patch.text.size());
        return patch.text.size() < most;
    });
    // 1: --no-index found differences.
    if (!output.enough && output.exitCode > 1) throw std::runtime_error{errorText(output.err)};
    patch.cut = output.enough;
    return patch;
}

/// What `command` and `revision` say changed in the file `path`, with the file it was renamed from if it was.
Patch filePatch(Git& git, const Arguments& command, const Arguments& revision, const std::string& path,
                const std::stop_token& stop) {
    const auto arguments = [&](const Arguments& format, const Arguments& paths) {
        Arguments all = command;
        append(all, format);
        append(all, diffOptions);
        append(all, revision);
        all.emplace_back("--");
        append(all, paths);
        return all;
    };
    Patch alone = patchOf(git, arguments({"--patch"}, {path}), stop);
    if (!addsFile(alone.text)) return alone;
    // Asked for one path git can't see a rename, so one is looked for among all that changed.
    const std::vector<CommitFile> renamed =
        parseFiles(git.readText(arguments({"--raw", "-z", "--diff-filter=R"}, {}), stop));
    const auto from = std::ranges::find(renamed, path, &CommitFile::path);
    return from == renamed.end() ? alone : patchOf(git, arguments({"--patch"}, {from->oldPath, path}), stop);
}

/// What git counts of a file's bytes to tell whether `text=auto` or core.autocrlf has it take CRLF for LF: not in a
/// file that it takes for binary by them.
class ByteCounts {
public:
    void add(std::string_view bytes) {
        for (const char c : bytes) {
            if (std::exchange(m_afterCr, false)) {
                if (c == '\n') continue; // CRLF
                ++m_loneCr;
            }
            const auto byte = static_cast<unsigned char>(c);
            if (c == '\r')
                m_afterCr = true;
            else if (c == '\0')
                ++m_nul;
            else if (byte == del || (byte < ' ' && !std::string_view{"\b\t\n\x1b\f"}.contains(c)))
                ++m_others;
            else if (c != '\n')
                ++m_printable;
            m_last = c;
        }
    }
    [[nodiscard]] bool binary() const {
        // A last end-of-file sign doesn't count.
        const std::uintmax_t others = m_others - (m_last == endOfFile ? 1 : 0);
        return m_afterCr || m_loneCr > 0 || m_nul > 0 || (m_printable >> printableShift) < others;
    }

private:
    static constexpr unsigned char del = 127;
    static constexpr char endOfFile = '\x1a';
    static constexpr int printableShift = 7; ///< a text has 128 printable bytes or more for each other one
    std::uintmax_t m_loneCr = 0, m_nul = 0, m_printable = 0;
    std::uintmax_t m_others = 0; ///< bytes that aren't printable, zeros apart
    bool m_afterCr = false;
    char m_last = 0;
};

/// How git reads a file into what it compares, by its attributes and config.
enum class LineEnds {
    AsTheyAre,
    Lf,      ///< CRLF is taken for LF
    IfText,  ///< so, unless ByteCounts take the file for binary
    Unknown, ///< in another way: only git can tell
};

/// By the values of the attributes text, eol and crlf.
LineEnds lineEndsOf(Git& git, std::string_view text, std::string_view eol, std::string_view crlf,
                    const std::stop_token& stop) {
    if (crlf != "unspecified") return LineEnds::Unknown; // the older attribute
    if (text == "unset") return LineEnds::AsTheyAre;
    if (text == "set" || (text == "unspecified" && (eol == "lf" || eol == "crlf"))) return LineEnds::Lf;
    if (text == "auto") return LineEnds::IfText;
    if (text != "unspecified") return LineEnds::Unknown;
    const std::string autocrlf = setting(git, "core.autocrlf", stop);
    return autocrlf.empty() || isOff(autocrlf) ? LineEnds::AsTheyAre : LineEnds::IfText;
}

/// git's patch of the untracked file `path`, of `size` bytes, made here from its first `most` bytes. nullopt when git
/// would show other bytes than the file has, by its attributes, in a way that isn't done here.
std::optional<Patch> bigFilePatch(Git& git, const std::string& path, std::uintmax_t size, std::size_t most,
                                  const std::stop_token& stop) {
    // Those asked for, in this order.
    enum Attribute : std::size_t { Diff, Encoding, Filter, Ident, Text, Eol, Crlf, Attributes };
    const std::vector<std::string> says = parseNames(git.readText(
        {"check-attr", "-z", "diff", "working-tree-encoding", "filter", "ident", "text", "eol", "crlf", "--", path},
        stop));
    constexpr std::size_t fields = 3; // "path\0attribute\0value\0" for each
    if (says.size() < fields * Attributes) return {};
    const auto valueOf = [&](Attribute attribute) -> const std::string& { return says[(attribute + 1) * fields - 1]; };
    const auto isSet = [&](Attribute attribute) {
        return valueOf(attribute) != "unspecified" && valueOf(attribute) != "unset";
    };
    // A filter (as Git LFS's) or the encoding git converts the file from, or `ident`, which shortens "$Id: ...$".
    if (valueOf(Encoding) != "unspecified" || isSet(Filter) || isSet(Ident)) return {};
    const LineEnds lineEnds = lineEndsOf(git, valueOf(Text), valueOf(Eol), valueOf(Crlf), stop);
    if (lineEnds == LineEnds::Unknown) return {};
    const std::string& diff = valueOf(Diff);
    if (diff != "unspecified" && diff != "set" && diff != "unset") return {}; // a driver, which may say it is binary
    const fs::path file = git.repository(stop).root / pathOf(path);
    std::ifstream in{file, std::ios::binary};
    std::string bytes(most, '\0');
    in.read(bytes.data(), static_cast<std::streamsize>(most));
    bytes.resize(static_cast<std::size_t>(in.gcount()));
    if (bytes.empty()) return {};
    const bool cut = bytes.size() < size;

#if defined(_WIN32)
    const std::string_view mode = "100644"; // as git has it on Windows
#else
    std::error_code ec;
    const bool runs = (fs::status(file, ec).permissions() & fs::perms::owner_exec) != fs::perms::none;
    const std::string_view mode = runs ? "100755" : "100644";
#endif
    Patch patch{.text = std::format("diff --git a/./{0} b/./{0}\nnew file mode {1}\n", path, mode), .cut = cut};
    // git takes a file for binary when it is too big to be read at once too.
    std::uintmax_t big = defaultBigFile;
    if (const std::string setting =
            firstLine(git.read({"config", "--type=int", "--get", "core.bigFileThreshold"}, stop).out);
        !setting.empty())
        std::from_chars(setting.data(), setting.data() + setting.size(), big);
    // `diff` makes it text whatever its size. Else a zero in its first part makes it binary, once its line ends are
    // as git takes them.
    const bool binary = diff == "unset" || (diff != "set" && size > big);
    bool toLf = !binary && lineEnds == LineEnds::Lf;
    if (!binary && lineEnds == LineEnds::IfText) { // by all of the file's bytes
        ByteCounts counts;
        counts.add(bytes);
        std::string more(most, '\0');
        while (in.read(more.data(), static_cast<std::streamsize>(more.size())) || in.gcount() > 0)
            counts.add(std::string_view{more}.substr(0, static_cast<std::size_t>(in.gcount())));
        toLf = !counts.binary();
    }
    if (toLf) {
        std::string lf;
        for (std::size_t i = 0; i < bytes.size(); ++i)
            if (bytes[i] != '\r' || i + 1 >= bytes.size() || bytes[i + 1] != '\n') lf += bytes[i];
        bytes = std::move(lf);
    }
    if (binary || (diff != "set" && bytes.substr(0, binaryLook).contains('\0'))) {
        patch.text += std::format("Binary files /dev/null and b/./{} differ\n", path);
        patch.cut = false;
        return patch;
    }
    const bool ends = bytes.ends_with('\n');
    const auto lines = std::ranges::count(bytes, '\n') + (ends ? 0 : 1);
    patch.text += std::format("--- /dev/null\n+++ b/./{}\n@@ -0,0 +1{} @@\n", path,
                              lines == 1 ? std::string{} : std::format(",{}", lines));
    for (const auto line : std::views::split(std::string_view{bytes}.substr(0, bytes.size() - (ends ? 1 : 0)), '\n')) {
        patch.text += '+';
        patch.text += std::string_view{line};
        patch.text += '\n';
    }
    if (!cut && !ends) patch.text += "\\ No newline at end of file\n";
    return patch;
}

WorkPatch untrackedPatch(Git& git, const std::string& path, const ReadLimits& limits, const std::stop_token& stop) {
    const bool folder = path.ends_with('/');
    Arguments list{"ls-files", "-z", "--others"};
    if (folder) list.emplace_back("--exclude-standard");
    append(list, Arguments{"--", path});
    const std::vector<std::string> names = parseNames(git.readText(std::move(list), stop));
    if (names.empty()) return {}; // it isn't changed, or gone meanwhile
    if (folder) {
        if (names.front() == path) return {.diff = note("Another git repository"), .text = {}};
        const std::size_t shown = DiffLimits{}.lines;
        Diff files;
        files.truncated = names.size() > shown;
        for (const std::string& name : names | std::views::take(shown))
            files.lines.push_back(noteLine(cleanText(name)));
        return {.diff = std::move(files), .text = {}};
    }
    // git would look into the folder a link leads to.
    std::error_code ec;
    if (const fs::path link = fs::read_symlink(git.repository(stop).root / pathOf(path), ec); !ec)
        return {.diff = note("A link to " + pathText(link)), .text = {}};
    std::optional<Patch> added;
    if (const std::uintmax_t size = fs::file_size(git.repository(stop).root / pathOf(path), ec);
        !ec && size > limits.untracked)
        added = bigFilePatch(git, path, size, limits.patch, stop);
    if (!added) {
        Arguments arguments{"diff", "--no-index", "--patch"};
        append(arguments, diffOptions);
        append(arguments, Arguments{"--", "/dev/null", "./" + path}); // "./": a file named "-" isn't the input
        added = patchOf(git, std::move(arguments), stop, limits.patch);
    }
    return {.diff = parseDiff(added->text, added->cut), .text = std::move(added->text), .untracked = true};
}

/// Whether `git add` would run a filter on the file that isn't run here.
bool lacksFilter(Git& git, const std::string& path, const std::stop_token& stop) {
    const std::vector<std::string> says = parseNames(git.readText({"check-attr", "-z", "filter", "--", path}, stop));
    if (says.size() < 3 || says[2] == "unspecified" || says[2] == "unset") return false;
    return std::ranges::any_of(git.filtersOff(stop), [&](const auto& setting) {
        return setting.first == std::format("filter.{}.clean", says[2]) ||
               setting.first == std::format("filter.{}.process", says[2]);
    });
}

} // namespace

std::string commitRevision(const std::string& id) { return (id.empty() ? "HEAD" : id) + "^{commit}"; }

Diff commitDiff(Git& git, const std::string& id, const std::string& path, const std::stop_token& stop) {
    Patch patch = filePatch(git, {"show", "-m", "--first-parent", "--format="},
                            {"--end-of-options", commitRevision(id)}, gitPath(path), stop);
    if (patch.text.empty() && exists(git, id + "^3", stop))
        if (const std::string untracked = untrackedOf(git, id, 3, stop); !untracked.empty())
            patch = filePatch(git, {"show", "--format="}, {"--end-of-options", untracked}, gitPath(path), stop);
    return parseDiff(patch.text, patch.cut);
}

WorkPatch workPatch(Git& git, const std::string& path, Section section, const std::stop_token& stop,
                    const ReadLimits& limits) {
    // --ours: a file in conflict is compared with our side.
    Patch changed =
        filePatch(git, {"diff", "--full-index", section == Section::Staged ? "--cached" : "--ours"}, {}, path, stop);
    WorkPatch work;
    if (changed.text.empty() && section == Section::Unstaged)
        work = untrackedPatch(git, path, limits, stop);
    else
        work = {.diff = parseDiff(changed.text, changed.cut), .text = std::move(changed.text)};
    if (section == Section::Unstaged && work.diff.lines.empty() && work.text.starts_with("* Unmerged path"))
        work.diff = note("In conflict: our side has no such file, or the file is as our side has it");
    if (!work.diff.truncated) work.diff.stamp = patchStamp(work.text, section);
    // What is shown isn't what would be staged then.
    if (section == Section::Unstaged && !work.diff.stamp.empty() && lacksFilter(git, path, stop))
        work.diff.stamp.clear();
    return work;
}

} // namespace git
