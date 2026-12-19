// What the app changes through the git program, over repositories made here: what it did is asked from git itself.
import std;

import git.git_program;
import git.messages;
import git.parse;
import git.types;
import git_testing;
import wrap.process;

namespace {

namespace fs = std::filesystem;
using namespace git_testing;
using namespace std::string_literals;
using namespace std::string_view_literals;
using namespace std::chrono_literals;

// Texts

void testFailureText() {
    const auto text = [](std::string_view output) { return git::failureText(output, "git fetch"); };
    same(text("warning: in the working copy of 'a', LF will be replaced by CRLF the next time Git touches it\r\n"
              "fatal: Unable to create 'x/index.lock': File exists.\r\n\r\nAnother git process seems to be running.\n"
              "hint: wait\n"),
         "Unable to create 'x/index.lock': File exists.\n\nAnother git process seems to be running.", "a reason");
    same(text("Writing objects:  50% (1/2)\rWriting objects: 100% (2/2), done.\nTotal 2 (delta 0)\n"
              "remote: \x1b[31merror: no\x1b[0m\nTo ../up.git\n ! [remote rejected] main -> main (hook declined)\n"
              "error: failed to push some refs to '../up.git'\n"),
         "remote: error: no\n ! [remote rejected] main -> main (hook declined)", "without progress and colors");
    same(text("error: these files would be overwritten:\n\ta\n"), "these files would be overwritten:\n  a", "tabs");
    same(text("\x1b[33mhint: Updates were rejected\x1b[m\n ! [rejected] main -> main (fetch first)\n"
              "\x1b[31merror: failed to push some refs to 'x'\x1b[m\n"),
         " ! [rejected] main -> main (fetch first)", "colored by the user's config: color.advice");
    same(text(""), "git failed, and doesn't say why", "nothing said");
    same(text("fatal: could not read Username for 'https://tok:en@x.org/r?k=1': terminal prompts disabled\n"),
         "could not read Username for 'https://x.org/r': terminal prompts disabled\n\n"
         "Run `git fetch` once in a terminal: there it can ask.",
         "a question nobody can answer");
    same(git::withoutCredentials("a ssh://me@h:22/p b https://u:p@h@h/ x@y http://h"),
         "a ssh://h:22/p b https://h/ x@y http://h", "addresses");
    check(git::errorText("fatal: no https://u:p@h/\n") == "git: no https://h/", "in what reading says too");
    same(git::progressText("Receiving objects:  42% (5/12), 1.2 MiB"), "Receiving objects: 42%", "progress");
    same(git::progressText("remote: Counting objects: 100% (4/4), done."), "Counting objects: 100%", "the remote's");
    check(git::progressText("100% sure: yes").empty() && git::progressText("From x: 5").empty(), "no progress");
}

void testRunToEnd() {
    Folder folder{"to end"};
    const auto program = [&](const std::string& script) {
        return wrap::Program{.file = gitFile,
                             .arguments = {"-c", "alias.x=!" + script, "x"},
                             .folder = folder.path,
                             .environment = testEnvironment};
    };
    const std::string text = "ünï\n" + std::string(200'000, 'x') + "\n\n";
    same(wrap::runToEnd(program("cat"), text).out, text, "its input");
    const auto both = wrap::runToEnd(program("echo one; echo two >&2; echo three; exit 3"), "");
    check(both.out == "one\ntwo\nthree\n" && both.exitCode == 3, "both outputs in order: " + both.out);
    // It ends with the program, not with what that left running.
    const auto start = std::chrono::steady_clock::now();
    wrap::runToEnd(program("sleep 5 & echo"), "");
    check(std::chrono::steady_clock::now() - start < 4s, "what it started isn't waited for");
    // Nothing in it can wait for the user.
    const auto asked = wrap::runToEnd(program("(read x < /dev/tty) 2>/dev/null && echo asked; echo done"), "");
    same(asked.out, "done\n", "there is no terminal");

    std::string err;
    std::mutex mutex;
    wrap::Program speaks = program("echo said >&2");
    speaks.readError = [&](std::string_view more) {
        const std::scoped_lock lock{mutex};
        err += more;
    };
    (void)wrap::run(speaks, {});
    same(err, "said\n", "the error output as it comes");
}

// Staging

void testStage() {
    Repo repo{"stage"};
    auto source = repo.source();
    for (const char* name : {"both", "gone", "old name", "mode"})
        repo.write(name, lines(1, 9));
    repo.commit("One");
    repo.write("both", "staged\n" + lines(1, 9));
    source.stage({"both"}, {});
    same(status(repo), "M  both", "staged");
    repo.write("both", "staged\n" + lines(1, 9) + "not\n");
    fs::remove(repo.folder.path / "gone");
    repo.write("new/deep/file", "x\n");
    repo.write("new/other", "x\n");
    source.unstage({"both"}, {});
    same(repo.git({"diff", "--cached", "--name-only"}), "", "its staged part only");
    repo.write("both", "staged\n" + lines(1, 9));
    source.stage({"both"}, {});
    repo.write("both", "staged\n" + lines(1, 9) + "not\n");
    same(status(repo), "MM both\n D gone\n?? new/", "in both sections");
    source.stage({"gone", "new/deep/file"}, {});
    same(status(repo), "MM both\nD  gone\nA  new/deep/file\n?? new/other", "a deleted file, and a new one");
    source.unstage({"gone", "new/deep/file"}, {});
    source.stage({"new/"}, {});
    same(status(repo), "MM both\n D gone\nA  new/deep/file\nA  new/other", "a whole folder");

    fs::rename(repo.folder.path / "old name", repo.folder.path / "new name");
    source.stage({"new name", "old name"}, {});
    check(status(repo).contains("R  \"old name\" -> \"new name\""), "a rename");
    source.unstage({"new name", "old name"}, {});
    check(status(repo).contains(" D \"old name\"") && status(repo).contains("?? \"new name\""), "and back");

    source.stageAll({});
    check(repo.git({"diff", "--name-only"}).empty() && !status(repo).contains("??"), "everything");
    source.unstageAll({});
    check(repo.git({"diff", "--cached", "--name-only"}).empty(), "nothing");

    // The state shown was old.
    check(errorOf([&] { source.stage({"never was"}, {}); }).contains("did not match any files"), "a file that is gone");
    source.unstage({"never was"}, {});
    source.stage({"mode"}, {});
    repo.write(".git/index.lock", "");
    const std::string locked = errorOf([&] { source.stage({"both"}, {}); });
    check(locked.starts_with("Unable to create") && locked.contains("Another git process"), "the lock: " + locked);
    fs::remove(repo.folder.path / ".git/index.lock");

    std::stop_source stop;
    stop.request_stop();
    same(errorOf([&] { source.stageAll(stop.get_token()); }), "Stopped", "not begun once it is to stop");
    same(source.finish([] { check(false, "nothing is waited for"); }), "Not done before the app was quit: staging",
         "which is told");
    same(source.finish([] {}), "", "once");
}

void testStageNames() {
    Repo repo{"names"};
    auto source = repo.source();
    std::vector<std::string> names{"-a",    "--all", ":(top)x",      ":/",   "a b", "ünï 日本",
                                   "[a-z]", "#x",    "sp ace/in it", "!not", "'q'"};
#if !defined(_WIN32)
    names = {"-a", "--all", ":(top)x", "*", "a\nb", "\"", "caf\xE9", "back\\slash", "ünï 日本", "[a-z]", "#x"};
#else
    std::erase_if(names, [](const std::string& n) { return n.starts_with(':'); });
#endif
    repo.write("bystander", "x\n");
    for (const std::string& name : names)
#if defined(_WIN32)
        repo.write(name, "x\n");
#else
        std::ofstream{repo.folder.path / name} << "x\n";
#endif
    for (const auto& file : source.status({})) {
        if (file.path == "bystander") continue;
        source.stage({file.path}, {});
        same(git::parseNames(repo.git({"diff", "--cached", "--name-only", "-z"})).size(), 1, "only " + file.path);
        source.unstage({file.path}, {}); // without commits yet
        same(repo.git({"ls-files"}), "", "and back: " + file.path);
    }
    source.stageAll({});
    same(git::parseNames(repo.git({"ls-files", "-z"})).size(), names.size() + 1, "all");
    source.unstageAll({});
    same(repo.git({"ls-files"}), "", "none");

    // Not a file: a link is staged as one, a folder that is a repository as a submodule.
    runGit(repo.folder.path, {"init", "-q", "-b", "main", "nested"});
    const std::string empty = errorOf([&] { source.stage({"nested/"}, {}); });
    check(empty.contains("does not have a commit checked out"), "a repository without commits: " + empty);
    runGit(repo.folder.path / "nested", {"commit", "-q", "--allow-empty", "-m", "x"});
    source.stage({"nested/"}, {});
    check(repo.git({"ls-files", "--stage"}).starts_with("160000 "), "a repository in it");
    source.unstage({"nested"}, {});
    std::error_code ec;
    fs::create_symlink("bystander", repo.folder.path / "link", ec);
    if (ec) return; // Windows may not allow it
    source.stage({"link"}, {});
    check(runGit(repo.folder.path, {"ls-files", "--stage", "link"}).out.starts_with("120000 "), "a link");
}

/// A file that can't be read, as while another program has it, doesn't keep the others from being staged.
void testStageBesideUnreadable() {
    Repo repo{"stage unreadable"};
    auto source = repo.source();
    for (const char* name : {"a", "closed", "z"})
        repo.write(name, "1\n");
    repo.commit("One");
    for (const char* name : {"a", "closed", "z", "new"})
        repo.write(name, "2\n");
    const fs::path closed = repo.folder.path / "closed";
    std::string said;
    {
#if defined(_WIN32)
        constexpr int shared = 0x10; // _SH_DENYRW: nobody else reads or writes it
        const std::ifstream held{closed, std::ios::in, shared};
#else
        fs::permissions(closed, fs::perms::none);
#endif
        said = errorOf([&] { source.stageAll({}); });
#if !defined(_WIN32)
        fs::permissions(closed, fs::perms::owner_read | fs::perms::owner_write);
#endif
    }
    check(said.contains("closed") && said.ends_with("The other files are staged."), "it says which: " + said);
    same(status(repo), "M  a\n M closed\nA  new\nM  z", "and the others are staged");
    source.stageAll({});
    same(status(repo), "M  a\nM  closed\nA  new\nM  z", "once it can be read, it is too");

    // When nothing could be staged that isn't said of the others.
    repo.write("a", "3\n");
    repo.write(".git/index.lock", "");
    const std::string locked = errorOf([&] { source.stageAll({}); });
    fs::remove(repo.folder.path / ".git/index.lock");
    check(locked.contains("index.lock") && !locked.contains("The other files are staged."), "none is staged: " + locked);
    same(status(repo), "MM a\nM  closed\nA  new\nM  z", "as git says");
}

/// A project's folder that is a repository and has others in it: `a` would stage each as a gitlink, with a warning.
/// They are left out and named, as information: the others are staged, and a submodule too.
void testStageRepositories() {
    Repo repo{"with repositories"};
    repo.write("a", "1\n");
    Repo inner{"inner"};
    inner.write("x", "1\n");
    inner.commit("Inner");
    fs::copy(inner.folder.path, repo.folder.path / "sub", fs::copy_options::recursive);
    repo.commit("One"); // with `sub` as a submodule
    repo.git({"-C", "sub", "commit", "-q", "--allow-empty", "-m", "Moved"});
    for (const std::string folder : {"lib", "tools/[deep]"}) {
        fs::create_directories(repo.folder.path / pathOf(folder));
        fs::copy(inner.folder.path, repo.folder.path / pathOf(folder), fs::copy_options::recursive);
    }
    repo.write("tools/notes", "n\n");
    repo.write("a", "2\n");
    repo.write("new", "x\n");
    auto source = repo.source();
    std::string flagged;
    for (const git::WorkFile& file : source.status({}))
        if (file.repository) flagged += file.path + " ";
    same(flagged, "lib/ tools/[deep]/ ", "the list tells them");
    const auto stagedAll = [&] {
        std::vector<std::string> left;
        same(errorOf([&] { left = source.stageAll({}); }), "", "no failure");
        std::string out;
        for (const std::string& path : left)
            out += path + " ";
        return out;
    };
    same(stagedAll(), "lib/ tools/[deep]/ ", "they are named");
    same(status(repo), "M  a\nA  new\nM  sub\nA  tools/notes\n?? lib/\n?? tools/[deep]/", "and left out");

    // In a merge with conflicts the others are staged by name.
    source.unstageAll({});
    repo.git({"switch", "-q", "-c", "topic"});
    repo.write("a", "topic\n");
    repo.git({"commit", "-q", "-am", "Topic"});
    repo.git({"switch", "-q", "main"});
    repo.write("a", "main\n");
    repo.git({"commit", "-q", "-am", "Main"});
    check(runGit(repo.folder.path, {"merge", "-q", "topic"}).exitCode != 0, "a conflict");
    same(stagedAll(), "lib/ tools/[deep]/ ", "the same in a merge");
    // sub was committed with Topic.
    same(status(repo), "UU a\nA  new\nA  tools/notes\n?? lib/\n?? tools/[deep]/", "all but the conflict");
}

void testStageConflict() {
    Repo repo{"stage conflict"};
    auto source = repo.source();
    repo.write("old", lines(1, 9));
    startMerge(repo);
    check(source.info({}).merging, "a merge is going on");
    same(status(repo), "UU f\nM  g", "a conflict");
    same(errorOf([&] { source.stage({"f"}, {}); }), "f still has conflict markers", "not resolved");
    source.stageWithMarkers({"f"}, {});
    same(status(repo), "M  f\nM  g", "unless that is meant: the markers may be its text");
    check(read(repo, "f").contains("<<<<<<< "), "which stays");
    repo.git({"checkout", "-q", "--merge", "f"});
    same(status(repo), "UU f\nM  g", "the conflict again");
    // As many signs as the file's conflict-marker-size says.
    repo.write("f", "<<<<<<<<<<<< HEAD\nours\n============\ntheirs\n>>>>>>>>>>>> topic\n");
    same(errorOf([&] { source.stage({"f"}, {}); }), "f still has conflict markers", "longer markers are markers");
    repo.write("f", "<<<<<< six\n<<<<<<<seven and no space\n>>>>>>>\n");
    same(errorOf([&] { source.stage({"f"}, {}); }), "", "fewer signs, or none after them, are text");
    same(status(repo), "M  f\nM  g", "which is staged");
    repo.git({"checkout", "-q", "--merge", "f"});
    same(status(repo), "UU f\nM  g", "the conflict once more");
    check(errorOf([&] { source.unstage({"f"}, {}); }).contains("in conflict"), "nor unstaged");
    repo.write("new", "x\n");
    source.stageAll({});
    same(status(repo), "UU f\nM  g\nA  new", "all but it");
    source.unstageAll({});
    same(status(repo), "UU f\n M g\n?? new", "and back");
    // A rename that git was only told of, as editors do with `add --intent-to-add`.
    fs::rename(repo.folder.path / "old", repo.folder.path / "moved");
    repo.git({"add", "--intent-to-add", "moved"});
    source.stageAll({});
    same(status(repo), "UU f\nM  g\nR  old -> moved\nA  new", "both names of it");
    source.unstageAll({});
    fs::rename(repo.folder.path / "moved", repo.folder.path / "old");
    check(source.info({}).merging, "still a merge");
    check(errorOf([&] { source.makeCommit("x", {}); }).contains("unresolved conflicts:\n  f"), "no commit yet");

    repo.write("f", "both\n=======\n");
    source.stage({"f", "g"}, {});
    same(status(repo), "M  f\nM  g\n?? new", "resolved");
    source.makeCommit(source.preparedMessage({}), {});
    same(repo.git({"log", "-1", "--format=%s|%p"}).substr(0, 21), "Merge branch 'topic'|", "a merge");
    check(repo.git({"log", "-1", "--format=%p"}).contains(' ') && !source.info({}).merging, "with both parents");

    // Deleted on one side: what is on the disk counts.
    repo.git({"switch", "-q", "-c", "deletes"});
    fs::remove(repo.folder.path / "f");
    repo.commit("Delete");
    repo.git({"switch", "-q", "main"});
    repo.write("f", "kept\n");
    repo.commit("Keep");
    runGit(repo.folder.path, {"merge", "-q", "deletes"});
    fs::remove(repo.folder.path / "f");
    source.stage({"f"}, {});
    check(status(repo).starts_with("D  f"), "resolved by deleting it");
}

// Committing

void testCommit() {
    Repo repo{"commit"};
    auto source = repo.source();
    same(source.preparedMessage({}), "", "no message");
    check(errorOf([&] { source.makeCommit("x", {}); }).contains("nothing to commit"), "nothing to commit");
    repo.write("a", "1\n");
    source.stage({"a"}, {});
    repo.write("b", "1\n");
    const std::string message = "# 1: zażółć 日本 😀\n\n# kept\n\tindented \"q\" $x `y` %z%\n- last\n";
    const std::string id = source.makeCommit(message, {});
    same(id, repo.git({"rev-parse", "--short", "HEAD"}), "the new id");
    same(repo.git({"log", "-1", "--format=%B"}), message.substr(0, message.size() - 1), "the message as typed");
    same(repo.git({"log", "--format=%P"}), "", "a first commit");
    same(status(repo), "?? b", "only what was staged");
    check(errorOf([&] { source.makeCommit(" \n", {}); }).contains("empty commit message") ||
              errorOf([&] { source.makeCommit(" \n", {}); }).contains("nothing added"),
          "an empty message");

    // The user's encoding is for what is typed elsewhere.
    repo.git({"config", "i18n.commitEncoding", "ISO-8859-2"});
    source.stage({"b"}, {});
    source.makeCommit("Żółty", {});
    same(source.log({}, {}).front().subject, "Żółty", "in UTF-8");
    repo.git({"config", "--unset", "i18n.commitEncoding"});

    repo.git({"switch", "-q", "--detach"});
    repo.write("c", "1\n");
    source.stageAll({});
    source.makeCommit("Detached", {});
    same(repo.git({"log", "--format=%s", "-2"}), "Detached\nŻółty", "on no branch");

    // A merge may have nothing to stage.
    repo.git({"switch", "-q", "-c", "side", "main"});
    repo.commit("Side");
    repo.git({"switch", "-q", "main"});
    repo.git({"merge", "-q", "--no-ff", "--no-commit", "side"});
    check(source.info({}).merging && source.status({}).empty(), "a merge with nothing staged");
    same(source.preparedMessage({}), "Merge branch 'side'\n", "its message");
    source.makeCommit(source.preparedMessage({}), {});
    check(!source.info({}).merging, "concluded");
    repo.git({"switch", "-q", "side"});
    repo.write("s", "1\n");
    repo.commit("Squash me");
    repo.git({"switch", "-q", "main"});
    repo.git({"merge", "-q", "--squash", "side"});
    check(source.preparedMessage({}).contains("Squash me"), "a squashed merge's");
}

void testHooks() {
    Repo repo{"hooks"};
    auto source = repo.source();
    repo.write("a", "1\n");
    source.stageAll({});
    // Run, with the environment and the pathspecs a hook knows, though reading runs none.
    hook(repo, "pre-commit", "echo 'first line' >&2; echo 'second line'; git diff --cached --name-only -- '*'; exit 1");
    (void)source.status({});
    same(errorOf([&] { source.makeCommit("x", {}); }), "first line\nsecond line\na", "a hook's reason, all of it");
    check(source.info({}).head.empty(), "no commit");
    hook(repo, "pre-commit", "exit 7");
    same(errorOf([&] { source.makeCommit("x", {}); }), "git failed, and doesn't say why", "a hook without a reason");
    fs::remove(repo.folder.path / ".git/hooks/pre-commit");
    hook(repo, "commit-msg", "echo 'Change-Id: 1' >> \"$1\"");
    source.makeCommit("Edited", {});
    same(repo.git({"log", "-1", "--format=%B"}), "Edited\nChange-Id: 1", "a hook may edit the message");

    // Nothing asks in the terminal, also when the hook wants to.
    hook(repo, "commit-msg", "echo no; (read x < /dev/tty) 2>/dev/null && echo asked; exit 1");
    repo.write("a", "2\n");
    source.stageAll({});
    same(errorOf([&] { source.makeCommit("x", {}); }), "no", "no terminal");
    fs::remove(repo.folder.path / ".git/hooks/commit-msg");

    repo.git({"config", "user.useConfigOnly", "true"});
    repo.git({"config", "user.email", ""});
    git::GitProgram nobody{repo.folder.path, environmentWith("/dev/null")};
    const std::string who = errorOf([&] { nobody.makeCommit("x", {}); });
    check(who.contains("tell me who you are") && who.contains("git config --global user.email"), "no name: " + who);
    repo.git({"config", "--unset", "user.email"});

    repo.git({"config", "commit.gpgSign", "true"});
    repo.git({"config", "gpg.program", "nosuchgpg"});
    const std::string sign = errorOf([&] { source.makeCommit("x", {}); });
    check(sign.contains("nosuchgpg") && sign.contains("`git commit` once in a terminal"), "signing: " + sign);
    repo.git({"config", "commit.gpgSign", "false"});

    // The filters apply here, as to `git add`.
    repo.git({"config", "filter.up.clean", "tr a-z A-Z"});
    repo.write(".git/info/attributes", "a filter=up\n");
    repo.write("a", "loud\n");
    source.stage({"a"}, {});
    same(repo.git({"show", ":a"}), "LOUD", "a filter");
}

/// The app quits while git works, or another change waits.
void testFinishing() {
    Repo repo{"finishing"};
    auto source = repo.source();
    repo.write("a", "1\n");
    source.stageAll({});
    const Gate gate{repo};
    hook(repo, "pre-commit", Gate::wait);
    std::stop_source stop;
    std::atomic<bool> second = false;
    {
        std::jthread first{[&] { source.makeCommit("First", stop.get_token()); }};
        gate.waitForHook();
        const std::jthread other{[&] {
            repo.write("b", "1\n");
            source.stageAll({});
            source.makeCommit("Second", {});
            second = true;
        }};
        std::this_thread::sleep_for(300ms);
        check(!second, "the second waits");
        stop.request_stop();
        gate.open();
    }
    same(repo.git({"log", "--format=%s"}), "Second\nFirst", "both, one after the other");

    gate.close();
    hook(repo, "pre-commit", std::format("{}echo no; exit 1", Gate::wait));
    repo.write("a", "2\n");
    source.stageAll({});
    stop = std::stop_source{};
    const std::jthread lost{[&] { (void)errorOf([&] { source.makeCommit("Kept", stop.get_token()); }); }};
    gate.waitForHook();
    stop.request_stop();
    bool waited = false;
    const auto waits = [&] {
        waited = true;
        gate.open();
    };
    same(source.finish(waits), "no\n\nThe message was:\n\nKept", "what failed, with the message");
    check(waited, "it was waited for");

    // Two wait behind one that is being made: they aren't begun, nor wait for it any longer.
    gate.close();
    hook(repo, "pre-commit", Gate::wait);
    stop = std::stop_source{};
    std::atomic<bool> isMade = false;
    const std::jthread made{[&] {
        source.makeCommit("Made", stop.get_token());
        isMade = true;
    }};
    gate.waitForHook();
    {
        const std::jthread stages{
            [&] { same(errorOf([&] { source.stageAll(stop.get_token()); }), "Stopped", "what waits ends"); }};
        const std::jthread commits{
            [&] { same(errorOf([&] { source.makeCommit("Żółć", stop.get_token()); }), "Stopped", "a commit too"); }};
        std::this_thread::sleep_for(500ms);
        stop.request_stop();
    }
    check(!isMade, "at once");
    const std::string left = source.finish([&] { gate.open(); });
    check(left.contains("Not done before the app was quit: staging") &&
              left.contains("Not done before the app was quit: the commit\n\nThe message was:\n\nŻółć"),
          "both are told: " + left);
    same(repo.git({"log", "-1", "--format=%s"}), "Made", "and the one that was begun is made");
}

} // namespace

int main() {
    testFailureText();
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {
        {"run to end", testRunToEnd},    {"stage", testStage},   {"names", testStageNames},
        {"beside an unreadable file", testStageBesideUnreadable},
        {"conflict", testStageConflict}, {"repositories", testStageRepositories},
        {"commit", testCommit},          {"hooks", testHooks},
        {"finishing", testFinishing}};
    return runTests(tests);
}
