// The user's own files that git doesn't know, ignored ones too, stay as they are whatever is brought into the others:
// by a merge, a rebase, a pull or a stash.
import std;

import git.in_the_way;
import git.source;
import git.types;
import git_testing;

namespace {

namespace fs = std::filesystem;
using namespace git_testing;
using namespace std::string_literals;
using enum git::RefKind;
using git::PullWay;

void testArrivals() {
    const std::string raw = ":000000 100644 0 1 A\0new\0:100644 100644 1 1 R100\0a/x/old\0b/x/now\0"
                            ":100644 000000 1 0 D\0gone\0:000000 160000 0 1 A\0sub\0"s;
    const git::Arrivals arrivals = git::parseArrivals(raw);
    check(arrivals.paths == std::vector{"new"s, "b/x/now"s, "sub/"s}, "what comes");
    check(arrivals.renames == std::vector{std::pair{"a/x/old"s, "b/x/now"s}}, "what is renamed");

    const auto along = [](const std::string& path, const std::string& from, const std::string& to) {
        std::string out;
        for (const std::string& place : git::alongRenames({.paths = {path}, .renames = {{from, to}}}))
            out += place + ",";
        return out;
    };
    same(along("a/x/new", "a/x/f", "b/x/f"), "b/x/new,", "with its folder");
    same(along("a/y/new", "a/x/f", "b/x/f"), "b/y/new,", "or with the folder above");
    same(along("new", "f", "src/f"), "src/new,", "out of the root");
    same(along("src/new", "src/f", "f"), "new,", "into the root");
    same(along("ab/new", "a/f", "b/f"), "", "not of another folder");
    same(along("a/new", "a/f", "a/g"), "", "nor when the folder stays");
}

/// What two branches do, and the file of the user's that is in the way of it.
struct Case {
    std::string_view name;
    std::string file; ///< the user's
    void (*before)(Repo&);
    void (*theirs)(Repo&);
    void (*ours)(Repo&);
    bool stopsMerge = true, stopsRebase = true;
};

const std::vector<Case>& cases() {
    static const auto nothing = [](Repo&) {};
    static const std::vector<Case> all{
        {"a file", "secret.env", nothing, [](Repo& r) { r.write("secret.env", "theirs\n"); }, nothing},
        {"in an ignored folder", "build/out/x", nothing, [](Repo& r) { r.write("build/out/x", "theirs\n"); }, nothing},
        {"a folder comes where the file is", "cache", nothing, [](Repo& r) { r.write("cache/deep/x", "theirs\n"); },
         nothing},
        {"a file comes where its folder is", "cache/deep/x", nothing, [](Repo& r) { r.write("cache", "theirs\n"); },
         nothing},
        {"a folder of git's too", "lib/x.o", [](Repo& r) { r.write("lib/x.c", "x\n"); },
         [](Repo& r) {
             fs::remove_all(r.folder.path / "lib");
             r.write("lib", "theirs\n");
         },
         nothing},
        {"a file that moves along with its folder", "src/new.o",
         [](Repo& r) { r.write("lib/a", lines(1, 20)), r.write("lib/b", lines(30, 50)); },
         [](Repo& r) { r.write("lib/new.o", "theirs\n"); },
         [](Repo& r) { fs::rename(r.folder.path / "lib", r.folder.path / "src"); }},
        {"the other way around", "src/new.o",
         [](Repo& r) { r.write("lib/a", lines(1, 20)), r.write("lib/b", lines(30, 50)); },
         [](Repo& r) { fs::rename(r.folder.path / "lib", r.folder.path / "src"); },
         [](Repo& r) { r.write("lib/new.o", "ours\n"); }},
        // Committed once, and only here not any more: a merge leaves it alone, a rebase would start with it.
        {"a file they still have", "secret.env", [](Repo& r) { r.write("secret.env", "old\n"); }, nothing,
         [](Repo& r) { fs::remove(r.folder.path / "secret.env"); }, false, true},
#if defined(_WIN32)
        {"a name in other letters", "secret.env", nothing, [](Repo& r) { r.write("Secret.ENV", "theirs\n"); }, nothing},
#endif
    };
    return all;
}

/// `main` and `topic` with commits of their own, main checked out, and the user's file in its place.
struct Sides : Repo {
    const Case& about;
    explicit Sides(const Case& c, bool isIgnored = true) : Repo{"keeping"}, about{c} {
        git({"config", "merge.directoryRenames", "true"}); // by default they are conflicts
        write("a", "1\n");
        c.before(*this);
        commit("One");
        git({"switch", "-q", "-c", "topic"});
        write("t", "1\n");
        c.theirs(*this);
        commit("Theirs");
        git({"switch", "-q", "main"});
        write("o", "1\n");
        c.ours(*this);
        commit("Ours");
        if (isIgnored) write(".git/info/exclude", c.file + "\n");
        write(c.file, "mine\n");
    }
    /// `bring` has to refuse, or to leave the file alone.
    void expect(bool refuses, std::string_view how, const std::function<void()>& bring) {
        const std::string what = std::format("{}, {}", about.name, how), head = git({"rev-parse", "HEAD"});
        const std::string error = errorOf(bring);
        same(read(*this, about.file), "mine\n", what + ": the file");
        const git::Info info = source().info({});
        check(!info.merging && !info.rebasing && info.branch == "main", what + ": nothing is left to finish");
        if (!refuses) {
            same(error, "", what);
            check(git({"rev-parse", "HEAD"}) != head, what + ": is done");
            return;
        }
        check(error.contains("would overwrite them") && error.ends_with("\n  " + about.file), what + ": " + error);
        same(git({"rev-parse", "HEAD"}), head, what + ": nothing is done");
        fs::remove_all(folder.path / about.file.substr(0, about.file.find('/')));
        git({"reset", "-q", "--hard"});
        same(errorOf(bring), "", what + ": once it is gone");
        check(git({"rev-parse", "HEAD"}) != head, what + ": is done then");
    }
};

void testMergeKeeps() {
    for (const Case& c : cases())
        for (const bool isIgnored : {true, false}) {
            Sides repo{c, isIgnored};
            auto source = repo.source();
            repo.expect(c.stopsMerge, isIgnored ? "ignored, a merge" : "untracked, a merge",
                        [&] { (void)mergeIn(source, Branch, "topic"); });
        }
}

void testRebaseKeeps() {
    for (const Case& c : cases()) {
        Sides repo{c};
        auto source = repo.source();
        repo.expect(c.stopsRebase, "a rebase", [&] { (void)rebaseOnto(source, Branch, "topic"); });
    }
}

void testPullKeeps() {
    for (const PullWay way : {PullWay::Merge, PullWay::Rebase}) {
        Sides repo{cases().front()};
        repo.git({"branch", "-q", "--set-upstream-to=topic"});
        auto source = repo.source();
        repo.expect(true, "a pull", [&] { (void)integrate(source, way); });
    }
}

/// A commit that comes later in the rebase has the file, also when it is taken back in one after that.
void testLaterCommits() {
    const Case c{"a file of a later commit", "x.log", [](Repo&) {}, [](Repo&) {}, [](Repo&) {}};
    for (const char* rebases : {"true", "merges"}) {
        Sides repo{c};
        fs::remove(repo.folder.path / "x.log");
        repo.git({"switch", "-q", "-c", "side"});
        repo.write("x.log", "ours\n");
        repo.git({"add", "-f", "x.log"});
        repo.commit("Adds it");
        repo.git({"rm", "-q", "x.log"});
        repo.commit("Takes it back");
        repo.git({"switch", "-q", "main"});
        repo.git({"merge", "-q", "--no-ff", "side"});
        repo.write("x.log", "mine\n");
        repo.git({"config", "pull.rebase", rebases});
        repo.git({"branch", "-q", "--set-upstream-to=topic"});
        auto source = repo.source();
        repo.expect(true, std::format("pull.rebase={}", rebases), [&] { (void)integrate(source, PullWay::Rebase); });
        check(repo.git({"log", "--format=%p", "-1"}).contains(' ') == (rebases == "merges"s), "as it is set");
    }
}

/// While a rebase waits the user makes files that the rest of it brings, or that the branch had.
void testContinueKeeps() {
    for (const char* backend : {"merge", "apply"}) {
        const std::string by = std::format(", by --{}", backend);
        Repo repo{"keeping"};
        auto source = repo.source();
        repo.git({"config", "rebase.backend", backend});
        repo.write("a", "1\n");
        repo.commit("One");
        repo.git({"switch", "-q", "-c", "topic"});
        repo.write("a", "theirs\n");
        repo.commit("Theirs");
        repo.git({"switch", "-q", "main"});
        repo.write("a", "ours\n");
        repo.write("had.log", "ours\n");
        repo.commit("Ours");
        repo.write("x.log", "ours\n");
        repo.commit("Adds it");
        repo.write(".git/info/exclude", "*.log\n");

        const auto start = [&] {
            check(rebaseOnto(source, Branch, "topic").result == git::PullResult::RebaseConflicts, "it waits" + by);
            repo.write("x.log", "mine\n");
        };
        const auto refuses = [&](const std::function<void()>& call, std::string_view file, std::string_view what) {
            const std::string error = errorOf(call);
            check(error.ends_with(std::format("\n  {}", file)), std::format("{}{}: {}", what, by, error));
            same(read(repo, file), "mine\n", std::format("{}{}: it stays", what, by));
            check(source.info({}).rebasing, "it waits still");
        };
        start();
        refuses([&] { (void)continueRebase(source, true); }, "x.log", "leaving a commit out");
        refuses([&] { source.abortRebase({}); }, "x.log", "aborting");
        repo.write("a", "both\n");
        source.stage({"a"}, {});
        refuses([&] { (void)continueRebase(source, false); }, "x.log", "going on");
        fs::remove(repo.folder.path / "x.log");
        check(continueRebase(source, false).result == git::PullResult::Rebased, "once it is gone" + by);
        same(read(repo, "x.log"), "ours\n", "the commit's" + by);

        // One that was taken out of the index while the rebase waits.
        repo.git({"reset", "-q", "--hard", "ORIG_HEAD"});
        start();
        fs::remove(repo.folder.path / "x.log");
        repo.git({"rm", "-q", "--cached", "had.log"});
        repo.write("had.log", "mine\n");
        refuses([&] { source.abortRebase({}); }, "had.log", "aborting with another one");
        fs::remove(repo.folder.path / "had.log");
        source.abortRebase({});
        same(read(repo, "had.log"), "ours\n", "aborted" + by);
    }
}

void testAbortMergeKeeps() {
    Repo repo{"keeping"};
    auto source = repo.source();
    repo.write("old.log", "1\n");
    startMerge(repo);
    repo.write(".git/info/exclude", "*.log\n");
    repo.git({"rm", "-q", "--cached", "old.log"});
    repo.write("old.log", "mine\n");
    check(errorOf([&] { source.abortMerge({}); }).ends_with("\n  old.log"), "a merge that is aborted");
    same(read(repo, "old.log"), "mine\n", "leaves it");
    fs::remove(repo.folder.path / "old.log");
    source.abortMerge({});
    same(read(repo, "old.log"), "1\n", "aborted");
}

void testUnstashKeeps() {
    Repo repo{"keeping"};
    auto source = repo.source();
    repo.write("a", "1\n");
    repo.commit("One");
    git::LogQuery stashes;
    stashes.stashes = true;
    const auto unstash = [&] { (void)source.unstash(source.log(stashes, {}).at(0).id, false, {}); };
    const auto refuses = [&](std::string_view file, std::string_view what) {
        const std::string error = errorOf(unstash);
        check(error.ends_with(std::format("\n  {}", file)), std::format("{}: {}", what, error));
        same(read(repo, file), "mine\n", std::format("{}: it stays", what));
        check(source.log(stashes, {}).size() == 1 && status(repo).empty(), "and so does the stash");
    };
    repo.write("x.log", "stashed\n");
    repo.git({"add", "x.log"});
    source.stash({}, {});
    repo.write(".git/info/exclude", "*.log\nnew\n");
    repo.write("x.log", "mine\n");
    refuses("x.log", "a new file that was staged");
    fs::remove(repo.folder.path / "x.log");
    unstash();
    same(read(repo, "x.log"), "stashed\n", "once it is gone");

    repo.git({"reset", "-q", "--hard"});
    repo.write("new/file", "stashed\n");
    repo.write(".git/info/exclude", "");
    git::StashRequest all;
    all.untracked = true;
    source.stash(all, {});
    repo.write(".git/info/exclude", "new\n");
    repo.write("new", "mine\n");
    refuses("new", "a file where an untracked one's folder was");
    fs::remove(repo.folder.path / "new");
    unstash();
    same(read(repo, "new/file"), "stashed\n", "once that is gone");

    // A file that git knows, where the folder was: git can't bring the stash back, and the file isn't taken for an
    // empty folder that it left.
    fs::remove_all(repo.folder.path / "new");
    repo.write(".git/info/exclude", "");
    repo.write("docs/notes", "stashed\n");
    source.stash(all, {});
    repo.write("docs", "committed\n");
    repo.commit("A file named as the folder");
    repo.write("docs", "mine\n");
    check(!errorOf(unstash).empty(), "a file git knows where an untracked one's folder was");
    same(read(repo, "docs"), "mine\n", "it stays, with its change");
    same(source.log(stashes, {}).size(), 1uz, "and so does the stash");
}

} // namespace

int main() {
    testArrivals();
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {
        {"merge", testMergeKeeps},           {"rebase", testRebaseKeeps},     {"pull", testPullKeeps},
        {"later commits", testLaterCommits}, {"continue", testContinueKeeps}, {"abort merge", testAbortMergeKeeps},
        {"unstash", testUnstashKeeps}};
    return runTests(tests);
}
