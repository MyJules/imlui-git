// The `repos` global: the repositories of a folder that holds several, what their list shows of each, and what is done
// to all of them at once. The `git` global is the one of them that is open.
export module git.workspace;

import std;

import imlui;
import git.disk;
import git.source;
import git.types;
import git.viewer;
import wrap.process;

export namespace git {

/// One of the folder's repositories.
struct Repository {
    std::string name; ///< its folder's
    std::shared_ptr<Source> source;
    std::filesystem::path folder; ///< its work tree; "" when it is none on the disk
};

/// The folders right in `folder` that are repositories, by name. None when `folder` is a repository itself: that one is
/// shown then, as is the repository around a folder that has none in it.
[[nodiscard]] std::vector<std::filesystem::path> repositoriesIn(const std::filesystem::path& folder);
/// The folder of git's files that the repository in `folder` shares with its linked worktrees, as far as the files say.
[[nodiscard]] std::filesystem::path commonFolderOf(const std::filesystem::path& folder);
/// `environment` for git in `folder`, one of the repositories a folder holds: git looks for that one in the folder
/// itself and no higher up, so that one whose .git is broken isn't taken for a repository the folder is in.
[[nodiscard]] wrap::Environment listedEnvironment(const std::filesystem::path& folder, wrap::Environment environment);

class Workspace final : public imlui::ScriptObject {
public:
    static void declare(imlui::TypeBuilder<Workspace>& type);

    /// Registers the Lua global `repos`. Without `repositories` the app shows the one repository of `viewer`.
    template <class Host>
    static void install(Host& host, std::shared_ptr<Viewer> viewer, std::string folder,
                        std::vector<Repository> repositories) {
        auto workspace = std::make_shared<Workspace>();
        workspace->m_viewer = std::move(viewer);
        workspace->m_folder = std::move(folder);
        for (Repository& repository : repositories) {
            Entry& entry = workspace->m_all->entries.emplace_back();
            entry.name = entry.line.name = repository.name;
            if (!repository.folder.empty()) entry.shared = sharedKey(repository.folder);
            entry.source = std::move(repository.source);
        }
        host.registerSingleton("repos", workspace);
    }

    [[nodiscard]] bool many() const { return !m_all->entries.empty(); }
    [[nodiscard]] std::string folder() const { return m_folder; }
    [[nodiscard]] int version() const { return m_all->version.load(); }
    [[nodiscard]] std::string doing() const;
    [[nodiscard]] int open() const { return m_open; }
    [[nodiscard]] std::vector<RepoLine> lines() const;
    [[nodiscard]] std::vector<WorkFile> files(int index) const;

    void enter(int index);
    void leave();

    imlui::Future<void> read(bool all);
    imlui::Future<void> fetchAll();
    imlui::Future<void> pullAll();
    imlui::Future<std::vector<PushOffer>> pushOffers();
    imlui::Future<void> pushAll(std::vector<PushOffer> offers);

private:
    struct Entry {
        std::string name;   ///< never another one
        std::string shared; ///< what names its git's common folder, "" for none: those with the same one share refs
        std::shared_ptr<Source> source; ///< never another one
        RepoLine line;
        std::vector<WorkFile> files; ///< the first ones
        std::optional<Signs> signs;  ///< as they were when it was read
    };
    /// What the work on other threads shares: it may outlive this object.
    struct All {
        std::vector<Entry> entries; ///< never more or fewer
        mutable std::mutex mutex;   ///< for what is in the entries, and `doing`
        std::string doing;
        std::atomic<int> version{0};
    };
    using Tell = std::function<void()>;
    /// Places in the list, each group done one after the other.
    using Groups = std::vector<std::vector<int>>;
    /// What came of a fetch, a pull or a push of one: RepoLine's `outcome`, `kind` and `result`.
    struct Came {
        std::string outcome, kind, result;
    };
    using Work = std::function<Came(Source&, const Progress&)>;

    /// Ends what is done with all of them, once: when the work is through, or failed, or never began as it was
    /// stopped before.
    class Ending {
    public:
        Ending(std::shared_ptr<All> all, Tell tell) : m_all{std::move(all)}, m_tell{std::move(tell)} {}
        Ending(const Ending&) = delete;
        Ending& operator=(const Ending&) = delete;
        ~Ending() { now(); }
        void now() {
            if (!m_ended.exchange(true)) end(*m_all, m_tell);
        }
        /// Runs `work`, then ends, also when it throws.
        void after(const std::function<void()>& work) {
            try {
                work();
            } catch (...) {
                now();
                throw;
            }
            now();
        }

