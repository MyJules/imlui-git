// Files that are needed only for a moment.
export module git.scratch;

import std;

export namespace git {

/// A folder for them among git's own. It goes with them in the end.
class Scratch {
public:
    explicit Scratch(const std::filesystem::path& own)
        : m_folder{own / std::format("{}{:08x}", prefix, std::random_device{}())} {
        removeLeftOnes(own);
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
    static constexpr std::string_view prefix = "imlui_git-";

    /// Those of an app that was killed: they have copies of files' texts. One that is in use is only moments old.
    static void removeLeftOnes(const std::filesystem::path& own) {
        namespace fs = std::filesystem;
        constexpr std::chrono::hours old{1};
        std::error_code ec;
        std::vector<fs::path> left;
        for (auto entry = fs::directory_iterator{own, ec}; !ec && entry != fs::directory_iterator{};
             entry.increment(ec)) {
            if (!entry->path().filename().string().starts_with(prefix)) continue;
            const auto written = entry->last_write_time(ec);
            if (!ec && fs::file_time_type::clock::now() - written > old) left.push_back(entry->path());
        }
        for (const fs::path& folder : left)
            fs::remove_all(folder, ec);
    }

    std::filesystem::path m_folder;
};

} // namespace git
