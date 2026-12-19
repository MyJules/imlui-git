// Reverting files through the git program, over repositories made here: what isn't asked about has to survive.
import std;

import git.disk;
import git.git_program;
import git.types;
import git_testing;
import wrap.process;

namespace {

namespace fs = std::filesystem;
using namespace git_testing;
using git::Change;

/// What it does with each file: "+" for one with changes in the other section too.
std::string draw(const git::RevertPlan& plan) {
    constexpr std::array ways{"back", "gone", "unstaged", "left"};
    std::string out;
    for (const git::RevertFile& file : plan.files)
        out += std::format("{}{} {}{}{}", out.empty() ? "" : "; ", ways[static_cast<std::size_t>(file.way)], file.path,
                           file.both ? "+" : "", file.why.empty() ? "" : ": " + file.why);
    return out;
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
    same(revert(source, {"both"}, false), "back both+", "a file with a staged part");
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
    same(revert(source, {"new"}, false), "gone new", "an untracked file");
    same(read(repo, "new") + read(repo, "folder/a"), "(none)x\n", "is deleted alone");
    const git::RevertPlan plan = source.revertPlan({"folder/"}, false, {});
    same(draw(plan), "gone folder/a; gone folder/empties/d; gone folder/in/b", "a folder's files");
    repo.write("folder/later", "x\n");
    source.revert(plan, {});
    check(!fs::exists(repo.folder.path / "folder/a") && !fs::exists(repo.folder.path / "folder/empties"), "deleted");
    same(read(repo, "folder/later") + read(repo, "folder/in/c.log"), "x\nx\n",
         "but not one that came after the question, nor an ignored one");
    same(revert(source, {"top.log", "both", "never was"}, false), "", "ignored, unchanged, unknown: nothing");
    same(read(repo, "top.log"), "x\n", "an ignored file stays");
    revert(source, {"folder/later"}, false);
    fs::remove(repo.folder.path / "folder/in/c.log");

    // Only named to git: there is no version of it.
    repo.write("intent", "x\n");
    repo.git({"add", "-N", "intent"});
    same(revert(source, {"intent"}, false), "gone intent", "a file that is added without its text");
    same(status(repo), "M  both", "is gone from the index too");

    // What is another thing by now than was asked about.
    repo.write("new", "x\n");
    repo.write("other", "edited\n");
    const git::RevertPlan old = source.revertPlan({"new", "other"}, false, {});
    source.stage({"new", "other"}, {});
    same(errorOf([&] { source.revert(old, {}); }),
         "0 of 2 files were reverted.\n\nChanged since the question, so left alone:\n  other\n  new", "that is said");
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
    same(revert(source, {"changed"}, true), "back changed", "a changed file");
    same(read(repo, "changed"), base, "is as it was committed");
    same(revert(source, {"both"}, true), "back both+", "with its changes that aren't staged");
    same(read(repo, "both"), base, "too");
    same(revert(source, {"new/file"}, true), "gone new/file+", "an added file");
    check(!fs::exists(repo.folder.path / "new"), "is deleted, with its folder");
    same(revert(source, {"gone"}, true), "back gone", "a deleted file");
    same(read(repo, "gone"), base, "returns");
    same(status(repo), " M bystander", "nothing else changed");

    fs::create_directories(repo.folder.path / "moved");
    fs::rename(repo.folder.path / "old name", repo.folder.path / "moved/new name");
    source.stage({"old name", "moved/new name"}, {});
    repo.write("moved/new name", "edited\n");
    same(revert(source, {"moved/new name", "old name"}, true), "gone moved/new name+; back old name", "a rename");
    same(read(repo, "old name"), base, "is undone there");
    check(!fs::exists(repo.folder.path / "moved"), "and here");

    // Out of the index, but still on the disk.
    repo.git({"rm", "-q", "--cached", "untracked again", "secret.log"});
    repo.write("untracked again", "edited\n");
    repo.write("secret.log", "edited\n");
    same(revert(source, {"untracked again"}, true), "back untracked again+", "its text is told of");
    same(read(repo, "untracked again"), base, "and replaced");
    same(revert(source, {"secret.log"}, true), "unstaged secret.log", "an ignored file");
    same(read(repo, "secret.log"), "edited\n", "isn't overwritten");
    repo.git({"restore", "secret.log"});
    repo.write("build.log", "x\n");
    repo.git({"add", "-f", "build.log"});
    same(revert(source, {"build.log"}, true), "unstaged build.log", "nor deleted");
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
    same(revert(source, {"a"}, false), "back a+", "back to what is staged");
    same(read(repo, "a"), "staged\n", "without a commit");
    same(revert(source, {"a", "b"}, true), "gone a; gone b", "what is staged");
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
    const std::string way = ": something else is in its place";
    same(revert(source, {"file", "folder/file"}, false), "left file" + way + "; left folder/file" + way, "left alone");
    same(read(repo, "file/mine") + read(repo, "folder"), "x\nx\n", "with what is there");
    revert(source, {"file", "folder/file", "file/mine", "folder"}, false);
    same(status(repo) + read(repo, "file") + read(repo, "folder/file"), "base\nbase\n", "asked for all, all is undone");

    swap();
    source.stageAll({});
    const std::string staged = ": something else is staged in its place";
    same(revert(source, {"file"}, true), "left file" + way, "staged, and on the disk");
    fs::remove_all(repo.folder.path / "file");
    same(revert(source, {"file"}, true), "left file" + staged, "staged alone");
    fs::remove(repo.folder.path / "folder");
    same(revert(source, {"folder/file"}, true), "left folder/file" + staged, "a folder of it staged as a file");
    repo.write("folder", "x\n");
    repo.write("file/mine", "x\n");
    source.unstage({"file/mine"}, {});
    same(revert(source, {"file"}, true), "left file" + way, "only on the disk");
    source.stageAll({});
    same(revert(source, {"folder"}, true), "gone folder", "a file where a folder was");
    same(status(repo), "D  file\nA  file/mine\nD  folder/file", "what was staged in that folder isn't touched");
    source.stageAll({});
    revert(source, {"file", "folder/file", "file/mine"}, true);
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
                                 .environment = testEnvironment},
                                {});
    check(link.exitCode == 0, "a junction: " + link.out + link.err);
