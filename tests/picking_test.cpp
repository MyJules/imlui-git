// Staging and unstaging some lines of a file: the index has to have the very bytes, and the file on the disk stays.
import std;

import git.git_program;
import git.parse;
import git.pick_lines;
import git.types;
import git_testing;
import wrap.process;

namespace {

namespace fs = std::filesystem;
using namespace git_testing;
using namespace std::string_literals;
using git::Change;
using git::LineKind;

bool isChange(const git::DiffLine& line) { return line.kind == LineKind::Added || line.kind == LineKind::Deleted; }

std::vector<int> allPlaces(const git::Diff& diff) {
    std::vector<int> found;
    for (std::size_t i = 0; i < diff.lines.size(); ++i)
        if (isChange(diff.lines[i])) found.push_back(static_cast<int>(i) + 1);
    return found;
}

/// The places of lines given as "+text" and "-text", each the next one that fits; "all": all that can be picked.
std::vector<int> places(const git::Diff& diff, const std::vector<std::string>& wanted) {
    if (wanted == std::vector{"all"s}) return allPlaces(diff);
    std::vector<int> found;
    std::size_t from = 0;
    const auto fits = [&](const git::DiffLine& line, const std::string& text) {
        return isChange(line) && (line.kind == LineKind::Added ? "+" : "-") + line.text == text;
    };
    for (const std::string& text : wanted) {
        while (from < diff.lines.size() && !fits(diff.lines[from], text))
            ++from;
        check(from < diff.lines.size(), "there is a line " + text);
        found.push_back(static_cast<int>(++from));
    }
    return found;
}

// What lines lead to, from fixed text

void testOrder() {
    const std::string old = "top\na\nb\nend\n";
    const std::string patch = "@@ -1,4 +1,5 @@\n top\n-a\n-b\n+x\n+y\n+z\n end\n";
    const auto both = [&](const std::vector<std::string>& picked) {
        const std::vector<int> lines = places(git::parseDiff(patch), picked);
        std::string out = git::pickLines(old, patch, lines, git::Section::Unstaged) + "| " + git::pickLines(old, patch, lines, git::Section::Staged);
        std::ranges::replace(out, '\n', ' ');
        return out;
    };
    same(both({"+x"}), "top x a b end | top y z end ", "an added line comes before those still to be deleted");
    same(both({"+y"}), "top a b y end | top x z end ", "but after them when one above it is left out");
    same(both({"+x", "+z"}), "top x a b z end | top y end ", "or between two that aren't");
    same(both({"-a"}), "top b end | top a x y z end ", "a deleted one");
    same(both({"-b"}), "top a end | top b x y z end ", "the other");
    same(both({"-b", "+x"}), "top a x end | top b y z end ", "a changed one");
    same(both({"-a", "+x"}), "top x b end | top a y z end ", "with one left below");
    same(both({"all"}), "top x y z end | top a b end ", "all");
}

void testLineEnds() {
    const auto picked = [](std::string_view old, std::string_view patch, const std::vector<std::string>& lines,
                           bool staged = false) {
        return git::pickLines(old, patch, places(git::parseDiff(patch), lines), git::sectionOf(staged));
    };
    const std::string end = "\\ No newline at end of file\n";
    const std::string neither = "@@ -1,2 +1,2 @@\n 1\n-a\n" + end + "+b\n" + end;
    same(picked("1\na", neither, {"-a"}), "1\n", "only the old last line");
    same(picked("1\na", neither, {"+b"}), "1\nb\na", "only the new one");
    same(picked("1\na", neither, {"all"}), "1\nb", "both");
    same(picked("1\na", neither, {"-a"}, true), "1\na\nb", "the old one back");
    same(picked("1\na", neither, {"+b"}, true), "1\n", "the new one taken back");
    const std::string gets = "@@ -1 +1,2 @@\n-a\n" + end + "+a\n+b\n";
    same(picked("a", gets, {"+b"}), "a\nb\n", "a line after one without a line end");
    same(picked("a", gets, {"-a", "+a"}), "a\n", "just the line end");
    same(picked("a", gets, {"+b"}, true), "a\n", "without the line after it");
    same(picked("a", gets, {"all"}, true), "a", "and back");
    const std::string loses = "@@ -1,2 +1 @@\n-a\n-b\n+a\n" + end;
    same(picked("a\nb\n", loses, {"-b"}), "a\n", "the other way round");
    same(picked("a\nb\n", loses, {"all"}), "a", "all of it");
    const std::string returns = "@@ -1,2 +1,3 @@\n 1\r\n-a\n" + end + "+a\r\n+b\r\n";
    same(picked("1\r\na", returns, {"+b"}), "1\r\na\r\nb\r\n", "a line end as the file has them");
    same(picked("1\r\na", returns, {"all"}), "1\r\na\r\nb\r\n", "with \\r");
    same(picked("1\n\n2\n", "@@ -1,3 +1,4 @@\n 1\n\n+\n 2\n", {"+"}), "1\n\n\n2\n", "an empty line without a mark");
    same(picked("", "@@ -0,0 +1,2 @@\n+a\n+b\n", {"+b"}), "b\n", "a new file");

    const std::string far = "@@ -1,4 +1,3 @@\n-line 1\n line 2\n line 3\n line 4\n"
                            "@@ -18,3 +17,4 @@ x\n line 18\n line 19\n line 20\n+more\n";
    same(picked(lines(1, 25), far, {"+more"}), lines(1, 20) + "more\n" + lines(21, 25), "the second part");
    same(picked(lines(1, 25), far, {"-line 1"}), lines(2, 25), "the first");
    check(errorOf([&] { (void)picked("other\n", far, {"-line 1"}); }).contains("isn't one of this file"),
          "another file");
}

void testPatchFile() {
    const std::string hunk = "--- a/f\n+++ b/f\n@@ -1 +1 @@\n-a\n+b\n";
    const auto of = [&](const std::string& header) { return git::patchFile("diff --git a/f b/f\n" + header + hunk); };
    check(of("index 12..34 100755\n") == git::PatchFile{"12", "34", "100755", "100755", false}, "a changed file");
    check(of("old mode 100644\nnew mode 100755\nindex 12..34\n") ==
              git::PatchFile{"12", "34", "100644", "100755", false},
          "with another mode");
    check(of("new file mode 100644\nindex 00..34\n") == git::PatchFile{"00", "34", "", "100644", false}, "a new one");
    check(of("deleted file mode 100644\nindex 12..00\n") == git::PatchFile{"12", "00", "100644", "", false}, "gone");
    check(of("similarity index 90%\nrename from a\nrename to f\nindex 12..34 100644\n")->renamed, "renamed");
    check(!of("index 12..34 120000\n") && !of("index 12..34 160000\n") && !of("new file mode 120000\nindex 0..1\n"),
          "links and submodules");
    check(!of("deleted file mode 100644\nindex 12..00\n" + hunk + "diff --git a/f b/f\nnew file mode 120000\n"),
          "a file that became a link");
    check(!git::patchFile("") && !git::patchFile("* Unmerged path f\ndiff --git a/f b/f\nindex 1..2 100644\n" + hunk) &&
              !git::patchFile("diff --git a/f b/f\nold mode 100644\nnew mode 100755\n"),
          "no lines, or a conflict");
}

// With git

std::string inIndex(const Repo& repo, const std::string& name) {
    const wrap::Output output = runGit(repo.folder.path, {"cat-file", "blob", ":" + name});
    return output.exitCode == 0 ? output.out : "(none)";
}

/// "100644 id" of `name` in the index, "" without it.
std::string entry(const Repo& repo, const std::string& name) {
    const std::string all = runGit(repo.folder.path, {"--literal-pathspecs", "ls-files", "--stage", "--", name}).out;
    return all.substr(0, all.find(" 0\t"));
}

/// The work tree's files, without git's own.
std::map<std::string, std::string> onDisk(const Repo& repo) {
    auto files = snapshot(repo.folder.path);
    std::erase_if(files, [](const auto& file) { return file.first.contains("/.git/"); });
    return files;
}

void pickPlaces(git::GitProgram& source, const std::string& path, bool staged, const std::string& stamp,
                const std::vector<int>& lines) {
    if (staged)
        source.unstageLines(path, stamp, lines, {});
    else
        source.stageLines(path, stamp, lines, {});
}

/// Asks and does it, as the app. Returns what the index has of the file then.
std::string pick(const Repo& repo, git::GitProgram& source, const std::string& path, bool staged,
                 const std::vector<std::string>& wanted) {
    const git::Diff diff = source.workDiff(path, staged, {});
    const auto before = onDisk(repo);
    check(!diff.stamp.empty(), "its lines can be picked: " + path);
    pickPlaces(source, path, staged, diff.stamp, places(diff, wanted));
    check(onDisk(repo) == before, "the files on the disk stay: " + path);
    return inIndex(repo, path);
}

void testPick() {
    Repo repo{"pick"};
    auto source = repo.source();
    repo.write("f", lines(1, 30));
    repo.write("other", "x\n");
    repo.commit("Base");
    const std::string edited = "first\n" + lines(1, 14) + "fifteen\n" + lines(16, 30) + "last\n";
    repo.write("f", edited);
    repo.write("other", "y\n");
    same(pick(repo, source, "f", false, {"-line 15", "+fifteen"}), lines(1, 14) + "fifteen\n" + lines(16, 30), "stage");
    same(status(repo), "MM f\n M other", "nothing else");
    same(pick(repo, source, "f", false, {"+last"}), lines(1, 14) + "fifteen\n" + lines(16, 30) + "last\n", "one more");
    same(pick(repo, source, "f", true, {"-line 15"}), lines(1, 15) + "fifteen\n" + lines(16, 30) + "last\n", "unstage");
    same(pick(repo, source, "f", true, {"all"}), lines(1, 30), "all that is staged");
    same(status(repo), " M f\n M other", "is as it was committed");
    same(pick(repo, source, "f", false, {"all"}), edited, "all that isn't");
    same(status(repo), "M  f\n M other", "as `git add`");
    source.unstage({"f"}, {});

    // Refused, and nothing is done.
    const git::Diff diff = source.workDiff("f", false, {});
    const std::string before = entry(repo, "f");
    const auto refused = [&](const std::string& stamp, const std::vector<int>& lines) {
        return errorOf([&] { source.stageLines("f", stamp, lines, {}); });
    };
    same(refused(diff.stamp, {}), "No lines are picked", "none");
    for (const int line : {0, -1, 1, 3, 1'000}) // the hunk, context, and what isn't there
        same(refused(diff.stamp, {2, line}), "Only added and deleted lines can be picked", std::format("{}", line));
    same(refused("", {2}), "Of f only all can be staged or unstaged", "a diff without a stamp");
    const std::string old = "f has changed since: look at it again";
    same(refused("1", {2}), old, "another diff");
    same(errorOf([&] { source.unstageLines("f", diff.stamp, {2}, {}); }), old, "the other side's");
    repo.write("f", edited + "!\n");
    same(refused(diff.stamp, {2}), old, "edited meanwhile");
    repo.write("f", edited);
    same(source.workDiff("f", false, {}).stamp, diff.stamp, "the same again");
    same(entry(repo, "f"), before, "nothing was staged");
    source.stageLines("f", diff.stamp, {2, 2}, {});
    same(inIndex(repo, "f"), "first\n" + lines(1, 30), "a line given twice");
    same(refused(diff.stamp, {2}), old, "done already");
    source.unstage({"f"}, {});
    repo.write(".git/index.lock", "");
    check(refused(diff.stamp, {2}).contains("index.lock"), "the index is locked");
    fs::remove(repo.folder.path / ".git/index.lock");
    repo.git({"update-index", "--add", "--cacheinfo", "100644," + repo.git({"rev-parse", ":other"}) + ",f"});
    same(refused(diff.stamp, {2}), old, "staged by another program");
}

void testPickNewAndGone() {
    Repo repo{"pick new"};
    auto source = repo.source();
    repo.write("gone", "a\nb\nc\n");
    repo.write("away", "a\nb\nc\n");
    repo.write("before it", lines(1, 20));
    repo.write("tool", "a\nb\n");
    repo.write("new/keep", "\n");
    repo.git({"add", "-A"});
    repo.git({"update-index", "--chmod=+x", "tool"});
    repo.git({"commit", "-q", "-m", "Base"});
    repo.git({"reset", "-q", "--hard"});

    repo.write("new/file", "a\nb\nc");
    same(pick(repo, source, "new/file", false, {"+a", "+c"}), "a\nc", "some of an untracked file");
    same(status(repo), "AM new/file", "which is added with them");
    same(pick(repo, source, "new/file", true, {"+c"}), "a\n", "less of it");
    same(pick(repo, source, "new/file", true, {"+a"}), "(none)", "nothing of it");
    same(status(repo), "?? new/file", "is untracked again");
    same(pick(repo, source, "new/file", false, {"all"}), "a\nb\nc", "all of it");
    same(status(repo), "A  new/file", "is as `git add`");
    source.unstage({"new/file"}, {});
    repo.git({"add", "--intent-to-add", "new/file"});
    same(pick(repo, source, "new/file", false, {"+b"}), "b\n", "one that was only named to git");
    same(status(repo), "AM new/file", "is staged then");
    source.unstage({"new/file"}, {});
    fs::remove(repo.folder.path / "new/file");

    fs::remove(repo.folder.path / "gone");
    fs::remove(repo.folder.path / "away");
    same(pick(repo, source, "gone", false, {"-b"}), "a\nc\n", "a line of a deleted file");
    same(status(repo), " D away\nMD gone", "the rest of it stays");
    same(pick(repo, source, "gone", false, {"all"}), "(none)", "all of it");
    same(status(repo), " D away\nD  gone", "is deleted");
    same(pick(repo, source, "gone", true, {"-b", "-c"}), "b\nc\n", "some come back");
    source.stage({"away"}, {});
    same(pick(repo, source, "away", true, {"all"}), "a\nb\nc\n", "or all");
    same(status(repo), " D away\nMD gone", "to the index alone");
    // A file takes a folder's place.
    fs::remove_all(repo.folder.path / "new");
    repo.write("new", "x\ny\n");
    const git::Diff over = source.workDiff("new", false, {});
    same(errorOf([&] { source.stageLines("new", over.stamp, {2}, {}); }), "Of new only all can be staged or unstaged",
         "while the folder is in the index");
    source.stage({"new", "new/keep"}, {});
    const std::string taken = errorOf([&] { pick(repo, source, "new/keep", true, {"all"}); });
    check(taken.contains("as both a file and as a directory"), "not where something else is staged: " + taken);
    same(inIndex(repo, "new"), "x\ny\n", "which stays");
    repo.git({"reset", "-q", "--hard"});

    repo.write("before it", "");
    same(pick(repo, source, "before it", false, {"all"}), "", "a file that was emptied is there still");
    same(status(repo), "M  \"before it\"", "as `git add` has it");
    repo.git({"reset", "-q", "--hard"});
    fs::rename(repo.folder.path / "before it", repo.folder.path / "after it");
    repo.write("after it", "first\n" + lines(1, 19) + "last\n");
    source.stage({"before it", "after it"}, {});
    same(pick(repo, source, "after it", true, {"+first", "+last"}), lines(1, 19), "a renamed file");
    check(status(repo).starts_with("RM \"before it\" -> \"after it\""), "stays renamed: " + status(repo));
    same(pick(repo, source, "after it", true, {"-line 20"}), lines(1, 20), "also without changes");
    same(entry(repo, "before it"), "", "without its old name");
    repo.git({"reset", "-q", "--hard"});

    repo.write("tool", "a\nb\nc\n");
    pick(repo, source, "tool", false, {"+c"});
    check(entry(repo, "tool").starts_with("100755 "), "the mode stays");
    pick(repo, source, "tool", true, {"+c"});
    same(status(repo), " M tool", "here too");
    repo.git({"reset", "-q", "--hard"});

    repo.write("x.txt", "a\nb\n");
    const git::Diff diff = source.workDiff("x.txt", false, {});
    repo.write(".git/info/exclude", "x.txt\n");
    same(errorOf([&] { source.stageLines("x.txt", diff.stamp, {2}, {}); }), "git is told to ignore x.txt", "ignored");
    repo.write("tool", "a\nb\nc\n");
    repo.git({"add", "tool"});
    repo.git({"update-index", "--assume-unchanged", "tool"});
    same(errorOf([&] { pick(repo, source, "tool", true, {"+c"}); }), "git is told not to look at tool", "flagged");

    // Before the first commit all is new.
    Repo empty{"pick first"};
    auto first = empty.source();
    empty.write("f", "a\nb\n");
    same(pick(empty, first, "f", false, {"+a"}), "a\n", "without commits");
    same(pick(empty, first, "f", false, {"+b"}), "a\nb\n", "the rest");
    same(pick(empty, first, "f", true, {"+a"}), "b\n", "and less");
    same(status(empty), "AM f", "it is added");
}

void testPickBytes() {
    Repo repo{"pick bytes"};
    auto source = repo.source();
    const std::string odd = "\xE9\xFF \t \n\n\x01\x1b[31m\x7f\r\r\n  \n\xEF\xBB\xBF+x\n-- y\n++ z\n"
                            "@@ -1 +1 @@\ndiff --git a/a b/b\n\\ No\n";
    repo.write("odd", "base\n");
    repo.write("text.nul", "base\n");
    repo.write(".gitattributes", "*.nul diff\n");
    repo.commit("Base");
    repo.write("odd", odd + "base\n" + odd);
    repo.write("text.nul", "base\na\0b\n\0\n"s);
    const git::Diff diff = source.workDiff("odd", false, {});
    const std::vector<int> all = allPlaces(diff);
    source.stageLines("odd", diff.stamp, {all.begin(), all.begin() + std::ranges::count(odd, '\n')}, {});
    same(inIndex(repo, "odd"), odd + "base\n", "bytes that aren't text");
    same(pick(repo, source, "odd", false, {"all"}), read(repo, "odd"), "all of them");
    same(pick(repo, source, "text.nul", false, {"all"}), read(repo, "text.nul"), "zeros, where they are called text");

#if defined(_WIN32)
    const std::vector<std::string> names{"sp ace", "-dash", "ünï 日本", "[a-z]", "deep/er/one", "'q'"};
#else
    const std::vector<std::string> names{"sp ace", "-dash", ":(top)x", "a\nb", "\"", "caf\xE9", "back\\slash"};
#endif
    for (const std::string& name : names) {
#if defined(_WIN32)
        repo.write(name, "a\nb\n");
#else
        std::ofstream{repo.folder.path / name} << "a\nb\n";
#endif
        for (const auto& file : source.status({})) {
            if (file.unstaged != Change::Untracked) continue;
            pick(repo, source, file.path, false, {"+b"});
            same(inIndex(repo, name), "b\n", "the name " + file.path);
            pick(repo, source, file.path, true, {"+b"});
            same(inIndex(repo, name), "(none)", "and back");
            source.stage({file.path}, {});
        }
    }
}

std::string withReturns(std::string text) {
    for (std::size_t at = 0; (at = text.find('\n', at)) != std::string::npos; at += 2)
        text.insert(at, 1, '\r');
    return text;
}

/// What the user's or the repository's config says doesn't get in the way.
void testPickConfig() {
    Repo repo{"pick config"};
    auto source = repo.source();
    const std::string base = "top  \n\n" + lines(1, 9);
    repo.write("f", base);
    repo.write("with returns", withReturns(lines(1, 9)));
    repo.commit("Base");
    repo.write(".git/config",
               read(repo, ".git/config") +
                   "[diff]\nnoprefix = true\nmnemonicPrefix = true\ncontext = 0\ninterHunkContext = 9\n"
                   "algorithm = patience\nexternal = false\nrenames = copies\nsuppressBlankEmpty = true\n"
                   "wordRegex = .\n[diff \"x\"]\ntextconv = false\ncommand = false\n[color]\nui = always\n"
                   "[core]\nquotePath = true\nwhitespace = cr-at-eol\n"
                   "[apply]\nwhitespace = fix\nignoreWhitespace = change\n");
    repo.write(".git/info/attributes", "f diff=x\n");
    const std::string edited = "top  \n\n\n  \n" + lines(1, 9);
    repo.write("f", edited);
    same(pick(repo, source, "f", false, {"+  "}), "top  \n\n  \n" + lines(1, 9), "whitespace");
    same(pick(repo, source, "f", false, {"all"}), edited, "all of it");
    same(pick(repo, source, "f", true, {"all"}), base, "and back");
    repo.write("f", base);

    repo.write("with returns", withReturns(lines(1, 9) + "one\ntwo\n"));
    same(pick(repo, source, "with returns", false, {"+two"}), withReturns(lines(1, 9) + "two\n"),
         "\\r\\n, as they are");
    repo.git({"reset", "-q", "--hard"});
    repo.git({"config", "core.autocrlf", "true"});
    repo.write("f", withReturns(base + "one\ntwo\n"));
    repo.write("new/f", withReturns("a\nb\n"));
    same(pick(repo, source, "f", false, {"+two"}), base + "two\n", "made \\n on the way");
    same(pick(repo, source, "new/f", false, {"+b"}), "b\n", "of a new file");
    same(pick(repo, source, "new/f", false, {"all"}), "a\nb\n", "all of it");
    repo.write("with returns", withReturns(lines(1, 9) + "one\n"));
    same(pick(repo, source, "with returns", false, {"all"}), withReturns(lines(1, 9) + "one\n"),
         "but not in one that has them");
    const std::string picked = entry(repo, "new/f") + entry(repo, "with returns");
    source.unstageAll({});
    source.stageAll({});
    same(picked, entry(repo, "new/f") + entry(repo, "with returns"), "as `git add`");

    // A filter of the user's runs in the diff too. One that only the repository names doesn't.
    const fs::path config = repo.folder.path / ".git/user";
    std::ofstream{config} << "[filter \"up\"]\nclean = tr a-z A-Z\n";
    wrap::Environment environment = testEnvironment;
    std::erase_if(environment, [](const auto& variable) { return variable.first == "GIT_CONFIG_GLOBAL"; });
    environment.emplace_back("GIT_CONFIG_GLOBAL", config.string());
    git::GitProgram users{repo.folder.path, environment};
    repo.write("in/.gitattributes", "*.up filter=up\n*.own filter=own\n*.none filter=none\n");
    repo.git({"config", "filter.own.clean", "tr a-z A-Z"});
    for (const char* name : {"in/a.up", "in/a.own", "in/a.none"})
        repo.write(name, "a\nb\n");
    same(pick(repo, users, "in/a.up", false, {"+B"}), "B\n", "a filter, of a new file");
    same(pick(repo, users, "in/a.up", false, {"all"}), "A\nB\n", "and of one that git knows");
    same(users.workDiff("in/a.own", false, {}).stamp, "", "what would be staged isn't shown");
    same(pick(repo, users, "in/a.none", false, {"+b"}), "b\n", "a filter nobody has is none");
    repo.git({"add", "in/a.own"});
    same(pick(repo, users, "in/a.own", true, {"+A"}), "B\n", "what is staged is shown");
}

void testNoStamp() {
    Repo repo{"no stamp"};
    auto source = repo.source();
    startMerge(repo);
    repo.write("binary", "a\0b"s);
    repo.write("empty", "");
    repo.write("long", lines(1, 20'001));
    const auto none = [&](const std::string& path, bool staged,
                          std::source_location where = std::source_location::current()) {
        same(source.workDiff(path, staged, {}).stamp, "", "no lines to pick: " + path, where);
    };
    for (const char* name : {"f", "binary", "empty", "long", "never was"}) {
        none(name, false);
        none(name, true);
    }
    repo.write("f", "done\n");
    repo.commit("Merge");
    repo.git({"update-index", "--chmod=+x", "f"});
    none("f", true);
    repo.write("f", "done\nmore\n");
    same(pick(repo, source, "f", false, {"+more"}), "done\nmore\n", "a mode and lines");
    same(pick(repo, source, "f", true, {"+more"}), "done\n", "only the lines");
    check(entry(repo, "f").starts_with("100755"), "the mode stays staged");
    repo.commit("Mode");

    runGit(repo.folder.path, {"init", "-q", "-b", "main", "nested"});
    runGit(repo.folder.path / "nested", {"commit", "-q", "--allow-empty", "-m", "x"});
    none("nested/", false);
    repo.git({"add", "nested"});
    none("nested", true);
    repo.write("folder/a", "x\n");
    none("folder/", false);

    // git takes this for a rename: a file that is only named to it, and one that is gone.
    repo.write("g", lines(1, 20));
    repo.commit("Lines");
    fs::remove(repo.folder.path / "g");
    repo.write("moved", lines(1, 20) + "more\n");
    repo.git({"add", "-N", "moved"});
    none("moved", false);
    repo.git({"reset", "-q", "--hard"});

    const std::string target = repo.git({"rev-parse", "HEAD:f"});
    repo.git({"update-index", "--add", "--cacheinfo", "120000," + target + ",link"});
    none("link", true);
    repo.git({"update-index", "--cacheinfo", "120000," + target + ",g"});
    none("g", true); // a file that became one
}

// Random files

std::vector<std::string> split(std::string_view text) {
    std::vector<std::string> out;
    bool starts = true;
    for (const char c : text) {
        if (starts) out.emplace_back();
        out.back() += c;
        starts = c == '\n';
    }
    return out;
}

/// Few words, so that lines repeat, with any line ends.
std::string randomFile(std::mt19937& random) {
    const auto below = [&](unsigned n) { return random() % n; };
    constexpr std::array words{"", "a", "b", "c", "\xFF", " ", "@@"};
    std::string out;
    for (auto count = below(14); count > 0; --count)
        (out += words[below(words.size())]) += below(4) == 0 ? "\r\n" : "\n";
    if (below(3) == 0 && !out.empty()) out.pop_back();
    return out;
}

/// `text` with some changes.
std::string randomEdit(const std::string& text, std::mt19937& random) {
    std::string out;
    for (const std::string& line : split(text)) {
        const auto what = random() % 8;
        if (what == 0) continue;
        if (what == 1) out += "new\n";
        if (what == 2) out += "x\r\n";
        if (what != 1) out += line;
        if (what == 3) out += line.ends_with('\n') ? "more\n" : "\nmore\n";
    }
    if (random() % 4 == 0) out += "end";
    return out;
}

/// What pickLines() should give, from both versions and the numbers of the lines, a change at a time.
std::string model(const std::string& oldText, const std::string& newText, const git::Diff& diff,
                  const std::set<int>& picked, bool staged) {
    struct Line {
        std::string text;
        bool picked;
    };
    const std::vector<std::string> before = split(oldText), after = split(newText);
    const auto at = [](std::optional<int> line) { return static_cast<std::size_t>(line.value_or(1)) - 1; };
    std::vector<std::string> out;
    std::vector<Line> deleted, added;
    const auto put = [&](auto from, auto to, bool wanted) {
        for (; from != to; ++from)
            if (from->picked == wanted) out.push_back(from->text);
    };
    const auto endChange = [&] {
        if (staged) {
            put(deleted.begin(), deleted.end(), true);
            put(added.begin(), added.end(), false);
        } else {
            // The added ones down to the first that is left out go above the deleted ones below the last picked.
            const auto rest = std::ranges::find(deleted.rbegin(), deleted.rend(), true, &Line::picked).base();
            const auto leftOut = std::ranges::find(added, false, &Line::picked);
            put(deleted.begin(), rest, false);
            put(added.begin(), leftOut, true);
            put(rest, deleted.end(), false);
            put(leftOut, added.end(), true);
        }
        deleted.clear();
        added.clear();
    };
    std::size_t next = 0; // of `before`
    for (std::size_t i = 0; i < diff.lines.size(); ++i) {
        const git::DiffLine& line = diff.lines[i];
        const bool is = picked.contains(static_cast<int>(i) + 1);
        if (line.kind == LineKind::Added) added.push_back({after[at(line.newLine)], is});
        if (line.kind == LineKind::Deleted) deleted.push_back({before[at(line.oldLine)], is});
        if (line.kind == LineKind::Context || line.kind == LineKind::Hunk) endChange();
        while (line.oldLine && next < at(line.oldLine))
            out.push_back(before[next++]);
        if (line.kind == LineKind::Context) out.push_back(before[next++]);
        if (line.kind == LineKind::Deleted) ++next;
    }
    endChange();
    out.insert(out.end(), before.begin() + static_cast<std::ptrdiff_t>(next), before.end());

    std::string text;
    for (std::size_t i = 0; i < out.size(); ++i) {
        text += out[i];
        if (out[i].ends_with('\n') || i + 1 == out.size()) continue;
        text += (i > 0 ? out[i - 1] : out[i + 1]).ends_with("\r\n") ? "\r\n" : "\n";
    }
    return text;
}

std::set<int> randomPicks(const git::Diff& diff, std::mt19937& random) {
    std::set<int> picked;
    for (const int line : allPlaces(diff))
        if (random() % 2 == 0) picked.insert(line);
    return picked;
}

void testRandom() {
    Repo repo{"random"};
    auto source = repo.source();
    std::mt19937 random{20'261'214};
    std::vector<std::pair<std::string, std::string>> versions(250);
    const auto name = [](std::size_t i) { return std::format("f{:03}", i); };
    for (std::size_t i = 0; i < versions.size(); ++i) {
        auto& [before, after] = versions[i];
        before = randomFile(random);
        after = i % 7 == 0 ? randomFile(random) : randomEdit(before, random);
        repo.write(name(i), before);
    }
    repo.commit("Before");
    for (std::size_t i = 0; i < versions.size(); ++i)
        repo.write(name(i), versions[i].second);
    const auto files = onDisk(repo);

    // All of git's diffs at once, as programs are slow to start.
    const std::string patches = runGit(repo.folder.path, {"diff", "--full-index", "--no-renames"}).out;
    int patched = 0;
    for (std::size_t i = 0; i < versions.size(); ++i) {
        const auto& [before, after] = versions[i];
        const std::size_t start = patches.find(std::format("diff --git a/{0} b/{0}\n", name(i)));
        check((start == std::string::npos) == (before == after), "a patch for each change");
        if (start == std::string::npos) continue;
        ++patched;
        const std::size_t end = patches.find("\ndiff --git ", start);
        const std::string patch = patches.substr(start, end == std::string::npos ? end : end + 1 - start);
        const git::Diff diff = git::parseDiff(patch);
        check(git::patchFile(patch).has_value(), "lines to pick");
        same(git::pickLines(before, patch, allPlaces(diff), git::Section::Unstaged), after, "all lines staged");
        same(git::pickLines(before, patch, allPlaces(diff), git::Section::Staged), before, "all lines unstaged");
        for (int round = 0; round < 8; ++round) {
            const std::set<int> picked = randomPicks(diff, random);
            if (picked.empty()) continue;
            const std::vector<int> lines{picked.begin(), picked.end()};
            for (const bool staged : {false, true})
                same(git::pickLines(before, patch, lines, git::sectionOf(staged)), model(before, after, diff, picked, staged),
                     std::format("{}, staged {}, {}", patch, staged, lines));
        }
    }
    check(patched > 180, std::format("{} have changed", patched));

    // The whole way.
    std::vector<std::string> whole;
    std::vector<std::size_t> some; // the first that have changed
    for (std::size_t i = 0; some.size() < 3; ++i)
        if (versions[i].first != versions[i].second) some.push_back(i);
    for (const std::size_t i : some) {
        const auto& [before, after] = versions[i];
        for (const bool staged : {false, true}) {
            const git::Diff diff = source.workDiff(name(i), staged, {});
            const std::set<int> picked = randomPicks(diff, random);
            if (!picked.empty()) {
                pickPlaces(source, name(i), staged, diff.stamp, {picked.begin(), picked.end()});
                same(inIndex(repo, name(i)), model(before, after, diff, picked, staged), name(i));
            }
            if (staged) continue;
            const git::Diff rest = source.workDiff(name(i), false, {});
            source.stageLines(name(i), rest.stamp, allPlaces(rest), {});
            whole.push_back(entry(repo, name(i)));
        }
    }
    repo.git({"reset", "-q"});
    repo.git({"add", "-A"});
    for (std::size_t i = 0; i < some.size(); ++i)
        same(whole[i], entry(repo, name(some[i])), "all lines are what `git add` stages");
    check(onDisk(repo) == files, "the files on the disk are as they were");
}

} // namespace

int main() {
    testOrder();
    testLineEnds();
    testPatchFile();
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {
        {"pick", testPick},        {"new and gone", testPickNewAndGone},
        {"bytes", testPickBytes},  {"config", testPickConfig},
        {"no stamp", testNoStamp}, {"random", testRandom}};
    return runTests(tests);
}
