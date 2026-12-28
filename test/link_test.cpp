/* The mod's side of the editor's API: with the whole API, with one that ends at bar, and with an editor that hangs. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <vector>
#include "hellforge_mod.h"
#include "hellforge_editor.h"
#include "editor_link.h"

FARPROC g_editorApi;
static int g_failed, g_state = HF_EDITOR_DONE;
static uint32_t g_asked;
static std::string g_reply = "abc";
static std::vector<std::string> g_log;
static void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "  ok  " : "  FAIL", what); if (!ok) g_failed++; }

static uint32_t Ask(HfMod*, uint32_t what, const char*, uint32_t) { g_asked = what; return 1; }
static int Answer(uint32_t, char* text, uint32_t capacity, uint32_t* bytes)
{
    *bytes = (uint32_t)g_reply.size();
    if (g_state != HF_EDITOR_WAITING && text != nullptr && capacity >= *bytes) memcpy(text, g_reply.data(), *bytes);
    return g_state;
}
static uint32_t Bar(HfMod*, const HfEditorBar*) { return HF_EDITOR_OPEN | HF_EDITOR_NO; }
static uint32_t Changes(void) { return 7; }
static int Theme(HfEditorTheme* out) { out->scale = 1.25f; out->gold = 0xFF112233; return 1; }
static void Sound(uint32_t) {}
static HfEditorApi g_api = {sizeof(HfEditorApi), Ask, Answer, Bar, Changes, Theme, Sound};
static const HfEditorApi* Find(void) { return &g_api; }

static uint64_t g_now = 1;
static bool Go(editor_link::EditorLink& link, editor_link::What what, std::string* text)
{
    bool done = false, good = false;
    link.Ask(what, "x", [&](bool ok, const std::string& answer) { done = true; good = ok; *text = answer; });
    for (int i = 0; i < 700 && !done; i++) link.Poll(g_now += 20);
    return done && good;
}
static size_t Lines(const char* text)
{
    size_t n = 0;
    for (auto& line : g_log) n += line.find(text) != std::string::npos;
    return n;
}

int main()
{
    using namespace editor_link;
    std::string text;
    uint32_t number = 0;
    auto log = [](const std::string& line) { g_log.push_back(line); };
    {
        EditorLink link;
        link.Start(nullptr, log);
        Check(!link.Found() && !link.CanReset() && !link.Changes(&number) && link.Look().scale == 1, "no editor: nothing works, and the look is F8's own");
        Check(!Go(link, CHANGES, &text), "and an ask fails at once");
    }
    g_editorApi = (FARPROC)Find;
    {
        EditorLink link;
        link.Start(nullptr, log);
        g_log.clear();
        Check(link.Found() && link.CanReset() && link.Changes(&number) && number == 7, "the whole API is there");
        Check(link.Look().scale == 1.25f && link.Look().gold == 0xFF112233, "the editor's look is taken");
        Check(Go(link, CHANGES, &text) && text == "abc" && g_asked == HF_EDITOR_READ, "a read is answered");
        Go(link, CHANGES, &text);
        Check(Lines("reading the changes") == 1, "the same result twice is logged once");
        g_reply = "{\"applied\": 3}";
        Check(Go(link, APPLY_OVER, &text) && g_asked == (HF_EDITOR_MERGE | HF_EDITOR_REPORT) && Lines("applying over the changes: done, {") == 1, "an apply asks for a report, and it is logged");
        Go(link, APPLY_OFTEN, &text);
        Check(g_asked == (HF_EDITOR_MERGE | HF_EDITOR_REPORT | HF_EDITOR_ONE_BACKUP), "one that comes often asks for one backup");
        g_state = HF_EDITOR_REFUSED;
        g_reply = "read-only";
        Check(!Go(link, APPLY_INSTEAD, &text) && text == "read-only", "a refusal comes with its reason");
        int pressed = 0;
        Check(link.ShowBar({1, "text", "YES", "NO", false}, &pressed) && pressed == 2, "a press on the bar");
        g_state = HF_EDITOR_WAITING;
        Check(!Go(link, CHANGES, &text) && !link.Found() && Lines("no answer in 10 seconds") == 1, "an editor that hangs is given up on, and that is logged");
    }
    g_state = HF_EDITOR_DONE;
    g_api.size = offsetof(HfEditorApi, changes);
    {
        EditorLink link;
        link.Start(nullptr, log);
        Check(link.Found() && !link.CanReset() && !link.Changes(&number) && link.Look().scale == 1, "an older API: only what it has is used");
        Check(Go(link, APPLY_OVER, &text) && g_asked == HF_EDITOR_MERGE, "and it is asked without the flags it does not know");
        Go(link, APPLY_OFTEN, &text);
        Check(g_asked == HF_EDITOR_MERGE, "not for one backup either");
    }
    printf("%d bad\n", g_failed);
    return g_failed;
}
