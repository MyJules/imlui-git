// Making, switching and deleting branches.
export module git.branching;

import std;

import git.messages;
import git.parse;
import git.queries;
import git.runner;
import git.text_pieces;
import git.types;
import wrap.process;

export namespace git {

/// To a branch, or to the local one of a remote's, which is made if there is none. Returns its name.
std::string switchTo(Git& git, RefKind kind, const std::string& name);
/// A new branch at the commit `from`, and to it.
void createBranch(Git& git, const std::string& name, const std::string& from);
/// How many commits a branch has that no other branch or tag has, as far as is known: they are lost with it.
[[nodiscard]] int onlyIn(Git& git, RefKind kind, const std::string& name, const std::stop_token& stop);
/// Deletes a branch that is still at the commit `id`, whether it is merged or not.
void deleteBranch(Git& git, const std::string& name, const std::string& id);
/// The same with a remote's one there, for everybody. Here only what is known of it goes.
void deleteRemoteBranch(Git& git, const std::string& name, const std::string& id, const Progress& progress,
                        const std::stop_token& stop);

} // namespace git

module :private;

namespace git {

namespace {

/// The branch's name without "refs/heads/" or the like. Throws when it isn't at the commit `id` any more.
std::string branchAt(Git& git, RefKind kind, const std::string& name, const std::string& id) {
    const std::string full = fullName(git, kind, name);
    if (firstLine(git.readText({"rev-parse", "--verify", full})) != id)
        throw std::runtime_error{name + " has other commits by now. Look at it again."};
    return full.substr(prefixOf(kind).size());
}

} // namespace

std::string switchTo(Git& git, RefKind kind, const std::string& name) {
    const std::string full = fullName(git, kind, name);
    std::string local = full.substr(prefixOf(kind).size());
    if (kind == RefKind::Remote) local = splitRemote(git, local).second;
    Arguments arguments{"switch", "--no-guess", "--no-overwrite-ignore"};
    const std::string localFull = std::format("{}{}", branchRefs, local);
    if (kind == RefKind::Remote && !exists(git, localFull)) {
        append(arguments, Arguments{"--track", "--create", local, "--end-of-options", full});
    } else {
        // A local one of that name is the remote's only when it tracks it: it may follow another remote's. Ref names
        // have no spaces.
        if (kind == RefKind::Remote) {
            const std::string upstream = firstLine(git.readText(
                {"for-each-ref", "--format=%(upstream) %(upstream:short)", "--end-of-options", localFull}));
            const std::size_t space = upstream.find(' ');
            if (upstream.substr(0, space) != full) {
                const std::string follows = space == 0 || space == std::string::npos
                                                ? "follows no branch"
                                                : "follows " + upstream.substr(space + 1);
                throw std::runtime_error{
                    cleanText(std::format("{} is here already and {}, not {}", local, follows, name))};
            }
        }
        append(arguments, Arguments{"--end-of-options", local});
    }
    git.changeOrThrow(std::move(arguments));
    return cleanText(local);
}

void createBranch(Git& git, const std::string& name, const std::string& from) {
    // It takes `@{-1}` and the like too, and answers with another name.
    const wrap::Output checked = git.read({"check-ref-format", "--branch", name});
    if (checked.exitCode != 0 || firstLine(checked.out) != name)
        throw std::runtime_error{std::format("\"{}\" can't be a branch's name", cleanText(name))};
    if (exists(git, std::format("{}{}", branchRefs, name)))
        throw std::runtime_error{"There is a branch " + name + " already"};
    git.changeOrThrow({"switch", "--no-track", "--no-overwrite-ignore", "--create", name, "--end-of-options", from});
}

int onlyIn(Git& git, RefKind kind, const std::string& name, const std::stop_token& stop) {
    const std::string full = fullName(git, kind, name);
    const std::string called = full.substr(prefixOf(kind).size());
    Arguments arguments{full, "--not"};
    if (exists(git, "HEAD", stop) && git.read({"symbolic-ref", "--quiet", "HEAD"}, stop).exitCode != 0)
        arguments.emplace_back("HEAD"); // on no branch: it has commits of its own
    // Each --exclude is for the next one of the three.
    if (kind == RefKind::Remote) {
        append(arguments, Arguments{"--branches", "--exclude=" + called,
                                    "--exclude=" + splitRemote(git, called).first + "/HEAD", "--remotes", "--tags"});
    } else {
        append(arguments, Arguments{"--exclude=" + called, "--branches", "--remotes", "--tags"});
    }
    return countCommits(git, std::move(arguments), stop);
}

void deleteBranch(Git& git, const std::string& name, const std::string& id) {
    git.changeOrThrow({"branch", "-D", "--end-of-options", branchAt(git, RefKind::Branch, name, id)});
}

void deleteRemoteBranch(Git& git, const std::string& name, const std::string& id, const Progress& progress,
                        const std::stop_token& stop) {
    const auto [remote, there] = splitRemote(git, branchAt(git, RefKind::Remote, name, id));
    const std::string target = std::format("{}{}", branchRefs, there);
    // The remote deletes it only if nobody has pushed to it since it was fetched.
    const wrap::Output output =
        git.talk({"push", "--progress", "--no-follow-tags", "--recurse-submodules=no",
                  std::format("--force-with-lease={}:{}", target, id), "--end-of-options", remote, ":" + target},
                 progress, stop);
    if (output.exitCode == 0) return;
    if (output.err.contains("(stale info)"))
        throw std::runtime_error{std::format("{} isn't on the remote as it was last fetched: fetch, and look at it "
                                             "again. If it is gone there, `git remote prune {}` takes it from the "
                                             "list.",
                                             name, remote)};
    throw std::runtime_error{failureText(output.err, "git push --delete")};
}

} // namespace git
