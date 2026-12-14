// The git program as the app's source: what it prints on fixed text, and the whole of it over repositories made here.
// Module-only, like the app: no test framework, a failed check prints and the exit code is 1.
import std;

import git.git_program;
import git.parse;
import git.types;
import wrap.process;

namespace {

namespace fs = std::filesystem;
using namespace std::string_literals;
using namespace std::string_view_literals;
using git::Change;
using git::LineKind;
using git::RefKind;

int failures = 0, checks = 0;

void check(bool ok, std::string_view what, std::source_location where = std::source_location::current()) {
    ++checks;
    if (ok) return;
    ++failures;
    std::cerr << std::format("FAIL line {}: {}\n", where.line(), what);
}

template <class T>
void same(const T& got, const std::type_identity_t<T>& wanted, std::string_view what,
          std::source_location where = std::source_location::current()) {
    check(got == wanted, std::format("{}: got '{}', not '{}'", what, got, wanted), where);
}

/// Changes as text, to compare at once: " " for context, "@", "+", "-", "\" for a note, and the line numbers.
std::string draw(const git::Diff& diff) {
    std::string out;
    for (const git::DiffLine& line : diff.lines) {
        out += "@ +-\\"[static_cast<int>(line.kind)];
        const auto number = [](std::optional<int> n) { return n ? std::to_string(*n) : "."; };
        out += number(line.oldLine) + "," + number(line.newLine) + "|" + line.text + "\n";
    }
    return out;
}

std::string draw(const std::optional<Change>& change) {
    return change ? std::string{"AMDRCT?U"[static_cast<int>(*change)]} : ".";
}

std::string draw(const std::vector<git::WorkFile>& files) {
    std::string out;
    for (const git::WorkFile& f : files)
        out += draw(f.staged) + draw(f.unstaged) + " " + f.path + (f.oldPath.empty() ? "" : " < " + f.oldPath) + "\n";
    return out;
}

std::string draw(const std::vector<git::CommitFile>& files) {
    std::string out;
    for (const git::CommitFile& f : files)
        out += std::format("{} {}{} +{} -{}{}\n", draw(f.change), f.path, f.oldPath.empty() ? "" : " < " + f.oldPath,
                           f.added, f.deleted, f.binary ? " binary" : "");
    return out;
}

std::string draw(const std::vector<git::Label>& labels) {
    std::string out;
    for (const git::Label& l : labels)
        out += std::format("{}:{} ", "HBRT"[static_cast<int>(l.kind)], l.name);
    return out;
}

std::string subjects(const std::vector<git::Commit>& commits) {
    std::string out;
    for (const git::Commit& c : commits)
        out += (out.empty() ? "" : ", ") + c.subject;
    return out;
}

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
    same(draw(commits[0].labels), "H:HEAD B:main T:v1 R:origin/main ", "labels");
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
    check(refs[2].upstream == "origin/x" && refs[2].ahead == 0, "an upstream that is gone");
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

    const auto safe = git::safeFilters("system\0filter.lfs.clean\ngit-lfs clean\0"
                                       "local\0filter.lfs.clean\nevil\0local\0filter.a=b.c.process\nevil\0"
                                       "local\0filter.a=b.c.required\ntrue\0"sv);
    const std::map<std::string, std::string> map{safe.begin(), safe.end()};
    check(map.at("filter.lfs.clean") == "git-lfs clean" && map.at("filter.a=b.c.process").empty() &&
              map.at("filter.a=b.c.required") == "false",
          "the user's filter wins, another runs nothing");
    check(map.size() == 3, "and an empty `process` doesn't take the user's `clean` away");
    check(git::safeFilters("global\0filter.lfs.clean\ngit-lfs clean\0"sv).empty(), "nothing to keep out");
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

wrap::Environment testEnvironment;
fs::path gitFile;

fs::path pathOf(std::string_view text) { return fs::path{std::u8string{text.begin(), text.end()}}; }

/// A folder that is removed with its files.
struct Folder {
    fs::path path;
    explicit Folder(std::string_view name) {
        static std::random_device random;
        path = fs::canonical(fs::temp_directory_path()) / pathOf(std::format("imlui_git {} {:08x}", name, random()));
        fs::create_directories(path);
    }
    ~Folder() {
        std::error_code ec;
        // git's object files are read-only, which keeps Windows from removing them.
        for (auto it = fs::recursive_directory_iterator{path, ec}; !ec && it != fs::recursive_directory_iterator{};
             it.increment(ec))
            if (!it->is_symlink(ec)) fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add, ec);
        fs::remove_all(path, ec);
    }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
};

wrap::Output runGit(const fs::path& folder, std::vector<std::string> arguments, const wrap::Environment& extra = {}) {
    wrap::Environment environment = testEnvironment;
    environment.insert(environment.end(), extra.begin(), extra.end());
    return wrap::run({.file = gitFile,
                      .arguments = std::move(arguments),
                      .folder = folder,
                      .environment = std::move(environment),
                      .read = {}},
                     {});
}

struct Repo {
    Folder folder;
    int seconds = 0; ///< each commit is a day newer
    explicit Repo(std::string_view name) : folder{name} { git({"init", "-q", "-b", "main"}); }

