// Amending the last commit, and the signs that tell that something has changed.
import std;

import git.git_program;
import git.types;
import git_testing;
import wrap.process;

namespace {

namespace fs = std::filesystem;
using namespace git_testing;
using namespace std::chrono_literals;

void testLastCommit() {
    Repo repo{"last commit"};
    auto source = repo.source();
    same(errorOf([&] { (void)source.lastCommit({}); }), "There is no commit yet", "none");
    same(errorOf([&] { source.amend("", "x", {}); }), "There is no commit yet", "nothing to amend");
    repo.git({"commit", "-q", "--allow-empty", "--cleanup=verbatim", "-m", "Żółty 日本\n\n# kept\n\n\n  body\n"});
    const git::LastCommit last = source.lastCommit({});
    same(last.message, "Żółty 日本\n\n# kept\n\n\n  body\n", "the whole message");
    same(last.id, repo.git({"rev-parse", "HEAD"}), "its id");
    same(last.shortId, repo.git({"rev-parse", "--short", "HEAD"}), "and the short one");
    same(last.pushed, "", "pushed nowhere");

    repo.write("message", "Za\xBF\xF3\xB3\xE6\r\n\r\nbody\r\n");
    repo.git({"-c", "i18n.commitEncoding=ISO-8859-2", "commit", "-q", "--allow-empty", "--cleanup=verbatim", "-F",
              "message"});
    same(source.lastCommit({}).message, "Zażółć\n\nbody\n", "of another encoding");

    // Where it is already.
    const auto ref = [&](const std::string& name, const std::string& at) {
        repo.git({"update-ref", "refs/remotes/" + name, at});
    };
    ref("origin/main", "HEAD~1");
    same(source.lastCommit({}).pushed, "", "only the one before it");
    ref("origin/a/b", "HEAD");
    repo.git({"symbolic-ref", "refs/remotes/origin/HEAD", "refs/remotes/origin/a/b"});
    same(source.lastCommit({}).pushed, "origin/a/b", "on a branch, not on HEAD");
    const std::string tree = repo.git({"rev-parse", "HEAD^{tree}"});
    const std::string later = repo.git({"commit-tree", "-p", "HEAD", "-m", "Later", tree});
    ref("origin/a/b", later);
    same(source.lastCommit({}).pushed, "origin/a/b", "further up");
    ref("up/main", later);
    repo.git({"config", "remote.up.url", "../nowhere"});
    repo.git({"config", "remote.up.fetch", "+refs/heads/*:refs/remotes/up/*"});
    repo.git({"config", "branch.main.remote", "up"});
    repo.git({"config", "branch.main.merge", "refs/heads/main"});
    same(source.lastCommit({}).pushed, "up/main", "the upstream first");
    ref("up/main", "HEAD~1");
    same(source.lastCommit({}).pushed, "origin/a/b", "unless it hasn't got it");
    repo.git({"switch", "-q", "--detach"});
    same(source.lastCommit({}).pushed, "origin/a/b", "on no branch");
}

void testAmend() {
    Repo repo{"amend"};
    auto source = repo.source();
    repo.write("a", "1\n");
    const std::string first = repo.commit("First");
    repo.write("a", "2\n");
    repo.git({"add", "-A"});
    repo.seconds += 86'400;
    repo.git({"commit", "-q", "--author=Somebody Else <else@example.org>", "-m", "Second"});
    const auto show = [&](const std::string& format) { return repo.git({"log", "-1", "--format=" + format}); };
    const std::string author = show("%an %ae %at");

    const std::string message = "# 2: zażółć\n\n# kept\n- last\n";
    const std::string old = source.lastCommit({}).id;
    const std::string id = source.amend(old, message, {});
    same(id, repo.git({"rev-parse", "--short", "HEAD"}), "the new id");
    same(show("%B") + "\n", message, "just the message");
    same(show("%an %ae %at"), author, "the author and the time stay");
    same(show("%P"), first, "in the old one's place");
    same(errorOf([&] { source.amend(old, "x", {}); }), "The last commit is another one by now: look at it again",
         "not any more");
    const auto amend = [&](const std::string& text) {
        return errorOf([&] { source.amend(source.lastCommit({}).id, text, {}); });
    };
    same(amend("  \n"), "Aborting commit due to empty commit message.", "an empty message");

    repo.write("b", "1\n");
    repo.write("c", "1\n");
    source.stage({"b"}, {});
    same(amend("More"), "", "with what is staged");
    same(repo.git({"show", "--format=%s", "--name-only"}), "More\n\na\nb", "both changes");
    same(status(repo), "?? c", "and not what isn't");
    const std::string full = source.lastCommit({}).id;
    repo.write("a", "1\n");
    repo.git({"rm", "-q", "--cached", "b"});
    source.stage({"a"}, {});
    const std::string empties = amend("Nothing");
    check(empties.contains("it empty") && source.lastCommit({}).id == full, "nothing would be left: " + empties);
    repo.git({"reset", "-q", "--hard"});
    repo.commit("Empty");
    same(amend("Empty too"), "", "one that is empty already");
    same(show("%s"), "Empty too", "gets its message");

    hook(repo, "commit-msg", "grep -q bad \"$1\" && { echo no; exit 1; }; echo 'Change-Id: 1' >> \"$1\"");
    same(amend("bad"), "no", "a hook's reason");
    same(amend("good"), "", "or its edit");
    same(show("%B"), "good\nChange-Id: 1", "of the message");
    fs::remove(repo.folder.path / ".git/hooks/commit-msg");
    repo.git({"config", "commit.gpgSign", "true"});
    repo.git({"config", "gpg.program", "nosuchgpg"});
    check(amend("x").contains("nosuchgpg"), "it is signed");
    repo.git({"config", "commit.gpgSign", "false"});

    // A merge keeps its parents, with nothing of its own.
    repo.git({"switch", "-q", "-c", "side", "HEAD~1"});
    repo.write("s", "1\n");
    repo.commit("Side");
    repo.git({"switch", "-q", "main"});
    repo.git({"merge", "-q", "--no-ff", "-m", "Merge", "side"});
    same(amend("Merge it"), "", "a merge");
    check(show("%s|%p").starts_with("Merge it|") && show("%p").contains(' '), "with both parents");
    repo.git({"switch", "-q", "--detach"});
    same(amend("Detached"), "", "on no branch");
    same(show("%s"), "Detached", "too");

    const Gate gate{repo};
    hook(repo, "pre-commit", std::format("{}echo no; exit 1", Gate::wait));
    std::stop_source stop;
    const std::string last = source.lastCommit({}).id;
    const std::jthread lost{[&] { (void)errorOf([&] { source.amend(last, "Kept", stop.get_token()); }); }};
    gate.waitForHook();
    stop.request_stop();
    same(source.finish([&] { gate.open(); }), "no\n\nThe message was:\n\nKept", "what failed, with the message");
}

/// A message that isn't changed stays as git has it, with what isn't the app's text: its line ends, a byte that isn't
/// UTF-8. git itself takes that byte for Latin-1, as on the command line.
void testKeptMessage() {
    Repo repo{"amend kept"};
    auto source = repo.source();
    repo.write("a", "1\n");
    repo.commit("First");
    const std::string tree = repo.git({"rev-parse", "HEAD^{tree}"});
    repo.write(".git/raw", std::format("tree {}\nauthor A <a@b> 1700000000 +0000\ncommitter A <a@b> 1700000000 +0000\n\n"
                                       "Caf\xe9 fix\r\n\r\nbody line\r\n",
                                       tree));
    repo.git({"reset", "-q", "--soft", repo.git({"hash-object", "-t", "commit", "-w", ".git/raw"})});
    const auto body = [&] {
        const std::string commit = repo.git({"cat-file", "commit", "HEAD"});
        return commit.substr(commit.find("\n\n") + 2);
    };
    hook(repo, "commit-msg", "echo 'Change-Id: 1' >> \"$1\"");
    repo.write("b", "1\n");
    source.stage({"b"}, {});
    same(errorOf([&] { (void)source.amend(source.lastCommit({}).id, "", {}); }), "", "amended");
    same(body(), "Caf\xc3\xa9 fix\r\n\r\nbody line\r\nChange-Id: 1", "the message is git's, and the hook runs");
    same(repo.git({"show", "--format=", "--name-only"}), "a\nb", "with what is staged");
}

/// While git is in the middle of something another commit than the one that is meant could be replaced.
/// A program that the config names for diffs isn't asked whether something is staged.
void testDiffProgram() {
    Repo repo{"amend diff program"};
    auto source = repo.source();
    repo.write("a", "1\n");
    repo.commit("One");
    repo.write("a", "2\n");
    const std::string full = repo.commit("Two");
    repo.write(".git/ran.sh", "#!/bin/sh\ntouch .git/ran\n"); // it says that nothing differs
    repo.git({"config", "diff.external", "sh .git/ran.sh"});
    repo.git({"config", "diff.trustExitCode", "true"});
    repo.write("a", "1\n");
    source.stage({"a"}, {});
    const std::string empties = errorOf([&] { source.amend(source.lastCommit({}).id, "Nothing", {}); });
    check(empties.contains("it empty") && source.lastCommit({}).id == full, "nothing would be left: " + empties);
    check(!fs::exists(repo.folder.path / ".git/ran"), "the program didn't run");
    runGit(repo.folder.path, {"diff", "--cached", "--quiet"});
    check(fs::exists(repo.folder.path / ".git/ran"), "(git itself would have run it)");
}

void testAmendInBetween() {
    Repo repo{"amend between"};
    auto source = repo.source();
    startMerge(repo);
    const std::string head = repo.git({"rev-parse", "HEAD"});
    const auto why = [&] {
        const std::string reason = errorOf([&] { (void)source.lastCommit({}); });
        same(errorOf([&] { source.amend(head, "x", {}); }), reason, "the same for both");
        same(repo.git({"rev-parse", "HEAD"}), head, "nothing is done");
        return reason;
    };
    check(why().starts_with("A merge isn't finished"), "a merge");
    repo.git({"merge", "--abort"});
    runGit(repo.folder.path, {"cherry-pick", "topic"});
    check(why().starts_with("A cherry-pick isn't finished"), "a cherry-pick");
    repo.git({"cherry-pick", "--abort"});
    runGit(repo.folder.path, {"revert", "--no-edit", "topic"});
    check(why().starts_with("A revert isn't finished"), "a revert");
    repo.git({"revert", "--abort"});
    repo.write("f", "stashed\n");
    repo.git({"stash", "-q"});
    repo.write("f", "other\n");
    const std::string base = repo.commit("Other");
    runGit(repo.folder.path, {"stash", "pop"});
    same(errorOf([&] { source.amend(base, "x", {}); }), "There are unresolved conflicts:\n  f", "conflicts of a stash");
    repo.git({"reset", "-q", "--hard", head});

    const auto rebase = [&](const std::string& todo) {
        repo.write(".git/todo", todo);
        const std::string editor = "cp '" + (repo.folder.path / ".git/todo").generic_string() + "'";
        runGit(repo.folder.path, {"rebase", "-q", "-i", "HEAD~1"}, {{"GIT_SEQUENCE_EDITOR", editor}});
    };
    rebase(std::format("pick {}\npick topic\n", head));
    check(errorOf([&] { (void)source.lastCommit({}); }).starts_with("A rebase isn't finished"), "a rebase's conflict");
    repo.git({"rebase", "--abort"});
    rebase(std::format("edit {}\n", head));
    const git::LastCommit stopped = source.lastCommit({});
    same(stopped.id, head, "a rebase that stopped for it");
    source.amend(stopped.id, "Edited", {});
    repo.git({"rebase", "--continue"});
    same(repo.git({"log", "-1", "--format=%s"}), "Edited", "which goes on from there");
    check(!fs::exists(repo.folder.path / ".git/rebase-merge"), "to its end");
}

void testSigns() {
    Repo repo{"signs"};
    auto source = repo.source();
    repo.write("a", "1\n");
    repo.write("b", "1\n");
    check(source.signs({}) == source.signs({}), "without commits");
    repo.commit("Base");
    git::Signs last = source.signs({});
    /// Which of the two have changed since it was last asked: "history", "files", both or "".
    const auto news = [&] {
        const git::Signs now = source.signs({});
        const std::string out =
            std::string{now.history != last.history ? "history " : ""} + (now.files != last.files ? "files" : "");
        last = now;
        return out;
    };
    const auto after = [&](const std::vector<std::string>& arguments) {
        repo.git(arguments);
        return news();
    };
    same(news(), "", "nothing");
    repo.write("a", "22\n");
    same(news(), "files", "an edit");
    const auto time = fs::last_write_time(repo.folder.path / "a");
    repo.write("a", "33\n");
    fs::last_write_time(repo.folder.path / "a", time + 1s);
    same(news(), "files", "another, of the same size");
    repo.write("new", "1\n");
    same(news(), "files", "a new file");
    repo.write("new", "12\n");
    same(news(), "files", "edited");
    fs::remove(repo.folder.path / "b");
    same(news(), "files", "deleted");

    // What the app itself reads, and what others read, isn't news; nor is anything written.
    const auto before = snapshot(repo.folder.path);
    (void)source.info({});
    (void)source.status({});
    (void)source.workDiff("a", false, {});
    (void)source.workDiff("new", false, {});
    (void)source.refs({});
    (void)source.lastCommit({});
    same(news(), "", "reading");
    check(snapshot(repo.folder.path) == before, "nothing is written");
    const auto index = repo.folder.path / ".git/index";
    fs::last_write_time(repo.folder.path / "a", time + 2s);
    same(after({"add", "a"}), "files", "staged");
    same(after({"status"}), "", "git's own status writes the index, which is no news");
    const git::Diff diff = source.workDiff("a", true, {});
    source.unstageLines("a", diff.stamp, {2}, {});
    same(news(), "files", "a line unstaged");
    check(fs::exists(index), "the index");

    repo.git({"add", "-A"});
    (void)news();
    same(after({"commit", "-q", "-m", "Two"}), "history files", "a commit");
    same(after({"branch", "other"}), "history ", "a branch");
    same(after({"switch", "-q", "other"}), "history ", "another one checked out");
    same(after({"tag", "v1"}), "history ", "a tag");
    same(after({"update-ref", "refs/remotes/origin/main", "HEAD~1"}), "history ", "what was fetched");
    same(after({"pack-refs", "--all"}), "", "how git keeps them");
    same(after({"update-ref", "refs/notes/x", "HEAD"}), "", "what isn't shown");
    same(after({"switch", "-q", "--detach"}), "history ", "no branch");
    same(after({"switch", "-q", "main"}), "history ", "and back");
    repo.write(".git/MERGE_HEAD", repo.git({"rev-parse", "HEAD"}) + "\n");
    same(news(), "history ", "a merge begins");
    fs::remove(repo.folder.path / ".git/MERGE_HEAD");
    same(news(), "history ", "and ends");

    // So many that they are shown by folder.
    for (int i = 0; i < 1'001; ++i)
        repo.write(std::format("many/{}", i), "");
    same(news(), "files", "many files");
    same(news(), "", "as they were");
    repo.write("many/one more", "");
    same(news(), "files", "one more");

    // A filter the repository names doesn't run, as in all that reads.
    repo.write(".gitattributes", "a filter=bad\n");
    repo.git({"config", "filter.bad.clean", "touch .git/ran; cat"});
    repo.write("a", "filtered\n");
    (void)news();
    check(!fs::exists(repo.folder.path / ".git/ran"), "no filter ran");
}

} // namespace

int main() {
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {{"last commit", testLastCommit},
                                                             {"amend", testAmend},
                                                             {"kept message", testKeptMessage},
                                                             {"a diff program", testDiffProgram},
                                                             {"in between", testAmendInBetween},
                                                             {"signs", testSigns}};
    return runTests(tests);
}
