// The screens' tests: the app's scripts over a made-up repository, of another kind for the tests in empty/, broken/,
// clean/, detached/ and orphan/.
import std;
import imlui.testing;
import imlui.embedded.git_app;
import imlui.embedded.git_ui_tests;
import git.viewer;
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
        git::Viewer::install(host, repository);
        host.registerSingleton("fake", std::make_shared<made_up::Fake>(repository));
    });
    return tests.run();
}
