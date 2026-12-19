// A repository that isn't there: the same commits, changes and branches every time, which can be staged and committed,
// and answers a test can hold back or make fail (`fake`).
export module made_up;

import std;

import imlui;
import git.source;
import git.types;
import made_up_diff;

export namespace made_up {

enum class Kind { Full, Empty, Broken, Clean, Detached, Orphan };

class Repository final : public git::Source {
public:
    explicit Repository(Kind kind);

    git::Info info(std::stop_token stop) override;
    std::vector<git::Commit> log(const git::LogQuery& query, std::stop_token stop) override;
    git::CommitDetails commit(const std::string& id, std::stop_token stop) override;
    git::Diff commitDiff(const std::string& id, const std::string& path, std::stop_token stop) override;
    std::vector<git::WorkFile> status(std::stop_token stop) override;
    git::Diff workDiff(const std::string& path, bool staged, std::stop_token stop) override;
    std::vector<git::Ref> refs(std::stop_token stop) override;
    void stage(const std::vector<std::string>& paths, std::stop_token stop) override;
    void stageWithMarkers(const std::vector<std::string>& paths, std::stop_token stop) override;
    void unstage(const std::vector<std::string>& paths, std::stop_token stop) override;
    std::vector<std::string> stageAll(std::stop_token stop) override;
    void unstageAll(std::stop_token stop) override;
    git::RevertPlan revertPlan(const std::vector<std::string>& paths, bool staged, std::stop_token stop) override;
    void revert(const git::RevertPlan& plan, std::stop_token stop) override;
    std::string makeCommit(const std::string& message, std::stop_token stop) override;
    git::Signs signs(std::stop_token stop) override;
    git::LastCommit lastCommit(std::stop_token stop) override;
    void stageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                    std::stop_token stop) override;
    void unstageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                      std::stop_token stop) override;
    std::string amend(const std::string& id, const std::string& message, std::stop_token stop) override;
    std::string preparedMessage(std::stop_token stop) override;
    void stash(const git::StashRequest& request, std::stop_token stop) override;
    git::Unstashed unstash(const std::string& id, bool keep, std::stop_token stop) override;
    void dropStash(const std::string& id, std::stop_token stop) override;
    void fetch(bool all, const git::Progress& progress, std::stop_token stop) override;
    git::Pulled integrate(git::PullWay way, const git::Checkout& asked, std::stop_token stop) override;
    void abortMerge(std::stop_token stop) override;
    git::Distance distance(git::RefKind kind, const std::string& name, std::stop_token stop) override;
    git::Pulled mergeIn(git::RefKind kind, const std::string& name, const git::Checkout& into,
                        std::stop_token stop) override;
    git::Pulled rebaseOnto(git::RefKind kind, const std::string& name, const git::Checkout& rebased,
                           std::stop_token stop) override;
    git::Pulled continueRebase(bool skip, int step, std::stop_token stop) override;
    void abortRebase(std::stop_token stop) override;
    git::PushPlan pushPlan(std::stop_token stop) override;
    void push(const git::PushPlan& plan, const git::Progress& progress, std::stop_token stop) override;
    std::string switchTo(git::RefKind kind, const std::string& name, std::stop_token stop) override;
    void createBranch(const std::string& name, const std::string& from, std::stop_token stop) override;
    int onlyIn(git::RefKind kind, const std::string& name, std::stop_token stop) override;
    void deleteBranch(git::RefKind kind, const std::string& name, const std::string& id, const git::Progress& progress,
                      std::stop_token stop) override;

private:
    friend class Fake;
    /// Notes the call, then waits while it is held and fails if it is to.
    void answer(const std::string& call, std::stop_token stop);
    struct Stash;
    git::Commit stashCommit(const Stash& stash) const;
    Stash* findStash(const std::string& id);
    /// The commit HEAD is at.
    int head() const { return (m_kind == Kind::Detached ? 9 : 0) - m_newer; }
    /// Whether HEAD is a branch whose first commit was made here, or isn't yet.
    bool fresh() const { return m_kind == Kind::Empty || m_kind == Kind::Orphan; }
    /// The changes of a file of `m_files`.
    ChangedText& textOf(const git::WorkFile& file);
    git::Diff diffOfFile(const git::WorkFile& file, bool staged);
    /// Moves lines of one of the file's diffs to the other.
    void moveLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines, bool staged);
    void stageFile(git::WorkFile& file);
    void unstageFile(git::WorkFile& file);
    /// Commit `n` as it is now, with the label of HEAD.
    git::Commit commitNow(int n) const;
    /// How many commits the upstream lacks.
    int ahead() const { return m_ahead + m_newer - static_cast<int>(m_replaced.size()); }
    /// Takes what is staged out of the changed files.
    void commitStaged();
    /// The whole message of commit `n`, as lastCommit() has it.
    [[nodiscard]] std::string messageOf(int n) const;
    git::Signs signsNow() const;

    const Kind m_kind;
    std::string m_name = "sample"; ///< its folder's
    std::mutex m_mutex;
    std::condition_variable_any m_released;
    std::vector<std::string> m_calls;
    std::optional<std::string> m_held, m_failing; ///< the calls that start with it
    bool m_heldThroughStop = false;               ///< `m_held` isn't let go when the call is stopped
    std::string m_failure;
    struct Stash {
        int number;
        std::string subject;
        std::vector<git::WorkFile> files;
    };
    std::vector<Stash> m_stashes;          ///< the newest first
    int m_stashed = 0;                     ///< ever
    bool m_clashing = false;               ///< stashes come back with conflicts
    bool m_resolving = false;              ///< and git resolves them as the user did before
    int m_newer = 0;                       ///< commits made since the start
    std::map<int, std::string> m_messages; ///< of those made here
    std::set<int> m_replaced;              ///< by an amended one
    int m_signsAsked = 0, m_edits = 0;
    bool m_watched = false; ///< whether the signs tell of changes
    git::Signs m_signs;
    std::vector<git::WorkFile> m_files;
    std::map<std::string, ChangedText> m_texts; ///< of those that were asked for
    std::set<std::string> m_marked;             ///< those with conflict markers
    std::set<std::string> m_apart;              ///< submodules and other repositories
    bool m_merging = false;
    std::string m_underWay; ///< git::Info::underWay
    /// As git::GitProgram refuses when something else is checked out than the user was asked about.
    void requireCheckout(const git::Checkout& asked) const;

    int m_step = 0;        ///< of a rebase that waits, of two
    bool m_paused = false; ///< it waits where its list of steps says so, not for conflicts: git::Info::paused
    git::Distance m_distance{.ours = 2, .theirs = 3, .pushed = 0};
    /// What `pulled` with conflicts leaves.
    void leaveConflicts(const git::Pulled& pulled);
    int m_unmerged = 0;              ///< commits only a branch has
    std::set<std::string> m_deleted; ///< branches
    std::string m_branch;            ///< HEAD's, once it was switched to
    std::string m_called;            ///< another name for main, which keeps its upstream: git::Info::branch
    git::Pulled m_pull{.result = git::PullResult::FastForward, .ahead = 0, .behind = 1, .files = {}}; ///< what one does
    int m_ahead = 2, m_behind = 1;
    int m_onlyThere = 0, m_foreign = 0; ///< commits a push would replace, and those of them that were never here
    std::vector<std::string> m_remotes{"origin"};
    bool m_hasUpstream = true;
    bool m_gone = false; ///< the upstream's branch was deleted on the remote
    /// What a fetch brings, in this one and those that share its refs: how far the upstream is ahead, whether it is gone.
    std::optional<std::pair<int, bool>> m_fetched;
    std::vector<Repository*> m_sharing; ///< those that share its refs, as a repository's linked worktrees do
    std::string m_pushRemote; ///< another remote than the upstream's, which hasn't the branch yet; "" for none
};

