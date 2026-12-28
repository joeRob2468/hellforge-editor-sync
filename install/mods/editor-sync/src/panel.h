/* The F7 panel and the notice over the game. Drawn on the overlay's render thread; the caller holds the mod's lock. */
#pragma once
#include "hellforge_mod.h"
#include "lobby.h"

namespace panel
{
struct Status { bool inLobby = false; bool hostStats = false; /* the lobby plays with its host's stats: F8 is read-only when joined */ };

/* Where the panel's lines for the mod's log go. */
void LogTo(std::function<void(const std::string&)> log);
void Opened(bool open);
void Draw(lobby::Lobby& lobby, const Status& status, const HfDraw& d, const HfInput& in, float dt);
/* Every game frame, the panel open or not: an agreed force-apply is applied, where the editor lets the mod. */
void Tick(lobby::Lobby& lobby, uint64_t now);
/* Once, when REVIEW was pressed in F8: the panel is to open. */
bool TakeOpen();
bool WantsNotice(const lobby::Lobby& lobby);
void DrawNotice(const lobby::Lobby& lobby, const HfDraw& d);
} // namespace panel
