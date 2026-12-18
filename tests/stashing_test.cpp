// Stashes: putting changes aside, looking at them and bringing them back.
import std;

import git.git_program;
import git.types;
import git_testing;
import wrap.process;

namespace {

namespace fs = std::filesystem;
using namespace git_testing;

std::vector<git::Commit> stashes(git::GitProgram& source) {
    git::LogQuery query;
    query.stashes = true;
    return source.log(query, {});
}

std::string stash(git::GitProgram& source, const std::string& message, bool untracked = false) {
    return errorOf([&] { source.stash({git::StashPart::Everything, {}, untracked, message}, {}); });
}

/// What bringing the newest stash back comes to: the files in conflict, or the error.
std::string unstash(git::GitProgram& source, bool keep = false) {
    std::string out;
    const std::string id = stashes(source).at(0).id;
    const std::string error = errorOf([&] {
        for (const std::string& path : source.unstash(id, keep, {}).conflicts)
            out += path + " ";
    });
    return out + error;
}

std::string stashStaged(git::GitProgram& source, const std::string& message = {}) {
    return errorOf([&] { source.stash({git::StashPart::Staged, {}, false, message}, {}); });
}
std::string stashFile(git::GitProgram& source, const std::string& path, const std::string& message = {}) {
    return errorOf([&] { source.stash({git::StashPart::File, path, false, message}, {}); });
}

using Files = std::map<std::string, std::string>; ///< by path

/// What there is of each path: its changes, its entry in the index and its bytes on the disk. Not of the `without`
/// ones.
Files all(Repo& repo, const std::set<std::string>& without = {}) {
    Files out;
    const auto each = [&](const std::string& text, auto take) {
        for (const auto part : std::views::split(text, '\0'))
            if (!part.empty()) take(std::string{std::string_view{part}});
    };
    each(repo.git({"ls-files", "--stage", "-z"}), [&](const std::string& entry) {
        const std::size_t tab = entry.find('\t');
        out[entry.substr(tab + 1)] += entry.substr(0, tab);
    });
    each(repo.git({"status", "--porcelain=v2", "-z", "--no-renames", "--untracked-files=all", "--ignored"}),
         [&](const std::string& entry) {
             std::size_t at = 2; // of the path: `? path`, or `1 ` and seven more words
             for (int words = entry.starts_with("1 ") ? 7 : 0; words > 0; --words)
                 at = entry.find(' ', at) + 1;
             out[entry.substr(at)] += " " + entry.substr(0, at);
         });
    for (auto file = fs::recursive_directory_iterator{repo.folder.path}; file != fs::recursive_directory_iterator{};
         ++file) {
        if (file->path().filename() == ".git") {
            file.disable_recursion_pending();
            continue;
        }
        const std::u8string name = fs::relative(file->path(), repo.folder.path).generic_u8string();
        const std::string path{name.begin(), name.end()};
        if (!fs::is_directory(file->symlink_status())) out[path] += "\n" + read(repo, path);
    }
    for (const std::string& path : without)
        out.erase(path);
    return out;
}

void sameFiles(const Files& got, const Files& wanted, std::string_view what,
               std::source_location where = std::source_location::current()) {
    std::string other;
    for (const auto& [one, two] : {std::pair{&got, &wanted}, {&wanted, &got}})
        for (const auto& [path, is] : *one)
            if (const auto found = two->find(path); found == two->end() || found->second != is)
                other += std::format("\n<{}:{}>", path, is);
    same(other, "", what, where);
}

/// Stashes the file and brings it back: nothing else may change, neither then nor after.
void fileThereAndBack(Repo& repo, git::GitProgram& source, const std::string& path, const std::string& files,
                      const std::string& oldPath = {}, std::source_location where = std::source_location::current()) {
    const std::set<std::string> own{path, oldPath};
    const Files before = all(repo);
    Files others = before;
    std::erase_if(others, [&](const auto& file) { return own.contains(file.first); });
    same(stashFile(source, path), "", path + " is stashed", where);
    sameFiles(all(repo, own), others, "beside " + path + " all is as it was", where);
    same(repo.git({"--literal-pathspecs", "status", "--short", "--", path, oldPath.empty() ? path : oldPath}), "",
         path + " is as committed", where);
    same(draw(source.commit(stashes(source).at(0).id, {}).files), files, "what is in the stash", where);
    same(unstash(source), "", path + " comes back", where);
    sameFiles(all(repo), before, path + " is as it was", where);
    same(stashes(source).size(), 0uz, "and the stash is gone", where);
}

/// A file of each kind of change, staged, not staged or both.
void changeAll(Repo& repo) {
    repo.write("keep", "1\n");
    for (const char* name : {"staged", "unstaged", "both", "undone", "deleted", "gone", "staged-gone", "[ab]", "a"})
        repo.write(name, lines(1, 20));
    repo.write("from/old", lines(30, 60));
    repo.write("from/old2", lines(70, 99));
    repo.write("bin", std::string{"\0\1\2\n", 4});
    repo.write("bin2", std::string{"\0\1\2\n", 4});
    repo.commit("First");

    repo.write("staged", "0\n" + lines(1, 20));
    repo.write("both", "0\n" + lines(1, 20));
    repo.write("undone", "0\n" + lines(1, 20));
    repo.write("staged-gone", "0\n" + lines(1, 20));
    repo.write("added", "1\n");
    repo.write("dir/added too", "1\n");
    repo.write("bin", std::string{"\0\1\3\n", 4});
    repo.git({"add", "staged", "both", "undone", "staged-gone", "added", "dir", "bin"});
    repo.git({"rm", "-q", "deleted"});
    fs::create_directories(repo.folder.path / "to");
    repo.git({"mv", "from/old", "to/new"});
    repo.git({"mv", "from/old2", "to/new2"});

    repo.write("unstaged", lines(1, 19));
    repo.write("both", "0\n" + lines(1, 20) + "end\n");
    repo.write("undone", lines(1, 20));
    repo.write("dir/added too", "1\n2\n");
    repo.write("to/new2", lines(70, 99) + "end\n");
    repo.write("bin2", std::string{"\0\1\4\n", 4});
    repo.write("[ab]", "brackets\n");
    repo.write("a", "another\n");
    fs::remove(repo.folder.path / "gone");
    fs::remove(repo.folder.path / "staged-gone");
    repo.write("new", "untracked\n");
    repo.write("folder/sub/żółć ü [x].txt", "untracked\n");
    repo.write("folder/other", "untracked\n");
    repo.write("named", "only its name\n");
    repo.git({"add", "--intent-to-add", "named"});
}

void testOneFile() {
    Repo repo{"stash a file żółć"};
    auto source = repo.source();
    changeAll(repo);
    fileThereAndBack(repo, source, "staged", "M staged +1 -0\n");
    fileThereAndBack(repo, source, "unstaged", "M unstaged +0 -1\n");
    fileThereAndBack(repo, source, "both", "M both +2 -0\n");
    fileThereAndBack(repo, source, "undone", "");
    fileThereAndBack(repo, source, "added", "A added +1 -0\n");
    fileThereAndBack(repo, source, "dir/added too", "A dir/added too +2 -0\n");
    fileThereAndBack(repo, source, "deleted", "D deleted +0 -20\n");
    fileThereAndBack(repo, source, "gone", "D gone +0 -20\n");
    fileThereAndBack(repo, source, "staged-gone", "D staged-gone +0 -20\n");
    fileThereAndBack(repo, source, "to/new", "R to/new < from/old +0 -0\n", "from/old");
    fileThereAndBack(repo, source, "to/new2", "R to/new2 < from/old2 +1 -0\n", "from/old2");
    fileThereAndBack(repo, source, "bin", "M bin +0 -0 binary\n");
    fileThereAndBack(repo, source, "bin2", "M bin2 +0 -0 binary\n");
    fileThereAndBack(repo, source, "[ab]", "M [ab] +1 -20\n");
    fileThereAndBack(repo, source, "new", "A new +1 -0\n");
    fileThereAndBack(repo, source, "folder/sub/żółć ü [x].txt", "A folder/sub/żółć ü [x].txt +1 -0\n");

    // A name alone isn't brought back as one, as the stash has no place for that.
    const auto others = all(repo, {"named"});
    same(stashFile(source, "named", "Its name"), "", "a file git knows the name of");
    same(read(repo, "named"), "(none)", "is stashed");
    same(subjects(stashes(source)), "On main: Its name", "with a message");
    same(unstash(source), "", "and comes back");
    same(repo.git({"status", "--short", "named"}) + read(repo, "named"), "?? namedonly its name\n", "untracked");
    sameFiles(all(repo, {"named"}), others, "beside the others");

    // A folder, as untracked files are shown when there are many.
    const auto before = all(repo);
    same(stashFile(source, "folder/"), "", "a folder");
    check(!fs::exists(repo.folder.path / "folder") && status(repo).contains("?? new"), "is gone, and nothing else");
    same(unstash(source), "", "it comes back");
    sameFiles(all(repo), before, "whole");

    same(stashFile(source, "keep"), "There is nothing of keep to stash", "a file that isn't changed");
    same(stashFile(source, "*"), "There is nothing of * to stash", "no pattern");
    same(stashes(source).size(), 0uz, "no stash of it");
    sameFiles(all(repo), before, "nothing happened");
    for (const auto& entry : fs::directory_iterator{repo.folder.path / ".git"})
        check(!entry.path().filename().string().starts_with("imlui_git"), "nothing is left in .git");
}

/// What was staged of it comes back beside what is staged then, and not over it.
void testFileBesideOthers() {
    Repo repo{"stash beside"};
    auto source = repo.source();
    repo.write("a", lines(1, 20));
    repo.write("b", lines(1, 20));
    repo.commit("First");
    repo.write("a", "staged\n" + lines(1, 20));
    repo.git({"add", "a"});
    repo.write("a", "staged\n" + lines(1, 20) + "not\n");
    same(stashFile(source, "a"), "", "stashed");
    repo.write("a", lines(1, 9) + "mine\n" + lines(10, 20));
    repo.git({"add", "a"});
    repo.write("b", "b\n");
    same(unstash(source), "", "back into a file with something staged");
    same(read(repo, "a"), "staged\n" + lines(1, 9) + "mine\n" + lines(10, 20) + "not\n", "both are there");
    same(repo.git({"show", ":a"}), lines(1, 9) + "mine\n" + lines(10, 19) + "line 20", "what is staged stays so");
    same(read(repo, "b"), "b\n", "and so does another file");

    // All the others of a folder are moved meanwhile.
    Repo moved{"stash moved"};
    auto there = moved.source();
    for (const char* name : {"old/1", "old/2", "old/3"})
        moved.write(name, std::format("{}\n{}", name, lines(1, 20)));
    moved.commit("First");
    moved.write("old/new", "new\n");
    moved.git({"add", "-A"});
    same(stashFile(there, "old/new"), "", "a new file");
    fs::create_directories(moved.folder.path / "deep");
    for (const char* name : {"1", "2", "3"})
        moved.git({"mv", std::format("old/{}", name), "deep"});
    const std::string before = status(moved);
    same(unstash(there), "", "comes back without a conflict");
    same(status(moved), before + "\nA  old/new", "where it was");
}

void testStaged() {
    Repo repo{"stash what is staged"};
    auto source = repo.source();
    changeAll(repo);
    const auto start = all(repo);
    const std::string refused = "What is staged can't be stashed alone:\n";
    const std::string mixed = ": what isn't staged of it can't be told apart from what is";
    same(stashStaged(source),
         refused + "  dir/added too" + mixed + "\n  staged-gone" + mixed + "\n  to/new2" + mixed + "\n  undone" + mixed,
         "those changed since in another way than their text, or back");
    sameFiles(all(repo), start, "nothing happened");
    same(stashes(source).size(), 0uz, "no stash");
    repo.git({"add", "dir", "staged-gone", "to", "undone"});

    const std::set<std::string> part{"staged",  "both",    "added",       "dir",       "dir/added too",
                                     "bin",     "deleted", "staged-gone", "to",        "to/new",
                                     "to/new2", "from",    "from/old",    "from/old2", "undone"};
    const auto before = all(repo), others = all(repo, part);
    same(stashStaged(source, "Żółty"), "", "stashed");
    sameFiles(all(repo, part), others, "what isn't staged is as it was");
    same(repo.git({"diff", "--cached", "--name-only"}), "", "nothing is staged");
    same(read(repo, "both"), lines(1, 20) + "end\n", "only what wasn't staged of this one");
    same(repo.git({"show", ":both"}), lines(1, 19) + "line 20", "which still isn't");
    same(read(repo, "staged") + read(repo, "added") + read(repo, "deleted"), lines(1, 20) + "(none)" + lines(1, 20),
         "the others are as committed");
    same(subjects(stashes(source)), "On main: Żółty", "the message");
    same(draw(source.commit(stashes(source).at(0).id, {}).files),
         "A added +1 -0\nM bin +0 -0 binary\nM both +1 -0\nD deleted +0 -20\nA dir/added too +2 -0\n"
         "M staged +1 -0\nD staged-gone +0 -20\nR to/new < from/old +0 -0\nR to/new2 < from/old2 +1 -0\n",
         "what is in it");
    same(unstash(source), "", "it comes back");
    sameFiles(all(repo), before, "all is as it was");

    // With the rest committed first.
    same(stashStaged(source), "", "again");
    repo.commit("The rest");
    same(unstash(source), "", "it comes back on another commit");
    same(read(repo, "both"), "0\n" + lines(1, 20) + "end\n", "with both changes");
    check(status(repo).contains("A  added\n") && status(repo).contains("M  both"), "staged: " + status(repo));

    repo.git({"reset", "-q", "--hard"});
    same(stashStaged(source), "Nothing is staged", "nothing is");
    repo.write("a", "unstaged\n");
    same(stashStaged(source), "Nothing is staged", "only something else");
}

/// Staged and unstaged changes of one file that touch, or look the same.
void testSameLines() {
    Repo repo{"stash same lines"};
    auto source = repo.source();
    repo.write("a", lines(1, 9));
    repo.write("other", "1\n");
    repo.commit("First");
    repo.write("other", "2\n");
    repo.git({"add", "other"});
    const auto refused = [&](const std::string& staged, const std::string& disk, std::string_view what) {
        repo.write("a", staged);
        repo.git({"add", "a"});
        repo.write("a", disk);
        const auto before = all(repo);
        same(stashStaged(source),
             "What is staged can't be stashed alone:\n  a: what isn't staged of it can't be told apart from what is",
             what);
        sameFiles(all(repo), before, "nothing happened");
        same(stashes(source).size(), 0uz, "no stash");
        fileThereAndBack(repo, source, "a", std::format("M a +{} -1\n", std::ranges::count(disk, '\n') - 8));
    };
    refused(lines(1, 4) + "staged\n" + lines(6, 9), lines(1, 4) + "disk\n" + lines(6, 9), "the same line");
    refused(lines(1, 4) + "staged\n" + lines(6, 9), lines(1, 4) + "staged\nnext\n" + lines(6, 9), "the next one");
    repo.write("a", std::string{"\0", 1} + "staged");
    repo.git({"add", "a"});
    repo.write("a", std::string{"\0", 1} + "disk");
    const auto before = all(repo);
    check(stashStaged(source).contains("a: what isn't staged"), "a binary file");
    sameFiles(all(repo), before, "stays");

    // Without a line end at the end.
    repo.write("a", "staged\n" + lines(1, 9));
    repo.git({"add", "a"});
    repo.write("a", "staged\n" + lines(1, 9) + "end");
    const auto whole = all(repo);
    same(stashStaged(source), "", "far enough apart");
    same(read(repo, "a"), lines(1, 9) + "end", "what isn't staged stays");
    same(unstash(source), "", "back");
    sameFiles(all(repo), whole, "as it was");
}

void testLineEndsOfAPart() {
    Repo repo{"stash part line ends"};
    auto source = repo.source();
    repo.git({"config", "core.autocrlf", "true"});
    const std::string crlf = "1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n", lf = "1\n2\n3\n4\n5\n6\n7\n";
    for (const char* name : {"crlf", "lf", "mixed"})
        repo.write(name, crlf);
    repo.commit("First");
    const auto change = [&](const std::string& name, const std::string& staged, const std::string& disk) {
        repo.write(name, staged);
        repo.git({"add", name});
        repo.write(name, disk);
    };
    change("crlf", "0\r\n" + crlf, "0\r\n" + crlf + "8\r\n");
    change("lf", "0\n" + lf, "0\n" + lf + "8\n"); // as some editors save it
    change("mixed", "0\r\n" + crlf, "0\r\n" + crlf + "8\n");
    const auto before = all(repo);
    same(stashStaged(source), "", "stashed");
    same(read(repo, "crlf"), crlf + "8\r\n", "git's line ends");
    same(read(repo, "lf"), lf + "8\n", "the file's own");
    same(read(repo, "mixed"), crlf + "8\n", "each line's own");
    same(unstash(source), "", "back");
    sameFiles(all(repo), before, "byte for byte");
    fileThereAndBack(repo, source, "crlf", "M crlf +2 -0\n");
}

/// Bringing a stash back beside changes of the same file.
void testBesideChanges() {
    Repo repo{"stash beside changes"};
    auto source = repo.source();
    repo.write("a", lines(1, 20));
    repo.write("b", "1\n");
    repo.commit("First");
    repo.write("a", "stashed\n" + lines(1, 20));
    repo.write("b", "stashed\n");
    repo.write("new", "stashed\n");
    stash(source, "", true);
    repo.write("a", lines(1, 20) + "mine\n");
    // What an app that was killed has left: a file beside the one it was writing, and folders of copies.
    repo.write("a.imlui_git", "left\n");
    const fs::path own = repo.folder.path / ".git";
    for (const char* name : {"imlui_git-old", "imlui_git-new", "other-old"})
        fs::create_directories(own / name / "inside");
    for (const char* name : {"imlui_git-old", "other-old"})
        fs::last_write_time(own / name, fs::file_time_type::clock::now() - std::chrono::hours{3});
    same(unstash(source, true), "", "in other lines");
    same(read(repo, "a.imlui_git"), "left\n", "a file that was left isn't in the way, and isn't touched");
    fs::remove(repo.folder.path / "a.imlui_git");
    check(!fs::exists(own / "imlui_git-old"), "an old folder of copies is removed");
    check(fs::exists(own / "imlui_git-new") && fs::exists(own / "other-old"),
          "not one that may be in use, nor what isn't the app's");
    same(read(repo, "a") + read(repo, "b") + read(repo, "new"), "stashed\n" + lines(1, 20) + "mine\nstashed\nstashed\n",
         "all is there");
    repo.git({"checkout", "-q", "b"});
    fs::remove(repo.folder.path / "new");

    // One file beside changes, another one in conflict with a commit.
    repo.write("a", lines(1, 20));
    repo.write("b", "committed\n");
    repo.commit("Second");
    repo.write("a", lines(1, 20) + "mine\n");
    same(unstash(source), "b ", "a conflict");
    same(read(repo, "a"), "stashed\n" + lines(1, 20) + "mine\n", "the other one is back all the same");
    same(stashes(source).size(), 1uz, "the stash stays");

    // Git resolves the conflict as the user did before (rerere.autoUpdate), and says that it failed all the same.
    repo.git({"config", "rerere.enabled", "true"});
    repo.git({"config", "rerere.autoUpdate", "true"});
    repo.git({"reset", "-q", "--hard"});
    fs::remove(repo.folder.path / "new");
    same(unstash(source), "b ", "the conflict again, which git sees now");
    repo.write("b", "both\n");
    repo.git({"rerere"});
    repo.git({"reset", "-q", "--hard"});
    fs::remove(repo.folder.path / "new");
    const git::Unstashed came = source.unstash(stashes(source).at(0).id, false, {});
    check(came.resolved && came.conflicts.empty(), "resolved as before");
    same(read(repo, "b") + read(repo, "new"), "both\nstashed\n", "all of it is back, as it was resolved");
    same(stashes(source).size(), 1uz, "and the stash stays, to be looked at");
}

/// What can't be done is said before anything is changed.
void testPartsLeftAlone() {
    Repo repo{"stash left alone"}, library{"stash library"};
    auto source = repo.source();
    library.write("x", "1\n");
    library.commit("First");
    repo.write("a", "1\n");
    repo.write("secret", "1\n");
    repo.write("hidden", "1\n");
    repo.commit("First");
    const auto refuses = [&](const std::function<std::string()>& call, const std::string& error,
                             std::string_view what) {
        const auto before = all(repo);
        same(call(), error, what);
        sameFiles(all(repo), before, "nothing happened");
        same(stashes(source).size(), 0uz, "no stash");
    };
    const std::string staged = "What is staged can't be stashed alone:\n  ", alone = "This can't be stashed alone:\n  ";

    repo.git({"rm", "-q", "--cached", "secret"});
    refuses([&] { return stashStaged(source); }, staged + "secret: staged as deleted, but the file is there",
            "a file that only git is to forget");
    refuses([&] { return stashFile(source, "secret"); }, alone + "secret: staged as deleted, but the file is there",
            "and alone");
    repo.git({"add", "secret"});

    repo.write("lost", "1\n");
    repo.git({"add", "lost"});
    fs::remove(repo.folder.path / "lost");
    refuses([&] { return stashFile(source, "lost"); }, alone + "lost: only git has it, the file is gone",
            "a lost file");
    repo.git({"reset", "-q"});

    repo.write("hidden", "2\n");
    repo.git({"add", "hidden"});
    repo.git({"update-index", "--assume-unchanged", "hidden"});
    repo.write("hidden", "3\n");
    refuses([&] { return stashStaged(source); }, staged + "hidden: git is told not to look at it", "a hidden change");
    repo.git({"update-index", "--no-assume-unchanged", "hidden"});
    repo.git({"reset", "-q", "--hard"});

    repo.git({"-c", "protocol.file.allow=always", "submodule", "--quiet", "add", library.folder.path.generic_string(),
              "sub"});
    refuses([&] { return stashStaged(source); }, staged + "sub: a submodule", "a submodule");
    repo.git({"commit", "-q", "-m", "Second"});
    runGit(repo.folder.path / "sub", {"commit", "-q", "--allow-empty", "-m", "Newer"});
    refuses([&] { return stashFile(source, "sub"); }, alone + "sub: a submodule", "nor its commit");
    repo.write("a", "2\n");
    fileThereAndBack(repo, source, "a", "M a +1 -1\n"); // beside it

    // While the index can't be written.
    repo.write(".git/index.lock", "");
    const std::string locked = stashFile(source, "a");
    check(locked.starts_with("Unable to create") && locked.contains("index.lock"), "the lock: " + locked);
    fs::remove(repo.folder.path / ".git/index.lock");
    same(stashes(source).size(), 0uz, "no stash is left");
    same(read(repo, "a"), "2\n", "and the file is as it was");

    startMerge(library);
    auto merging = library.source();
    library.write("f", "resolved\n");
    library.git({"add", "-A"});
    same(stashStaged(merging), "A merge isn't finished: commit it first, or abort it", "not in a merge");
    same(stashFile(merging, "f"), "A merge isn't finished: commit it first, or abort it", "nor a file");
}

/// A file that another program keeps from being changed.
void testLockedFile() {
#if defined(_WIN32)
    Repo repo{"stash locked"};
    auto source = repo.source();
    for (const char* name : {"a", "b", "both"})
        repo.write(name, lines(1, 9));
    repo.commit("First");
    for (const char* name : {"a", "b", "both", "new"})
        repo.write(name, "0\n" + lines(1, 9));
    repo.git({"add", "-A"});
    repo.write("both", "0\n" + lines(1, 9) + "end\n");
    std::string said;
    {
        const std::ifstream a{repo.folder.path / "a"}, both{repo.folder.path / "both"}; // can't be replaced meanwhile
        said = stashStaged(source);
    }
    check(said.starts_with("The stash is made, but these files couldn't be written, so they still have what is in it "
                           "too:\n  a\n  both"),
          "those are named: " + said);
    same(status(repo), " M a\n M both", "the others were");
    same(read(repo, "both"), "0\n" + lines(1, 9) + "end\n", "nothing is lost");
    same(stashes(source).size(), 1uz, "the stash has it");
#endif
}

/// A file that may not be written is replaced all the same, as git does, and may not be written afterwards either.
void testReadOnly() {
    Repo repo{"stash read only"};
    auto source = repo.source();
    repo.write("a", lines(1, 9));
    repo.commit("First");
    repo.write("a", "0\n" + lines(1, 9));
    repo.git({"add", "a"});
    repo.write("a", "0\n" + lines(1, 9) + "end\n");
    const fs::path a = repo.folder.path / "a";
    fs::permissions(a, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                    fs::perm_options::remove);
    same(stashStaged(source), "", "what is staged of it is stashed");
    same(status(repo), " M a", "and only that");
    same(read(repo, "a"), lines(1, 9) + "end\n", "the rest is in the file");
    check((fs::status(a).permissions() & fs::perms::owner_write) == fs::perms::none, "which still may not be written");
    fs::permissions(a, fs::perms::owner_write, fs::perm_options::add);
}

/// git stores a stash and then takes the changes from the files: an untracked file it can't remove stops it between.
void testHalfWay() {
    Repo repo{"stash half way"};
    auto source = repo.source();
    repo.write("t", "1\n");
    repo.commit("First");
    repo.write("t", "2\n");
    repo.write("held/u", "new\n");
    const fs::path held = repo.folder.path / "held";
    std::string said;
    {
#if defined(_WIN32)
        const std::ifstream open{held / "u"}; // read by git, and not removed while it is open
#else
        fs::permissions(held, fs::perms::owner_read | fs::perms::owner_exec); // nothing is removed from it
#endif
        said = stash(source, "half", true);
#if !defined(_WIN32)
        fs::permissions(held, fs::perms::owner_all);
#endif
    }
    check(said.starts_with("The stash is made, but git couldn't take all of it from the files:") &&
              said.contains("held/u") && said.ends_with("What is still in Changes is in the stash too."),
          "it is said that there is one: " + said);
    same(stashes(source).size(), 1uz, "the stash is there");
    same(read(repo, "held/u"), "new\n", "and the file too");
}

/// Ignored files that are staged, a folder in a file's place, modes, names in other letters.
void testOddFiles() {
    Repo repo{"stash odd files"};
    auto source = repo.source();
    repo.write("a", "1\n");
    repo.write("b/c", "1\n");
    repo.write("run", "1\n");
    repo.write("letters", "1\n");
    repo.write(".gitignore", "*.log\n");
    repo.commit("First");
    const auto stagedThereAndBack = [&](std::string_view what) {
        const auto before = all(repo);
        same(stashStaged(source), "", what);
        same(status(repo), "", "all is as committed");
        same(unstash(source), "", "back");
        sameFiles(all(repo), before, "as it was");
    };
    repo.write("x.log", "staged\n");
    repo.git({"add", "--force", "x.log"});
    repo.git({"update-index", "--chmod=+x", "run"});
    fs::permissions(repo.folder.path / "run", fs::perms::owner_exec, fs::perm_options::add);
    fileThereAndBack(repo, source, "x.log", "A x.log +1 -0\n");
    fileThereAndBack(repo, source, "run", "M run +0 -0\n");
    stagedThereAndBack("an ignored file and a mode");
    repo.git({"reset", "-q", "--hard"});

    fs::remove(repo.folder.path / "a");
    repo.write("a/new", "1\n");
    fs::remove_all(repo.folder.path / "b");
    repo.write("b", "2\n");
    repo.git({"add", "-A"});
    const auto before = all(repo);
    for (const auto& [path, why] :
         {std::pair{"a", "a: something else is in its place"}, {"b/c", "b/c: something else is in its place"}})
        same(stashFile(source, path), std::format("This can't be stashed alone:\n  {}", why), "not without the other");
    sameFiles(all(repo), before, "nothing happened");
    stagedThereAndBack("a folder in a file's place, and a file in a folder's");
    repo.git({"reset", "-q", "--hard"});

#if defined(_WIN32)
    repo.git({"mv", "letters", "Letters"});
    const std::string there = "letters: staged as deleted, but the file is there";
    same(stashFile(source, "Letters"), "This can't be stashed alone:\n  " + there, "a file renamed to other letters");
    same(stashStaged(source), "What is staged can't be stashed alone:\n  " + there, "nor with what else is staged");
    same(status(repo), "R  letters -> Letters", "it stays");
#endif
}

/// Where git wasn't told who makes commits, a stash needs no name either. Nor does it need a branch.
void testNobody() {
    Repo repo{"stash nobody"};
    repo.write("a", "1\n");
    repo.commit("First");
    repo.git({"switch", "-q", "--detach"});
    repo.write("a", "2\n");
    const Folder empty{"stash config"};
    std::ofstream{empty.path / "config"} << "[user]\nuseConfigOnly = true\n";
    git::GitProgram source{repo.folder.path, environmentWith((empty.path / "config").string())};
    same(stashFile(source, "a"), "", "stashed");
    check(stashes(source).at(0).subject.starts_with("WIP on (no branch): "), "on no branch");
    same(stashes(source).at(0).author, "git", "by git");
    same(unstash(source), "", "back");
    same(read(repo, "a"), "2\n", "as it was");
}

void testThereAndBack() {
    Repo repo{"stash żółć"};
    auto source = repo.source();
    same(stash(source, ""), "There is no commit yet", "nothing to go back to");
    same(stashes(source).size(), 0uz, "none in a new repository");
    repo.write("a", "1\n");
    repo.write("b", "1\n");
    repo.commit("First");
    same(stash(source, ""), "There is nothing to stash", "a clean tree");
    same(stashes(source).size(), 0uz, "none");

    repo.write("a", "2\n");
    repo.git({"add", "a"});
    repo.write("a", "3\n");
    repo.write("b", "2\n");
    repo.write("new ż", "untracked\n");
    const std::string before = status(repo);
    same(stash(source, "Żółty \"one\""), "", "stashed");
    same(status(repo), "?? \"new ż\"", "the untracked one stays");
    same(read(repo, "a"), "1\n", "as committed");
    same(stash(source, ""), "There is nothing to stash", "only an untracked file");
    same(stash(source, "", true), "", "unless it is meant");
    same(status(repo), "", "all is gone");

    auto all = stashes(source);
    same(subjects(all).starts_with("WIP on main: "), true, "the newest first, without a message");
    same(all.at(1).subject, "On main: Żółty \"one\"", "with one");
    same(source.info({}).stashes, 2, "counted");
    same(draw(source.commit(all[0].id, {}).files), "A new ż +1 -0\n", "untracked files are among its files");
    same(draw(source.commitDiff(all[0].id, "new ż", {})), "@.,1|\n+.,1|untracked\n", "with their text");
    same(draw(source.commit(all[1].id, {}).files), "M a +1 -1\nM b +1 -1\n", "what was changed");
    same(draw(source.commitDiff(all[1].id, "a", {})), "@1,1|\n-1,.|1\n+.,1|3\n", "as it was on the disk");

    // The older one first, kept.
    same(errorOf([&] { (void)source.unstash(all[1].id, true, {}); }), "", "kept");
    same(stashes(source).size(), 2uz, "both are there");
    same(status(repo), before.substr(0, before.find("\n??")), "what was staged is staged again");
    same(repo.git({"show", ":a"}) + read(repo, "a"), "23\n", "each version in its place");
    same(unstash(source), "", "the other too");
    same(status(repo), before, "all is back");
    same(read(repo, "new ż"), "untracked\n", "the untracked one too");
    all = stashes(source);
    same(subjects(all), "On main: Żółty \"one\"", "the right one is gone");

    repo.git({"reset", "-q", "--hard"});
    repo.write("b", "other\n");
    stash(source, "Newer");
    source.dropStash(all[0].id, {});
    same(subjects(stashes(source)), "On main: Newer", "the one that was meant is deleted");
    same(errorOf([&] { source.dropStash(all[0].id, {}); }), "That stash isn't there any more", "not another one");
    same(errorOf([&] { (void)source.unstash(all[0].id, false, {}); }), "That stash isn't there any more", "nor here");
    source.dropStash(stashes(source).at(0).id, {});
    same(stashes(source).size() + static_cast<std::size_t>(source.info({}).stashes), 0uz, "the last one");
}

/// Nothing may be lost when it can't be brought back.
void testInTheWay() {
    Repo repo{"stash in the way"};
    auto source = repo.source();
    repo.write("a", "1\n");
    repo.write("b", "1\n");
    repo.commit("First");
    repo.write("a", "stashed\n");
    repo.write("dir/new", "stashed\n");
    stash(source, "", true);

    repo.write("a", "mine\n");
    check(unstash(source).contains("overwritten") && stashes(source).size() == 1, "a changed file is in the way");
    same(read(repo, "a") + read(repo, "dir/new"), "mine\n(none)", "nothing happened");
    repo.write("b", "staged\n");
    repo.git({"add", "b"});
    check(unstash(source).contains("overwritten"), "with something staged too");
    same(status(repo), " M a\nM  b", "which stays staged");

    repo.git({"checkout", "-q", "a"});
    repo.write("dir/new", "mine\n");
    same(unstash(source), "The stash has untracked files that are there again:\n  dir/new", "an untracked one");
    same(read(repo, "a") + read(repo, "dir/new"), "1\nmine\n", "nothing happened again");
    fs::remove(repo.folder.path / "dir/new");
    same(unstash(source), "", "not in the way any more");
    same(read(repo, "a") + read(repo, "dir/new") + repo.git({"show", ":b"}), "stashed\nstashed\nstaged",
         "beside what is staged");

    // Conflicts.
    repo.git({"reset", "-q", "--hard"});
    repo.write("a", "stashed\n");
    repo.git({"add", "a"});
    stash(source, "Staged");
    repo.write("a", "committed\n");
    repo.commit("Second");
    same(unstash(source), "a ", "the files in conflict");
    check(read(repo, "a").contains("<<<<<<<"), "with markers");
    same(subjects(stashes(source)), "On main: Staged", "it is still there");
    check(stash(source, "").starts_with("There are unresolved conflicts:"), "no stash of conflicts");
    check(unstash(source).starts_with("There are unresolved conflicts:"), "nor another one on top");
    repo.git({"reset", "-q", "--hard"});
    same(unstash(source, true), "a ", "again");
}

/// git forgets a merge when it stashes.
void testInAMerge() {
    Repo repo{"stash merge"};
    auto source = repo.source();
    startMerge(repo);
    repo.write("f", "resolved\n");
    repo.git({"add", "-A"});
    same(stash(source, ""), "A merge isn't finished: commit it first, or abort it", "not in a merge");
    check(fs::exists(repo.folder.path / ".git/MERGE_HEAD"), "which goes on");
}

void testLineEnds() {
    Repo repo{"stash line ends"};
    auto source = repo.source();
    repo.git({"config", "core.autocrlf", "true"});
    repo.write("a", "1\r\n2\r\n");
    repo.commit("First");
    repo.write("a", "1\r\n2\r\n3\r\n");
    repo.write("u", "x\r\ny\n");
    same(stash(source, "", true), "", "stashed");
    same(read(repo, "a"), "1\r\n2\r\n", "committed");
    same(unstash(source), "", "and back");
    same(read(repo, "a"), "1\r\n2\r\n3\r\n", "as it was");
}

/// Files changed at random, of which a part goes and comes back: nothing is lost, whatever the mix.
/// IMLUI_GIT_ROUNDS and IMLUI_GIT_SEED make more and other ones.
void testAtRandom() {
    const auto number = [](const char* name, unsigned otherwise) {
        for (const auto& [key, value] : wrap::environment())
            if (key == name) std::from_chars(value.data(), value.data() + value.size(), otherwise);
        return otherwise;
    };
    Repo repo{"stash at random"};
    auto source = repo.source();
    const std::vector<std::string> names{"a", "b", "dir/c", "dir/d", "new1", "other/new2"};
    for (std::size_t i = 0; i < 4; ++i)
        repo.write(names[i], lines(1, 12));
    repo.commit("First");
    const unsigned first = number("IMLUI_GIT_SEED", 1);
    int refused = 0, conflicted = 0, rounds = 0;
    for (unsigned seed = first; seed < first + number("IMLUI_GIT_ROUNDS", 12); ++seed, ++rounds) {
        std::mt19937 random{seed};
        const auto upTo = [&](unsigned n) { return random() % n; };
        const auto edit = [&](const std::string& name) {
            const fs::path file = repo.folder.path / name;
            if (!fs::exists(file)) return repo.write(name, lines(1, 3));
            if (upTo(6) == 0) {
                fs::remove(file);
                return;
            }
            std::vector<std::string> text;
            for (const auto line : std::views::split(read(repo, name), '\n'))
                text.emplace_back(std::string_view{line});
            const std::size_t at = upTo(static_cast<unsigned>(text.size()));
            switch (upTo(3)) {
            case 0: text[at] += " changed " + std::to_string(upTo(100)); break;
            case 1:
                text.insert(text.begin() + static_cast<std::ptrdiff_t>(at), "more " + std::to_string(upTo(100)));
                break;
            default: text.erase(text.begin() + static_cast<std::ptrdiff_t>(at)); break;
            }
            std::string out;
            for (std::size_t i = 0; i < text.size(); ++i)
                out += (i == 0 ? "" : "\n") + text[i];
            repo.write(name, out);
        };
        const auto about = [&](std::string_view what) { return std::format("seed {}: {}", seed, what); };

        repo.git({"reset", "-q", "--hard"});
        repo.git({"clean", "-q", "-fdx"});
        repo.git({"stash", "clear"});
        for (const std::string& name : names) {
            if (upTo(3) != 0) edit(name);
            if (upTo(2) == 0) repo.git({"add", "-A"});
            if (upTo(3) == 0) edit(name);
        }
        const Files before = all(repo);
        const std::string& name = names[upTo(static_cast<unsigned>(names.size()))];
        const bool staged = upTo(2) == 0;
        const std::string error = staged ? stashStaged(source) : stashFile(source, name);
        if (!error.empty()) {
            ++refused;
            sameFiles(all(repo), before, about("refused: " + error));
            same(stashes(source).size(), 0uz, about("no stash then"));
            continue;
        }
        const Files left = all(repo);
        if (staged)
            check(repo.git({"diff", "--cached", "--name-only"}).empty(), about("nothing is staged"));
        else
            sameFiles(
                all(repo, {name}),
                [&] {
                    Files others = before;
                    others.erase(name);
                    return others;
                }(),
                about("the others stay"));
        same(unstash(source, true), "", about("it comes back"));
        sameFiles(all(repo), before, about("as it was"));

        // Once more, beside what is changed then.
        repo.git({"stash", "clear"});
        same(staged ? stashStaged(source) : stashFile(source, name), "", about("once more"));
        sameFiles(all(repo), left, about("the same"));
        for (int i = 0; i < 2; ++i)
            edit(names[upTo(static_cast<unsigned>(names.size()))]);
        if (upTo(2) == 0) repo.git({"add", "-A"});
        const Files mine = all(repo);
        git::Unstashed came;
        const std::string id = stashes(source).at(0).id;
        if (const std::string why = errorOf([&] { came = source.unstash(id, false, {}); }); !why.empty()) {
            ++refused;
            sameFiles(all(repo), mine, about("not brought back: " + why));
            same(stashes(source).size(), 1uz, about("it is kept"));
        } else {
            conflicted += !came.conflicts.empty();
            same(stashes(source).size(), came.conflicts.empty() ? 0uz : 1uz, about("kept only with conflicts"));
        }
    }
    std::cout << std::format("at random: {} rounds, {} refused, {} with conflicts\n", rounds, refused, conflicted);
}

} // namespace

int main() {
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {{"there and back", testThereAndBack},
                                                             {"in the way", testInTheWay},
                                                             {"in a merge", testInAMerge},
                                                             {"line ends", testLineEnds},
                                                             {"one file", testOneFile},
                                                             {"a file beside others", testFileBesideOthers},
                                                             {"what is staged", testStaged},
                                                             {"the same lines", testSameLines},
                                                             {"line ends of a part", testLineEndsOfAPart},
                                                             {"beside changes", testBesideChanges},
                                                             {"parts left alone", testPartsLeftAlone},
                                                             {"a locked file", testLockedFile},
                                                             {"half way", testHalfWay},
                                                             {"read only", testReadOnly},
                                                             {"odd files", testOddFiles},
                                                             {"nobody", testNobody},
                                                             {"at random", testAtRandom}};
    return runTests(tests);
}
