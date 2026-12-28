/* The F8 editor's API (hellforge_editor.h), where the editor has one: it reads, applies and saves the player's changes
 * for the mod. Without it the player does so in F8. The caller holds the mod's lock. */
#pragma once
#include <stdint.h>
#include <functional>
#include <string>

struct HfMod;

namespace editor_link
{
enum What : uint32_t { CHANGES = 1, APPLY_OVER = 2, APPLY_INSTEAD = 3 };
/* ok: text is the answer (the changes as a preset, or what was applied); else why not. */
using Then = std::function<void(bool ok, const std::string& text)>;

/* log: takes a line for the mod's log. */
void Start(HfMod* mod, std::function<void(const std::string&)> log);
bool Found();
/* The editor stopped answering: the mod goes on as without a link. */
void GiveUp();
/* One after another; then is called from Poll. */
void Ask(What what, const std::string& text, Then then);
void Poll(uint64_t now);
bool Busy();
/* A request over the open F8 window, sent again every frame; pressed 1 yes, 2 no. False when F8 is closed or
 * has no link. id: another one is another request. */
struct Bar { uint32_t id; std::string text, yes, no; bool yesClosesEditor; };
bool ShowBar(const Bar& bar, int* pressed);
} // namespace editor_link
