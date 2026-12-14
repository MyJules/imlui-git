import std;

import imlui;
import imlui.embedded.git_app;
import git.git_program;
import git.viewer;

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

} // namespace

int main(int argc, char** argv) {
    imlui::EngineConfig config = imlui::defaultConfig(argc, argv, imlui::embedded::git_app::packages());
    auto source = std::make_shared<git::GitProgram>(folder(config.scriptArguments));
    imlui::Engine engine{std::move(config)};
    git::Viewer::install(engine, source);
    const int exitCode = engine.run();

    // The terminal is the shell's again.
    const std::string lost = source->finish([] { std::cerr << "Waiting for git to finish...\n"; });
    if (!lost.empty()) std::println(std::cerr, "{}", lost); // on Windows `<<` would garble all but ASCII
    return exitCode;
}
