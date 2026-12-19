// Merging branches and rebasing onto them, with the conflicts that come of it.
import std;

import git.git_program;
import git.types;
import git_testing;
import wrap.process;

namespace {

namespace fs = std::filesystem;
using namespace git_testing;
using namespace std::string_literals;
using enum git::RefKind;

/// main with the commits One, Main 1 and Main 2, and topic with One, Topic 1 and Topic 2. With `clash` all of them
/// write `a`, else each a file of its own.
struct Forked : Repo {
    explicit Forked(bool clash) : Repo{"forked"} {
        write("a", "one\n");
        commit("One");
        git({"branch", "topic"});
        for (const std::string branch : {"topic", "main"}) {
            git({"switch", "-q", branch});
            for (const char* n : {"1", "2"}) {
                write(clash ? "a" : branch + n, branch + n + "\n");
                commit((branch == "main" ? "Main "s : "Topic "s) + n);
            }
        }
    }
    std::string history() {
        std::string out = git({"log", "--format=%s", "--topo-order"});
        std::ranges::replace(out, '\n', ',');
        return out;
    }
};

std::string draw(const git::Pulled& pulled) {
    constexpr std::array names{"up to date", "forward",   "merged",          "rebased",
                               "diverged",   "conflicts", "rebase conflicts"};
    std::string out = names[static_cast<std::size_t>(pulled.result)];
    for (const std::string& file : pulled.files)
        out += " " + file;
    return out;
}

void testMerge() {
    Forked repo{false};
    auto source = repo.source();
    repo.git({"update-ref", "refs/remotes/origin/main", "main~1"});
    check(source.distance(Branch, "topic", {}) == git::Distance{2, 2, 1}, "how far apart");
    same(errorOf([&] { (void)source.distance(Branch, "nothing", {}); }), "There is no branch nothing", "no branch");
    same(errorOf([&] { (void)mergeIn(source, Tag, "topic"); }), "There is no tag topic", "nor a tag");
    repo.write("a", "not committed\n");
    same(draw(mergeIn(source, Branch, "topic")), "merged", "merged");
    same(repo.git({"log", "-1", "--format=%s"}), "Merge branch 'topic'", "with a commit");
    same(repo.git({"status", "--short"}), " M a", "beside what isn't committed");
    same(draw(mergeIn(source, Branch, "topic")), "up to date", "once");
    repo.git({"checkout", "-q", "a"});

    repo.git({"switch", "-q", "topic"});
    repo.write("main1", "in the way\n");
    check(errorOf([&] { (void)mergeIn(source, Branch, "main"); }).contains("main1"), "an untracked file in the way");
    same(read(repo, "main1"), "in the way\n", "stays");
    fs::remove(repo.folder.path / "main1");
    same(draw(mergeIn(source, Branch, "main")), "forward", "nothing of its own");
    same(repo.git({"rev-parse", "main"}), repo.git({"rev-parse", "topic"}), "the same commit");
    repo.git({"reset", "-q", "--hard", "HEAD^2"});
    repo.git({"config", "merge.ff", "false"});
    same(draw(mergeIn(source, Branch, "main")), "merged", "or with a commit, where the user wants that");
    repo.git({"switch", "-q", "--detach"});
    same(errorOf([&] { (void)mergeIn(source, Branch, "main"); }), "HEAD is on no branch", "no branch");
}

/// A repository may have branches whose names look like options.
void testOptionNames() {
    Forked repo{false};
    auto source = repo.source();
    repo.git({"branch", "-q", "upstream"});
    repo.git({"branch", "-q", "--set-upstream-to=upstream"});
    for (const std::string name : {"--allow-unrelated-histories", "--squash", "--abort"}) {
        repo.git({"update-ref", "refs/heads/" + name, "topic"});
        const std::string before = repo.git({"rev-parse", "HEAD"});
        same(draw(mergeIn(source, Branch, name)), "merged", "a merge of " + name);
        same(repo.git({"rev-parse", "HEAD^2"}), repo.git({"rev-parse", "topic"}), "is of that branch");
        repo.git({"reset", "-q", "--hard", before});
        same(draw(rebaseOnto(source, Branch, name)), "rebased", "a rebase onto " + name);
        same(repo.history(), "Main 2,Main 1,Topic 2,Topic 1,One", "is onto that branch");
        repo.git({"reset", "-q", "--hard", before});
    }
}

void testMergeConflicts() {
    Forked repo{true};
    auto source = repo.source();
    same(draw(mergeIn(source, Branch, "topic")), "conflicts a", "conflicts");
    check(errorOf([&] { (void)mergeIn(source, Branch, "topic"); }).starts_with("A merge isn't finished") &&
              errorOf([&] { (void)rebaseOnto(source, Branch, "topic"); }).starts_with("A merge isn't finished"),
          "one at a time");
    repo.write("a", "both\n");
    source.stage({"a"}, {});
    source.makeCommit(source.preparedMessage({}), {});
    same(repo.git({"log", "-1", "--format=%s"}), "Merge branch 'topic'", "resolved");
}

void testRebase() {
    Forked repo{false};
    auto source = repo.source();
    repo.write("a", "not committed\n");
    same(errorOf([&] { (void)rebaseOnto(source, Branch, "topic"); }),
         "A rebase needs these to be committed or stashed first:\n  a", "with changes");
    repo.git({"checkout", "-q", "a"});
    same(draw(rebaseOnto(source, Branch, "topic")), "rebased", "rebased");
    same(repo.history(), "Main 2,Main 1,Topic 2,Topic 1,One", "on top");
    same(source.info({}).branch, "main", "still on it");
    same(draw(rebaseOnto(source, Branch, "topic")), "up to date", "once");
    repo.git({"switch", "-q", "topic"});
    same(draw(rebaseOnto(source, Branch, "main")), "forward", "nothing of its own");
    same(errorOf([&] { (void)continueRebase(source, false); }), "There is no rebase to go on with", "none");
}

void testRebaseConflicts() {
    Forked repo{true};
    auto source = repo.source();
    const std::string before = repo.git({"rev-parse", "main"});
    same(draw(rebaseOnto(source, Branch, "topic")), "rebase conflicts a", "conflicts");
    git::Info info = source.info({});
    check(info.rebasing && info.rebased == "main" && info.step == 1 && info.steps == 2, "at the first commit");
    check(errorOf([&] { (void)continueRebase(source, false); }).starts_with("There are unresolved conflicts:"),
          "not resolved yet");
    const git::Signs signs = source.signs({});
    source.abortRebase({});
    info = source.info({});
    check(!info.rebasing && info.branch == "main" && info.head == before && status(repo).empty(), "all as before");
    check(source.signs({}).history != signs.history, "which shows");

    (void)rebaseOnto(source, Branch, "topic");
    repo.write("a", "resolved\n");
    source.stage({"a"}, {});
    repo.write("a", "and changed again\n");
    check(!errorOf([&] { (void)continueRebase(source, false); }).empty() && source.info({}).step == 1,
          "a change that isn't staged stops it");
    same(read(repo, "a"), "and changed again\n", "and stays");
    source.stage({"a"}, {});
    same(draw(continueRebase(source, false)), "rebase conflicts a", "the next one");
    same(source.info({}).step, 2, "is the second");
    repo.write("a", "main2\n");
    source.stage({"a"}, {});
    same(draw(continueRebase(source, false)), "rebased", "done");
    same(repo.history(), "Main 2,Main 1,Topic 2,Topic 1,One", "both are there");
    same(repo.git({"log", "-2", "--format=%B"}), "Main 2\n\nMain 1", "with their messages alone");
    check(source.info({}).branch == "main" && status(repo).empty(), "on the branch");

    // Without one of them.
    repo.git({"reset", "-q", "--hard", before});
    (void)rebaseOnto(source, Branch, "topic");
    same(draw(continueRebase(source, true)), "rebase conflicts a", "skipped, and the next one has conflicts");
    repo.write("a", "topic2\n"); // as it is there already: nothing is left of the commit
    source.stage({"a"}, {});
    same(draw(continueRebase(source, false)), "rebased", "an empty one");
    same(repo.history(), "Topic 2,Topic 1,One", "isn't made");
}

/// While a question was open something else was checked out, or the rebase went on: in another terminal, or by a switch
/// that took long.
void testOldQuestion() {
    Forked repo{true};
    repo.git({"branch", "-q", "--set-upstream-to=topic", "main"});
    auto source = repo.source();
    const git::Checkout asked{"main", repo.git({"rev-parse", "main"})};
    repo.git({"branch", "-q", "twin"});
    repo.git({"branch", "-q", "--set-upstream-to=topic", "twin"});
    const auto refused = [&](std::string_view why, std::string_view what) {
        const std::string before = repo.git({"rev-parse", "HEAD"});
        for (const std::string& error : {errorOf([&] { (void)source.mergeIn(Branch, "topic", asked, {}); }),
                                         errorOf([&] { (void)source.rebaseOnto(Branch, "topic", asked, {}); }),
                                         errorOf([&] { (void)source.integrate(git::PullWay::Merge, asked, {}); }),
                                         errorOf([&] { (void)source.integrate(git::PullWay::Rebase, asked, {}); })})
            same(error, std::string{why} + " by now, so nothing was done. Look at it again.", what);
        check(repo.git({"rev-parse", "HEAD"}) == before && !source.info({}).merging, "nothing is done");
    };
    repo.git({"switch", "-q", "twin"});
    refused("Another branch is checked out", "a branch at the same commit");
    repo.git({"switch", "-q", "main"});
    repo.commit("More");
    refused("main has other commits", "another commit");
    repo.git({"reset", "-q", "--hard", asked.id});

    same(draw(source.rebaseOnto(Branch, "topic", asked, {})), "rebase conflicts a", "a rebase that waits");
    const int step = source.info({}).step;
    (void)runGit(repo.folder.path, {"rebase", "--skip"});
    for (const bool skip : {true, false})
        same(errorOf([&] { (void)source.continueRebase(skip, step, {}); }),
             "The rebase is at another commit by now, so nothing was done. Look at it again.", "went on elsewhere");
    same(source.info({}).step, 2, "it is where it was");
}

/// One that was started in a terminal, and stops where the user wanted it to.
/// A merge that git makes and can't commit, as with a key it can't sign with here.
void testNotCommitted() {
    Repo repo{"merge not committed"};
    auto source = repo.source();
    repo.write("a", "base\n");
    repo.commit("Base");
    repo.git({"switch", "-q", "-c", "topic"});
    repo.write("b", "theirs\n");
    repo.commit("Theirs");
    repo.git({"switch", "-q", "main"});
    repo.write("c", "ours\n");
    repo.commit("Ours");
    repo.git({"config", "commit.gpgSign", "true"});
    repo.git({"config", "gpg.program", "nosuchgpg"});
    const std::string said = errorOf([&] { (void)mergeIn(source, Branch, "topic"); });
    check(source.info({}).merging, "the merge waits");
    same(status(repo), "A  b", "with what it brought");
    check(said.contains("nosuchgpg") && said.contains("The merge is made, but not committed"), "which is said: " + said);
    check(said.contains("`git commit` once in a terminal") && !said.contains("`git merge`"),
          "with the command that goes on: " + said);
    repo.git({"config", "commit.gpgSign", "false"});
    repo.git({"commit", "-q", "--no-edit"});
    check(!source.info({}).merging, "(which it does)");
}

void testOthersRebase() {
    Forked repo{false};
    auto source = repo.source();
    repo.write(".git/edit.sh", "sed -i '1s/pick/edit/' \"$1\"\n");
    (void)runGit(repo.folder.path, {"rebase", "-i", "topic"}, {{"GIT_SEQUENCE_EDITOR", "sh .git/edit.sh"}});
    const git::Info info = source.info({});
    check(info.rebasing && info.rebased == "main" && info.step == 1 && info.steps == 2, "it is shown");
    same(draw(continueRebase(source, false)), "rebased", "and goes on");
    same(repo.history(), "Main 2,Main 1,Topic 2,Topic 1,One", "to the end");
}

/// One begun in a terminal that stops where its list of steps says so: at an `edit`, a `break`. There is no commit to
/// leave out then, and git's --skip would only throw away what isn't committed.
void testPausedRebase() {
    Forked repo{false};
    auto source = repo.source();
    repo.write(".git/edit.sh", "sed -i -e '1s/^pick/edit/' -e '1a exec true' -e '1a break' \"$1\"\n");
    (void)runGit(repo.folder.path, {"rebase", "-i", "topic"}, {{"GIT_SEQUENCE_EDITOR", "sh .git/edit.sh"}});
    git::Info info = source.info({});
    check(info.rebasing && info.paused, "it has stopped at the edit");
    check(info.step == 1 && info.steps == 2, std::format("of the commits alone: {} of {}", info.step, info.steps));
    repo.write("main1", "not committed\n");
    check(errorOf([&] { (void)continueRebase(source, true); }).contains("there is nothing to leave out"),
          "nothing is skipped");
    same(read(repo, "main1"), "not committed\n", "what isn't committed stays");
    repo.git({"checkout", "-q", "main1"});
    same(draw(continueRebase(source, false)), "rebase conflicts", "c goes on, to the break");
    info = source.info({});
    check(info.paused && info.step == 1 && info.steps == 2, "where it is paused again, after the same commit");
    same(draw(continueRebase(source, false)), "rebased", "and to the end");
    same(repo.history(), "Main 2,Main 1,Topic 2,Topic 1,One", "with all of them");

    // At conflicts there is a commit to leave out.
    Forked clash{true};
    auto other = clash.source();
    same(draw(rebaseOnto(other, Branch, "topic")), "rebase conflicts a", "conflicts");
    check(!other.info({}).paused, "aren't a pause");
}

/// A step that would have git ask for a message isn't taken: with no editor git would keep the message it has.
void testRewordedRebase() {
    Forked repo{false};
    auto source = repo.source();
    repo.write(".git/edit.sh", "sed -i -e '1s/^pick/edit/' -e '2s/^pick/reword/' \"$1\"\n");
    (void)runGit(repo.folder.path, {"rebase", "-i", "topic"}, {{"GIT_SEQUENCE_EDITOR", "sh .git/edit.sh"}});
    check(source.info({}).paused, "it has stopped at the edit");
    const std::string said = errorOf([&] { (void)continueRebase(source, false); });
    check(said.contains("needs an editor") && said.contains("`git rebase --continue`"), "it says why: " + said);
    git::Info info = source.info({});
    check(info.rebasing && info.step == 1, "and waits where it was");
    repo.git({"rebase", "--abort"});

    // A commit that is to be reworded, and has conflicts: going on would make it.
    Forked clash{true};
    auto other = clash.source();
    clash.write(".git/edit.sh", "sed -i -e '1s/^pick/reword/' \"$1\"\n");
    (void)runGit(clash.folder.path, {"rebase", "-i", "topic"}, {{"GIT_SEQUENCE_EDITOR", "sh .git/edit.sh"}});
    info = other.info({});
    check(info.rebasing && !info.paused, "it has conflicts");
    clash.write("a", "resolved\n");
    other.stage({"a"}, {});
    check(errorOf([&] { (void)continueRebase(other, false); }).contains("needs an editor"), "it is to be reworded");
    same(draw(continueRebase(other, true)), "rebase conflicts a", "but it can be left out");
}

/// Conflicts in a chain of `squash` and `fixup`: they are no pause, and the joined message needs an editor when one of
/// the chain asks for it.
void testSquashedRebase() {
    // One, Two and Three write `a`, Four `b`. The list of steps leaves Two out, so Three has conflicts.
    const auto started = [](Repo& repo, std::string_view steps) {
        repo.write("a", "base\n");
        repo.commit("Base");
        for (const std::string name : {"One", "Two", "Three"}) {
            repo.write("a", name + "\n");
            repo.commit(name);
        }
        repo.write("b", "four\n");
        repo.commit("Four");
        // The steps by the commits' messages: "squash Four" is the line of Four with squash.
        std::string script = ": > .git/steps; ";
        for (const auto step : std::views::split(steps, ',')) {
            const std::string_view text{step};
            const std::size_t space = text.rfind(' ');
            script += std::format("grep ' {}$' \"$1\" | sed 's/^pick/{}/' >> .git/steps; ", text.substr(space + 1),
                                  text.substr(0, space));
        }
        repo.write(".git/edit.sh", script + "cp .git/steps \"$1\"\n");
        (void)runGit(repo.folder.path, {"rebase", "-i", "HEAD~4"},
                     {{"GIT_SEQUENCE_EDITOR", "sh .git/edit.sh"}, {"GIT_EDITOR", "false"}});
        repo.write("a", "resolved\n");
    };
    // The whole messages of all the commits.
    const auto messages = [](Repo& repo) {
        std::string out = repo.git({"log", "--format=%B|"});
        std::erase(out, '\n');
        return out;
    };

    for (const std::string_view steps : {"pick One,squash Three,pick Four", "pick One,fixup -c Three,pick Four",
                                         "pick One,squash Four,fixup Three"}) {
        Repo repo{"squashed"};
        auto source = repo.source();
        started(repo, steps);
        git::Info info = source.info({});
        check(info.rebasing && !info.paused, std::format("{}: conflicts are no pause", steps));
        same(info.step, steps.ends_with("Four") ? 2 : 3, std::format("{}: at the commit", steps));
        same(errorOf([&] { (void)source.lastCommit({}); }), "A rebase isn't finished: continue it first, or abort it",
             std::format("{}: nothing to amend", steps));
        source.stage({"a"}, {});
        const std::string head = repo.git({"rev-parse", "HEAD"});
        const std::string said = errorOf([&] { (void)continueRebase(source, false); });
        check(said.contains("needs an editor"), std::format("{}: the message is to be written: {}", steps, said));
        check(source.info({}).rebasing && repo.git({"rev-parse", "HEAD"}) == head, "nothing was done");
        if (steps.ends_with("Three")) {
            check(errorOf([&] { (void)continueRebase(source, true); }).contains("needs an editor"),
                  "the squash before it still is");
            continue;
        }
        same(draw(continueRebase(source, true)), "rebased", std::format("{}: it can be left out", steps));
        same(messages(repo), "Four|One|Base|", "without it");
    }

    // Of fixups alone the message is the first commit's, with no editor.
    Repo repo{"fixups"};
    auto source = repo.source();
    started(repo, "pick One,fixup Four,fixup Three");
    source.stage({"a"}, {});
    same(draw(continueRebase(source, false)), "rebased", "fixups go on");
    same(messages(repo), "One|Base|", "with the message of the first");
    same(read(repo, "a"), "resolved\n", "and all of them in it");
}

/// Conflicts that git resolves by itself, as the user did the last time (rerere.autoUpdate): it stops all the same.
void testResolvedBefore() {
    Forked repo{true};
    auto source = repo.source();
    repo.git({"config", "rerere.enabled", "true"});
    repo.git({"config", "rerere.autoUpdate", "true"});
    const std::string main = repo.git({"rev-parse", "main"});
    const auto resolve = [&](std::string_view text) {
        repo.write("a", text);
        repo.git({"add", "a"});
    };
    const auto resolved = [&](const git::Pulled& pulled, std::string_view result, std::string_view text,
                              std::string_view what) {
        check(pulled.resolved && pulled.files.empty(), std::format("{}: resolved as before", what));
        same(draw(pulled), std::string{result}, what);
        same(read(repo, "a"), std::string{text}, std::format("{}: as it was resolved", what));
        same(status(repo), "M  a", std::format("{}: and staged", what));
    };

    // The user resolves a merge, and takes it back.
    same(draw(mergeIn(source, Branch, "topic")), "conflicts a", "a merge's conflict");
    resolve("both\n");
    repo.git({"commit", "-q", "--no-edit"});
    repo.git({"reset", "-q", "--hard", main});
    resolved(mergeIn(source, Branch, "topic"), "conflicts", "both\n", "the merge again");
    check(source.info({}).merging, "it waits for its commit");
    same(errorOf([&] { (void)source.makeCommit("Merged", {}); }), "", "which can be made");
    repo.git({"reset", "-q", "--hard", main});

    // The same with a rebase, at both of its commits.
    same(draw(rebaseOnto(source, Branch, "topic")), "rebase conflicts a", "a rebase's conflict");
    resolve("main1 on topic\n");
    same(draw(continueRebase(source, false)), "rebase conflicts a", "and the next one");
    resolve("main2 on topic\n");
    same(draw(continueRebase(source, false)), "rebased", "to its end");
    repo.git({"reset", "-q", "--hard", main});
    resolved(rebaseOnto(source, Branch, "topic"), "rebase conflicts", "main1 on topic\n", "the rebase again");
    check(source.info({}).rebasing, "it isn't undone");
    resolved(continueRebase(source, false), "rebase conflicts", "main2 on topic\n", "its next commit");
    same(draw(continueRebase(source, false)), "rebased", "and it ends");
    same(repo.history(), "Main 2,Main 1,Topic 2,Topic 1,One", "with all the commits");
}

} // namespace

int main() {
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {{"merge", testMerge},
                                                             {"option names", testOptionNames},
                                                             {"merge conflicts", testMergeConflicts},
                                                             {"rebase", testRebase},
                                                             {"rebase conflicts", testRebaseConflicts},
                                                             {"old question", testOldQuestion},
                                                             {"another's rebase", testOthersRebase},
                                                             {"paused rebase", testPausedRebase},
                                                             {"reworded rebase", testRewordedRebase},
                                                             {"squashed rebase", testSquashedRebase},
                                                             {"resolved before", testResolvedBefore},
                                                             {"not committed", testNotCommitted}};
    return runTests(tests);
}