    private:
        std::shared_ptr<All> m_all;
        Tell m_tell;
        std::atomic<bool> m_ended{false};
    };

    [[nodiscard]] static std::string sharedKey(const std::filesystem::path& folder);
    /// What tells the list, from any thread, that something in it is another now.
    [[nodiscard]] Tell teller();
    [[nodiscard]] std::vector<int> everyIndex() const;
    /// Each of `which` alone.
    [[nodiscard]] static Groups alone(const std::vector<int>& which);
    /// `which` in groups of those that share refs, in the order of the first one of each. `entryOf` gives the place in
    /// the list of one of them.
    [[nodiscard]] Groups together(const std::vector<int>& which,
                                  const std::function<int(int)>& entryOf = [](int index) { return index; }) const;
    /// Main thread: says that `doing` with all of them is under way, and forgets what the last one came to. Throws
    /// while another one is.
    [[nodiscard]] std::shared_ptr<Ending> begin(std::string doing);

    /// Calls `work` for each one of `groups`, a few groups at a time.
    static void each(const Groups& groups, const std::stop_token& stop, const std::function<void(int)>& work);
    /// `known`: its signs, when they were asked for just now.
    static void readOne(All& all, int index, const std::stop_token& stop, std::optional<Signs> known = {});
    /// All of them, or with `changedOnly` those whose signs are others than when they were read.
    static void readAll(All& all, bool changedOnly, const std::stop_token& stop, const Tell& tell);
    static void end(All& all, const Tell& tell);
    static void start(All& all, int index, std::string doing, const Tell& tell);
    static void finish(All& all, int index, Came came, const Tell& tell, std::string detail = {});
    /// Runs `work`, and notes what came of it, then reads the repository again. `notDone`: the kind of one that is
    /// left as it is, "not pulled".
    static void doOne(All& all, int index, std::string doing, std::string notDone, const std::stop_token& stop,
                      const Tell& tell, const Work& work);

    std::shared_ptr<All> m_all = std::make_shared<All>();
    std::shared_ptr<Viewer> m_viewer;
    std::string m_folder;
    int m_open = 0;
};

} // namespace git

module :private;

namespace git {

namespace {

constexpr std::size_t atOnce = 4;      // repositories: more would only wait for the disk or for the remote's limit
constexpr std::size_t filesShown = 200; // of a repository, beside the list

// Their outcomes: RepoLine's.
constexpr std::string_view done = "done", left = "left", failed = "failed";
constexpr std::string_view nothingToDo = "none"; // nothing was to be done in it: no remote, no branch to pull into

bool isRepository(const std::filesystem::path& folder) {
    std::error_code ec;
    return std::filesystem::exists(folder / ".git", ec); // a folder, or the file of a worktree or a submodule
}

std::string firstLine(std::string_view text) {
    while (!text.empty() && (text.front() == '\n' || text.front() == '\r' || text.front() == ' ')) text.remove_prefix(1);
    return std::string{text.substr(0, text.find_first_of("\r\n"))};
}

std::string plural(int count, std::string_view noun) {
    return std::format("{} {}{}", count, noun, count == 1 ? "" : "s");
}

std::string waitsFor(const Info& info) {
    if (info.merging) return "merge";
    if (info.rebasing) return "rebase";
    return info.underWay;
}

/// The first line of a file of git's, without its spaces at the end; "" when there is none.
std::string lineOf(const std::filesystem::path& file) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) return {};
    try {
        std::string line = firstLine(readFile(file));
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) line.pop_back();
        return line;
    } catch (const std::exception&) {
        return {};
    }
}

/// `path`, which git wrote, from `folder`.
std::filesystem::path from(const std::filesystem::path& folder, std::string_view path) {
    const std::filesystem::path written = pathOf(path);
    return written.is_absolute() ? written : folder / written;
}

