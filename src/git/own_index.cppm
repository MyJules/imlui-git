// An index apart from the repository's, to put a tree together without touching what is staged.
export module git.own_index;

import std;

import git.changed;
import git.disk;
import git.path_text;
import git.runner;
import git.scratch;
import git.status_entries;
import git.text_pieces;
import wrap.process;

export namespace git {

class OwnIndex {
public:
    /// With the files of the commit or tree `tree`; "": empty.
    OwnIndex(Git& git, const std::string& tree);

    /// Puts the version of each file in it that `version` gives.
    void put(const std::vector<Changed>& files, Version Changed::* version);
    /// Puts the files in it as they are on the disk. One that isn't there goes.
    void addFromDisk(const std::vector<std::string>& paths);
    /// Returns the new tree's id.
    std::string writeTree();

private:
    Git& m_git;
    Scratch m_scratch;
    wrap::Environment m_environment;
};

} // namespace git

module :private;

namespace git {

OwnIndex::OwnIndex(Git& git, const std::string& tree)
    : m_git{git}, m_scratch{git.repository().own}, m_environment{{"GIT_INDEX_FILE", textOf(m_scratch.file("index"))}} {
    m_git.changeText({"read-tree", tree.empty() ? "--empty" : tree}, {}, m_environment);
}

void OwnIndex::put(const std::vector<Changed>& files, Version Changed::* version) {
    if (!files.empty())
        m_git.changeText({"update-index", "-z", "--index-info"}, indexLines(files, version), m_environment);
}

void OwnIndex::addFromDisk(const std::vector<std::string>& paths) {
    m_git.changeText({"update-index", "--add", "--remove", "-z", "--stdin"}, pathspecs(paths), m_environment);
}

std::string OwnIndex::writeTree() {
    return firstLine(m_git.changeText({"write-tree", "--missing-ok"}, {}, m_environment));
}

} // namespace git