#else
    fs::create_directory_symlink(outside.path, repo.folder.path / "folder");
#endif
    std::vector<std::string> paths;
    for (const git::WorkFile& file : source.status({}))
        paths.push_back(file.path);
    const std::string links = revert(source, paths, false);
#if defined(_WIN32) // git looks into a junction
    same(links, "left folder/file: something else is in its place", "a link is left alone");
#else
    same(links, "back folder/file; gone folder", "a link is a file itself");
#endif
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
    same(draw(source.revertPlan({"sub"}, true, {})), "left sub: a submodule", "an added submodule");
    repo.commit("Base");
    runGit(sub, {"commit", "-q", "--allow-empty", "-m", "Work in it"});
    const std::string head = runGit(sub, {"rev-parse", "HEAD"}).out;
    repo.git({"config", "submodule.recurse", "true"});
    same(revert(source, {"sub"}, false), "left sub: a submodule", "a submodule with a commit");
    repo.write("sub/f", "mine\n");
    repo.write(".gitmodules", "");
    revert(source, {".gitmodules"}, false);
    source.stage({"sub"}, {});
    repo.write("sub/f", "mine\n");
    same(revert(source, {"sub"}, true), "left sub: a submodule", "and a staged one");
    check(runGit(sub, {"rev-parse", "HEAD"}).out == head && read(repo, "sub/f") == "mine\n", "the work in it stays");

    runGit(repo.folder.path, {"init", "-q", "-b", "main", "new/nested"});
    repo.write("new/nested/work", "x\n");
    repo.write("new/file", "x\n");
    same(revert(source, {"new/"}, false), "gone new/file; left new/nested/: another repository",
         "a folder with a repository");
    same(revert(source, {"new/nested/"}, false), "left new/nested/: another repository", "the repository itself");
    same(read(repo, "new/nested/work"), "x\n", "stays");
    check(fs::exists(repo.folder.path / "new/nested/.git"), "whole");
}

void testRevertConflict() {
    Repo repo{"revert conflict"};
    auto source = repo.source();
    startMerge(repo);
    const std::string before = read(repo, "f");
    repo.write("new", "x\n");
    same(revert(source, {"f", "new"}, false), "left f: in conflict; gone new", "a file in conflict isn't reverted");
    same(revert(source, {"f", "g"}, true), "back g; left f: in conflict", "in no way");
    same(read(repo, "f") + read(repo, "g"), before + "base\n", "the other one is");
    same(status(repo), "UU f", "the conflict is as it was");
    check(source.info({}).merging, "and the merge goes on");
}

