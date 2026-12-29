# Changelog

What changed in each version of Editor Sync, newest first. 0.6.5 is the first public one, a pre-release.

## 0.6.8

It works in a lobby with 0.6.7. It comes with a new editor too.

- Fixed: a player in HellForge's sandbox was shown as "Player" and four characters, not by their Steam name. They have to
  update for that.
- Fixed: a change back to the game's own value could fail with "did not take", when the game held that value already.
- Fixed: after "did not take", SYNC sent the old value back to the player whose change it was, and undid it.

## 0.6.7

Everyone in the lobby needs this version, and the editor that comes with it: it does not talk to older ones.

- SYNC passes on every change, also a field put back to default. It goes back to default for the others too, unless they
  have changed it since. Resetting everything arrives as well.
- Fixed: the same change came up as a conflict, or as a reset, when two players had made it on different pages of F8. An
  explosion's damage, for example, is on the weapon's page and on the explosion's own.

## 0.6.6

It needs the editor that comes with it.

- Nearly every F8 change can be sent now, also those F8 could not export: some weapons' projectiles, enemy families, patrols
  and thousands of others. F8's own EXPORT and IMPORT keep them too.

## 0.6.5

- HISTORY has an UNDO on each merge and each use of another player's settings, in any order. Later changes stay.
- An undo can be taken back. UNDO on LOBBY goes one step further back with each press.
- The notice over the game goes after 8 seconds, and a line shows how long is left; only a vote stays. It takes the place of the requests inside F8.
- The panel no longer plays sounds, and no longer follows the interface size set in F8.

## 0.6.4

It needs the editor that comes with it.

- No more `Backup` presets. UNDO puts the last merge back until the game closes; EXPORT in F8 keeps your changes for good.
- The editor's API is smaller: it holds only what other mods can use too.

## 0.6.2

- Fixed: the footer showed ?? in place of the arrows. They are the same ones as in F8 now.
- A hint in the footer that does not fit beside the buttons is left out.

## 0.6.1

- The search bar is always there on SEND and REVIEW. Ctrl+F or a click starts it; typing alone no longer does.
- Fixed: the search took no characters typed with AltGr.

## 0.6.0

F8's keys work in the panel. It plays together with 0.2 to 0.5.

- The arrows, PgUp, PgDn, Home and End select a line, marked in gold, and go on while held. A click selects one too.
- Enter opens a send on LOBBY and ticks on SEND, as Space does. Left and Right are MINE and THEIRS on REVIEW, and Del takes a choice back.
- Ctrl+Enter presses the gold button: SEND or MERGE.
- A letter, a digit or Ctrl+F searches a list of any length.
- The footer names the keys of each tab. AGREE and the red buttons take the mouse only.

## 0.5.0

The panel looks and works like the F8 editor. It plays together with 0.2 to 0.4.

- An X at the top right closes it, as in F8.
- Tabs: LOBBY, SEND, REVIEW and HISTORY. REVIEW shows only when something was sent to you, with how many. Tab opens the next one.
- The main buttons are at the bottom right in F8's order: the gold one first, the red one last.
- What a button does, and what the last press came to, is on one line above the buttons.
- The SEND tab takes the place of CHOOSE WHAT TO SEND. Your ticks stay while you look at another tab.
- What you decided in a review stays too. NEXT PLAYER goes to what another player sent.
- ANSWER NEEDED shows on every tab while a player waits for your AGREE or REFUSE.
- The window is smaller.

## 0.4.0

A simpler panel. Everyone in a lobby should have 0.4.0; it still talks to 0.2 and 0.3.

- One page: what was sent to you, one row of buttons, and the players. The tabs are gone, and HISTORY is in the corner.
- The buttons say what they do: SEND ALL, CHOOSE WHAT TO SEND, and MAKE EVERYONE USE MINE (the force-apply).
- One SYNC switch for each player, in place of AUTO-SEND and AUTO-MERGE.
- REVIEW opens on the conflicts alone. SHOW lists the rest, and a search comes up only over a long list.
- MUTE shows when you point at a player. Notes are gone.
- AGREE takes no press in its first moment, in case it comes up under your mouse.
- Fixed: a conflict one player settled by keeping their own value could replace the other's without asking.

## 0.3.0

Plays together with 0.2.0. It needs the editor that comes with it.

- Changes that can't be sent or backed up are counted in F7. Before a force-apply resets them you are told which, and
  AGREE has to be pressed twice.
- AUTO-SEND also brings a player who joins later up to date.
- Backups in PRESETS are named after what came next, such as `Before a merge`.
- A row of auto-merges keeps one backup, so it no longer pushes out the others. Two backups in a row are never the same.
- Notes and searches take capitals, signs and accents, as your keyboard layout types them.

## 0.2.0

Does not talk to 0.1: everyone in a lobby needs 0.2.0.

Sending and merging:

- CHOOSE WHAT TO SEND: one weapon, one field, or everything.
- A note with what you send.
- AUTO-SEND, and AUTO-MERGE for each player you switch it on for. A conflict always waits for you.
- UNDO for the last merge or force-apply.
- THEY RESET can be taken: THEIRS puts the field back to default.
- SEE WHAT CHANGES before you agree to a force-apply.
- A send that loses a piece on the way is sent again by itself.

The panel:

- It looks like the F8 editor: colours, text sizes, buttons, sounds and your interface size.
- Fields are grouped by item, with MINE and THEIRS for the whole item, a search and filters.
- The list's bar can be dragged, and Page Up, Page Down, Home, End and the arrows move it.
- HISTORY lists what happened. A player with another version is named.

Under the hood:

- The editor numbers its changes, so the mod no longer reads them every 2 seconds.
- The panel is a class in four files, its widgets and the message format are apart, and `test.sh` runs every check.

## 0.1.1

- The log says what happened: sends, votes, merges, presses and the editor's answers. It names players by ID.

## 0.1.0

- First version: send, merge, force-apply, mute.
