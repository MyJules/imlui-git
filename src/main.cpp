import std;

import imlui;
import imlui.embedded.git_app;
import git.viewer;

int main(int argc, char** argv) {
    imlui::Engine engine{imlui::defaultConfig(argc, argv, imlui::embedded::git_app::packages())};
    git::Viewer::install(engine, nullptr); // until there is a source
    return engine.run();
}
