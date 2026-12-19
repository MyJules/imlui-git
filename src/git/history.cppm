// What was committed: the list of commits, one of them, and the branches and tags.
export module git.history;

import std;

import git.commit_search;
import git.disk;
import git.file_diffs;
import git.messages;
import git.parse;
import git.path_text;
import git.queries;
import git.runner;
import git.text_pieces;
import git.types;
import wrap.process;

export namespace git {

[[nodiscard]] std::vector<Commit> listCommits(Git& git, const LogQuery& query, const std::stop_token& stop);
[[nodiscard]] CommitDetails commitDetails(Git& git, const std::string& id, const std::stop_token& stop);
/// Branches, remote branches and tags.
[[nodiscard]] std::vector<Ref> listRefs(Git& git, const std::stop_token& stop);
/// The one an amend would replace; throws when that isn't to be done now.
[[nodiscard]] LastCommit lastCommit(Git& git, const std::stop_token& stop);

} // namespace git

module :private;

namespace git {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t shortestObjectId = 40; ///< SHA-1's

std::string lower(std::string_view text) {
    std::string out{text};
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

/// Whether git keeps a ref of this name outside refs/ in each work tree's own folder, as HEAD and ORIG_HEAD: it is
/// written in capitals, "_" and "-".
bool isWorkTreeRef(std::string_view name) {
    return std::ranges::all_of(name, [](char c) { return (c >= 'A' && c <= 'Z') || c == '_' || c == '-'; });
}

/// Whether there is a ref `name` outside refs/, as FETCH_HEAD: a file of git's with an object's id or "ref:" first.
/// It is looked for where git looks: in the work tree's own folder `own`, or in the one all of them share.
bool isRootRef(const fs::path& own, const fs::path& common, std::string_view name) {
    if (name.empty() || name.contains('/')) return false;
    std::string first;
    std::ifstream{(isWorkTreeRef(name) ? own : common) / pathOf(name), std::ios::binary} >> first;
    const auto isHex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); };
    return first == "ref:" || (first.size() >= shortestObjectId && std::ranges::all_of(first, isHex));
}

/// For the labels of commits: the same names refs() has.
Arguments labelOptions(Git& git, const std::stop_token& stop) {
    // An older one never names HEAD when it is told what to name. parseLabels() leaves out what is too much.
    if (!git.isAtLeast(2, 35, stop)) return {"--decorate=full"};
    return {"--decorate=full", "--decorate-refs=HEAD", "--decorate-refs=refs/heads/", "--decorate-refs=refs/remotes/",
            "--decorate-refs=refs/tags/"};
}

} // namespace

std::vector<Commit> listCommits(Git& git, const LogQuery& query, const std::stop_token& stop) {
    const int skip = std::max(0, query.skip), count = std::max(0, query.count);
    if (count == 0 || (query.stashes && !exists(git, "refs/stash", stop))) return {};
    const bool searches = !query.search.empty();
    Arguments arguments{"log", "-z", "--no-color", std::format("--format={}", searches ? searchFormat : commitFormat)};
    append(arguments, labelOptions(git, stop));
    if (!searches) {
        arguments.push_back(std::format("--skip={}", skip));
        arguments.push_back(std::format("--max-count={}", count));
    }
    // git keeps them as one ref's earlier values.
    if (query.stashes) arguments.emplace_back("--walk-reflogs");
    append(arguments, Arguments{"--end-of-options",
                                query.stashes       ? "refs/stash"
                                : query.ref.empty() ? "HEAD"
                                                    : query.ref,
                                "--"});
    if (!query.path.empty()) arguments.push_back(gitPath(query.path));

    CommitSearch search{query.search, skip, count};
    std::function<bool(std::string_view)> read;
    if (searches) read = [&](std::string_view more) { return search.read(more); };
    const wrap::Output output = git.read(std::move(arguments), stop, std::move(read));
    if (output.exitCode != 0 && !output.enough) {
        // HEAD may be a branch without commits yet.
        if (query.ref.empty() && git.read({"rev-parse", "--verify", "--quiet", "HEAD"}, stop).exitCode != 0) return {};
        throw std::runtime_error{errorText(output.err)};
    }
    return searches ? std::move(search.found()) : parseLog(output.out);
}

