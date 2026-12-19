// The screens' tests: the app's scripts over a made-up repository, of another kind for the tests in empty/, broken/,
// clean/, detached/ and orphan/.
import std;
import imlui.testing;
import imlui.embedded.git_app;
import imlui.embedded.git_ui_tests;
import git.viewer;
import git.workspace;
import made_up;

int main(int argc, char** argv) {
    imlui::testing::UiTests tests{imlui::testing::defaultConfig(argc, argv, imlui::embedded::git_app::packages(),
                                                                imlui::embedded::git_ui_tests::packages())};
    tests.setUp([](imlui::testing::TestHost& host) {
        using enum made_up::Kind;
        constexpr std::pair<std::string_view, made_up::Kind> folders[] = {
            {"empty/", Empty}, {"broken/", Broken}, {"clean/", Clean}, {"detached/", Detached}, {"orphan/", Orphan}};
        auto kind = Full;
        for (const auto& [folder, of] : folders)
            if (host.test().starts_with(folder)) kind = of;
        auto repository = std::make_shared<made_up::Repository>(kind);
        const auto viewer = git::Viewer::install(host, repository);
        auto fake = std::make_shared<made_up::Fake>(repository);
        host.registerSingleton("fake", fake);
        // A folder of repositories: `fake:of(name)` is the one the test changes.
        std::vector<git::Repository> repositories;
        if (host.test().starts_with("many/")) {
            constexpr std::pair<std::string_view, made_up::Kind> inside[] = {
                {"docs", Clean}, {"engine", Full}, {"protocol", Detached}, {"tools", Broken}, {"ui", Clean}};
            // docs and ui share their refs, as a repository and its worktree do: the same folder has no .git, which
            // makes it the common one of both.
            const bool sharing = host.test().ends_with("::a repository and its worktree are never at work at once") ||
                                 host.test().ends_with("::a worktree fetched after its repository has the same news");
            // protocol's name is a long one: "protocol-buffers-and-their-schemas".
            const bool longName = host.test().contains("a long name");
            for (const auto& [shortName, of] : inside) {
                const std::string name =
                    longName && shortName == "protocol" ? "protocol-buffers-and-their-schemas" : std::string{shortName};
                auto one = std::make_shared<made_up::Repository>(of);
                fake->add(name, one);
                const bool shares = sharing && (name == "docs" || name == "ui");
                repositories.emplace_back(name, std::move(one),
                                          shares ? std::filesystem::path{"/work/docs"} : std::filesystem::path{});
            }
        }
        git::Workspace::install(host, viewer, "work", std::move(repositories));
        // What the last run left unfinished, in this repository and in another one.
        if (host.test().ends_with("::what the last run left unfinished is there again") ||
            host.test().ends_with("::git's message for a merge comes before the text of the last run"))
            host.store("drafts.lua", "{\n"
                                     "    [\"/work/other\"] = { summary = \"Another one's\", description = \"\" },\n"
                                     "    [\"/work/sample\"] = { summary = \"From last time\", description = \"Its second line\" },\n"
                                     "}\n");
        // And what was written for the merge that waits, at the commit HEAD is at now; or for another merge there.
        const bool same = host.test().ends_with("::what was written for a merge is there again in the same merge");
        if (same || host.test().ends_with("::what was written for another merge at the same commit isn't there"))
            host.store("drafts.lua",
                       std::format("{{\n    [\"/work/sample\"] = {{ summary = \"From last time\", description = \"\",\n"
                                   "        pending = {{ summary = \"Merge topic, as I wrote it\", description = \"\", "
                                   "head = \"{}\", what = \"merge\", prepared = \"Merge branch '{}'\\n\\nIts two commits "
                                   "belong together.\\n\" }} }},\n}}\n",
                                   repository->info({}).head, same ? "topic" : "other"));
        // Drafts of many repositories, the oldest of long ago.
        if (host.test().ends_with("::only the newest drafts are kept")) {
            const auto now =
                std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
                    .count();
            constexpr int many = 55, longAgo = 2 * 365 * 24 * 60 * 60;
            std::string drafts = "{\n";
            for (int i = 0; i < many; ++i)
                drafts +=
                    std::format("    [\"/work/r{}\"] = {{ summary = \"Draft {}\", time = {} }},\n", i, i, now - i);
            drafts += std::format("    [\"/work/old\"] = {{ summary = \"Old\", time = {} }},\n}}\n", now - longAgo);
            host.store("drafts.lua", drafts);
        }
    });
    return tests.run();
}
