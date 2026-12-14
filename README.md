# imlui git, in a terminal

A git repository to look at, in a terminal: its commits, their files and diffs, the changes not committed yet, the
branches and tags. It only reads: it never changes the repository, not even git's index. An
[imlui](vendor/imlui/README.md) app made for the terminal alone, so the program has no window, SDL or GPU code
(`BACKENDS tui`).

```sh
imlui_git             # the repository around the current folder
imlui_git ~/code/app  # the one around this folder
```

## Keys

| Key | Does |
|---|---|
| F2, F3, F4 | Commits, Changes, Branches |
| Up, Down (K, J), Page Up, Page Down, Home, End | Move |
| Enter | Go deeper: commit, files, diff; a branch's commits |
| Esc | One step back; end the search; back to HEAD |
| Tab, Shift+Tab | Next or previous part |
| Left, Right (H, L) | Scroll a diff sideways |
| / | Search the commits |
| F5 | Reload, keeping the place |
| F6 | Light or dark |
| Ctrl+Q | Quit |

With the mouse, a click selects, a second click opens and the wheel scrolls.

## Clone, build and run

It needs `git` 2.31 or newer in `PATH`.

```sh
git clone --recursive <imlui-git URL>     # or, after a plain clone: git submodule update --init
cmake --preset clang-debug                # on Linux: clang-linux-debug
cmake --build --preset clang-debug
build/clang-debug/bin/imlui_git
```

A debug build reads `src/resources/` from the source tree: save a script and the running app reloads. `clang-ship` makes
one standalone executable; the other presets are in `CMakePresets.json`.

## How it is made

- `src/resources/`: the whole screen, in Lua.
- `src/git/`: the C++ behind the Lua global `git`. `types.cppm` has what scripts get, `source.cppm` the calls, `parse.cppm`
  reads what git prints, `git_program.cppm` asks the `git` program, on worker threads.
- `src/wrap/`: running a program and taking its output.

A repository may come from anywhere, so nothing its config names is run: no hooks, filters, diff tools or file system
monitors, and what a partial clone lacks isn't fetched. Filters from your own config, as Git LFS's, do run.

## Tests

`ctest --test-dir build/clang-debug` runs the source's tests, on fixed text and on repositories they make in the temporary
folder, and the UI tests (`tests/ui/tests/`).

## Limits

- Of a diff at most 20,000 lines or 8 MB are shown, and 2,000 bytes of a line. Untracked files are shown by folder when
  there are more than 1,000.
- The commit a search, a branch or F5 goes back to is looked for among the first 10,000.
- A submodule shows which commit it is at, not the uncommitted work in it.
- A bare repository isn't shown.
- A change of a file's line ends alone shows the same text removed and added.
- macOS is untested.