CommitDetails commitDetails(Git& git, const std::string& id, const std::stop_token& stop) {
    // `counted`: with the lines each file has added and deleted, and renames, which take the files' texts.
    const auto show = [&](Arguments arguments, const std::string& revision, bool counted) {
        if (counted) arguments.emplace_back("--numstat");
        // Not those of a patch: `--unified` alone has git make one, of every file, which is thrown away.
        for (const std::string_view option : diffOptions)
            if (!option.starts_with("--unified") && !option.starts_with("--inter-hunk-context"))
                arguments.emplace_back(option);
        if (!counted) arguments.emplace_back("--no-renames");
        append(arguments, Arguments{"--end-of-options", revision, "--"});
        return git.read(std::move(arguments), stop);
    };
    Arguments arguments{"show", "-z", "-m", "--first-parent", "--raw", std::format("--format={}", detailsFormat)};
    append(arguments, labelOptions(git, stop));
    wrap::Output output = show(arguments, commitRevision(id), true);
    // A partial clone lacks them, and isn't to fetch them (runner.cppm): the files are listed without.
    const bool counted = output.exitCode == 0 || !output.err.contains("promisor remote");
    if (!counted) output = show(arguments, commitRevision(id), false);
    if (output.exitCode != 0) throw std::runtime_error{errorText(output.err)};
    CommitDetails details = parseCommit(output.out);
    if (!counted) details.note = "Without line counts and renames: this clone hasn't fetched the files' texts.";
    if (const std::string untracked = untrackedOf(git, id, details.commit.parents.size(), stop); !untracked.empty()) {
        output = show({"show", "-z", "--raw", "--format="}, untracked, counted);
        if (output.exitCode != 0) throw std::runtime_error{errorText(output.err)};
        append(details.files, parseFiles(output.out));
    }
    for (CommitFile& file : details.files) {
        file.path = shownPath(file.path);
        file.oldPath = shownPath(file.oldPath);
    }
    return details;
}

std::vector<Ref> listRefs(Git& git, const std::stop_token& stop) {
    const std::string text = git.readText(
        {"for-each-ref", std::format("--format={}", refFormat), "refs/heads", "refs/remotes", "refs/tags"}, stop);
    // The short names are found here, from the names of all refs. Those outside refs/ are files of git's, but not in
    // a reftable repository: a newer git lists them too.
    Arguments every{"for-each-ref", "--format=%(refname)"};
    if (git.isAtLeast(2, 46, stop)) every.emplace_back("--include-root-refs");
    Names all, lowered;
    for (const auto line : git.readText(std::move(every), stop) | std::views::split('\n')) {
        all.emplace(std::string_view{line});
        lowered.insert(lower(std::string_view{line}));
    }
    const fs::path own = git.repository(stop).own, common = commonFolder(own);
    // With core.ignorecase git finds a ref's file by a name in other letters too. Not one in packed-refs, but the
    // longer name that it then has here works as well. Asked for only when there is such a name.
    std::optional<bool> anyCase;
    const auto exists = [&](std::string_view name) {
        if (all.contains(name) || isRootRef(own, common, name)) return true;
        if (!lowered.contains(lower(name))) return false;
        if (!anyCase) {
            const std::string ignores = setting(git, "core.ignorecase", stop);
            anyCase = !ignores.empty() && !isOff(ignores);
        }
        return *anyCase;
    };
    return parseRefs(text, [&](std::string_view full) { return shortRefName(full, exists); });
}

LastCommit lastCommit(Git& git, const std::stop_token& stop) {
    LastCommit last;
    last.id = commitToAmend(git, stop);
    const auto fields = parseNames(
        git.readText({"log", "-1", "-z", "--no-color", "--no-decorate", "--format=tformat:%h%x00%B", last.id}, stop));
    if (!fields.empty()) last.shortId = fields[0];
    if (fields.size() > 1) last.message = cleanText(fields[1]);

    // One walk for all the branches; most often that is all.
    if (!git.readText({"rev-list", "--max-count=1", last.id, "--not", "--remotes"}, stop).empty()) return last;
    const auto shortName = [&](std::string_view ref) { return cleanText(ref.substr(remoteRefs.size())); };
    const std::string upstream{
        firstLine(git.read({"rev-parse", "--verify", "--quiet", "--symbolic-full-name", "@{upstream}"}, stop).out)};
    if (upstream.starts_with(remoteRefs) &&
        git.read({"merge-base", "--is-ancestor", last.id, upstream}, stop).exitCode == 0) {
        last.pushed = shortName(upstream);
        return last;
    }
    // "remotes/origin/main~2". It is fast, but goes by the commits' times, which may be wrong.
    std::string name = git.readText(
        {"name-rev", "--name-only", "--refs=refs/remotes/*", "--exclude=refs/remotes/*/HEAD", last.id}, stop);
    name = "refs/" + name.substr(0, name.find_first_of("~^\n"));
    if (!name.starts_with(remoteRefs))
        name = firstLine(git.readText(
            {"for-each-ref", "--count=1", "--format=%(refname)", "--contains=" + last.id, std::string{remoteRefs}},
            stop));
    if (name.starts_with(remoteRefs)) last.pushed = shortName(name);
    return last;
}

} // namespace git
