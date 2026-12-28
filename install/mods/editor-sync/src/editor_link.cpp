#include "editor_link.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <deque>
#include "hellforge_mod.h"
#include "hellforge_editor.h"

namespace editor_link
{
namespace
{
constexpr uint64_t LONGEST = 10000;
constexpr const char* SILENT = "The F8 editor did not answer";

struct Request { What what; std::string text; Then then; uint32_t ticket; uint64_t asked; };
std::deque<Request> g_queue;
HfMod* g_mod;
const HfEditorApi* g_api;
bool g_gaveUp;

void Look()
{
    HMODULE editor = GetModuleHandleW(L"hellforge_editor.dll");
    HfEditorApiFn find = editor != nullptr ? (HfEditorApiFn)(void*)GetProcAddress(editor, HF_EDITOR_API) : nullptr;
    const HfEditorApi* api = find != nullptr ? find() : nullptr;
    if (api != nullptr && api->size >= sizeof(HfEditorApi)) g_api = api;
}

/* The head of the queue is over: it leaves before its callback, which may ask again. */
void Finish(bool ok, const std::string& text)
{
    Then then = std::move(g_queue.front().then);
    g_queue.pop_front();
    if (then) then(ok, text);
}
} // namespace

void Start(HfMod* mod) { g_mod = mod; }

bool Found()
{
    if (g_api == nullptr) Look();
    return g_api != nullptr && !g_gaveUp;
}

void GiveUp() { g_gaveUp = true; }
bool ShowBar(const Bar& bar, int* pressed)
{
    *pressed = 0;
    if (!Found()) return false;
    HfEditorBar ask = {sizeof ask, bar.id, bar.text.c_str(), bar.yes.c_str(), bar.no.c_str(), bar.yesClosesEditor ? HF_EDITOR_YES_CLOSES : 0u};
    uint32_t bits = g_api->bar(g_mod, bar.text.empty() ? nullptr : &ask);
    *pressed = bits & HF_EDITOR_YES ? 1 : bits & HF_EDITOR_NO ? 2 : 0;
    return (bits & HF_EDITOR_OPEN) != 0;
}

bool Busy() { return !g_queue.empty(); }
void Ask(What what, const std::string& text, Then then) { g_queue.push_back({what, text, std::move(then), 0, 0}); }

void Poll(uint64_t now)
{
    if (g_queue.empty()) return;
    Request& r = g_queue.front();
    if (r.ticket == 0)
    {
        r.ticket = Found() ? g_api->ask(g_mod, r.what, r.text.data(), (uint32_t)r.text.size()) : 0;
        r.asked = now;
        if (r.ticket == 0) Finish(false, SILENT);
        return;
    }
    uint32_t bytes = 0;
    int state = g_api->answer(r.ticket, nullptr, 0, &bytes);
    if (state == HF_EDITOR_WAITING)
    {
        if (now - r.asked < LONGEST) return;
        GiveUp();
        Finish(false, SILENT);
        return;
    }
    std::string text(bytes + 1, '\0'); /* one more, so an empty answer is fetched too */
    g_api->answer(r.ticket, &text[0], (uint32_t)text.size(), &bytes);
    text.resize(bytes);
    Finish(state == HF_EDITOR_DONE, text);
}
} // namespace editor_link
