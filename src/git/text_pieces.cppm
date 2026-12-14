// Takes a text apart from its front.
export module git.text_pieces;

import std;

export namespace git {

/// Drops `prefix` from the front of `text`; false when it doesn't start so.
bool takePrefix(std::string_view& text, std::string_view prefix);
[[nodiscard]] std::string firstLine(std::string_view text);

/// Takes pieces off the front of a text.
class TextReader {
public:
    explicit TextReader(std::string_view text) : m_rest{text} {}
    /// Up to the next `end`, which is dropped; the rest without one.
    std::string_view until(char end = '\0');
    /// Drops any of `characters`.
    void skip(std::string_view characters);
    [[nodiscard]] std::string_view rest() const { return m_rest; }
    [[nodiscard]] bool done() const { return m_rest.empty(); }
    /// Whether `count` more pieces that end with a zero are there.
    [[nodiscard]] bool has(std::size_t count) const;

private:
    std::string_view m_rest;
};

} // namespace git

module :private;

namespace git {

bool takePrefix(std::string_view& text, std::string_view prefix) {
    if (!text.starts_with(prefix)) return false;
    text.remove_prefix(prefix.size());
    return true;
}

std::string firstLine(std::string_view text) { return std::string{text.substr(0, text.find('\n'))}; }

std::string_view TextReader::until(char end) {
    const std::size_t at = m_rest.find(end);
    const std::string_view out = m_rest.substr(0, at);
    m_rest.remove_prefix(at == std::string_view::npos ? m_rest.size() : at + 1);
    return out;
}

void TextReader::skip(std::string_view characters) {
    m_rest.remove_prefix(std::min(m_rest.find_first_not_of(characters), m_rest.size()));
}

bool TextReader::has(std::size_t count) const {
    std::size_t at = 0;
    for (; count > 0 && (at = m_rest.find('\0', at)) != std::string_view::npos; ++at)
        --count;
    return count == 0;
}

} // namespace git