/// The Lua global `fake`: what a test does to the repository.
class Fake final : public imlui::ScriptObject {
public:
    explicit Fake(std::shared_ptr<Repository> repository = {}) : m_repository{std::move(repository)} {}
    static void declare(imlui::TypeBuilder<Fake>& type);

    std::vector<std::string> calls();
    void hold(std::string start);
    void holdThroughStop(std::string start);
    void release();
    void fail(std::string start, std::optional<std::string> message);
    void mend();
    void addCommits(int count);
    void watch();
    int signsAsked();
    void edit();
    void changeFiles();
    void setFiles(std::vector<git::WorkFile> files, std::vector<std::string> apart);
    void setDiff(std::string path, std::string patch, bool staged);
    void startMerge();
    /// A rebase begun in a terminal waits at an `edit`, at its first commit of two.
    void pauseRebase();
    void makeStashesClash();
    /// What was begun in a terminal: git::Info::underWay.
    void setUnderWay(std::string what);
    /// The conflicts stashes come back with are resolved by git, as the user did before.
    void makeGitResolve();
    void removeMarkers();
    void setPull(git::Pulled pulled);
    void setDistance(git::Distance distance);
    void setUnmerged(int commits);
    void setReplaced(int commits, int foreign);
    void setRemotes(std::vector<std::string> names, bool hasUpstream);
    void pushElsewhere(std::string remote);
    /// One of a folder's repositories, which `of(name)` makes the one that the calls above are about.
    void add(std::string name, std::shared_ptr<Repository> repository);
    void of(std::string name);
    /// How far the branch and its upstream are apart.
    void setApart(int ahead, int behind);
    void setGone();
    void addStashes(int count);
    /// Another name for the branch main, which keeps its upstream.
    void callBranch(std::string name);
    /// This one and `name` share their refs, as a repository and its linked worktree do.
    void share(std::string name);
    void setFetched(int behind, bool gone);
    void removeRef(std::string name);
    void setMessage(std::string text);

private:
    std::shared_ptr<Repository> m_repository;
    std::map<std::string, std::shared_ptr<Repository>> m_named;
};

} // namespace made_up

module :private;

