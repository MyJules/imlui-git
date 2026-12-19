// What git and the programs it runs say, as texts for the user.
export module git.messages;

import std;

import git.text_pieces;
import imlui.platform.utf8;

export namespace git {

/// The line of git's error output that says what went wrong, for the user.
[[nodiscard]] std::string errorText(std::string_view text);

/// What a command that changes something, or a hook it ran, says went wrong, for the user: all its lines but git's
/// advice and progress. `command`: what to run in a terminal if it had something to ask.
[[nodiscard]] std::string failureText(std::string_view text, std::string_view command);

/// How far git is, from a line of its progress: "Receiving objects: 42%"; "" if it is another line.
[[nodiscard]] std::string progressText(std::string_view line);

/// `text` without the user, the password and the query of the addresses in it.
[[nodiscard]] std::string withoutCredentials(std::string_view text);

/// Valid UTF-8, with \n as its line ends.
[[nodiscard]] std::string cleanText(std::string_view text);

/// cleanText() for a terminal: no control characters but line ends and tabs, which could have it do what a file's name
/// or git's words ask (move the cursor, set the title, write to the clipboard). Each other one is a question mark.
[[nodiscard]] std::string terminalText(std::string_view text);

/// `text` and below it the paths, a line each; of very many only the first ones.
[[nodiscard]] std::string listed(std::string text, const std::vector<std::string>& paths);

} // namespace git

module :private;

namespace git {

std::string cleanText(std::string_view text) {
    std::string out = imlui::platform::repairUtf8(text);
    if (!out.contains("\r\n")) return out;
    std::string lines;
    for (std::size_t i = 0; i < out.size(); ++i)
        if (out[i] != '\r' || i + 1 == out.size() || out[i + 1] != '\n') lines += out[i];
    return lines;
}

std::string terminalText(std::string_view text) {
    const std::string clean = cleanText(text);
    constexpr unsigned char space = 0x20, del = 0x7F, c1Lead = 0xC2, c1First = 0x80, c1Last = 0x9F;
    std::string out;
    for (std::size_t i = 0; i < clean.size(); ++i) {
        const auto c = static_cast<unsigned char>(clean[i]);
        const auto next = i + 1 < clean.size() ? static_cast<unsigned char>(clean[i + 1]) : 0;
        if (c == c1Lead && next >= c1First && next <= c1Last) { // U+0080 to U+009F, two bytes in UTF-8
            out += '?';
            ++i;
        } else {
            out += (c < space && c != '\n' && c != '\t') || c == del ? '?' : clean[i];
        }
    }
    return out;
}

std::string errorText(std::string_view text) {
    std::string_view found;
    for (TextReader reader{text}; !reader.done();) {
        std::string_view line = reader.until('\n');
        if (takePrefix(line, "fatal: ") || takePrefix(line, "error: ")) {
            found = line;
            break;
        }
        if (found.empty() && !line.starts_with("warning: ") && !line.starts_with("hint: ")) found = line;
    }
    found = found.substr(0, found.find_last_not_of("\r ") + 1);
    return found.empty() ? "git failed" : "git: " + withoutCredentials(cleanText(found));
}

std::string withoutCredentials(std::string_view text) {
    std::string out;
    while (!text.empty()) {
        const std::size_t scheme = text.find("://");
        if (scheme == std::string_view::npos) break;
        out += text.substr(0, scheme + 3);
        text.remove_prefix(scheme + 3);
        const std::string_view address = text.substr(0, text.find_first_of(" \t\r\n'\"<>"));
        const std::size_t query = address.find('?');
        const std::string_view host = address.substr(0, address.find_first_of("/?"));
        const std::size_t user = host.rfind('@');
        const std::size_t from = user == std::string_view::npos ? 0 : user + 1;
        out += address.substr(from, query == std::string_view::npos ? query : query - from);
        text.remove_prefix(address.size());
    }
    out += text;
    return out;
}

std::string progressText(std::string_view line) {
    takePrefix(line, "remote: ");
    const std::size_t percent = line.find('%'), colon = line.find(": ");
    if (percent == std::string_view::npos || colon > percent) return {};
    const std::string_view number = line.substr(0, percent).substr(colon + 1);
    const std::size_t digits = number.find_first_not_of(' ');
    if (digits == std::string_view::npos || number.find_first_not_of("0123456789", digits) != std::string_view::npos)
        return {};
    return std::format("{}: {}%", cleanText(line.substr(0, colon)), number.substr(digits));
}

std::string failureText(std::string_view text, std::string_view command) {
    constexpr std::string_view prompts[] = {"Host key verification failed", "Permission denied (",
                                            "could not read Username",      "could not read Password",
                                            "Authentication failed",        "terminal prompts disabled",
                                            "failed to sign the data"};
    constexpr std::string_view notReasons[] = {"hint:",
                                               "To ",
                                               "Enumerating objects: ",
                                               "Delta compression using ",
                                               "Total ",
                                               "error: failed to push some refs to "};
    const bool asked = std::ranges::any_of(prompts, [&](std::string_view p) { return text.contains(p); });
    std::string out;
    for (TextReader reader{text}; !reader.done();) {
        std::string_view line = reader.until('\n');
        line = line.substr(0, line.find_last_not_of("\r \t") + 1);
        line.remove_prefix(line.rfind('\r') + 1); // what the terminal would show of it
        // Without colors: a hook may think it has a terminal, and the user's config may color git's own lines.
        std::string plain;
        while (!line.empty()) {
            const std::size_t escape = line.find("\x1b[");
            plain += line.substr(0, escape);
            if (escape == std::string_view::npos) break;
            const std::size_t end = line.find_first_not_of("0123456789;?", escape + 2);
            line.remove_prefix(end == std::string_view::npos ? line.size() : end + 1);
        }
        line = plain;
        const bool lineEnds = line.starts_with("warning: ") && line.contains("LF will be replaced by ");
        std::string_view news = line;
        takePrefix(news, "remote: ");
        const auto isNews = [&](std::string_view start) { return news.starts_with(start); };
        if (lineEnds || !progressText(line).empty() || std::ranges::any_of(notReasons, isNews) ||
            line.contains("unable to read askpass response"))
            continue;
        if (!takePrefix(line, "fatal: ")) takePrefix(line, "error: ");
        (out += line) += '\n';
    }
    const std::size_t first = out.find_first_not_of('\n');
    out = first == std::string::npos ? "git failed, and doesn't say why"
                                     : out.substr(first, out.find_last_not_of('\n') + 1 - first);
    if (asked) out += std::format("\n\nRun `{}` once in a terminal: there it can ask.", command);
    for (std::size_t tab = 0; (tab = out.find('\t', tab)) != std::string::npos;)
        out.replace(tab, 1, "  ");
    return withoutCredentials(cleanText(out));
}

std::string listed(std::string text, const std::vector<std::string>& paths) {
    constexpr std::size_t most = 20;
    for (const std::string& path : paths | std::views::take(most))
        text += "\n  " + cleanText(path);
    if (paths.size() > most) text += std::format("\n  and {} more", paths.size() - most);
    return text;
}

} // namespace git
