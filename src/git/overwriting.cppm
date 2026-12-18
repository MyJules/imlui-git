// Keeps git from overwriting or deleting the user's files that it doesn't know: looks for them before a merge, a rebase
// or a stash that comes back. git.in_the_way says why git itself doesn't.
export module git.overwriting;

import std;

import git.disk;
import git.in_the_way;
import git.messages;
import git.parse;
import git.path_text;
import git.queries;
import git.runner;
import git.text_pieces;

export namespace git {

/// What a merge of `other` with a commit of its own may bring in.
[[nodiscard]] Arrivals arrivalsOfMerge(Git& git, const std::string& other);
/// What a rebase onto `other` brings into the files on its way, commit by commit.
[[nodiscard]] Arrivals arrivalsOfRebase(Git& git, const std::string& other);
/// What the rebase that waits brings in when it goes on.
[[nodiscard]] Arrivals arrivalsLeft(Git& git);
/// What undoing the rebase that waits brings back.
[[nodiscard]] Arrivals arrivalsOfAbort(Git& git);
/// What isn't in the index any more since the last commit: undoing that brings it back.
[[nodiscard]] std::vector<std::string> takenOut(Git& git);

/// Throws when git would overwrite a file it doesn't know, with what is brought in.
void refuseToOverwrite(Git& git, Arrivals arrivals);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// The commits named by the steps of a rebase, as its file lists them, a line each.
std::string commitsOfSteps(const std::string& steps) {
    constexpr std::string_view takeOne[] = {"pick", "p", "reword", "r", "edit", "e", "squash", "s", "fixup", "f"};
    std::string ids;
    for (const auto line : std::views::split(steps, '\n')) {
        std::istringstream words{std::string{std::string_view{line}}};
        std::string step, word;
        words >> step >> word;
        const bool isMerge = step == "merge" || step == "m"; // "-C commit label", or only a label
        if (!isMerge && !std::ranges::contains(takeOne, step)) continue;
        if (word == "-C" || word == "-c")
            words >> word;
        else if (isMerge)
            continue;
        (ids += word) += '\n';
    }
    return ids;
}

/// What the commit or tree `after` has that `before` hasn't.
Arrivals arrivalsBetween(Git& git, const std::string& before, const std::string& after) {
    return parseArrivals(git.readText(
        {"diff-tree", "-r", "-z", "--raw", "--no-abbrev", "--find-renames", "--end-of-options", before, after}));
}

/// What each of the commits `ids` changes, a line each.
Arrivals arrivalsOfEach(Git& git, const std::string& ids) {
    return parseArrivals(git.changeText({"diff-tree", "--stdin", "--root", "-r", "-m", "-z", "--raw", "--no-abbrev",
                                         "--no-commit-id", "--find-renames"},
                                        ids));
}

/// What the commits `ids` bring in on top of `onto`, one after the other. They were made for `head`.
Arrivals arrivalsOfSteps(Git& git, const std::string& ids, const std::string& head, const std::string& onto) {
    Arrivals all = arrivalsOfEach(git, ids);
    // Folders that were moved there take the commits' new files along.
    const std::string base = firstLine(git.read({"merge-base", "--end-of-options", head, onto}).out);
    if (!base.empty()) append(all.renames, arrivalsBetween(git, base, onto).renames);
    return all;
}

} // namespace

Arrivals arrivalsOfMerge(Git& git, const std::string& other) {
    Arrivals all;
    for (const auto line :
         std::views::split(git.read({"merge-base", "--all", "--end-of-options", "HEAD", other}).out, '\n')) {
        const std::string base{std::string_view{line}};
        if (base.empty()) continue;
        for (const char* side : {"HEAD", other.c_str()}) {
            const Arrivals some = arrivalsBetween(git, base, side);
            append(all.paths, some.paths);
            append(all.renames, some.renames);
        }
    }
    return all;
}

Arrivals arrivalsOfRebase(Git& git, const std::string& other) {
    Arrivals all = arrivalsOfSteps(git, git.readText({"rev-list", other + "..HEAD"}), "HEAD", other);
    append(all.paths, arrivalsBetween(git, "HEAD", other).paths); // it begins with the other branch's files
    return all;
}

Arrivals arrivalsLeft(Git& git) {
    const fs::path own = git.repository().own;
    const bool byPatches = !fs::exists(own / "rebase-merge"); // the older way, --apply
    const fs::path folder = own / (byPatches ? "rebase-apply" : "rebase-merge");
    const auto textIn = [&](const std::string& name) {
        std::ifstream file{folder / name, std::ios::binary};
        return std::string{std::istreambuf_iterator{file}, {}};
    };
    const std::string onto = firstLine(textIn("onto")), head = firstLine(textIn("orig-head"));
    std::string ids;
    bool goesBack = false; // to a state it was at before, as with --rebase-merges
    if (byPatches) {
        const auto numberIn = [&](const std::string& name) { return std::atoi(textIn(name).c_str()); };
        for (int step = numberIn("next") + 1; step <= numberIn("last"); ++step) {
            const std::string mail = textIn(std::format("{:04}", step)); // "From <id> <date>"
            if (mail.starts_with("From ")) ids += mail.substr(5, mail.find(' ', 5) - 5) + "\n";
        }
    } else {
        const std::string left = textIn("git-rebase-todo");
        goesBack = ("\n" + left).contains("\nreset ");
        ids = commitsOfSteps(goesBack ? textIn("done") + "\n" + left : left);
    }
    // They may be short.
    if (!ids.empty()) ids = git.changeText({"rev-list", "--no-walk=unsorted", "--stdin"}, ids);
    Arrivals all = arrivalsOfSteps(git, ids, head, onto);
    if (goesBack) append(all.paths, arrivalsBetween(git, "HEAD", onto).paths);
    return all;
}

Arrivals arrivalsOfAbort(Git& git) {
    const fs::path own = git.repository().own;
    std::string head; // where the branch was
    for (const char* folder : {"rebase-merge", "rebase-apply"})
        std::ifstream{own / folder / "orig-head"} >> head;
    Arrivals back;
    if (!head.empty()) back.paths = arrivalsBetween(git, "HEAD", head).paths;
    append(back.paths, takenOut(git));
    return back;
}

std::vector<std::string> takenOut(Git& git) {
    return parseNames(git.readText({"diff", "--cached", "--no-renames", "--diff-filter=D", "--name-only", "-z"}));
}

void refuseToOverwrite(Git& git, Arrivals arrivals) {
    append(arrivals.paths, alongRenames(arrivals));
    const std::vector<std::string> files =
        inTheWay(Disk{git.repository().root}, arrivals.paths, parseNames(git.readText({"ls-files", "-z"})));
    if (files.empty()) return;
    throw std::runtime_error{listed("Git doesn't know these files, and would overwrite them, so nothing was done. Move "
                                    "or delete them first:",
                                    shownPaths(files))};
}

} // namespace git
