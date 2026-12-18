// The `repos` global: the repositories of a folder that holds several, what their list shows of each, and what is done
// to all of them at once. The `git` global is the one of them that is open.
export module git.workspace;

import std;

import imlui;
import git.source;
import git.types;
import git.viewer;

export namespace git {

/// One of the folder's repositories.
struct Repository {
    std::string name; ///< its folder's
    std::shared_ptr<Source> source;
};

/// The folders right in `folder` that are repositories, by name. None when `folder` is in a repository itself: that
/// one is shown then.
[[nodiscard]] std::vector<std::filesystem::path> repositoriesIn(const std::filesystem::path& folder);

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
            entry.line.name = repository.name;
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

    /// What tells the list, from any thread, that something in it is another now.
    [[nodiscard]] Tell teller();
    [[nodiscard]] std::vector<int> everyIndex() const;

    /// Calls `work(index)` for each of `which`, a few at a time.
    static void each(const std::vector<int>& which, const std::stop_token& stop, const std::function<void(int)>& work);
    static void readOne(All& all, int index, const std::stop_token& stop);
    /// All of them, or with `changedOnly` those whose signs are others than when they were read.
    static void readAll(All& all, bool changedOnly, const std::stop_token& stop, const Tell& tell);
    /// Begins `doing` with all: what the last one came to is forgotten.
    static void begin(All& all, std::string doing, const Tell& tell);
    static void end(All& all, const Tell& tell);
    static void start(All& all, int index, std::string doing, const Tell& tell);
    static void finish(All& all, int index, std::string outcome, std::string result, const Tell& tell,
                       std::string detail = {});
    /// Runs `work`, which returns the outcome and the result, and notes what came of it, then reads the repository
    /// again.
    static void doOne(All& all, int index, std::string doing, const std::stop_token& stop, const Tell& tell,
                      const std::function<std::pair<std::string, std::string>(Source&, const Progress&)>& work);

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

/// Why nothing can be pulled into what is checked out, "" when something can.
std::string pullObstacle(const Info& info) {
    if (info.remotes.empty()) return "no remote";
    if (const std::string waits = waitsFor(info); !waits.empty() && waits != "bisect")
        return std::format("a {} is under way", waits);
    if (info.branch.empty()) return "on no branch";
    if (info.upstream.empty()) return "no upstream";
    if (info.upstreamGone) return "its upstream is gone";
    return {};
}

} // namespace

