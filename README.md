# imlui git, in a terminal

![The changes not committed yet: the staged and the other files, and the diff of one with the block of lines that Space stages](docs/changes.png)

A git repository in a terminal, driven by single keys.

- **See**: the commits with their files and diffs, the branches and tags, the stashes, and what isn't committed yet.
- **Commit**: stage files, hunks or single lines; commit and amend; revert; stash everything, what is staged, or one file.
- **Branches**: switch, make, merge, rebase and delete them; fetch, pull and push.
- **Several repositories**: a folder of them shows as one list, with fetch, pull and push of all.
- **Careful**: what loses work asks first, and a force push says what it replaces.

```sh
imlui_git             # the repository around the current folder
imlui_git ~/code/app  # the one around this folder
imlui_git ~/code      # a folder that holds repositories: all of them
```

![The commits, with the branches and tags they are on, and what is in the selected one](docs/commits.png)

## Install

It needs [git](https://git-scm.com) 2.31 or newer. The downloads are on the
[Releases](https://github.com/MyJules/imlui-git/releases/latest) page.

**Windows** 10 (1809 or newer) and 11, 64-bit: run `imlui-git-<version>-windows-x64-setup.exe`. It isn't signed, so
Windows may show "Windows protected your PC": choose **More info**, then **Run anyway**. It needs no administrator. The
zip has the same program without a setup.

**Linux**, any 64-bit x86 system:

```sh
sudo apt install ./imlui-git_<version>_amd64.deb       # Debian, Ubuntu
sudo dnf install ./imlui-git-<version>-1.x86_64.rpm    # Fedora
```

Elsewhere, or without root: unpack `imlui-git-<version>-linux-x64.tar.gz` and run `bin/imlui_git` in its folder.

Then type `imlui_git` in a repository. On Windows a folder's right-click menu has **Open in imlui git** too.

## Keys

`?` shows all of them in the app, and the last line shows those that work where you are. The mouse works too.

| Key | Does |
|---|---|
| F2, F3, F4 | Commits, Changes, Branches |
| Arrows (k, j), Page Up, Page Down, Home, End | Move |
| Enter, Esc | Go deeper: a commit, its files, a diff. One step back |
| Tab | The next part of the screen |
| / | Search the commits |
| f, p, P | Fetch, pull, push |
| F5, F6 | Reload. Light or dark |
| Ctrl+Q | Quit |

In Changes:

| Key | Does |
|---|---|
| Space | Stage or unstage the file; in the diff, the lines at the cursor |
| v | Mark lines in the diff, for Space |
| a | Stage everything, or unstage it |
| r, R | Revert the file, or all of them |
| c, A | Commit. Amend the last commit |
| z, Z | Stash. The stashes |
| x | Abort a merge or a rebase; c continues a rebase |

In Branches:

| Key | Does |
|---|---|
| s | Switch to the branch |
| n | Make a branch here |
| m, b | Merge the branch into yours. Rebase yours onto it |
| d | Delete the branch |

## A folder of repositories

For a project made of several repositories side by side: start the app in their folder. Each line has a repository's
branch, how far it is from its upstream, and what has changed in it.

| Key | Does |
|---|---|
| Enter | Open the repository. F1 or Esc leads back |
| ] and [ | In a repository: the next one, or the one before |
| f | Fetch in all of them |
| p | Pull all whose branch only has to move forward. The others say why they are left |
| P | Push all that have new commits. It asks first, and never forces |
| h | Hide those with nothing to do |

## More

[docs/details.md](docs/details.md) has the rest: what each key does exactly, what the app never does to your files, how
it runs git, how to build it, and its limits.

## License

[MIT](LICENSE).
