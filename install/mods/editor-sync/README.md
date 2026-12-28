# Editor Sync

Send your F8 editor changes to everyone in your lobby, and merge theirs into yours. Press **F7** in game.

## Install it

The download has an `app` and a `mods` folder.

1. Close the game and the launcher. Keep a copy of `app/bundled-mods/hellforge-editor/hellforge_editor.dll`.
2. Drag both folders into your HellForge installation folder, and let Windows replace files.
3. Start the launcher and switch Editor Sync on on the Mods page. HellForge builds it.

Everyone in the lobby needs the mod. The `app` folder is the F8 editor with an API the mod uses, and is optional:

| | With the download's editor | With HellForge's own |
|---|---|---|
| Send | press SEND | EXPORT in F8, then SEND |
| Merge | press MERGE | MERGE, then IMPORT and APPLY in F8 |
| Force-apply | press AGREE | AGREE, then RESET TO DEFAULTS, IMPORT and APPLY in F8 |

- Players with either editor can share a lobby. The panel shows the steps your editor needs.
- The editor must be of your HellForge version. A HellForge update puts its own editor back.
- Leave "Everyone plays with my editor changes" off on the host's Mods page. It makes joined players' editors read-only.

With the download's editor, requests also show at the top of the open F8 window. AGREE and REFUSE answer a vote there.
REVIEW closes F8 and opens the merge; what you staged stays staged. With HellForge's own editor, close F8 and press F7.

## Send your changes

1. In F8, press APPLY. Changes you only staged are not sent.
2. In F7, press SEND ALL. To send only some, press CHOOSE WHAT TO SEND and tick them.
3. A note is optional: the others see it beside your changes. Up to 80 characters.

If a piece gets lost on the way, it is sent again by itself.

## Merge what someone sent

1. In F7, press REVIEW beside their name.
2. Decide each conflict: MINE or THEIRS. The buttons on an item's line decide all of its fields. The rest is already
   decided, and you can change it.
3. Press MERGE. With the download's editor, your changes before it are kept as `Backup` presets in F8 > PRESETS.

In a long list, type in Search, or show only the conflicts.

| Mark | Meaning | Taken unless you say otherwise |
|---|---|---|
| CONFLICT | you both changed it | nothing: you decide |
| NEW | only they have changed it | theirs |
| THEY CHANGED | changed by them since your last merge, not by you | theirs |
| YOU CHANGED | changed by you since your last merge, not by them | yours |
| THEY RESET | they put it back to default | yours; THEIRS resets it, with the download's editor |

Your changes to other fields stay as they are. The mod remembers your last merge with each player until the game
closes, so the first merge of a session asks about every field where you differ.

## Stay in sync without pressing anything

Both switches need the download's editor, start off, and go off when you leave the lobby.

- **AUTO-SEND** sends your changes to everyone 2 seconds after you press APPLY. A player who joins later gets them too.
- **AUTO-MERGE**, beside a player's name, merges what they send. It takes only what you have not changed yourself.
  Conflicts wait for your REVIEW.

For two players who tune together, both switch on both.

## Give everyone the same settings

1. Press REQUEST FORCE-APPLY twice in F7. Anyone can ask.
2. Every other player presses AGREE. SEE WHAT CHANGES lists every field first. One refusal, a player joining or leaving, or 3 minutes without an answer stops it.
3. Every player's changes are replaced. With the download's editor, `Backup` presets keep what they had.

## Undo, backups and muting

- UNDO in F7 puts back what the last merge or force-apply changed, and nothing else. It needs the download's editor and
  works until the game closes.
- The download's editor keeps your changes as a `Backup` preset before each merge and force-apply, and what you staged
  as `Backup staged`. To go back, press RESET TO DEFAULTS in F8, IMPORT one
  in PRESETS and press APPLY.
- It keeps the newest 10 of each kind, each named after what came next: `Before a merge`, `Before
  AUTO-MERGE`. A row of auto-merges keeps one, from before the first. SAVE OVER or rename one to keep it for good.
- MUTE in F7 drops what a player sends and refuses their force-applies until you leave the lobby.

## If something goes wrong

- A player is missing from the list, or "has another version": everyone needs the same version of Editor Sync.
- F8 does not open: Windows may have blocked the editor, which is not signed. Put back the copy you kept.
- The panel shows IMPORT steps although you installed `app`: a HellForge update put its own editor back.
- HISTORY in F7 lists what happened in this session.
- Anything else: press **Open session logs** on the launcher's CONSOLE page. Look in `mod-hd2sync.editor-sync.log` and
  `modloader.log`, from both players if you can: a send has the same number and hash in both.
- The first log names players by their Steam ID, not their name. An ID still leads to a Steam profile, so mind where you
  post it.

## Limits

- Only players with Editor Sync are asked in a force-apply. Others keep their own settings.
- Changes the editor cannot export are not sent and are not in the `Backup` preset. A force-apply resets them too, and
  UNDO cannot bring them back.
- Some fields take effect at the next respawn or mission, as with APPLY.
