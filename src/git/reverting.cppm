// Throwing changes of files away.
export module git.reverting;

import std;

import git.disk;
import git.messages;
import git.parse;
import git.path_text;
import git.queries;
import git.revert_ways;
import git.runner;
import git.staging;
import git.types;
import wrap.process;

export namespace git {

/// What reverting these would do: what isn't staged in them goes, or what is. A folder ("new/") is for what is
/// untracked in it now.
[[nodiscard]] RevertPlan revertPlan(Git& git, const std::vector<std::string>& paths, Section section,
                                    const std::stop_token& stop);
/// The files `plan` names that are still as it says, and nothing else. Throws when some weren't, or couldn't be.
void revert(Git& git, const RevertPlan& plan);

// Its parts, with git's paths:

/// What a revert would do with files as they are now.
[[nodiscard]] std::vector<RevertFile> revertWays(Git& git, const std::vector<std::string>& names, Section section,
                                                 const std::stop_token& stop = {});
/// Deletes files if they are untracked, and the folders that leaves empty. Returns why it couldn't, "" if it could.
std::string deleteFiles(Git& git, const std::vector<std::string>& names);
/// The same for bringing them back as they are in the index, or with Staged as in the last commit, in the index too.
std::string restoreFiles(Git& git, const std::vector<std::string>& names, Section section);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// The files of a plan by what is to be done with them.
struct RevertSteps {
    std::vector<std::string> changed;   ///< nothing: they aren't as in the plan any more
    std::vector<std::string> forgotten; ///< they go from the index
    std::vector<std::string> reset;     ///< only the index gets the last commit's again
    std::vector<std::string> deleted, restored;
};

RevertSteps revertSteps(const std::vector<RevertFile>& files, const std::map<std::string, RevertFile>& now) {
    RevertSteps steps;
    for (const RevertFile& file : files) {
        if (const auto is = now.find(file.path); is == now.end() || is->second != file) {
            steps.changed.push_back(file.path);
            continue;
        }
        if (file.way == RevertWay::Restore) steps.restored.push_back(file.path);
        if (file.way == RevertWay::Delete) steps.deleted.push_back(file.path);
        if (file.change == Change::Added)
            steps.forgotten.push_back(file.path);
        else if (file.way == RevertWay::Unstage)
            steps.reset.push_back(file.path);
    }
    return steps;
}

} // namespace

std::vector<RevertFile> revertWays(Git& git, const std::vector<std::string>& names, Section section,
                                   const std::stop_token& stop) {
    if (std::ranges::all_of(names, [](const std::string& name) { return name.empty(); })) return {};
    // Of these files alone: git looks at all the others too, else.
    const Arguments only = onlyThese(names);
    const auto ask = [&](Arguments arguments) {
        append(arguments, only);
        return git.readText(std::move(arguments), stop);
    };
    GitSays says{// Without renames: then each path has its own change.
                 .status = ask({"status", "--porcelain=v2", "-z", "--no-renames", "--untracked-files=all",
                                "--ignore-submodules=dirty"}),
                 .flags = ask({"ls-files", "-v", "-z"}),
                 .ignored = [&](const std::vector<std::string>& some) { return ignoredOf(git, some); },
                 .added =
                     [&] {
                         return parseNames(git.readText({"diff", "--cached", "--ita-visible-in-index",
                                                         "--diff-filter=A", "--no-renames", "--name-only", "-z"},
                                                        stop));
                     }};
    if (!only.empty())
        says.addedIn = [&](const std::vector<std::string>& folders) {
            // Of all files, when the folders are too many for a command line.
            Arguments arguments{"diff", "--cached", "--diff-filter=A", "--no-renames", "--name-only", "-z"};
            append(arguments, onlyThese(folders));
            return parseNames(git.readText(std::move(arguments), stop));
        };
    return decideRevert(says, names, section, git.repository(stop).root);
}

RevertPlan revertPlan(Git& git, const std::vector<std::string>& paths, Section section, const std::stop_token& stop) {
    RevertPlan plan{.staged = section == Section::Staged, .files = revertWays(git, gitPaths(paths), section, stop)};
    for (RevertFile& file : plan.files)
        file.path = shownPath(file.path);
    return plan;
}

