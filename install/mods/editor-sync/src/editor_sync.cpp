/* Editor Sync: players in a lobby send each other their F8 editor changes and merge them.
 *
 * The editor alone can apply and save its changes (a mod's live edit loses to a saved one), so what crosses the lobby
 * is the editor's own preset format. An editor with a link (editor_link.h) reads and applies it for the mod; with any
 * other the player presses EXPORT and IMPORT in F8.
 *   preset  reads, checks and writes presets      merge  the three-way merge
 *   lobby   offers and the vote between players   files  the editor's preset folders
 *   wire    the messages' bytes                   editor_link  the editor's API
 *   panel   the F7 panel (its files: panel.h)     ui     its widgets, which look like the editor's */
#include "hellforge_mod.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <vector>
#include "editor_link.h"
#include "files.h"
#include "lobby.h"
#include "panel.h"
#include "version.h"

static const HfApi* g_hf;
static HfMod* g_mod;
/* The lobby is driven on the game thread and drawn on the overlay's. */
static SRWLOCK g_lock = SRWLOCK_INIT;
static lobby::Lobby g_lobby;
static editor_link::EditorLink g_link;
static panel::Panel g_ui(g_lobby, g_link);
static panel::Status g_status;
static int g_panel, g_notice;
static bool g_noticeOpen, g_panelOpen;
static std::vector<std::string> g_lines; /* for the log, written once the lock is free */

struct Hold
{
    Hold() { AcquireSRWLockExclusive(&g_lock); }
    ~Hold() { ReleaseSRWLockExclusive(&g_lock); }
    Hold(const Hold&) = delete;
    Hold& operator=(const Hold&) = delete;
};

/* What a key types in the player's own layout. The overlay names keys only, so the held ones are asked of Windows. */
static std::string TextOf(uint32_t key)
{
    BYTE held[256] = {};
    for (int k : {VK_SHIFT, VK_CONTROL, VK_MENU}) held[k] = GetAsyncKeyState(k) & 0x8000 ? 0x80 : 0;
    held[VK_CAPITAL] = (BYTE)(GetKeyState(VK_CAPITAL) & 1);
    HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));
    constexpr UINT LEAVE_STATE = 4; /* a dead key pressed here does not change the game's next one */
    wchar_t wide[8];
    int n = ToUnicodeEx(key, MapVirtualKeyExW(key, MAPVK_VK_TO_VSC, layout), held, wide, 8, LEAVE_STATE, layout);
    char text[32];
    int bytes = n > 0 ? WideCharToMultiByte(CP_UTF8, 0, wide, n, text, sizeof text, nullptr, nullptr) : 0;
    return std::string(text, (size_t)bytes);
}

/* The caller holds the lock. */
static void Log(const std::string& line) { g_lines.push_back(line); }

static void WriteLines()
{
    std::vector<std::string> lines;
    {
        Hold hold;
        lines.swap(g_lines);
    }
    for (auto& line : lines) g_hf->log(g_mod, "%s", line.c_str());
}

/* This player's Steam name, which the lobby shows already; "" when Steam's library does not say. It asks the interface's
 * object, as the game does: HellForge's sandbox answers that, and refuses the exported SteamAPI_ISteamFriends_ calls. */
static std::string SteamName()
{
    HMODULE steam = GetModuleHandleW(L"steam_api64.dll");
    if (steam == nullptr) return "";
    auto user = (int32_t (*)())(void*)GetProcAddress(steam, "SteamAPI_GetHSteamUser");
    auto find = (void* (*)(int32_t, const char*))(void*)GetProcAddress(steam, "SteamInternal_FindOrCreateUserInterface");
    void* self = user != nullptr && find != nullptr ? find(user(), "SteamFriends017") : nullptr;
    /* GetPersonaName is the first of this version's methods */
    const char* text = self != nullptr ? (**(const char* (***)(void*))self)(self) : nullptr;
    return text != nullptr ? text : "";
}

static uint64_t g_askName; /* when to ask for a name Steam did not give yet */