std::vector<std::filesystem::path> repositoriesIn(const std::filesystem::path& folder) {
    for (std::filesystem::path at = folder;; at = at.parent_path()) {
        if (isRepository(at)) return {};
        if (!at.has_relative_path() || at == at.parent_path()) break;
    }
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

void Workspace::declare(imlui::TypeBuilder<Workspace>& type) {
    type.doc("The repositories of a folder that holds several. `git` is the one that is open.")
        .property("many", &Workspace::many)
        .doc("Whether there are any: else the app shows one repository, and nothing of this.")
        .property("folder", &Workspace::folder)
        .doc("The folder's name.")
        .property("version", &Workspace::version)
        .doc("Another number whenever `lines()` or `doing` would be others.")
        .property("doing", &Workspace::doing)
        .doc("What is done to all of them now: \"Fetching\", \"Pulling\", \"Pushing\"; \"\" for nothing.")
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
             "stops git.")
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

void Workspace::each(const std::vector<int>& which, const std::stop_token& stop,
                     const std::function<void(int)>& work) {
    std::atomic<std::size_t> next{0};
    const auto take = [&] {
        for (std::size_t i = next++; i < which.size() && !stop.stop_requested(); i = next++) work(which[i]);
    };
    std::vector<std::jthread> others;
    for (std::size_t i = 1; i < std::min(atOnce, which.size()); ++i) others.emplace_back(take);
    take();
}

void Workspace::readOne(All& all, int index, const std::stop_token& stop) {
    Entry& entry = all.entries[static_cast<std::size_t>(index)];
    RepoLine read;
    std::vector<WorkFile> files;
    std::optional<Signs> signs;
    try {
        signs = entry.source->signs(stop);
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
        if (files.size() > filesShown) files.resize(filesShown);
    } catch (const std::exception& problem) {
        if (stop.stop_requested()) return; // it wasn't read: what is known of it stays
        read.problem = firstLine(problem.what());
        signs.reset();
    }
    const std::scoped_lock lock{all.mutex};
    RepoLine& line = entry.line;
    read.name = line.name;
    read.known = true;
    read.doing = line.doing;
    read.progress = line.progress;
    read.outcome = line.outcome;
    read.result = line.result;
    read.detail = line.detail;
    line = std::move(read);
    entry.files = std::move(files);
    entry.signs = std::move(signs);
}

void Workspace::readAll(All& all, bool changedOnly, const std::stop_token& stop, const Tell& tell) {
    std::vector<int> every(all.entries.size());
    std::ranges::iota(every, 0);
    each(every, stop, [&](int index) {
        Entry& entry = all.entries[static_cast<std::size_t>(index)];
        if (changedOnly) {
            std::optional<Signs> before;
            {
                const std::scoped_lock lock{all.mutex};
                before = entry.signs;
            }
            try {
                if (before && *before == entry.source->signs(stop)) return;
            } catch (const std::exception&) { // readOne says why
            }
        }
        const RepoLine was = [&] {
            const std::scoped_lock lock{all.mutex};
            return entry.line;
        }();
        readOne(all, index, stop);
        const std::scoped_lock lock{all.mutex};
        if (entry.line != was) tell();
    });
}

void Workspace::begin(All& all, std::string doing, const Tell& tell) {
    {
        const std::scoped_lock lock{all.mutex};
        all.doing = std::move(doing);
        for (Entry& entry : all.entries) entry.line.outcome = entry.line.result = entry.line.detail = {};
    }
    tell();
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

void Workspace::finish(All& all, int index, std::string outcome, std::string result, const Tell& tell,
                       std::string detail) {
    {
        const std::scoped_lock lock{all.mutex};
        RepoLine& line = all.entries[static_cast<std::size_t>(index)].line;
        line.doing = line.progress = {};
        line.outcome = std::move(outcome);
        line.result = std::move(result);
        line.detail = std::move(detail);
    }
    tell();
}

void Workspace::doOne(All& all, int index, std::string doing, const std::stop_token& stop, const Tell& tell,
                      const std::function<std::pair<std::string, std::string>(Source&, const Progress&)>& work) {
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
        auto [outcome, result] = work(*entry.source, progress);
        finish(all, index, std::move(outcome), std::move(result), tell);
    } catch (const std::exception& problem) {
        const std::string_view said = problem.what();
        if (stop.stop_requested())
            finish(all, index, "left", "stopped", tell);
        else if (said.contains("would be overwritten")) // git's words for it, which name the files
            finish(all, index, "left", "changed files are in the way", tell, problem.what());
        else
            finish(all, index, "failed", firstLine(said), tell, problem.what());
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
    return runAsync([all = m_all, every = everyIndex(), tell = teller()](std::stop_token stop) {
        begin(*all, "Fetching", tell);
        each(every, stop, [&](int index) {
            doOne(*all, index, "Fetching", stop, tell,
                  [&](Source& source, const Progress& progress) -> std::pair<std::string, std::string> {
                      if (source.info(stop).remotes.empty()) return {"left", "no remote"};
                      source.fetch(true, progress, stop);
                      return {"done", "fetched"};
                  });
        });
        end(*all, tell);
    });
}

imlui::Future<void> Workspace::pullAll() {
    return runAsync([all = m_all, every = everyIndex(), tell = teller()](std::stop_token stop) {
        begin(*all, "Pulling", tell);
        each(every, stop, [&](int index) {
            doOne(*all, index, "Pulling", stop, tell,
                  [&](Source& source, const Progress& progress) -> std::pair<std::string, std::string> {
                      const Info info = source.info(stop);
                      if (std::string obstacle = pullObstacle(info); !obstacle.empty())
                          return {"left", std::move(obstacle)};
                      source.fetch(false, progress, stop);
                      // Only forward: nothing that could end in a conflict is begun in a repository nobody looks at.
                      const Pulled pulled = source.integrate(PullWay::Ask, {info.branch, info.head}, stop);
                      switch (pulled.result) {
                      case PullResult::UpToDate: return {"done", "up to date"};
                      case PullResult::FastForward:
                          return {"done", std::format("{}", plural(pulled.behind, "new commit"))};
                      case PullResult::Diverged:
                          return {"left", std::format("went apart: {} here, {} there", pulled.ahead, pulled.behind)};
                      default: return {"done", "pulled"};
                      }
                  });
        });
        end(*all, tell);
    });
}

imlui::Future<std::vector<PushOffer>> Workspace::pushOffers() {
    return runAsync([all = m_all, every = everyIndex()](std::stop_token stop) {
        std::vector<std::optional<PushOffer>> found(every.size());
        each(every, stop, [&](int index) {
            const Entry& entry = all->entries[static_cast<std::size_t>(index)];
            try {
                const Info info = entry.source->info(stop);
                if (info.remotes.empty() || info.branch.empty() || info.head.empty()) return;
                PushOffer offer{.index = index + 1, .name = entry.line.name, .plan = entry.source->pushPlan(stop), .left = {}};
                const PushPlan& plan = offer.plan;
                if (!plan.publish && plan.commits == 0) return; // the remote has it all
                if (!plan.publish && plan.replaced > 0)
                    offer.left = std::format("the remote has {} that {} here: pull first",
                                             plural(plan.replaced, "commit"), plan.replaced == 1 ? "isn't" : "aren't");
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
    return runAsync([all = m_all, offers = std::move(offers), which = std::move(which),
                     tell = teller()](std::stop_token stop) {
        begin(*all, "Pushing", tell);
        each(which, stop, [&](int offered) {
            const PushOffer& offer = offers[static_cast<std::size_t>(offered)];
            doOne(*all, offer.index - 1, "Pushing", stop, tell,
                  [&](Source& source, const Progress& progress) -> std::pair<std::string, std::string> {
                      source.push(offer.plan, progress, stop);
                      const std::string target = std::format("{}/{}", offer.plan.remote, offer.plan.target);
                      if (offer.plan.publish) return {"done", std::format("published to {}", target)};
                      return {"done", std::format("pushed {}", plural(offer.plan.commits, "commit"))};
                  });
        });
        end(*all, tell);
    });
}

} // namespace git
