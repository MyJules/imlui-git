// What talks to a remote about the branch that is checked out: fetching what it has there, and pushing.
export module git.pushing;

import std;

import git.messages;
import git.parse;
import git.queries;
import git.runner;
import git.text_pieces;
import git.types;
import wrap.process;

export namespace git {

enum class FetchFrom {
    Upstream, ///< the remote of the branch's upstream
    EveryRemote
};
void fetch(Git& git, FetchFrom from, const Progress& progress, const std::stop_token& stop);

/// What a push would do now.
[[nodiscard]] PushPlan pushPlan(Git& git, const std::stop_token& stop);
/// The branch `plan` names, and nothing else, if it is at the same commit still. Commits on the remote are replaced
/// only if the plan says so, and only the ones it was made for.
void push(Git& git, const PushPlan& plan, const Progress& progress, const std::stop_token& stop);

} // namespace git

module :private;

namespace git {

namespace {

/// What for-each-ref prints of a branch; "" for one without commits.
std::string fieldsOf(Git& git, const std::string& branch, std::string_view format, const std::stop_token& stop) {
    return git.readText({"for-each-ref", std::format("--format={}", format), std::format("{}{}", branchRefs, branch)},
                        stop);
}

/// How many commits of `there` aren't in `branch`, which is at the commit `id`, and never were by its reflog. Nothing
/// when git can't tell.
std::optional<int> neverIn(Git& git, const std::string& branch, const std::string& id, const std::string& there,
                           const std::stop_token& stop) {
    // All the commits the branch was at: one that can be reached from any of them was in it. Git prints none without a
    // reflog. Of a very long one the newest entries do: what is older counts as never here, which only warns more.
    const wrap::Output past = git.read(
        {"log", "--walk-reflogs", "--max-count=10000", "--format=%H", std::format("{}{}", branchRefs, branch), "--"},
        stop);
    std::string revisions = std::format("{}\n^{}\n", there, id);
    for (const auto line : past.out | std::views::split('\n'))
        if (!line.empty()) revisions += std::format("^{}\n", std::string_view{line});
    // In one walk, and not as arguments: they may be too many for a command line. Nothing is to be fetched for it.
    const wrap::Output output = git.change({"rev-list", "--count", "--ignore-missing", "--stdin"}, revisions,
                                           wrap::Errors::Apart, {{"GIT_NO_LAZY_FETCH", "1"}});
    int number = 0;
    const auto read = std::from_chars(output.out.data(), output.out.data() + output.out.size(), number);
    if (output.exitCode != 0 || read.ec != std::errc{}) return {};
    return number;
}

/// Makes the branch that `plan` would publish follow the one it was to be: a pull can bring in what that one has.
/// Not when the branch has an upstream already. Returns whether it does now.
bool follow(Git& git, const PushPlan& plan, const Progress& progress, const std::stop_token& stop) {
    const std::string key = std::format("branch.{}.", plan.branch);
    if (!setting(git, key + "merge", stop).empty()) return false;
    const bool follows =
        git.change({"config", key + "remote", plan.remote}).exitCode == 0 &&
        git.change({"config", key + "merge", std::format("{}{}", branchRefs, plan.target)}).exitCode == 0;
    // The remote's branch was never fetched, or the push would have known of its commits: without it here the
    // upstream would count as gone, and nothing could be pulled. What a fetch fails with, the pull says.
    if (follows)
        std::ignore = git.talk({"fetch", "--progress", "--end-of-options", plan.remote,
                                std::format("+{0}{1}:refs/remotes/{2}/{1}", branchRefs, plan.target, plan.remote)},
                               progress, stop);
    return follows;
}

} // namespace

void fetch(Git& git, FetchFrom from, const Progress& progress, const std::stop_token& stop) {
    Arguments arguments{"fetch", "--progress"};
    if (from == FetchFrom::EveryRemote) {
        arguments.emplace_back("--all");
    } else {
        const std::string name = currentBranch(git, stop);
        std::string remote = firstLine(fieldsOf(git, name, "%(upstream:remotename)", stop));
        // A branch without commits has no fields.
        if (remote.empty() && !exists(git, "HEAD", stop))
            remote = firstLine(git.read({"config", "--get", "branch." + name + ".remote"}, stop).out);
        if (remote.empty()) throw std::runtime_error{name + " has no upstream to pull from"};
        append(arguments, Arguments{"--end-of-options", remote});
    }
    const wrap::Output output = git.talk(std::move(arguments), progress, stop);
    if (output.exitCode != 0) throw std::runtime_error{failureText(output.err, "git fetch")};
}

PushPlan pushPlan(Git& git, const std::stop_token& stop) {
    PushPlan plan;
    plan.branch = currentBranch(git, stop);
    plan.remotes = remotes(git, stop);
    if (plan.remotes.empty()) throw std::runtime_error{"There is no remote to push to: `git remote add` names one"};
    const auto fields = parseNames(fieldsOf(
        git, plan.branch,
        "%(push:remotename)%00%(push)%00%(upstream:remotename)%00%(upstream:remoteref)%00%(objectname)%00", stop));
    if (fields.size() < 5) throw std::runtime_error{"There is no commit to push yet"};
    plan.id = fields[4];
    const std::string &pushRemote = fields[0], &push = fields[1], &remote = fields[2], &ref = fields[3];

    const std::string tracked = std::format("refs/remotes/{}/", pushRemote);
    // push.default and the like may name another branch than the upstream.
    const bool other = !pushRemote.empty() && push.starts_with(tracked);
    const bool follows = !remote.empty() && remote != "." && ref.starts_with(branchRefs);
    // As git, not to an upstream of another name by itself: a branch made from origin/main has that one.
    const std::string usually = setting(git, "push.default", stop);
    const bool sameName = follows && ref.substr(branchRefs.size()) == plan.branch;
    // Pulled from one remote and pushed to another (pushRemote, remote.pushDefault): git pushes the branch under its
    // own name there, also where for-each-ref names no branch to push to, as it does with push.default=simple.
    const bool elsewhere = follows && sameName && !other && pushRemote != remote &&
                           std::ranges::contains(plan.remotes, pushRemote) && usually != "upstream" &&
                           usually != "tracking";
    if (elsewhere) {
        // Not published: the upstream stays as the user has it, also when the branch isn't there yet.
        plan.remote = pushRemote;
        plan.target = plan.branch;
    } else if (follows && (other || sameName || usually == "upstream" || usually == "tracking")) {
        plan.remote = other ? pushRemote : remote;
        plan.target = other ? push.substr(tracked.size()) : ref.substr(branchRefs.size());
    } else {
        plan.publish = true;
        plan.target = plan.branch;
        // Where git itself would push the branch: its pushRemote, remote.pushDefault, then its upstream's remote.
        std::string usual = pushRemote;
        if (!std::ranges::contains(plan.remotes, usual))
            usual = firstLine(git.read({"config", "--get", "remote.pushDefault"}, stop).out);
        if (!std::ranges::contains(plan.remotes, usual)) usual = follows ? remote : "origin";
        plan.remote = std::ranges::contains(plan.remotes, usual) ? usual : plan.remotes.front();
    }
    const std::string there = commitAt(git, std::format("refs/remotes/{}/{}", plan.remote, plan.target), stop);
    plan.isNew = there.empty();
    // Published before, with its upstream left as it was: it is pushed again, and asked about what that replaces.
    plan.followsLocal = remote == ".";
    if (plan.followsLocal && !there.empty()) plan.publish = false;
    plan.commits = !there.empty() ? countCommits(git, {plan.id, "^" + there}, stop)
                                  : countCommits(git, {plan.id, "--not", "--remotes=" + plan.remote}, stop);
    if (plan.publish || there.empty()) return plan;
    plan.replaced = countCommits(git, {there, "^" + plan.id}, stop);
    if (plan.replaced == 0) return plan;
    plan.there = there;
    plan.foreign = neverIn(git, plan.branch, plan.id, there, stop).value_or(plan.replaced);
    return plan;
}

void push(Git& git, const PushPlan& plan, const Progress& progress, const std::stop_token& stop) {
    const std::string local = std::format("{}{}", branchRefs, plan.branch);
    if (commitAt(git, local, stop) != plan.id)
        throw std::runtime_error{plan.branch + " has other commits by now, so nothing was pushed. Look at it again."};
    const std::string target = std::format("{}{}", branchRefs, plan.target);
    const bool forced = plan.replaced > 0 && !plan.publish && !plan.there.empty();
    // A submodule's commits aren't pushed along; the user who wants that is told when they are missing there.
    std::string submodules = setting(git, "push.recurseSubmodules", stop);
    if (submodules.empty() && setting(git, "submodule.recurse", stop) != "true") submodules = "no";
    Arguments arguments{"push", "--progress", "--no-follow-tags",
                        std::format("--recurse-submodules={}", isOff(submodules) ? "no" : "check")};
    // A branch that follows a local one goes on following it: that was asked for (`git switch --track`), and a pull
    // would bring in something else from then on.
    const bool followsLocal = setting(git, std::format("branch.{}.remote", plan.branch), stop) == ".";
    if (plan.publish && !followsLocal) arguments.emplace_back("--set-upstream");
    // The remote replaces only the commits the user was asked about, and only by the ones asked about: of a name
    // git would take the commit it is at once the remote has answered.
    if (forced) arguments.push_back(std::format("--force-with-lease={}:{}", target, plan.there));
    append(arguments,
           Arguments{"--end-of-options", plan.remote, std::format("{}:{}", forced ? plan.id : local, target)});
    const wrap::Output output = git.talk(std::move(arguments), progress, stop);
    if (output.exitCode == 0) return;
    if (output.err.contains("(stale info)"))
        throw std::runtime_error{std::format("{0}/{1} has changed on the remote since it was last fetched, so "
                                             "nothing was pushed. Fetch, and look at it again. If it is gone "
                                             "there, `git remote prune {0}` takes it from the list.",
                                             plan.remote, plan.target)};
    if (output.err.contains("! [rejected]")) {
        const std::string there = std::format("{}/{}", plan.remote, plan.target);
        // Its upstream is a local branch, or on another remote: a pull wouldn't bring these in.
        const std::string upstreamRemote =
            firstLine(git.read({"config", "--get", std::format("branch.{}.remote", plan.branch)}, stop).out);
        if (plan.followsLocal || (!plan.publish && upstreamRemote != plan.remote))
            throw std::runtime_error{std::format("{} has commits that aren't here, so nothing was pushed. Fetch (f), "
                                                 "and P says what a push would replace.",
                                                 there)};
        if (!plan.publish || !follow(git, plan, progress, stop))
            throw std::runtime_error{std::format("{} has commits that aren't here. Pull first.", there)};
        throw std::runtime_error{std::format("{0} is there already, and has commits that aren't here, so nothing was "
                                             "pushed. It is the upstream of {1} now: pull them first.",
                                             there, plan.branch)};
    }
    throw std::runtime_error{failureText(output.err, "git push")};
}

} // namespace git