/// Why a push of all leaves out a branch to publish that brings no commits: the remote's branch of its name has them
/// already, or they are on its other branches.
std::string withoutCommits(Source& source, const PushPlan& plan, const std::stop_token& stop) {
    const std::string target = std::format("{}/{}", plan.remote, plan.target);
    const auto isTarget = [&](const Ref& ref) { return ref.kind == RefKind::Remote && ref.name == target; };
    if (std::ranges::any_of(source.refs(stop), isTarget))
        return std::format("{} has it already: publish it from the repository", target);
    return std::format("{} has no commits of its own", plan.branch);
}

} // namespace

std::vector<std::filesystem::path> repositoriesIn(const std::filesystem::path& folder) {
    // Only the folder itself counts: one in a repository, as a home folder with its dotfiles, still has its own.
    if (isRepository(folder)) return {};
    std::vector<std::filesystem::path> found;
    std::error_code ec;
    for (std::filesystem::directory_iterator it{folder, ec}, end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec) && isRepository(it->path())) found.push_back(it->path());
    std::ranges::sort(found, [](const std::filesystem::path& a, const std::filesystem::path& b) {
        const auto lower = [](const std::filesystem::path& path) {
            std::u8string name = path.filename().u8string();
            for (char8_t& c : name)
                if (c >= u8'A' && c <= u8'Z') c = static_cast<char8_t>(c - u8'A' + u8'a');
            return name;
        };
        return std::pair{lower(a), a} < std::pair{lower(b), b};
    });
    return found;
}

std::filesystem::path commonFolderOf(const std::filesystem::path& folder) {
    std::filesystem::path files = folder / ".git";
    // A linked worktree's .git is a file that names its own folder in the repository's: "gitdir: ...".
    constexpr std::string_view named = "gitdir:";
    if (const std::string line = lineOf(files); line.starts_with(named)) {
        std::string_view path = std::string_view{line}.substr(named.size());
        while (path.starts_with(' ')) path.remove_prefix(1);
        files = from(folder, path);
    }
    // That one names the folder it shares.
    if (const std::string common = lineOf(files / "commondir"); !common.empty()) files = from(files, common);
    std::error_code ec;
    const std::filesystem::path whole = std::filesystem::weakly_canonical(files, ec);
    return ec ? files.lexically_normal() : whole;
}

wrap::Environment listedEnvironment(const std::filesystem::path& folder, wrap::Environment environment) {
    constexpr std::string_view ceilings = "GIT_CEILING_DIRECTORIES";
#if defined(_WIN32)
    constexpr std::string_view separator = ";";
    const auto isCeilings = [&](std::string name) { // in any case
        for (char& c : name)
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        return name == ceilings;
    };
#else
    constexpr std::string_view separator = ":";
    const auto isCeilings = [&](const std::string& name) { return name == ceilings; };
#endif
    // git doesn't go into the folder the repositories are in, nor higher up; the user's own ceilings stay too.
    std::string value = textOf(folder.parent_path());
    std::erase_if(environment, [&](const auto& variable) {
        if (!isCeilings(variable.first)) return false;
        if (!variable.second.empty()) value += std::format("{}{}", separator, variable.second);
        return true;
    });
    environment.emplace_back(ceilings, std::move(value));
    return environment;
}

std::string Workspace::sharedKey(const std::filesystem::path& folder) {
    // In any case: a name that is matched by mistake only makes two of them wait for each other.
    std::string key = textOf(commonFolderOf(folder));
    for (char& c : key)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    while (key.ends_with('/')) key.pop_back();
    return key;
}

