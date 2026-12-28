# Editor Sync

A [HellForge](https://github.com/SkyeShade/HellForge) mod for Helldivers 2 that shares your F8 editor changes with your co-op lobby.
Press **F7** in game to send yours, and to merge what others send you.

- **Send** all your changes, or only the ones you tick.
- **Review** what someone sent. Where you both changed a setting, you pick MINE or THEIRS.
- **SYNC** keeps two players' changes together by itself.
- **MAKE EVERYONE USE MINE** gives the lobby one player's settings, once everyone agrees.
- **Undo** any merge from the HISTORY tab, until the game closes.

> Press EXPORT in F8 > PRESETS before your first merge, to keep a copy of your changes.

## Install

You need HellForge **0.5.0-beta**. Everyone in the lobby needs the same version of Editor Sync.

### 1. The mod

1. Download `editor-sync-<version>.zip` from [Releases](https://github.com/joeRob2468/hellforge-editor-sync/releases).
2. On the launcher's Mods page, press **Add mods...** and choose the zip.
3. Switch on **Editor Sync**.

### 2. The modified F8 editor (recommended)

It adds SYNC, UNDO and merging in one press, and sends settings F8 cannot export. The mod works without it, in more steps.

1. Download `hellforge_editor.dll` from the same page.
2. Close the game and the launcher.
3. In your HellForge folder, open `app/bundled-mods/hellforge-editor` and keep a copy of the `hellforge_editor.dll` there.
4. Put the downloaded one in its place.

## Use it

1. Change something in F8 and press APPLY.
2. Press F7, then SEND ALL.
3. The others press F7, then REVIEW, pick MINE or THEIRS for each conflict, and press MERGE.

The [player guide](install/mods/editor-sync/README.md) has the rest: SYNC, the keys and every button.

## If something goes wrong

- **F8 does not open:** Windows may have blocked the modified editor, which is not signed. Put back the copy you kept.
- **SYNC and UNDO are gone:** a HellForge update put its own editor back. Look for a new version of Editor Sync.
- **A player is missing, or "has another version":** you all need the same version of Editor Sync.
- **Joined players cannot merge:** the host turns off "Everyone plays with my editor changes" on the Mods page.

Anything else: [open an issue](https://github.com/joeRob2468/hellforge-editor-sync/issues) and say what you did. Logs help, but they hold
players' Steam IDs, so take those out first. This is an unofficial mod: please do not report its problems to HellForge.

## More

- [What changed in each version](CHANGELOG.md)
- [Building and changing the mod](DEVELOPING.md)

The mod is under the [MIT License](LICENSE), and the headers in `sdk/` under [MIT No Attribution](sdk/LICENSE-SDK). The modified F8
editor in a release is part of HellForge, under the GNU General Public License, version 3.
