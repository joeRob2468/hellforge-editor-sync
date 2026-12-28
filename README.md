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

1. Download the `editor-sync` zip from [Releases](https://github.com/joeRob2468/hellforge-editor-sync/releases).
2. Close the game and the launcher.
3. In your HellForge folder, keep a copy of `app/bundled-mods/hellforge-editor/hellforge_editor.dll`.
4. Unzip the download and drag `app` and `mods` into your HellForge folder. Let Windows replace files.
5. Start the launcher and switch on **Editor Sync** on the Mods page.

Do not add the zip from the launcher: that leaves out the `app` folder, a modified F8 editor. The mod works without it, but merging
takes more steps and there is no SYNC or UNDO.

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
