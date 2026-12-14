// A made-up file's changes, of which some are staged: both its diffs come from them, as they do from a real file.
export module made_up_diff;

import std;

import git.types;

export namespace made_up {

class ChangedText {
public:
    /// The lines of `diff`, all of them staged or none.
    void add(const git::Diff& diff, bool staged);
    /// Those of a text like a patch's: "@@ 10 title", " context", "-deleted", "+added", "\note".
    void add(std::string_view patch, bool staged);

    /// What is staged, or what isn't.
    git::Diff diff(bool staged) const;
    /// Moves lines to the other diff, by their places from 1 in `diff(staged)`.
    void move(const std::vector<int>& places, bool staged);
    void moveAll(bool staged);
    bool has(bool staged) const;

private:
    struct Line {
        git::LineKind kind = git::LineKind::Context;
        std::string text;
        int at = 1; ///< of a hunk: its line in the last commit
        bool staged = false;
    };
    /// Also the place in `m_lines` of each line of the diff.
    std::pair<git::Diff, std::vector<std::size_t>> lines(bool staged) const;

    std::vector<Line> m_lines;
};

} // namespace made_up

module :private;

namespace made_up {

using enum git::LineKind;

void ChangedText::add(const git::Diff& diff, bool staged) {
    for (const git::DiffLine& line : diff.lines)
        m_lines.push_back({line.kind, line.text, line.oldLine.value_or(1), staged});
}

void ChangedText::add(std::string_view patch, bool staged) {
    for (const auto part : patch | std::views::split('\n')) {
        const std::string_view line{part};
        if (line.empty()) continue;
        if (line.starts_with("@@ ")) {
            Line hunk{Hunk, "", 1, staged};
            const char* end = std::from_chars(line.data() + 3, line.data() + line.size(), hunk.at).ptr;
            const std::string_view title{end, line.data() + line.size()};
            hunk.text = title.substr(std::min<std::size_t>(1, title.size()));
            m_lines.push_back(std::move(hunk));
            continue;
        }
        const char sign = line.front();
        m_lines.push_back({sign == '+'    ? Added
                           : sign == '-'  ? Deleted
                           : sign == '\\' ? Note
                                          : Context,
                           std::string{line.substr(1)}, 1, staged});
    }
}

std::pair<git::Diff, std::vector<std::size_t>> ChangedText::lines(bool staged) const {
    git::Diff diff;
    std::vector<std::size_t> places;
    int oldShift = 0, newShift = 0; // against the last commit
    for (std::size_t i = 0; i < m_lines.size();) {
        const Line& hunk = m_lines[i];
        const std::size_t first = diff.lines.size();
        int committed = hunk.at, old = hunk.at + oldShift, now = hunk.at + newShift;
        bool changes = false, shown = true;
        diff.lines.push_back({Hunk, old, now, hunk.text});
        places.push_back(i);
        for (++i; i < m_lines.size() && m_lines[i].kind != Hunk; ++i) {
            const Line& line = m_lines[i];
            if (line.kind == Note) {
                if (!shown) continue;
                diff.lines.push_back({Note, {}, {}, line.text});
                places.push_back(i);
                continue;
            }
            const bool inCommit = line.kind != Added, onDisk = line.kind != Deleted;
            const bool inIndex = line.staged ? onDisk : inCommit;
            const bool inOld = staged ? inCommit : inIndex, inNew = staged ? inIndex : onDisk;
            committed += inCommit;
            shown = inOld || inNew;
            if (!shown) continue;
            changes = changes || inOld != inNew;
            diff.lines.push_back({inOld && inNew ? Context
                                  : inOld        ? Deleted
                                                 : Added,
                                  inOld ? std::optional{old++} : std::nullopt,
                                  inNew ? std::optional{now++} : std::nullopt, line.text});
            places.push_back(i);
        }
        oldShift = old - committed;
        newShift = now - committed;
        if (changes) continue;
        diff.lines.resize(first);
        places.resize(first);
    }
    std::string all;
    for (const git::DiffLine& line : diff.lines)
        all += std::format("{} {} {} {}\n", static_cast<int>(line.kind), line.oldLine.value_or(0),
                           line.newLine.value_or(0), line.text);
    diff.stamp = std::format("{:x}", std::hash<std::string>{}(all));
    return {std::move(diff), std::move(places)};
}

git::Diff ChangedText::diff(bool staged) const { return lines(staged).first; }

void ChangedText::move(const std::vector<int>& places, bool staged) {
    const auto [diff, at] = lines(staged);
    for (const int place : places) {
        const git::LineKind kind = diff.lines.at(static_cast<std::size_t>(place - 1)).kind;
        if (kind != Added && kind != Deleted) throw std::runtime_error{std::format("line {} isn't changed", place)};
        m_lines[at[static_cast<std::size_t>(place - 1)]].staged = !staged;
    }
}

void ChangedText::moveAll(bool staged) {
    for (Line& line : m_lines)
        line.staged = !staged;
}

bool ChangedText::has(bool staged) const { return !diff(staged).lines.empty(); }

} // namespace made_up
