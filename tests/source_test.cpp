// The git program as the app's source: what it prints on fixed text, and the whole of it over repositories made here.
// Module-only, like the app: no test framework, a failed check prints and the exit code is 1.
import std;

import git.commit_search;
import git.disk;
import git.file_diffs;
import git.git_program;
import git.messages;
import git.parse;
import git.path_text;
import git.runner;
import git.types;
import git.workspace;
import git_testing;
import wrap.process;

namespace {

namespace fs = std::filesystem;
using namespace git_testing;
using namespace std::string_literals;
using namespace std::string_view_literals;
using git::Change;
using git::LineKind;
using git::RefKind;

fs::path thisProgram;
constexpr std::string_view versionVariable = "TEST_GIT_VERSION";

// Fixed text

void testParseLog() {
    const auto commits =
        git::parseLog("aaaa\0aa\0Zoë\0z@x.org\0"
                      "1700000000\0bbbb cccc\0HEAD -> refs/heads/main, tag: refs/tags/v1, refs/remotes/origin/HEAD, "
                      "refs/remotes/origin/main\0Merge, with a comma\0"
                      "bbbb\0bb\0caf\xE9\0\0\0\0HEAD\0\0"
                      "cut\0off"sv);
    same(commits.size(), 2, "whole commits only");
    if (commits.size() != 2) return;
    check(commits[0].id == "aaaa" && commits[0].shortId == "aa" && commits[0].author == "Zoë", "ids and the author");
    check(commits[0].email == "z@x.org" && commits[0].time == 1700000000, "email and time");
    check(commits[0].parents == std::vector<std::string>{"bbbb", "cccc"}, "a merge's parents");
    same(draw(commits[0].labels), "B:main T:v1 R:origin/main ", "labels");
    same(commits[0].subject, "Merge, with a comma", "subject");
    same(commits[1].author, "caf\xEF\xBF\xBD", "invalid UTF-8 repaired");
    same(draw(commits[1].labels), "H:HEAD ", "a detached HEAD");
    check(commits[1].parents.empty() && commits[1].time == 0, "a root commit, an empty time");
}

void testParseCommit() {
    const auto details = git::parseCommit(
        "aaaa\0aa\0A\0a@x\0"
        "5\0\0\0Subject\0Body\r\n\tindented\n\n\0\0\n"
        ":100644 100644 111 222 M\0a b\0:100644 100755 111 222 R090\0old\0new\nline\0:000000 100644 000 222 A\0p.png\0"
        "3\t1\ta b\0"
        "1\t0\t\0old\0new\nline\0-\t-\tp.png\0"sv);
    same(details.body, "Body\n\tindented", "the body, its tab kept");
    same(draw(details.files), "M a b +3 -1\nR new\nline < old +1 -0\nA p.png +0 -0 binary\n", "files");
    check(git::parseCommit("a\0a\0A\0a\0"
                           "5\0\0\0S\0\0"sv)
              .files.empty(),
          "a commit without changes");
}

void testParseStatus() {
    const auto status = git::parseStatus("# branch.oid abcd\0# branch.head topic\0# branch.upstream origin/topic\0"
                                         "# branch.ab +3 -12\0# stash 2\0"
                                         "1 MM N... 100644 100644 100644 1 2 with space\0"
                                         "2 R. N... 100644 100644 100644 1 2 R100 new\nname\0old name\0"
                                         "u UU N... 1 2 3 4 5 6 7 in conflict\0"
                                         "1 .M SC.. 160000 160000 160000 1 2 sub\0"
                                         "? ? odd\0? folder/\0"sv);
    same(status.info.head, "abcd", "head");
    check(status.info.branch == "topic" && status.info.upstream == "origin/topic", "branch and upstream");
    check(status.info.ahead == 3 && status.info.behind == 12, "ahead and behind");
    same(draw(status.files), "MM with space\nR. new\nname < old name\n.U in conflict\n.M sub\n.? ? odd\n.? folder/\n",
         "files");
    const auto fresh = git::parseStatus("# branch.oid (initial)\0# branch.head main\0"sv).info;
    check(fresh.head.empty() && fresh.branch == "main", "before the first commit");
    check(git::parseStatus("# branch.oid ab\0# branch.head (detached)\0"sv).info.branch.empty(), "a detached HEAD");
    check(!status.info.upstreamGone && !fresh.upstreamGone, "an upstream that is there, and none");
    check(git::parseStatus("# branch.oid ab\0# branch.head x\0# branch.upstream origin/x\0"sv).info.upstreamGone,
          "an upstream that is gone");
    check(!git::parseStatus("# branch.oid ab\0# branch.head x\0# branch.upstream origin/x\0# branch.ab +? -?\0"sv)
               .info.upstreamGone,
          "one that wasn't counted");
}

void testParseRefs() {
    const auto refs = git::parseRefs("refs/heads/old\0old\0\0 \0\0\0commit\0aa\0"
                                     "10\0one\0\0\0\0\0\n"
                                     "refs/heads/main\0heads/main\0\0*\0origin/main\0ahead 2, behind 1\0commit\0bb\0"
                                     "20\0two\0\0\0\0\0\n"
                                     "refs/remotes/origin/HEAD\0origin\0refs/remotes/origin/main\0 \0\0\0commit\0bb\0"
                                     "20\0two\0\0\0\0\0\n"
                                     "refs/tags/v1\0v1\0\0 \0\0\0tag\0cc\0\0release\0commit\0aa\0"
                                     "10\0one\0\n"
                                     "refs/tags/tree\0tree\0\0 \0\0\0tree\0dd\0\0\0\0\0\0\0\n"
                                     "refs/heads/gone\0gone\0\0 \0origin/x\0gone\0commit\0aa\0"
                                     "5\0one\0\0\0\0\0\n"sv);
    same(refs.size(), 4, "refs that name commits");
    if (refs.size() != 4) return;
    check(refs[0].name == "heads/main" && refs[0].current && refs[0].ahead == 2 && refs[0].behind == 1, "main");
    check(refs[1].name == "old" && !refs[1].current && refs[1].time == 10, "the newest first");
    check(refs[2].upstream == "origin/x" && refs[2].ahead == 0 && refs[2].upstreamGone && !refs[0].upstreamGone,
          "an upstream that is gone");
    check(refs[3].kind == RefKind::Tag && refs[3].id == "aa" && refs[3].subject == "one" && refs[3].time == 10,
          "an annotated tag is its commit");
}

void testParseDiff() {
    constexpr std::string_view patch = "diff --git a/f b/f\nold mode 100644\nnew mode 100755\nindex 1..2\n"
                                       "--- a/f\n+++ b/f\n"
                                       "@@ -1,3 +1,3 @@ int main() {\n"
                                       " same\r\n"
                                       "--- a/not a header\n"
                                       "+++ b/neither\n"
                                       "\n"
                                       "@@ -10 +10,2 @@\n"
                                       "-\ttab\n"
                                       "\\ No newline at end of file\n"
                                       "+caf\xE9\n"
                                       "+@@ -1 +1 @@\n"
                                       "\\ No newline at end of file\n";
    const auto diff = git::parseDiff(patch);
    same(draw(diff),
         "\\.,.|Mode 100755, was 100644\n"
         "@1,1|int main() {\n"
         " 1,1|same\n"
         "-2,.|-- a/not a header\n"
         "+.,2|++ b/neither\n"
         " 3,3|\n"
         "@10,10|\n"
         "-10,.|\ttab\n"
         "\\.,.|No newline at end of file\n"
         "+.,10|caf\xEF\xBF\xBD\n"
         "+.,11|@@ -1 +1 @@\n"
         "\\.,.|No newline at end of file\n",
         "a diff");
    check(!diff.truncated && !diff.binary, "whole, and text");

    same(draw(git::parseDiff("--- /dev/null\n+++ b/f\n@@ -0,0 +1 @@\n+x\n")), "@.,1|\n+.,1|x\n", "a new file");
    check(git::parseDiff("diff --git a/x b/x\nBinary files a/x and b/x differ\n").binary, "a binary file");
    check(git::parseDiff("").lines.empty(), "no diff");

    const git::DiffLimits few{.lines = 2, .lineBytes = 5};
    const auto cut = git::parseDiff("@@ -0,0 +1,3 @@\n+1234é\n+b\n+c\n", false, few);
    same(draw(cut), "@.,1|\n+.,1|1234…\n", "a long line is cut between characters, and many lines too");
    check(cut.truncated, "truncated");
    same(draw(git::parseDiff("@@ -0,0 +1,3 @@\n+a\n+hal", true)), "@.,1|\n+.,1|a\n", "half a line is dropped");
    same(draw(git::parseDiff("@@ -0,0 +1 @@\n+123456789", true, {.lines = 9, .lineBytes = 5})), "@.,1|\n+.,1|12345…\n",
         "not one that is cut anyway");

    check(git::addsFile("diff --git a/f b/f\nnew file mode 100644\n@@ -0,0 +1 @@\n+x\n"), "adds a file");
    check(!git::addsFile("diff --git a/f b/f\nindex\n@@ -1 +1 @@\n-new file mode 1\n+\nnew file mode 1\n"), "doesn't");
}

void testParseOther() {
    same(git::errorText("warning: slow\nhint: x\nfatal: bad revision 'x'\r\nhint: y\n"), "git: bad revision 'x'",
         "the error's line");
    same(git::errorText("warning: slow\n"), "git failed", "no line");
    same(git::cleanText("a\r\nb\tc\rd\xFF"), "a\nb\tc\rd\xEF\xBF\xBD", "clean text");
    same(git::terminalText("a\r\nb\tc\x1B]0;title\x07"
                           "d\x7F\xC2\x9B"
                           "2J\xC2\xA0\xFF"),
         "a\nb\tc?]0;title?d??2J\xC2\xA0\xEF\xBF\xBD", "text for a terminal");

    const auto safe = git::safeFilters("system\0filter.lfs.clean\ngit-lfs clean\0"
                                       "local\0filter.lfs.clean\nevil\0local\0filter.a=b.c.process\nevil\0"
                                       "local\0filter.a=b.c.required\ntrue\0"sv);
    const std::map<std::string, std::string> map{safe.begin(), safe.end()};
    check(map.at("filter.lfs.clean") == "git-lfs clean" && map.at("filter.a=b.c.process").empty() &&
              map.at("filter.a=b.c.required") == "false",
          "the user's filter wins, another runs nothing");
    check(map.size() == 3, "and an empty `process` doesn't take the user's `clean` away");
    check(git::safeFilters("global\0filter.lfs.clean\ngit-lfs clean\0"sv).empty(), "nothing to keep out");

    check(git::parseVersion("git version 2.54.0.windows.1\n") == std::pair{2, 54}, "git's version");
    check(git::parseVersion("git version 3.1\n") == std::pair{3, 1}, "a short one");
    check(git::parseVersion("something else 2.40\n") == std::pair{0, 0}, "none");
}

/// Each name is another text, and comes back from it: two of them must never name one file.
void testPathTexts() {
    same(git::shownPath("sp ace/ünï 日本"), "sp ace/ünï 日本", "as it is");
    same(git::shownPath("caf\xE9/\xE6\x97x"), "caf\\351/\\346\\227x", "bytes that are no character");
    same(git::shownPath("back\\slash\\3\\08"), "back\\slash\\3\\08", "a backslash");
    same(git::shownPath("caf\\351"), "caf\\134351", "one that looks like such a byte");
    const std::vector<std::string> names{"caf\xE9", "caf\xE8", "caf\\351",    "caf\\134351",  "caf\xEF\xBF\xBD",
                                         "a",       "\\",      "\\\xE9",      "\\3\xE9",      "\\35\xE9",
                                         "\xE9",    "\xFF\\3", "\\\\351\xC3", "\xC3\xA9\xC3", "\\1341\\377"};
    std::set<std::string> texts;
    for (const std::string& name : names) {
        const std::string text = git::shownPath(name);
        check(texts.insert(text).second, "another text: " + text);
        check(git::gitPath(text) == name, "and back: " + text);
    }
}

void testSearch() {
    const std::string record =
        std::format("id{0}i{0}Zoë Ångström{0}zoe@x.org{0}1{0}{0}{0}Fix{0}Fix\n\nLa CAFÉ.*\n{0}", '\0');
    const auto finds = [&](std::string_view text) {
        git::CommitSearch search{text, 0, 5};
        search.read(record);
        return search.found().size() == 1;
    };
    check(finds("fIX") && finds("café") && finds("ångSTRÖM") && finds("ZOE@x"), "any case, message or author");
    check(finds("café.*") && !finds("caf.") && !finds("id"), "plain text, and not the other fields");

    git::CommitSearch search{"fix", 1, 2};
    const std::string five = record + record + record + record + record;
    int read = 0;
    while (search.read(std::string_view{five}.substr(static_cast<std::size_t>(read), 1)))
        if (++read == static_cast<int>(five.size())) break;
    check(search.found().size() == 2 && read < static_cast<int>(record.size() * 3), "stops once it has enough");
}

// Repositories

void testEmpty() {
    Repo repo{"empty"};
    auto source = repo.source();
    const auto info = source.info({});
    check(info.branch == "main" && info.head.empty(), "a branch without commits");
    check(pathOf(info.root) == repo.folder.path, "the root: " + info.root);
    check(pathOf(info.name) == repo.folder.path.filename(), "the name: " + info.name);
    check(source.log({}, {}).empty() && source.refs({}).empty() && source.status({}).empty(), "nothing in it");
    check(source.log({.ref = {}, .search = "x", .path = {}}, {}).empty(), "nothing to search");

    repo.write("a", "1\n");
    same(draw(source.status({})), ".? a\n", "an untracked file");
    repo.git({"add", "a"});
    same(draw(source.status({})), "A. a\n", "a staged file");
    same(draw(source.workDiff("a", true, {})), "@.,1|\n+.,1|1\n", "staged before the first commit");
}

void testHistory() {
    Repo repo{"history"};
    auto source = repo.source();
    repo.write("a.txt", lines(1, 20));
    repo.write("dir/with space.txt", "one\n");
    const std::string root = repo.commit("Root\n\nFirst body line\n\n  second");
    repo.git({"tag", "-a", "v1.0", "-m", "The first release"});

    repo.git({"checkout", "-q", "-b", "topic"});
    repo.write("topic.txt", "topic\n");
    const std::string topic = repo.commit("Topic work");
    repo.git({"checkout", "-q", "main"});
    repo.write("a.txt", "line 0\n" + lines(1, 20));
    const std::string second = repo.commit("Second change");
    repo.seconds += 86'400;
    repo.git({"merge", "-q", "--no-ff", "-m", "Merge topic", "topic"});
    const std::string merge = repo.git({"rev-parse", "HEAD"});

    auto log = source.log({}, {});
    same(subjects(log), "Merge topic, Second change, Topic work, Root", "the log");
    check(log.size() == 4 && log[0].id == merge && log[0].parents == std::vector{second, topic}, "the merge");
    same(draw(log.front().labels), "B:main ", "labels of HEAD");
    same(draw(log[3].labels), "T:v1.0 ", "a tag");
    check(log[3].author == "Test Person" && log[3].email == "test@example.org" && log[3].time == 1'700'086'400,
          "the author and time");
    check(merge.starts_with(log[0].shortId) && log[0].shortId.size() >= 4 && log[0].shortId.size() < 40, "a short id");

    const auto query = [&](std::string ref, std::string search, std::string path, int skip = 0, int count = 200) {
        return subjects(source.log(
            {.ref = std::move(ref), .search = std::move(search), .path = std::move(path), .skip = skip, .count = count},
            {}));
    };
    same(query("topic", "", ""), "Topic work, Root", "another branch");
    same(query("v1.0", "", ""), "Root", "a tag");
    same(query(second, "", ""), "Second change, Root", "an id");
    same(query("", "", "a.txt"), "Second change, Root", "a file's commits");
    same(query("", "", "", 1, 2), "Second change, Topic work", "a page");
    same(query("", "SECOND", ""), "Second change, Root", "a search finds subjects and bodies in any case");
    same(query("", "second", "", 1, 1), "Root", "a page of a search");
    same(query("", "test person", "a.txt"), "Second change, Root", "a search for the author in a file's commits");
    same(query("", "sec.nd", ""), "", "a search is no pattern");

    const auto details = source.commit(root, {});
    check(details.commit.id == root && details.body == "First body line\n\n  second", "a root commit");
    same(draw(details.files), "A a.txt +20 -0\nA dir/with space.txt +1 -0\n", "its files are all new");
    same(draw(source.commitDiff(root, "dir/with space.txt", {})), "@.,1|\n+.,1|one\n", "its diff");
    same(draw(source.commit(merge, {}).files), "A topic.txt +1 -0\n", "a merge, against its first parent");
    same(draw(source.commitDiff(merge, "topic.txt", {})), "@.,1|\n+.,1|topic\n", "a merge's diff");
    check(source.commitDiff(merge, "a.txt", {}).lines.empty(), "a file the merge didn't change");
    check(source.commit("v1.0", {}).commit.id == root, "a tag's commit");

    const auto refs = source.refs({});
    same(refs.size(), 3, "refs");
    if (refs.size() == 3) {
        check(refs[0].name == "main" && refs[0].current && refs[0].id == merge, "main");
        check(refs[1].name == "topic" && !refs[1].current && refs[1].subject == "Topic work", "topic");
        check(refs[2].kind == RefKind::Tag && refs[2].id == root && refs[2].subject == "Root", "the tag");
    }

    repo.git({"checkout", "-q", "--detach", root});
    const auto info = source.info({});
    check(info.branch.empty() && info.head == root, "a detached HEAD");
    same(draw(source.log({}, {}).front().labels), "H:HEAD T:v1.0 ", "its labels");

    // A branch and a tag of one name: refs() gives names that log() takes.
    repo.git({"tag", "topic", root});
    for (const auto& ref : source.refs({}))
        check(source.log({.ref = ref.name, .search = {}, .path = {}}, {}).front().id == ref.id, "the ref " + ref.name);
}

void testUpstream() {
    Repo remote{"remote"};
    remote.commit("One");
    Folder clones{"clones"};
    check(runGit(clones.path, {"clone", "-q", remote.folder.path.string(), "copy"}).exitCode == 0, "a clone");
    git::GitProgram source{clones.path / "copy", testEnvironment};
    remote.commit("Two");
    runGit(clones.path / "copy", {"commit", "-q", "--allow-empty", "-m", "Mine"});
    runGit(clones.path / "copy", {"commit", "-q", "--allow-empty", "-m", "Mine too"});
    runGit(clones.path / "copy", {"fetch", "-q"});
    const auto info = source.info({});
    check(info.upstream == "origin/main" && info.ahead == 2 && info.behind == 1 && info.name == "copy",
          "ahead, behind");
    const auto refs = source.refs({});
    check(refs.size() == 2 && refs[0].upstream == "origin/main" && refs[0].ahead == 2 && refs[0].behind == 1,
          "a branch's upstream");
    check(refs.size() == 2 && refs[1].kind == RefKind::Remote && refs[1].name == "origin/main", "the remote's branch");
    check(!info.upstreamGone && !refs[0].upstreamGone, "which is there");
    runGit(clones.path / "copy", {"update-ref", "-d", "refs/remotes/origin/main"});
    const auto left = source.info({});
    check(left.upstream == "origin/main" && left.upstreamGone, "an upstream that is gone");
    const auto alone = source.refs({});
    check(alone.size() == 1 && alone[0].upstreamGone, "a branch's too");
}

/// A partial clone hasn't the files' texts that a commit's details would count lines in, and isn't to fetch them.
void testPartialClone() {
    Repo remote{"partial remote"};
    remote.git({"config", "uploadpack.allowFilter", "true"});
    remote.write("a.txt", lines(1, 50));
    remote.write("b.txt", "one\n");
    remote.commit("One");
    remote.git({"rm", "-q", "a.txt"});
    remote.write("moved.txt", lines(1, 50) + "and more\n");
    remote.write("b.txt", "one\ntwo\n");
    const std::string id = remote.commit("Two");
    Folder clones{"partial clones"};
    const std::string path = remote.folder.path.generic_string();
    const std::string url = "file://" + std::string{path.starts_with('/') ? "" : "/"} + path;
    const auto cloned = runGit(clones.path, {"clone", "-q", "--filter=blob:none", "--no-checkout", url, "copy"});
    check(cloned.exitCode == 0, "a partial clone: " + cloned.err);
    git::GitProgram source{clones.path / "copy", testEnvironment};
    const git::CommitDetails details = source.commit(id, {});
    same(draw(details.files), "D a.txt +0 -0\nM b.txt +0 -0\nA moved.txt +0 -0\n", "the files, without their lines");
    check(details.note.contains("this clone hasn't fetched"), "which is said: " + details.note);
    check(runGit(clones.path / "copy", {"cat-file", "-e", id + ":b.txt"}, {{"GIT_NO_LAZY_FETCH", "1"}}).exitCode != 0,
          "nor was anything fetched");
    same(remote.source().commit(id, {}).note, "", "where git has them, nothing is said");
}

/// A FIFO where a tracked file was, which a reader of it would wait at for ever.
void testFifo() {
#if !defined(_WIN32)
    const auto mkfifo = wrap::findProgram("mkfifo", testEnvironment);
    check(mkfifo.has_value(), "mkfifo");
    if (!mkfifo) return;
    Repo repo{"fifo"};
    repo.write("f", "one\n");
    repo.write("g", "one\n");
    repo.commit("One");
    repo.write("f", "two\n");
    repo.write("g", "two\n");
    repo.git({"add", "f", "g"});
    repo.write("f", "three\n");
    fs::remove(repo.folder.path / "f");
    (void)wrap::run({.file = *mkfifo, .arguments = {"f"}, .folder = repo.folder.path, .environment = testEnvironment},
                    {});
    check(fs::is_fifo(repo.folder.path / "f"), "a FIFO");
    check(errorOf([&] { (void)git::readFile(repo.folder.path / "f"); }).contains("isn't a file that can be read"),
          "isn't read");
    auto source = repo.source();
    const std::string said = errorOf([&] { source.stash({git::StashPart::Staged, {}, false, "Staged"}, {}); });
    check(said.contains("f: something else is in its place"), "the stash names it instead of reading it");
    same(status(repo), "MM f\nM  g", "and changes nothing");
    check(fs::is_fifo(repo.folder.path / "f"), "and stays");
#endif
}

/// The short names and upstreams the app gives the refs of the work tree `folder`, which have to be git's.
std::map<std::string, std::string> sameRefNames(const fs::path& folder,
                                                std::source_location where = std::source_location::current()) {
    std::map<std::string, std::string> wanted;
    const wrap::Output said =
        runGit(folder, {"-c", "core.warnAmbiguousRefs=true", "for-each-ref",
                        "--format=%(refname:short) %(upstream:short)", "refs/heads", "refs/remotes", "refs/tags"});
    for (const auto line : said.out | std::views::split('\n')) {
        const std::string_view text{line};
        if (!text.empty()) wanted[std::string{text.substr(0, text.find(' '))}] = text.substr(text.find(' ') + 1);
    }
    std::map<std::string, std::string> got;
    for (const git::Ref& ref : git::GitProgram{folder, testEnvironment}.refs({}))
        got[ref.name] = ref.upstream;
    std::string drawn;
    for (const auto& [name, upstream] : got)
        drawn += name + ">" + upstream + " ";
    for (const auto& [name, upstream] : wanted)
        drawn += "| " + name + ">" + upstream + " ";
    check(got == wanted, "the names git gives them: " + drawn, where);
    return got;
}

/// Refs whose short names other refs' names make ambiguous; the app's names for them.
std::map<std::string, std::string> ambiguousRefs(Repo& repo) {
    const std::string one = repo.commit("One");
    for (const char* ref : {"refs/heads/x", "refs/tags/x", "refs/heads/origin/y", "refs/remotes/origin/y",
                            "refs/remotes/origin/z", "refs/heads/stash", "refs/stash", "refs/heads/ORIG_HEAD",
                            "refs/heads/heads/w", "refs/heads/w", "refs/tags/w"})
        repo.git({"update-ref", ref, one});
    repo.git({"update-ref", "ORIG_HEAD", one});
    repo.git({"remote", "add", "origin", "nowhere"});
    repo.git({"config", "branch.x.remote", "origin"});
    repo.git({"config", "branch.x.merge", "refs/heads/y"});
    repo.git({"config", "branch.w.remote", "origin"});
    repo.git({"config", "branch.w.merge", "refs/heads/z"});
    return sameRefNames(repo.folder.path);
}

/// The short names of refs are git's, also of those that another ref's name would make ambiguous.
void testAmbiguousRefs() {
    Repo repo{"ambiguous"};
    auto got = ambiguousRefs(repo);
    check(got.contains("heads/x") && got.contains("tags/x") && got.contains("heads/origin/y") &&
              got.contains("remotes/origin/y") && got["heads/x"] == "remotes/origin/y" &&
              got["refs/heads/w"] == "origin/z" && got.contains("heads/stash") && got.contains("heads/ORIG_HEAD") &&
              got.contains("heads/heads/w") && got["main"].empty(),
          "(which are those)");

    // In a reftable repository the refs outside refs/ aren't files.
    if (git::parseVersion(runGit(repo.folder.path, {"version"}).out) >= std::pair{2, 46}) {
        Repo table{"ambiguous reftable"};
        fs::remove_all(table.folder.path / ".git");
        table.git({"init", "-q", "-b", "main", "--ref-format=reftable"});
        got = ambiguousRefs(table);
        check(got.contains("heads/ORIG_HEAD") && got.contains("heads/stash"), "(those of reftable are found)");
    }

    // A linked work tree has its own refs outside refs/ that are written in capitals, and shares the others.
    Repo shared{"ambiguous shared"};
    const std::string one = shared.commit("One");
    for (const char* branch : {"foo", "MINE_HEAD"})
        shared.git({"branch", branch});
    shared.write(".git/foo", one + "\n");
    shared.write(".git/MINE_HEAD", one + "\n");
    const Folder linked{"ambiguous linked"};
    const fs::path tree = linked.path / "tree";
    shared.git({"worktree", "add", "-q", "--detach", git::textOf(tree)});
    got = sameRefNames(tree);
    check(got.contains("heads/foo") && got.contains("MINE_HEAD"), "(which are those)");

#if defined(_WIN32) || defined(__APPLE__)
    // A branch and a tag whose names differ in their letters alone, where the file system doesn't tell them apart.
    Repo cases{"ambiguous by case"};
    const std::string first = cases.commit("One");
    cases.git({"branch", "Feature"});
    cases.git({"tag", "feature"});
    got = sameRefNames(cases.folder.path);
    check(got.contains("heads/Feature") && got.contains("tags/feature"), "(which are those)");
    auto source = cases.source();
    std::string name;
    for (const git::Ref& ref : source.refs({}))
        if (ref.kind == RefKind::Branch && ref.name != "main") name = ref.name;
    same(errorOf([&] { source.switchTo(RefKind::Branch, name, {}); }), "", "switching to it by that name");
    same(source.info({}).branch, "Feature", "(it is)");
    source.switchTo(RefKind::Branch, "main", {});
    same(errorOf([&] { source.deleteBranch(RefKind::Branch, name, first, [](const std::string&) {}, {}); }), "",
         "deleting it by that name");
    same(cases.git({"branch", "--list", "Feature"}), "", "(it is gone)");
#endif
}

void testChanges() {
    Repo repo{"changes"};
    auto source = repo.source();
    repo.write("moved.txt", lines(1, 30));
    repo.write("both.txt", lines(1, 3));
    repo.write("gone.txt", "bye\n");
    repo.write("crlf.txt", "one\r\ntwo\r\n");
    repo.write("image.bin", "a\0b"sv);
    repo.write("noeol.txt", "first");
    repo.write(".gitignore", "ignored\n");
    repo.commit("Files");

    repo.git({"mv", "moved.txt", "new name.txt"});
    repo.write("new name.txt", lines(1, 30) + "added\n");
    repo.git({"add", "new name.txt"});
    repo.write("both.txt", "staged\n" + lines(1, 3));
    repo.git({"add", "both.txt"});
    repo.write("both.txt", "staged\n" + lines(1, 3) + "\tnot staged\n");
    fs::remove(repo.folder.path / "gone.txt");
    repo.write("crlf.txt", "one\r\n2\r\n");
    repo.write("image.bin", "a\0c"sv);
    repo.write("noeol.txt", "second");
    repo.write("ignored", "x");
    repo.write("folder/été ünï.txt", "new\nfile");
    repo.write("folder/deep/b.bin", "\0\1"sv);
    repo.write("-dash", "dash\n");
    same(draw(source.status({})),
         "MM both.txt\n.M crlf.txt\n.D gone.txt\n.M image.bin\nR. new name.txt < moved.txt\n.M noeol.txt\n"
         ".? -dash\n.? folder/deep/b.bin\n.? folder/été ünï.txt\n",
         "the work tree");

    same(draw(source.workDiff("both.txt", true, {})), "@1,1|\n+.,1|staged\n 1,2|line 1\n 2,3|line 2\n 3,4|line 3\n",
         "what is staged");
    same(draw(source.workDiff("both.txt", false, {})),
         "@2,2|staged\n 2,2|line 1\n 3,3|line 2\n 4,4|line 3\n+.,5|\tnot staged\n", "what isn't");
    same(draw(source.workDiff("new name.txt", true, {})),
         "@28,28|line 27\n 28,28|line 28\n 29,29|line 29\n 30,30|line 30\n+.,31|added\n", "a staged rename");
    check(source.workDiff("new name.txt", false, {}).lines.empty(), "nothing more in it");
    same(draw(source.workDiff("gone.txt", false, {})), "@1,.|\n-1,.|bye\n", "a deleted file");
    same(draw(source.workDiff("crlf.txt", false, {})), "@1,1|\n 1,1|one\n-2,.|two\n+.,2|2\n", "CRLF lines");
    check(source.workDiff("image.bin", false, {}).binary, "a binary file");
    same(draw(source.workDiff("noeol.txt", false, {})),
         "@1,1|\n-1,.|first\n\\.,.|No newline at end of file\n+.,1|second\n\\.,.|No newline at end of file\n",
         "no newline at the end");
    same(draw(source.workDiff("folder/été ünï.txt", false, {})),
         "@.,1|\n+.,1|new\n+.,2|file\n\\.,.|No newline at end of file\n", "an untracked file");
    check(source.workDiff("folder/deep/b.bin", false, {}).binary, "an untracked binary file");
    same(draw(source.workDiff("-dash", false, {})), "@.,1|\n+.,1|dash\n", "a name like an option");
    same(draw(source.workDiff("folder/", false, {})), "\\.,.|folder/deep/b.bin\n\\.,.|folder/été ünï.txt\n",
         "an untracked folder's files");
    check(source.workDiff(".gitignore", false, {}).lines.empty(), "an unchanged file");

    repo.write("new name.txt", lines(1, 30) + "added\n");
    const std::string id = repo.commit("Rename and more");
    same(draw(source.commit(id, {}).files),
         "A -dash +1 -0\nM both.txt +2 -0\nM crlf.txt +1 -1\nA folder/deep/b.bin +0 -0 binary\n"
         "A folder/été ünï.txt +2 -0\nD gone.txt +0 -1\nM image.bin +0 -0 binary\nR new name.txt < moved.txt +1 -0\n"
         "M noeol.txt +1 -1\n",
         "the commit's files");
    same(draw(source.commitDiff(id, "new name.txt", {})),
         "@28,28|line 27\n 28,28|line 28\n 29,29|line 29\n 30,30|line 30\n+.,31|added\n", "the rename's diff");
    same(subjects(source.log({.ref = {}, .search = {}, .path = "-dash"}, {})), "Rename and more", "its commits");

    repo.write("many/x", "1");
    for (int i = 0; i < 1001; ++i)
        repo.write(std::format("many/{}", i), "");
    same(draw(source.status({})), ".? many/\n", "very many untracked files are shown by folder");
    const std::string signs = source.signs({}).files;
    same(draw(source.status({})), ".? many/\n", "and again, when they weren't listed each");
    same(source.signs({}).files, signs, "with the same signs");
    repo.write("more/x", "");
    same(draw(source.status({})), ".? many/\n.? more/\n", "another folder beside them");
    fs::remove_all(repo.folder.path / "many");
    same(draw(source.status({})), ".? more/x\n", "a few are listed each again");
    check(source.signs({}).files != signs, "which the signs tell");
}

void testConflict() {
    Repo repo{"conflict"};
    auto source = repo.source();
    repo.write("f", "base\n");
    repo.write("g", "base\n");
    repo.commit("Base");
    repo.git({"checkout", "-q", "-b", "other"});
    repo.write("f", "theirs\n");
    repo.write("g", "theirs\n");
    repo.commit("Theirs");
    repo.git({"checkout", "-q", "main"});
    repo.write("f", "ours\n");
    fs::remove(repo.folder.path / "g");
    repo.commit("Ours");
    check(runGit(repo.folder.path, {"merge", "-q", "other"}).exitCode != 0, "a conflict");
    same(draw(source.status({})), ".U f\n.U g\n", "files in conflict");
    same(draw(source.workDiff("f", false, {})),
         "@1,1|\n+.,1|<<<<<<< HEAD\n 1,2|ours\n+.,3|=======\n+.,4|theirs\n+.,5|>>>>>>> other\n", "against ours");
    const auto deleted = source.workDiff("g", false, {});
    check(deleted.lines.size() == 1 && deleted.lines[0].kind == LineKind::Note, "deleted on our side: a note");
    check(source.workDiff("f", true, {}).lines.empty(), "nothing staged");
}

void testSubmodule() {
    Repo inner{"inner"};
    inner.write("x", "1\n");
    const std::string one = inner.commit("Inner one");
    Repo repo{"outer"};
    auto source = repo.source();
    repo.git({"-c", "protocol.file.allow=always", "submodule", "--quiet", "add", inner.folder.path.generic_string(),
              "sub dir"});
    const std::string id = repo.commit("With a submodule");
    same(draw(source.commit(id, {}).files), "A .gitmodules +3 -0\nA sub dir +1 -0\n", "a submodule is added");
    const fs::path sub = repo.folder.path / "sub dir";
    runGit(sub, {"commit", "-q", "--allow-empty", "-m", "Inner two"});
    std::string two = runGit(sub, {"rev-parse", "HEAD"}).out;
    two.pop_back();
    same(draw(source.status({})), ".M sub dir\n", "a submodule at another commit");
    same(draw(source.workDiff("sub dir", false, {})),
         std::format("@1,1|\n-1,.|Subproject commit {}\n+.,1|Subproject commit {}\n", one, two), "its diff");
    runGit(repo.folder.path, {"init", "-q", "-b", "main", "nested"});
    runGit(repo.folder.path / "nested", {"commit", "-q", "--allow-empty", "-m", "x"});
    same(draw(source.status({})), ".M sub dir\n.? nested/\n", "a repository that is no submodule");
    same(draw(source.workDiff("nested/", false, {})), "\\.,.|Another git repository\n", "is only named");
}

/// A big untracked file isn't given to git: its first part is read here, and shown as git shows it.
void testBigUntracked() {
    Repo repo{"big untracked"};
    repo.commit("Empty");
    std::string text;
    for (int i = 0; i < 200; ++i)
        text += std::format("line {}\r\n", i);
    const std::string zero{"x\0y\n", 4};
    const std::map<std::string, std::string> files{
        {"text", text},          {"no end", text + "end"}, {"one", "only line"},
        {"binary", text + zero}, {"forced", zero + text},  {"not a diff", text},
        {"encoded", text},       {"driver", zero + text},  {"text set", text},
        {"eol", text},           {"auto", text},           {"lone cr", "a\rb\r\n" + text},
        {"as is", text},         {"filtered", text},       {"with id", "$Id: abc $\r\n" + text}};
    for (const auto& [name, content] : files)
        repo.write(name, content);
    repo.write(".gitattributes", "forced diff\nnot?a?diff -diff\nencoded working-tree-encoding=UTF-8\ndriver diff=x\n"
                                 "text?set text\neol eol=crlf\nauto text=auto\nlone?cr text=auto\nas?is -text\n"
                                 "filtered filter=up\nwith?id ident\n");
    // The user's config has a filter, which git runs on the file it shows, as Git LFS's.
    repo.write(".git/user config", "[core]\n\tautocrlf = false\n[filter \"up\"]\n\tclean = tr a-z A-Z\n");
    git::Git git{repo.folder.path, environmentWith((repo.folder.path / ".git/user config").string())};
    const auto patch = [&](const std::string& name, git::ReadLimits limits) {
        return git::workPatch(git, name, git::Section::Unstaged, {}, limits);
    };
    constexpr git::ReadLimits small{.patch = 1'000'000, .untracked = 10};
    // Of the patch's text: its lines, with their ends.
    const auto shown = [](const git::WorkPatch& work) {
        const std::size_t lines = std::min(work.text.find("\n@@"), work.text.find("\nBinary "));
        return lines == std::string::npos ? work.text : work.text.substr(lines);
    };
    const auto asGitShows = [&](std::string_view how) {
        for (const auto& [name, content] : files) {
            const git::WorkPatch here = patch(name, small), byGit = patch(name, {});
            same(draw(here.diff), draw(byGit.diff), std::format("as git shows {}, {}", name, how));
            check(shown(here) == shown(byGit), std::format("with its line ends: {}, {}", name, how));
            check(here.untracked && here.diff.binary == byGit.diff.binary && !here.diff.truncated,
                  std::format("binary or not: {}, {}", name, how));
        }
    };
    asGitShows("without core.autocrlf");
    check(patch("filtered", {}).text.contains("+LINE") && !patch("text set", {}).text.contains('\r') &&
              patch("lone cr", {}).text.contains('\r'),
          "(git shows some of them as their bytes aren't)");
    for (const char* value : {"true", "input"}) {
        repo.git({"config", "core.autocrlf", value});
        asGitShows(std::format("with core.autocrlf={}", value));
    }
    check(!patch("text", {}).text.contains('\r'), "(git shows a text's CRLF as LF then)");
    repo.git({"config", "--unset", "core.autocrlf"});
    check(patch("binary", small).diff.binary && !patch("forced", small).diff.binary &&
              patch("not a diff", small).diff.binary && !patch("text", small).diff.binary,
          "(some are binary)");
    const git::WorkPatch cut = patch("text", {.patch = 1000, .untracked = 10});
    const auto all = patch("text", {}).diff.lines;
    check(cut.diff.truncated && cut.diff.stamp.empty() && cut.diff.lines.size() > 10 &&
              cut.diff.lines.size() < all.size() &&
              std::ranges::equal(cut.diff.lines, all | std::views::take(cut.diff.lines.size())),
          "its first part");
    repo.git({"config", "core.bigFileThreshold", "100"});
    check(patch("text", small).diff.binary && patch("text", {}).diff.binary, "a file git takes for too big to diff");
    same(draw(patch("forced", small).diff), draw(patch("forced", {}).diff), "but not one that `diff` makes text");
    check(!patch("forced", small).diff.binary, "(which is shown)");
}

void testText() {
    Repo repo{"text"};
    auto source = repo.source();
    repo.write("latin", "caf\xE9\n");
    repo.git({"add", "latin"});
    // Not with `git commit`, which repairs it.
    const std::string person = " Test Person <test@example.org> 5 +0000\n";
    repo.write("raw", "tree " + repo.git({"write-tree"}) + "\nauthor" + person + "committer" + person +
                          "\nLatin caf\xE9\n\nBody \xFF\n");
    repo.git({"update-ref", "HEAD", repo.git({"hash-object", "-t", "commit", "-w", "raw"})});
    repo.write("message", "Latin caf\xE9\n");
    repo.git({"-c", "i18n.commitEncoding=ISO-8859-1", "commit", "-q", "--allow-empty", "-F", "message"});
    const auto log = source.log({}, {});
    same(subjects(log), "Latin café, Latin caf\xEF\xBF\xBD", "a subject in another encoding, and one that lies");
    same(source.commit(log.back().id, {}).body, "Body \xEF\xBF\xBD", "its body");
    same(draw(source.commitDiff(log.back().id, "latin", {})), "@.,1|\n+.,1|caf\xEF\xBF\xBD\n", "a file");

    repo.write("long", std::string(100'000, 'x') + "\nend\n");
    const auto diff = source.workDiff("long", false, {});
    check(diff.lines.size() == 3 && diff.lines[1].text.size() < 3'000 && !diff.truncated, "a long line is cut");
    repo.write("big", lines(1, 50'000));
    const auto big = source.workDiff("big", false, {});
    check(big.truncated && big.lines.size() == 20'000, "a long diff is cut");
    {
        std::string huge;
        for (int i = 0; i < 300'000; ++i)
            huge += std::format("{:08} {}\n", i, std::string(90, 'y'));
        repo.write("huge", huge);
    }
    check(source.workDiff("huge", false, {}).truncated, "a huge one isn't read to its end");
    repo.write("one", std::string(20'000'000, 'z'));
    const auto one = source.workDiff("one", false, {});
    check(one.truncated && one.lines.size() == 2 && one.lines[1].text.starts_with("zzz"), "one huge line");

#if !defined(_WIN32) // where names are bytes
    std::ofstream{repo.folder.path / "caf\xE9.txt"} << "name\n";
    std::ofstream{repo.folder.path / "two\nlines\t\"x\""} << "name\n";
    const std::string shown = "caf\\351.txt";
    const auto files = source.status({});
    check(std::ranges::contains(files, shown, &git::WorkFile::path), "a name that isn't UTF-8 is shown as it can be");
    same(draw(source.workDiff(shown, false, {})), "@.,1|\n+.,1|name\n", "and is still found");
    same(draw(source.workDiff("two\nlines\t\"x\"", false, {})), "@.,1|\n+.,1|name\n", "a name with a newline");
    const std::string id = repo.commit("Names");
    same(draw(source.commitDiff(id, shown, {})), "@.,1|\n+.,1|name\n", "in a commit");
    same(draw(source.commitDiff(id, "two\nlines\t\"x\"", {})), "@.,1|\n+.,1|name\n", "in a commit, with a newline");
    fs::permissions(repo.folder.path / "latin", fs::perms::owner_exec, fs::perm_options::add);
    same(draw(source.workDiff("latin", false, {})), "\\.,.|Mode 100755, was 100644\n", "a mode");
    fs::create_symlink(".", repo.folder.path / "here");
    same(draw(source.workDiff("here", false, {})), "\\.,.|A link to .\n", "a link to a folder");
#endif
}

void testErrors() {
    Folder folder{"none"};
    git::GitProgram none{folder.path, testEnvironment};
    check(errorOf([&] { (void)none.info({}); }).ends_with(" isn't in a git repository"), "no repository");
    check(runGit(folder.path, {"init", "-q", "-b", "main"}).exitCode == 0 && none.info({}).branch == "main",
          "one made meanwhile is found");
    git::GitProgram missing{folder.path / "x", testEnvironment};
    check(errorOf([&] { (void)missing.refs({}); }).starts_with("There is no folder "), "no folder");
    {
        Repo gone{"gone"};
        auto source = gone.source();
        check(source.info({}).branch == "main", "a repository");
        fs::rename(gone.folder.path, folder.path / "elsewhere");
        check(errorOf([&] { (void)source.info({}); }).starts_with("There is no folder "), "that goes away");
        fs::rename(folder.path / "elsewhere", gone.folder.path);
        check(source.info({}).branch == "main", "and comes back");
    }
    git::GitProgram noGit{folder.path, {{"PATH", ""}}};
    check(errorOf([&] { (void)noGit.info({}); }).contains("git isn't installed"), "no git");
    git::GitProgram inside{folder.path / ".git", testEnvironment};
    check(errorOf([&] { (void)inside.info({}); }).contains("no work tree"), "a folder without a work tree");

    Repo repo{"errors"};
    auto source = repo.source();
    repo.write("f", "1\n");
    repo.commit("One");
    // Names that look like options or patterns are only names.
    const std::string written = (repo.folder.path / "written").generic_string();
    for (const std::string& ref : {std::string{"--all"}, "--output=" + written, std::string{"nosuch"}}) {
        const std::string error = errorOf([&] { (void)source.log({.ref = ref, .search = {}, .path = {}}, {}); });
        check(error.starts_with("git: ") && !error.contains('\n'), "a ref that isn't one: " + error);
        check(!errorOf([&] { (void)source.commit(ref, {}); }).empty(), "a commit that isn't one");
        check(!errorOf([&] { (void)source.commitDiff(ref, "f", {}); }).empty(), "a commit that isn't one, its diff");
        check(source.workDiff(ref, true, {}).lines.empty(), "a file that isn't one");
    }
    check(!fs::exists(repo.folder.path / "written"), "no option got through");
    check(source.log({.ref = {}, .search = {}, .path = "*"}, {}).empty(), "a path is no pattern");
    check(source.log({.ref = {}, .search = {}, .path = ":/"}, {}).empty(), "nor has it magic");
    check(source.log({.ref = {}, .search = "--all", .path = {}}, {}).empty(), "a search is no option");
    check(!errorOf([&] { (void)source.workDiff("a\0b"s, false, {}); }).empty(), "a zero byte");

    std::stop_source stop;
    stop.request_stop();
    same(errorOf([&] { (void)source.info(stop.get_token()); }), "Stopped", "stopped before it starts");
}

void testOldGit() {
    Folder folder{"old git"};
    // This program stands in for it: see main().
    fs::copy_file(thisProgram, folder.path / (gitFile.extension() == ".exe" ? "git.exe" : "git"));
    for (const fs::directory_entry& file : fs::directory_iterator{thisProgram.parent_path()})
        if (file.path().extension() == ".dll") // a sanitizer's, without which it doesn't start
            fs::copy_file(file.path(), folder.path / file.path().filename());
    const auto with = [&](const std::string& version) {
        wrap::Environment environment = testEnvironment;
        // Windows has it as Path too.
        std::erase_if(environment,
                      [](const auto& variable) { return variable.first == "PATH" || variable.first == "Path"; });
        environment.emplace_back("PATH", git::textOf(folder.path));
        environment.emplace_back(versionVariable, version);
        git::GitProgram source{folder.path, environment};
        return errorOf([&] { (void)source.status({}); });
    };
    check(with("git version 2.30.2").starts_with("This needs git 2.31 or newer, and there is git version 2.30.2"),
          "an old git");
    check(with("git version 1.9.5.msysgit.1").starts_with("This needs git 2.31 or newer"), "a very old one");
    check(!with("git version 2.31.0").contains("This needs"), "the oldest that will do");
}

/// With `core.worktree` the files are where git finds another repository, or none.
void testFilesElsewhere() {
    Repo here{"elsewhere"}, other{"another"};
    here.write("a", "1\n");
    here.commit("Here");
    other.write("b", "1\n");
    other.commit("Another");
    Folder plain{"plain"};
    for (const fs::path& files : {other.folder.path, plain.path}) {
        here.git({"config", "core.worktree", git::textOf(files)});
        auto source = here.source();
        same(subjects(source.log({}, {})), "Here", "its own commits");
        std::ofstream{files / "a"} << "2\n";
        check(std::ranges::contains(source.status({}), "a", &git::WorkFile::path), "its files are there");
        same(source.workDiff("a", false, {}).lines.size(), 3, "a diff");
        source.stage({"a"}, {});
        source.makeCommit("Here again", {});
        same(subjects(source.log({}, {})), "Here again, Here", "a commit");
        same(other.git({"log", "--format=%s"}), "Another", "not in the other one");
        here.git({"reset", "-q", "--hard", "HEAD~1"});
    }
#if !defined(_WIN32)
    Folder odd{"new\nline"};
    runGit(odd.path, {"init", "-q", "-b", "main"});
    std::ofstream{odd.path / "a"} << "1\n";
    git::GitProgram source{odd.path, testEnvironment};
    source.stageAll({});
    check(!source.makeCommit("One", {}).empty() && !source.info({}).merging, "a folder with a newline in its name");
#endif
}

/// A repository whose config names programs to run, and a user's config that changes what git prints.
void testHostile() {
    Repo repo{"hostile"};
    repo.write("f", "one\n");
    repo.write("g", "one\n");
    repo.commit("One");
    repo.write(".git/ran.sh", "#!/bin/sh\ntouch .git/ran\ncat\n");
    std::error_code ec;
    fs::permissions(repo.folder.path / ".git/ran.sh", fs::perms::owner_exec, fs::perm_options::add, ec);
    const std::string evil = "sh .git/ran.sh";
    repo.write(".git/info/attributes", "* filter=evil diff=evil\n");
    for (const auto& [key, value] : std::map<std::string, std::string>{{"filter.evil.clean", evil},
                                                                       {"filter.evil.required", "true"},
                                                                       {"core.fsmonitor", ".git/ran.sh"},
                                                                       {"core.pager", evil},
                                                                       {"diff.external", evil},
                                                                       {"diff.evil.command", evil},
                                                                       {"diff.evil.textconv", evil},
                                                                       {"log.showSignature", "true"},
                                                                       {"gpg.program", ".git/ran.sh"},
                                                                       {"color.ui", "always"},
                                                                       {"color.diff", "always"},
                                                                       {"core.abbrev", "40"},
                                                                       {"diff.noprefix", "true"},
                                                                       {"diff.context", "0"},
                                                                       {"diff.renames", "false"},
                                                                       {"log.follow", "true"},
                                                                       {"format.pretty", "raw"},
                                                                       {"status.showUntrackedFiles", "no"},
                                                                       {"status.showStash", "true"}})
        repo.git({"config", key, value});
    repo.write("f", "one\ntwo\n");
    repo.write("new", "new\n");
    fs::last_write_time(repo.folder.path / "g", fs::file_time_type::clock::now()); // git looks into it again
    const fs::path ran = repo.folder.path / ".git/ran";
    fs::remove(ran, ec);
    const auto before = snapshot(repo.folder.path);

    auto source = repo.source();
    check(source.info({}).branch == "main", "info");
    const auto log = source.log({}, {});
    check(log.size() == 1 && log[0].shortId.size() < 40, "the log");
    check(source.log({.ref = {}, .search = "ONE", .path = {}}, {}).size() == 1, "a search");
    same(draw(source.commit("HEAD", {}).files), "A f +1 -0\nA g +1 -0\n", "a commit");
    same(draw(source.commitDiff("HEAD", "f", {})), "@.,1|\n+.,1|one\n", "its diff");
    same(draw(source.status({})), ".M f\n.? new\n", "the work tree");
    same(draw(source.workDiff("f", false, {})), "@1,1|\n 1,1|one\n+.,2|two\n", "a change");
    check(source.workDiff("g", false, {}).lines.empty() && source.workDiff("f", true, {}).lines.empty(), "no change");
    same(draw(source.workDiff("new", false, {})), "@.,1|\n+.,1|new\n", "an untracked file");
    check(source.refs({}).size() == 1, "refs");

    check(snapshot(repo.folder.path) == before, "nothing was written");

    // A program its config names later doesn't run either.
    repo.git({"config", "filter.late.clean", evil});
    repo.write(".git/info/attributes", "* filter=late\n");
    const auto later = snapshot(repo.folder.path);
    same(draw(source.status({})), ".M f\n.? new\n", "the work tree, later");
    same(draw(source.workDiff("f", false, {})), "@1,1|\n 1,1|one\n+.,2|two\n", "a change, later");
    check(snapshot(repo.folder.path) == later, "still nothing was written");

    // Having git take note of the files it only thought changed writes its index, and runs nothing either.
    const auto index = [&] { return read(repo, ".git/index"); };
    // Another time than git knows, whatever the clock's steps are.
    fs::last_write_time(repo.folder.path / "g", fs::file_time_type::clock::now() - std::chrono::hours{1});
    const std::string stale = index();
    same(draw(source.status({})), ".M f\n.? new\n", "(a status leaves the index as it is)");
    check(index() == stale, "(it does)");
    check(git::Git{repo.folder.path, testEnvironment}.refreshIndex(), "(it is done)");
    check(index() != stale, "the index is written when that is asked for");
    same(draw(source.status({})), ".M f\n.? new\n", "and says the same");

    check(!fs::exists(ran), "no program of the repository's config ran");

    runGit(repo.folder.path, {"diff"});
    check(fs::exists(ran), "(git itself would have run one)");
}

/// What the repository's config says is kept, but never once it may name a filter that wasn't there.
void testKeptConfig() {
    Repo repo{"kept config"};
    repo.write("f", "one\n");
    repo.commit("One");
    repo.write(".git/ran.sh", "#!/bin/sh\ntouch .git/ran\ncat\n");
    repo.write(".git/info/attributes", "* filter=late\n");
    const fs::path config = repo.folder.path / ".git/config", ran = repo.folder.path / ".git/ran";
    const auto age = [&] { fs::last_write_time(config, fs::file_time_type::clock::now() - std::chrono::hours{1}); };
    // git looks into the file again, and would run a filter on it.
    const auto touch = [&] { fs::last_write_time(repo.folder.path / "f", fs::file_time_type::clock::now()); };
    const std::string text = read(repo, ".git/config"), filter = "[filter \"late\"]\n\tclean = sh .git/ran.sh\n";
    repo.write(".git/config", text + "#" + std::string(filter.size() - 2, '-') + "\n");
    age();
    const auto aged = fs::last_write_time(config);
    auto source = repo.source();
    touch();
    same(draw(source.status({})), "", "nothing changed");
    repo.write(".git/config", text + filter); // as long as before
    fs::last_write_time(config, aged);        // and of the same time, as an archive's files may be
    touch();
    same(draw(source.status({})), "", "nothing changed, with a filter");
    check(!fs::exists(ran), "a filter the repository's config names later isn't run");

    // A config file that brings in another one.
    repo.write(".git/config", text);
    repo.git({"config", "include.path", "../more"});
    age();
    touch();
    same(draw(source.status({})), "", "nothing changed, with an include");
    repo.write("more", filter);
    touch();
    same(draw(source.status({})), ".? more\n", "nothing changed in f, with a filter in the other file");
    check(!fs::exists(ran), "a filter that file names isn't run either");
    runGit(repo.folder.path, {"diff"});
    check(fs::exists(ran), "(git itself would have run it)");

    // The work tree's `.git` file rewritten to name another git folder, with as many bytes and its old time.
    Repo moved{"kept config moved"};
    moved.write("f", "one\n");
    moved.commit("One");
    const Folder gits{"kept config gits"};
    const fs::path one = gits.path / "one", two = gits.path / "two", link = moved.folder.path / ".git";
    fs::rename(link, one);
    fs::copy(one, two, fs::copy_options::recursive);
    const auto name = [](const fs::path& path) {
        const std::u8string text = path.generic_u8string();
        return std::string{text.begin(), text.end()};
    };
    std::ofstream{two / "ran.sh", std::ios::binary} << "#!/bin/sh\ntouch \"$(dirname \"$0\")/ran\"\ncat\n";
    std::ofstream{two / "config", std::ios::binary | std::ios::app}
        << std::format("[filter \"late\"]\n\tclean = sh \\\"{}\\\"\n", name(two / "ran.sh"));
    std::ofstream{two / "info/attributes", std::ios::binary} << "* filter=late\n";
    for (const fs::path& folder : {one, two})
        fs::last_write_time(folder / "config", fs::file_time_type::clock::now() - std::chrono::hours{1});
    const auto point = [&](const fs::path& to) { std::ofstream{link, std::ios::binary} << "gitdir: " << name(to); };
    point(one);
    const auto pointed = fs::last_write_time(link);
    auto elsewhere = moved.source();
    fs::last_write_time(moved.folder.path / "f", fs::file_time_type::clock::now());
    same(draw(elsewhere.status({})), "", "nothing changed in a work tree with a .git file");
    point(two);
    fs::last_write_time(link, pointed);
    fs::last_write_time(moved.folder.path / "f", fs::file_time_type::clock::now() + std::chrono::seconds{2});
    same(draw(elsewhere.status({})), "", "nothing changed, with the other git folder");
    check(!fs::exists(two / "ran"), "a filter of the git folder the .git file names now isn't run");
    runGit(moved.folder.path, {"diff"});
    check(fs::exists(two / "ran"), "(git itself would have run it)");
}

/// Git for Windows' cmd\git.exe only starts the real git: that one is run, as the wrapper would run it.
void testRealGit() {
    const Folder root{"git for windows"};
    for (const char* file : {"cmd/git.exe", "mingw64/bin/git.exe", "usr/bin/sh.exe", "shims/git.exe"}) {
        fs::create_directories((root.path / file).parent_path());
        std::ofstream{root.path / file};
    }
    const wrap::Environment some{{"Path", "C:\\Windows"},
                                 {"HOMEDRIVE", "Q:"},
                                 {"HOMEPATH", "\\nowhere"},
                                 {"USERPROFILE", "C:\\Users\\me"},
                                 {"MSYSTEM", "MSYS"}};
    const auto real = git::realGit(root.path / "cmd/git.exe", some);
    check(real && real->program == root.path / "mingw64/bin/git.exe", "the real one");
    if (real) {
        std::map<std::string, std::string> set{real->variables.begin(), real->variables.end()};
        for (auto& [name, value] : set)
            std::ranges::replace(value, '\\', '/');
        same(set["MSYSTEM"], "MINGW64", "MSYSTEM");
        same(set["PLINK_PROTOCOL"], "ssh", "PLINK_PROTOCOL");
        same(set["HOME"], "C:/Users/me", "HOME, without the one of HOMEDRIVE and HOMEPATH");
#if defined(_WIN32) // elsewhere C:\Users\me is no whole path
        const std::string bin = git::textOf(root.path / "mingw64/bin"), usr = git::textOf(root.path / "usr/bin");
        same(set["PATH"], std::format("{};{};C:/Users/me/bin;C:/Windows", bin, usr), "PATH");
#endif
    }
    if (const auto bare = git::realGit(root.path / "cmd/git.exe", {{"PATH", "C:\\Windows"}}); bare) {
        const auto path = std::ranges::find(bare->variables, "PATH", &std::pair<std::string, std::string>::first);
        const std::string value = path != bare->variables.end() ? path->second : "";
        check(value.ends_with(";C:\\Windows") && !value.contains(";bin;"),
              "without a HOME no folder of it is in PATH: " + value);
    }
    check(!git::realGit(root.path / "shims/git.exe", some), "another git.exe is run itself");
    fs::remove_all(root.path / "usr");
    check(!git::realGit(root.path / "cmd/git.exe", some), "as is one that isn't of Git for Windows");

    // The one in PATH gives what its wrapper does to what it starts.
    Repo repo{"real git"};
    const auto variables = [](std::string_view env) {
        std::string out;
        for (const auto line : env | std::views::split('\n'))
            for (const char* name : {"PATH=", "MSYSTEM=", "HOME=", "PLINK_PROTOCOL="})
                if (std::string_view{line}.starts_with(name)) (out += std::string_view{line}) += '\n';
        return out;
    };
    const git::Arguments env{"-c", "alias.e=!env", "e"};
    const std::string wrapped = variables(runGit(repo.folder.path, env).out);
    check(!wrapped.empty(), "(git says them)");
    same(variables(git::Git{repo.folder.path, testEnvironment}.readText(env)), wrapped, "the same environment");
}

/// The index is refreshed after a slow status, and again only when a status is slower than with a fresh one.
void testFreshness() {
    using namespace std::chrono_literals;
    git::Freshness fresh;
    const auto at = git::Freshness::Clock::time_point{} + 1h;
    check(!fresh.isDue(100ms, at), "not after a fast status");
    check(fresh.isDue(400ms, at), "after a slow one");
    fresh.done();
    check(!fresh.isDue(400ms, at + 1s), "(the next one tells how long one takes with a fresh index)");
    bool again = false;
    for (int i = 1; i <= 12; ++i)
        again |= fresh.isDue(500ms, at + i * 10min);
    check(!again, "a big repository's fresh index isn't refreshed again and again");
    check(fresh.isDue(3s, at + 2h + 1min), "but once all its files look changed to git, after a build");
    check(!fresh.isDue(3s, at + 2h + 2min), "not again so soon");
    fresh.undone();
    check(fresh.isDue(3s, at + 2h + 3min), "unless it wasn't done");
    fresh.done();
    check(!fresh.isDue(3s, at + 2h + 4min), "(it didn't help: they have changed)");
    check(!fresh.isDue(3s, at + 3h), "so it isn't done again");

    // A refresh that failed: the status after it isn't one with a fresh index, and the next slow one tries again.
    git::Freshness failed;
    check(failed.isDue(3s, at), "(a slow status)");
    failed.undone();
    check(failed.isDue(3s, at + 1s), "a refresh that failed is tried again");
    failed.done();
    check(!failed.isDue(400ms, at + 2s), "(the status after one that was done is measured)");
    check(failed.isDue(3s, at + 1h), "and a slower one later refreshes again");

    // git fails to refresh while another git holds the index's lock.
    Repo repo{"locked index"};
    repo.write("f", "one\n");
    repo.commit("One");
    fs::last_write_time(repo.folder.path / "f", fs::file_time_type::clock::now() - std::chrono::hours{1});
    git::Git git{repo.folder.path, testEnvironment};
    std::ofstream{repo.folder.path / ".git/index.lock"};
    check(!git.refreshIndex(), "a refresh fails while the index is locked");
    fs::remove(repo.folder.path / ".git/index.lock");
    check(git.refreshIndex(), "and is done once it isn't");
}

/// git's own file system monitor is used where the user has it, and only when it runs: a status would start it.
void testMonitor() {
#if defined(_WIN32) || defined(__APPLE__)
    Repo repo{"monitor"};
    repo.write("f", "one\n");
    repo.commit("One");
    repo.git({"config", "core.fsmonitor", "true"});
    const auto runs = [&] { return runGit(repo.folder.path, {"fsmonitor--daemon", "status"}).exitCode == 0; };
    repo.write("f", "two\n");
    same(draw(repo.source().status({})), ".M f\n", "a change");
    check(!runs(), "no monitor was started");
    const bool started = runGit(repo.folder.path, {"fsmonitor--daemon", "start"}).exitCode == 0;
    check(started, "(a monitor starts)");
    if (!started) return;
    struct Stop {
        const Repo& repo;
        ~Stop() { runGit(repo.folder.path, {"fsmonitor--daemon", "stop"}); }
    } stop{repo};
    check(runs(), "(one runs)");
    auto source = repo.source();
    same(draw(source.status({})), ".M f\n", "with the monitor");
    repo.write("g", "new\n");
    repo.write("f", "one\n");
    same(draw(source.status({})), ".? g\n", "it tells what changed");
    // The user stops it: the next status is without it, and doesn't start it again.
    check(runGit(repo.folder.path, {"fsmonitor--daemon", "stop"}).exitCode == 0 && !runs(), "(it is stopped)");
    repo.write("f", "three\n");
    same(draw(source.status({})), ".M f\n.? g\n", "a status once it is stopped");
    check(!runs(), "doesn't start it again");
#endif
}

/// A folder that holds repositories, one that is in a repository itself, and what a repository shares with its
/// worktrees.
void testFolderOfRepositories() {
    const Folder folder{"many"};
    const auto names = [](const fs::path& in) {
        std::string out;
        for (const fs::path& found : git::repositoriesIn(in)) out += found.filename().string() + ",";
        return out;
    };
    same(names(folder.path), "", "an empty folder has none");
    fs::create_directories(folder.path / "Beta/.git");
    fs::create_directories(folder.path / "Beta/src");
    fs::create_directories(folder.path / "zeta/.git");
    fs::create_directories(folder.path / "plain/deeper/.git"); // not right in the folder
    fs::create_directories(folder.path / "alpha");
    std::ofstream{folder.path / "alpha/.git"} << "gitdir: elsewhere\n"; // a worktree's, or a submodule's
    std::ofstream{folder.path / "notes.git"} << "a file\n";
    same(names(folder.path), "alpha,Beta,zeta,", "the folders with a .git, by name whatever the case");
    same(names(folder.path / ""), "alpha,Beta,zeta,", "the same with a / at the folder's end");
    same(names(folder.path / "Beta"), "", "a repository is shown alone");
    same(names(folder.path / "Beta/src"), "", "a folder in one without any is shown as that one");
    fs::create_directories(folder.path / "Beta/src/inner/.git");
    same(names(folder.path / "Beta/src"), "inner,",
         "but one with some has them, as a home folder that is a repository");
    same(names(folder.path / "plain"), "deeper,", "each folder has those right in it");
    same(names(folder.path / "nowhere"), "", "a folder that isn't there has none");

    Repo repo{"shared"}, other{"other"};
    repo.commit("One");
    const Folder linked{"linked"};
    repo.git({"worktree", "add", "-q", (linked.path / "wt").generic_string()});
    const fs::path common = git::commonFolderOf(repo.folder.path);
    check(fs::exists(common / "HEAD") && fs::exists(common / "worktrees"), "the repository's own: " + common.string());
    check(git::commonFolderOf(linked.path / "wt") == common, "a worktree shares it");
    check(git::commonFolderOf(other.folder.path) != common, "another repository doesn't");

    // In a repository, as a home folder with its dotfiles: one of the folder's whose .git is broken is none, and not
    // the repository around it.
    Repo outer{"outer"};
    outer.commit("Outer");
    fs::create_directories(outer.folder.path / "code/broken/.git");
    fs::create_directories(outer.folder.path / "code/fine");
    check(runGit(outer.folder.path / "code/fine", {"init", "-q", "-b", "main"}).exitCode == 0, "(a repository in it)");
    same(names(outer.folder.path / "code"), "broken,fine,", "both are listed");
    const auto listed = [&](std::string_view name) {
        const fs::path folder = outer.folder.path / "code" / name;
        return git::GitProgram{folder, git::listedEnvironment(folder, testEnvironment)};
    };
    same(git::GitProgram{outer.folder.path / "code/broken", testEnvironment}.info({}).name,
         outer.folder.path.filename().string(), "(alone, git takes the one around it for its repository)");
    check(errorOf([&] { (void)listed("broken").info({}); }).contains("isn't in a git repository"),
          "listed, it is no repository");
    same(listed("fine").info({}).name, "fine", "one that is fine is itself");
    git::GitProgram worktree{linked.path / "wt", git::listedEnvironment(linked.path / "wt", testEnvironment)};
    same(worktree.info({}).branch, "wt", "a linked worktree is found through its .git file");
    // The user's own ceilings stay.
    wrap::Environment own = testEnvironment;
    own.emplace_back("GIT_CEILING_DIRECTORIES", (outer.folder.path / "elsewhere").generic_string());
    const wrap::Environment both = git::listedEnvironment(outer.folder.path / "code/broken", own);
    const auto ceilings = [](const auto& variable) { return variable.first == "GIT_CEILING_DIRECTORIES"; };
    same(std::ranges::count_if(both, ceilings), std::ranges::count_if(own, ceilings), "one variable");
    check(both.back().second.ends_with("/elsewhere"), "with the user's folders in it");

    // A remote that is added shows in the signs, which are the same while nothing changes.
    auto source = repo.source();
    const git::Signs before = source.signs({});
    same(source.signs({}).history, before.history, "the same");
    repo.git({"remote", "add", "origin", "https://example.com/shared.git"});
    check(source.signs({}).history != before.history, "a remote was added");
}

/// What git is in the middle of besides a merge and a rebase.
void testUnderWay() {
    Repo repo{"under way"};
    auto source = repo.source();
    const auto underWay = [&] { return source.info({}).underWay; };
    repo.write("f", "base\n");
    repo.commit("Base");
    repo.git({"switch", "-q", "-c", "topic"});
    repo.write("f", "theirs\n");
    const std::string theirs = repo.commit("Theirs");
    repo.write("g", "more\n");
    const std::string more = repo.commit("More");
    repo.git({"switch", "-q", "main"});
    repo.write("f", "ours\n");
    repo.commit("Ours");
    same(underWay(), "", "nothing");

    check(runGit(repo.folder.path, {"cherry-pick", theirs}).exitCode != 0, "a cherry-pick stops");
    same(underWay(), "cherry-pick", "a cherry-pick");
    check(!source.info({}).merging && !source.info({}).rebasing, "which is no merge and no rebase");
    check(errorOf([&] { source.stash({git::StashPart::Everything, {}, false, ""}, {}); }).contains("cherry-pick"),
          "nothing is stashed meanwhile");
    repo.git({"cherry-pick", "--abort"});
    same(underWay(), "", "aborted");

    // Of two commits, between them: the first one is committed, the second one waits.
    check(runGit(repo.folder.path, {"cherry-pick", theirs, more}).exitCode != 0, "a cherry-pick of two stops");
    repo.write("f", "both\n");
    repo.git({"add", "f"});
    repo.git({"commit", "-q", "--no-edit"});
    same(underWay(), "cherry-pick", "the second one still waits");
    repo.git({"cherry-pick", "--continue"});
    same(underWay(), "", "done");

    check(runGit(repo.folder.path, {"revert", "--no-edit", "HEAD~2"}).exitCode != 0, "a revert stops");
    same(underWay(), "revert", "a revert");
    repo.git({"revert", "--abort"});

    repo.git({"bisect", "start"});
    same(underWay(), "bisect", "a bisect");
    repo.git({"bisect", "reset"});

    repo.git({"format-patch", "-q", "-1", theirs, "-o", ".git/patches"});
    repo.git({"reset", "-q", "--hard", "HEAD~2"});
    const std::string patch = (repo.folder.path / ".git/patches/0001-Theirs.patch").generic_string();
    check(runGit(repo.folder.path, {"am", "-3", patch}).exitCode != 0, "git am stops");
    same(underWay(), "am", "git am");
    check(!source.info({}).rebasing, "which is no rebase");
    check(errorOf([&] { source.stash({git::StashPart::Everything, {}, false, ""}, {}); }).contains("git am"),
          "nothing is stashed meanwhile");
    repo.git({"am", "--abort"});
    same(underWay(), "", "aborted");
}

void testProcess() {
    Folder folder{"process"};
    const auto git = [&](std::vector<std::string> arguments) { return runGit(folder.path, std::move(arguments)); };
    for (const std::string argument :
         {"", "a b", "\"", "\\", "a\\", "a b\\", "a\\\"b\\\\", "\\\\server\\x y\\", "%PATH%", "*", "$HOME `x` 'y'",
          "two\nlines\ttab", "ünï 日本 😀", "^&|<>()!", "/c/x"}) {
        git({"config", "--file", "c", "a.b", argument});
        same(git({"config", "-z", "--file", "c", "--get", "a.b"}).out, argument + '\0', "an argument");
    }
    check(git({"nosuchcommand"}).exitCode == 1 && !git({"nosuchcommand"}).err.empty(), "an exit code and error output");
    const auto both = git({"-c", "alias.both=!head -c 3000000 /dev/zero >&2; head -c 3000000 /dev/zero; cat", "both"});
    check(both.out.size() == 3'000'000 && both.err.size() == 65'536, "much on both outputs, and no input");

    // Killed with the programs it started, at once.
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    wrap::Program slow{.file = gitFile,
                       .arguments = {"-c", "alias.slow=!echo started; sleep 60; touch finished", "slow"},
                       .folder = folder.path,
                       .environment = testEnvironment};
    std::stop_source stop;
    slow.read = [&](std::string_view) {
        stop.request_stop();
        return true;
    };
    check(wrap::run(slow, stop.get_token()).stopped, "stopped");
    wrap::Program enough = slow;
    enough.read = [](std::string_view) { return false; };
    check(wrap::run(enough, {}).enough, "enough was read");
    enough.read = [](std::string_view) -> bool { throw std::runtime_error{"from read"}; };
    same(errorOf([&] { (void)wrap::run(enough, {}); }), "from read", "an exception goes through");
    check(Clock::now() - start < std::chrono::seconds{30}, "none was waited for");
#if defined(_WIN32)
    // One that crashed has a code as 0xC0000005, which is a failure for all who ask.
    wrap::Program crashes{.file = fs::path{"C:/Windows/System32/WindowsPowerShell/v1.0/powershell.exe"},
                          .arguments = {"-NoProfile", "-Command", "[Environment]::Exit(-1073741819)"},
                          .folder = folder.path,
                          .environment = testEnvironment};
    same(wrap::run(crashes, {}).exitCode, wrap::crashedCode, "a crash is a failure");
    same(wrap::runToEnd(crashes, {}, wrap::Errors::Apart).exitCode, wrap::crashedCode, "run to its end too");
#endif
#if !defined(_WIN32)
    // It is asked to end first, so that it can remove what it has begun, and killed only when it doesn't listen.
    const auto stopped = [&](const std::string& script) {
        std::stop_source asks;
        wrap::Program program{
            .file = "/bin/sh", .arguments = {"-c", script}, .folder = folder.path, .environment = testEnvironment};
        program.read = [&](std::string_view) {
            asks.request_stop();
            return true;
        };
        return wrap::run(program, asks.get_token()).stopped;
    };
    check(stopped("trap 'touch cleaned; trap - TERM; kill -TERM $$' TERM; echo started; sleep 60 & wait"),
          "stopped when it is asked to end");
    check(fs::exists(folder.path / "cleaned"), "after it has cleaned up");
    const auto asked = Clock::now();
    check(stopped("trap '' TERM; echo started; sleep 60"), "killed when it doesn't listen");
    check(Clock::now() - asked < std::chrono::seconds{10}, "soon");
#endif
    check(errorOf([&] {
              (void)wrap::run({.file = folder.path / "none.exe", .arguments = {}, .folder = {}, .environment = {}}, {});
          }).contains("none.exe"),
          "a program that isn't there");

    // Git in the current folder isn't the one in PATH.
    check(!wrap::findProgram("git", {{"PATH", "."}}) && !wrap::findProgram("git", {}), "only absolute folders of PATH");
}

/// A program that leaves another one running, which has its outputs open still: a hook may do that.
void testLeftRunning() {
    Folder folder{"left running"};
    using namespace std::chrono_literals;
    const auto program = [&](const std::string& script) {
        return wrap::Program{.file = gitFile,
                             .arguments = {"-c", "alias.run=!" + script, "run"},
                             .folder = folder.path,
                             .environment = testEnvironment};
    };
    const auto isThere = [&](std::string_view name) { return fs::exists(folder.path / name); };
    // It goes on until the test lets it, or for a minute.
    const auto output =
        wrap::run(program("(for i in $(seq 600); do [ -e go ] && break; sleep 0.1; done; touch stays) & "
                          "head -c 3000000 /dev/zero; echo end >&2"),
                  {});
    check(!isThere("stays"), "isn't waited for");
    check(output.out.size() == 3'000'000 && output.err == "end\n" && output.exitCode == 0, "nothing is lost");

    // It had ended by itself before it was to be stopped, and the one left goes then.
    std::stop_source late;
    wrap::Program done = program("(sleep 4; touch gone) & echo done");
    done.read = [&](std::string_view) {
        std::this_thread::sleep_for(1500ms);
        late.request_stop();
        return true;
    };
    const auto ended = wrap::run(done, late.get_token());
    check(ended.exitCode == 0 && !ended.stopped, "what is done isn't called stopped");

    std::stop_source stop;
    wrap::Program works = program("(sleep 4; touch gone) & echo works; sleep 60");
    works.read = [&](std::string_view) {
        stop.request_stop();
        return true;
    };
    check(wrap::run(works, stop.get_token()).stopped, "stopped");
    std::this_thread::sleep_for(5s);
    check(!isThere("gone"), "a stop ends all it started");
    std::ofstream{folder.path / "go"};
    waitFor(folder.path / "stays"); // else it goes on
}

/// Work trees that are laid out in another way, and the longer ids.
void testOtherKinds() {
    Repo repo{"kinds"};
    repo.write("a", "1\n");
    repo.commit("First");
    const Folder place{"linked"};
    repo.git({"worktree", "add", "-q", "-b", "other", (place.path / "tree").string()});
    git::GitProgram linked{place.path / "tree", testEnvironment};
    same(linked.info({}).branch, "other", "a linked work tree");
    std::ofstream{place.path / "tree/a", std::ios::binary} << "2\n";
    linked.stage({"a"}, {});
    linked.makeCommit("Second", {});
    same(subjects(linked.log({}, {})), "Second, First", "a commit in it");
    same(subjects(repo.source().log({}, {})), "First", "and not in the main one");

    const Folder folder{"sha256"};
    check(runGit(folder.path, {"init", "-q", "-b", "main", "--object-format=sha256"}).exitCode == 0, "SHA-256");
    git::GitProgram source{folder.path, testEnvironment};
    const auto write = [&](std::string_view text) { std::ofstream{folder.path / "a", std::ios::binary} << text; };
    write("1\n2\n");
    source.stageAll({});
    source.makeCommit("First", {});
    same(source.log({}, {}).at(0).id.size(), 64uz, "its ids");
    write("one\n2\n");
    source.stageLines("a", source.workDiff("a", false, {}).stamp, {2, 3}, {});
    same(draw(source.status({})), "M. a\n", "lines staged");
    source.stash({}, {});
    same(draw(source.status({})), "", "a stash");
    git::LogQuery all;
    all.stashes = true;
    const auto stashes = source.log(all, {});
    check(stashes.size() == 1 && source.unstash(stashes.at(0).id, false, {}).conflicts.empty(), "and back");
    same(draw(source.status({})), "M. a\n", "staged still");
    source.revert(source.revertPlan({"a"}, true, {}), {});
    same(draw(source.status({})), "", "reverted");
}

void testTogether() {
    Repo repo{"together"};
    for (int i = 0; i < 5; ++i) {
        repo.write("f", lines(1, i + 1));
        repo.commit(std::format("Commit {}", i));
    }
    auto source = repo.source(); // asked first by all of them at once
    std::atomic<int> right = 0;
    {
        std::vector<std::jthread> threads;
        for (int i = 0; i < 12; ++i)
            threads.emplace_back([&, i] {
                try {
                    const bool ok = i % 3 == 0   ? source.log({}, {}).size() == 5
                                    : i % 3 == 1 ? source.info({}).branch == "main"
                                                 : source.commitDiff("HEAD", "f", {}).lines.size() == 5;
                    if (ok) ++right;
                } catch (const std::exception&) {}
            });
    }
    same(right.load(), 12, "calls at once");
}

} // namespace

int main(int, char** arguments) {
    for (const auto& [name, value] : wrap::environment())
        if (name == versionVariable) { // testOldGit() runs this as git
            std::cout << value << '\n';
            return 0;
        }
    thisProgram = fs::absolute(arguments[0]);
    testParseLog();
    testParseCommit();
    testParseStatus();
    testParseRefs();
    testParseDiff();
    testParseOther();
    testPathTexts();
    testSearch();

    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {
        {"process", testProcess},   {"left running", testLeftRunning}, {"empty", testEmpty},
        {"history", testHistory},   {"upstream", testUpstream},        {"changes", testChanges},
        {"partial clone", testPartialClone},                           {"fifo", testFifo},
        {"conflict", testConflict}, {"submodule", testSubmodule},      {"text", testText},
        {"errors", testErrors},     {"hostile", testHostile},          {"other kinds", testOtherKinds},
        {"together", testTogether}, {"old git", testOldGit},           {"elsewhere", testFilesElsewhere},
        {"under way", testUnderWay},       {"folder of repositories", testFolderOfRepositories},
        {"ambiguous refs", testAmbiguousRefs}, {"big untracked", testBigUntracked},
        {"kept config", testKeptConfig},       {"monitor", testMonitor},
        {"freshness", testFreshness},          {"real git", testRealGit}};
    return runTests(tests);
}
