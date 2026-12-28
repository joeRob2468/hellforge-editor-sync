#ifndef HELLFORGE_EDITOR_H
#define HELLFORGE_EDITOR_H

/* The in-game editor's API for other mods: read the player's changes, apply a preset, ask the player something while the
 * editor is open (docs/modding/runtime.md, "The editor's API"). Include hellforge_mod.h first, and <windows.h> for
 * HfEditorFind. Text is UTF-8. */
#define HF_EDITOR_API "hf_editor_api"
#define HF_EDITOR_TEXT_MAX (4u << 20)

/* ask: what for, with the flags OR-ed into MERGE or REPLACE.
 * TRY: the answer says what would come of it, and nothing is applied, saved, backed up or staged. A value the game itself
 * would refuse shows only when it is applied.
 * REPORT: a DONE request's answer is JSON, each key of the preset either applied or left:
 *     {"applied": 12, "reset": 1, "left": [{"key": "...", "why": "..."}]}
 * reset counts the keys set back to default.
 * ONE_BACKUP: no other backup of the saved changes while the last one has the same "backup_name", for a mod that applies
 * again and again. */
enum { HF_EDITOR_READ = 1,     /* the saved changes; the answer is a preset, and "left_out" in it names those a preset cannot hold */
    HF_EDITOR_MERGE = 2,       /* the preset in text applied over the saved changes, and saved */
    HF_EDITOR_REPLACE = 3,     /* the same, every other saved change back to its default */
    HF_EDITOR_READ_STAGED = 4, /* the values staged and not applied yet, as a preset; a staged reset is not in it */
    HF_EDITOR_TRY = 0x100u, HF_EDITOR_REPORT = 0x200u, HF_EDITOR_ONE_BACKUP = 0x400u };
/* A preset to MERGE may have "reset": ["key", ...] beside its fields: those keys' saved changes go back to default in the
 * same apply. A key that is in fields too is not reset, and one with nothing saved is no error.
 * A preset to MERGE or REPLACE may have "backup_name": what PRESETS calls the backups made before it, at most 40 bytes. */
/* answer: how it stands */
enum { HF_EDITOR_WAITING = 0, HF_EDITOR_DONE = 1, HF_EDITOR_REFUSED = 2 /* the text says why */, HF_EDITOR_UNKNOWN = 3 };
/* HfEditorBar.flags, and what bar returns */
enum { HF_EDITOR_YES_CLOSES = 1u }; /* the first button closes the editor too (what is staged stays) */
enum { HF_EDITOR_OPEN = 1u, HF_EDITOR_YES = 2u, HF_EDITOR_NO = 4u };

/* A request to the player over the open editor. */
typedef struct HfEditorBar
{
    uint32_t size;    /* sizeof(HfEditorBar) */
    uint32_t id;      /* the mod's own number: another one is another request */
    const char* text;
    const char* yes;  /* the buttons; NULL or "" none */
    const char* no;
    uint32_t flags;
} HfEditorBar;

/* The editor's look, for a mod that draws beside it. Colours are 0xAABBGGRR, as HfColour and Dear ImGui's ImU32. */
typedef struct HfEditorTheme
{
    uint32_t size;    /* sizeof(HfEditorTheme), set by the caller */
    float scale;      /* the player's interface size: 1 is 100% */
    uint32_t panel, panel_alt, header, line, text, dim, faint, inverse, gold, hover, error, ok, pending;
} HfEditorTheme;

/* sound: the editor's own menu sounds */
enum { HF_EDITOR_SOUND_CLICK = 0, HF_EDITOR_SOUND_BACK = 1, HF_EDITOR_SOUND_APPLY = 2, HF_EDITOR_SOUND_ERROR = 3 };

/* Functions are only ever added at the end, so a mod works with an older editor when it checks HF_EDITOR_HAS first for
 * those after bar. */
typedef struct HfEditorApi
{
    uint32_t size;    /* sizeof(HfEditorApi) of the editor */
    /* Queues a request, from any thread: its ticket, or 0 refused at once (a wrong one, or 8 of the mod's still wait).
     * The editor answers one a frame, open or closed. MERGE and REPLACE first keep the player's changes as Backup presets. */
    uint32_t (*ask)(HfMod* mod, uint32_t what, const char* text, uint32_t bytes);
    /* A request's HF_EDITOR_... state; once it is answered, *bytes is the answer's length. An answer that fits capacity
     * is copied to text and forgotten, so call with text NULL for the length first. */
    int (*answer)(uint32_t ticket, char* text, uint32_t capacity, uint32_t* bytes);
    /* Shows the mod's request, one bar at a time, the longest waiting first. Call it every frame, from any thread: a bar
     * not sent for a second is gone. NULL takes it off at once. Returns HF_EDITOR_OPEN while the editor is open, with the
     * button pressed since the last call. */
    uint32_t (*bar)(HfMod* mod, const HfEditorBar* bar);
    /* A number that is another one whenever the saved changes are, from any thread: cheap enough to ask every frame. It
     * may also move with nothing changed (a save, the window opening), so compare what you READ. */
    uint32_t (*changes)(void);
    /* Fills the first out->size bytes, from any thread: 1, or 0 when out is NULL or its size is too small. */
    int (*theme)(HfEditorTheme* out);
    /* Plays a HF_EDITOR_SOUND_..., from any thread, unless the player turned the editor's sounds off. */
    void (*sound)(uint32_t kind);
} HfEditorApi;

/* Whether the editor found has this function: HF_EDITOR_HAS(api, theme) */
#define HF_EDITOR_HAS(api, member) ((api)->size >= offsetof(HfEditorApi, member) + sizeof((api)->member))

typedef const HfEditorApi* (*HfEditorApiFn)(void);

#ifdef _WINDOWS_ /* <windows.h> came before */
/* The editor's API, or NULL: the editor is off, or older than this API. Look from HF_EVENT_ENTITIES_READY on. */
static inline const HfEditorApi* HfEditorFind(void)
{
    HMODULE editor = GetModuleHandleW(L"hellforge_editor.dll");
    HfEditorApiFn find = editor != NULL ? (HfEditorApiFn)(void*)GetProcAddress(editor, HF_EDITOR_API) : NULL;
    return find != NULL ? find() : NULL;
}
#endif

#endif