void Workspace::declare(imlui::TypeBuilder<Workspace>& type) {
    type.doc("The repositories of a folder that holds several. `git` is the one that is open.")
        .property("many", &Workspace::many)
        .doc("Whether there are any: else the app shows one repository, and nothing of this.")
        .property("folder", &Workspace::folder)
        .doc("The folder's name.")
        .property("version", &Workspace::version)
        .doc("Another number whenever `lines()`, `files()` or `doing` would be others.")
        .property("doing", &Workspace::doing)
        .doc("What is done to all of them now: \"Fetching\", \"Pulling\", \"Pushing\"; \"\" for nothing. It is said "
             "at once, and until git has ended, also after the work was cancelled.")
        .property("open", &Workspace::open)
        .doc("The place of the one that is open, 0 for none.")
        .method("lines", &Workspace::lines)
        .doc("What the list shows of each, in the order of their names.")
        .method("files", &Workspace::files, {"index"})
        .doc("The changed files of one, the first ones of many.")
        .method("enter", &Workspace::enter, {"index"})
        .doc("Opens one: `git` is that one from here on.")
        .method("leave", &Workspace::leave)
        .doc("Back to the list.")
        .method("read", &Workspace::read, {"all"})
        .doc("Reads them again: all of them, or only those in which something has changed since.")
        .method("fetchAll", &Workspace::fetchAll)
        .doc("Fetches in every one, a few at a time. Each line says how far it is and what came of it. Cancelling it "
             "stops git. It throws while something else is done to all of them, as do the next two.")
        .method("pullAll", &Workspace::pullAll)
        .doc("Pulls where that only moves the branch forward. One whose branch and upstream went apart is left as it "
             "is, and says so.")
        .method("pushOffers", &Workspace::pushOffers)
        .doc("What a push of every one would do, for `pushAll`: those with something to push, and why one of them "
             "is left out.")
        .method("pushAll", &Workspace::pushAll, {"offers"})
        .doc("Pushes the offers that aren't left out. Never a forced push.");
}

std::string Workspace::doing() const {
    const std::scoped_lock lock{m_all->mutex};
    return m_all->doing;
}

std::vector<RepoLine> Workspace::lines() const {
    const std::scoped_lock lock{m_all->mutex};
    std::vector<RepoLine> lines;
    for (const Entry& entry : m_all->entries) lines.push_back(entry.line);
    return lines;
}

std::vector<WorkFile> Workspace::files(int index) const {
    if (index < 1 || index > std::ssize(m_all->entries)) return {};
    const std::scoped_lock lock{m_all->mutex};
    return m_all->entries[static_cast<std::size_t>(index - 1)].files;
}

void Workspace::enter(int index) {
    if (index < 1 || index > std::ssize(m_all->entries)) throw std::runtime_error{"There is no such repository"};
    m_viewer->show(m_all->entries[static_cast<std::size_t>(index - 1)].source);
    m_open = index;
    notify("open");
}

void Workspace::leave() {
    m_open = 0;
    notify("open");
}

Workspace::Tell Workspace::teller() {
    return [this, all = m_all, workspace = handle()] {
        ++all->version;
        workspace.post([this] { notify("version"); }); // only while it lives
    };
}

std::vector<int> Workspace::everyIndex() const {
    std::vector<int> every(m_all->entries.size());
    std::ranges::iota(every, 0);
    return every;
}

Workspace::Groups Workspace::alone(const std::vector<int>& which) {
    Groups groups;
    for (const int one : which) groups.push_back({one});
    return groups;
}

Workspace::Groups Workspace::together(const std::vector<int>& which, const std::function<int(int)>& entryOf) const {
    Groups groups;
    std::map<std::string, std::size_t, std::less<>> places; // of the groups, by what the repositories share
    for (const int one : which) {
        const std::string& shared = m_all->entries[static_cast<std::size_t>(entryOf(one))].shared;
        if (shared.empty()) {
            groups.push_back({one});
            continue;
        }
        const auto [place, isNew] = places.try_emplace(shared, groups.size());
        if (isNew) groups.emplace_back();
        groups[place->second].push_back(one);
    }
    return groups;
}

std::shared_ptr<Workspace::Ending> Workspace::begin(std::string doing) {
    const Tell tell = teller();
    {
        const std::scoped_lock lock{m_all->mutex};
        if (!m_all->doing.empty()) throw std::runtime_error{m_all->doing + ": wait for it"};
        m_all->doing = std::move(doing);
        for (Entry& entry : m_all->entries)
            entry.line.outcome = entry.line.kind = entry.line.result = entry.line.detail = {};
    }
    tell();
    return std::make_shared<Ending>(m_all, tell);
}

void Workspace::each(const Groups& groups, const std::stop_token& stop, const std::function<void(int)>& work) {
    std::atomic<std::size_t> next{0};
    const auto take = [&] {
        for (std::size_t i = next++; i < groups.size(); i = next++)
            for (const int one : groups[i]) {
                if (stop.stop_requested()) return;
                work(one);
            }
    };
    std::vector<std::jthread> others;
    for (std::size_t i = 1; i < std::min(atOnce, groups.size()); ++i) others.emplace_back(take);
    take();
}

