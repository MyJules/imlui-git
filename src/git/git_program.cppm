// A Source that asks the `git` program, and the half of it that changes the repository. These are the user's own
// actions, so here git does what it does on a command line: the hooks, filters, signing and credential helpers of the
// user and of the repository run. Only the terminal is the app's: whatever would ask there fails instead.
export module git.git_program;

import std;

import git.change_lock;
import git.git_reader;
import git.in_the_way;
import git.parse;
import git.path_text;
import git.pick_lines;
import git.revert;
import git.source;
import git.stash_part;
import git.types;
import wrap.process;

export namespace git {

class GitProgram final : public GitReader {
public:
    explicit GitProgram(std::filesystem::path folder, wrap::Environment environment = wrap::environment());

    void stage(const std::vector<std::string>& paths, std::stop_token stop) override;
    void unstage(const std::vector<std::string>& paths, std::stop_token stop) override;
    void stageAll(std::stop_token stop) override;
    void unstageAll(std::stop_token stop) override;
    RevertPlan revertPlan(const std::vector<std::string>& paths, bool staged, std::stop_token stop) override;
    void revert(const RevertPlan& plan, std::stop_token stop) override;
    std::string makeCommit(const std::string& message, std::stop_token stop) override;
    Signs signs(std::stop_token stop) override;
    void stageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                    std::stop_token stop) override;
    void unstageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                      std::stop_token stop) override;
    std::string amend(const std::string& id, const std::string& message, std::stop_token stop) override;
    std::string preparedMessage(std::stop_token stop) override;
    void stash(const StashRequest& request, std::stop_token stop) override;
    Unstashed unstash(const std::string& id, bool keep, std::stop_token stop) override;
    void dropStash(const std::string& id, std::stop_token stop) override;
    void fetch(bool all, const Progress& progress, std::stop_token stop) override;
    Pulled integrate(PullWay way, std::stop_token stop) override;
    void abortMerge(std::stop_token stop) override;
    Distance distance(RefKind kind, const std::string& name, std::stop_token stop) override;
    Pulled mergeIn(RefKind kind, const std::string& name, const Checkout& into, std::stop_token stop) override;
    Pulled rebaseOnto(RefKind kind, const std::string& name, const Checkout& rebased, std::stop_token stop) override;
    Pulled continueRebase(bool skip, int step, std::stop_token stop) override;
    void abortRebase(std::stop_token stop) override;
    PushPlan pushPlan(std::stop_token stop) override;
    void push(const PushPlan& plan, const Progress& progress, std::stop_token stop) override;
    std::string switchTo(RefKind kind, const std::string& name, std::stop_token stop) override;
    void createBranch(const std::string& name, const std::string& from, std::stop_token stop) override;
    int onlyIn(RefKind kind, const std::string& name, std::stop_token stop) override;
    void deleteBranch(RefKind kind, const std::string& name, const std::string& id, const Progress& progress,
                      std::stop_token stop) override;

    /// ChangeLock::finish().
    std::string finish(const std::function<void()>& waits) { return m_changes.finish(waits); }

private:
    /// Runs git to its end, whatever happens to the app.
    /// `apart`: wrap::runToEnd()'s, for an output that is read by this program.
    /// `extra`: variables it gets too.
    wrap::Output write(Arguments arguments, std::string_view input = {}, bool apart = false,
                       const wrap::Environment& extra = {});
    /// The same; throws what it says went wrong.
    void writeOrThrow(Arguments arguments, std::string_view input = {});

    /// `amended`: the commit to replace.
    std::string writeCommit(const std::string& message, const std::optional<std::string>& amended,
                            const std::stop_token& stop);
    /// What git calls the stash `id` now: "stash@{2}".
    std::string stashName(const std::string& id);
    void drop(const std::string& id);
    /// The newest stash's id; "" without one.
    std::string newestStash();
    /// Stashes only what is staged or only one file, on top of the commit `head`.
    void stashPart(const StashRequest& request, const std::string& head);
    /// The changed files, each with its own change: a rename is two of them.
    std::vector<Changed> changed();
    /// What two commits or trees have different.
    std::vector<Changed> between(const std::string& before, const std::string& after);
    /// The first line git prints; throws what it says went wrong.
    std::string answer(Arguments arguments, std::string_view input = {}, const wrap::Environment& extra = {});
    std::string commitTree(const std::string& tree, const std::vector<std::string>& parents,
                           const std::string& message);
    /// The file's text `ours` with what makes another version of it out of the version `base`; nullopt when both have
    /// changed the same lines, or it is no text.
    std::optional<std::string> merged(const std::string& path, const std::string& ours, const std::string& base,
                                      const std::string& other);
    /// A file's text on the disk, and the one it is to get.
    struct Rewrite {
        std::string was, now;
    };
    using Rewrites = std::map<std::string, Rewrite>;
    /// What becomes of the files that a stash changes, as `stashed` says, and that are changed on the disk too, in other
    /// lines. Empty also when one of them can't have both.
    Rewrites besideChanges(const std::vector<Changed>& stashed, const std::vector<Changed>& here);
    /// The stash `id` with the files `left` unchanged; `files`: all it changes.
    std::string without(const std::string& id, std::vector<Changed> files, const Rewrites& left);
    /// Writes those that are still as they were. Returns the others.
    std::vector<std::string> rewrite(const Rewrites& files);
    /// Puts the version of a file in the index that has only some `lines` of its diff staged, or unstaged.
    void pick(const std::string& path, const std::string& stamp, const std::vector<int>& lines, bool staged);

    void add(const std::vector<std::string>& names);
    void reset(const std::vector<std::string>& names);
    /// What a revert would do with files as they are now.
    std::vector<RevertFile> toRevert(const std::vector<std::string>& names, bool staged, const std::stop_token& stop);
    /// Those of `names` that git is told to ignore, whether it tracks them or not.
    std::vector<std::string> ignored(const std::vector<std::string>& names);
    /// Deletes files if they are untracked, and the folders that leaves empty. Adds why it couldn't to `said`.
    void clean(const std::vector<std::string>& names, std::string& said);
    /// Returns why it couldn't, "" if it could.
    std::string restore(const std::vector<std::string>& names, bool staged);
    /// What the commit or tree `after` has that `before` hasn't.
    Arrivals arrivals(const std::string& before, const std::string& after);
    /// What each of the commits `ids` changes, a line each.
    Arrivals arrivalsOf(const std::string& ids);
    /// What a rebase of the commits `ids` brings into the files on its way, when `onto` and `base` is where both begin.
    Arrivals rebaseArrivals(const std::string& ids, const std::string& head, const std::string& onto);
    /// What the rebase that waits brings in when it goes on.
    Arrivals arrivalsLeft();
    /// What isn't in the index any more since the last commit: undoing that brings it back.
    std::vector<std::string> takenOut();
    /// Throws when git would overwrite a file it doesn't know, with what is brought in.
    void keepOthersFiles(Arrivals arrivals);
    std::vector<std::string> conflicts();


    /// Runs git for a command that talks to a remote: killed by `stop`. Its errors come without its progress.
    wrap::Output talk(Arguments arguments, const Progress& progress, const std::stop_token& stop);
    /// The value of a setting in lower case; "" without one.
    std::string setting(const std::string& name, const std::stop_token& stop = {});
    int count(Arguments revisions, const std::stop_token& stop = {});
    /// The commit `revision` names, "" when there is none.
    std::string commitAt(const std::string& revision, const std::stop_token& stop = {});
    /// How many commits of `there` aren't in `branch`, which is at the commit `id`, and never were by its reflog.
    /// Nothing when git can't tell.
    std::optional<int> neverIn(const std::string& branch, const std::string& id, const std::string& there,
                               const std::stop_token& stop);
    /// The branch that is checked out; throws without one.
    std::string branch(const std::stop_token& stop = {});
    /// What for-each-ref prints of a branch; "" for one without commits.
    std::string fieldsOf(const std::string& branch, std::string_view format, const std::stop_token& stop = {});
    /// A ref's whole name; throws when there is none.
    std::string fullName(RefKind kind, const std::string& name);
    /// "origin/topic" as the remote and the branch's name there.
    std::pair<std::string, std::string> splitRemote(const std::string& name);
    /// Throws when another commit can't be brought into the checked out branch now. Returns that one's name.
    std::string branchToChange();
    /// The same when it isn't the branch the user was asked about, at the same commit.
    void requireCheckout(const Checkout& asked);
    /// Whether a branch without commits of its own may just move forward, by the user's config.
    bool movesForward(std::string forward = {});
    /// `command`: for messages, what one types for it.
    Pulled merge(Pulled pulled, const std::string& other, bool fastForward, std::string_view command);
    Pulled rebase(Pulled pulled, const std::string& other, bool keepMerges, std::string_view command);

    const wrap::Environment m_environment;
    ChangeLock m_changes;
};

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// Git's variables that say which repository, what its output looks like, or which program shows or edits a text.
constexpr std::string_view dropped[] = {"GIT_DIR",
                                        "GIT_WORK_TREE",
                                        "GIT_INDEX_FILE",
                                        "GIT_OBJECT_DIRECTORY",
                                        "GIT_ALTERNATE_OBJECT_DIRECTORIES",
                                        "GIT_COMMON_DIR",
                                        "GIT_NAMESPACE",
                                        "GIT_PREFIX",
                                        "GIT_QUARANTINE_PATH",
                                        "GIT_SHALLOW_FILE",
                                        "GIT_GRAFT_FILE",
                                        "GIT_LITERAL_PATHSPECS",
                                        "GIT_GLOB_PATHSPECS",
                                        "GIT_NOGLOB_PATHSPECS",
                                        "GIT_ICASE_PATHSPECS",
                                        "GIT_EDITOR",
                                        "GIT_SEQUENCE_EDITOR",
                                        "GIT_PAGER",
                                        "GIT_TERMINAL_PROMPT",
                                        "GPG_TTY",
                                        "LANGUAGE",
                                        "SSH_ASKPASS_REQUIRE"};

