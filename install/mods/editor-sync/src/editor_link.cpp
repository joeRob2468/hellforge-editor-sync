#include "editor_link.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "hellforge_mod.h"
#include "hellforge_editor.h"
#include "preset.h"

namespace editor_link
{
constexpr uint64_t LONGEST = 10000;
constexpr const char* SILENT = "The F8 editor did not answer";

void EditorLink::Start(HfMod* self, std::function<void(const std::string&)> to)
{
    mod = self;
    log = std::move(to);
}

bool EditorLink::Found()
{
    if (api == nullptr) api = HfEditorFind();
    return api != nullptr && !gaveUp;
}

bool EditorLink::CanReset() { return Found() && HF_EDITOR_HAS(api, sound); }

bool EditorLink::Changes(uint32_t* number)
{
    if (!Found() || !HF_EDITOR_HAS(api, changes)) return false;
    *number = api->changes();
    return true;
}

Theme EditorLink::Look()
{
    Theme out;
    HfEditorTheme theme = {};
    theme.size = sizeof theme;
    if (!Found() || !HF_EDITOR_HAS(api, theme) || !api->theme(&theme)) return out;
    out.scale = theme.scale;
    out.panel = theme.panel;
    out.panelAlt = theme.panel_alt;
    out.header = theme.header;
    out.line = theme.line;
    out.text = theme.text;
    out.dim = theme.dim;
    out.faint = theme.faint;
    out.inverse = theme.inverse;
    out.gold = theme.gold;
    out.hover = theme.hover;
    out.error = theme.error;
    out.ok = theme.ok;
    out.pending = theme.pending;
    return out;
}

void EditorLink::Sound(Tone tone)
{
    if (!Found() || !HF_EDITOR_HAS(api, sound)) return;
    api->sound(tone == Tone::Apply ? HF_EDITOR_SOUND_APPLY : tone == Tone::Error ? HF_EDITOR_SOUND_ERROR : tone == Tone::Back ? HF_EDITOR_SOUND_BACK : HF_EDITOR_SOUND_CLICK);
}

bool EditorLink::ShowBar(const Bar& bar, int* pressed)
{
    *pressed = 0;
    if (!Found()) return false;
    HfEditorBar ask = {sizeof ask, bar.id, bar.text.c_str(), bar.yes.c_str(), bar.no.c_str(), bar.yesClosesEditor ? (uint32_t)HF_EDITOR_YES_CLOSES : 0u};
    uint32_t bits = api->bar(mod, bar.text.empty() ? nullptr : &ask);
    *pressed = bits & HF_EDITOR_YES ? 1 : bits & HF_EDITOR_NO ? 2 : 0;
    return (bits & HF_EDITOR_OPEN) != 0;
}

/* Changes are read again and again, so a read is logged only when it goes another way than the last. */
void EditorLink::LogResult(What what, bool ok, const std::string& text)
{
    std::string line = what == CHANGES ? "reading the changes" : what == APPLY_INSTEAD ? "applying instead of the changes" : "applying over the changes";
    line += ok ? ": done, " : ": failed, ";
    line += ok && what == CHANGES ? std::to_string(text.size()) + " bytes" : preset::Clean(text, 800);
    if (what == CHANGES && line == lastRead) return;
    if (what == CHANGES) lastRead = line;
    Log(line);
}

/* The head of the queue is over: it leaves before its callback, which may ask again. */
void EditorLink::Finish(bool ok, const std::string& text)
{
    LogResult(queue.front().what, ok, text);
    Then then = std::move(queue.front().then);
    queue.pop_front();
    if (then) then(ok, text);
}

void EditorLink::Ask(What what, const std::string& text, Then then) { queue.push_back({what, text, std::move(then), 0, 0}); }

void EditorLink::Poll(uint64_t now)
{
    if (queue.empty()) return;
    Request& r = queue.front();
    if (r.ticket == 0)
    {
        /* a report names every field left out, which the log then has */
        uint32_t what = r.what == CHANGES ? HF_EDITOR_READ : r.what == APPLY_INSTEAD ? HF_EDITOR_REPLACE : HF_EDITOR_MERGE;
        if (r.what != CHANGES && CanReset()) what |= HF_EDITOR_REPORT | (r.what == APPLY_OFTEN ? HF_EDITOR_ONE_BACKUP : 0u);
        r.ticket = Found() ? api->ask(mod, what, r.text.data(), (uint32_t)r.text.size()) : 0;
        r.asked = now;
        if (r.ticket == 0) Finish(false, SILENT);
        return;
    }
    uint32_t bytes = 0;
    int state = api->answer(r.ticket, nullptr, 0, &bytes);
    if (state == HF_EDITOR_WAITING)
    {
        if (now - r.asked < LONGEST) return;
        Log("no answer in " + std::to_string(LONGEST / 1000) + " seconds, so the mod goes on without its API");
        gaveUp = true;
        Finish(false, SILENT);
        return;
    }
    std::string text(bytes + 1, '\0'); /* one more, so an empty answer is fetched too */
    api->answer(r.ticket, &text[0], (uint32_t)text.size(), &bytes);
    text.resize(bytes);
    Finish(state == HF_EDITOR_DONE, text);
}
} // namespace editor_link
