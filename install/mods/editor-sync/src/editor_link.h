/* The F8 editor's API (hellforge_editor.h), where the editor has one: it reads, applies and saves the player's changes
 * for the mod. Without it the player does so in F8. The panel is given a Link, so test/ gives it one of its own; the
 * caller holds the mod's lock. */
#pragma once
#include <stdint.h>
#include <deque>
#include <functional>
#include <string>

struct HfMod;
struct HfEditorApi;

namespace editor_link
{
enum What : uint32_t { CHANGES = 1, APPLY_OVER = 2, APPLY_INSTEAD = 3 };
/* ok: text is the answer (the changes as a preset, or what was applied); else why not. */
using Then = std::function<void(bool ok, const std::string& text)>;

class Link
{
public:
    virtual ~Link() = default;
    virtual bool Found() = 0;
    /* A merge can put fields back to default. */
    virtual bool CanReset() = 0;
    /* A number that is another one after the saved changes are; false when the editor has none. */
    virtual bool Changes(uint32_t* number) = 0;
    /* One after another; then is called from Poll. */
    virtual void Ask(What what, const std::string& text, Then then) = 0;
    virtual void Poll(uint64_t now) = 0;
};

class EditorLink : public Link
{
public:
    /* log: takes a line for the mod's log. */
    void Start(HfMod* mod, std::function<void(const std::string&)> log);
    bool Found() override;
    bool CanReset() override;
    bool Changes(uint32_t* number) override;
    void Ask(What what, const std::string& text, Then then) override;
    void Poll(uint64_t now) override;

private:
    struct Request { What what; std::string text; Then then; uint32_t ticket; uint64_t asked; };
    std::deque<Request> queue;
    HfMod* mod = nullptr;
    const HfEditorApi* api = nullptr;
    bool gaveUp = false;
    std::function<void(const std::string&)> log;
    std::string lastRead; /* how the last read went, as logged */

    void Log(const std::string& line) const { if (log) log("editor: " + line); }
    void Finish(bool ok, const std::string& text);
    void LogResult(What what, bool ok, const std::string& text);
};
} // namespace editor_link
