// Texts of changed files with the changes of a stash in them, or without them, for what git refuses to do: it doesn't
// touch a file that has other changes.
export module git.rewriting;

import std;

import git.changed;
import git.disk;
import git.runner;
import git.scratch;
import wrap.process;

export namespace git {

/// A file's text on the disk, and the one it is to get.
struct Rewrite {
    std::string was, now;
};
/// By git's paths.
using Rewrites = std::map<std::string, Rewrite>;

/// The text `ours` of the file `path` with what makes another version of it out of the version `base`, two blobs' ids;
/// nullopt when both have changed the same lines, or it is no text.
[[nodiscard]] std::optional<std::string> mergedText(Git& git, const std::string& path, const std::string& ours,
                                                    const std::string& base, const std::string& other);
/// What becomes of the files that a stash changes, as `stashed` says, and that are changed on the disk too, in other
/// lines. Empty also when one of them can't have both.
[[nodiscard]] Rewrites besideChanges(Git& git, const std::vector<Changed>& stashed, const std::vector<Changed>& here);

/// Writes those that are still as they were. Returns the others.
std::vector<std::string> writeRewrites(Git& git, const Rewrites& files);

} // namespace git

module :private;

namespace git {

namespace fs = std::filesystem;

std::optional<std::string> mergedText(Git& git, const std::string& path, const std::string& ours,
                                      const std::string& base, const std::string& other) {
    const auto version = [&](const std::string& id, bool asOnDisk) {
        return git.changeText(asOnDisk ? Arguments{"cat-file", "--filters", "--path=" + path, id}
                                       : Arguments{"cat-file", "blob", id});
    };
    const Scratch scratch{git.repository().own};
    writeFile(scratch.file("ours"), ours);
    // With the line ends git would write, then with its own: an editor may have saved the file with these. Only the
    // lines that change are another text then, and all the others stay as they are.
    for (const bool asOnDisk : {true, false}) {
        Arguments arguments{"merge-file", "--stdout", "--quiet", textOf(scratch.file("ours"))};
        for (const auto& [name, id] : {std::pair{"base", base}, {"other", other}}) {
            writeFile(scratch.file(name), version(id, asOnDisk));
            arguments.push_back(textOf(scratch.file(name)));
        }
        if (wrap::Output output = git.change(std::move(arguments), {}, wrap::Errors::Apart); output.exitCode == 0)
            return std::move(output.out);
    }
    return {};
}

Rewrites besideChanges(Git& git, const std::vector<Changed>& stashed, const std::vector<Changed>& here) {
    Rewrites files;
    const Disk disk{git.repository().root};
    for (const Changed& file : stashed) {
        const auto found = std::ranges::find_if(
            here, [&](const Changed& other) { return other.path == file.path && other.unstaged != '.'; });
        if (found == here.end()) continue;
        if (!found->hasNewText() || !file.before.isFile() || file.before.mode != file.after.mode) return {};
        if (!isFile(disk.pathTo(file.path))) return {}; // as a FIFO, which has no text
        std::string now = readFile(disk.pathTo(file.path));
        std::optional<std::string> both = mergedText(git, file.path, now, file.before.id, file.after.id);
        if (!both) return {};
        files[file.path] = {.was = std::move(now), .now = std::move(*both)};
    }
    return files;
}

std::vector<std::string> writeRewrites(Git& git, const Rewrites& files) {
    const Disk disk{git.repository().root};
    std::vector<std::string> failed;
    for (const auto& [path, text] : files) {
        const fs::path file = disk.pathTo(path);
        // A name that nothing has: one that an app left when it was killed isn't in the way of the next.
        fs::path written = file;
        written += std::format(".imlui_git-{:08x}", std::random_device{}());
        std::error_code ec;
        try {
            if (readFile(file) != text.was || fs::exists(fs::symlink_status(written, ec))) {
                failed.push_back(path);
                continue;
            }
            // Beside it first: the file must not be lost when the disk is full.
            writeFile(written, text.now);
            const fs::perms had = fs::status(file).permissions();
            fs::permissions(written, had);
            // Windows replaces no file that may not be written, which git itself does: the new one may not either.
            const bool readOnly = (had & fs::perms::owner_write) == fs::perms::none;
            if (readOnly) fs::permissions(file, fs::perms::owner_write, fs::perm_options::add);
            try {
                fs::rename(written, file);
            } catch (const std::exception&) {
                if (readOnly) fs::permissions(file, had, ec);
                throw;
            }
        } catch (const std::exception&) {
            fs::remove(written, ec);
            failed.push_back(path);
        }
    }
    return failed;
}

} // namespace git
