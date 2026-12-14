// A repository that isn't there: the same commits, changes and branches every time, and answers a test can hold back or
// make fail (`fake`).
export module made_up;

import std;

import imlui;
import git.source;
import git.types;

export namespace made_up {

enum class Kind { Full, Empty, Broken, Clean, Detached, Orphan };

class Repository final : public git::Source {
public:
    explicit Repository(Kind kind) : m_kind{kind} {}

    git::Info info(std::stop_token stop) override;
    std::vector<git::Commit> log(const git::LogQuery& query, std::stop_token stop) override;
    git::CommitDetails commit(const std::string& id, std::stop_token stop) override;
    git::Diff commitDiff(const std::string& id, const std::string& path, std::stop_token stop) override;
    std::vector<git::WorkFile> status(std::stop_token stop) override;
    git::Diff workDiff(const std::string& path, bool staged, std::stop_token stop) override;
    std::vector<git::Ref> refs(std::stop_token stop) override;

private:
    friend class Fake;
    /// Notes the call, then waits while it is held and fails if it is to.
    void answer(const std::string& call, std::stop_token stop);
    /// The commit HEAD is at.
    int head() const { return m_kind == Kind::Detached ? 9 : -m_newer; }
    /// Commit `n` as it is now, with the label of HEAD.
    git::Commit commitNow(int n) const;

    const Kind m_kind;
    std::mutex m_mutex;
    std::condition_variable_any m_released;
    std::vector<std::string> m_calls;
    std::optional<std::string> m_held, m_failing; ///< the calls that start with it
    int m_newer = 0;                              ///< commits made since the start
    bool m_changed = false;
};

/// The Lua global `fake`: what a test does to the repository.
class Fake final : public imlui::ScriptObject {
public:
    explicit Fake(std::shared_ptr<Repository> repository = {}) : m_repository{std::move(repository)} {}
    static void declare(imlui::TypeBuilder<Fake>& type);

    std::vector<std::string> calls();
    void hold(std::string start);
    void release();
    void fail(std::string start);
    void mend();
    void addCommits(int count);
    void changeFiles();

private:
    std::shared_ptr<Repository> m_repository;
};

} // namespace made_up

module :private;

