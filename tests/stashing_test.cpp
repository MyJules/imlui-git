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
    return errorOf([&] { source.stash(message, untracked, {}); });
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

} // namespace

int main() {
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {{"there and back", testThereAndBack},
                                                             {"in the way", testInTheWay},
                                                             {"in a merge", testInAMerge},
                                                             {"line ends", testLineEnds}};
    return runTests(tests);
}