static void Tick(HfMod* mod, float dt, void* user)
{
    HfSession session = {};
    g_hf->session(mod, &session);
    bool in = session.role != HF_SESSION_SOLO, notice;
    {
        Hold hold;
        const uint64_t now = GetTickCount64();
        if (in && (!g_status.inLobby || (g_lobby.name.empty() && now >= g_askName))) { g_lobby.name = SteamName(); g_askName = now + 5000; }
        g_status.inLobby = in;
        g_status.hostStats = in && g_hf->stats_source(mod) == HF_STATS_HOST;
        g_lobby.Tick(GetTickCount64(), in);
        g_ui.Tick(g_status, GetTickCount64());
        notice = in && !g_panelOpen && g_ui.WantsNotice();
    }
    WriteLines();
    if (notice == g_noticeOpen || g_notice == 0) return;
    g_noticeOpen = notice;
    g_hf->screen_show(mod, g_notice, notice ? 1 : 0);
}

static void Message(HfMod* mod, const HfEventInfo* event, void* user)
{
    const HfMessageEvent* m = (const HfMessageEvent*)event;
    if (m->bytes > HF_MESSAGE_MAX) return;
    Hold hold;
    g_lobby.Message(m->from, m->data, m->bytes, GetTickCount64());
}

static int DrawPanel(void* user, const HfDraw* d, const HfInput* in, float dt)
{
    if (in->closing) return 0;
    bool close;
    {
        Hold hold;
        g_ui.Draw(g_status, *d, *in, dt);
        close = g_ui.TakeClose();
    }
    if (close) g_hf->screen_show(g_mod, g_panel, 0);
    return 1;
}

static void PanelOpened(void* user, int open)
{
    Hold hold;
    g_panelOpen = open != 0;
    g_ui.Opened(open != 0);
}

static int DrawNotice(void* user, const HfDraw* d, const HfInput* in, float dt)
{
    if (in->closing) return 0;
    Hold hold;
    g_ui.DrawNotice(*d);
    return 1;
}

/* The editor's folder in mods/, wherever this mod itself was loaded from (a synced mod sits deeper). */
static std::string EditorFolder(HfMod* mod)
{
    HfModInfo info = {};
    info.size = sizeof info;
    for (uint32_t i = 0; g_hf->mods(mod, i, &info); i++)
    {
        if (info.id != nullptr && info.folder != nullptr && !strcmp(info.id, "hellforge.editor")) return info.folder;
        info = {};
        info.size = sizeof info;
    }
    return "";
}

static void Ready(HfMod* mod, HfEvent event, void* user)
{
    std::string folder = EditorFolder(mod);
    const char* build = g_hf->build_id();
    {
        Hold hold;
        Log(std::string("Editor Sync ") + VERSION + ", game build " + (build != nullptr ? build : "unknown"));
        if (folder.empty()) Log("the in-game editor is off, so there are no changes to share: switch it on on the Mods page");
        files::Start(folder);
        g_link.Start(mod, Log);
        Log(g_link.Found() ? "the editor has the API: changes are read and applied in one press" :
            "the editor does not have the API: changes go through its PRESETS tab");
    }
    WriteLines();
}

extern "C" HF_MOD_EXPORT int hellforge_mod_init(const HfApi* hf, HfMod* mod)
{
    if (hf->version < 17 || hf->size < offsetof(HfApi, screen_show) + sizeof(void*)) return 1;
    g_hf = hf;
    g_mod = mod;
    g_lobby.send = [](uint64_t to, const std::string& data) { return g_hf->send(g_mod, to, data.data(), (uint32_t)data.size()) == 0; };
    g_lobby.log = Log;
    g_ui.log = Log;
    g_ui.TypeWith(TextOf);
    g_ui.DrawWith(symbols::Read);
    g_ui.HoldWith([](uint32_t key) { return (GetAsyncKeyState((int)key) & 0x8000) != 0; });
    if (hf->on(mod, HF_EVENT_ENTITIES_READY, Ready, nullptr) != 0) return 1;
    if (!hf->subscribe(mod, HF_ON_MESSAGE, Message, nullptr, 0) || !hf->on_game_thread(mod, Tick, nullptr)) return 1;
    HfScreen panel = {sizeof panel, "Editor Sync", VK_F7, HF_SCREEN_MODAL, nullptr, DrawPanel, PanelOpened, nullptr};
    HfScreen notice = {sizeof notice, "Editor Sync notice", 0, 0, nullptr, DrawNotice, nullptr, nullptr};
    g_panel = hf->add_screen(mod, &panel);
    if (g_panel == 0) return 1;
    g_notice = hf->add_screen(mod, &notice);
    return 0;
}
