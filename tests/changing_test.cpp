// What the app changes through the git program, over repositories made here: what it did is asked from git itself.
import std;

import git.git_program;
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

std::string read(const Repo& repo, std::string_view name) {
    std::ifstream file{repo.folder.path / pathOf(name), std::ios::binary};
    return file ? std::string{std::istreambuf_iterator{file}, {}} : "(none)";
}

/// git's own short status: what a source's calls have to lead to.
std::string status(Repo& repo) { return repo.git({"-c", "core.quotePath=false", "status", "--short"}); }

void hook(const Repo& repo, std::string_view name, std::string_view script) {
    repo.write(std::format(".git/hooks/{}", name), std::format("#!/bin/sh\n{}\n", script));
    fs::permissions(repo.folder.path / ".git/hooks" / name, fs::perms::owner_exec, fs::perm_options::add);
}

/// main and topic both changed `f`, and topic is being merged.
void startMerge(Repo& repo) {
    repo.write("f", "base\n");
    repo.write("g", "base\n");
    repo.commit("Base");
    repo.git({"switch", "-q", "-c", "topic"});
    repo.write("f", "theirs\n");
    repo.write("g", "theirs\n");
    repo.commit("Theirs");
    repo.git({"switch", "-q", "main"});
    repo.write("f", "ours\n");
    repo.commit("Ours");
    check(runGit(repo.folder.path, {"merge", "-q", "topic"}).exitCode != 0, "a conflict");
}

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
                             .environment = testEnvironment,
                             .read = {},
                             .readError = {}};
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
    check(source.finish([] { check(false, "nothing is waited for"); }).empty(), "and nothing is lost");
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

