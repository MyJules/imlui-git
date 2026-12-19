// Making commits, and replacing the last one.
export module git.committing;

import std;

import git.messages;
import git.queries;
import git.runner;
import git.text_pieces;
import wrap.process;

export namespace git {

/// What is staged, or the merge that waits for it. Returns the commit's short id.
std::string makeCommit(Git& git, const std::string& message);
/// Replaces the last commit, which has to be `id` still, by one with this message and with what is staged too; "" keeps
/// its message as it is. Returns the new one's short id.
std::string amend(Git& git, const std::string& id, const std::string& message);
/// The message git has ready, as for a merge; "" without one.
[[nodiscard]] std::string preparedMessage(Git& git, const std::stop_token& stop);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

/// `amended`: the commit to replace.
std::string writeCommit(Git& git, const std::string& message, const std::optional<std::string>& amended) {
    if (amended && commitToAmend(git) != *amended)
        throw std::runtime_error{"The last commit is another one by now: look at it again"};
    requireNoConflicts(git);
    // The message is UTF-8, whatever the user's config says of those typed elsewhere. One that is kept is git's own,
    // with its line ends.
    const bool keeps = amended && message.empty();
    Arguments arguments{"-c", "i18n.commitEncoding=UTF-8", "commit", "--quiet"};
    append(arguments,
           keeps ? Arguments{"--no-edit", "--cleanup=verbatim"} : Arguments{"--file=-", "--cleanup=whitespace"});
    if (amended) {
        arguments.emplace_back("--amend");
        // git wouldn't change just the message of a commit that is empty already.
        if (nothingStaged(git)) arguments.emplace_back("--allow-empty");
    }
    git.changeOrThrow(std::move(arguments), message);
    return firstLine(git.readText({"rev-parse", "--short", "HEAD"}));
}

} // namespace

std::string makeCommit(Git& git, const std::string& message) { return writeCommit(git, message, {}); }

std::string amend(Git& git, const std::string& id, const std::string& message) { return writeCommit(git, message, id); }

std::string preparedMessage(Git& git, const std::stop_token& stop) {
    const fs::path own = git.repository(stop).own;
    for (const std::string_view name : {"MERGE_MSG", "SQUASH_MSG"}) {
        std::ifstream file{own / name, std::ios::binary};
        if (!file) continue;
        const std::string message{std::istreambuf_iterator{file}, {}};
        // Without the lines that only explain.
        return cleanText(git.change({"stripspace", "--strip-comments"}, message, wrap::Errors::Apart).out);
    }
    return {};
}

} // namespace git
