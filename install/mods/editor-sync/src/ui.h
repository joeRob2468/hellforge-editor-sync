/* The panel's widgets, drawn to look like the F8 editor's: its colours, text sizes, buttons and interface size. */
#pragma once
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
#include "editor_link.h"
#include "hellforge_mod.h"
#include "symbols.h"

namespace ui
{
using editor_link::Theme;
using editor_link::Tone;

constexpr float TITLE = 22, HEADING = 20, LABEL = 15, SMALL = 13, TINY = 12, ROW = 30, BUTTON = 34;
constexpr uint32_t NONE = 0;
/* Windows' virtual-key codes, by number so this builds without Windows. */
constexpr uint32_t KEY_BACK = 0x08, KEY_TAB = 0x09, KEY_RETURN = 0x0D, KEY_CONTROL = 0x11, KEY_SPACE = 0x20, KEY_PAGE_UP = 0x21, KEY_PAGE_DOWN = 0x22,
    KEY_END = 0x23, KEY_HOME = 0x24, KEY_LEFT = 0x25, KEY_UP = 0x26, KEY_RIGHT = 0x27, KEY_DOWN = 0x28, KEY_DELETE = 0x2E;
constexpr uint32_t BRAND = 0xFF2B39E5; /* the red in the editor's title */

enum class Style { Normal, Primary, Danger, Disabled };

/* A colour with another opacity, as the editor's washes. */
constexpr uint32_t Wash(uint32_t colour, uint32_t alpha) { return (colour & 0x00FFFFFFu) | alpha << 24; }

/* A line the player types: the overlay hands over keys, not text, so it takes letters, digits and a few signs. */
struct Entry { std::string text; bool focus = false; };

struct Scroll { float at = 0, grab = 0; bool held = false; };

class Ui
{
public:
    Theme theme;
    const HfInput* in = nullptr;
    std::function<std::string(uint32_t key)> textOf; /* what a key types; left out, plain letters and digits */
    std::function<bool(uint32_t key)> held;          /* whether a key is down now; left out, never */

    /* A panel of w x h units in the middle of the screen, at the editor's interface size where that fits. */
    void Begin(const HfDraw& draw, const HfInput& input, const Theme& look, float w, float h, float dt);
    /* The sound of what was pressed since the last call. */
    bool TakeSound(Tone* tone);

    float Text(float x, float y, const std::string& s, float size, uint32_t colour, uint32_t align = HF_ALIGN_LEFT, uint32_t face = HF_FACE_BODY);
    float Title(float x, float y, const std::string& s, float size, uint32_t colour, uint32_t align = HF_ALIGN_LEFT) { return Text(x, y, s, size, colour, align, HF_FACE_TITLE); }
    float Width(const std::string& s, float size, uint32_t face = HF_FACE_BODY) const;
    /* A line that may hold arrows (U+2190 to U+2193). An arrow that cannot be had is left out. */
    float Keys(float x, float y, const std::string& s, float size, uint32_t colour, bool draw = true);
    std::function<bool(uint32_t character, int emPixels, symbols::Glyph* out)> symbolOf;
    /* Text cut off at a column's edge. */
    void Cell(float x, float y, float w, const std::string& s, uint32_t colour, float size = LABEL);
    void Box(float x, float y, float w, float h, uint32_t fill, uint32_t outline = NONE);
    bool Over(float x, float y, float w, float h) const;
    bool Clicked(float x, float y, float w, float h, Tone tone = Tone::Click);
    bool Button(float x, float y, float w, const std::string& label, Style style = Style::Normal, float h = BUTTON);
    /* A small choice: filled when it is the one chosen. */
    bool Pick(float x, float y, float w, const std::string& label, bool chosen, float h = 22);
    /* A press that is not a page's main one: words, underlined under the mouse. x is its right end with HF_ALIGN_RIGHT. */
    bool Link(float x, float y, const std::string& label, uint32_t align = HF_ALIGN_LEFT);
    /* One of a header's tabs, h high; it adds its width to x. */
    bool Tab(float& x, float h, const std::string& label, bool selected);
    /* A header's mark that can be pressed, x its right end. */
    bool Chip(float x, float y, const std::string& label);
    /* The window's X. */
    bool Close(float x, float y);
    bool Check(float x, float y, bool on, bool some = false);
    void Type(Entry& entry, float x, float y, float w, const char* hint, size_t most);
    void Clip(float x, float y, float w, float h);
    void Unclip();
    /* Pressed since the last frame, or an arrow, page key or Backspace that repeats while it is held. */
    bool KeyPressed(uint32_t key) const { return std::find(keys.begin(), keys.end(), key) != keys.end(); }
    bool Control() const { return held && held(KEY_CONTROL); }
    void Sounds(Tone tone) { sounded = true; sound = tone; }
    /* The wheel, the bar and, for a list without a selection, the keys of a list `total` units long shown in h. */
    void Scrolls(Scroll& scroll, float x, float y, float w, float h, float total, bool byKey = true);

private:
    const HfDraw* d = nullptr;
    float ox = 0, oy = 0, k = 1;
    bool clipped = false;
    float cx = 0, cy = 0, cw = 0, ch = 0;
    std::vector<uint32_t> keys; /* this frame's */
    uint32_t repeating = 0;
    float repeatIn = 0;
    bool sounded = false;
    Tone sound = Tone::Click;

    /* The arrows as pictures, made anew at another size. */
    struct Arrow { symbols::Glyph glyph; HfImage* image = nullptr; };
    Arrow arrows[4];
    int arrowSize = 0;

    float DrawArrow(int which, float x, float y, float size, uint32_t colour, bool draw);
    void TakeKeys(float dt);
    std::string Typed(uint32_t key) const;
};
} // namespace ui