void testRevertNames() {
    Repo repo{"revert names"};
    auto source = repo.source();
    std::vector<std::string> names{"-a", "--all", "a b", "ünï 日本", "[a-z]", "#x", "sp ace/in it", "!not", "'q'"};
#if !defined(_WIN32)
    names.append_range(std::vector<std::string>{":(top)x", "*", "a\nb", "\"", "caf\xE9", "caf\xE8", "back\\slash"});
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
        const std::vector<git::WorkFile> files = source.status({});
        same(files.size(), names.size() + 2, what);
        std::size_t left = files.size();
        for (const auto& file : files) {
            if (file.path == "bystander" || file.path == "q") continue;
            source.revert(source.revertPlan({file.path}, staged, {}), {});
            if (read(repo, "bystander") + read(repo, "q") != what + what) check(false, "only " + file.path);
            --left;
        }
        same(left, 2, what + " each alone");
        same(source.status({}).size(), 2, what + " all of them");
        same(read(repo, "bystander") + read(repo, "q"), what + what, what + " no other");
    };
    writeAll("x\n");
    each(false, "untracked");
    writeAll("x\n");
    repo.commit("Base");
    writeAll("edited\n");
    each(true, "staged");
}

void testRevertMany() {
    Repo repo{"revert many"};
    auto source = repo.source();
    const auto name = [](int i) {
        return std::format("a folder with a long name/{:02}/and another one/{:04} ü.txt", i % 30, i);
    };
    constexpr int count = 800; // their names are longer than a command line can be
    for (int i = 0; i < count; ++i)
        repo.write(name(i), "x\n");
    const git::RevertPlan untracked = source.revertPlan({"a folder with a long name/"}, false, {});
    same(untracked.files.size(), count, "all of them");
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

    // Staged deletions in a deep folder: their names fit on a command line, but not each with all its folders.
    const auto deep = [](int i) {
        return std::format("first level/second level/third level/fourth level/fifth level/sixth level/{:03} with a "
                           "long name.txt",
                           i);
    };
    constexpr int deleted = 150;
    std::vector<std::string> gone;
    for (int i = 0; i < deleted; ++i) {
        repo.write(deep(i), "x\n");
        gone.push_back(deep(i));
    }
    repo.commit("Deep");
    repo.git({"rm", "-q", "-r", "first level"});
    const git::RevertPlan staged = source.revertPlan(gone, true, {});
    check(staged.files.size() == deleted &&
              std::ranges::all_of(staged.files,
                                  [](const git::RevertFile& file) { return file.way == git::RevertWay::Restore; }),
          "all of them come back: " + draw(staged).substr(0, 200));
    source.revert(staged, {});
    same(status(repo), "", "staged deletions in a deep folder are reverted");
}

void testRevertFailures() {
    Repo repo{"revert failures"};
    auto source = repo.source();
    repo.write("a", "base\n");
    repo.write("b", "base\n");
    repo.commit("Base");
    repo.write("a", "edited\n");
    repo.write("b", "edited\n");
    for (int i = 0; i < 400; ++i) // more than one call of git
        repo.write(std::format("n/{:080}", i), "x");
    const git::RevertPlan plan = source.revertPlan({"a", "b", "n/"}, false, {});
    repo.write(".git/index.lock", "");
    const std::string locked = errorOf([&] { source.revert(plan, {}); });
    check(locked.starts_with("Unable to create") && locked.contains("Another git process"), "the lock: " + locked);
    fs::remove(repo.folder.path / ".git/index.lock");
    check(source.revertPlan({"a", "b", "n/"}, false, {}) == plan, "nothing is begun without the index");

    std::stop_source stop;
    stop.request_stop();
    same(errorOf([&] { source.revert(plan, stop.get_token()); }), "Stopped", "not begun once it is to stop");
    same(read(repo, "a"), "edited\n", "so nothing is done");

#if defined(_WIN32)
    { // A program that has a file open keeps it.
        const std::string name = std::format("n/{:080}", 5);
        const std::ifstream open{repo.folder.path / name}, other{repo.folder.path / "a"};
        const std::string used = errorOf([&] { source.revert(plan, {}); });
        check(used.starts_with("400 of 402 files were reverted.\n\nNot reverted:\n  " + name + "\n  a\n\n"), used);
        check(used.contains("failed to remove n/") && used.contains("unable to unlink old 'a'"), "why: " + used);
    }
    same(status(repo), " M a\n?? n/", "the rest is done");
#endif
}

