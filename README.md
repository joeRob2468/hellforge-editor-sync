# Editor Sync: working on it

A HellForge mod that shares F8 editor changes in a co-op lobby. How to install and use it is in the
[player guide](install/mods/editor-sync/README.md), which ships with the mod.

## What is where

| Path | What it is |
|---|---|
| `install/` | What players get. Zip the two folders inside it. |
| `install/mods/editor-sync/` | The mod: manifest, player guide and sources. HellForge builds it on each PC. |
| `install/app/bundled-mods/hellforge-editor/` | The built F8 editor with the API the mod uses. Its sources are in `../native/editor`. |
| `test/` | Tests of the merge, the lobby, the preset reader and the panel. They need no game. |
| `build-editor.sh` | Builds and tests the modified editor on WSL, and puts it in `install/app` |
| `AGENTS.md` | Status, rules, decisions and every build and test command |

This folder is its own git repository. The HellForge one ignores it, so none of it ends up in a pull request.

## The sources

| File | What it does |
|---|---|
| `editor_sync.cpp` | Connects the rest to HellForge: messages, screens, the game tick, the log |
| `panel` | The F7 panel, the banner over the game, and the requests shown in F8 |
| `lobby` | The messages between players: sends, votes, force-apply, mute |
| `merge` | The three-way merge: yours, theirs, and the last version you shared |
| `preset` | Reads, checks and writes the editor's preset format |
| `editor_link` | Talks to the editor's API, when the editor has one |
| `files` | The way without the API: reads EXPORT files, writes presets to IMPORT |
| `version.h` | The version the log starts with |
| `hellforge_editor.h` | A copy of `../native/mod-sdk/hellforge_editor.h`. HellForge 0.5.0 does not ship it. |

## How it works

- **A send is a snapshot.** It goes out in 960-byte pieces, and each player keeps the newest one from each sender.
- **A merge compares three versions.** Both sides remember what was last merged, until the game closes. Only a field
  that both changed since then is a conflict.
- **A force-apply needs every yes.** Each player's own copy checks that its player agreed before it applies anything.
- **Nothing from the network is trusted.** Sizes, field names and values are checked, and the text is rewritten before
  the editor sees it.
- **The editor saves, not the mod.** A saved value wins over a mod's live edit, so changes always go through the editor.

## Change it

1. Edit the sources and run the tests from this folder:

   ```sh
   c++ -std=c++17 -Wall -Werror -fsanitize=address,undefined test/editor_sync_test.cpp \
     install/mods/editor-sync/src/{preset,merge,lobby}.cpp -o /tmp/editor_sync_test && /tmp/editor_sync_test
   ```

2. Raise `version` in the manifest and in `src/version.h`; a test compares them. Raise `coopLevel` too when old and new copies cannot play together, and `PROTOCOL`
   in `lobby.cpp` when their messages differ.
3. If `native/mod-sdk/hellforge_editor.h` changed, copy it over the one in the mod's `src`.
4. If the editor changed, run `./build-editor.sh`. It builds and tests the editor, then puts it in `install/app`.

## The log

The mod's log is `mod-hd2sync.editor-sync.log`, beside HellForge's `modloader.log`.

- The lobby, the panel and the editor link are each given a log function. It queues lines under the mod's lock, and the
  next game tick writes them.
- It names players by peer ID, never by Steam name. A text with a name in it is a `lobby::Line`: one wording for the
  screen and one for the log.
- It holds events, not frames. The editor's changes are read every few seconds, so a read is logged only when its result
  differs from the last.
