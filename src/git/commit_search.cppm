// Finds commits by a text in their message or author, in any case. git's own --grep and --author, given together, want
// both.
export module git.commit_search;

import std;

import git.messages;
import git.parse;
import git.types;
import imlui.platform.utf8;

export namespace git {

/// Reads what `git log -z` prints with searchFormat.
class CommitSearch {
public:
    CommitSearch(std::string_view search, int skip, int count);
    /// More of the output; false: there are enough.
    bool read(std::string_view bytes);
    [[nodiscard]] std::vector<Commit>& found() { return m_found; }

private:
    bool holds(std::string_view text);

    std::string m_search;
    int m_skip;
    std::size_t m_count;
    std::string m_buffer;
    std::size_t m_scanned = 0; ///< of m_buffer
    std::size_t m_zeros = 0;   ///< in what was scanned
    std::string m_folded;
    std::vector<Commit> m_found;
};

} // namespace git

module :private;

namespace git {

CommitSearch::CommitSearch(std::string_view search, int skip, int count)
    : m_skip{skip}, m_count{static_cast<std::size_t>(std::max(0, count))} {
    imlui::platform::foldCase(search, m_search);
}

bool CommitSearch::holds(std::string_view text) {
    imlui::platform::foldCase(text, m_folded);
    return m_folded.contains(m_search);
}

bool CommitSearch::read(std::string_view bytes) {
    m_buffer += bytes;
    const std::string_view buffer = m_buffer;
    std::size_t start = 0; // of the commit being read
    while (m_scanned < buffer.size() && m_found.size() < m_count) {
        const std::size_t zero = buffer.find('\0', m_scanned);
        m_scanned = std::min(zero, buffer.size() - 1) + 1;
        if (zero == std::string_view::npos || ++m_zeros <= commitFields) continue;
        m_zeros = 0;
        const std::string_view record = buffer.substr(start, zero - start);
        start = m_scanned;
        Commit commit = std::move(parseLog(record).front()); // the message follows
        if (!holds(cleanText(record.substr(record.rfind('\0') + 1))) &&
            !holds(std::format("{} <{}>", commit.author, commit.email)))
            continue;
        if (m_skip > 0)
            --m_skip;
        else
            m_found.push_back(std::move(commit));
    }
    m_buffer.erase(0, start);
    m_scanned -= start;
    return m_found.size() < m_count;
}

} // namespace git