/// Work that git doesn't tell of, or only when asked again.
void testRevertOthersWork() {
    Repo repo{"others' work"};
    auto source = repo.source();
    const auto alone = [](const git::RevertPlan& plan, std::string_view why) {
        check(!plan.files.empty(), "asked about");
        for (const git::RevertFile& file : plan.files)
            same(draw({.staged = plan.staged, .files = {file}}), std::format("left {}: {}", file.path, why),
                 "left alone");
    };
    const auto all = [&](bool staged) {
        std::vector<std::string> paths;
        for (const git::WorkFile& file : source.status({}))
            if (staged ? file.staged : file.unstaged) paths.append_range(std::array{file.path, file.oldPath});
        const git::RevertPlan plan = source.revertPlan(paths, staged, {});
        source.revert(plan, {});
        return plan;
    };
    repo.write(".gitignore", "*.log\n");
    for (const char* name : {"a", "d", "lib/a", "lib/gone", "empty", "hidden", "skipped", "readme.md"})
        repo.write(name, std::string_view{name} == "empty" ? "" : "base\n");
    repo.commit("Base");

    // A folder that became a repository of its own.
    runGit(repo.folder.path, {"init", "-q", "lib"});
    repo.git({"rm", "-r", "-q", "--cached", "lib"});
    repo.write("lib/a", "WORK\n");
    alone(all(true), "in another repository");
    repo.git({"reset", "-q"});
    fs::remove(repo.folder.path / "lib/gone");
    alone(all(false), "in another repository");
    same(read(repo, "lib/a") + read(repo, "lib/gone"), "WORK\n(none)", "a repository in the place of a folder");
    for (const auto& entry : fs::recursive_directory_iterator{repo.folder.path / "lib/.git"})
        fs::permissions(entry, fs::perms::owner_write, fs::perm_options::add);
    fs::remove_all(repo.folder.path / "lib/.git");
    repo.git({"restore", "."});
    repo.write("lib/.git", "gitdir: C:/gone/.git/worktrees/lib\n");
    repo.write("lib/a", "WORK\n");
    alone(all(false), "in another repository");
    fs::remove(repo.folder.path / "lib/.git");
    repo.git({"restore", "."});
    runGit(repo.folder.path, {"init", "-q", "--bare", "up.git"});
    alone(all(false), "in another repository");
    same(runGit(repo.folder.path, {"ls-remote", "./up.git"}).exitCode, 0, "a bare repository");
    fs::remove_all(repo.folder.path / "up.git");

    // Edited between the question and the answer.
    repo.write("a", "staged\n");
    repo.git({"rm", "-q", "d"});
    repo.git({"add", "a"});
    const git::RevertPlan plan = source.revertPlan({"a", "d"}, true, {});
    repo.write("a", "later\n"); // as long as the text was, and a moment later
    repo.write("d", "WORK\n");
    same(errorOf([&] { source.revert(plan, {}); }),
         "0 of 2 files were reverted.\n\nChanged since the question, so left alone:\n  a\n  d", "changed since");
    same(read(repo, "a") + read(repo, "d"), "later\nWORK\n", "and kept");
    same(draw(source.revertPlan({"d"}, true, {})), "back d+", "asked again, it is there");
    repo.git({"reset", "-q", "--hard"});
    // The list is older than the file.
    same(draw(source.revertPlan({"d"}, false, {})), "", "not deleted any more");
    repo.write("d", "WORK\n");
    const git::RevertPlan there = source.revertPlan({"d"}, false, {});
    check(there.files.size() == 1 && there.files[0].there && there.files[0].change == Change::Modified, "but changed");
    repo.git({"restore", "."});

    // Edits git was told not to look for.
    repo.write("hidden", "staged\n");
    repo.write("skipped", "staged\n");
    source.stageAll({});
    repo.git({"update-index", "--assume-unchanged", "hidden"});
    repo.git({"update-index", "--skip-worktree", "skipped"});
    repo.write("hidden", "WORK\n");
    repo.write("skipped", "WORK\n");
    alone(all(true), "git is told not to look at it");
    same(read(repo, "hidden") + read(repo, "skipped"), "WORK\nWORK\n", "hidden edits");
    check(repo.git({"ls-files", "-v"}).contains("h hidden") && repo.git({"ls-files", "-v"}).contains("S skipped"),
          "still");
    repo.git({"update-index", "--no-assume-unchanged", "hidden"});
    repo.git({"update-index", "--no-skip-worktree", "skipped"});
    repo.git({"reset", "-q", "--hard"});

    // git says more than was asked.
    repo.git({"config", "core.fsyncMethod", "foo"});
    for (const char* name : {"a.log", "b.log"})
        repo.write(name, "PRECIOUS\n");
    repo.git({"add", "-f", "a.log", "b.log"});
    same(draw(all(true)), "unstaged a.log; unstaged b.log", "ignored files, though git warns");
    same(read(repo, "a.log") + read(repo, "b.log"), "PRECIOUS\nPRECIOUS\n", "stay");
    repo.git({"config", "--unset", "core.fsyncMethod"});

    // Only named to git.
    repo.write("i", "x\n");
    repo.git({"add", "-N", "-f", "i", "a.log"});
    fs::remove(repo.folder.path / "i");
    fs::remove(repo.folder.path / "empty");
    same(draw(all(false)), "unstaged a.log; back empty; unstaged i", "a file that was only named, and an empty one");
    same(read(repo, "i") + read(repo, "empty"), "(none)", "only that one comes back");
    same(status(repo), "", "and the other is forgotten");

    // Renamed, and the old name used again; or renamed to a name that is ignored.
    repo.git({"mv", "a", "new"});
    repo.write("a", "WORK\n");
    same(draw(source.revertPlan({"new", "a"}, true, {})), "back a+; gone new", "the old name is there again");
    fs::remove(repo.folder.path / "a");
    repo.git({"mv", "new", "a2.log"});
    same(draw(all(true)), "back a; unstaged a2.log", "the old name alone");
    check(fs::exists(repo.folder.path / "a2.log"), "the ignored one stays");
    repo.git({"reset", "-q", "--hard"});
}

