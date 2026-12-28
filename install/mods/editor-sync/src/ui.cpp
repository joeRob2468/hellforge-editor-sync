#include "ui.h"
#include <math.h>
#include <algorithm>

namespace ui
{
constexpr uint32_t KEY_PAD_0 = 0x60, KEY_COMMA = 0xBC, KEY_MINUS = 0xBD, KEY_PERIOD = 0xBE;
constexpr float REPEAT_AFTER = 0.4f, REPEAT_EVERY = 0.05f;

static char CharOf(uint32_t key)
{
    if (key >= 'A' && key <= 'Z') return (char)(key - 'A' + 'a');
    if (key >= '0' && key <= '9') return (char)key;
    if (key >= KEY_PAD_0 && key < KEY_PAD_0 + 10) return (char)('0' + key - KEY_PAD_0);
    return key == KEY_SPACE ? ' ' : key == KEY_COMMA ? ',' : key == KEY_MINUS ? '-' : key == KEY_PERIOD ? '.' : '\0';
}

void Ui::Begin(const HfDraw& draw, const HfInput& input, const Theme& look, float w, float h, float dt)
{
    d = &draw;
    in = &input;
    theme = look;
    k = std::min({look.scale > 0 ? look.scale : 1.0f, draw.width / (w + 24), draw.height / (h + 24)});
    ox = (draw.width - w * k) / 2;
    oy = (draw.height - h * k) / 2;
    clipped = false;
    TakeKeys(dt);
}

/* The overlay tells of a key once, however long it is held, so the repeats are made here. */
void Ui::TakeKeys(float dt)
{
    keys.assign(in->keys, in->keys + std::min(in->key_count, 16u));
    for (uint32_t key : keys)
        if (key == KEY_UP || key == KEY_DOWN || key == KEY_PAGE_UP || key == KEY_PAGE_DOWN || key == KEY_BACK) { repeating = key; repeatIn = REPEAT_AFTER + dt; }
    if (repeating == 0) return;
    if (!held || !held(repeating)) { repeating = 0; return; }
    if ((repeatIn -= dt) > 0) return;
    repeatIn = REPEAT_EVERY;
    keys.push_back(repeating);
}

std::string Ui::Typed(uint32_t key) const { return textOf ? textOf(key) : std::string(1, CharOf(key)); }

bool Ui::TakeSound(Tone* tone)
{
    bool any = sounded;
    *tone = sound;
    sounded = false;
    return any;
}

float Ui::Text(float x, float y, const std::string& s, float size, uint32_t colour, uint32_t align, uint32_t face)
{
    return d->text(ox + x * k, oy + y * k, s.c_str(), size * k, face, align, colour) / k;
}

float Ui::Width(const std::string& s, float size, uint32_t face) const { return d->text_width(s.c_str(), size * k, face) / k; }

float Ui::DrawArrow(int which, float x, float y, float size, uint32_t colour, bool draw)
{
    const float unit = 1 / d->pixels; /* one pixel in screen units */
    const int em = (int)lroundf(size * k * d->pixels);
    if (em != arrowSize)
    {
        arrowSize = em;
        for (int i = 0; i < 4; i++)
        {
            if (arrows[i].image != nullptr) d->image_free(arrows[i].image);
            arrows[i] = Arrow();
            symbols::Glyph& g = arrows[i].glyph;
            if (symbolOf && symbolOf(0x2190u + (uint32_t)i, em, &g)) arrows[i].image = d->image_create((uint32_t)g.width, (uint32_t)g.height, g.rgba.data());
        }
    }
    const Arrow& a = arrows[which];
    if (a.image == nullptr) return 0;
    if (draw)
    {
        /* on whole pixels, or it blurs; the text beside it is centred on its capitals, 0.7 em high */
        const float left = (roundf((ox + x * k) * d->pixels) + (float)a.glyph.left) * unit, base = roundf((oy + (y + size * 0.35f) * k) * d->pixels) * unit;
        const HfRect box = {left, base - (float)a.glyph.top * unit, left + (float)a.glyph.width * unit, base + (float)(a.glyph.height - a.glyph.top) * unit};
        d->image(a.image, &box, nullptr, colour);
    }
    return (float)a.glyph.advance * unit / k;
}

float Ui::Keys(float x, float y, const std::string& s, float size, uint32_t colour, bool draw)
{
    const float from = x;
    for (size_t at = 0; at < s.size();)
    {
        const size_t arrow = std::min(s.find("\xE2\x86", at), s.size());
        const std::string words = s.substr(at, arrow - at);
        if (!words.empty()) x += draw ? Text(x, y, words, size, colour) : Width(words, size);
        if (arrow + 2 < s.size()) x += DrawArrow((unsigned char)s[arrow + 2] & 3, x, y, size, colour, draw);
        at = arrow + 3;
    }
    return x - from;
}

void Ui::Cell(float x, float y, float w, const std::string& s, uint32_t colour, float size)
{
    d->clip_push(ox + x * k, oy + (y - ROW / 2) * k, ox + (x + w) * k, oy + (y + ROW / 2) * k);
    Text(x, y, s, size, colour);
    d->clip_pop();
}

void Ui::Box(float x, float y, float w, float h, uint32_t fill, uint32_t outline)
{
    d->rect(ox + x * k, oy + y * k, ox + (x + w) * k, oy + (y + h) * k, fill, outline, outline ? 1.0f : 0.0f);
}

bool Ui::Over(float x, float y, float w, float h) const
{
    float mx = (in->x - ox) / k, my = (in->y - oy) / k;
    if (clipped && !(mx >= cx && mx < cx + cw && my >= cy && my < cy + ch)) return false; /* scrolled out of sight takes no press */
    return mx >= x && mx < x + w && my >= y && my < y + h;
}

bool Ui::Clicked(float x, float y, float w, float h, Tone tone)
{
    if (!Over(x, y, w, h) || !(in->pressed & HF_MOUSE_LEFT)) return false;
    sounded = true;
    sound = tone;
    return true;
}

bool Ui::Button(float x, float y, float w, const std::string& label, Style style, float h)
{
    bool over = style != Style::Disabled && Over(x, y, w, h);
    uint32_t fill = over ? theme.hover : theme.panel, colour = theme.text, edge = theme.line;
    if (style == Style::Primary) { fill = over ? 0xFF5CD6FF : theme.gold; colour = theme.inverse; edge = theme.gold; }
    else if (style == Style::Danger) { fill = over ? Wash(theme.error, 48) : theme.panel; colour = edge = theme.error; }
    else if (style == Style::Disabled) colour = theme.faint;
    Box(x, y, w, h, fill, edge);
    Title(x + w / 2, y + h / 2, label, LABEL, colour, HF_ALIGN_CENTRE);
    return style != Style::Disabled && Clicked(x, y, w, h);
}

bool Ui::Pick(float x, float y, float w, const std::string& label, bool chosen, float h)
{
    Box(x, y, w, h, chosen ? theme.gold : Over(x, y, w, h) ? theme.hover : theme.panel, chosen ? theme.gold : theme.line);
    Title(x + w / 2, y + h / 2, label, TINY, chosen ? theme.inverse : theme.dim, HF_ALIGN_CENTRE);
    return Clicked(x, y, w, h);
}

bool Ui::Check(float x, float y, bool on, bool some)
{
    Box(x, y, 16, 16, theme.header, on || some ? theme.gold : theme.line);
    if (on) Box(x + 3, y + 3, 10, 10, theme.gold);
    else if (some) Box(x + 3, y + 7, 10, 3, theme.gold);
    return Clicked(x - 6, y - 6, 28, 28);
}

bool Ui::Tab(float& x, float h, const std::string& label, bool selected)
{
    const float w = Width(label, LABEL, HF_FACE_TITLE) + 22, left = x;
    if (selected) { Box(left, h - 3, w, 3, theme.gold); Box(left, 8, w, h - 11, Wash(theme.gold, 26)); }
    else if (Over(left, 6, w, h - 6)) Box(left, 8, w, h - 11, theme.hover);
    Title(left + 11, h / 2 + 1, label, LABEL, selected ? theme.gold : theme.dim);
    x += w + 2;
    return Clicked(left, 6, w, h - 6);
}

bool Ui::Chip(float x, float y, const std::string& label)
{
    const float w = Width(label, TINY, HF_FACE_TITLE) + 14, left = x - w;
    Box(left, y - 10, w, 20, Wash(theme.gold, 26), Over(left - 4, y - 14, w + 8, 28) ? theme.gold : NONE);
    Title(left + 7, y, label, TINY, theme.gold);
    return Clicked(left - 4, y - 14, w + 8, 28);
}

bool Ui::Close(float x, float y)
{
    bool over = Over(x, y, 36, 34);
    Box(x, y, 36, 34, over ? Wash(theme.error, 48) : theme.panel, over ? theme.error : theme.line);
    Text(x + 18, y + 17, "\xC3\x97", 24, over ? theme.error : theme.dim, HF_ALIGN_CENTRE);
    return Clicked(x, y, 36, 34, Tone::Back);
}

bool Ui::Link(float x, float y, const std::string& label, uint32_t align)
{
    float w = Width(label, TINY, HF_FACE_TITLE), left = align == HF_ALIGN_RIGHT ? x - w : x;
    bool over = Over(left - 6, y - 13, w + 12, 26);
    Title(left, y, label, TINY, over ? theme.gold : theme.dim);
    if (over) Box(left, y + 9, w, 1, theme.gold);
    return Clicked(left - 6, y - 13, w + 12, 26);
}

static void EraseLast(std::string* text)
{
    while (!text->empty() && ((unsigned char)text->back() & 0xC0) == 0x80) text->pop_back();
    if (!text->empty()) text->pop_back();
}

void Ui::Type(Entry& entry, float x, float y, float w, const char* hint, size_t most)
{
    if (in->pressed & HF_MOUSE_LEFT) entry.focus = Over(x, y, w, BUTTON);
    for (size_t i = 0; entry.focus && i < keys.size(); i++)
    {
        std::string typed = Typed(keys[i]);
        const bool types = !typed.empty() && (unsigned char)typed[0] >= 0x20;
        if (keys[i] == KEY_RETURN) entry.focus = false;
        else if (keys[i] == KEY_BACK) EraseLast(&entry.text);
        else if (keys[i] == KEY_DELETE) entry.text.clear();
        else if (types && entry.text.size() + typed.size() <= most) entry.text += typed;
    }
    Box(x, y, w, BUTTON, theme.header, entry.focus ? theme.gold : theme.line);
    bool empty = entry.text.empty();
    Cell(x + 10, y + BUTTON / 2, w - 20, empty && !entry.focus ? hint : entry.text, empty ? theme.faint : theme.text, empty ? SMALL : LABEL);
    if (entry.focus) Box(x + 11 + std::min(Width(entry.text, LABEL), w - 22), y + 8, 1.5f, BUTTON - 16, theme.gold);
}

void Ui::Clip(float x, float y, float w, float h)
{
    d->clip_push(ox + x * k, oy + y * k, ox + (x + w) * k, oy + (y + h) * k);
    clipped = true;
    cx = x; cy = y; cw = w; ch = h;
}

void Ui::Unclip()
{
    d->clip_pop();
    clipped = false;
}

void Ui::Scrolls(Scroll& scroll, float x, float y, float w, float h, float total, bool byKey)
{
    float most = std::max(0.0f, total - h), bar = std::max(30.0f, total > 0 ? h * h / total : h), way = h - bar, my = (in->y - oy) / k;
    if (Over(x, y, w, h)) scroll.at -= in->wheel * ROW * 3;
    if (byKey) scroll.at += ((float)KeyPressed(KEY_DOWN) - (float)KeyPressed(KEY_UP)) * ROW + ((float)KeyPressed(KEY_PAGE_DOWN) - (float)KeyPressed(KEY_PAGE_UP)) * (h - ROW);
    if (byKey && KeyPressed(KEY_HOME)) scroll.at = 0;
    if (byKey && KeyPressed(KEY_END)) scroll.at = most;
    if (!(in->down & HF_MOUSE_LEFT)) scroll.held = false;
    float top = most > 0 ? y + way * std::clamp(scroll.at / most, 0.0f, 1.0f) : y;
    if (most > 0 && (in->pressed & HF_MOUSE_LEFT) && Over(x + w - 14, y, 14, h))
    {
        scroll.held = true;
        scroll.grab = my >= top && my < top + bar ? my - top : bar / 2; /* beside the handle: it jumps there */
    }
    if (scroll.held && way > 0) scroll.at = (my - scroll.grab - y) / way * most;
    scroll.at = std::clamp(scroll.at, 0.0f, most);
    if (most <= 0) return;
    top = y + way * scroll.at / most;
    Box(x + w - 9, top, 5, bar, scroll.held || Over(x + w - 14, top, 14, bar) ? theme.dim : theme.line);
}
} // namespace ui
