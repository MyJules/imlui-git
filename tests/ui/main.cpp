// The screens' tests: the app's scripts over made-up data.
import std;
import imlui.testing;
import imlui.embedded.git_app;
import imlui.embedded.git_ui_tests;
import git.viewer;

int main(int argc, char** argv) {
    imlui::testing::UiTests tests{imlui::testing::defaultConfig(argc, argv, imlui::embedded::git_app::packages(),
                                                                imlui::embedded::git_ui_tests::packages())};
    tests.setUp([](imlui::testing::TestHost& host) { git::Viewer::install(host, nullptr); });
    return tests.run();
}