#if defined(_WIN32)
/// Names this system takes for others.
void testRevertWindowsNames() {
    Repo repo{"windows' names"};
    auto source = repo.source();
    repo.git({"config", "core.ignorecase", "true"});
    repo.git({"config", "core.longpaths", "true"});
    repo.write(".gitignore", "*.log\n");
    repo.write("readme.md", "base\n");
    repo.write("foo", "base\n");
    repo.commit("Base");

    repo.git({"rm", "-q", "readme.md"});
    repo.write("README.md", "WORK\n");
    const std::string other = "left readme.md: a file has its name in other letters";
    same(revert(source, {"readme.md"}, true), other, "a new file of that name in other letters");
    repo.git({"add", "README.md"});
    repo.write("README.md", "MORE WORK\n");
    same(revert(source, {"readme.md"}, true), other, "staged too");
    same(read(repo, "README.md"), "MORE WORK\n", "stays");
    repo.git({"reset", "-q", "--hard"});
    fs::remove(repo.folder.path / "README.md");
    repo.git({"restore", "."});
    repo.git({"mv", "readme.md", "README.md"});
    revert(source, {"README.md", "readme.md"}, true);
    same(status(repo) + read(repo, "readme.md"), "base\n", "a rename to other letters is undone");
    same(fs::canonical(repo.folder.path / "README.md").filename().string(), "readme.md", "on the disk too");

    const git::Disk disk{repo.folder.path};
    repo.write("foo", "WORK\n");
    std::ofstream{disk.pathTo("foo.")} << "x\n";
    same(revert(source, {"foo."}, false), "left foo.: Windows can't name it", "a name that ends with a dot");
    same(read(repo, "foo"), "WORK\n", "isn't that without it");
    fs::remove(disk.pathTo("foo."));

    std::string deep;
    for (int i = 0; i < 6; ++i)
        deep += std::string(50, static_cast<char>('a' + i)) + "/";
    fs::create_directories(disk.pathTo(deep));
    const auto write = [&](const std::string& name, std::string_view text) {
        std::ofstream{disk.pathTo(deep + name)} << text;
    };
    write("new", "x\n");
    write("t.log", "base\n");
    repo.git({"add", "-f", deep + "t.log"});
    repo.git({"commit", "-q", "-m", "Deep"});
    repo.git({"rm", "-q", "--cached", deep + "t.log"});
    write("t.log", "PRECIOUS\n");
    same(revert(source, {deep + "t.log"}, true), "unstaged " + deep + "t.log", "an ignored file at a long path");
    same(fs::file_size(disk.pathTo(deep + "t.log")), 10, "stays");
    same(revert(source, {deep + "new"}, false), "gone " + deep + "new", "an untracked one");
    check(!fs::exists(disk.pathTo(deep + "new")), "is deleted");
    fs::remove_all(disk.pathTo(std::string(50, 'a')));
}
#endif

} // namespace

int main() {
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {{"what isn't staged", testRevertNotStaged},
                                                             {"what is staged", testRevertStaged},
                                                             {"without a commit", testRevertWithoutCommit},
                                                             {"something in the way", testRevertInTheWay},
                                                             {"other repositories", testRevertOtherRepositories},
                                                             {"in a merge", testRevertConflict},
                                                             {"odd names", testRevertNames},
                                                             {"many", testRevertMany},
                                                             {"failures", testRevertFailures},
#if defined(_WIN32)
                                                             {"Windows' names", testRevertWindowsNames},
#endif
                                                             {"others' work", testRevertOthersWork}};
    return runTests(tests);
}
