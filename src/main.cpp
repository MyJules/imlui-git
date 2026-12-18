import std;

import imlui;
import imlui.embedded.git_app;
import git.git_program;
import git.viewer;
import git.workspace;

namespace {

/// The folder named on the command line, or the current one. imlui's own options aren't among `arguments`.
std::filesystem::path folder(const std::vector<std::string>& arguments) {
    const auto named = std::ranges::find_if(arguments, [](const std::string& a) { return !a.starts_with('-'); });
    const std::string_view text = named != arguments.end() ? std::string_view{*named} : ".";
    const std::filesystem::path path{std::u8string{text.begin(), text.end()}};
    std::error_code ec;
    const std::filesystem::path absolute = std::filesystem::absolute(path, ec).lexically_normal();
    return ec ? path : absolute;
}

std::string text(const std::filesystem::path& path) {
    const std::u8string name = path.u8string();
    return {name.begin(), name.end()};
}

/// A folder's name, of "work/" too.
std::string nameOf(const std::filesystem::path& folder) {
    return text(folder.has_filename() ? folder.filename() : folder.parent_path().filename());
}

} // namespace

int main(int argc, char** argv) {
    imlui::EngineConfig config = imlui::defaultConfig(argc, argv, imlui::embedded::git_app::packages());
    const std::filesystem::path shown = folder(config.scriptArguments);
    // The folder's repository, or the repositories in a folder that is none.
    std::vector<std::shared_ptr<git::GitProgram>> programs;
    std::vector<git::Repository> repositories;
    for (const std::filesystem::path& inside : git::repositoriesIn(shown)) {
        programs.push_back(std::make_shared<git::GitProgram>(inside));
        repositories.emplace_back(nameOf(inside), programs.back(), inside);
    }
    if (programs.empty()) programs.push_back(std::make_shared<git::GitProgram>(shown));
    imlui::Engine engine{std::move(config)};
    git::Workspace::install(engine, git::Viewer::install(engine, programs.front()), nameOf(shown),
                            std::move(repositories));
    const int exitCode = engine.run();

    // The terminal is the shell's again.
    bool waited = false;
    for (const auto& program : programs) {
        const std::string lost = program->finish([&] {
            if (!std::exchange(waited, true)) std::cerr << "Waiting for git to finish...\n";
        });
        if (!lost.empty()) std::println(std::cerr, "{}", lost); // on Windows `<<` would garble all but ASCII
    }
    return exitCode;
}