namespace made_up {

namespace {

constexpr std::int64_t now = 1768478400; // the tests' clock: 2026-01-15 12:00 UTC
constexpr int historyLength = 437;

std::string idOf(int commit) {
    std::mt19937_64 random{static_cast<std::uint64_t>(commit + 7919) * 1'000'003};
    // In this order everywhere: that of a call's arguments isn't the same on each system.
    const std::uint64_t end = random(), middle = random(), start = random();
    return std::format("{:016x}{:016x}{:08x}", start, middle, end & 0xffffffff);
}

constexpr std::array subjects{
    "Fix the crash when a folder disappears while it is read",
    "The search starts again from the top",
    "Żółty pasek: poprawka tłumaczeń na polski",
    "Remove what nobody calls",
    "修复在窄终端中换行的错误",
    "Faster start: the fonts are read when the first text needs them, not before the window opens, which took longer "
    "than everything else together on a cold disk",
    "Tests for the empty list",
    "Update the notes",
    "Größere Schrift in den Überschriften",
    "A page for the settings",
    "Keep the selection over a reload",
    "Docs: how to build on Linux",
};
constexpr std::string_view newestBody =
    "It was asked for on every frame, which a slow disk made visible.\n\n- The watcher "
    "tells when it changed.\n- Für große Ordner wichtig.\n";
constexpr std::array<std::pair<const char*, const char*>, 5> authors{
    {{"Ada Lovelace", "ada@example.com"},
     {"Zoë Müller", "zoe@example.com"},
     {"Bo", "bo@example.com"},
     {"山田 太郎", "taro@example.com"},
     {"Maximiliane von Hohenstein", "max@example.com"}}};

/// The time between commits grows: minutes at the top, weeks at the bottom.
std::int64_t timeOf(int commit) {
    return commit < 0 ? now : now - 240 - static_cast<std::int64_t>(std::pow(commit, 2.4) * 60.0);
}

/// `commit`: 0 is the newest at the start, newer ones are below 0.
git::Commit commitAt(int commit) {
    git::Commit c;
    c.id = idOf(commit);
    c.shortId = c.id.substr(0, 7);
    const auto n = static_cast<std::size_t>(commit + 1000);
    std::tie(c.author, c.email) = authors[n % authors.size()];
    c.time = timeOf(commit);
    c.subject = commit < 0 ? std::format("New commit {}", -commit) : subjects[n % subjects.size()];
    if (commit + 1 < historyLength) c.parents.push_back(idOf(commit + 1));
    if (commit % 12 == 3) {
        c.subject = std::format("Merge branch 'topic-{}'", commit / 12 + 1);
        c.parents.push_back(idOf(commit + 5));
    }
    using enum git::RefKind;
    if (commit == 2) c.labels = {{Remote, "origin/main"}, {Remote, "origin/HEAD"}};
    if (commit == 5) c.labels = {{Branch, "feature/search"}};
    if (commit == 9)
        c.labels = {{Tag, "v2.4.0"}, {Branch, "release"}, {Remote, "origin/release"}, {Tag, "stable"}, {Tag, "lts"}};
    if (commit > 9 && commit % 40 == 9) c.labels = {{Tag, std::format("v2.{}.0", 4 - commit / 100)}};
    return c;
}

int numberOf(const std::string& id) {
    for (int i = -50; i < historyLength; ++i)
        if (idOf(i) == id) return i;
    throw std::runtime_error{std::format("fatal: bad object {}", id)};
}

std::string lower(std::string_view text) {
    std::string out{text};
    std::ranges::transform(out, out.begin(), [](unsigned char c) { return c < 0x80 ? std::tolower(c) : c; });
    return out;
}

std::vector<git::CommitFile> filesOf(int commit) {
    using enum git::Change;
    if (commit % 12 == 3) return {};
    if (commit == 0)
        return {{"docs/getting-started.md", "", Modified, 12, 3, false},
                {"src/app/window.cppm", "", Modified, 1204, 87, false},
                {"src/app/a/rather/deeply/nested/folder/with/a/long/name/settings_page.cppm", "", Added, 240, 0, false},
                {"src/app/icon.png", "", Modified, 0, 0, true},
                {"src/old/legacy.cpp", "", Deleted, 0, 318, false},
                {"src/search/finder.cppm", "src/find.cppm", Renamed, 4, 4, false},
                {"tests/finder_copy_test.cpp", "tests/finder_test.cpp", Copied, 9, 1, false},
                {"tools/run", "", TypeChanged, 1, 1, false},
                {"übersetzungen/größe.txt", "", Modified, 2, 2, false}};
    if (commit == 1) return {{"data/generated.txt", "", Modified, 20000, 0, false}};
    if (commit == 6) {
        std::vector<git::CommitFile> many;
        for (int i = 1; i <= 90; ++i)
            many.push_back({std::format("src/module_{:02}/part.cppm", i), "", Modified, i, i / 2, false});
        return many;
    }
    return {{"src/app/window.cppm", "", Modified, 3, 1, false}, {"tests/window_test.cpp", "", Added, 20, 0, false}};
}

git::Diff diffOf(const std::string& what, int lines) {
    using enum git::LineKind;
    git::Diff d;
    d.lines = {{Hunk, 10, 10, "export class Window {"},
               {Context, 10, 10, "public:"},
               {Deleted, 11, {}, "\tvoid show(int width, int height);"},
               {Added, {}, 11, "\tvoid show(Size size); // of " + what},
               {Added, {}, 12, "\tstd::string title = \"" + std::string(160, 'x') + "the end\";"},
               {Context, 12, 13, "    // Breite und Höhe: 幅と高さ"},
               {Context, 13, 14, ""}};
    for (int i = 0, old = 14; i < lines; ++i) {
        const bool added = i % 9 == 4;
        d.lines.push_back({added ? Added : Context, added ? std::nullopt : std::optional{old++}, 15 + i,
                           std::format("    line {} of the rest", i + 1)});
    }
    d.lines.push_back({Note, {}, {}, "No newline at end of file"});
    return d;
}

} // namespace

Repository::Repository(Kind kind) : m_kind{kind} {
    m_signs = signsNow();
    if (kind == Kind::Clean) return;
    using enum git::Change;
    m_files = {{"src/app/window.cppm", "", Modified, Modified},
               {"src/merge/both.cppm", "", {}, Conflicted},
               {"src/new_page.cppm", "", Added, {}},
               {"src/search/finder.cppm", "src/find.cppm", Renamed, Modified},
               {"docs/notes.md", "", {}, Modified},
               {"tests/old_test.cpp", "", {}, Deleted},
               {"scratch.txt", "", {}, Untracked},
               {"zażółć gęślą.txt", "", {}, Untracked}};
    m_marked = {"src/merge/both.cppm"};
    m_signs = signsNow();
}

git::Commit Repository::commitNow(int n) const {
    git::Commit c = commitAt(n);
    if (const auto message = m_messages.find(n); message != m_messages.end())
        c.subject = message->second.substr(0, message->second.find('\n'));
    if (fresh() && n == -1) c.parents.clear();
    if (n == head()) {
        if (m_kind == Kind::Detached)
            c.labels.insert(c.labels.begin(), {git::RefKind::Head, "HEAD"});
        else
            c.labels.insert(c.labels.begin(), {git::RefKind::Branch, m_kind == Kind::Orphan ? "fresh" : "main"});
    }
    return c;
}

void Repository::answer(const std::string& call, std::stop_token stop) {
    std::unique_lock lock{m_mutex};
    if (call == "signs")
        ++m_signsAsked; // at no special time, so not among the calls
    else
        m_calls.push_back(call);
    const auto free = [&] { return !m_held || !call.starts_with(*m_held); };
    if (m_heldThroughStop)
        m_released.wait(lock, free);
    else
        m_released.wait(lock, stop, free);
    if (stop.stop_requested()) throw std::runtime_error{"stopped"};
    if (m_kind == Kind::Broken)
        throw std::runtime_error{"fatal: not a git repository (or any of the parent directories): .git"};
    if (m_failing && call.starts_with(*m_failing)) throw std::runtime_error{m_failure};
}

git::Info Repository::info(std::stop_token stop) {
    answer("info", stop);
    git::Info info;
    info.root = "/work/" + m_name;
    info.name = m_name;
    info.merging = m_merging;
    info.underWay = m_underWay;
    if (m_step > 0) {
        info.head = idOf(head());
        info.rebasing = true;
        info.rebased = "main";
        info.step = m_step;
        info.steps = 2;
        info.paused = m_paused;
        return info;
    }
    {
        const std::scoped_lock lock{m_mutex};
        info.stashes = static_cast<int>(m_stashes.size());
    }
    if (m_kind == Kind::Detached) {
        info.head = idOf(head());
        return info;
    }
    info.branch = m_kind == Kind::Orphan ? "fresh" : "main";
    if (!fresh() || m_newer > 0) info.head = idOf(head());
    if (fresh()) return info;
    info.remotes = m_remotes;
    if (!m_branch.empty()) info.branch = m_branch;
    if (!m_hasUpstream || !m_branch.empty()) return info;
    info.upstream = "origin/main";
    info.upstreamGone = m_gone;
    info.ahead = ahead();
    info.behind = m_behind;
    if (!m_called.empty()) info.branch = m_called;
    return info;
}

std::vector<git::Commit> Repository::log(const git::LogQuery& query, std::stop_token stop) {
    answer(std::format("log {} '{}' {}+{}", query.ref, query.search, query.skip, query.count), stop);
    if (query.stashes) {
        const std::scoped_lock lock{m_mutex};
        return m_stashes | std::views::transform([&](const Stash& stash) { return stashCommit(stash); }) |
               std::ranges::to<std::vector>();
    }
    const int end = fresh() && query.ref.empty() ? 0 : historyLength;
    const std::string search = lower(query.search);
    const int first = query.ref == "" ? head() : query.ref == "feature/search" ? 5 : 9;
    std::vector<git::Commit> found;
    int skip = query.skip;
    for (int i = first; i < end && std::ssize(found) < query.count; ++i) {
        if (m_replaced.contains(i)) continue;
        git::Commit c = commitNow(i);
        if (!lower(c.subject + "\n" + c.author).contains(search)) continue;
        if (skip-- > 0) continue;
        found.push_back(std::move(c));
    }
    return found;
}

git::CommitDetails Repository::commit(const std::string& id, std::stop_token stop) {
    if (id.starts_with("57a5")) {
        answer("commit stash", stop);
        const std::scoped_lock lock{m_mutex};
        const Stash* stash = findStash(id);
        if (!stash) throw std::runtime_error{"fatal: bad object " + id};
        git::CommitDetails d{stashCommit(*stash), "", {}, ""};
        for (const git::WorkFile& file : stash->files)
            d.files.push_back({file.path, "", git::Change::Modified, 1, 1, false});
        return d;
    }
    const int n = numberOf(id);
    answer(std::format("commit {}", n), stop);
    git::CommitDetails d{commitNow(n), "", filesOf(n), ""};
    if (const auto message = m_messages.find(n); message != m_messages.end()) {
        const std::size_t line = message->second.find("\n\n");
        if (line != std::string::npos) d.body = message->second.substr(line + 2);
    }
    if (n == 2)
        d.body = "The watcher told of a change before the file was whole, so half of it\n"
                 "was read; it waits until nothing more comes now.\n\n"
                 "- A folder that is renamed while it is read is read again, with what\n"
                 "  was in it before\n- Short\n\nCo-Authored-By: Bo <bo@example.com>\n";
    if (n == 0) d.body = newestBody;
    if (n == 4)
        for (int i = 1; i <= 40; ++i)
            d.body += std::format("Paragraph {} of a long story.\n", i);
    return d;
}

git::Diff Repository::commitDiff(const std::string& id, const std::string& path, std::stop_token stop) {
    if (id.starts_with("57a5")) return diffOf("a stash", 3);
    const int n = numberOf(id);
    answer(std::format("diff {} {}", n, path), stop);
    if (path.ends_with(".png")) return {{}, true, false, ""};
    if (path == "tools/run") return {};
    git::Diff d = diffOf(path, n == 1 ? 20000 : 30);
    if (n == 0 && path == "src/old/legacy.cpp")
        d.lines = {{git::LineKind::Added, {}, 1, std::string(50, '\t') + "after the tabs"}};
    if (n == 0 && path.ends_with("größe.txt")) { // two bytes a letter
        std::string letters;
        for (int i = 0; i < 100; ++i)
            letters += "ж";
        d.lines = {{git::LineKind::Added, {}, 1, letters + "кінець"}};
    }
    d.truncated = n == 1;
    return d;
}

std::vector<git::WorkFile> Repository::status(std::stop_token stop) {
    answer("status", stop);
    const std::scoped_lock lock{m_mutex};
    return m_files;
}

git::Diff Repository::workDiff(const std::string& path, bool staged, std::stop_token stop) {
    answer(std::format("workdiff {} {}", path, staged ? "staged" : "unstaged"), stop);
    const std::scoped_lock lock{m_mutex};
    const auto file = std::ranges::find(m_files, path, &git::WorkFile::path);
    return file == m_files.end() ? git::Diff{} : diffOfFile(*file, staged);
}

ChangedText& Repository::textOf(const git::WorkFile& file) {
    const auto [text, isNew] = m_texts.try_emplace(file.path);
    if (isNew && file.staged) text->second.add(diffOf("what is staged", 30), true);
    if (isNew && file.unstaged) {
        git::Diff diff = diffOf("what isn't", 30);
        if (file.staged) diff.lines.front().oldLine = 100; // below the other
        text->second.add(diff, false);
    }
    return text->second;
}

git::Diff Repository::diffOfFile(const git::WorkFile& file, bool staged) {
    if (file.path.ends_with(".png")) return {{}, true, false, ""};
    git::Diff diff = textOf(file).diff(staged);
    if (m_apart.contains(file.path) || file.unstaged == git::Change::Conflicted) diff.stamp.clear();
    return diff;
}

void Repository::moveLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                           bool staged) {
    using enum git::Change;
    const std::scoped_lock lock{m_mutex};
    const auto file = std::ranges::find(m_files, path, &git::WorkFile::path);
    if (file == m_files.end() || stamp.empty() || diffOfFile(*file, staged).stamp != stamp)
        throw std::runtime_error{path + " has changed meanwhile"};
    ChangedText& text = textOf(*file);
    text.move(lines, staged);
    const bool isNew = file->staged == Added || file->unstaged == Untracked;
    if (!text.has(true))
        file->staged.reset();
    else if (!file->staged)
        file->staged = isNew ? Added : Modified;
    if (!text.has(false))
        file->unstaged.reset();
    else if (isNew)
        file->unstaged = file->staged ? Modified : Untracked;
    else if (!file->unstaged)
        file->unstaged = Modified;
}

