# Editor Sync: working on it

A HellForge mod that shares F8 editor changes in a co-op lobby. How to install and use it is in the
[player guide](install/mods/editor-sync/README.md), which ships with the mod.

## What is where

| Path | What it is |
|---|---|
| `install/` | What players get: see "Make a release" |
| `install/mods/editor-sync/` | The mod: manifest, player guide and sources. HellForge builds it on each PC. |
| `install/app/` | The built F8 editor with the API the mod uses. `build-editor.sh` makes it; it is not in git. |
| `sdk/` | HellForge's mod SDK headers, to build without a HellForge checkout |
| `test/` | Tests of the merge, the lobby, the preset reader, the panel and the editor link. They need no game. |
| `test.sh` | Runs every check at once |
| `CHANGELOG.md` | What changed in each version |
| `build-editor.sh` | Builds and tests the modified editor from a HellForge checkout, and puts it in `install/app` |

## Build and test

Needs Linux or WSL, a C++17 compiler (`c++`) with its sanitizers, and [Zig](https://ziglang.org/download/) 0.17.0, on the
PATH or named by `ZIG`. The game and HellForge are not needed.

```bash
./test.sh                              # the mod: its tests, and the build with the flags HellForge uses
./test.sh all <HellForge checkout>     # and the modified editor
```

The modified editor is a fork of HellForge's, so its sources are not here. The checkout must be on the branch with the editor
API, with Zig in `tools/zig-linux` and Dear ImGui 1.91.9b in `tools/imgui/imgui-1.91.9b`.

## The sources

| File | What it does |
|---|---|
| `editor_sync.cpp` | Connects the rest to HellForge: messages, screens, the game tick, the log |
| `panel` | What the F7 panel's presses do. `panel_views`: its pages. `panel_lists`: the lists of fields. `panel_f8`: the requests in F8 and the banner over the game |
| `ui` | The panel's widgets, which look like the F8 editor's |
| `lobby` | The players and what they agree on: sends, votes, force-apply, mute |
| `wire` | The messages' bytes, and the pieces of a send put together again |
| `merge` | The three-way merge: yours, theirs, and the last version you shared |
| `undo` | What each merge changed, and what undoing it would put back |
| `preset` | Reads, checks and writes the editor's preset format |
| `editor_link` | Talks to the editor's API, when the editor has one |
| `symbols` | The arrows in the footer, from the Windows font F8 has them from |
| `files` | The way without the API: reads EXPORT files, writes presets to IMPORT |
| `version.h` | The version the log starts with |
| `hellforge_editor.h` | The editor API's header, a copy from the fork of HellForge. HellForge 0.5.0 does not ship it. |

## How it works

- **A send is a snapshot**, or a chosen part of one. It goes out in 960-byte pieces, and each player keeps the newest one
  from each sender. A player who misses a piece asks for the send again, twice at most.
- **A part says it is one.** What it leaves out is not taken for a reset, and its merge adds to the base.
- **A merge compares three versions.** Both sides remember what was last merged, until the game closes. Only a field
  that both changed since then is a conflict.
- **A force-apply needs every yes.** Each player's own copy checks that its player agreed before it applies anything.
- **Nothing from the network is trusted.** Sizes, field names and values are checked, and the text is rewritten before
  the editor sees it.
- **SYNC takes no conflict.** It uses the same comparison as a review, and leaves every conflict to the player.
- **What each player has is remembered on its own** (`given`), so SYNC sends to one player, and only news. A value kept
  against theirs counts as news once, or two synced players would send for ever.
- **A merge says what it kept.** The sender leaves those fields out of the base, so they stay a conflict there too.
- **What no preset can hold** is named by the editor (`left_out`). It is said before an AGREE, since a replace resets it.
- **UNDO works by layers** (`undo`): each field has a stack of who set it, oldest first, the player among them. Undoing a merge
  takes its layer out, so the order does not matter. It is applied as a merge too.
- **The panel is a class** that is given a lobby and an editor link, so a test can run several players.
- **The editor saves, not the mod.** A saved value wins over a mod's live edit, so changes always go through the editor.

## Change it

1. Edit the sources and run `./test.sh`. It says ok for each check, or shows what failed.
2. Raise `version` in the manifest and in `src/version.h`; a test compares them. When their messages differ, old and new copies
   cannot play together: raise `coopLevel` too, and `PROTOCOL` in `src/wire.h`.
3. If the editor API changed, copy the fork's `native/mod-sdk/hellforge_editor.h` over the one in the mod's `src`.
4. If the editor changed, run `./test.sh all <HellForge checkout>`. It also puts the new editor in `install/app`.
5. Add a line to `CHANGELOG.md`.

## The log

The mod's log is `mod-hd2sync.editor-sync.log`, beside HellForge's `modloader.log`.

- The lobby, the panel and the editor link are each given a log function. It queues lines under the mod's lock, and the
  next game tick writes them.
- It names players by peer ID, never by Steam name. A text with a name in it is a `lobby::Line`: one wording for the
  screen and one for the log.
- It holds events, not frames. The editor's changes are read every few seconds, so a read is logged only when its result
  differs from the last.

## Make a release

1. Run `./test.sh all <HellForge checkout>`. All must say ok.
2. Zip the `app` and `mods` folders inside `install/`, with the checkout's `LICENSE` and `LICENSE-EXCEPTION`, this repository's
   `LICENSE` as `LICENSE-editor-sync.txt`, and a notice that names the editor's source. Dear ImGui's `LICENSE.txt` goes beside the
   DLL as `imgui-LICENSE.txt`.
3. Publish the exact editor sources the DLL was built from, and link them beside the download: the editor is under the GPL.

## Licence

The mod is under the [MIT License](LICENSE), and the headers in `sdk/` under [MIT No Attribution](sdk/LICENSE-SDK). The
modified F8 editor in a release is part of HellForge, under the GNU General Public License, version 3.
