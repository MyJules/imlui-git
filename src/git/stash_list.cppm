// The stashes there are: commits that git keeps in a list of their own.
export module git.stash_list;

import std;

import git.parse;
import git.queries;
import git.runner;
import git.text_pieces;
import wrap.process;

export namespace git {

/// The newest stash's id; "" without one.
[[nodiscard]] std::string newestStash(Git& git);
/// What git calls the stash `id` now: "stash@{2}". Throws when it isn't there any more.
[[nodiscard]] std::string stashName(Git& git, const std::string& id);
void dropStash(Git& git, const std::string& id);

/// Makes one of the commits a stash consists of. Returns its id.
std::string commitTree(Git& git, const std::string& tree, const std::vector<std::string>& parents,
                       const std::string& message);

} // namespace git

module :private;

namespace git {

std::string newestStash(Git& git) {
    return firstLine(git.read({"rev-parse", "--verify", "--quiet", "refs/stash"}).out);
}

std::string stashName(Git& git, const std::string& id) {
    const std::vector<std::string> all =
        exists(git, "refs/stash") ? parseNames(git.readText({"log", "-z", "--walk-reflogs", "--no-color",
                                                             "--no-decorate", "--format=%H", "refs/stash", "--"}))
                                  : std::vector<std::string>{};
    const auto found = std::ranges::find(all, id);
    if (found == all.end()) throw std::runtime_error{"That stash isn't there any more"};
    return std::format("stash@{{{}}}", found - all.begin());
}

void dropStash(Git& git, const std::string& id) { git.changeOrThrow({"stash", "drop", "--quiet", stashName(git, id)}); }

std::string commitTree(Git& git, const std::string& tree, const std::vector<std::string>& parents,
                       const std::string& message) {
    Arguments arguments{"-c", "i18n.commitEncoding=UTF-8", "commit-tree", tree};
    for (const std::string& parent : parents)
        append(arguments, Arguments{"-p", parent});
    // As `git stash` does for one who hasn't told git a name.
    wrap::Environment who;
    for (const char* role : {"AUTHOR", "COMMITTER"})
        if (git.change({"var", std::format("GIT_{}_IDENT", role)}, {}, wrap::Errors::Apart).exitCode != 0) {
            who.emplace_back(std::format("GIT_{}_NAME", role), "git");
            who.emplace_back(std::format("GIT_{}_EMAIL", role), "git@stash");
        }
    return firstLine(git.changeText(std::move(arguments), message + "\n", who));
}

} // namespace git