std::vector<git::Ref> Repository::refs(std::stop_token stop) {
    answer("refs", stop);
    using enum git::RefKind;
    if (m_kind == Kind::Empty) {
        if (m_newer == 0) return {};
        return {{Branch, "main", idOf(head()), true, "", 0, 0, now, commitNow(head()).subject}};
    }
    const auto ref = [](git::RefKind kind, std::string name, int commit, bool current = false,
                        std::string upstream = "", int ahead = 0, int behind = 0) {
        return git::Ref{kind,    std::move(name),     idOf(commit),
                        current, std::move(upstream), ahead,
                        behind,  timeOf(commit),      commitAt(commit).subject};
    };
    const bool onBranch = m_kind != Kind::Detached && m_kind != Kind::Orphan;
    std::vector<git::Ref> refs{
        ref(Branch, "main", onBranch ? head() : 0, onBranch, "origin/main", onBranch ? ahead() : 2, 1),
        ref(Branch, "feature/search", 5, false, "origin/feature/search", 0, 12),
        ref(Branch, "fix/a-branch-with-a-name-that-goes-on-and-on-much-longer-than-any-column", 30),
        ref(Branch, "release", 9, false, "origin/release"),
        ref(Remote, "origin/main", 2),
        ref(Remote, "origin/release", 9),
        ref(Tag, "v2.4.0", 9)};
    for (int i = 49; i < historyLength; i += 40)
        refs.push_back(ref(Tag, std::format("v2.{}.0-{}", 4 - i / 100, i), i));
    std::erase_if(refs, [&](const git::Ref& each) { return each.kind != Tag && m_deleted.contains(each.name); });
    if (onBranch && m_newer > 0) refs.front().subject = commitNow(head()).subject;
    if (m_branch.empty()) return refs;
    refs.front().current = false;
    const auto current = std::ranges::find(refs, m_branch, &git::Ref::name);
    if (current != refs.end())
        current->current = true;
    else
        refs.insert(refs.begin() + 1, ref(Branch, m_branch, 0, true));
    return refs;
}

void Repository::stageFile(git::WorkFile& file) {
    using enum git::Change;
    if (!file.unstaged) return;
    if (!file.staged)
        file.staged = file.unstaged == Untracked ? Added : file.unstaged == Conflicted ? Modified : file.unstaged;
    file.unstaged.reset();
    if (const auto text = m_texts.find(file.path); text != m_texts.end()) text->second.moveAll(false);
}