void revert(Git& git, const RevertPlan& plan) {
    const Section section = sectionOf(plan.staged);
    std::vector<RevertFile> files;
    std::vector<std::string> names;
    for (const RevertFile& file : plan.files) {
        if (file.way == RevertWay::Leave) continue;
        files.push_back(file);
        names.push_back(files.back().path = gitPath(file.path));
    }
    std::map<std::string, RevertFile> now;
    for (RevertFile& file : revertWays(git, names, section))
        now[file.path] = std::move(file);
    RevertSteps steps = revertSteps(files, now);

    // While the index can't be written nothing is begun.
    if (!steps.forgotten.empty() || !steps.restored.empty()) git.changeOrThrow({"update-index", "--force-write-index"});
    if (!steps.forgotten.empty())
        git.changeOrThrow({"update-index", "--force-remove", "-z", "--stdin"}, pathspecs(steps.forgotten));
    resetFiles(git, steps.reset);

    // Before the others, which may need their place.
    std::string said = deleteFiles(git, steps.deleted); // why it didn't work
    Disk disk{git.repository().root};
    std::vector<std::string> failed;
    std::ranges::copy_if(steps.deleted, std::back_inserter(failed),
                         [&](const std::string& path) { return disk.type(path) != fs::file_type::not_found; });
    std::erase_if(steps.restored, [&](const std::string& path) {
        const fs::file_type type = disk.type(path);
        const bool there = type != fs::file_type::not_found && type != fs::file_type::directory;
        if (disk.canHold(path, {}) && (!there || now.at(path).there)) return false;
        failed.push_back(path);
        return true;
    });
    if (const std::string why = restoreFiles(git, steps.restored, section); !why.empty()) {
        said += why;
        // git goes on after a file it can't write.
        Names undone;
        const auto look = [&](Section some) {
            for (const RevertFile& file : revertWays(git, steps.restored, some))
                undone.insert(file.path);
        };
        look(Section::Unstaged);
        if (section == Section::Staged) look(Section::Staged);
        append(failed, undone);
    }

    if (failed.empty() && steps.changed.empty()) return;
    std::string text =
        std::format("{} of {} files were reverted.", files.size() - failed.size() - steps.changed.size(), files.size());
    if (!steps.changed.empty())
        text += listed("\n\nChanged since the question, so left alone:", shownPaths(steps.changed));
    if (!failed.empty()) text += listed("\n\nNot reverted:", shownPaths(failed));
    if (!said.empty()) text += "\n\n" + failureText(said, "git restore");
    throw std::runtime_error{text};
}

std::string deleteFiles(Git& git, const std::vector<std::string>& names) {
    std::string said;
    // It takes names only as arguments, of which Windows allows 32,767 characters.
    constexpr std::size_t most = 24'000;
    for (auto next = names.begin(); next != names.end();) {
        Arguments arguments{"--literal-pathspecs", "clean", "--force", "--quiet", "--"};
        for (std::size_t size = 0; next != names.end() && (size == 0 || size + next->size() < most); ++next) {
            size += next->size() + 3; // a space and quotes
            arguments.push_back(*next);
        }
        if (const wrap::Output output = git.change(std::move(arguments)); output.exitCode != 0) said += output.out;
    }
    const Disk disk{git.repository().root};
    for (const std::string& name : names)
        disk.removeEmptyFolders(name);
    return said;
}

std::string restoreFiles(Git& git, const std::vector<std::string>& names, Section section) {
    if (names.empty()) return {};
    Arguments arguments{"--literal-pathspecs", "restore", "--quiet", "--no-recurse-submodules", "--worktree"};
    if (section == Section::Staged) append(arguments, Arguments{"--staged", "--source=HEAD"});
    append(arguments, Arguments{"--pathspec-from-file=-", "--pathspec-file-nul"});
    const wrap::Output output = git.change(std::move(arguments), pathspecs(names));
    return output.exitCode == 0 ? "" : output.out;
}

} // namespace git