void Workspace::readOne(All& all, int index, const std::stop_token& stop, std::optional<Signs> known) {
    Entry& entry = all.entries[static_cast<std::size_t>(index)];
    RepoLine read;
    std::vector<WorkFile> files;
    std::optional<Signs> signs = std::move(known);
    try {
        if (!signs) signs = entry.source->signs(stop);
        const Info info = entry.source->info(stop);
        files = entry.source->status(stop);
        read.branch = info.branch;
        read.head = info.head;
        read.upstream = info.upstream;
        read.ahead = info.ahead;
        read.behind = info.behind;
        read.upstreamGone = info.upstreamGone;
        read.waits = waitsFor(info);
        read.changed = static_cast<int>(files.size());
        read.conflicts = static_cast<int>(std::ranges::count(files, Change::Conflicted, [](const WorkFile& file) {
            return file.unstaged.value_or(Change::Modified);
        }));
        read.stashes = info.stashes;
        read.remote = !info.remotes.empty();
        if (files.size() > filesShown) files.resize(filesShown);
    } catch (const std::exception& problem) {
        if (stop.stop_requested()) return; // it wasn't read: what is known of it stays
        read.problem = firstLine(problem.what());
        signs.reset();
    }
    const std::scoped_lock lock{all.mutex};
    RepoLine& line = entry.line;
    read.name = entry.name;
    read.known = true;
    read.doing = line.doing;
    read.progress = line.progress;
    read.outcome = line.outcome;
    read.kind = line.kind;
    read.result = line.result;
    read.detail = line.detail;
    line = std::move(read);
    entry.files = std::move(files);
    entry.signs = std::move(signs);
}

void Workspace::readAll(All& all, bool changedOnly, const std::stop_token& stop, const Tell& tell) {
    std::vector<int> every(all.entries.size());
    std::ranges::iota(every, 0);
    each(alone(every), stop, [&](int index) {
        Entry& entry = all.entries[static_cast<std::size_t>(index)];
        std::optional<Signs> known;
        if (changedOnly) {
            std::optional<Signs> before;
            std::string problem;
            {
                const std::scoped_lock lock{all.mutex};
                before = entry.signs;
                problem = entry.line.problem;
            }
            try {
                known = entry.source->signs(stop);
                if (before && *before == *known) return;
            } catch (const std::exception& error) {
                // One that can't be read for the same reason as before is left as it is: only F5 reads it again.
                if (stop.stop_requested() || (!problem.empty() && firstLine(error.what()) == problem)) return;
            }
        }
        const auto [wasLine, wasFiles] = [&] {
            const std::scoped_lock lock{all.mutex};
            return std::pair{entry.line, entry.files};
        }();
        readOne(all, index, stop, std::move(known));
        const std::scoped_lock lock{all.mutex};
        if (entry.line != wasLine || entry.files != wasFiles) tell();
    });
}

void Workspace::end(All& all, const Tell& tell) {
    {
        const std::scoped_lock lock{all.mutex};
        all.doing.clear();
        for (Entry& entry : all.entries) entry.line.doing = entry.line.progress = {};
    }
    tell();
}

void Workspace::start(All& all, int index, std::string doing, const Tell& tell) {
    {
        const std::scoped_lock lock{all.mutex};
        RepoLine& line = all.entries[static_cast<std::size_t>(index)].line;
        line.doing = std::move(doing);
        line.progress.clear();
    }
    tell();
}

void Workspace::finish(All& all, int index, Came came, const Tell& tell, std::string detail) {
    {
        const std::scoped_lock lock{all.mutex};
        RepoLine& line = all.entries[static_cast<std::size_t>(index)].line;
        line.doing = line.progress = {};
        line.outcome = std::move(came.outcome);
        line.kind = std::move(came.kind);
        line.result = std::move(came.result);
        line.detail = std::move(detail);
    }
    tell();
}