void Repository::unstageFile(git::WorkFile& file) {
    using enum git::Change;
    if (!file.staged) return;
    if (file.staged == Added || file.staged == Renamed)
        file.unstaged = Untracked;
    else if (!file.unstaged)
        file.unstaged = file.staged;
    file.staged.reset();
    if (const auto text = m_texts.find(file.path); text != m_texts.end()) text->second.moveAll(true);
}

void Repository::stage(const std::vector<std::string>& paths, std::stop_token stop) {
    answer(std::format("stage {:n:s}", paths), stop);
    const std::scoped_lock lock{m_mutex};
    for (git::WorkFile& file : m_files) {
        if (!std::ranges::contains(paths, file.path)) continue;
        if (file.unstaged == git::Change::Conflicted && m_marked.contains(file.path))
            throw std::runtime_error{file.path + " still has conflict markers"};
        stageFile(file);
    }
}

void Repository::stageWithMarkers(const std::vector<std::string>& paths, std::stop_token stop) {
    answer(std::format("stage with markers {:n:s}", paths), stop);
    const std::scoped_lock lock{m_mutex};
    for (git::WorkFile& file : m_files)
        if (std::ranges::contains(paths, file.path)) stageFile(file);
}

void Repository::unstage(const std::vector<std::string>& paths, std::stop_token stop) {
    answer(std::format("unstage {:n:s}", paths), stop);
    const std::scoped_lock lock{m_mutex};
    std::vector<git::WorkFile> gone;
    for (git::WorkFile& file : m_files) {
        if (!std::ranges::contains(paths, file.path)) continue;
        unstageFile(file);
        if (std::ranges::contains(paths, file.oldPath)) gone.push_back({file.oldPath, "", {}, git::Change::Deleted});
        file.oldPath.clear();
    }
    m_files.append_range(gone);
}

std::vector<std::string> Repository::stageAll(std::stop_token stop) {
    answer("stageAll", stop);
    const std::scoped_lock lock{m_mutex};
    std::vector<std::string> left;
    for (git::WorkFile& file : m_files)
        if (file.repository) left.push_back(file.path);
        else if (file.unstaged != git::Change::Conflicted) stageFile(file);
    return left;
}

void Repository::unstageAll(std::stop_token stop) {
    answer("unstageAll", stop);
    const std::scoped_lock lock{m_mutex};
    for (git::WorkFile& file : m_files)
        unstageFile(file);
}

git::RevertPlan Repository::revertPlan(const std::vector<std::string>& paths, bool staged, std::stop_token stop) {
    answer(std::format("revertPlan {:n:s}", paths), stop);
    using enum git::Change;
    using enum git::RevertWay;
    const std::scoped_lock lock{m_mutex};
    git::RevertPlan plan;
    plan.staged = staged;
    for (const git::WorkFile& file : m_files) {
        const auto change = staged ? file.staged : file.unstaged;
        if (!std::ranges::contains(paths, file.path) || !change) continue;
        const bool both = file.staged && file.unstaged,
                   isNew = change == Added || change == Renamed || change == Untracked;
        const auto add = [&](const std::string& path, git::RevertWay way, git::Change what, std::string why = {}) {
            plan.files.push_back(
                {path, way, std::move(why), what, what != Deleted, both && path == file.path, "as it is"});
        };
        if (change == Conflicted)
            add(file.path, Leave, Conflicted, "in conflict");
        else if (m_apart.contains(file.path))
            add(file.path, Leave, *change, "a submodule");
        else if (file.path.ends_with('/')) // a folder of two files
            for (const char* name : {"one", "two"})
                add(file.path + name, Delete, Untracked);
        else
            add(file.path, isNew ? Delete : Restore, change == Renamed ? Added : *change);
        if (change == Renamed) add(file.oldPath, Restore, Deleted);
    }
    return plan;
}

void Repository::revert(const git::RevertPlan& plan, std::stop_token stop) {
    std::vector<std::string> back, gone;
    for (const git::RevertFile& file : plan.files) {
        if (file.way == git::RevertWay::Restore) back.push_back(file.path);
        if (file.way == git::RevertWay::Delete) gone.push_back(file.path);
    }
    answer(std::format("revert {}: back {:n:s}; gone {:n:s}", plan.staged ? "staged" : "not staged", back, gone), stop);
    const std::scoped_lock lock{m_mutex};
    back.append_range(gone);
    std::erase_if(m_files, [&](git::WorkFile& file) {
        if (std::ranges::none_of(back, [&](const std::string& path) {
                return path == file.path || (file.path.ends_with('/') && path.starts_with(file.path));
            }))
            return false;
        m_texts.erase(file.path);
        file.unstaged.reset();
        if (plan.staged) file.staged.reset();
        return !file.staged;
    });
}

std::string Repository::makeCommit(const std::string& message, std::stop_token stop) {
    answer("makeCommit " + message, stop);
    const std::scoped_lock lock{m_mutex};
    m_messages[-++m_newer + (m_kind == Kind::Detached ? 9 : 0)] = message;
    m_merging = false;
    commitStaged();
    return commitAt(head()).shortId;
}

void Repository::commitStaged() {
    for (git::WorkFile& file : m_files) {
        if (file.staged) m_texts.erase(file.path);
        file.staged.reset();
        file.oldPath.clear();
    }
    std::erase_if(m_files, [](const git::WorkFile& file) { return !file.unstaged; });
}

git::Signs Repository::signsNow() const {
    git::Signs all{std::format("{} {} {} {} {} {} {} {}", m_newer, ahead(), m_behind, m_branch, m_merging, m_step,
                               m_stashed, m_stashes.size()),
                   std::format("{}", m_edits)};
    const auto number = [](std::optional<git::Change> change) { return change ? static_cast<int>(*change) : -1; };
    for (const git::WorkFile& file : m_files)
        all.files += std::format("\n{} {} {}", file.path, number(file.staged), number(file.unstaged));
    return all;
}

git::Signs Repository::signs(std::stop_token stop) {
    answer("signs", stop);
    const std::scoped_lock lock{m_mutex};
    if (m_watched) m_signs = signsNow();
    return m_signs;
}

git::LastCommit Repository::lastCommit(std::stop_token stop) {
    answer("lastCommit", stop);
    const std::scoped_lock lock{m_mutex};
    const git::Commit commit = commitNow(head());
    return {commit.id, commit.shortId, messageOf(head()), m_hasUpstream && ahead() == 0 ? "origin/main" : ""};
}

std::string Repository::messageOf(int n) const {
    if (m_messages.contains(n)) return m_messages.at(n);
    return commitNow(n).subject + "\n" + (n == 0 ? "\n" + std::string{newestBody} : "");
}

