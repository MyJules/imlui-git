// Files that are needed only for a moment.
export module git.scratch;

import std;

export namespace git {

/// A folder for them among git's own. It goes with them in the end.
class Scratch {
public:
    explicit Scratch(const std::filesystem::path& own)
        : m_folder{own / std::format("imlui_git-{:08x}", std::random_device{}())} {
        std::filesystem::create_directory(m_folder);
    }
    ~Scratch() {
        std::error_code ec;
        std::filesystem::remove_all(m_folder, ec);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;

    [[nodiscard]] std::filesystem::path file(const char* name) const { return m_folder / name; }

private:
    std::filesystem::path m_folder;
};

} // namespace git