std::string upper(std::string_view text) {
    std::string out;
    for (const char c : text)
        out += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    return out;
}

wrap::Environment writeEnvironment(wrap::Environment environment) {
    bool asks = false; // the user has a program that asks in a window
    std::erase_if(environment, [&](const auto& variable) {
        const std::string name = upper(variable.first);
        asks |= name == "SSH_ASKPASS" && !variable.second.empty();
        return name.starts_with("GIT_TRACE") || std::ranges::contains(dropped, name);
    });
    environment.emplace_back("LANGUAGE", "en"); // its messages are read
    environment.emplace_back("GIT_EDITOR", "false");
    environment.emplace_back("GIT_TERMINAL_PROMPT", "0");
    environment.emplace_back("SSH_ASKPASS_REQUIRE", "force"); // ssh would ask in the terminal
    if (!asks) {
        std::erase_if(environment, [](const auto& variable) { return upper(variable.first) == "SSH_ASKPASS"; });
        environment.emplace_back("SSH_ASKPASS", "false");
    }
    return environment;
}

/// For `--pathspec-from-file=-`.
std::string pathspecs(const std::vector<std::string>& paths) {
    std::string out;
    for (const std::string& path : paths)
        (out += path) += '\0';
    return out;
}

/// Whether a file has lines as git writes them around a conflict.
bool hasMarkers(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(path, ec))) return false;
    std::ifstream file{path, std::ios::binary};
    for (std::string line; std::getline(file, line);)
        if (line.starts_with("<<<<<<< ") || line.starts_with("||||||| ") || line.starts_with(">>>>>>> ")) return true;
    return false;
}

std::string listed(std::string text, const std::vector<std::string>& paths) {
    constexpr std::size_t most = 20;
    for (const std::string& path : paths | std::views::take(most))
        text += "\n  " + cleanText(path);
    if (paths.size() > most) text += std::format("\n  and {} more", paths.size() - most);
    return text;
}


std::string readFile(const fs::path& path) {
    std::ifstream file{path, std::ios::binary};
    if (!file) throw std::runtime_error{cleanText(textOf(path)) + " can't be read"};
    return {std::istreambuf_iterator{file}, {}};
}

void writeFile(const fs::path& path, std::string_view text) {
    std::ofstream file{path, std::ios::binary};
    file << text;
    file.close();
    if (!file) throw std::runtime_error{cleanText(textOf(path)) + " can't be written"};
}

/// Removes the folders of a file that is gone, as long as they are empty.
void removeEmptyFolders(const Disk& disk, std::string_view name) {
    std::error_code ec;
    for (std::size_t at = 0; (at = name.rfind('/')) != std::string_view::npos;) {
        name = name.substr(0, at);
        if (!fs::remove(disk.pathTo(name), ec)) break; // one that has something in it isn't removed
    }
}

/// A folder among git's own for files that are needed for a moment, as an index of one's own.
class Scratch {
public:
    explicit Scratch(const fs::path& own) : m_folder{own / std::format("imlui_git-{:08x}", std::random_device{}())} {
        fs::create_directory(m_folder);
    }
    ~Scratch() {
        std::error_code ec;
        fs::remove_all(m_folder, ec);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;

    [[nodiscard]] fs::path file(const char* name) const { return m_folder / name; }

private:
    fs::path m_folder;
};

std::string firstLine(std::string_view text) { return std::string{text.substr(0, text.find('\n'))}; }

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

constexpr std::string_view heads = "refs/heads/";
constexpr std::size_t maxErrors = 64 * 1024; ///< what is kept of what a fetch or a push says

std::string_view prefixOf(RefKind kind) {
    return kind == RefKind::Remote ? "refs/remotes/" : kind == RefKind::Tag ? "refs/tags/" : heads;
}

/// What tells a long text from another one.
std::string digest(std::string_view text) {
    return std::format("{:x} {:x}", text.size(), std::hash<std::string_view>{}(text));
}

bool isOff(std::string_view setting) {
    return setting == "false" || setting == "no" || setting == "off" || setting == "0";
}

} // namespace

GitProgram::GitProgram(fs::path folder, wrap::Environment environment)
    : GitReader{std::move(folder), environment}, m_environment{writeEnvironment(std::move(environment))} {}


wrap::Output GitProgram::write(Arguments arguments, std::string_view input, bool apart,
                               const wrap::Environment& extra) {
    const Repository at = repository({});
    arguments.insert_range(arguments.begin(), at.named);
    wrap::Environment environment = m_environment;
    for (const auto& [name, value] : extra) {
        std::erase_if(environment, [&](const auto& variable) { return variable.first == name; });
        environment.emplace_back(name, value);
    }
    return wrap::runToEnd({.file = at.git,
                           .arguments = std::move(arguments),
                           .folder = at.root,
                           .environment = std::move(environment),
                           .read = {},
                           .readError = {}},
                          input, apart);
}

void GitProgram::writeOrThrow(Arguments arguments, std::string_view input) {
    const std::vector<std::string> names{"add", "reset", "commit", "merge", "rebase", "stash", "switch", "update-index"};
    const auto name = std::ranges::find_first_of(arguments, names);
    const std::string command = "git " + (name == arguments.end() ? arguments.front() : *name);
    const wrap::Output output = write(std::move(arguments), input);
    if (output.exitCode != 0) throw std::runtime_error{failureText(output.out, command)};
}

std::vector<std::string> GitProgram::conflicts() {
    std::vector<std::string> paths;
    // Up to three entries for each: "mode id stage\tpath".
    for (const std::string& entry : parseNames(text({"ls-files", "--unmerged", "-z"}, {})))
        if (std::string path = entry.substr(entry.find('\t') + 1); paths.empty() || paths.back() != path)
            paths.push_back(std::move(path));
    return paths;
}


void GitProgram::stage(const std::vector<std::string>& paths, std::stop_token stop) {
    m_changes.run(stop, "staging", [&] {
        const std::vector<std::string> conflicted = conflicts();
        std::vector<std::string> names;
        for (const std::string& path : paths) {
            names.push_back(gitPath(path));
            if (std::ranges::contains(conflicted, names.back()) &&
                hasMarkers(repository({}).root / pathOf(names.back())))
                throw std::runtime_error{path + " still has conflict markers"};
        }
        add(names);
    });
}

void GitProgram::unstage(const std::vector<std::string>& paths, std::stop_token stop) {
    m_changes.run(stop, "unstaging", [&] {
        const std::vector<std::string> conflicted = conflicts();
        std::vector<std::string> names;
        for (const std::string& path : paths) {
            names.push_back(gitPath(path));
            // The versions to choose from would be gone.
            if (std::ranges::contains(conflicted, names.back())) throw std::runtime_error{path + " is in conflict"};
        }
        reset(names);
    });
}

void GitProgram::stageAll(std::stop_token stop) {
    m_changes.run(stop, "staging", [&] {
        if (conflicts().empty()) return writeOrThrow({"add", "--all"});
        std::vector<std::string> names;
        for (const WorkFile& file : workFiles("normal", {})) {
            if (!file.unstaged || file.unstaged == Change::Conflicted) continue;
            names.push_back(file.path);
            if (file.unstaged == Change::Renamed) names.push_back(file.oldPath);
        }
        add(names);
    });
}

void GitProgram::unstageAll(std::stop_token stop) {
    m_changes.run(stop, "unstaging", [&] {
        std::vector<std::string> names;
        for (const WorkFile& file : workFiles("no", {})) {
            if (!file.staged || file.unstaged == Change::Conflicted) continue;
            names.push_back(file.path);
            if (!file.oldPath.empty()) names.push_back(file.oldPath);
        }
        reset(names);
    });
}

void GitProgram::add(const std::vector<std::string>& names) {
    if (!names.empty())
        writeOrThrow({"--literal-pathspecs", "add", "--all", "--pathspec-from-file=-", "--pathspec-file-nul"},
                     pathspecs(names));
}

void GitProgram::reset(const std::vector<std::string>& names) {
    // Never without names: git would forget that a merge is going on.
    if (!names.empty())
        writeOrThrow({"--literal-pathspecs", "reset", "--quiet", "--pathspec-from-file=-", "--pathspec-file-nul"},
                     pathspecs(names));
}