std::string Repository::amend(const std::string& id, const std::string& message, std::stop_token stop) {
    answer(std::format("amend {} {}", numberOf(id), message), stop);
    const std::scoped_lock lock{m_mutex};
    const int old = head();
    if (idOf(old) != id) throw std::runtime_error{"The last commit is another one now"};
    m_messages[old - 1] = message.empty() ? messageOf(old) : message; // "" keeps it
    m_replaced.insert(old);
    ++m_newer;
    commitStaged();
    return commitAt(head()).shortId;
}

void Repository::stageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                            std::stop_token stop) {
    answer(std::format("stageLines {} {} {}", path, stamp, lines), stop);
    moveLines(path, stamp, lines, false);
}

void Repository::unstageLines(const std::string& path, const std::string& stamp, const std::vector<int>& lines,
                              std::stop_token stop) {
    answer(std::format("unstageLines {} {} {}", path, stamp, lines), stop);
    moveLines(path, stamp, lines, true);
}

std::string Repository::preparedMessage(std::stop_token stop) {
    answer("preparedMessage", stop);
    return m_merging ? "Merge branch 'topic'\n\nIts two commits belong together.\n" : "";
}

git::Commit Repository::stashCommit(const Stash& stash) const {
    git::Commit c = commitAt(head());
    c.id = std::format("57a5{:036x}", stash.number);
    c.shortId = std::format("57a5{:03x}", stash.number);
    c.subject = stash.subject;
    c.time = now;
    c.parents = {idOf(head()), idOf(head() + 1)};
    c.labels.clear();
    return c;
}

Repository::Stash* Repository::findStash(const std::string& id) {
    const auto found = std::ranges::find(m_stashes, id, [&](const Stash& stash) { return stashCommit(stash).id; });
    return found == m_stashes.end() ? nullptr : &*found;
}

void Repository::stash(const git::StashRequest& request, std::stop_token stop) {
    using enum git::StashPart;
    const std::string& message = request.message;
    answer(std::format("stash {}'{}'",
                       request.part == Staged ? "staged "
                       : request.part == File ? "file " + request.path + " "
                       : request.untracked    ? "untracked "
                                              : "",
                       message),
           stop);
    const std::scoped_lock lock{m_mutex};
    Stash stash{++m_stashed, message.empty() ? "WIP on main: 0f99051 Last" : "On main: " + message, {}};
    std::erase_if(m_files, [&](git::WorkFile& file) {
        if (request.part == File && file.path != request.path) return false;
        if (request.part == Staged) {
            if (!file.staged) return false;
            stash.files.push_back({file.path, file.oldPath, file.staged, {}});
            file.staged.reset();
            return !file.unstaged;
        }
        if (request.part == Everything && file.unstaged == git::Change::Untracked && !request.untracked) return false;
        stash.files.push_back(file);
        return true;
    });
    m_stashes.insert(m_stashes.begin(), std::move(stash));
}

git::Unstashed Repository::unstash(const std::string& id, bool keep, std::stop_token stop) {
    answer(std::format("unstash {}{}", id.substr(0, 4), keep ? " keep" : ""), stop);
    const std::scoped_lock lock{m_mutex};
    const Stash* stash = findStash(id);
    if (!stash) throw std::runtime_error{"That stash isn't there any more"};
    if (m_clashing && m_resolving) {
        m_files = {{"src/merge/both.cppm", "", {}, git::Change::Modified}};
        return {.conflicts = {}, .resolved = true};
    }
    if (m_clashing) {
        m_files = {{"src/merge/both.cppm", "", {}, git::Change::Conflicted}};
        return {{"src/merge/both.cppm"}};
    }
    for (const git::WorkFile& file : stash->files) {
        const auto rest = std::ranges::find(m_files, file.path, &git::WorkFile::path);
        if (rest == m_files.end())
            m_files.push_back(file);
        else
            rest->staged = file.staged;
    }
    if (!keep) m_stashes.erase(m_stashes.begin() + (stash - m_stashes.data()));
    return {};
}

void Repository::dropStash(const std::string& id, std::stop_token stop) {
    answer("dropStash " + id.substr(0, 4), stop);
    const std::scoped_lock lock{m_mutex};
    if (const Stash* stash = findStash(id)) m_stashes.erase(m_stashes.begin() + (stash - m_stashes.data()));
}

void Repository::fetch(bool all, const git::Progress& progress, std::stop_token stop) {
    progress("Receiving objects: 42%");
    answer(all ? "fetch all" : "fetch", stop);
    std::optional<std::pair<int, bool>> brought;
    std::vector<Repository*> those{this};
    {
        const std::scoped_lock lock{m_mutex};
        brought = m_fetched;
        those.append_range(m_sharing);
    }
    if (!brought) return;
    for (Repository* one : those) {
        const std::scoped_lock lock{one->m_mutex};
        std::tie(one->m_behind, one->m_gone) = *brought;
    }
}

git::Pulled Repository::integrate(git::PullWay way, const git::Checkout& asked, std::stop_token stop) {
    constexpr std::array names{"ask", "merge", "rebase", "forward"};
    answer(std::format("integrate {}", names[static_cast<std::size_t>(way)]), stop);
    if (way == git::PullWay::Merge || way == git::PullWay::Rebase) requireCheckout(asked);
    const std::scoped_lock lock{m_mutex};
    git::Pulled pulled = m_pull;
    using enum git::PullResult;
    if (pulled.result == Diverged && way == git::PullWay::Merge)
        pulled.result = pulled.files.empty() ? Merged : Conflicts;
    if (pulled.result == Diverged && way == git::PullWay::Rebase)
        pulled.result = pulled.files.empty() ? Rebased : RebaseConflicts;
    if (pulled.result == Conflicts || pulled.result == RebaseConflicts)
        leaveConflicts(pulled);
    else if (pulled.result != Diverged && pulled.result != NotForward)
        m_behind = 0;
    return pulled;
}

void Repository::leaveConflicts(const git::Pulled& pulled) {
    m_merging = pulled.result == git::PullResult::Conflicts;
    if (!m_merging) m_step = 1;
    if (pulled.resolved) { // by git, as the user did before: staged
        m_files = {{"src/merge/both.cppm", "", git::Change::Modified, {}}};
        m_marked.clear();
        return;
    }
    m_files = {{"src/merge/both.cppm", "", {}, git::Change::Conflicted}};
    m_marked = {"src/merge/both.cppm"};
}

git::Distance Repository::distance(git::RefKind, const std::string& name, std::stop_token stop) {
    answer("distance " + name, stop);
    const std::scoped_lock lock{m_mutex};
    return m_distance;
}

void Repository::requireCheckout(const git::Checkout& asked) const {
    if (asked != git::Checkout{m_branch.empty() ? "main" : m_branch, idOf(head())})
        throw std::runtime_error{"asked about " + asked.branch + " at " + asked.id};
}