namespace made_up {

namespace {

constexpr std::int64_t now = 1768478400; // the tests' clock: 2026-01-15 12:00 UTC
constexpr int historyLength = 437;

std::string idOf(int commit) {
    std::mt19937_64 random{static_cast<std::uint64_t>(commit + 7919) * 1'000'003};
    return std::format("{:016x}{:016x}{:08x}", random(), random(), random() & 0xffffffff);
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
constexpr std::array<std::pair<const char*, const char*>, 5> authors{{{"Ada Lovelace", "ada@example.com"},
                                                                      {"Zoë Müller", "zoe@example.com"},
                                                                      {"Bo", "bo@example.com"},
                                                                      {"山田 太郎", "taro@example.com"},
                                                                      {"Maximiliane von Hohenstein", "max@example.com"}}};

/// The time between commits grows: minutes at the top, weeks at the bottom.
std::int64_t timeOf(int commit) { return now - 240 - static_cast<std::int64_t>(std::pow(commit, 2.4) * 60.0); }

/// `commit`: 0 is the newest at the start, newer ones are below 0.
git::Commit commitAt(int commit) {
    git::Commit c;
    c.id = idOf(commit);
    c.shortId = c.id.substr(0, 7);
    const auto n = static_cast<std::size_t>(commit + 1000);
    std::tie(c.author, c.email) = authors[n % authors.size()];
    c.time = commit < 0 ? now : timeOf(commit);
    c.subject = commit < 0 ? std::format("New commit {}", -commit) : subjects[n % subjects.size()];
    if (commit + 1 < historyLength) c.parents.push_back(idOf(commit + 1));
    if (commit % 12 == 3) {
        c.subject = std::format("Merge branch 'topic-{}'", commit / 12 + 1);
        c.parents.push_back(idOf(commit + 5));
    }
    using enum git::RefKind;
    if (commit == 2) c.labels = {{Remote, "origin/main"}, {Remote, "origin/HEAD"}};
    if (commit == 5) c.labels = {{Branch, "feature/search"}};
    if (commit == 9) c.labels = {{Tag, "v2.4.0"}, {Branch, "release"}, {Remote, "origin/release"}, {Tag, "stable"}, {Tag, "lts"}};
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

git::Commit Repository::commitNow(int n) const {
    git::Commit c = commitAt(n);
    if (n == head()) {
        if (m_kind == Kind::Detached)
            c.labels.insert(c.labels.begin(), {git::RefKind::Head, "HEAD"});
        else
            c.labels.insert(c.labels.begin(), {git::RefKind::Branch, "main"});
    }
    return c;
}

void Repository::answer(const std::string& call, std::stop_token stop) {
    std::unique_lock lock{m_mutex};
    m_calls.push_back(call);
    m_released.wait(lock, stop, [&] { return !m_held || !call.starts_with(*m_held); });
    if (stop.stop_requested()) throw std::runtime_error{"stopped"};
    if (m_kind == Kind::Broken) throw std::runtime_error{"fatal: not a git repository (or any of the parent directories): .git"};
    if (m_failing && call.starts_with(*m_failing)) throw std::runtime_error{"fatal: the index file is locked"};
}

git::Info Repository::info(std::stop_token stop) {
    answer("info", stop);
    git::Info info{"/work/sample", "sample", "", "", ""};
    if (m_kind == Kind::Detached) {
        info.head = idOf(head());
        return info;
    }
    info.branch = m_kind == Kind::Orphan ? "fresh" : "main";
    if (m_kind == Kind::Empty || m_kind == Kind::Orphan) return info;
    info.head = idOf(head());
    info.upstream = "origin/main";
    info.ahead = 2;
    info.behind = 1;
    return info;
}

std::vector<git::Commit> Repository::log(const git::LogQuery& query, std::stop_token stop) {
    answer(std::format("log {} '{}' {}+{}", query.ref, query.search, query.skip, query.count), stop);
    if (m_kind == Kind::Empty || (m_kind == Kind::Orphan && query.ref.empty())) return {};
    const std::string search = lower(query.search);
    const int first = query.ref == "" ? head() : query.ref == "feature/search" ? 5 : 9;
    std::vector<git::Commit> found;
    int skip = query.skip;
    for (int i = first; i < historyLength && std::ssize(found) < query.count; ++i) {
        git::Commit c = commitNow(i);
        if (!lower(c.subject + "\n" + c.author).contains(search)) continue;
        if (skip-- > 0) continue;
        found.push_back(std::move(c));
    }
    return found;
}

git::CommitDetails Repository::commit(const std::string& id, std::stop_token stop) {
    const int n = numberOf(id);
    answer(std::format("commit {}", n), stop);
    git::CommitDetails d{commitNow(n), "", filesOf(n)};
    if (n == 2)
        d.body = "The watcher told of a change before the file was whole, so half of it\n"
                 "was read; it waits until nothing more comes now.\n\n"
                 "- A folder that is renamed while it is read is read again, with what\n"
                 "  was in it before\n- Short\n\nCo-Authored-By: Bo <bo@example.com>\n";
    if (n == 0) d.body = "It was asked for on every frame, which a slow disk made visible.\n\n- The watcher tells when it changed.\n- Für große Ordner wichtig.\n";
    if (n == 4)
        for (int i = 1; i <= 40; ++i)
            d.body += std::format("Paragraph {} of a long story.\n", i);
    return d;
}

git::Diff Repository::commitDiff(const std::string& id, const std::string& path, std::stop_token stop) {
    const int n = numberOf(id);
    answer(std::format("diff {} {}", n, path), stop);
    if (path.ends_with(".png")) return {{}, true, false};
    if (path == "tools/run") return {};
    git::Diff d = diffOf(path, n == 1 ? 20000 : 30);
    if (n == 0 && path == "src/old/legacy.cpp")
        d.lines = {{git::LineKind::Added, {}, 1, std::string(50, '\t') + "after the tabs"}};
    d.truncated = n == 1;
    return d;
}

std::vector<git::WorkFile> Repository::status(std::stop_token stop) {
    answer("status", stop);
    using enum git::Change;
    if (m_kind == Kind::Clean) return {};
    std::vector<git::WorkFile> files{{"src/app/window.cppm", "", Modified, Modified},
                                     {"src/merge/both.cppm", "", {}, Conflicted},
                                     {"src/new_page.cppm", "", Added, {}},
                                     {"src/search/finder.cppm", "src/find.cppm", Renamed, Modified},
                                     {"docs/notes.md", "", {}, Modified},
                                     {"tests/old_test.cpp", "", {}, Deleted},
                                     {"scratch.txt", "", {}, Untracked},
                                     {"zażółć gęślą.txt", "", {}, Untracked}};
    if (m_changed) files.insert(files.begin(), {"a_first.txt", "", Added, {}});
    return files;
}

git::Diff Repository::workDiff(const std::string& path, bool staged, std::stop_token stop) {
    answer(std::format("workdiff {} {}", path, staged ? "staged" : "unstaged"), stop);
    return diffOf(staged ? "what is staged" : "what isn't", 30);
}

std::vector<git::Ref> Repository::refs(std::stop_token stop) {
    answer("refs", stop);
    if (m_kind == Kind::Empty) return {};
    using enum git::RefKind;
    const auto ref = [](git::RefKind kind, std::string name, int commit, bool current = false, std::string upstream = "",
                        int ahead = 0, int behind = 0) {
        return git::Ref{kind, std::move(name), idOf(commit), current, std::move(upstream), ahead, behind, timeOf(commit),
                        commitAt(commit).subject};
    };
    const bool onBranch = m_kind != Kind::Detached && m_kind != Kind::Orphan;
    std::vector<git::Ref> refs{
        ref(Branch, "main", 0, onBranch, "origin/main", 2, 1),
        ref(Branch, "feature/search", 5, false, "origin/feature/search", 0, 12),
        ref(Branch, "fix/a-branch-with-a-name-that-goes-on-and-on-much-longer-than-any-column", 30),
        ref(Branch, "release", 9, false, "origin/release"),
        ref(Remote, "origin/main", 2),
        ref(Remote, "origin/release", 9),
        ref(Tag, "v2.4.0", 9)};
    for (int i = 49; i < historyLength; i += 40)
        refs.push_back(ref(Tag, std::format("v2.{}.0-{}", 4 - i / 100, i), i));
    return refs;
}

void Fake::declare(imlui::TypeBuilder<Fake>& type) {
    type.doc("What a test does to the made-up repository. Calls are named by how they start: \"log\", \"commit 3\".")
        .method("calls", &Fake::calls)
        .doc("What was asked since the last calls().")
        .method("hold", &Fake::hold, {"start"})
        .doc("Keeps back the answers of these calls.")
        .method("release", &Fake::release)
        .method("fail", &Fake::fail, {"start"})
        .doc("Makes these calls fail.")
        .method("mend", &Fake::mend)
        .method("addCommits", &Fake::addCommits, {"count"})
        .method("changeFiles", &Fake::changeFiles);
}

std::vector<std::string> Fake::calls() {
    const std::scoped_lock lock{m_repository->m_mutex};
    return std::exchange(m_repository->m_calls, {});
}
void Fake::hold(std::string start) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_held = std::move(start);
}
void Fake::release() {
    {
        const std::scoped_lock lock{m_repository->m_mutex};
        m_repository->m_held.reset();
    }
    m_repository->m_released.notify_all();
}
void Fake::fail(std::string start) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_failing = std::move(start);
}
void Fake::mend() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_failing.reset();
}
void Fake::addCommits(int count) {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_newer += count;
}
void Fake::changeFiles() {
    const std::scoped_lock lock{m_repository->m_mutex};
    m_repository->m_changed = true;
}

} // namespace made_up
