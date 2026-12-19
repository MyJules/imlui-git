# imlui git, in a terminal

![The changes not committed yet: the staged and the other files, and the diff of one with the block of lines that Space stages](docs/changes.png)

A git repository in a terminal: its commits, their files and diffs, the branches and tags, and the changes not
committed yet. It stages files or parts of them, reverts, commits, amends and stashes, fetches, pulls and pushes, and
switches, makes, merges, rebases and deletes branches. What loses work asks first: reverting files, deleting a stash or a
branch, replacing commits on a remote, and aborting a merge or a rebase or leaving out one of its commits. An
[imlui](https://github.com/MyJules/imlui) app made for the terminal alone, so the program has no window, SDL or GPU code
(`BACKENDS tui`).

```sh
imlui_git             # the repository around the current folder
imlui_git ~/code/app  # the one around this folder
imlui_git ~/code      # a folder that is no repository but holds some: all of them
imlui_git --version   # and --help, or -h: these three
imlui_git -- -odd     # a folder whose name starts with -
```

A path that is a file, or where there is nothing, is said in the terminal, and the app doesn't begin; so is an option
it doesn't know, or a second path, with the usage (exit code 2).

![The commits, with the branches and tags they are on, and what is in the selected one](docs/commits.png)

## A folder of repositories

A project that is made of several repositories side by side: start the app in their folder. It lists the repositories
that are right in it, each with its branch, how far that is from its upstream ("new" for a branch that isn't on the
remote yet, "gone" for one whose upstream was deleted there), how many files are changed and stashes kept, and what
waits to be finished in it (a merge, a rebase); on a narrow terminal a long name gives way to the branch. On a wide
terminal the changed files of the current one are beside the list, or what git said of one that can't be read. What is
changed in one of them elsewhere shows by itself, a remote that was added too: the app looks every three seconds, and
less often when a look takes long, as with many repositories.

| Key | Does |
|---|---|
| Enter | Open the repository: its Changes when it has some, else its Commits. All the keys below work in it |
| F2, F3, F4 | Open it in Commits, Changes or Branches |
| F1, or Esc where it has nothing else to do | In a repository: back to the list. Not while a change is being made |
| f | Fetch in every one, a few at a time. Each line says how far it is, and then what came of it |
| p | Pull every one whose branch only has to move forward. One whose branch and upstream both have commits is left as it is, and so is one whose changes the pull would overwrite, or whose config asks for a merge commit (`pull.ff`, `merge.ff`): its line says so, and p in the repository asks how to join them |
| P (Shift+p) | Push every one that has new commits, and publish the branches that aren't on a remote yet. It says first what goes where in each. It never replaces commits on a remote, makes a branch again that was deleted there, or publishes a branch without commits of its own, or one the remote has under its name already: such a repository is named with the reason, also when nothing else is to be pushed, and left for a push of its own |
| Esc | Stop the fetch, the pull or the push. Until git has ended the last line says "Stopping..." |
| h | Hide the repositories with nothing to do: clean, the same as their upstream, nothing under way, nothing that failed. Again shows them. The selected line stays on its repository while others come and go, or goes to the next one when its own is hidden |
| ] and [ | In a repository: the next one of the list, or the one before, in the same view; hidden ones too, as the header counts them ("2/10") |
| F5 | Read them all again |
| ? or F1 | Help |
| Ctrl+Q, Ctrl+C | Quit |

A fetch, a pull or a push of all goes on while a repository is open, and one of them at a time. Each line says what came
of it ("2 new on origin/main", "up to date", "went apart", "upstream gone"), and at the end the app counts them:
"Pulled: 2 moved forward, 5 up to date, 1 went apart". One without a remote, or a branch to pull into, isn't counted.
What git said of one that failed is beside the list on a wide terminal. A repository and its linked worktrees share
their branches, so they are never fetched, pulled or pushed at the same time; each of them says what is new since
before the first of them was fetched. F5 meanwhile reads them all once it is through.

## Keys

| Key | Does |
|---|---|
| F2, F3, F4 | Commits, Changes, Branches |
| Up, Down (k, j), Page Up, Page Down, Home, End | Move |
| Enter | Go deeper: commit, files, diff; a branch's commits |
| Esc | One step back; end the search; back to HEAD; stop a fetch or a push |
| Tab, Shift+Tab | Next or previous part |
| Left, Right (h, l) | Scroll a diff sideways |
| / | Search the commits |
| Space | In Changes: stage the file, or unstage it; a file in conflict is marked as resolved. One that still has conflict markers asks first: they may be its own text |
| Space in the diff | In Changes: stage or unstage a part of the file, the lines with a bar at their left: the block of changed lines at the cursor, on another line the whole hunk, or the marked lines |
| v | In the diff of Changes: mark lines from the cursor to where it moves, for Space; v again or Esc ends it. One line: v, Space |
| a | In Changes: stage everything but the conflicts; when nothing is left, unstage everything. In the diff: only its file. A file that can't be read, as while another program has it, is named, and the others are staged. Untracked folders that are repositories of their own aren't staged, and are named too |
| r | In Changes: revert the file. One that isn't staged goes back to how it is staged, a staged one to the last commit; an untracked one is deleted. It asks first |
| R (Shift+r) | In Changes: revert all that isn't staged, untracked files included; when nothing is left, all that is staged. It asks first |
| c | In Changes: write the commit's message. Enter in the summary commits, Esc keeps the text for later, also for the next time the app runs: what is written for a merge apart, which comes back in the same merge |
| A (Shift+a) | In Changes: amend the last commit: change its message, put what is staged into it, or both. It says so when a remote has that commit already, as the amended one needs a force push then |
| x | In Changes, during a merge or a rebase: abort it. It asks first |
| c, X (Shift+x) | In Changes, during a rebase: continue it; where it stopped for conflicts, go on without the commit it is at, which asks first |
| z | In Changes: stash what isn't committed, with a message or without: everything, and untracked files too if that is ticked; only what is staged; or only the selected file |
| Z (Shift+z) | The stashes, in the place of the commits: Enter shows the files of one and their diffs, Esc goes back |
| Space, a, d | In the stashes: bring it back into the files; bring it back and keep it; delete it, which asks first |
| f | Fetch from all remotes |
| p | Pull: fetch and bring in what is new on the upstream. If both sides have commits, it asks: merge or rebase |
| P (Shift+p) | Push the branch to its upstream, or publish it. It says first what goes where. When the remote has commits that the branch lacks, as after an amend or a rebase, it asks whether to replace them: a force push |
| s | In Branches: switch to the branch; for a remote's one to a local one that tracks it, made if there is none. A local one of that name that follows something else isn't switched to: the app says what it follows |
| m | In Branches: merge the branch into the one you are on. It says first what comes in |
| b | In Branches: rebase the one you are on onto the branch. It says so when commits are pushed already, as the new ones need a force push then |
| d | In Branches: delete the branch here, or a remote's one on the remote, for everybody. It asks first, and says how many commits no other branch or tag has. The last line names the commit it was at, to make it again with `git branch name commit` |
| n | In Commits and Branches: make a branch at the selected one, and switch to it |
| ? or F1 | Help: all the keys, and the app's version. In a repository opened from a folder of repositories only ?: F1 goes back to their list |
| F5 | Reload now, keeping the place |
| F6 | Light or dark |
| Ctrl+Q, Ctrl+C | Quit. The changes you asked for are made first; again quits at once |

The cursor goes on to the next change after each part, and to the next file after the last one. When the diff is read
again, it stays on its line. Of a binary file, one in conflict or one whose changes can't be told apart by lines, Space
takes the whole file, and the last line says so.

With the mouse, a click selects, a second click opens and the wheel scrolls. A click on a key in the last line does what
the key does.

A branch whose upstream isn't there any more, as after it was merged and deleted on the remote, says "gone" where the
others say how far they are from theirs.

What is changed elsewhere, in an editor or another terminal, shows by itself after some two seconds, and everything
stays in its place. In a repository where looking takes git long it is looked for less often, and not at all while git
is at work or a question is open.

What was reverted can't be got back. Left alone are files in conflict, submodules, other repositories inside this one,
files git is told not to look at (`skip-worktree`, `assume-unchanged`) and what changed while the question was open; the
app says so. Ignored files are never deleted or overwritten.

A merge, a rebase and a stash that comes back never overwrite or delete a file that git doesn't know, an ignored one
included: git itself would. Nothing is done then, and the app names the files that are in the way. It may name one that
git would have left alone, as after a folder was renamed. What it can't know of is a file that a hook or another program
makes meanwhile.

When something else is checked out by the time a question about a merge or a rebase is answered, or the rebase has gone
on to another commit, nothing is done either.

A stash of one file has what is staged of it and what isn't, and both names of a renamed one; all else stays as it is,
staged or not. A stash of what is staged leaves what isn't in the files. Where the two can't be told apart, nothing is
stashed and the app says why: a file changed again in the same lines, a binary one, one that was staged as new and
changed since. Nor can a submodule be stashed alone, or a file that is staged as deleted but still there.

A stash comes back with what was staged of it staged again, but not where a file has something staged then. Changes you
have made in other lines of its files stay beside it. When one of its files would overwrite a change or an untracked
file, nothing happens and the app says which. When it comes back with conflicts it isn't deleted: do that with d once
they are resolved. In a merge nothing can be stashed, as git would forget the merge.

A pull's merge with conflicts waits in Changes: resolve the files in an editor, mark each with Space, then commit with
c. So does one of a branch. A rebase stops at each commit that has conflicts, and its title says at which: resolve them
the same way, then c goes on. One that was begun in a terminal can be continued and aborted here too. Where its list
of steps stops it (`edit`, `break`, an `exec` that failed) its title says "stopped after", c goes on, and there is no
commit to leave out. Where it is to reword a commit or join messages (`reword`, `squash`, `fixup -c`), which takes an
editor, also after conflicts in the commits it joins, it is continued in a terminal: the app says so and does nothing.
Where git resolves conflicts by itself, as you did the last time (`rerere.autoUpdate`), the merge or the rebase waits all the same,
for you to look at the files; so does a stash, which is kept then. A merge that git makes but can't commit, as with a
key it can't sign with here, waits as well, and the message says so.

What the app doesn't do itself is named when it was begun in a terminal: the title of Changes says "in a cherry-pick",
"in a revert", "in `git am`" or "in a bisect". A cherry-pick or a revert that stopped for conflicts is resolved and
committed here; `git cherry-pick --continue` in a terminal goes on with the rest. While `git am` applies patches nothing
is committed here, as it would have nothing to go on with: `git am --continue` does that. Until one of the three is
finished nothing is merged, rebased, pulled, stashed or amended.

When git can't finish a stash of everything, as while another program holds an untracked file open, the stash is made
all the same: the app says so, and what is still in Changes is in the stash too.

A branch that follows a local branch (`git switch --track -c next main`) is published without that being changed, and
pushed again like any other: after an amend or a rebase the push asks about what it replaces.

Quitting waits for the changes that were asked for, and stays when one of them ends in conflicts, as it does when one
fails: what is said then would be lost. Below 60 columns, or where their titles would leave the rest too little room,
the tabs are their keys alone. The folder's name and the branch give way to what follows them.

In a folder whose files were copied or touched, git reads every file again for each status, since the app keeps it from
writing its index while it only looks. When a status is slow the app has git take note of them once (`git update-index
--refresh`, with no filter of the repository run), at most every five minutes.

A force push replaces only what the question was about. It says how many commits on the remote are replaced, and whether
they are old versions of this branch's own or were never in it, so that somebody else may have made them; git's record
of where the branch was, the reflog, tells. When the remote has changed since it was last fetched, or the branch here
since the question, nothing is pushed. Publishing a branch never replaces anything: when the remote has a branch of
that name already, with commits that aren't here, nothing is pushed and that branch becomes the upstream, so that p
brings them in first. A branch is published to the remote git itself would push it to (`pushRemote`,
`remote.pushDefault`), which the question names. A branch pulled from one remote and pushed to another is pushed under
its own name, also when it isn't there yet, and its upstream stays; when that remote has commits that aren't here, it is
fetched (f), not pulled.

## Install on Windows

For 64-bit Windows 10 (1809 or newer) and 11, with [git](https://git-scm.com) 2.31 or newer.

1. Download `imlui-git-<version>-windows-x64-setup.exe` from this repository's Releases page and run it. It isn't signed,
   so Windows may show "Windows protected your PC": choose **More info**, then **Run anyway**.
2. Open a new terminal in a repository and type `imlui_git`, or right-click the repository's folder and choose **Open in
   imlui git** (on Windows 11 under **Show more options**).

It is installed for you alone and needs no administrator. A newer setup updates it. To remove it: Windows Settings >
Apps. That takes it out of `PATH` and the menu again, and asks whether your settings go too. The zip has the same program
for those who want no setup.

## Install on Linux

For any 64-bit x86 system, old or new: the program has the C library inside and needs none of the system's. Download
the package from this repository's Releases page. Git is installed with it when it isn't there.

```sh
sudo apt install ./imlui-git_<version>_amd64.deb       # Debian, Ubuntu; to remove it: sudo apt remove imlui-git
sudo dnf install ./imlui-git-<version>-1.x86_64.rpm    # Fedora; to remove it: sudo dnf remove imlui-git
```

On other distributions, or without root, unpack `imlui-git-<version>-linux-x64.tar.gz` anywhere and run
`imlui-git-<version>-linux-x64/bin/imlui_git` from the folder it makes, with `git` 2.31 or newer installed.

Then type `imlui_git` in a repository. Your settings stay when the app is removed, in `~/.local/share/imlui/imlui-git`.

## Clone, build and run

The app needs `git` 2.31 or newer in `PATH`, and says so when it finds an older one. Building it takes clang, CMake 4.5
or newer and Ninja, and on Windows the Windows SDK and MSVC's standard library too, on
Linux libc++ with its module source, as the LLVM release archives have it.

```sh
# after a plain clone: git submodule update --init
git clone --recursive https://github.com/MyJules/imlui-git.git
cd imlui-git
cmake --preset clang-debug    # on Linux: clang-linux-debug
cmake --build --preset clang-debug
build/clang-debug/bin/imlui_git
```

A debug build reads `src/resources/` from the source tree: save a script and the running app reloads. `clang-ship` makes
one standalone executable; the other presets are in `CMakePresets.json`.

The setup program and the zip are made on Windows, the first with [Inno Setup](https://jrsoftware.org/isinfo.php) 6
(`winget install JRSoftware.InnoSetup`). They go to `build/package/`, named by the version in `CMakeLists.txt`:

```sh
cmake --preset clang-ship
cmake --build --preset clang-ship
cpack --preset clang-ship
```

The Linux packages and the archive are made the same way on Linux with `clang-linux-ship`, the rpm when `rpmbuild` is
installed. That preset links the C library into the program (`IMLUI_GIT_STATIC`, which takes glibc's static library,
`libc6-dev` on Ubuntu), so it runs whatever glibc a system has, or none. Its notice goes with the program: the configure
fails without one (`/usr/share/doc/libc6/copyright`, or the file `IMLUI_GIT_GLIBC_NOTICE` names), and beside it a text
says which version is in and where its source is.

## How it is made

- `src/resources/`: the whole screen, in Lua.
  `lib/keys.lua` has every key: what it does and when, and what the help and the last line say of it. `views/keys.lua`
  makes them imlui `Shortcut`s, each box has its own, and the last line is imlui's `KeyHints` (`FEATURES keyhints`), in
  the order of `lib/line.lua`.
  `lib/watching.lua` asks git now and then whether something changed, and has only that read again.
  `lib/session.lua` has what shows: one repository (`views/repository.lua`), or the list of a folder's
  (`views/repositories.lua`, `lib/repos.lua`, `lib/repos_keys.lua`). Each time one of them opens, the screen is built
  anew from modules that are loaded anew, so that nothing of the repository before stays.
- `src/git/`: the C++ behind the Lua global `git`, which `viewer.cppm` makes. It runs on worker threads.
  - `source.cppm` has the calls and `types.cppm` what they give. `git_program.cppm` answers them: it hands each one to
    the module that knows how, and makes changes one at a time (`change_lock.cppm`).
  - `runner.cppm` runs `git`, in two ways: to look at something, or to change it.
  - These look: `work_tree.cppm`, `history.cppm`, `file_diffs.cppm`, and `queries.cppm` for what has to be known before a
    change. `parse.cppm` and `status_entries.cppm` read what git prints.
  - These change: `staging.cppm` with `pick_lines.cppm`, `committing.cppm`, `reverting.cppm`, `stashing.cppm` with
    `part_stashing.cppm`, `branching.cppm`, `joining.cppm` (pull, merge, rebase) and `pushing.cppm` (fetch and push).
  - These keep files from being lost: `revert_ways.cppm` decides what a revert does with each file, and
    `overwriting.cppm` with `in_the_way.cppm` finds those that git would overwrite.
  - `workspace.cppm` is the Lua global `repos`: the repositories of a folder, what their list shows of each, and the
    fetch, pull and push of all, a few at a time. `git` is the one of them that is open.
- `src/wrap/`: running a program and taking its output, and the console the app runs in.
- `package/`: the setup program, the zip and the Linux packages.

A repository may come from anywhere, so nothing its config names is run by looking at it: no hooks, filters, diff tools
or file system monitors, and what a partial clone lacks isn't fetched: a commit's files show without their line counts
and renames then. Filters from your own config, as Git LFS's, do run.
git's own file system monitor (`core.fsmonitor=true`) is used when it already runs in the work tree, which is asked
right before each command that would use it; it isn't started.
On Windows the git that Git for Windows' `cmd\git.exe` starts is run, as that one would run it.

What you do yourself is done as on the command line: staging runs the repository's filters, and committing its hooks and
the signing it asks for. They can't ask anything, as the terminal is the app's: what would need an answer fails and says
so. Changes are made one after the other, and one that has begun is finished, also when you quit; only fetching and
pushing can be stopped. Ctrl+Q waits for those that haven't begun yet too; a second one doesn't, and neither does
closing the terminal's window. What fails or isn't done after that the app says in the terminal, with the message of a
commit that isn't made and, of a folder of repositories, the repository's name; its exit code is 1 then. A window
that Windows opened for the app alone, as from Explorer's menu, waits for a key before it closes; a console that nobody
sees, as of the task scheduler, doesn't.

Signing in to a remote works as on the command line when it needs no terminal: with a credential helper (also one with
its own window), ssh-agent, or an askpass program you have set (`SSH_ASKPASS`, `GIT_ASKPASS`). A new host's key, a key's
passphrase or a name that would be asked for in the terminal fails instead: run `git fetch` once in a terminal.
Passwords and tokens in a remote's URL aren't shown. A fetch or a push over https that gets nothing from the remote for
a minute ends, unless your config sets `http.lowSpeedLimit` or `http.lowSpeedTime` itself.

## Tests

`ctest --test-dir build/clang-debug` runs the tests of the git side, on fixed text and on repositories they make in the
temporary folder, and the UI tests (`tests/ui/tests/`).

## Limits

- Of a diff at most 20,000 lines or 8 MB are shown, and 2,000 bytes of a line. Untracked files are shown by folder when
  there are more than 1,000.
- The commit a search, a branch or F5 goes back to is looked for among the first 10,000.
- A submodule shows which commit it is at, not the uncommitted work in it.
- A folder's repositories are those right in it: not the ones deeper, and not a repository's submodules. One whose
  `.git` is broken says "not a git repository", also in a folder that is inside a repository. A folder that
  is a repository itself is shown alone. One that is inside a repository, as a home folder with its dotfiles is, lists
  the repositories in it, and shows that repository only when it has none.
- A bare repository isn't shown.
- A name that isn't valid UTF-8 is shown with git's signs for its bytes: `caf\351`.
- A change of a file's line ends alone shows the same text removed and added.
- With `core.ignorecase=false` on Windows a name in other letters is taken for another file, also by a revert.
- macOS is untested.

## License

[MIT](LICENSE).