std::vector<RevertFile> GitProgram::toRevert(const std::vector<std::string>& names, bool staged,
                                             const std::stop_token& stop) {
    const GitSays says{// Without renames: then each path has its own change.
                       .status = text({"status", "--porcelain=v2", "-z", "--no-renames", "--untracked-files=all",
                                       "--ignore-submodules=dirty"},
                                      stop),
                       .flags = text({"ls-files", "-v", "-z"}, stop),
                       .ignored = [&](const std::vector<std::string>& some) { return ignored(some); },
                       .added =
                           [&] {
                               return parseNames(text({"diff", "--cached", "--ita-visible-in-index", "--diff-filter=A",
                                                       "--no-renames", "--name-only", "-z"},
                                                      stop));
                           }};
    return revertFiles(says, names, staged, repository(stop).root);
}

std::vector<std::string> GitProgram::ignored(const std::vector<std::string>& names) {
    if (names.empty()) return {};
    // It takes no --literal-pathspecs. With the "./" no name is magic, and patterns aren't looked for.
    std::vector<std::string> here;
    for (const std::string& name : names)
        here.push_back("./" + name);
    const wrap::Output output = write({"check-ignore", "--no-index", "-z", "--stdin"}, pathspecs(here), true);
    if (output.exitCode > 1) throw std::runtime_error{failureText(output.err, "git check-ignore")}; // 1: none
    std::vector<std::string> found = parseNames(output.out);
    for (std::string& name : found)
        name.erase(0, 2);
    return found;
}

RevertPlan GitProgram::revertPlan(const std::vector<std::string>& paths, bool staged, std::stop_token stop) {
    std::vector<std::string> names;
    for (const std::string& path : paths)
        names.push_back(gitPath(path));
    RevertPlan plan{.staged = staged, .files = toRevert(names, staged, stop)};
    for (RevertFile& file : plan.files)
        file.path = shownPath(file.path);
    return plan;
}

void GitProgram::revert(const RevertPlan& plan, std::stop_token stop) {
    m_changes.run(stop, "reverting", [&] {
        std::vector<RevertFile> files = plan.files;
        std::erase_if(files, [](const RevertFile& file) { return file.way == RevertWay::Leave; });
        std::vector<std::string> names;
        for (RevertFile& file : files)
            names.push_back(file.path = gitPath(file.path));
        std::map<std::string, RevertFile> now;
        for (RevertFile& file : toRevert(names, plan.staged, {}))
            now[file.path] = file;

        std::vector<std::string> changed, forgotten, reset, deleted, restored;
        for (const RevertFile& file : files) {
            if (const auto is = now.find(file.path); is == now.end() || is->second != file) {
                changed.push_back(file.path);
                continue;
            }
            if (file.way == RevertWay::Restore) restored.push_back(file.path);
            if (file.way == RevertWay::Delete) deleted.push_back(file.path);
            if (file.change == Change::Added)
                forgotten.push_back(file.path);
            else if (file.way == RevertWay::Unstage)
                reset.push_back(file.path);
        }
        // While the index can't be written nothing is begun.
        if (!forgotten.empty() || !restored.empty()) writeOrThrow({"update-index", "--force-write-index"});
        if (!forgotten.empty()) writeOrThrow({"update-index", "--force-remove", "-z", "--stdin"}, pathspecs(forgotten));
        this->reset(reset);

        std::string said; // why it didn't work
        // Before the others, which may need their place.
        clean(deleted, said);
        Disk disk{repository({}).root};
        std::vector<std::string> failed;
        std::ranges::copy_if(deleted, std::back_inserter(failed),
                             [&](const std::string& path) { return disk.type(path) != fs::file_type::not_found; });
        std::erase_if(restored, [&](const std::string& path) {
            const fs::file_type type = disk.type(path);
            const bool there = type != fs::file_type::not_found && type != fs::file_type::directory;
            if (disk.canHold(path, {}) && (!there || now.at(path).there)) return false;
            failed.push_back(path);
            return true;
        });
        if (const std::string why = restore(restored, plan.staged); !why.empty()) {
            said += why;
            // git goes on after a file it can't write.
            Names undone;
            for (const bool staged : {false, plan.staged})
                for (const RevertFile& file : toRevert(restored, staged, {}))
                    undone.insert(file.path);
            failed.append_range(undone);
        }

        if (failed.empty() && changed.empty()) return;
        for (auto* some : {&failed, &changed})
            for (std::string& path : *some)
                path = shownPath(path);
        std::string text =
            std::format("{} of {} files were reverted.", files.size() - failed.size() - changed.size(), files.size());
        if (!changed.empty()) text += listed("\n\nChanged since the question, so left alone:", changed);
        if (!failed.empty()) text += listed("\n\nNot reverted:", failed);
        if (!said.empty()) text += "\n\n" + failureText(said, "git restore");
        throw std::runtime_error{text};
    });
}

void GitProgram::clean(const std::vector<std::string>& names, std::string& said) {
    // It takes names only as arguments, of which Windows allows 32,767 characters.
    constexpr std::size_t most = 24'000;
    for (auto next = names.begin(); next != names.end();) {
        Arguments arguments{"--literal-pathspecs", "clean", "--force", "--quiet", "--"};
        for (std::size_t size = 0; next != names.end() && (size == 0 || size + next->size() < most); ++next) {
            size += next->size() + 3; // a space and quotes
            arguments.push_back(*next);
        }
        if (const wrap::Output output = write(std::move(arguments)); output.exitCode != 0) said += output.out;
    }
    const Disk disk{repository({}).root};
    for (const std::string& name : names)
        removeEmptyFolders(disk, name);
}

std::string GitProgram::restore(const std::vector<std::string>& names, bool staged) {
    if (names.empty()) return {};
    Arguments arguments{"--literal-pathspecs", "restore", "--quiet", "--no-recurse-submodules", "--worktree"};
    if (staged) append(arguments, Arguments{"--staged", "--source=HEAD"});
    append(arguments, Arguments{"--pathspec-from-file=-", "--pathspec-file-nul"});
    const wrap::Output output = write(std::move(arguments), pathspecs(names));
    return output.exitCode == 0 ? "" : output.out;
}

std::string GitProgram::makeCommit(const std::string& message, std::stop_token stop) {
    return writeCommit(message, {}, stop);
}

std::string GitProgram::amend(const std::string& id, const std::string& message, std::stop_token stop) {
    return writeCommit(message, id, stop);
}

std::string GitProgram::writeCommit(const std::string& message, const std::optional<std::string>& amended,
                                    const std::stop_token& stop) {
    const auto commit = [&] {
        if (amended && commitToAmend({}) != *amended)
            throw std::runtime_error{"The last commit is another one by now: look at it again"};
        if (const auto files = conflicts(); !files.empty())
            throw std::runtime_error{listed("There are unresolved conflicts:", shownPaths(files))};
        // The message is UTF-8, whatever the user's config says of those typed elsewhere.
        Arguments arguments{"-c",       "i18n.commitEncoding=UTF-8", "commit", "--quiet",
                            "--file=-", "--cleanup=whitespace"};
        if (amended) {
            arguments.emplace_back("--amend");
            // git wouldn't change just the message of a commit that is empty already.
            if (run({"diff", "--cached", "--quiet", "--ignore-submodules=none"}, {}).exitCode == 0)
                arguments.emplace_back("--allow-empty");
        }
        writeOrThrow(std::move(arguments), message);
        return firstLine(text({"rev-parse", "--short", "HEAD"}, {}));
    };
    return m_changes.run(stop, "the commit", commit, message);
}

void GitProgram::stageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                            std::stop_token stop) {
    m_changes.run(stop, "staging", [&] { pick(path, stamp, lines, false); });
}

void GitProgram::unstageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                              std::stop_token stop) {
    m_changes.run(stop, "unstaging", [&] { pick(path, stamp, lines, true); });
}

void GitProgram::pick(const std::string& path, const std::string& stamp, const std::vector<int>& lines, bool staged) {
    const std::string name = gitPath(path);
    const auto changed = [&] { return std::runtime_error{path + " has changed since: look at it again"}; };
    const std::runtime_error whole{"Of " + path + " only all can be staged or unstaged"};
    if (stamp.empty()) throw whole;
    const WorkPatch work = workPatch(name, staged, {});
    const auto file = patchFile(work.text);
    if (work.diff.stamp != stamp || !file) throw changed();

    // What the index has has to be the diff's one side: "H 100644 id 0<tab>path", "H" without any flag.
    const std::string &inIndex = staged ? file->newMode : file->oldMode,
                      &other = staged ? file->oldMode : file->newMode;
    const std::string& id = staged ? file->newId : file->oldId;
    bool known = false;
    for (const std::string& entry : parseNames(text({"ls-files", "--stage", "-v", "-z", "--", name}, {}))) {
        if (!entry.ends_with("\t" + name)) continue;
        known = true;
        if (!entry.starts_with("H ")) throw std::runtime_error{"git is told not to look at " + path};
        // One that was only named to git has an entry too, of an empty file.
        if (inIndex.empty() ? staged || work.untracked : !entry.contains(" " + id + " ")) throw changed();
    }
    if (!known && !inIndex.empty()) throw whole; // the diff is of a file in the folder that this one replaces
    if (work.untracked && !ignored({name}).empty()) throw std::runtime_error{"git is told to ignore " + path};

    // The new file is written as it is, rather than by `git apply`: that has no say then in line ends, filters and
    // whitespace, by the user's config or the attributes, nor does it have to find the place again.
    const std::string old = file->oldMode.empty() ? "" : text({"cat-file", "blob", file->oldId}, {});
    const std::string now = pickLines(old, work.text, lines, staged);
    if (now.empty() && other.empty())
        return writeOrThrow({"update-index", "--force-remove", "-z", "--stdin"}, pathspecs({name}));
    const wrap::Output blob = write({"hash-object", "-w", "--stdin"}, now, true);
    if (blob.exitCode != 0) throw std::runtime_error{failureText(blob.err, "git hash-object")};
    std::string mode = inIndex.empty() ? other : inIndex;
    if (work.untracked && isOff(setting("core.fileMode"))) mode = "100644"; // as `git add`
    Arguments arguments{"update-index", "--add"};
    // As `git add` a file takes the place of a folder that is gone. Nothing staged has to give way to one that returns.
    if (!staged) arguments.emplace_back("--replace");
    append(arguments, Arguments{"--cacheinfo", std::format("{},{},{}", mode, firstLine(blob.out), name)});
    writeOrThrow(std::move(arguments));
}