git::Pulled Repository::mergeIn(git::RefKind, const std::string& name, const git::Checkout& into,
                                std::stop_token stop) {
    answer("mergeIn " + name, stop);
    requireCheckout(into);
    const std::scoped_lock lock{m_mutex};
    git::Pulled pulled = m_pull;
    const bool waits = !pulled.files.empty() || pulled.resolved;
    pulled.result = waits ? git::PullResult::Conflicts : git::PullResult::Merged;
    if (waits) leaveConflicts(pulled);
    return pulled;
}

git::Pulled Repository::rebaseOnto(git::RefKind, const std::string& name, const git::Checkout& rebased,
                                   std::stop_token stop) {
    answer("rebaseOnto " + name, stop);
    requireCheckout(rebased);
    const std::scoped_lock lock{m_mutex};
    git::Pulled pulled = m_pull;
    const bool waits = !pulled.files.empty() || pulled.resolved;
    pulled.result = waits ? git::PullResult::RebaseConflicts : git::PullResult::Rebased;
    if (waits) leaveConflicts(pulled);
    return pulled;
}

git::Pulled Repository::continueRebase(bool skip, int step, std::stop_token stop) {
    answer(skip ? "continueRebase skip" : "continueRebase", stop);
    const std::scoped_lock lock{m_mutex};
    if (step != m_step) throw std::runtime_error{std::format("asked about step {}, not {}", step, m_step)};
    git::Pulled pulled = m_pull;
    if (m_step == 1) { // the second one has conflicts too
        pulled.result = git::PullResult::RebaseConflicts;
        leaveConflicts(pulled);
        m_step = 2;
        m_paused = false;
        return pulled;
    }
    pulled.result = git::PullResult::Rebased;
    pulled.files.clear();
    m_step = 0;
    m_paused = false;
    m_files.clear();
    return pulled;
}

void Repository::abortRebase(std::stop_token stop) {
    answer("abortRebase", stop);
    const std::scoped_lock lock{m_mutex};
    m_step = 0;
    m_paused = false;
    m_files.clear();
}

void Repository::abortMerge(std::stop_token stop) {
    answer("abortMerge", stop);
    const std::scoped_lock lock{m_mutex};
    m_merging = false;
    m_files.clear();
}

git::PushPlan Repository::pushPlan(std::stop_token stop) {
    answer("pushPlan", stop);
    return {.branch = "main",
            .remote = m_pushRemote.empty() ? m_remotes.front() : m_pushRemote,
            .target = "main",
            .publish = !m_hasUpstream,
            .commits = ahead(),
            .remotes = m_remotes,
            .id = idOf(head()),
            .replaced = m_onlyThere,
            .foreign = m_foreign,
            .there = m_onlyThere > 0 ? idOf(2) : "",
            .followsLocal = false,
            .isNew = !m_pushRemote.empty()};
}

void Repository::push(const git::PushPlan& plan, const git::Progress& progress, std::stop_token stop) {
    progress("Writing objects: 7%");
    answer(std::format("push {} {}/{}{}{}", plan.branch, plan.remote, plan.target, plan.publish ? " publish" : "",
                       plan.replaced > 0 ? std::format(" over {}", numberOf(plan.there)) : ""),
           stop);
    const std::scoped_lock lock{m_mutex};
    if (plan.replaced > 0) m_behind = 0;
    m_onlyThere = m_foreign = 0;
    m_ahead -= ahead();
    m_hasUpstream = true;
    m_pushRemote.clear();
}

std::string Repository::switchTo(git::RefKind kind, const std::string& name, std::stop_token stop) {
    answer(std::format("switchTo {} {}", kind == git::RefKind::Remote ? "remote" : "branch", name), stop);
    const std::scoped_lock lock{m_mutex};
    m_branch = kind == git::RefKind::Remote ? name.substr(name.find('/') + 1) : name;
    if (m_branch == "main") m_branch.clear();
    return m_branch.empty() ? "main" : m_branch;
}

void Repository::createBranch(const std::string& name, const std::string& from, std::stop_token stop) {
    answer(std::format("createBranch {} {}", name, numberOf(from)), stop);
    if (name.contains(' ')) throw std::runtime_error{std::format("\"{}\" can't be a branch's name", name)};
    const std::scoped_lock lock{m_mutex};
    m_branch = name;
}

int Repository::onlyIn(git::RefKind, const std::string& name, std::stop_token stop) {
    answer("onlyIn " + name, stop);
    const std::scoped_lock lock{m_mutex};
    return m_unmerged;
}

void Repository::deleteBranch(git::RefKind kind, const std::string& name, const std::string& id, const git::Progress&,
                              std::stop_token stop) {
    answer(std::format("deleteBranch {} {} {}", kind == git::RefKind::Remote ? "remote" : "branch", name, numberOf(id)),
           stop);
    const std::scoped_lock lock{m_mutex};
    m_deleted.insert(name);
}

