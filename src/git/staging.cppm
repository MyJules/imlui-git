// What goes into the index, and out of it again: whole files, or lines of one.
export module git.staging;

import std;

import git.disk;
import git.file_diffs;
import git.messages;
import git.parse;
import git.path_text;
import git.pick_lines;
import git.queries;
import git.runner;
import git.text_pieces;
import git.types;
import wrap.process;

export namespace git {

/// Whether a file in conflict with lines as git writes them around a conflict is staged all the same.
enum class Markers { Refuse, Allow };
/// The files as they are on the disk, gone ones too. One in conflict is resolved.
void stage(Git& git, const std::vector<std::string>& paths, Markers markers = Markers::Refuse);
void unstage(Git& git, const std::vector<std::string>& paths);
/// All but the files in conflict, and the untracked folders that are repositories of their own: those it returns, as
/// shown, with a slash.
std::vector<std::string> stageAll(Git& git);
void unstageAll(Git& git);

/// Stages these lines of what isn't staged in `path`, or unstages them of what is: places in Diff::lines from 1 on, of
/// added and deleted ones. Throws when the diff isn't the one with this `stamp` any more.
void pickLinesOf(Git& git, const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                 Section section);

/// The files are in the index as in the last commit then. `names` are git's paths.
void resetFiles(Git& git, const std::vector<std::string>& names);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// Whether a line starts as one git writes around a conflict: seven of a sign, or as many as the file's
/// conflict-marker-size says, which is more for a file that has such lines of its own.
bool isMarker(std::string_view line) {
    constexpr std::size_t least = 7;
    if (line.empty() || !std::string_view{"<|>"}.contains(line.front())) return false;
    const std::size_t end = line.find_first_not_of(line.front());
    return end != std::string_view::npos && end >= least && line[end] == ' ';
}

/// Whether a file has lines as git writes them around a conflict.
bool hasMarkers(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(path, ec))) return false;
    std::ifstream file{path, std::ios::binary};
    for (std::string line; std::getline(file, line);)
        if (isMarker(line)) return true;
    return false;
}

void addFiles(Git& git, const std::vector<std::string>& names) {
    if (!names.empty())
        git.changeOrThrow({"--literal-pathspecs", "add", "--all", "--pathspec-from-file=-", "--pathspec-file-nul"},
                          pathspecs(names));
}

/// The untracked folders that are repositories of their own, which `git add` would stage as such, with only a warning:
/// git's paths, without the slash. `byFolder`: the work tree's files, the untracked ones by folder.
std::vector<std::string> otherRepositories(Git& git, const std::vector<WorkFile>& byFolder) {
    constexpr std::size_t named = 100; // folders: of more all are looked in, rather than a long command line
    std::vector<std::string> folders;
    for (const WorkFile& file : byFolder)
        if (file.unstaged == Change::Untracked && file.path.ends_with('/')) folders.push_back(file.path);
    if (folders.empty()) return {};
    // Listed each, untracked files are never folders: but for a repository, whose files git doesn't look at. read()
    // makes the paths literal, and runs no filter of the repository for a status.
    Arguments arguments{"status", "--porcelain=v2", "-z", "--ignore-submodules=all", untrackedOption(Untracked::Each)};
    if (folders.size() <= named) append(arguments, onlyThese(folders));
    std::vector<std::string> found;
    for (const WorkFile& file : parseStatus(git.readText(std::move(arguments))).files)
        if (file.unstaged == Change::Untracked && file.path.ends_with('/'))
            found.push_back(file.path.substr(0, file.path.size() - 1));
    return found;
}

/// All of them, or `names`, but the repositories `left`, which it returns as shown. One that can't be read, as while
/// another program has it, doesn't keep the others out.
std::vector<std::string> addAll(Git& git, const std::vector<std::string>* names, const std::vector<std::string>& left) {
    Arguments arguments{"add", "--all", "--ignore-errors"};
    std::vector<std::string> specs;
    if (left.empty()) {
        arguments.insert(arguments.begin(), "--literal-pathspecs");
        if (names) specs = *names;
    } else {
        // --literal-pathspecs would take "exclude" for a part of a name: each is literal by its own word instead.
        if (names)
            for (const std::string& name : *names)
                specs.push_back(":(top,literal)" + name);
        else
            specs.emplace_back(":(top)");
        for (const std::string& repository : left)
            specs.push_back(":(top,exclude,literal)" + repository);
    }
    if (!specs.empty()) append(arguments, Arguments{"--pathspec-from-file=-", "--pathspec-file-nul"});
    // Exclusions alone would be all the rest.
    const wrap::Output output =
        names && names->empty() ? wrap::Output{} : git.change(std::move(arguments), pathspecs(specs));
    std::vector<std::string> shown;
    for (const std::string& repository : left)
        shown.push_back(shownPath(repository) + "/");
    if (output.exitCode == 0) return shown;
    const std::string untouched =
        left.empty() ? "" : listed("These are repositories of their own, so they weren't staged:", shown);
    const std::string said = failureText(output.out, "git add");
    // 1: some of them couldn't be added, which --ignore-errors has it go on after. Else nothing was.
    const bool others = output.exitCode == 1 && output.out.contains("unable to index file");
    if (!others) throw std::runtime_error{said};
    throw std::runtime_error{
        std::format("{}{}\n\nThe other files are staged.", said, untouched.empty() ? "" : "\n\n" + untouched)};
}

} // namespace

