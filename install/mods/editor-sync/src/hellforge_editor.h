#ifndef HELLFORGE_EDITOR_H
#define HELLFORGE_EDITOR_H

/* The in-game editor's API for other mods: read the player's changes, apply a preset, ask the player something while the
 * editor is open (docs/modding/runtime.md, "The editor's API"). Include hellforge_mod.h first. Text is UTF-8.
 *
 *     HMODULE editor = GetModuleHandleW(L"hellforge_editor.dll");
 *     HfEditorApiFn find = editor ? (HfEditorApiFn)(void*)GetProcAddress(editor, HF_EDITOR_API) : NULL;
 *     const HfEditorApi* api = find ? find() : NULL;
 *
 * NULL: the editor is off, or older than this API. Look from HF_EVENT_ENTITIES_READY on. */
#define HF_EDITOR_API "hf_editor_api"
#define HF_EDITOR_TEXT_MAX (4u << 20)

/* ask: what for */
enum { HF_EDITOR_READ = 1,  /* the saved changes; the answer is a preset */
    HF_EDITOR_MERGE = 2,    /* the preset in text applied over the saved changes, and saved */
    HF_EDITOR_REPLACE = 3 };/* the same, every other saved change back to its default */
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

typedef struct HfEditorApi
{
    uint32_t size;    /* sizeof(HfEditorApi) of the editor: check it before calling what a later one added */
    /* Queues a request, from any thread: its ticket, or 0 refused at once. The editor answers one a frame, open or
     * closed. MERGE and REPLACE first keep the player's changes as Backup presets. */
    uint32_t (*ask)(HfMod* mod, uint32_t what, const char* text, uint32_t bytes);
    /* A request's HF_EDITOR_... state; once it is answered, *bytes is the answer's length. An answer that fits capacity
     * is copied to text and forgotten, so call with text NULL for the length first. */
    int (*answer)(uint32_t ticket, char* text, uint32_t capacity, uint32_t* bytes);
    /* Shows the mod's request, one bar at a time, the longest waiting first. Call it every frame, from any thread: a bar
     * not sent for a second is gone. NULL takes it off at once. Returns HF_EDITOR_OPEN while the editor is open, with the
     * button pressed since the last call. */
    uint32_t (*bar)(HfMod* mod, const HfEditorBar* bar);
} HfEditorApi;

typedef const HfEditorApi* (*HfEditorApiFn)(void);

#endif