void Fake::declare(imlui::TypeBuilder<Fake>& type) {
    type.doc("What a test does to the made-up repository. Calls are named by how they start: \"log\", \"commit 3\".")
        .method("calls", &Fake::calls)
        .doc("What was asked since the last calls().")
        .method("hold", &Fake::hold, {"start"})
        .doc("Keeps back the answers of these calls.")
        .method("holdThroughStop", &Fake::holdThroughStop, {"start"})
        .doc("The same, also once they are stopped: as git that takes a while to end.")
        .method("release", &Fake::release)
        .method("fail", &Fake::fail, {"start", "message"})
        .doc("Makes these calls fail, with a message of git's without one.")
        .method("mend", &Fake::mend)
        .method("addCommits", &Fake::addCommits, {"count"})
        .method("watch", &Fake::watch)
        .doc("From now on signs() tells of changes. Without it they are always the same, so that the app reads nothing "
             "again at a time the test didn't choose.")
        .method("signsAsked", &Fake::signsAsked)
        .doc("How often signs() was asked since the last signsAsked(). They aren't among the calls().")
        .method("edit", &Fake::edit)
        .doc("Changes the text of a file that was changed already.")
        .method("changeFiles", &Fake::changeFiles)
        .method("setFiles", &Fake::setFiles, {"files", "apart"})
        .doc("The work tree's changed files. Those named in `apart` are submodules or other repositories.")
        .method("setDiff", &Fake::setDiff, {"path", "patch", "staged"})
        .doc("Gives a changed file these changes, none of them staged or all: \"@@ 10 title\", \" context\", "
             "\"-deleted\", \"+added\", \"\\note\" lines.")
        .method("startMerge", &Fake::startMerge)
        .method("pauseRebase", &Fake::pauseRebase)
        .method("setUnderWay", &Fake::setUnderWay, {"what"})
        .doc("The file in conflict is from a merge, whose message git has prepared.")
        .method("makeStashesClash", &Fake::makeStashesClash)
        .method("makeGitResolve", &Fake::makeGitResolve)
        .doc("Stashes that are brought back have conflicts now.")
        .method("removeMarkers", &Fake::removeMarkers)
        .doc("As an editor does that resolves the conflicts.")
        .method("setPull", &Fake::setPull, {"pulled"})
        .doc("What the next pulls come to. With files, a merge or a rebase has conflicts.")
        .method("setDistance", &Fake::setDistance, {"distance"})
        .doc("How far each other branch is from the checked out one.")
        .method("setUnmerged", &Fake::setUnmerged, {"commits"})
        .doc("How many commits of each branch are in no other one.")
        .method("setReplaced", &Fake::setReplaced, {"commits", "foreign"})
        .doc("How many commits a push would replace on the remote, and how many of those were never in the branch.")
        .method("setRemotes", &Fake::setRemotes, {"names", "hasUpstream"})
        .method("pushElsewhere", &Fake::pushElsewhere, {"remote"})
        .doc("A push goes to this remote, which hasn't the branch yet, rather than to the upstream's.")
        .method("of", &Fake::of, {"name"})
        .doc("In a folder of repositories: the one that the other calls are about from here on.")
        .method("setApart", &Fake::setApart, {"ahead", "behind"})
        .doc("How many commits only the branch has, and how many only its upstream.")
        .method("setGone", &Fake::setGone)
        .doc("The upstream's branch is deleted on the remote.")
        .method("addStashes", &Fake::addStashes, {"count"})
        .doc("Stashes of nothing, as if they were made elsewhere.")
        .method("callBranch", &Fake::callBranch, {"name"})
        .doc("Another name for the branch main, which keeps its upstream.")
        .method("share", &Fake::share, {"name"})
        .doc("In a folder of repositories: this one and that one share their refs, as a repository and its linked "
             "worktree do. What a fetch brings shows in both.")
        .method("setFetched", &Fake::setFetched, {"behind", "gone"})
        .doc("What the next fetches bring: the upstream this many commits ahead, or gone, or there again.")
        .method("removeRef", &Fake::removeRef, {"name"})
        .doc("A branch, or a remote's, is deleted elsewhere: \"origin/main\".")
        .method("setMessage", &Fake::setMessage, {"text"})
        .doc("The whole message of the last commit, as git has it.");
}

std::vector<std::string> Fake::calls() {
    const std::scoped_lock lock{m_repository->m_mutex};
    return std::exchange(m_repository->m_calls, {});
}
void Fake::hold(std::string start) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_held = std::move(start);
    m_repository->m_heldThroughStop = false;
}
void Fake::holdThroughStop(std::string start) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_held = std::move(start);
    m_repository->m_heldThroughStop = true;
}
void Fake::release() {
    {
        const std::scoped_lock lock{m_repository->m_mutex};
        m_repository->m_held.reset();
    }
    m_repository->m_released.notify_all();
}
void Fake::fail(std::string start, std::optional<std::string> message) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_failing = std::move(start);
    m_repository->m_failure = message.value_or("fatal: the index file is locked");
}
void Fake::mend() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_failing.reset();
}
void Fake::addCommits(int count) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_newer += count;
}
void Fake::watch() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_watched = true;
}
int Fake::signsAsked() {
    const std::scoped_lock lock{m_repository->m_mutex};
    return std::exchange(m_repository->m_signsAsked, 0);
}
void Fake::edit() {
    const std::scoped_lock lock{m_repository->m_mutex};
    ++m_repository->m_edits;
}
void Fake::changeFiles() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_files.insert(m_repository->m_files.begin(), {"a_first.txt", "", git::Change::Added, {}});
}
void Fake::setFiles(std::vector<git::WorkFile> files, std::vector<std::string> apart) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_files = std::move(files);
    m_repository->m_apart = {std::from_range, std::move(apart)};
}
void Fake::setDiff(std::string path, std::string patch, bool staged) {
    const std::scoped_lock lock{m_repository->m_mutex};
    ChangedText text;
    text.add(patch, staged);
    m_repository->m_texts.insert_or_assign(path, std::move(text));
    for (git::WorkFile& file : m_repository->m_files) {
        if (file.path != path) continue;
        auto& from = staged ? file.unstaged : file.staged;
        auto& to = staged ? file.staged : file.unstaged;
        if (!to) to = from;
        from.reset();
    }
}
void Fake::startMerge() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_merging = true;
}
void Fake::pauseRebase() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_step = 1;
    m_repository->m_paused = true;
}
void Fake::setUnderWay(std::string what) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_underWay = std::move(what);
}

void Fake::makeGitResolve() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_resolving = true;
}

void Fake::makeStashesClash() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_clashing = true;
}
void Fake::setDistance(git::Distance distance) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_distance = distance;
}
void Fake::setUnmerged(int commits) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_unmerged = commits;
}
void Fake::setReplaced(int commits, int foreign) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_onlyThere = commits;
    m_repository->m_foreign = foreign;
}
void Fake::setPull(git::Pulled pulled) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_pull = std::move(pulled);
}
void Fake::setRemotes(std::vector<std::string> names, bool hasUpstream) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_remotes = std::move(names);
    m_repository->m_hasUpstream = hasUpstream;
}
void Fake::pushElsewhere(std::string remote) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_pushRemote = std::move(remote);
}
void Fake::add(std::string name, std::shared_ptr<Repository> repository) {
    repository->m_name = name;
    m_named.emplace(std::move(name), std::move(repository));
}
void Fake::of(std::string name) {
    const auto found = m_named.find(name);
    if (found == m_named.end()) throw std::runtime_error{std::format("No repository {}", name)};
    m_repository = found->second;
}
void Fake::callBranch(std::string name) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_called = std::move(name);
}
void Fake::share(std::string name) {
    const auto other = m_named.find(name);
    if (other == m_named.end()) throw std::runtime_error{std::format("No repository {}", name)};
    const std::scoped_lock lock{m_repository->m_mutex, other->second->m_mutex};
    m_repository->m_sharing.push_back(other->second.get());
    other->second->m_sharing.push_back(m_repository.get());
}
void Fake::setFetched(int behind, bool gone) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_fetched = std::pair{behind, gone};
}
void Fake::removeRef(std::string name) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_deleted.insert(std::move(name));
}
void Fake::setApart(int ahead, int behind) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_ahead = ahead + static_cast<int>(m_repository->m_replaced.size()) - m_repository->m_newer;
    m_repository->m_behind = behind;
}
void Fake::setGone() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_gone = true;
}
void Fake::addStashes(int count) {
    const std::scoped_lock lock{m_repository->m_mutex};
    for (int i = 0; i < count; ++i)
        m_repository->m_stashes.insert(m_repository->m_stashes.begin(),
                                       {++m_repository->m_stashed, "On main: made elsewhere", {}});
}
void Fake::setMessage(std::string text) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_messages[m_repository->head()] = std::move(text);
}
void Fake::removeMarkers() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_marked.clear();
}

} // namespace made_up