void Workspace::doOne(All& all, int index, std::string doing, std::string notDone, const std::stop_token& stop,
                      const Tell& tell, const Work& work) {
    Entry& entry = all.entries[static_cast<std::size_t>(index)];
    start(all, index, std::move(doing), tell);
    const Progress progress = [&all, &entry, &tell](std::string text) {
        {
            const std::scoped_lock lock{all.mutex};
            entry.line.progress = std::move(text);
        }
        tell();
    };
    try {
        finish(all, index, work(*entry.source, progress), tell);
    } catch (const std::exception& problem) {
        const std::string_view said = problem.what();
        if (stop.stop_requested())
            finish(all, index, {std::string{left}, "stopped", "stopped"}, tell);
        else if (said.contains("would be overwritten")) // git's words for it, which name the files
            finish(all, index, {std::string{left}, std::move(notDone), "would overwrite your changes"}, tell,
                   problem.what());
        else
            finish(all, index, {std::string{failed}, std::string{failed}, firstLine(said)}, tell, problem.what());
    }
    readOne(all, index, stop);
    tell();
}

imlui::Future<void> Workspace::read(bool everyOne) {
    return runAsync([all = m_all, everyOne, tell = teller()](std::stop_token stop) {
        readAll(*all, !everyOne, stop, tell);
    });
}

imlui::Future<void> Workspace::fetchAll() {
    Groups groups = together(everyIndex());
    // Those that share refs are read before the first of them is fetched: that one's fetch brings the others' news
    // too. nullopt where it couldn't be read, which its own fetch says then.
    std::vector<int> firstOf(m_all->entries.size());
    for (const std::vector<int>& group : groups)
        for (const int one : group) firstOf[static_cast<std::size_t>(one)] = group.front();
    return runAsync([all = m_all, groups = std::move(groups), firstOf = std::move(firstOf), tell = teller(),
                     ending = begin("Fetching")](std::stop_token stop) {
        std::vector<std::optional<Info>> before(all->entries.size()); // each group's only on its own thread
        ending->after([&] {
            each(groups, stop, [&](int index) {
                if (firstOf[static_cast<std::size_t>(index)] == index)
                    for (std::size_t one = 0; one < firstOf.size(); ++one) {
                        if (firstOf[one] != index || std::cmp_equal(one, index)) continue;
                        try {
                            before[one] = all->entries[one].source->info(stop);
                        } catch (const std::exception&) {
                        }
                    }
                doOne(*all, index, "Fetching", "not fetched", stop, tell,
                      [&](Source& source, const Progress& progress) -> Came {
                          const std::optional<Info>& read = before[static_cast<std::size_t>(index)];
                          const Info was = read ? *read : source.info(stop);
                          if (was.remotes.empty()) return {std::string{nothingToDo}, "", "no remote"};
                          source.fetch(true, progress, stop);
                          const Info after = source.info(stop);
                          if (after.upstream.empty() || after.upstream != was.upstream)
                              return {std::string{done}, "with no upstream", "fetched"};
                          // As with `fetch.prune`.
                          if (after.upstreamGone && !was.upstreamGone)
                              return {std::string{left}, "with upstream gone", "upstream gone"};
                          if (after.behind <= was.behind)
                              return {std::string{done}, "with nothing new", "nothing new"};
                          return {std::string{done}, "with new commits",
                                  std::format("{} new on {}", after.behind - was.behind, after.upstream)};
                      });
            });
        });
    });
}

imlui::Future<void> Workspace::pullAll() {
    return runAsync([all = m_all, groups = together(everyIndex()), tell = teller(),
                     ending = begin("Pulling")](std::stop_token stop) {
        ending->after([&] {
            each(groups, stop, [&](int index) {
                doOne(*all, index, "Pulling", "not pulled", stop, tell,
                      [&](Source& source, const Progress& progress) -> Came {
                          const Info info = source.info(stop);
                          // Where there is nothing to pull into, nothing is to be done.
                          if (info.remotes.empty()) return {std::string{nothingToDo}, "", "no remote"};
                          if (const std::string waits = waitsFor(info); !waits.empty() && waits != "bisect")
                              return {std::string{left}, "not pulled", std::format("finish the {} first", waits)};
                          if (info.branch.empty()) return {std::string{nothingToDo}, "", "detached: nothing to pull"};
                          if (info.upstream.empty()) return {std::string{nothingToDo}, "", "not published"};
                          source.fetch(false, progress, stop);
                          // After the fetch: the upstream may have been made again on the remote, or deleted.
                          const Info fetched = source.info(stop);
                          if (fetched.upstreamGone) return {std::string{left}, "not pulled", "upstream gone"};
                          // Only forward: nothing that could end in a conflict is begun in a repository nobody looks
                          // at, and no merge commit is made.
                          const Pulled pulled =
                              source.integrate(PullWay::Forward, {fetched.branch, fetched.head}, stop);
                          switch (pulled.result) {
                          case PullResult::UpToDate: return {std::string{done}, "up to date", "up to date"};
                          case PullResult::FastForward:
                              return {std::string{done}, "moved forward", plural(pulled.behind, "new commit")};
                          case PullResult::Diverged:
                              return {std::string{left}, "went apart", "went apart: open it, p joins them"};
                          case PullResult::NotForward:
                              return {std::string{left}, "not pulled", "its config asks for a merge commit"};
                          default: return {std::string{done}, "moved forward", "pulled"};
                          }
                      });
            });
        });
    });
}

