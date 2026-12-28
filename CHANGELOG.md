# Changelog

What changed in each version of Editor Sync, newest first. None is released yet.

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
