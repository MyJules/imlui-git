// Fetching, pulling, pushing and switching branches through the git program. The remotes are folders made here too.
import std;

import git.disk;
import git.git_program;
import git.parse;
import git.runner;
import git.source;
import git.types;
import git_testing;
import wrap.process;

namespace {

namespace fs = std::filesystem;
using namespace git_testing;
using namespace std::string_literals;
using namespace std::string_view_literals;
using namespace std::chrono_literals;
using git::PullResult;
using git::PullWay;
using git::RefKind;

const git::Progress quiet = [](const std::string&) {};

/// A remote, a repository made from it, and another one, as of somebody else who pushes there.
struct Remote {
    Folder up{"up"};
    Repo here{"here"}, there{"there"};
    Remote() {
        runGit(up.path, {"init", "-q", "--bare", "-b", "main"});
        there.git({"remote", "add", "origin", url()});
        there.write("a", "1\n");
        there.write("b", "1\n");
        there.commit("One");
        there.git({"push", "-q", "-u", "origin", "main"});
        here.git({"remote", "add", "origin", url()});
        here.git({"fetch", "-q"});
        here.git({"switch", "-q", "-C", "main", "--track", "origin/main"});
    }
    [[nodiscard]] std::string url() const { return up.path.generic_string(); }
    [[nodiscard]] std::string refs() const {
        std::string out = runGit(up.path, {"for-each-ref", "--format=%(refname) %(subject)"}).out;
        if (out.ends_with('\n')) out.pop_back();
        return out;
    }
    void push(std::string_view file, std::string_view text, std::string_view message) {
        there.write(file, text);
        there.commit(message);
        there.git({"push", "-q", "origin", "main"});
    }
    void commit(std::string_view file, std::string_view text, std::string_view message) {
        here.write(file, text);
        here.commit(message);
    }
    git::Pulled pull(git::GitProgram& source, PullWay way = PullWay::Ask) {
        source.fetch(false, quiet, {});
        return integrate(source, way);
    }
};

std::string subjects(Repo& repo, const std::string& ref = "HEAD") {
    std::string out = repo.git({"log", "--format=%s", "--topo-order", ref});
    std::ranges::replace(out, '\n', ',');
    return out;
}

// Fetching and pulling

void testFetch() {
    Remote r;
    auto source = r.here.source();
    check(source.info({}).remotes == std::vector{"origin"s}, "the remote");
    r.push("a", "2\n", "Two");
    r.there.git({"push", "-q", "origin", "main:other"});
    std::vector<std::string> told;
    std::mutex mutex;
    source.fetch(true,
                 [&](std::string text) {
                     const std::scoped_lock lock{mutex};
                     told.push_back(std::move(text));
                 },
                 {});
    check(source.info({}).behind == 1 && source.refs({}).size() == 3, "what is new there");
    const std::string version = runGit(r.here.folder.path, {"version"}).out;
    if (git::parseVersion(version) >= std::pair{2, 35}) // an older one keeps it to itself with several remotes
        check(!told.empty() && told.back().ends_with(": 100%"), "its progress");
    same(subjects(r.here), "One", "nothing else");

    // Pruned only by the user's wish.
    r.there.git({"push", "-q", "origin", ":other"});
    source.fetch(true, quiet, {});
    check(source.refs({}).size() == 3, "a branch that is gone there stays");
    r.here.git({"config", "fetch.prune", "true"});
    source.fetch(true, quiet, {});
    check(source.refs({}).size() == 2, "unless it is to be pruned");

    Remote other;
    r.here.git({"remote", "add", "fork/one", other.url()});
    source.fetch(true, quiet, {});
    check(r.here.git({"branch", "-r"}).contains("fork/one/main"), "all remotes");
    r.here.git({"remote", "set-url", "fork/one", (r.up.path / "gone").generic_string()});
    const std::string gone = errorOf([&] { source.fetch(true, quiet, {}); });
    check(gone.contains("gone' does not appear to be a git repository"), "a remote that is gone: " + gone);
    source.fetch(false, quiet, {}); // only the upstream's

    r.here.git({"switch", "-q", "-c", "alone"});
    same(errorOf([&] { source.fetch(false, quiet, {}); }), "alone has no upstream to pull from", "no upstream");
    check(errorOf([&] { (void)integrate(source, PullWay::Ask); }).contains("no upstream"), "nor anything to merge");
    r.here.git({"switch", "-q", "--detach"});
    same(errorOf([&] { (void)integrate(source, PullWay::Ask); }), "HEAD is on no branch", "no branch");
}

/// What went wrong is told also after more progress, and more new branches, than anyone keeps.
void testLongTalk() {
    Remote r;
    auto source = r.here.source();
    const std::string upload = git::textOf(r.here.folder.path / ".git/upload.sh");
    r.here.git({"config", "remote.origin.uploadpack", "sh '" + upload + "'"});
    const auto says = [&](std::string_view script) { std::ofstream{upload, std::ios::binary} << script << "\n"; };
    for (const std::string_view line :
         {R"(Receiving objects:  50%% (%d/99)\r)", R"( * [new branch] %d -> origin/b\n)"}) {
        says(std::format("i=0; while [ $i -lt 5000 ]; do i=$((i + 1)); printf '{}' $i$i$i$i; done >&2\n"
                         "echo 'fatal: the disk is full' >&2; exit 1",
                         line));
        const std::string error = errorOf([&] { source.fetch(true, quiet, {}); });
        check(error.contains("the disk is full"),
              "the reason: " + error.substr(error.size() - std::min(error.size(), 200uz)));
        check(!error.contains("Receiving"), "without the progress");
    }
}

void testPull() {
    Remote r;
    auto source = r.here.source();
    check(r.pull(source).result == PullResult::UpToDate, "up to date");
    r.push("a", "2\n", "Two");
    const auto pulled = r.pull(source);
    check(pulled.result == PullResult::FastForward && pulled.behind == 1, "a fast-forward");
    same(subjects(r.here), "Two,One", "the new commit");

    // Local changes: kept if they aren't in the way.
    r.push("a", "3\n", "Three");
    r.here.write("b", "mine\n");
    check(r.pull(source).result == PullResult::FastForward, "another file is changed");
    r.push("b", "4\n", "Four");
    r.push("new", "4\n", "Five");
    r.here.write("new", "mine\n");
    const std::string inTheWay = errorOf([&] { r.pull(source); });
    check(inTheWay.contains("would be overwritten by merge") && inTheWay.contains("\n  b") &&
              !inTheWay.contains("hint"),
          "changes in the way are named: " + inTheWay);
    check(subjects(r.here) == "Three,Two,One" && r.here.git({"diff", "b"}).contains("+mine"), "and nothing is done");
    r.here.git({"checkout", "-q", "b"});
    check(errorOf([&] { r.pull(source); }).contains("untracked"), "an untracked file");
    r.here.write(".git/info/exclude", "new\n");
    check(errorOf([&] { r.pull(source); }).contains("\n  new"), "an ignored one too");
    fs::remove(r.here.folder.path / "new");

    r.here.git({"config", "pull.ff", "false"});
    check(r.pull(source).result == PullResult::Merged, "the user wants merges");
    same(r.here.git({"log", "-1", "--format=%s"}), "Merge remote-tracking branch 'origin/main'", "with git's message");

    // A branch that has no commit yet.
    Repo fresh{"fresh"};
    auto first = fresh.source();
    fresh.git({"remote", "add", "origin", r.url()});
    fresh.git({"config", "branch.main.remote", "origin"});
    fresh.git({"config", "branch.main.merge", "refs/heads/main"});
    first.fetch(false, quiet, {});
    check(integrate(first, PullWay::Ask).result == PullResult::FastForward, "onto a branch without commits");
    same(subjects(fresh), "Five,Four,Three,Two,One", "everything");
}

/// The pull of a folder's repositories: nothing but a fast-forward, whatever the user's config asks for.
void testPullOnlyForward() {
    Remote r;
    auto source = r.here.source();
    r.push("a", "2\n", "Two");
    const std::string before = r.here.git({"rev-parse", "HEAD"});
    for (const std::string_view setting : {"pull.ff", "merge.ff"}) {
        r.here.git({"config", std::string{setting}, "false"});
        const auto pulled = r.pull(source, PullWay::Forward);
        check(pulled.result == PullResult::NotForward && pulled.behind == 1,
              std::format("a merge commit is asked for by {}", setting));
        same(r.here.git({"rev-parse", "HEAD"}), before, "and nothing is merged");
        r.here.git({"config", "--unset", std::string{setting}});
    }
    check(r.pull(source, PullWay::Forward).result == PullResult::FastForward, "else it moves forward");
    same(subjects(r.here), "Two,One", "the new commit");
    r.push("a", "3\n", "Three");
    r.commit("b", "mine\n", "Mine");
    r.here.git({"config", "pull.ff", "false"});
    check(r.pull(source, PullWay::Forward).result == PullResult::Diverged, "both sides have commits");
    same(subjects(r.here), "Mine,Two,One", "nothing is joined");
}

void testDiverged() {
    Remote r;
    auto source = r.here.source();
    r.push("a", "2\n", "Theirs");
    r.commit("b", "2\n", "Ours");
    auto pulled = r.pull(source);
    check(pulled.result == PullResult::Diverged && pulled.ahead == 1 && pulled.behind == 1, "both have commits");
    check(pulled.usual == PullWay::Merge && subjects(r.here) == "Ours,One", "nothing is done before it is asked");
    r.here.git({"config", "pull.rebase", "true"});
    check(integrate(source, PullWay::Ask).usual == PullWay::Rebase, "what the user usually does");
    r.here.git({"config", "branch.main.rebase", "false"});
    check(integrate(source, PullWay::Ask).usual == PullWay::Merge, "for this branch");
    r.here.git({"config", "branch.main.rebase", ""});
    check(integrate(source, PullWay::Ask).usual == PullWay::Merge, "an empty value is no");
    r.here.git({"config", "--unset", "branch.main.rebase"});
    r.here.git({"config", "--unset", "pull.rebase"});
    std::ofstream{r.here.folder.path / ".git/config", std::ios::app} << "[pull]\n\trebase\n";
    check(integrate(source, PullWay::Ask).usual == PullWay::Rebase, "a name alone is yes");
    check(integrate(source, PullWay::Merge).result == PullResult::Merged, "merged");
    check(r.here.git({"log", "-1", "--format=%p"}).contains(' '), "a merge commit");
    r.here.git({"reset", "-q", "--hard", "HEAD~1"});

    r.here.write("a", "dirty\n");
    const std::string dirty = errorOf([&] { (void)integrate(source, PullWay::Rebase); });
    same(dirty, "A rebase needs these to be committed or stashed first:\n  a", "a rebase with changes");
    r.here.git({"checkout", "-q", "a"});
    check(integrate(source, PullWay::Rebase).result == PullResult::Rebased, "rebased");
    same(subjects(r.here), "Ours,Theirs,One", "on top of theirs");

    r.push("a", "3\n", "Theirs 2");
    r.commit("b", "3\n", "Ours 2");
    source.fetch(false, quiet, {});
    hook(r.here.folder.path / ".git/hooks", "pre-rebase", "echo 'not today'; exit 1");
    check(errorOf([&] { (void)integrate(source, PullWay::Rebase); }).contains("not today"), "a hook that refuses");
    same(subjects(r.here), "Ours 2,Ours,Theirs,One", "nothing is done");
}

void testConflicts() {
    Remote r;
    auto source = r.here.source();
    r.push("a", "theirs\n", "Theirs");
    r.commit("a", "ours\n", "Ours");
    r.here.write("b", "not committed\n");
    const std::string before = r.here.git({"rev-parse", "HEAD"});
    const auto merged = r.pull(source, PullWay::Merge);
    check(merged.result == PullResult::Conflicts && merged.files == std::vector{"a"s}, "a merge with conflicts");
    check(source.info({}).merging, "which waits");
    check(errorOf([&] { (void)integrate(source, PullWay::Merge); }).contains("A merge isn't finished"), "no other");
    check(errorOf([&] { source.switchTo(RefKind::Branch, "main", {}); }).contains("merging"), "nor a switch");
    source.abortMerge({});
    check(!source.info({}).merging && r.here.git({"rev-parse", "HEAD"}) == before, "aborted");
    same(r.here.git({"status", "--short"}), " M b", "what isn't of the merge stays");
    same(errorOf([&] { source.abortMerge({}); }), "There is no merge to abort", "there is none any more");

    r.here.git({"checkout", "-q", "b"});
    const auto rebased = integrate(source, PullWay::Rebase);
    check(rebased.result == PullResult::RebaseConflicts && rebased.files == std::vector{"a"s},
          "a rebase with conflicts");
    const git::Info waits = source.info({});
    check(waits.rebasing && waits.rebased == "main" && waits.branch.empty() && waits.step == 1 && waits.steps == 1,
          "which waits");
    check(errorOf([&] { (void)integrate(source, PullWay::Merge); }).contains("A rebase isn't finished"), "no other");
    source.abortRebase({});
    check(r.here.git({"rev-parse", "HEAD"}) == before && source.status({}).empty() && source.info({}).branch == "main",
          "aborted");
    same(errorOf([&] { source.abortRebase({}); }), "There is no rebase to abort", "there is none any more");

    check(integrate(source, PullWay::Merge).result == PullResult::Conflicts, "merged once more");
    r.here.write("a", "both\n");
    source.stage({"a"}, {});
    source.makeCommit(source.preparedMessage({}), {});
    check(source.info({}).ahead == 2 && source.info({}).behind == 0, "resolved and committed");
}

// Pushing

void testPush() {
    Remote r;
    auto source = r.here.source();
    same(source.pushPlan({}).commits, 0, "nothing to push");
    r.commit("a", "2\n", "Two");
    r.commit("a", "3\n", "Three");
    // None of these goes along.
    r.here.git({"tag", "-a", "v1", "-m", "v1"});
    r.here.git({"branch", "other"});
    r.here.git({"config", "push.followTags", "true"});
    r.here.git({"config", "remote.origin.push", "+refs/heads/*:refs/heads/*"});
    r.here.git({"config", "push.default", "matching"});
    auto plan = source.pushPlan({});
    check(plan.branch == "main" && plan.remote == "origin" && plan.target == "main", "the upstream");
    check(plan.commits == 2 && !plan.publish, "two commits");
    std::string told;
    source.push(plan, [&](std::string text) { told = std::move(text); }, {});
    same(r.refs(), "refs/heads/main Three", "only the branch is pushed");
    check(told.ends_with('%'), "its progress: " + told);
    check(source.info({}).ahead == 0, "nothing is left");

    r.there.git({"pull", "-q"});
    r.push("b", "2\n", "Theirs");
    r.commit("a", "4\n", "Ours");
    same(errorOf([&] { source.push(source.pushPlan({}), quiet, {}); }),
         "origin/main has commits that aren't here. Pull first.", "rejected");
    check(r.refs().ends_with("Theirs"), "nothing is lost there");
    r.pull(source, PullWay::Rebase);
    hook(r.here.folder.path / ".git/hooks", "pre-push", "echo 'the tests fail' >&2; exit 1");
    same(errorOf([&] { source.push(source.pushPlan({}), quiet, {}); }), "the tests fail", "a hook here refuses");
    fs::remove(r.here.folder.path / ".git/hooks/pre-push");
    hook(r.up.path / "hooks", "pre-receive", "echo 'main is protected' >&2; exit 1");
    const std::string there = errorOf([&] { source.push(source.pushPlan({}), quiet, {}); });
    check(there.starts_with("remote: main is protected") && there.contains("pre-receive hook declined") &&
              !there.contains("objects"),
          "a hook there refuses: " + there);
    fs::remove(r.up.path / "hooks/pre-receive");
    source.push(source.pushPlan({}), quiet, {});
    check(r.refs().ends_with("Ours"), "pushed");
}

/// A hook that starts something for later holds nothing up.
void testHookLeavesSomething() {
    Remote r;
    auto source = r.here.source();
    r.commit("a", "2\n", "Two");
    hook(r.here.folder.path / ".git/hooks", "pre-push", "cd /; sleep 20 &"); // not in the folder that goes
    const auto start = std::chrono::steady_clock::now();
    source.push(source.pushPlan({}), quiet, {});
    check(std::chrono::steady_clock::now() - start < 15s, "the push is done when git is");
    check(r.refs().ends_with("Two"), "and is done");
}

/// What the remote has is replaced only by a push that was asked about, and only what that was about.
void testForcePush() {
    Remote r;
    auto source = r.here.source();
    const auto push = [&](const git::PushPlan& plan) { return errorOf([&] { source.push(plan, quiet, {}); }); };
    const auto there = [&] { return runGit(r.up.path, {"log", "--format=%s", "main"}).out; };
    r.commit("a", "2\n", "Two");
    r.commit("a", "3\n", "Three");
    auto plan = source.pushPlan({});
    check(plan.commits == 2 && plan.replaced == 0 && plan.foreign == 0 && plan.there.empty(), "an ordinary push");
    same(push(plan), "", "is done");

    r.here.git({"commit", "-q", "--amend", "-m", "Three again"});
    plan = source.pushPlan({});
    check(plan.commits == 1 && plan.replaced == 1 && plan.foreign == 0, "amended");
    same(plan.there, r.here.git({"rev-parse", "origin/main"}), "what is replaced");
    auto ordinary = plan;
    ordinary.replaced = 0;
    same(push(ordinary), "origin/main has commits that aren't here. Pull first.", "an ordinary push doesn't force");
    auto publishes = plan;
    publishes.publish = true;
    same(push(publishes), "origin/main has commits that aren't here. Pull first.", "nor does one that publishes");
    same(there(), "Three\nTwo\nOne\n", "all is as before there");
    same(push(plan), "", "a forced one");
    same(there(), "Three again\nTwo\nOne\n", "replaces it");
    check(source.info({}).ahead == 0 && source.info({}).behind == 0, "nothing is left");

    // Not pushed at its newest: what is there was in the branch, but the branch never was just there.
    r.commit("c", "1\n", "Four");
    r.commit("c", "2\n", "Five");
    r.here.git({"push", "-q", "origin", "main~1:main"});
    r.here.git({"reset", "-q", "--soft", "main~2"});
    r.commit("c", "2\n", "Four and five");
    r.here.git({"reflog", "delete", "main@{2}"});
    plan = source.pushPlan({});
    check(plan.commits == 1 && plan.replaced == 1 && plan.foreign == 0, "commits put together");
    // Commits that weren't there when the user was asked stay here, whether they come on top or not.
    r.commit("c", "3\n", "Later");
    check(push(plan).starts_with("main has other commits by now, so nothing was pushed."), "another commit by now");
    same(there(), "Four\nThree again\nTwo\nOne\n", "isn't pushed");
    same(push(source.pushPlan({})), "", "until it is asked about");

    // Rebased, with commits of somebody else on the remote: known here, then not.
    r.there.git({"fetch", "-q"});
    r.there.git({"reset", "-q", "--hard", "origin/main"});
    r.here.write("c", "2\n");
    r.here.write("d", "1\n");
    r.here.git({"add", "-A"});
    r.here.git({"commit", "-q", "--amend", "-m", "Last"});
    r.push("b", "2\n", "Theirs");
    plan = source.pushPlan({});
    check(plan.replaced == 1 && plan.foreign == 0, "what isn't fetched isn't known");
    const std::string refused = push(plan);
    check(
        refused.starts_with("origin/main has changed on the remote since it was last fetched, so nothing was pushed."),
        "what nobody was asked about: " + refused);
    check(there().starts_with("Theirs\nLater\n"), "stays");
    source.fetch(true, quiet, {});
    check(push(plan).contains("nothing was pushed"), "also when it is fetched since the question");
    check(there().starts_with("Theirs\n"), "and stays again");
    plan = source.pushPlan({});
    check(plan.commits == 1 && plan.replaced == 2 && plan.foreign == 1, "one of them was never here");
    r.here.git({"fetch", "-q", "origin", "main"});
    r.here.git({"rebase", "-q", "--onto", "origin/main", "main~1"});
    plan = source.pushPlan({});
    check(plan.commits == 1 && plan.replaced == 0, "on top of them");
    same(push(plan), "", "an ordinary push again");
    r.here.git({"rebase", "-q", "--onto", "main~3", "main~1"});
    plan = source.pushPlan({});
    check(plan.commits == 1 && plan.replaced == 3 && plan.foreign == 0, "rebased: all of it was here");
    check(plan.there == r.here.git({"rev-parse", "origin/main"}) && push(plan).empty(), "pushed");
    check(there().starts_with("Last\nFour and five\n"), "replaced: " + there());

    // The last commit is taken back.
    r.here.git({"reset", "-q", "--hard", "main~1"});
    plan = source.pushPlan({});
    check(plan.commits == 0 && plan.replaced == 1 && plan.foreign == 0, "nothing new");
    // Without a reflog, or with one that has only what came later, nobody knows what was here.
    r.here.git({"reflog", "expire", "--expire=all", "refs/heads/main"});
    plan = source.pushPlan({});
    check(plan.replaced == 1 && plan.foreign == 1, "an expired reflog");
    fs::remove(r.here.folder.path / ".git/logs/refs/heads/main");
    r.here.git({"config", "core.logAllRefUpdates", "false"});
    r.commit("a", "5\n", "Other");
    plan = source.pushPlan({});
    check(plan.commits == 1 && plan.replaced == 1 && plan.foreign == 1, "no reflog");
    same(push(plan), "", "pushed, as the user was asked");
    check(there().starts_with("Other\nFour and five\n"), "replaced again: " + there());

    // To a branch of another name.
    r.here.git({"switch", "-q", "-c", "fix", "--track", "origin/main"});
    r.here.git({"config", "push.default", "upstream"});
    r.here.git({"commit", "-q", "--amend", "-m", "Other name"});
    plan = source.pushPlan({});
    check(plan.target == "main" && plan.replaced == 1, "the upstream's commits");
    same(push(plan), "", "pushed there");
    check(there().starts_with("Other name\n") && !r.refs().contains("heads/fix"), "to it alone: " + r.refs());
    r.here.git({"commit", "-q", "--amend", "-m", "Again"});
    r.here.git({"config", "push.default", "simple"});
    plan = source.pushPlan({});
    check(plan.publish && plan.replaced == 0 && plan.there.empty(),
          "published under its own name: nothing is replaced");
}

void testPublish() {
    Remote r, fork;
    auto source = r.here.source();
    r.here.git({"switch", "-q", "-c", "topic/ünï", "--no-track"});
    r.commit("a", "2\n", "Topic");
    auto plan = source.pushPlan({});
    check(plan.publish && plan.remote == "origin" && plan.target == "topic/ünï" && plan.commits == 1, "a new branch");
    r.here.git({"remote", "add", "fork", fork.url()});
    plan = source.pushPlan({});
    check(plan.remotes == std::vector{"fork"s, "origin"s} && plan.remote == "origin", "a choice of remotes");
    r.here.git({"config", "remote.pushDefault", "fork"});
    plan = source.pushPlan({});
    same(plan.remote, "fork", "the user's");
    source.push(plan, quiet, {});
    check(fork.refs().contains("refs/heads/topic/ünï Topic") && !r.refs().contains("topic"), "published there");
    same(source.info({}).upstream, "fork/topic/ünï", "which is its upstream now");

    // The branch's own remote to push to comes before all others.
    r.here.git({"config", "remote.pushDefault", "origin"});
    r.here.git({"switch", "-q", "-c", "forked", "--track", "origin/main"});
    r.here.git({"config", "branch.forked.pushRemote", "fork"});
    plan = source.pushPlan({});
    check(plan.publish && plan.remote == "fork" && plan.target == "forked", "the branch's pushRemote: " + plan.remote);
    r.here.git({"switch", "-q", "topic/ünï"});
    r.here.git({"branch", "-q", "-D", "forked"});

    // A branch of this name is on the remote already, with commits that aren't here: it becomes the upstream, so
    // that a pull can bring them in.
    r.there.git({"switch", "-q", "-c", "shared"});
    r.there.write("b", "theirs\n");
    r.there.commit("Theirs");
    r.there.git({"push", "-q", "origin", "shared"});
    r.there.git({"switch", "-q", "main"});
    r.here.git({"switch", "-q", "-c", "shared", "--no-track", "main"});
    r.commit("a", "mine\n", "Mine");
    plan = source.pushPlan({});
    check(plan.publish && plan.remote == "origin" && plan.target == "shared", "to be published");
    const std::string rejected = errorOf([&] { source.push(plan, quiet, {}); });
    check(rejected.contains("origin/shared is there already") && rejected.contains("upstream of shared now"), rejected);
    check(r.refs().contains("refs/heads/shared Theirs"), "nothing was pushed");
    same(source.info({}).upstream, "origin/shared", "it follows that one now");
    check(!source.info({}).upstreamGone && !r.here.git({"rev-parse", "refs/remotes/origin/shared"}).empty(),
          "which is known here, so that it can be pulled from");
    check(r.pull(source, PullWay::Merge).result == PullResult::Merged, "so a pull brings them in");
    plan = source.pushPlan({});
    check(!plan.publish && plan.target == "shared" && plan.commits == 2, "and a push takes both up");
    same(errorOf([&] { source.push(plan, quiet, {}); }), "", "which works");
    r.here.git({"switch", "-q", "topic/ünï"});
    runGit(r.up.path, {"update-ref", "-d", "refs/heads/shared"});

    // push.default and an upstream of another name.
    r.here.git({"config", "--unset", "remote.pushDefault"});
    r.here.git({"switch", "-q", "-c", "fix", "--track", "origin/main"});
    r.commit("a", "3\n", "Fix");
    plan = source.pushPlan({});
    check(plan.publish && plan.target == "fix" && plan.remote == "origin", "not to main: it only began there");
    r.here.git({"config", "push.default", "upstream"});
    plan = source.pushPlan({});
    check(!plan.publish && plan.target == "main", "unless the user wants that");
    r.here.git({"config", "push.default", "current"});
    plan = source.pushPlan({});
    check(plan.target == "fix" && plan.remote == "origin" && !plan.publish, "or its own, as the user wants");
    source.push(plan, quiet, {});
    check(r.refs() == "refs/heads/fix Fix\nrefs/heads/main One" && source.info({}).upstream == "origin/main",
          "pushed there: " + r.refs());

    // A branch that follows a local one is published, and goes on following that one.
    r.here.git({"config", "--unset", "push.default"});
    r.here.git({"switch", "-q", "-c", "stacked", "--track", "fix"});
    r.commit("a", "4\n", "Stacked");
    plan = source.pushPlan({});
    check(plan.publish && plan.target == "stacked" && plan.remote == "origin", "a local upstream: to be published");
    same(errorOf([&] { source.push(plan, quiet, {}); }), "", "which works");
    check(r.refs().contains("refs/heads/stacked Stacked"), "it is there: " + r.refs());
    same(r.here.git({"config", "branch.stacked.remote"}) + " " + r.here.git({"config", "branch.stacked.merge"}),
         ". refs/heads/fix", "and its upstream is the local branch still");
    plan = source.pushPlan({});
    check(!plan.publish && plan.followsLocal && plan.target == "stacked" && plan.commits == 0,
          "it is published by then, and nothing is left to push");
    r.here.git({"commit", "-q", "--amend", "-m", "Stacked again"});
    plan = source.pushPlan({});
    check(!plan.publish && plan.commits == 1 && plan.replaced == 1 && plan.foreign == 0 && !plan.there.empty(),
          "amended, the push is one that replaces a commit, which is asked about");
    same(errorOf([&] { source.push(plan, quiet, {}); }), "", "and works");
    check(r.refs().contains("refs/heads/stacked Stacked again"), "it is there: " + r.refs());
    same(r.here.git({"config", "branch.stacked.remote"}), ".", "its upstream is the local branch still");
    runGit(r.up.path, {"update-ref", "-d", "refs/heads/stacked"});

    r.here.git({"switch", "-q", "--detach"});
    same(errorOf([&] { (void)source.pushPlan({}); }), "HEAD is on no branch", "no branch");
    Repo alone{"alone"};
    auto none = alone.source();
    check(errorOf([&] { (void)none.pushPlan({}); }).contains("no remote"), "no remote");
    alone.git({"remote", "add", "origin", r.url()});
    same(errorOf([&] { (void)none.pushPlan({}); }), "There is no commit to push yet", "no commit");
}

/// Pulled from one remote, pushed to another: the push goes where git's would, and the upstream stays.
void testPushElsewhere() {
    Remote r, fork;
    auto source = r.here.source();
    const auto inFork = [&] { return runGit(fork.up.path, {"log", "--format=%s", "main"}).out; };
    r.here.git({"remote", "add", "fork", fork.url()});
    r.here.git({"config", "remote.pushDefault", "fork"});
    r.commit("a", "2\n", "Two");
    auto plan = source.pushPlan({});
    check(plan.remote == "fork" && plan.target == "main" && !plan.publish && plan.commits == 2 && plan.replaced == 0,
          std::format("to the fork, which isn't fetched: {}/{} {}", plan.remote, plan.target, plan.commits));
    same(errorOf([&] { source.push(plan, quiet, {}); }), "", "pushed");
    same(inFork(), "Two\nOne\n", "it is in the fork");
    same(r.refs(), "refs/heads/main One", "and not in origin");
    same(source.info({}).upstream, "origin/main", "whose branch is the upstream still");
    runGit(r.here.folder.path, {"push", "-q"});
    same(r.refs(), "refs/heads/main One", "(git itself pushes there too)");

    r.here.git({"config", "--unset", "remote.pushDefault"});
    r.here.git({"config", "branch.main.pushRemote", "fork"});
    r.here.git({"fetch", "-q", "fork"});
    r.commit("a", "3\n", "Three");
    plan = source.pushPlan({});
    check(plan.remote == "fork" && plan.target == "main" && !plan.publish && plan.commits == 1,
          "the branch's pushRemote, once it is fetched");
    r.here.git({"config", "push.default", "current"});
    check(source.pushPlan({}) == plan, "push.default=current is the same");
    r.here.git({"config", "--unset", "push.default"});
    same(errorOf([&] { source.push(plan, quiet, {}); }), "", "pushed");
    r.here.git({"commit", "-q", "--amend", "-m", "Three again"});
    plan = source.pushPlan({});
    check(plan.commits == 1 && plan.replaced == 1 && plan.there == r.here.git({"rev-parse", "fork/main"}),
          "what the fork's branch would lose");
    same(errorOf([&] { source.push(plan, quiet, {}); }), "", "a forced push");
    same(inFork(), "Three again\nTwo\nOne\n", "replaces it in the fork");
    same(r.refs(), "refs/heads/main One", "never in origin");
    same(source.info({}).upstream, "origin/main", "and the upstream is the same");
}

/// Pulled from one remote and pushed to another, which has its commits under other names only: the branch is made
/// there, and its upstream stays. What the other remote has that isn't here is fetched, not pulled.
void testPushNewElsewhere() {
    Remote r, fork;
    auto source = r.here.source();
    r.here.git({"remote", "add", "fork", fork.url()});
    r.here.git({"config", "remote.pushDefault", "fork"});
    r.there.git({"push", "-q", "origin", "main:feature"});
    r.here.git({"fetch", "-q", "origin"});
    r.here.git({"switch", "-q", "-c", "feature", "--track", "origin/feature"});
    r.here.git({"push", "-q", "fork", "feature:refs/heads/other"});
    r.here.git({"fetch", "-q", "fork"});
    git::PushPlan plan = source.pushPlan({});
    check(
        plan.remote == "fork" && plan.target == "feature" && !plan.publish && plan.isNew && plan.commits == 0 &&
            plan.replaced == 0,
        std::format("a new branch on the fork, without new commits: {}/{} {}", plan.remote, plan.target, plan.commits));
    same(errorOf([&] { source.push(plan, quiet, {}); }), "", "pushed");
    same(runGit(fork.up.path, {"for-each-ref", "--format=%(refname)", "refs/heads/feature"}).out,
         "refs/heads/feature\n", "it is on the fork");
    same(source.info({}).upstream, "origin/feature", "and its upstream is the same");
    check(!source.pushPlan({}).isNew, "(it isn't new there any more)");

    // Somebody else pushes to the fork's branch.
    r.there.git({"remote", "add", "fork", fork.url()});
    r.there.git({"fetch", "-q", "fork"});
    r.there.git({"switch", "-q", "-c", "feature", "fork/feature"});
    r.there.write("c", "theirs\n");
    r.there.commit("Theirs");
    r.there.git({"push", "-q", "fork", "feature"});
    r.commit("c", "ours\n", "Ours");
    plan = source.pushPlan({});
    check(!plan.isNew && plan.commits == 1 && plan.replaced == 0, "(as far as is known it only goes forward)");
    const std::string said = errorOf([&] { source.push(plan, quiet, {}); });
    check(said.contains("fork/feature has commits that aren't here") && said.contains("Fetch (f)") &&
              !said.contains("Pull") && !said.contains("pull"),
          "the fork has commits that a pull wouldn't bring in: " + said);
}

/// A remote that sends nothing for long ends a fetch or a push, unless the user's config says otherwise.
void testStall() {
    same(git::stallSettings("").size(), 4, "settings when the user has none");
    check(git::stallSettings("http.lowspeedtime 5\n").empty(), "none when the user has some");
    Remote r;
    auto source = r.here.source();
    hook(r.here.folder.path / ".git/hooks", "pre-push",
         "git config --get http.lowSpeedLimit > .git/seen; git config --get http.lowSpeedTime >> .git/seen");
    r.commit("a", "2\n", "Two");
    source.push(source.pushPlan({}), quiet, {});
    same(read(r.here, ".git/seen"), "1\n60\n", "a push is given them");
    r.here.git({"config", "http.lowSpeedTime", "600"});
    r.commit("a", "3\n", "Three");
    source.push(source.pushPlan({}), quiet, {});
    same(read(r.here, ".git/seen"), "600\n", "the user's own are kept");
}

/// What a remote may ask for, and one that says nothing.
void testSigningIn() {
    Remote r;
    r.commit("a", "2\n", "Two");
    const std::string ssh = (r.here.folder.path / ".git/ssh.sh").generic_string();
    const auto asksAs = [&](std::string_view script) { std::ofstream{ssh, std::ios::binary} << script << "\n"; };
    r.here.git({"config", "remote.origin.url", "someone@example.invalid:x.git"});
    r.here.git({"config", "core.sshCommand", "sh '" + ssh + "'"});
    auto source = r.here.source();

    asksAs(
        "\"$SSH_ASKPASS\" 'passphrase?' >&2 && echo answered >&2; (read x < /dev/tty) 2>/dev/null && echo asked >&2\n"
        "echo \"require $SSH_ASKPASS_REQUIRE\" >&2; echo 'Permission denied (publickey).' >&2; exit 255");
    const std::string key = errorOf([&] { source.fetch(true, quiet, {}); });
    check(key.contains("require force") && key.contains("Permission denied (publickey).") &&
              !key.contains("answered") && !key.contains("asked"),
          "a passphrase: " + key);
    check(key.ends_with("Run `git fetch` once in a terminal: there it can ask."), "what to do");
    asksAs("echo 'Host key verification failed.' >&2; exit 255");
    const std::string host = errorOf([&] { source.push(source.pushPlan({}), quiet, {}); });
    check(host.ends_with("Run `git push` once in a terminal: there it can ask."), "an unknown host: " + host);
    asksAs("printf 'protocol=https\\nhost=example.invalid\\n\\n' | git credential fill >&2; exit 1");
    const std::string user = errorOf([&] { source.fetch(true, quiet, {}); });
    check(user.contains("could not read Username for 'https://example.invalid': terminal prompts disabled") &&
              user.contains("Run `git fetch`"),
          "a user name: " + user);

    // The user's own ssh, and program that asks in a window.
    wrap::Environment own = testEnvironment;
    own.emplace_back("GIT_SSH_COMMAND", "sh '" + ssh + ".own'");
    own.emplace_back("SSH_ASKPASS", "my-askpass");
    std::ofstream{ssh + ".own", std::ios::binary} << "echo \"own $SSH_ASKPASS\" >&2; exit 1\n";
    git::GitProgram mine{r.here.folder.path, own};
    check(errorOf([&] { mine.fetch(true, quiet, {}); }).starts_with("own my-askpass"), "the user's own");

    // It can be stopped, with what it started.
    asksAs("touch '" + ssh + ".begun'; sleep 60; touch finished");
    std::stop_source stop;
    const auto start = std::chrono::steady_clock::now();
    {
        const std::jthread later{[&] {
            waitFor(ssh + ".begun");
            stop.request_stop();
        }};
        same(errorOf([&] { source.fetch(true, quiet, stop.get_token()); }), "Stopped", "one that never answers");
    }
    check(std::chrono::steady_clock::now() - start < 10s, "isn't waited for");
    same(source.finish([] {}), "", "nor told when the app is quit later");

    r.here.git({"config", "--unset", "core.sshCommand"});
    r.here.git({"config", "remote.origin.url", "http://someone:s3cret@127.0.0.1:1/x.git?token=s3cret"});
    for (const std::string& error : {errorOf([&] { source.fetch(true, quiet, {}); }),
                                     errorOf([&] { source.push(source.pushPlan({}), quiet, {}); })})
        check(error.contains("http://127.0.0.1:1/x.git") && !error.contains("s3cret") && !error.contains("someone"),
              "no password is shown: " + error);
}

// Branches

void testSwitch() {
    Remote r;
    auto source = r.here.source();
    r.here.git({"branch", "topic"});
    r.commit("a", "2\n", "Two");
    same(source.switchTo(RefKind::Branch, "topic", {}), "topic", "to a branch");
    same(subjects(r.here), "One", "its commits");
    r.here.write("b", "mine\n");
    same(source.switchTo(RefKind::Branch, "main", {}), "main", "a change that isn't in the way comes along");
    r.here.write("a", "mine\n");
    const std::string refused = errorOf([&] { source.switchTo(RefKind::Branch, "topic", {}); });
    check(refused.contains("would be overwritten by checkout:\n  a"), "one that is: " + refused);
    check(source.info({}).branch == "main" && r.here.git({"diff", "a"}).contains("+mine"), "nothing is done");
    r.here.git({"checkout", "-q", "a", "b"});

    r.there.git({"push", "-q", "origin", "main:feature/x", "main:topic"});
    r.here.git({"fetch", "-q"});
    same(source.switchTo(RefKind::Remote, "origin/feature/x", {}), "feature/x", "a remote's branch");
    same(source.info({}).upstream, "origin/feature/x", "is tracked");
    // A local one of the same name is taken only when it follows that one.
    same(errorOf([&] { (void)source.switchTo(RefKind::Remote, "origin/topic", {}); }),
         "topic is here already and follows no branch, not origin/topic", "one that follows none");
    same(source.info({}).branch, "feature/x", "isn't switched to");
    r.here.git({"branch", "-q", "--set-upstream-to=origin/topic", "topic"});
    same(source.switchTo(RefKind::Remote, "origin/topic", {}), "topic", "the local one that follows it");
    r.here.git({"remote", "add", "a/b", r.url()});
    r.here.git({"fetch", "-q", "a/b"});
    same(errorOf([&] { (void)source.switchTo(RefKind::Remote, "a/b/topic", {}); }),
         "topic is here already and follows origin/topic, not a/b/topic", "nor one of another remote");
    r.here.git({"branch", "-D", "feature/x"});
    same(source.switchTo(RefKind::Remote, "a/b/feature/x", {}), "feature/x", "of a remote with a slash");

    r.here.git({"tag", "main"}); // refs() calls the branch heads/main now
    check(std::ranges::contains(source.refs({}), "heads/main", &git::Ref::name), "a branch and a tag of one name");
    same(source.switchTo(RefKind::Branch, "heads/main", {}), "main", "the branch");
    same(source.info({}).branch, "main", "not the tag");
    for (const char* name : {"nosuch", "--detach", "v1", "-", "@{-1}x", "refs/tags/main"})
        same(errorOf([&] { source.switchTo(RefKind::Branch, name, {}); }), std::format("There is no branch {}", name),
             "not a branch");
    same(source.info({}).branch, "main", "still there");
}

void testCreate() {
    Remote r;
    auto source = r.here.source();
    r.commit("a", "2\n", "Two");
    const std::string first = r.here.git({"rev-parse", "HEAD~1"});
    source.createBranch("ünï/日本", first, {});
    check(source.info({}).branch == "ünï/日本" && subjects(r.here) == "One", "at a commit");
    source.createBranch("from-remote", r.here.git({"rev-parse", "origin/main"}), {});
    check(source.info({}).upstream.empty(), "which tracks nothing");
    for (const char* name : {"", "-x", "--detach", "a b", "a..b", "@{-1}", "-", "x.lock", "a~1", "/a", "a\nb"})
        check(errorOf([&] { source.createBranch(name, first, {}); }).contains("can't be a branch's name"),
              std::format("no name: '{}'", name));
    check(!errorOf([&] { source.createBranch("HEAD", first, {}); }).empty(), "nor this");
    same(errorOf([&] { source.createBranch("main", first, {}); }), "There is a branch main already", "one there is");
    check(!errorOf([&] { source.createBranch("x", "--orphan", {}); }).empty(), "a start that is an option");
    check(source.info({}).branch == "from-remote" && r.here.git({"branch"}).find("x.lock") == std::string::npos,
          "none of them did anything");
    r.here.write("a", "mine\n");
    check(errorOf([&] { source.createBranch("late", r.here.git({"rev-parse", "main"}), {}); }).contains("\n  a"),
          "a change in the way");
    check(!r.here.git({"branch"}).contains("late"), "the branch isn't made then");
}

void testDelete() {
    Remote r;
    auto source = r.here.source();
    const auto idOf = [&](const std::string& ref) { return r.here.git({"rev-parse", ref}); };
    const auto remove = [&](RefKind kind, const std::string& name) {
        source.deleteBranch(kind, name, idOf(name), quiet, {});
    };
    const auto branches = [&] {
        std::string out = r.here.git({"for-each-ref", "--format=%(refname:short)", "refs/heads"});
        std::ranges::replace(out, '\n', ',');
        return out;
    };
    r.here.git({"branch", "merged"});
    r.here.git({"switch", "-q", "-c", "topic"});
    r.commit("a", "2\n", "Two");
    r.commit("a", "3\n", "Three");
    check(errorOf([&] { remove(RefKind::Branch, "topic"); }).contains("topic"), "not the one that is checked out");
    r.here.git({"switch", "-q", "main"});

    check(source.onlyIn(RefKind::Branch, "merged", {}) == 0, "all of it is elsewhere");
    check(source.onlyIn(RefKind::Branch, "topic", {}) == 2, "commits of its own");
    r.here.git({"tag", "kept", "topic~1"});
    check(source.onlyIn(RefKind::Branch, "topic", {}) == 1, "a tag has one of them");
    r.here.git({"switch", "-q", "--detach", "topic"});
    check(source.onlyIn(RefKind::Branch, "topic", {}) == 0, "HEAD has them");
    r.here.git({"switch", "-q", "main"});

    remove(RefKind::Branch, "merged");
    same(branches(), "main,topic", "deleted");
    same(errorOf([&] { source.deleteBranch(RefKind::Branch, "topic", idOf("main"), quiet, {}); }),
         "topic has other commits by now. Look at it again.", "not with commits nobody was asked about");
    check(!errorOf([&] { source.deleteBranch(RefKind::Tag, "kept", idOf("kept"), quiet, {}); }).empty(), "nor a tag");
    r.here.git({"push", "-q", "origin", "topic", "topic:feature/x"});
    check(source.onlyIn(RefKind::Branch, "topic", {}) == 0, "a remote has them");
    r.here.git({"tag", "topic", "main"}); // refs() calls the branch heads/topic now
    remove(RefKind::Branch, "heads/topic");
    same(branches(), "main", "one that isn't merged");
    same(r.here.git({"tag"}), "kept\ntopic", "the tag of its name stays");
    check(r.refs().contains("refs/heads/topic Three"), "and the remote's one");

    check(source.onlyIn(RefKind::Remote, "origin/topic", {}) == 0, "two of the remote's branches have them");
    remove(RefKind::Remote, "origin/topic");
    check(!r.refs().contains("refs/heads/topic") && r.refs().contains("feature/x"), "on the remote: " + r.refs());
    check(!r.here.git({"branch", "-r"}).contains("origin/topic"), "and not known here any more");
    check(source.onlyIn(RefKind::Remote, "origin/feature/x", {}) == 1, "the last one with a commit");
    r.here.git({"remote", "set-head", "origin", "feature/x"});
    check(source.onlyIn(RefKind::Remote, "origin/feature/x", {}) == 1, "the remote's HEAD is no other branch");

    // Somebody pushed to it, then deleted it.
    r.there.git({"fetch", "-q"});
    r.there.git({"switch", "-q", "feature/x"});
    r.there.write("c", "1\n");
    r.there.commit("Theirs");
    r.there.git({"push", "-q", "origin", "feature/x"});
    const std::string refused = errorOf([&] { remove(RefKind::Remote, "origin/feature/x"); });
    check(refused.contains("isn't on the remote as it was last fetched"), "what is new there: " + refused);
    check(r.refs().contains("refs/heads/feature/x Theirs"), "stays");
    r.there.git({"push", "-q", "origin", ":feature/x"});
    const std::string gone = errorOf([&] { remove(RefKind::Remote, "origin/feature/x"); });
    check(gone.contains("git remote prune origin"), "one that is gone: " + gone);
}

} // namespace

int main() {
    if (!startGitTests()) return 1;
    const std::pair<std::string_view, void (*)()> tests[] = {{"fetch", testFetch},
                                                             {"pull", testPull},
                                                             {"pull only forward", testPullOnlyForward},
                                                             {"diverged", testDiverged},
                                                             {"long talk", testLongTalk},
                                                             {"conflicts", testConflicts},
                                                             {"push", testPush},
                                                             {"publish", testPublish},
                                                             {"signing in", testSigningIn},
                                                             {"switch", testSwitch},
                                                             {"create", testCreate},
                                                             {"delete", testDelete},
                                                             {"force push", testForcePush},
                                                             {"push elsewhere", testPushElsewhere},
                                                             {"push new elsewhere", testPushNewElsewhere},
                                                             {"stall", testStall},
                                                             {"leaving", testHookLeavesSomething}};
    return runTests(tests);
}
