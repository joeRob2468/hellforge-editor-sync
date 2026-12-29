# Editor Sync

Send your F8 editor changes to everyone in your lobby, and merge theirs into yours. Press **F7** in game.

## Install it

1. On the launcher's Mods page, press **Add mods...**, choose the `editor-sync` zip and switch Editor Sync on. HellForge builds it.
2. For the modified F8 editor, close the game and the launcher. In your HellForge folder, open `app/bundled-mods/hellforge-editor`,
   keep a copy of `hellforge_editor.dll`, and put the downloaded one in its place.

Everyone in the lobby needs the mod. The modified editor is optional, but recommended:

| | With the modified editor | With HellForge's own |
|---|---|---|
| Send | press SEND ALL | EXPORT in F8, then SEND ALL |
| Merge | press MERGE | MERGE, then IMPORT and APPLY in F8 |
| Use one player's settings | press AGREE | AGREE, then RESET TO DEFAULTS, IMPORT and APPLY in F8 |

- Players with either editor can share a lobby. The panel shows the steps your editor needs.
- The editor must be of your HellForge version. A HellForge update puts its own editor back.
- Leave "Everyone plays with my editor changes" off on the host's Mods page. It makes joined players' editors read-only.

## While you play

A small notice at the top of the screen says when someone sent changes. It goes after 8 seconds, as the line
along its bottom shows, and what they sent waits in F7. When a player asks everyone to use their settings, it stays until
you answer. If F8 is open, close it before you press F7.

## The window

It works like F8's: tabs at the top, the main buttons at the bottom right, and an X at the top right.

| Tab | What is there |
|---|---|
| LOBBY | what was sent to you, and the players with Editor Sync |
| SEND | your changes, to tick the ones to send |
| REVIEW | what someone sent, against yours. The tab shows only when there is something, with how many. |
| HISTORY | what happened, with an UNDO on each merge |

Point at a button and the line above the buttons says what it does. Tab opens the next tab. F7, Esc and the X close it.
The keys are F8's where they can be:

| Key | What it does |
|---|---|
| Up, Down, PgUp, PgDn, Home, End | select a line, or scroll HISTORY |
| Tab | next tab |
| Enter | LOBBY: open the selected send. SEND: tick or untick, as Space does |
| Left, Right, Del | REVIEW: MINE, THEIRS, or take the choice back. On an item's line, for all of its fields |
| Ctrl+Enter | press the gold button: SEND or MERGE |
| Ctrl+F, or a click on the search bar | search the list. Enter or Tab leaves the search, Del clears it |

AGREE, REFUSE, MAKE EVERYONE USE MINE, SYNC and UNDO take the mouse only.

ANSWER NEEDED beside the X means a player asks everyone to use their settings: press it to answer.

## Send your changes

1. In F8, press APPLY. Changes you only staged are not sent.
2. In F7, press SEND ALL. To send only some, open the SEND tab, tick them and press SEND CHOSEN.

If a piece gets lost on the way, it is sent again by itself.

## Merge what someone sent

1. In F7, press REVIEW beside their name, or open the REVIEW tab. NEXT PLAYER goes on to what another one sent.
2. Decide each conflict: MINE or THEIRS. The buttons on an item's line decide all of its fields.
3. Press MERGE. UNDO takes it back, until the game closes, also from the HISTORY tab.

SHOW lists the changes that need no decision too, with these marks:

| Mark | Meaning | Taken unless you say otherwise |
|---|---|---|
| CONFLICT | you both changed it | nothing: you decide |
| NEW | only they have changed it | theirs |
| THEY CHANGED | changed by them since your last merge, not by you | theirs |
| YOU CHANGED | changed by you since your last merge, not by them | yours |
| THEY RESET | they put it back to default | yours; THEIRS resets it, with the modified editor. SYNC takes it by itself |

Your changes to other fields stay as they are. The mod remembers your last merge with each player until the game
closes, so the first merge of a session asks about every field where you differ.

## Stay in sync without pressing anything

Press SYNC beside a player's name. They press SYNC beside yours.

- Your changes go to them 2 seconds after you press APPLY, and theirs merge into yours.
- Putting a field back to default is a change too: it goes back to default for them as well.
- Only what you have not changed yourself is taken. Conflicts wait for your REVIEW.
- If only you switch it on, they still have to press REVIEW for what you send.
- It needs the modified editor, and goes off when you leave the lobby.

## Give everyone the same settings

1. Press MAKE EVERYONE USE MINE in F7, then ASK THEM NOW. Anyone can ask.
2. Every other player presses AGREE. SEE WHAT CHANGES lists every field first.
3. Every player's changes are replaced. To be able to go back after the game closed, press EXPORT in F8 > PRESETS before you agree.

One refusal, a player joining or leaving, or 3 minutes without an answer stops it.

## Undo and muting

- UNDO in F7 puts back what the last merge or MAKE EVERYONE USE MINE changed, and nothing else. It needs the modified editor and
  works until the game closes.
- HISTORY has an UNDO on each merge, those by SYNC too. It puts back only what that one changed. UNDO on LOBBY takes the newest,
  and pressing it again goes one further back.
- A setting that you or a later merge changed since stays as it is. Undo the later merge too, and it goes back to before both.
- The line that says something was undone has an UNDO as well, which takes that back.
- No backup is made: to keep your changes for good, press EXPORT in F8 > PRESETS.
  To go back to an export, press RESET TO DEFAULTS in F8, IMPORT it in PRESETS and press APPLY.
- MUTE shows when you point at a player in F7. It drops what they send and refuses their requests until you leave the lobby.

## If something goes wrong

- A player is missing from the list, or "has another version": everyone needs the same version of Editor Sync.
- F8 does not open: Windows may have blocked the editor, which is not signed. Put back the copy you kept.
- The panel shows IMPORT steps although you installed the modified editor: a HellForge update put its own back.
- The HISTORY tab in F7 lists what happened.
- Anything else: press **Open session logs** on the launcher's CONSOLE page. Look in `mod-hd2sync.editor-sync.log` and
  `modloader.log`, from both players if you can: a send has the same number and hash in both.
- The first log names players by their Steam ID, not their name. An ID still leads to a Steam profile, so mind where you
  post it.

## Limits

- Only players with Editor Sync are asked by MAKE EVERYONE USE MINE. Others keep their own settings.
- With HellForge's own editor, some changes are not sent or taken, such as some weapons' projectiles and the enemy families.
- With the modified editor that is rare: F8 has no name for a few choices. F7 tells you before another player's settings
  reset one, as UNDO cannot bring it back.
- Some fields take effect at the next respawn or mission, as with APPLY.