void resetFiles(Git& git, const std::vector<std::string>& names) {
    // Never without names: git would forget that a merge is going on.
    if (!names.empty())
        git.changeOrThrow({"--literal-pathspecs", "reset", "--quiet", "--pathspec-from-file=-", "--pathspec-file-nul"},
                          pathspecs(names));
}

void stage(Git& git, const std::vector<std::string>& paths, Markers markers) {
    const std::vector<std::string> conflicted = conflicts(git);
    std::vector<std::string> names;
    for (const std::string& path : paths) {
        names.push_back(gitPath(path));
        if (markers == Markers::Refuse && std::ranges::contains(conflicted, names.back()) &&
            hasMarkers(git.repository().root / pathOf(names.back())))
            throw std::runtime_error{path + " still has conflict markers"};
    }
    addFiles(git, names);
}

void unstage(Git& git, const std::vector<std::string>& paths) {
    const std::vector<std::string> conflicted = conflicts(git);
    std::vector<std::string> names;
    for (const std::string& path : paths) {
        names.push_back(gitPath(path));
        // The versions to choose from would be gone.
        if (std::ranges::contains(conflicted, names.back())) throw std::runtime_error{path + " is in conflict"};
    }
    resetFiles(git, names);
}

std::vector<std::string> stageAll(Git& git) {
    const std::vector<WorkFile> files = workFiles(git, Untracked::ByFolder);
    const std::vector<std::string> left = otherRepositories(git, files);
    if (conflicts(git).empty()) return addAll(git, nullptr, left);
    std::vector<std::string> names;
    for (const WorkFile& file : files) {
        if (!file.unstaged || file.unstaged == Change::Conflicted) continue;
        if (file.path.ends_with('/') && std::ranges::contains(left, file.path.substr(0, file.path.size() - 1)))
            continue;
        names.push_back(file.path);
        if (file.unstaged == Change::Renamed) names.push_back(file.oldPath);
    }
    return names.empty() && left.empty() ? std::vector<std::string>{} : addAll(git, &names, left);
}

void unstageAll(Git& git) {
    std::vector<std::string> names;
    for (const WorkFile& file : workFiles(git, Untracked::None)) {
        if (!file.staged || file.unstaged == Change::Conflicted) continue;
        names.push_back(file.path);
        if (!file.oldPath.empty()) names.push_back(file.oldPath);
    }
    resetFiles(git, names);
}

void pickLinesOf(Git& git, const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                 Section section) {
    const bool staged = section == Section::Staged;
    const std::string name = gitPath(path);
    const auto changed = [&] { return std::runtime_error{path + " has changed since: look at it again"}; };
    const std::runtime_error whole{"Of " + path + " only all can be staged or unstaged"};
    if (stamp.empty()) throw whole;
    const WorkPatch work = workPatch(git, name, section);
    const auto file = patchFile(work.text);
    if (work.diff.stamp != stamp || !file) throw changed();

    // What the index has has to be the diff's one side: "H 100644 id 0<tab>path", "H" without any flag.
    const std::string &inIndex = staged ? file->newMode : file->oldMode,
                      &other = staged ? file->oldMode : file->newMode;
    const std::string& id = staged ? file->newId : file->oldId;
    bool known = false;
    for (const std::string& entry : parseNames(git.readText({"ls-files", "--stage", "-v", "-z", "--", name}))) {
        if (!entry.ends_with("\t" + name)) continue;
        known = true;
        if (!entry.starts_with("H ")) throw std::runtime_error{"git is told not to look at " + path};
        // One that was only named to git has an entry too, of an empty file.
        if (inIndex.empty() ? staged || work.untracked : !entry.contains(" " + id + " ")) throw changed();
    }
    if (!known && !inIndex.empty()) throw whole; // the diff is of a file in the folder that this one replaces
    if (work.untracked && !ignoredOf(git, {name}).empty()) throw std::runtime_error{"git is told to ignore " + path};

    // The new file is written as it is, rather than by `git apply`: that has no say then in line ends, filters and
    // whitespace, by the user's config or the attributes, nor does it have to find the place again.
    const std::string old = file->oldMode.empty() ? "" : git.readText({"cat-file", "blob", file->oldId});
    const std::string now = pickLines(old, work.text, lines, section);
    if (now.empty() && other.empty())
        return git.changeOrThrow({"update-index", "--force-remove", "-z", "--stdin"}, pathspecs({name}));
    const std::string blob = firstLine(git.changeText({"hash-object", "-w", "--stdin"}, now));
    std::string mode = inIndex.empty() ? other : inIndex;
    if (work.untracked && isOff(setting(git, "core.fileMode"))) mode = "100644"; // as `git add`
    Arguments arguments{"update-index", "--add"};
    // As `git add` a file takes the place of a folder that is gone. Nothing staged has to give way to one that returns.
    if (!staged) arguments.emplace_back("--replace");
    append(arguments, Arguments{"--cacheinfo", std::format("{},{},{}", mode, blob, name)});
    git.changeOrThrow(std::move(arguments));
}

} // namespace git