Signs GitProgram::signs(std::stop_token stop) {
    const auto status = [&](std::string_view untracked) {
        return text({"status", "--porcelain=v2", "--branch", "--no-ahead-behind", "--show-stash", "-z", "--no-renames",
                     "--ignore-submodules=dirty", std::format("--untracked-files={}", untracked)},
                    stop);
    };
    std::string says = status("all");
    std::vector<WorkFile> files = parseStatus(says).files;
    if (manyUntracked(files)) files = parseStatus(says = status("normal")).files;

    std::string history;
    while (says.starts_with("# ")) { // HEAD, its branch and the upstream
        const std::size_t end = says.find('\0') + 1;
        history += says.substr(0, end);
        says.erase(0, end);
    }
    history += text(
        {"for-each-ref", "--format=%(refname) %(objectname) %(upstream)", "refs/heads", "refs/remotes", "refs/tags",
         "refs/stash"},
        stop);
    const Repository at = repository(stop);
    std::error_code ec;
    for (const char* state : {"MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "rebase-merge", "rebase-apply"})
        if (fs::exists(at.own / state, ec)) history += state;
    for (const char* step : {"rebase-merge/msgnum", "rebase-apply/next"}) {
        std::ifstream file{at.own / step, std::ios::binary};
        history.append(std::istreambuf_iterator{file}, {});
    }

    // What changes in a file that is listed already.
    const Disk disk{at.root};
    for (const WorkFile& file : files) {
        if (!file.unstaged || file.unstaged == Change::Deleted) continue;
        if (stop.stop_requested()) throw std::runtime_error{"Stopped"};
        const bool folder = file.path.ends_with('/');
        says += folder ? std::format("{}", fs::last_write_time(disk.pathTo(file.path), ec).time_since_epoch().count())
                       : disk.stamp(file.path);
        says += '\0';
    }
    return {.history = digest(history), .files = digest(says)};
}

std::string GitProgram::preparedMessage(std::stop_token stop) {
    const Repository at = repository(stop);
    for (const std::string_view name : {"MERGE_MSG", "SQUASH_MSG"}) {
        std::ifstream file{at.own / name, std::ios::binary};
        if (!file) continue;
        const std::string message{std::istreambuf_iterator{file}, {}};
        // Without the lines that only explain.
        return cleanText(write({"stripspace", "--strip-comments"}, message, true).out);
    }
    return {};
}

// Stashes

std::string GitProgram::newestStash() {
    return firstLine(run({"rev-parse", "--verify", "--quiet", "refs/stash"}, {}).out);
}

void GitProgram::stash(const StashRequest& request, std::stop_token stop) {
    m_changes.run(stop, "the stash", [&] {
        // Nor is it the time for a stash when it isn't for an amend: git would forget the merge.
        const std::string head = commitToAmend({});
        if (const auto files = conflicts(); !files.empty())
            throw std::runtime_error{listed("There are unresolved conflicts:", shownPaths(files))};
        if (request.part != StashPart::Everything) return stashPart(request, head);
        const std::string before = newestStash();
        Arguments arguments{"-c", "i18n.commitEncoding=UTF-8", "stash", "push", "--quiet",
                            request.untracked ? "--include-untracked" : "--no-include-untracked"};
        if (!request.message.empty()) arguments.push_back("--message=" + request.message);
        writeOrThrow(std::move(arguments));
        if (newestStash() == before) throw std::runtime_error{"There is nothing to stash"}; // no error for git
    });
}

std::vector<Changed> GitProgram::changed() {
    return parseChanged(text({"status", "--porcelain=v2", "-z", "--no-renames", "--untracked-files=all",
                              "--ignore-submodules=dirty"},
                             {}));
}

std::vector<Changed> GitProgram::between(const std::string& before, const std::string& after) {
    return parseTrees(text({"diff-tree", "-r", "-z", "--raw", "--no-abbrev", "--no-renames",
                            "--ignore-submodules=none", "--end-of-options", before, after},
                           {}));
}

std::string GitProgram::answer(Arguments arguments, std::string_view input, const wrap::Environment& extra) {
    const wrap::Output output = write(std::move(arguments), input, true, extra);
    if (output.exitCode != 0) throw std::runtime_error{failureText(output.err, "git stash")};
    return firstLine(output.out);
}

std::string GitProgram::commitTree(const std::string& tree, const std::vector<std::string>& parents,
                                   const std::string& message) {
    Arguments arguments{"-c", "i18n.commitEncoding=UTF-8", "commit-tree", tree};
    for (const std::string& parent : parents)
        append(arguments, Arguments{"-p", parent});
    // As `git stash` does for one who hasn't told git a name.
    wrap::Environment who;
    for (const char* role : {"AUTHOR", "COMMITTER"})
        if (write({"var", std::format("GIT_{}_IDENT", role)}, {}, true).exitCode != 0) {
            who.emplace_back(std::format("GIT_{}_NAME", role), "git");
            who.emplace_back(std::format("GIT_{}_EMAIL", role), "git@stash");
        }
    return answer(std::move(arguments), message + "\n", who);
}

std::optional<std::string> GitProgram::merged(const std::string& path, const std::string& ours,
                                              const std::string& base, const std::string& other) {
    const auto version = [&](const std::string& id, bool asOnDisk) {
        const wrap::Output output = write(asOnDisk ? Arguments{"cat-file", "--filters", "--path=" + path, id}
                                                   : Arguments{"cat-file", "blob", id},
                                          {}, true);
        if (output.exitCode != 0) throw std::runtime_error{failureText(output.err, "git cat-file")};
        return output.out;
    };
    const Scratch scratch{repository({}).own};
    writeFile(scratch.file("ours"), ours);
    // With the line ends git would write, then with its own: an editor may have saved the file with these. Only the
    // lines that change are another text then, and all the others stay as they are.
    for (const bool asOnDisk : {true, false}) {
        Arguments arguments{"merge-file", "--stdout", "--quiet", textOf(scratch.file("ours"))};
        for (const auto& [name, id] : {std::pair{"base", base}, {"other", other}}) {
            writeFile(scratch.file(name), version(id, asOnDisk));
            arguments.push_back(textOf(scratch.file(name)));
        }
        if (wrap::Output output = write(std::move(arguments), {}, true); output.exitCode == 0)
            return std::move(output.out);
    }
    return {};
}

std::vector<std::string> GitProgram::rewrite(const Rewrites& files) {
    const Disk disk{repository({}).root};
    std::vector<std::string> failed;
    for (const auto& [path, text] : files) {
        const fs::path file = disk.pathTo(path);
        fs::path written = file;
        written += ".imlui_git";
        std::error_code ec;
        try {
            if (readFile(file) != text.was || fs::exists(fs::symlink_status(written, ec))) {
                failed.push_back(path);
                continue;
            }
            // Beside it first: the file must not be lost when the disk is full.
            writeFile(written, text.now);
            fs::permissions(written, fs::status(file).permissions());
            fs::rename(written, file);
        } catch (const std::exception&) {
            fs::remove(written, ec);
            failed.push_back(path);
        }
    }
    return failed;
}

void GitProgram::stashPart(const StashRequest& request, const std::string& head) {
    const bool staged = request.part == StashPart::Staged;
    std::vector<std::string> asked;
    if (staged) {
        for (Changed& file : changed())
            if (file.staged != '.') asked.push_back(std::move(file.path));
    } else {
        asked.push_back(gitPath(request.path));
        for (const WorkFile& file : workFiles("all", {}))
            if (file.path == asked.front() && (file.staged == Change::Renamed || file.unstaged == Change::Renamed))
                asked.push_back(file.oldPath);
    }
    // What a revert leaves alone can't be taken out of the files here either.
    const auto look = [&] {
        std::vector<RevertFile> files = toRevert(asked, true, {});
        if (!staged) append(files, toRevert(asked, false, {}));
        return files;
    };
    const std::vector<RevertFile> found = look();
    Names names;
    for (const RevertFile& file : found)
        names.insert(file.path);
    std::vector<Changed> files = changed();
    std::erase_if(files, [&](const Changed& file) { return !names.contains(file.path); });

    const Disk disk{repository({}).root};
    std::map<std::string, std::string> obstacles;
    for (const RevertFile& file : found)
        if (file.way == RevertWay::Leave) obstacles.emplace(file.path, file.why);
    Rewrites rewrites; // the files that keep what isn't staged
    std::vector<std::string> tracked, untracked;
    for (const Changed& file : files) {
        (file.isNew() ? untracked : tracked).push_back(file.path);
        const fs::file_type type = disk.type(file.path);
        if (file.staged == 'D' && type != fs::file_type::not_found && type != fs::file_type::directory)
            obstacles.emplace(file.path, "staged as deleted, but the file is there");
        if (file.staged != 'D' && file.unstaged == 'D' && !(file.before.isThere()))
            obstacles.emplace(file.path, "only git has it, the file is gone");
        if (!staged || file.unstaged == '.' || obstacles.contains(file.path)) continue;
        std::optional<std::string> rest;
        std::string now;
        if (file.staged == 'M' && file.hasNewText() && file.before.mode == file.after.mode) {
            now = readFile(disk.pathTo(file.path));
            rest = merged(file.path, now, file.after.id, file.before.id);
            // It has to come together again.
            if (rest && merged(file.path, *rest, file.before.id, file.after.id) != now) rest.reset();
        }
        if (rest)
            rewrites[file.path] = {.was = std::move(now), .now = std::move(*rest)};
        else
            obstacles.emplace(file.path, "what isn't staged of it can't be told apart from what is");
    }
    if (!obstacles.empty()) {
        std::vector<std::string> why;
        for (const auto& [path, reason] : obstacles)
            why.push_back(shownPath(path) + ": " + reason);
        throw std::runtime_error{
            listed(staged ? "What is staged can't be stashed alone:" : "This can't be stashed alone:", why)};
    }
    if (files.empty())
        throw std::runtime_error{staged ? "Nothing is staged" : "There is nothing of " + request.path + " to stash"};

    // The stash is put together beside the index, the files and the stashes, which aren't touched before it is there.
    const Scratch scratch{repository({}).own};
    const wrap::Environment index{{"GIT_INDEX_FILE", textOf(scratch.file("index"))}};
    const auto tree = [&] { return answer({"write-tree", "--missing-ok"}, {}, index); };
    const auto add = [&](const std::vector<std::string>& paths) {
        answer({"update-index", "--add", "--remove", "-z", "--stdin"}, pathspecs(paths), index);
    };
    std::vector<Changed> indexed = files;
    std::erase_if(indexed, [](const Changed& file) { return file.staged == '.'; });
    answer({"read-tree", head}, {}, index);
    if (!indexed.empty()) answer({"update-index", "-z", "--index-info"}, indexLines(indexed, &Changed::after), index);
    const std::string inIndex = tree();
    std::string inFiles = inIndex, inUntracked;
    if (!staged && !tracked.empty()) {
        add(tracked);
        inFiles = tree();
    }
    if (!staged && !untracked.empty()) {
        answer({"read-tree", "--empty"}, {}, index);
        add(untracked);
        inUntracked = tree();
    }
    // With the messages `git stash` would write: it goes by them, and so does GitReader::untrackedOf().
    const std::string ref = firstLine(run({"symbolic-ref", "--quiet", "HEAD"}, {}).out);
    const std::string branch = ref.starts_with(heads) ? ref.substr(heads.size()) : "(no branch)";
    const std::string on =
        branch + ": " + firstLine(text({"log", "-1", "--no-color", "--no-decorate", "--format=%h %s", head, "--"}, {}));
    std::vector<std::string> parents{head, commitTree(inIndex, {head}, "index on " + on)};
    if (!inUntracked.empty()) parents.push_back(commitTree(inUntracked, {}, "untracked files on " + on));
    const std::string message = request.message.empty() ? "WIP on " + on : "On " + branch + ": " + request.message;
    const std::string id = commitTree(inFiles, parents, message);

    if (look() != found) throw std::runtime_error{"The files have changed meanwhile: nothing was stashed. Try again."};
    writeOrThrow({"update-index", "--force-write-index"}); // while it can't be written nothing is begun
    const std::string before = newestStash();
    writeOrThrow({"stash", "store", "--quiet", "--message", message, id});
    // Only now, as all of it can be had back.
    std::vector<Changed> unstaged = files;
    std::erase_if(unstaged, [](const Changed& file) { return file.staged == '.' && file.unstaged != 'A'; });
    if (!unstaged.empty()) {
        try {
            writeOrThrow({"update-index", "-z", "--index-info"}, indexLines(unstaged, &Changed::before));
        } catch (const std::exception&) {
            if (newestStash() != before) drop(id);
            throw;
        }
    }
    std::vector<std::string> failed, restored;
    for (const Changed& file : files) {
        std::error_code ec;
        if (rewrites.contains(file.path)) continue;
        if (file.before.isThere()) {
            restored.push_back(file.path);
        } else if (fs::remove(disk.pathTo(file.path), ec); ec) {
            failed.push_back(file.path);
        } else {
            removeEmptyFolders(disk, file.path);
        }
    }
    const std::string said = restore(restored, false);
    if (!said.empty()) {
        Names undone; // git goes on after a file it can't write
        for (const RevertFile& file : toRevert(restored, false, {}))
            undone.insert(file.path);
        append(failed, undone);
    }
    append(failed, rewrite(rewrites));
    if (failed.empty()) return;
    for (std::string& path : failed)
        path = shownPath(path);
    std::string problem = listed("The stash is made, but these files couldn't be written, so they still have what is in "
                                 "it too:",
                                 failed);
    if (!said.empty()) problem += "\n\n" + failureText(said, "git restore");
    throw std::runtime_error{problem};
}

std::string GitProgram::without(const std::string& id, std::vector<Changed> files, const Rewrites& left) {
    std::erase_if(files, [&](const Changed& file) { return !left.contains(file.path); });
    const Scratch scratch{repository({}).own};
    const wrap::Environment index{{"GIT_INDEX_FILE", textOf(scratch.file("index"))}};
    answer({"read-tree", id}, {}, index);
    answer({"update-index", "-z", "--index-info"}, indexLines(files, &Changed::before), index);
    std::vector<std::string> parents{id + "^1", id + "^2"};
    if (exists(id + "^3")) parents.push_back(id + "^3");
    return commitTree(answer({"write-tree", "--missing-ok"}, {}, index), parents, "A part of " + id);
}

GitProgram::Rewrites GitProgram::besideChanges(const std::vector<Changed>& stashed, const std::vector<Changed>& here) {
    Rewrites files;
    const Disk disk{repository({}).root};
    for (const Changed& file : stashed) {
        const auto found = std::ranges::find_if(
            here, [&](const Changed& other) { return other.path == file.path && other.unstaged != '.'; });
        if (found == here.end()) continue;
        if (!found->hasNewText() || !file.before.isFile() || file.before.mode != file.after.mode) return {};
        std::string now = readFile(disk.pathTo(file.path));
        std::optional<std::string> both = merged(file.path, now, file.before.id, file.after.id);
        if (!both) return {};
        files[file.path] = {.was = std::move(now), .now = std::move(*both)};
    }
    return files;
}

std::string GitProgram::stashName(const std::string& id) {
    const std::vector<std::string> all =
        exists("refs/stash")
            ? parseNames(text({"log", "-z", "--walk-reflogs", "--no-color", "--no-decorate", "--format=%H", "refs/stash", "--"}, {}))
            : std::vector<std::string>{};
    const auto found = std::ranges::find(all, id);
    if (found == all.end()) throw std::runtime_error{"That stash isn't there any more"};
    return std::format("stash@{{{}}}", found - all.begin());
}

void GitProgram::drop(const std::string& id) { writeOrThrow({"stash", "drop", "--quiet", stashName(id)}); }

void GitProgram::dropStash(const std::string& id, std::stop_token stop) {
    m_changes.run(stop, "deleting a stash", [&] { drop(id); });
}

Unstashed GitProgram::unstash(const std::string& id, bool keep, std::stop_token stop) {
    return m_changes.run(stop, "bringing a stash back", [&] {
        stashName(id); // it is there
        if (const auto files = conflicts(); !files.empty())
            throw std::runtime_error{listed("There are unresolved conflicts:", shownPaths(files))};
        // git would find these in the way only after it has brought others back.
        std::vector<std::string> untracked;
        if (exists(id + "^3")) {
            untracked = parseNames(text({"ls-tree", "-r", "-z", "--name-only", id + "^3"}, {}));
            const Disk disk{repository({}).root};
            std::vector<std::string> there;
            for (const std::string& path : untracked)
                if (disk.type(path) != fs::file_type::not_found) there.push_back(shownPath(path));
            if (!there.empty())
                throw std::runtime_error{listed("The stash has untracked files that are there again:", there)};
        }
        const std::string base = id + "^1";
        const std::vector<Changed> here = changed(), stashed = between(base, id);
        Arrivals back{.paths = untracked, .renames = {}};
        for (const Changed& file : stashed)
            if (file.after.isThere()) back.paths.push_back(file.path);
        keepOthersFiles(std::move(back));
        // git refuses to change a file that is changed here already, so it is told of the others alone.
        const Rewrites rewrites = besideChanges(stashed, here);
        const std::string others = rewrites.empty() ? id : without(id, stashed, rewrites);
        // It also refuses with a file of which it knows only the name.
        std::vector<std::string> named;
        for (const Changed& file : here)
            if (file.unstaged == 'A') named.push_back(file.path);
        const auto apply = [&](bool staged) {
            // A new file belongs where it was, also when all others of its folder were moved.
            Arguments arguments{"-c", "merge.directoryRenames=false", "stash", "apply", "--quiet"};
            if (staged) arguments.emplace_back("--index");
            arguments.push_back(others);
            return write(std::move(arguments));
        };
        // What was staged is staged again here, file by file, rather than by git: that does it only for the whole
        // index, so not beside what is staged now. Where the file was committed anew since, it is git's to merge.
        const bool nothingStaged = run({"diff", "--cached", "--quiet", "--ignore-submodules=none"}, {}).exitCode == 0;
        std::vector<Changed> again = between(base, id + "^2");
        const std::size_t all = again.size();
        const std::vector<Changed> committed = between(base, "HEAD");
        std::erase_if(again, [&](const Changed& file) {
            const auto isIt = [&](const Changed& other) { return other.path == file.path; };
            return std::ranges::any_of(committed, isIt) ||
                   std::ranges::any_of(here, [&](const Changed& other) { return isIt(other) && other.staged != '.'; });
        });
        // Only when nothing is staged: git empties the index first, and leaves it so if the files can't be brought back.
        bool byGit = nothingStaged && again.size() < all;
        reset(named);
        wrap::Output output = apply(byGit);
        if (byGit && output.exitCode != 0 && output.out.contains("without --index")) {
            byGit = false;
            output = apply(false);
        }
        if (!named.empty())
            writeOrThrow({"--literal-pathspecs", "add", "--intent-to-add", "--force", "--pathspec-from-file=-",
                          "--pathspec-file-nul"},
                         pathspecs(named));
        if (output.exitCode == 0 && !byGit && !again.empty())
            writeOrThrow({"update-index", "-z", "--index-info"}, indexLines(again, &Changed::after));
        Unstashed left;
        if (output.exitCode != 0) left.conflicts = shownPaths(conflicts());
        if (output.exitCode == 0 || !left.conflicts.empty()) {
            std::vector<std::string> failed = rewrite(rewrites);
            for (std::string& path : failed)
                path = shownPath(path);
            if (!failed.empty())
                throw std::runtime_error{listed("The stash is kept, as what it has of these files couldn't be "
                                                "written. The rest of it is back:",
                                                failed)};
        }
        if (output.exitCode != 0) {
            if (!left.conflicts.empty()) return left;
            // These are there although the others couldn't be. They weren't before, and the stash has them.
            std::string said;
            clean(untracked, said);
            throw std::runtime_error{failureText(output.out + said, "git stash apply")};
        }
        if (!keep) drop(id);
        return Unstashed{};
    });
}

// Remotes

wrap::Output GitProgram::talk(Arguments arguments, const Progress& progress, const std::stop_token& stop) {
    const Repository at = repository(stop);
    arguments.insert_range(arguments.begin(), at.named);
    std::string line, last, errors;
    const auto endLine = [&] {
        if (std::string news = progressText(line); news.empty()) {
            (errors += line) += '\n';
            // The last ones: they say how it ended.
            if (errors.size() > 2 * maxErrors) errors.erase(0, errors.size() - maxErrors);
        } else if (news != last) {
            last = std::move(news);
            progress(last);
        }
        line.clear();
    };
    const auto read = [&](std::string_view bytes) {
        for (const char c : bytes)
            if (c == '\r' || c == '\n')
                endLine();
            else
                line += c;
    };
    wrap::Output output = wrap::run({.file = at.git,
                                     .arguments = std::move(arguments),
                                     .folder = at.root,
                                     .environment = m_environment,
                                     .read = {},
                                     .readError = read},
                                    stop);
    if (output.stopped) throw std::runtime_error{"Stopped"};
    endLine();
    output.err = std::move(errors);
    return output;
}

std::string GitProgram::setting(const std::string& name, const std::stop_token& stop) {
    const wrap::Output output = run({"config", "--get", name}, stop);
    if (output.exitCode != 0) return {};
    std::string value = firstLine(output.out);
    if (value.empty()) // "name" alone is true, "name =" is false
        return firstLine(run({"config", "--bool", "--get", name}, stop).out);
    for (char& c : value)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return value;
}

int GitProgram::count(Arguments revisions, const std::stop_token& stop) {
    revisions.insert(revisions.begin(), {"rev-list", "--count"});
    const std::string out = text(std::move(revisions), stop);
    int number = 0;
    std::from_chars(out.data(), out.data() + out.size(), number);
    return number;
}

std::string GitProgram::commitAt(const std::string& revision, const std::stop_token& stop) {
    return firstLine(run({"rev-parse", "--verify", "--quiet", "--end-of-options", revision + "^{commit}"}, stop).out);
}

std::optional<int> GitProgram::neverIn(const std::string& branch, const std::string& id, const std::string& there,
                                       const std::stop_token& stop) {
    // All the commits the branch was at: one that can be reached from any of them was in it. Git prints none without a
    // reflog. Of a very long one the newest entries do: what is older counts as never here, which only warns more.
    const wrap::Output past = run({"log", "--walk-reflogs", "--max-count=10000", "--format=%H",
                                   std::format("{}{}", heads, branch), "--"},
                                  stop);
    std::string revisions = std::format("{}\n^{}\n", there, id);
    for (const auto line : past.out | std::views::split('\n'))
        if (!line.empty()) revisions += std::format("^{}\n", std::string_view{line});
    // In one walk, and not as arguments: they may be too many for a command line. Nothing is to be fetched for it.
    const wrap::Output output = write({"rev-list", "--count", "--ignore-missing", "--stdin"}, revisions, true,
                                      {{"GIT_NO_LAZY_FETCH", "1"}});
    int number = 0;
    const auto read = std::from_chars(output.out.data(), output.out.data() + output.out.size(), number);
    if (output.exitCode != 0 || read.ec != std::errc{}) return {};
    return number;
}

std::string GitProgram::branch(const std::stop_token& stop) {
    const wrap::Output output = run({"symbolic-ref", "--quiet", "HEAD"}, stop);
    const std::string name = firstLine(output.out);
    if (output.exitCode != 0 || !name.starts_with(heads)) throw std::runtime_error{"HEAD is on no branch"};
    return name.substr(heads.size());
}

std::string GitProgram::fieldsOf(const std::string& branch, std::string_view format, const std::stop_token& stop) {
    return text({"for-each-ref", std::format("--format={}", format), std::format("{}{}", heads, branch)}, stop);
}

void GitProgram::fetch(bool all, const Progress& progress, std::stop_token stop) {
    m_changes.runStoppable(stop, [&] {
        Arguments arguments{"fetch", "--progress"};
        if (all) {
            arguments.emplace_back("--all");
        } else {
            const std::string name = branch(stop);
            std::string remote = firstLine(fieldsOf(name, "%(upstream:remotename)", stop));
            // A branch without commits has no fields.
            if (remote.empty() && !exists("HEAD", stop))
                remote = firstLine(run({"config", "--get", "branch." + name + ".remote"}, stop).out);
            if (remote.empty()) throw std::runtime_error{name + " has no upstream to pull from"};
            append(arguments, Arguments{"--end-of-options", remote});
        }
        const wrap::Output output = talk(std::move(arguments), progress, stop);
        if (output.exitCode != 0) throw std::runtime_error{failureText(output.err, "git fetch")};
    });
}

Pulled GitProgram::integrate(PullWay way, std::stop_token stop) {
    return m_changes.run(stop, "the pull", [&] {
        const std::string name = branchToChange();
        const std::string upstream = "@{upstream}";
        if (!exists(upstream)) throw std::runtime_error{name + " has no upstream, or it is gone"};

        std::string rebases = setting("branch." + name + ".rebase");
        if (rebases.empty()) rebases = setting("pull.rebase");
        const bool hasCommits = exists("HEAD");
        Pulled pulled;
        pulled.usual = rebases.empty() || isOff(rebases) ? PullWay::Merge : PullWay::Rebase;
        pulled.behind = count(hasCommits ? Arguments{"HEAD.." + upstream} : Arguments{upstream});
        pulled.ahead = hasCommits ? count({upstream + "..HEAD"}) : 0;
        if (pulled.behind == 0) return pulled;
        if (pulled.ahead == 0) {
            const bool forward = !hasCommits || pulled.usual == PullWay::Rebase || movesForward(setting("pull.ff"));
            return merge(std::move(pulled), upstream, forward, "git pull");
        }
        if (way == PullWay::Ask) {
            pulled.result = PullResult::Diverged;
            return pulled;
        }
        return way == PullWay::Merge ? merge(std::move(pulled), upstream, false, "git pull")
                                     : rebase(std::move(pulled), upstream, rebases == "merges" || rebases == "m",
                                              "git pull --rebase");
    });
}

std::string GitProgram::branchToChange() {
    if (merging({})) throw std::runtime_error{"A merge isn't finished: commit it first, or abort it"};
    if (rebasing()) throw std::runtime_error{"A rebase isn't finished: continue it first, or abort it"};
    return branch();
}

void GitProgram::requireCheckout(const Checkout& asked) {
    if (cleanText(branchToChange()) != asked.branch)
        throw std::runtime_error{"Another branch is checked out by now, so nothing was done. Look at it again."};
    if (commitAt("HEAD") != asked.id)
        throw std::runtime_error{asked.branch + " has other commits by now, so nothing was done. Look at it again."};
}

bool GitProgram::movesForward(std::string forward) {
    if (forward.empty()) forward = setting("merge.ff");
    return !isOff(forward);
}

Distance GitProgram::distance(RefKind kind, const std::string& name, std::stop_token stop) {
    const std::string other = fullName(kind, name);
    if (!exists("HEAD", stop)) throw std::runtime_error{"There is no commit yet"};
    return {.ours = count({other + "..HEAD"}, stop),
            .theirs = count({"HEAD.." + other}, stop),
            .pushed = count({other + "..HEAD"}, stop) - count({"HEAD", "--not", other, "--remotes"}, stop)};
}

Pulled GitProgram::mergeIn(RefKind kind, const std::string& name, const Checkout& into, std::stop_token stop) {
    return m_changes.run(stop, "the merge", [&] {
        requireCheckout(into);
        const std::string other = fullName(kind, name);
        const Distance apart = distance(kind, name, {});
        Pulled pulled;
        pulled.ahead = apart.ours;
        pulled.behind = apart.theirs;
        if (apart.theirs == 0) return pulled;
        // The message has the name as it is given: the short one, unless something else has that too.
        const std::string called = firstLine(text({"rev-parse", "--abbrev-ref", other}, {}));
        return merge(std::move(pulled), called, apart.ours == 0 && movesForward(), "git merge");
    });
}

Pulled GitProgram::rebaseOnto(RefKind kind, const std::string& name, const Checkout& rebased, std::stop_token stop) {
    return m_changes.run(stop, "the rebase", [&] {
        requireCheckout(rebased);
        const std::string other = fullName(kind, name);
        const Distance apart = distance(kind, name, {});
        Pulled pulled;
        pulled.ahead = apart.ours;
        pulled.behind = apart.theirs;
        if (apart.theirs == 0) return pulled;
        if (apart.ours == 0) return merge(std::move(pulled), other, true, "git merge");
        return rebase(std::move(pulled), other, false, "git rebase");
    });
}

Arrivals GitProgram::arrivals(const std::string& before, const std::string& after) {
    return parseArrivals(text({"diff-tree", "-r", "-z", "--raw", "--no-abbrev", "--find-renames", "--end-of-options",
                               before, after},
                              {}));
}

Arrivals GitProgram::arrivalsOf(const std::string& ids) {
    const wrap::Output output = write({"diff-tree", "--stdin", "--root", "-r", "-m", "-z", "--raw", "--no-abbrev",
                                       "--no-commit-id", "--find-renames"},
                                      ids, true);
    if (output.exitCode != 0) throw std::runtime_error{failureText(output.err, "git diff-tree")};
    return parseArrivals(output.out);
}

Arrivals GitProgram::rebaseArrivals(const std::string& ids, const std::string& head, const std::string& onto) {
    Arrivals all = arrivalsOf(ids);
    // Folders that were moved there take the commits' new files along.
    const std::string base = firstLine(run({"merge-base", head, onto}, {}).out);
    if (!base.empty()) append(all.renames, arrivals(base, onto).renames);
    return all;
}

Arrivals GitProgram::arrivalsLeft() {
    const fs::path own = repository({}).own;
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
    if (!ids.empty()) { // they may be short
        const wrap::Output whole = write({"rev-list", "--no-walk=unsorted", "--stdin"}, ids, true);
        if (whole.exitCode != 0) throw std::runtime_error{failureText(whole.err, "git rebase --continue")};
        ids = whole.out;
    }
    Arrivals all = rebaseArrivals(ids, head, onto);
    if (goesBack) append(all.paths, arrivals("HEAD", onto).paths);
    return all;
}

std::vector<std::string> GitProgram::takenOut() {
    return parseNames(text({"diff", "--cached", "--no-renames", "--diff-filter=D", "--name-only", "-z"}, {}));
}

void GitProgram::keepOthersFiles(Arrivals arrivals) {
    append(arrivals.paths, alongRenames(arrivals));
    std::vector<std::string> files =
        inTheWay(Disk{repository({}).root}, arrivals.paths, parseNames(text({"ls-files", "-z"}, {})));
    if (files.empty()) return;
    for (std::string& file : files)
        file = shownPath(file);
    throw std::runtime_error{listed("Git doesn't know these files, and would overwrite them, so nothing was done. Move "
                                    "or delete them first:",
                                    files)};
}

Pulled GitProgram::merge(Pulled pulled, const std::string& other, bool fastForward, std::string_view command) {
    if (!fastForward) {
        Arrivals all;
        for (const auto line :
             std::views::split(run({"merge-base", "--all", "--end-of-options", "HEAD", other}, {}).out, '\n')) {
            const std::string base{std::string_view{line}};
            if (base.empty()) continue;
            for (const char* side : {"HEAD", other.c_str()}) {
                const Arrivals some = arrivals(base, side);
                append(all.paths, some.paths);
                append(all.renames, some.renames);
            }
        }
        keepOthersFiles(std::move(all));
    }
    // What isn't committed isn't stashed. The last option is heeded only when the branch just moves forward.
    const wrap::Output output = write({"merge", fastForward ? "--ff-only" : "--no-ff", "--no-edit", "--no-autostash",
                                       "--no-overwrite-ignore", "--end-of-options", other});
    if (output.exitCode != 0) {
        if (merging({})) pulled.files = shownPaths(conflicts());
        if (pulled.files.empty()) throw std::runtime_error{failureText(output.out, command)};
    }
    pulled.result = !pulled.files.empty() ? PullResult::Conflicts
                    : fastForward         ? PullResult::FastForward
                                          : PullResult::Merged;
    return pulled;
}

Pulled GitProgram::rebase(Pulled pulled, const std::string& other, bool keepMerges, std::string_view command) {
    Arrivals all = rebaseArrivals(text({"rev-list", other + "..HEAD"}, {}), "HEAD", other);
    append(all.paths, arrivals("HEAD", other).paths); // it begins with the other branch's files
    keepOthersFiles(std::move(all));
    Arguments arguments{"rebase", "--no-autostash"};
    if (keepMerges) arguments.emplace_back("--rebase-merges");
    append(arguments, Arguments{"--end-of-options", other});
    const wrap::Output output = write(std::move(arguments));
    pulled.result = PullResult::Rebased;
    if (output.exitCode == 0) return pulled;

    const std::string reason = failureText(output.out, command);
    if (!rebasing()) {
        std::vector<std::string> changed;
        for (const WorkFile& file : workFiles("no", {}))
            changed.push_back(shownPath(file.path));
        if (!output.out.contains("cannot rebase") || changed.empty()) throw std::runtime_error{reason};
        throw std::runtime_error{listed("A rebase needs these to be committed or stashed first:", changed)};
    }
    pulled.files = shownPaths(conflicts());
    pulled.result = PullResult::RebaseConflicts;
    if (!pulled.files.empty()) return pulled;
    writeOrThrow({"rebase", "--abort"});
    throw std::runtime_error{reason + "\n\nThe rebase was undone: all is as before."};
}

Pulled GitProgram::continueRebase(bool skip, int step, std::stop_token stop) {
    return m_changes.run(stop, "the rebase", [&] {
        if (!rebasing()) throw std::runtime_error{"There is no rebase to go on with"};
        if (rebaseState({}).step != step)
            throw std::runtime_error{"The rebase is at another commit by now, so nothing was done. Look at it again."};
        if (const auto files = conflicts(); !skip && !files.empty())
            throw std::runtime_error{listed("There are unresolved conflicts:", shownPaths(files))};
        Arrivals left = arrivalsLeft();
        if (skip) append(left.paths, takenOut());
        keepOthersFiles(std::move(left));
        // The messages stay as they are: git takes this for an editor that changes nothing, without running it.
        const wrap::Output output = write({"rebase", skip ? "--skip" : "--continue"}, {}, false, {{"GIT_EDITOR", ":"}});
        Pulled pulled;
        pulled.result = PullResult::Rebased;
        // It also stops, as for no error, where the user's own list of steps says so.
        if (output.exitCode == 0 && !rebasing()) return pulled;
        pulled.files = shownPaths(conflicts());
        pulled.result = PullResult::RebaseConflicts;
        if (output.exitCode != 0 && pulled.files.empty())
            throw std::runtime_error{failureText(output.out, "git rebase --continue")};
        return pulled;
    });
}

void GitProgram::abortRebase(std::stop_token stop) {
    m_changes.run(stop, "aborting the rebase", [&] {
        if (!rebasing()) throw std::runtime_error{"There is no rebase to abort"};
        const fs::path own = repository({}).own;
        std::string head; // where the branch was
        for (const char* folder : {"rebase-merge", "rebase-apply"})
            std::ifstream{own / folder / "orig-head"} >> head;
        Arrivals back = head.empty() ? Arrivals{} : Arrivals{.paths = arrivals("HEAD", head).paths, .renames = {}};
        append(back.paths, takenOut());
        keepOthersFiles(std::move(back));
        writeOrThrow({"rebase", "--abort"});
    });
}

void GitProgram::abortMerge(std::stop_token stop) {
    m_changes.run(stop, "aborting the merge", [&] {
        if (!merging({})) throw std::runtime_error{"There is no merge to abort"};
        keepOthersFiles({.paths = takenOut(), .renames = {}});
        writeOrThrow({"merge", "--abort"});
    });
}

PushPlan GitProgram::pushPlan(std::stop_token stop) {
    PushPlan plan;
    plan.branch = branch(stop);
    plan.remotes = remotes(stop);
    if (plan.remotes.empty()) throw std::runtime_error{"There is no remote to push to: `git remote add` names one"};
    const auto fields = parseNames(fieldsOf(
        plan.branch, "%(push:remotename)%00%(push)%00%(upstream:remotename)%00%(upstream:remoteref)%00%(objectname)%00",
        stop));
    if (fields.size() < 5) throw std::runtime_error{"There is no commit to push yet"};
    plan.id = fields[4];
    const std::string &pushRemote = fields[0], &push = fields[1], &remote = fields[2], &ref = fields[3];

    const std::string tracked = std::format("refs/remotes/{}/", pushRemote);
    // push.default and the like may name another branch than the upstream.
    const bool other = !pushRemote.empty() && push.starts_with(tracked);
    const bool follows = !remote.empty() && remote != "." && ref.starts_with(heads);
    // As git, not to an upstream of another name by itself: a branch made from origin/main has that one.
    const std::string usually = setting("push.default", stop);
    const bool sameName = follows && ref.substr(heads.size()) == plan.branch;
    if (follows && (other || sameName || usually == "upstream" || usually == "tracking")) {
        plan.remote = other ? pushRemote : remote;
        plan.target = other ? push.substr(tracked.size()) : ref.substr(heads.size());
    } else {
        plan.publish = true;
        plan.target = plan.branch;
        std::string usual = firstLine(run({"config", "--get", "remote.pushDefault"}, stop).out);
        if (!std::ranges::contains(plan.remotes, usual)) usual = follows ? remote : "origin";
        plan.remote = std::ranges::contains(plan.remotes, usual) ? usual : plan.remotes.front();
    }
    const std::string there = commitAt(std::format("refs/remotes/{}/{}", plan.remote, plan.target), stop);
    plan.commits = !there.empty() ? count({plan.id, "^" + there}, stop)
                                  : count({plan.id, "--not", "--remotes=" + plan.remote}, stop);
    if (plan.publish || there.empty()) return plan;
    plan.replaced = count({there, "^" + plan.id}, stop);
    if (plan.replaced == 0) return plan;
    plan.there = there;
    plan.foreign = neverIn(plan.branch, plan.id, there, stop).value_or(plan.replaced);
    return plan;
}

void GitProgram::push(const PushPlan& plan, const Progress& progress, std::stop_token stop) {
    m_changes.runStoppable(stop, [&] {
        const std::string local = std::format("{}{}", heads, plan.branch);
        if (commitAt(local, stop) != plan.id)
            throw std::runtime_error{plan.branch +
                                     " has other commits by now, so nothing was pushed. Look at it again."};
        const std::string target = std::format("{}{}", heads, plan.target);
        const bool forced = plan.replaced > 0 && !plan.publish && !plan.there.empty();
        // A submodule's commits aren't pushed along; the user who wants that is told when they are missing there.
        std::string submodules = setting("push.recurseSubmodules", stop);
        if (submodules.empty() && setting("submodule.recurse", stop) != "true") submodules = "no";
        Arguments arguments{"push", "--progress", "--no-follow-tags",
                            std::format("--recurse-submodules={}", isOff(submodules) ? "no" : "check")};
        if (plan.publish) arguments.emplace_back("--set-upstream");
        // The remote replaces only the commits the user was asked about, and only by the ones asked about: of a name git
        // would take the commit it is at once the remote has answered.
        if (forced) arguments.push_back(std::format("--force-with-lease={}:{}", target, plan.there));
        append(arguments, Arguments{"--end-of-options", plan.remote,
                                    std::format("{}:{}", forced ? plan.id : local, target)});
        const wrap::Output output = talk(std::move(arguments), progress, stop);
        if (output.exitCode == 0) return;
        if (output.err.contains("(stale info)"))
            throw std::runtime_error{std::format("{0}/{1} has changed on the remote since it was last fetched, so "
                                                 "nothing was pushed. Fetch, and look at it again. If it is gone "
                                                 "there, `git remote prune {0}` takes it from the list.",
                                                 plan.remote, plan.target)};
        if (output.err.contains("! [rejected]"))
            throw std::runtime_error{
                std::format("{}/{} has commits that aren't here. Pull first.", plan.remote, plan.target)};
        throw std::runtime_error{failureText(output.err, "git push")};
    });
}

// Branches

std::string GitProgram::fullName(RefKind kind, const std::string& name) {
    std::string full = firstLine(
        run({"rev-parse", "--verify", "--quiet", "--symbolic-full-name", "--end-of-options", name}, {}).out);
    if (!full.starts_with(prefixOf(kind)))
        throw std::runtime_error{std::format("There is no {} {}", kind == RefKind::Tag ? "tag" : "branch", name)};
    return full;
}

std::pair<std::string, std::string> GitProgram::splitRemote(const std::string& name) {
    std::size_t length = name.find('/');
    for (const std::string& remote : remotes({})) // a remote's name may have a slash
        if (name.starts_with(remote + "/")) length = std::max(length, remote.size());
    return {name.substr(0, length), name.substr(length + 1)};
}

std::string GitProgram::switchTo(RefKind kind, const std::string& name, std::stop_token stop) {
    return m_changes.run(stop, "switching the branch", [&] {
        const std::string full = fullName(kind, name);
        std::string local = full.substr(prefixOf(kind).size());
        Arguments arguments{"switch", "--no-guess", "--no-overwrite-ignore"};
        if (kind == RefKind::Remote) {
            local = splitRemote(local).second;
            if (!exists(std::format("{}{}", heads, local)))
                append(arguments, Arguments{"--track", "--create", local, "--end-of-options", full});
        }
        if (arguments.size() == 3) append(arguments, Arguments{"--end-of-options", local});
        writeOrThrow(std::move(arguments));
        return cleanText(local);
    });
}

void GitProgram::createBranch(const std::string& name, const std::string& from, std::stop_token stop) {
    m_changes.run(stop, "making a branch", [&] {
        // It takes `@{-1}` and the like too, and answers with another name.
        const wrap::Output checked = run({"check-ref-format", "--branch", name}, {});
        if (checked.exitCode != 0 || firstLine(checked.out) != name)
            throw std::runtime_error{std::format("\"{}\" can't be a branch's name", cleanText(name))};
        if (exists(std::format("{}{}", heads, name)))
            throw std::runtime_error{"There is a branch " + name + " already"};
        writeOrThrow({"switch", "--no-track", "--no-overwrite-ignore", "--create", name, "--end-of-options", from});
    });
}

int GitProgram::onlyIn(RefKind kind, const std::string& name, std::stop_token stop) {
    const std::string full = fullName(kind, name);
    const std::string called = full.substr(prefixOf(kind).size());
    Arguments arguments{full, "--not"};
    if (exists("HEAD", stop) && run({"symbolic-ref", "--quiet", "HEAD"}, stop).exitCode != 0)
        arguments.emplace_back("HEAD"); // on no branch: it has commits of its own
    // Each --exclude is for the next one of the three.
    if (kind == RefKind::Remote) {
        append(arguments, Arguments{"--branches", "--exclude=" + called,
                                    "--exclude=" + splitRemote(called).first + "/HEAD", "--remotes", "--tags"});
    } else {
        append(arguments, Arguments{"--exclude=" + called, "--branches", "--remotes", "--tags"});
    }
    return count(std::move(arguments), stop);
}

void GitProgram::deleteBranch(RefKind kind, const std::string& name, const std::string& id, const Progress& progress,
                              std::stop_token stop) {
    if (kind == RefKind::Tag) throw std::runtime_error{"A tag is no branch"};
    /// Its name without "refs/heads/" or the like.
    const auto checked = [&] {
        const std::string full = fullName(kind, name);
        if (firstLine(text({"rev-parse", "--verify", full}, {})) != id)
            throw std::runtime_error{name + " has other commits by now. Look at it again."};
        return full.substr(prefixOf(kind).size());
    };
    if (kind == RefKind::Branch)
        return m_changes.run(stop, "deleting a branch", [&] {
            writeOrThrow({"branch", "-D", "--end-of-options", checked()});
        });
    m_changes.runStoppable(stop, [&] {
        const auto [remote, there] = splitRemote(checked());
        const std::string target = std::format("{}{}", heads, there);
        // The remote deletes it only if nobody has pushed to it since it was fetched.
        const wrap::Output output = talk({"push", "--progress", "--no-follow-tags", "--recurse-submodules=no",
                                          std::format("--force-with-lease={}:{}", target, id), "--end-of-options",
                                          remote, ":" + target},
                                         progress, stop);
        if (output.exitCode == 0) return;
        if (output.err.contains("(stale info)"))
            throw std::runtime_error{std::format("{} isn't on the remote as it was last fetched: fetch, and look at it "
                                                 "again. If it is gone there, `git remote prune {}` takes it from the "
                                                 "list.",
                                                 name, remote)};
        throw std::runtime_error{failureText(output.err, "git push --delete")};
    });
}

} // namespace git