imlui::Future<std::vector<PushOffer>> Workspace::pushOffers() {
    return runAsync([all = m_all, every = everyIndex()](std::stop_token stop) {
        std::vector<std::optional<PushOffer>> found(every.size());
        each(alone(every), stop, [&](int index) {
            const Entry& entry = all->entries[static_cast<std::size_t>(index)];
            try {
                const Info info = entry.source->info(stop);
                if (info.remotes.empty() || info.branch.empty() || info.head.empty()) return;
                PushOffer offer{
                    .index = index + 1, .name = entry.name, .plan = entry.source->pushPlan(stop), .left = {}};
                const PushPlan& plan = offer.plan;
                if (!plan.publish && plan.commits == 0 && !plan.isNew) return; // the remote has it all
                if (info.upstreamGone)
                    offer.left = std::format("{}/{} is gone: push it from the repository", plan.remote, plan.target);
                else if (plan.publish && plan.commits == 0)
                    offer.left = withoutCommits(*entry.source, plan, stop);
                else if (!plan.publish && plan.replaced > 0)
                    // A pull brings the upstream's commits, not those of another remote the branch is pushed to.
                    offer.left = std::format("{}/{} has {} more: {} first", plan.remote, plan.target,
                                             plural(plan.replaced, "commit"),
                                             info.upstream == plan.remote + "/" + plan.target ? "pull" : "fetch");
                found[static_cast<std::size_t>(index)] = std::move(offer);
            } catch (const std::exception&) { // its line says what is wrong with it
            }
        });
        if (stop.stop_requested()) throw std::runtime_error{"Stopped"};
        std::vector<PushOffer> offers;
        for (std::optional<PushOffer>& offer : found)
            if (offer) offers.push_back(std::move(*offer));
        return offers;
    });
}

imlui::Future<void> Workspace::pushAll(std::vector<PushOffer> offers) {
    std::vector<int> which;
    for (std::size_t i = 0; i < offers.size(); ++i)
        if (offers[i].left.empty() && offers[i].index >= 1 && offers[i].index <= std::ssize(m_all->entries))
            which.push_back(static_cast<int>(i));
    Groups groups = together(which, [&](int offered) { return offers[static_cast<std::size_t>(offered)].index - 1; });
    return runAsync([all = m_all, offers = std::move(offers), groups = std::move(groups), tell = teller(),
                     ending = begin("Pushing")](std::stop_token stop) {
        ending->after([&] {
            each(groups, stop, [&](int offered) {
                const PushOffer& offer = offers[static_cast<std::size_t>(offered)];
                doOne(*all, offer.index - 1, "Pushing", "not pushed", stop, tell,
                      [&](Source& source, const Progress& progress) -> Came {
                          source.push(offer.plan, progress, stop);
                          const std::string target = std::format("{}/{}", offer.plan.remote, offer.plan.target);
                          if (offer.plan.publish)
                              return {std::string{done}, "published", std::format("published to {}", target)};
                          // Its name alone went, to a remote that had its commits under other names.
                          if (offer.plan.commits == 0) return {std::string{done}, "updated", "pushed to " + target};
                          return {std::string{done}, "updated",
                                  std::format("pushed {}", plural(offer.plan.commits, "commit"))};
                      });
            });
        });
    });
}

} // namespace git