    std::string git(std::vector<std::string> arguments, std::source_location where = std::source_location::current()) {
        const std::string date = std::format("{} +0000", 1'700'000'000 + seconds);
        const std::string what = arguments.front();
        wrap::Output output =
            runGit(folder.path, std::move(arguments), {{"GIT_AUTHOR_DATE", date}, {"GIT_COMMITTER_DATE", date}});
        check(output.exitCode == 0, std::format("git {}: {}", what, output.err), where);
        while (output.out.ends_with('\n'))
            output.out.pop_back();
        return output.out;
    }
    void write(std::string_view name, std::string_view text) const {
        const fs::path file = folder.path / pathOf(name);
        fs::create_directories(file.parent_path());
        std::ofstream{file, std::ios::binary} << text;
    }
    std::string commit(std::string_view message, std::source_location where = std::source_location::current()) {
        seconds += 86'400;
        git({"add", "-A"}, where);
        git({"commit", "-q", "--allow-empty", "-m", std::string{message}}, where);
        return git({"rev-parse", "HEAD"}, where);
    }
    [[nodiscard]] git::GitProgram source() const { return git::GitProgram{folder.path, testEnvironment}; }
};

/// What `call` throws, or "".
std::string errorOf(const std::function<void()>& call) {
    try {
        call();
    } catch (const std::exception& error) {
        return error.what();
    }
    return {};
}

std::string lines(int from, int to) {
    std::string out;
    for (int i = from; i <= to; ++i)
        out += std::format("line {}\n", i);
    return out;
}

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
    same(draw(log.front().labels), "H:HEAD B:main ", "labels of HEAD");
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
    const std::string shown = "caf\xEF\xBF\xBD.txt";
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

/// Every file under `folder` with its size, time and text.
std::map<std::string, std::string> snapshot(const fs::path& folder) {
    std::map<std::string, std::string> out;
    for (const auto& entry : fs::recursive_directory_iterator{folder}) {
        if (!entry.is_regular_file()) continue;
        std::ifstream file{entry.path(), std::ios::binary};
        std::string text{std::istreambuf_iterator{file}, {}};
        text += std::format("{}", entry.last_write_time().time_since_epoch().count());
        out[entry.path().generic_string()] = std::move(text);
    }
    return out;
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

    check(!fs::exists(ran), "no program of the repository's config ran");

    runGit(repo.folder.path, {"diff"});
    check(fs::exists(ran), "(git itself would have run one)");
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
    const wrap::Program slow{.file = gitFile,
                             .arguments = {"-c", "alias.slow=!echo started; sleep 60; touch finished", "slow"},
                             .folder = folder.path,
                             .environment = testEnvironment,
                             .read = {}};
    std::stop_source stop;
    {
        const std::jthread later{[&] {
            std::this_thread::sleep_for(std::chrono::milliseconds{1000});
            stop.request_stop();
        }};
        check(wrap::run(slow, stop.get_token()).stopped, "stopped");
    }
    wrap::Program enough = slow;
    enough.read = [](std::string_view) { return false; };
    check(wrap::run(enough, {}).enough, "enough was read");
    enough.read = [](std::string_view) -> bool { throw std::runtime_error{"from read"}; };
    same(errorOf([&] { (void)wrap::run(enough, {}); }), "from read", "an exception goes through");
    check(Clock::now() - start < std::chrono::seconds{30}, "none was waited for");
    check(errorOf([&] {
              (void)wrap::run(
                  {.file = folder.path / "none.exe", .arguments = {}, .folder = {}, .environment = {}, .read = {}}, {});
          }).contains("none.exe"),
          "a program that isn't there");

    // Git in the current folder isn't the one in PATH.
    check(!wrap::findProgram("git", {{"PATH", "."}}) && !wrap::findProgram("git", {}), "only absolute folders of PATH");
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

int main() {
    testParseLog();
    testParseCommit();
    testParseStatus();
    testParseRefs();
    testParseDiff();
    testParseOther();
    testSearch();

    // git without the config of this computer and user.
    Folder home{"home"};
    std::ofstream{home.path / "config"} << "[user]\nname = Test Person\nemail = test@example.org\n"
                                           "[core]\nautocrlf = false\n[advice]\ndetachedHead = false\n";
    testEnvironment = wrap::environment();
    std::erase_if(testEnvironment, [](const auto& variable) {
        return variable.first.starts_with("GIT_") || variable.first == "XDG_CONFIG_HOME";
    });
    testEnvironment.emplace_back("GIT_CONFIG_GLOBAL", (home.path / "config").string());
    testEnvironment.emplace_back("GIT_CONFIG_NOSYSTEM", "1");
    testEnvironment.emplace_back("XDG_CONFIG_HOME", home.path.string());
    const auto found = wrap::findProgram("git", testEnvironment);
    if (!found) {
        std::cerr << "these tests need git in PATH\n";
        return 1;
    }
    gitFile = *found;

    const std::pair<std::string_view, void (*)()> tests[] = {
        {"process", testProcess}, {"empty", testEmpty},       {"history", testHistory},     {"upstream", testUpstream},
        {"changes", testChanges}, {"conflict", testConflict}, {"submodule", testSubmodule}, {"text", testText},
        {"errors", testErrors},   {"hostile", testHostile},   {"together", testTogether}};
    for (const auto& [name, test] : tests)
        if (const std::string error = errorOf(test); !error.empty())
            check(false, std::format("{} threw: {}", name, error));
    std::cout << std::format("source tests: {} of {} checks passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