void testStageConflict() {
    Repo repo{"stage conflict"};
    auto source = repo.source();
    startMerge(repo);
    check(source.info({}).merging, "a merge is going on");
    same(status(repo), "UU f\nM  g", "a conflict");
    same(errorOf([&] { source.stage({"f"}, {}); }), "f still has conflict markers", "not resolved");
    check(errorOf([&] { source.unstage({"f"}, {}); }).contains("in conflict"), "nor unstaged");
    repo.write("new", "x\n");
    source.stageAll({});
    same(status(repo), "UU f\nM  g\nA  new", "all but it");
    source.unstageAll({});
    same(status(repo), "UU f\n M g\n?? new", "and back");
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

// Reverting

std::string draw(const git::RevertPlan& plan) {
    std::string out;
    const auto add = [&](std::string_view what, const std::vector<std::string>& paths) {
        if (!paths.empty()) out += std::format("{} {:n:s}; ", what, paths);
    };
    add("restored", plan.restored);
    add("deleted", plan.deleted);
    add("kept", plan.kept);
    add("left", plan.left);
    return out + std::format("edited {}", plan.edited);
}

/// Asks and does it, as the app; returns the plan.
std::string revert(git::GitProgram& source, const std::vector<std::string>& paths, bool staged) {
    const git::RevertPlan plan = source.revertPlan(paths, staged, {});
    source.revert(plan, {});
    return draw(plan);
}

void testRevertNotStaged() {
    Repo repo{"revert not staged"};
    auto source = repo.source();
    repo.write(".gitignore", "*.log\n");
    for (const char* name : {"both", "gone", "deep/er/gone", "other"})
        repo.write(name, "base\n");
    repo.commit("Base");
    repo.write("both", "staged\n");
    source.stage({"both"}, {});
    repo.write("both", "edited\n");
    repo.write("other", "edited\n");
    fs::remove(repo.folder.path / "gone");
    fs::remove_all(repo.folder.path / "deep");
    same(revert(source, {"both"}, false), "restored both; edited 0", "a file with a staged part");
    same(read(repo, "both"), "staged\n", "goes back to that");
    same(status(repo), "M  both\n D deep/er/gone\n D gone\n M other", "which stays, as the other files do");
    revert(source, {"gone", "deep/er/gone"}, false);
    same(read(repo, "gone") + read(repo, "deep/er/gone"), "base\nbase\n", "deleted files return");
    revert(source, {"other"}, false);
    same(status(repo), "M  both", "back to the last commit without one");

    repo.write("new", "x\n");
    repo.write("folder/a", "x\n");
    repo.write("folder/in/b", "x\n");
    repo.write("folder/in/c.log", "x\n");
    repo.write("folder/empties/d", "x\n");
    repo.write("top.log", "x\n");
    same(revert(source, {"new"}, false), "deleted new; edited 0", "an untracked file");
    same(read(repo, "new") + read(repo, "folder/a"), "(none)x\n", "is deleted alone");
    const git::RevertPlan plan = source.revertPlan({"folder/"}, false, {});
    same(draw(plan), "deleted folder/a, folder/empties/d, folder/in/b; edited 0", "a folder's files");
    repo.write("folder/later", "x\n");
    source.revert(plan, {});
    check(!fs::exists(repo.folder.path / "folder/a") && !fs::exists(repo.folder.path / "folder/empties"), "deleted");
    same(read(repo, "folder/later") + read(repo, "folder/in/c.log"), "x\nx\n",
         "but not one that came after the question, nor an ignored one");
    same(revert(source, {"top.log", "both", "never was"}, false), "edited 0", "ignored, unchanged, unknown: nothing");
    same(read(repo, "top.log"), "x\n", "an ignored file stays");
    revert(source, {"folder/later"}, false);
    fs::remove(repo.folder.path / "folder/in/c.log");

    // Only named to git: there is no version of it.
    repo.write("intent", "x\n");
    repo.git({"add", "-N", "intent"});
    same(revert(source, {"intent"}, false), "deleted intent; edited 0", "a file that is added without its text");
    same(status(repo), "M  both", "is gone from the index too");

    // What is another thing by now than was asked about.
    repo.write("new", "x\n");
    repo.write("other", "edited\n");
    const git::RevertPlan old = source.revertPlan({"new", "other"}, false, {});
    source.stage({"new", "other"}, {});
    source.revert(old, {});
    same(status(repo), "M  both\nA  new\nM  other", "what was staged meanwhile stays");
    same(read(repo, "new") + read(repo, "other"), "x\nedited\n", "with its text");
}

void testRevertStaged() {
    Repo repo{"revert staged"};
    auto source = repo.source();
    repo.write(".gitignore", "*.log\n");
    for (const char* name : {"changed", "both", "gone", "old name", "untracked again", "secret.log", "bystander"})
        repo.write(name, lines(1, 9));
    repo.git({"add", "-f", "secret.log"});
    repo.commit("Base");
    const std::string base = lines(1, 9);

    repo.write("changed", "staged\n");
    repo.write("both", "staged\n");
    repo.write("new/file", "staged\n");
    fs::remove(repo.folder.path / "gone");
    source.stageAll({});
    repo.write("both", "edited\n");
    repo.write("new/file", "edited\n");
    repo.write("bystander", "edited\n");
    same(revert(source, {"changed"}, true), "restored changed; edited 0", "a changed file");
    same(read(repo, "changed"), base, "is as it was committed");
    same(revert(source, {"both"}, true), "restored both; edited 1", "with its changes that aren't staged");
    same(read(repo, "both"), base, "too");
    same(revert(source, {"new/file"}, true), "deleted new/file; edited 1", "an added file");
    check(!fs::exists(repo.folder.path / "new"), "is deleted, with its folder");
    same(revert(source, {"gone"}, true), "restored gone; edited 0", "a deleted file");
    same(read(repo, "gone"), base, "returns");
    same(status(repo), " M bystander", "nothing else changed");

    fs::create_directories(repo.folder.path / "moved");
    fs::rename(repo.folder.path / "old name", repo.folder.path / "moved/new name");
    source.stage({"old name", "moved/new name"}, {});
    repo.write("moved/new name", "edited\n");
    same(revert(source, {"moved/new name", "old name"}, true), "restored old name; deleted moved/new name; edited 1",
         "a rename");
    same(read(repo, "old name"), base, "is undone there");
    check(!fs::exists(repo.folder.path / "moved"), "and here");

    // Out of the index, but still on the disk.
    repo.git({"rm", "-q", "--cached", "untracked again", "secret.log"});
    repo.write("untracked again", "edited\n");
    repo.write("secret.log", "edited\n");
    same(revert(source, {"untracked again"}, true), "restored untracked again; edited 1", "its text is told of");
    same(read(repo, "untracked again"), base, "and replaced");
    same(revert(source, {"secret.log"}, true), "kept secret.log; edited 0", "an ignored file");
    same(read(repo, "secret.log"), "edited\n", "isn't overwritten");
    repo.git({"restore", "secret.log"});
    repo.write("build.log", "x\n");
    repo.git({"add", "-f", "build.log"});
    same(revert(source, {"build.log"}, true), "kept build.log; edited 0", "nor deleted");
    same(read(repo, "build.log"), "x\n", "when it was added");
    same(status(repo), " M bystander", "only unstaged");

    // Added after the question.
    repo.write("changed", "staged\n");
    source.stageAll({});
    const git::RevertPlan plan = source.revertPlan({"changed", "bystander"}, true, {});
    repo.write("later", "x\n");
    source.stage({"later"}, {});
    source.revert(plan, {});
    same(status(repo), "A  later", "one that was staged after the question stays");
}

void testRevertWithoutCommit() {
    Repo repo{"revert without a commit"};
    auto source = repo.source();
    repo.write("a", "staged\n");
    repo.write("b", "staged\n");
    repo.write("c", "x\n");
    source.stage({"a", "b"}, {});
    repo.write("a", "edited\n");
    same(revert(source, {"a"}, false), "restored a; edited 0", "back to what is staged");
    same(read(repo, "a"), "staged\n", "without a commit");
    same(revert(source, {"a", "b"}, true), "deleted a, b; edited 0", "what is staged");
    same(status(repo), "?? c", "is deleted");
    revert(source, {"c"}, false);
    same(status(repo), "", "what isn't too");
}

/// A file where a folder was, and the other way around: git would remove what is in the way without a word.
void testRevertInTheWay() {
    Repo repo{"in the way"};
    auto source = repo.source();
    repo.write("file", "base\n");
    repo.write("folder/file", "base\n");
    repo.commit("Base");
    const auto swap = [&] {
        fs::remove(repo.folder.path / "file");
        fs::remove_all(repo.folder.path / "folder");
        repo.write("file/mine", "x\n");
        repo.write("folder", "x\n");
    };
    swap();
    const std::string why = errorOf([&] { revert(source, {"file", "folder/file"}, false); });
    same(why, "Something else is in the place of these, so they were left as they are:\n  file\n  folder/file",
         "why not");
    same(read(repo, "file/mine") + read(repo, "folder"), "x\nx\n", "what is there stays");
    revert(source, {"file", "folder/file", "file/mine", "folder"}, false);
    same(status(repo) + read(repo, "file") + read(repo, "folder/file"), "base\nbase\n", "asked for all, all is undone");

    swap();
    source.stageAll({});
    check(errorOf([&] { revert(source, {"file"}, true); }).contains("in the place"), "staged, and on the disk");
    fs::remove_all(repo.folder.path / "file");
    check(errorOf([&] { revert(source, {"file"}, true); }).contains("in the place"), "staged alone");
    same(repo.git({"show", ":file/mine"}), "x", "it stays in the index");
    repo.write("file/mine", "x\n");
    revert(source, {"file", "folder/file", "file/mine", "folder"}, true);
    same(status(repo) + read(repo, "file") + read(repo, "folder/file"), "base\nbase\n", "all that is staged");

    // Added as a file, and a folder since.
    repo.write("new", "x\n");
    source.stage({"new"}, {});
    fs::remove(repo.folder.path / "new");
    repo.write("new/mine", "x\n");
    revert(source, {"new"}, true);
    same(status(repo) + read(repo, "new/mine"), "?? new/x\n", "its name doesn't take the folder along");
    revert(source, {"new/mine"}, false);

    // What a link leads to isn't the repository's.
    Folder outside{"outside"};
    std::ofstream{outside.path / "file"} << "x\n";
    fs::remove_all(repo.folder.path / "folder");
    std::error_code ec;
#if defined(_WIN32)
    const auto link = wrap::run({.file = R"(C:\Windows\System32\cmd.exe)",
                                 .arguments = {"/d", "/c", "mklink", "/J", "folder", outside.path.string()},
                                 .folder = repo.folder.path,
                                 .environment = testEnvironment,
                                 .read = {},
                                 .readError = {}},
                                {});
    check(link.exitCode == 0, "a junction: " + link.out + link.err);
#else
    fs::create_directory_symlink(outside.path, repo.folder.path / "folder");
#endif
    std::vector<std::string> paths;
    for (const git::WorkFile& file : source.status({}))
        paths.push_back(file.path);
    (void)errorOf([&] { revert(source, paths, false); });
    check(fs::exists(outside.path / "file"), "a file behind a link stays");
    fs::remove(repo.folder.path / "folder", ec); // else the folder's cleaning goes through it
}

void testRevertOtherRepositories() {
    Repo library{"library"};
    library.write("f", "1\n");
    library.commit("One");
    Repo repo{"revert submodules"};
    auto source = repo.source();
    repo.git({"-c", "protocol.file.allow=always", "submodule", "--quiet", "add", library.folder.path.generic_string(),
              "sub"});
    const fs::path sub = repo.folder.path / "sub";
    same(draw(source.revertPlan({"sub"}, true, {})), "left sub; edited 0", "an added submodule");
    repo.commit("Base");
    runGit(sub, {"commit", "-q", "--allow-empty", "-m", "Work in it"});
    const std::string head = runGit(sub, {"rev-parse", "HEAD"}).out;
    repo.git({"config", "submodule.recurse", "true"});
    same(revert(source, {"sub"}, false), "left sub; edited 0", "a submodule with a commit");
    repo.write("sub/f", "mine\n");
    repo.write(".gitmodules", "");
    revert(source, {".gitmodules"}, false);
    source.stage({"sub"}, {});
    repo.write("sub/f", "mine\n");
    same(revert(source, {"sub"}, true), "left sub; edited 0", "and a staged one");
    check(runGit(sub, {"rev-parse", "HEAD"}).out == head && read(repo, "sub/f") == "mine\n", "the work in it stays");

    runGit(repo.folder.path, {"init", "-q", "-b", "main", "new/nested"});
    repo.write("new/nested/work", "x\n");
    repo.write("new/file", "x\n");
    same(revert(source, {"new/"}, false), "deleted new/file; left new/nested/; edited 0", "a folder with a repository");
    same(revert(source, {"new/nested/"}, false), "left new/nested/; edited 0", "the repository itself");
    same(read(repo, "new/nested/work"), "x\n", "stays");
    check(fs::exists(repo.folder.path / "new/nested/.git"), "whole");
}

void testRevertConflict() {
    Repo repo{"revert conflict"};
    auto source = repo.source();
    startMerge(repo);
    const std::string before = read(repo, "f");
    repo.write("new", "x\n");
    same(revert(source, {"f", "new"}, false), "deleted new; edited 0", "a file in conflict isn't reverted");
    same(revert(source, {"f", "g"}, true), "restored g; edited 0", "in no way");
    same(read(repo, "f") + read(repo, "g"), before + "base\n", "the other one is");
    same(status(repo), "UU f", "the conflict is as it was");
    check(source.info({}).merging, "and the merge goes on");
}

void testRevertNames() {
    Repo repo{"revert names"};
    auto source = repo.source();
    std::vector<std::string> names{"-a", "--all", "a b", "ünï 日本", "[a-z]", "#x", "sp ace/in it", "!not", "'q'"};
#if !defined(_WIN32)
    names.append_range(std::vector<std::string>{":(top)x", "*", "a\nb", "\"", "caf\xE9", "back\\slash"});
#endif
    const auto writeAll = [&](std::string_view text) {
        for (const std::string& name : names) {
#if defined(_WIN32)
            const fs::path file = repo.folder.path / pathOf(name);
#else
            const fs::path file = repo.folder.path / name;
#endif
            fs::create_directories(file.parent_path());
            std::ofstream{file, std::ios::binary} << text;
        }
    };
    const auto each = [&](bool staged, const std::string& what) {
        repo.write("bystander", what);
        repo.write("q", what); // [a-z] would match it
        if (staged) source.stageAll({});
        std::size_t left = names.size() + 2;
        for (const auto& file : source.status({})) {
            if (file.path == "bystander" || file.path == "q") continue;
            revert(source, {file.path}, staged);
            same(source.status({}).size(), --left, std::format("{} {}", what, file.path));
        }
        same(left, 2, what + " all of them");
        same(read(repo, "bystander") + read(repo, "q"), what + what, what + " no other");
    };
    writeAll("x\n");
    each(false, "untracked");
    writeAll("x\n");
    each(true, "added");
    writeAll("x\n");
    repo.commit("Base");
    writeAll("edited\n");
    each(false, "changed");
    writeAll("edited\n");
    each(true, "staged");
}

void testRevertMany() {
    Repo repo{"revert many"};
    auto source = repo.source();
    const auto name = [](int i) {
        return std::format("a folder with a long name/{:02}/and another one/{:04} ü.txt", i % 30, i);
    };
    constexpr int count = 1500; // their names are longer than a command line can be
    for (int i = 0; i < count; ++i)
        repo.write(name(i), "x\n");
    const git::RevertPlan untracked = source.revertPlan({"a folder with a long name/"}, false, {});
    same(untracked.deleted.size(), count, "all of them");
    source.revert(untracked, {});
    check(!fs::exists(repo.folder.path / "a folder with a long name"), "deleted, with their folders");

    for (int i = 0; i < count; ++i)
        repo.write(name(i), "x\n");
    repo.commit("Base");
    std::vector<std::string> names;
    for (int i = 0; i < count; ++i) {
        repo.write(name(i), "y\n");
        names.push_back(name(i));
    }
    revert(source, names, false);
    same(status(repo), "", "restored");
}

void testRevertFailures() {
    Repo repo{"revert failures"};
    auto source = repo.source();
    repo.write("a", "base\n");
    repo.commit("Base");
    repo.write("a", "edited\n");
    repo.write("new", "x\n");
    const git::RevertPlan plan = source.revertPlan({"a"}, false, {});
    const git::RevertPlan both = source.revertPlan({"a", "new"}, false, {});
    source.stage({"a"}, {});
    const git::RevertPlan staged = source.revertPlan({"a"}, true, {});
    repo.write(".git/index.lock", "");
    const std::string locked = errorOf([&] { source.revert(staged, {}); });
    check(locked.starts_with("Unable to create") && locked.contains("Another git process"), "the lock: " + locked);
    fs::remove(repo.folder.path / ".git/index.lock");
    same(status(repo) + "\n" + read(repo, "a"), "M  a\n?? new\nedited\n", "nothing is lost");
    source.unstage({"a"}, {});

    std::stop_source stop;
    stop.request_stop();
    same(errorOf([&] { source.revert(plan, stop.get_token()); }), "Stopped", "not begun once it is to stop");
    same(read(repo, "a"), "edited\n", "so nothing is done");

#if defined(_WIN32)
    { // A program that has the file open keeps it.
        const std::ifstream open{repo.folder.path / "new"};
        const std::string used = errorOf([&] { source.revert(both, {}); });
        check(used.contains("failed to remove new"), "a file in use: " + used);
        same(read(repo, "new") + read(repo, "a"), "x\nedited\n", "the steps after it aren't done");
    }
#endif
    source.revert(both, {});
    same(status(repo), "", "and now it works");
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
    git::GitProgram nobody{repo.folder.path, [] {
                               wrap::Environment environment = testEnvironment;
                               std::erase_if(environment, [](auto& v) { return v.first == "GIT_CONFIG_GLOBAL"; });
                               environment.emplace_back("GIT_CONFIG_GLOBAL", "/dev/null");
                               return environment;
                           }()};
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
    hook(repo, "pre-commit", "sleep 2");
    std::stop_source stop;
    std::atomic<bool> second = false;
    {
        std::jthread first{[&] { source.makeCommit("First", stop.get_token()); }};
        std::this_thread::sleep_for(500ms);
        const std::jthread other{[&] {
            repo.write("b", "1\n");
            source.stageAll({});
            source.makeCommit("Second", {});
            second = true;
        }};
        std::this_thread::sleep_for(300ms);
        check(!second, "the second waits");
        stop.request_stop();
    }
    same(repo.git({"log", "--format=%s"}), "Second\nFirst", "both, one after the other");

    hook(repo, "pre-commit", "sleep 2; echo no; exit 1");
    repo.write("a", "2\n");
    source.stageAll({});
    stop = std::stop_source{};
    const std::jthread lost{[&] { (void)errorOf([&] { source.makeCommit("Kept", stop.get_token()); }); }};
    std::this_thread::sleep_for(500ms);
    stop.request_stop();
    bool waited = false;
    same(source.finish([&] { waited = true; }), "no\n\nThe message was:\n\nKept", "what failed, with the message");
    check(waited, "it was waited for");
}

} // namespace

int main() {
    testFailureText();
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {{"run to end", testRunToEnd},
                                                             {"stage", testStage},
                                                             {"names", testStageNames},
                                                             {"conflict", testStageConflict},
                                                             {"commit", testCommit},
                                                             {"hooks", testHooks},
                                                             {"finishing", testFinishing},
                                                             {"revert what isn't staged", testRevertNotStaged},
                                                             {"revert what is staged", testRevertStaged},
                                                             {"revert without a commit", testRevertWithoutCommit},
                                                             {"revert with something in the way", testRevertInTheWay},
                                                             {"revert other repositories", testRevertOtherRepositories},
                                                             {"revert in a merge", testRevertConflict},
                                                             {"revert odd names", testRevertNames},
                                                             {"revert many", testRevertMany},
                                                             {"a revert that fails", testRevertFailures}};
    return runTests(tests);
}
