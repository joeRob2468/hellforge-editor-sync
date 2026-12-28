#include "symbols.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace symbols
{
/* HellForge builds a mod without gdi32's import library, so its functions are looked up. */
struct Gdi
{
    HMODULE dll = LoadLibraryW(L"gdi32.dll");
    template <class F> F* Find(const char* name, F*) const { return dll != nullptr ? (F*)(void*)GetProcAddress(dll, name) : nullptr; }
#define GDI(name) decltype(&::name) name = Find(#name, (decltype(&::name))nullptr)
    GDI(CreateCompatibleDC);
    GDI(CreateFontW);
    GDI(SelectObject);
    GDI(GetGlyphIndicesW);
    GDI(GetGlyphOutlineW);
    GDI(DeleteObject);
    GDI(DeleteDC);
#undef GDI
    bool All() const { return CreateCompatibleDC && CreateFontW && SelectObject && GetGlyphIndicesW && GetGlyphOutlineW && DeleteObject && DeleteDC; }
};

bool Read(uint32_t character, int emPixels, Glyph* out)
{
    static const Gdi gdi;
    if (!gdi.All()) return false;
    HDC dc = gdi.CreateCompatibleDC(nullptr);
    if (dc == nullptr) return false;
    HFONT font = gdi.CreateFontW(-emPixels, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI Symbol");
    HGDIOBJ before = font != nullptr ? gdi.SelectObject(dc, font) : nullptr;
    const wchar_t text[2] = {(wchar_t)character, 0};
    WORD index = 0xFFFF;
    const MAT2 same = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    GLYPHMETRICS m = {};
    DWORD bytes = GDI_ERROR;
    if (before != nullptr && gdi.GetGlyphIndicesW(dc, text, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) == 1 && index != 0xFFFF)
        bytes = gdi.GetGlyphOutlineW(dc, character, GGO_GRAY8_BITMAP, &m, 0, nullptr, &same);
    bool ok = bytes != GDI_ERROR && bytes > 0;
    std::vector<uint8_t> shape(ok ? bytes : 0);
    ok = ok && gdi.GetGlyphOutlineW(dc, character, GGO_GRAY8_BITMAP, &m, bytes, shape.data(), &same) != GDI_ERROR;
    if (before != nullptr) gdi.SelectObject(dc, before);
    if (font != nullptr) gdi.DeleteObject(font);
    gdi.DeleteDC(dc);
    const size_t w = m.gmBlackBoxX, h = m.gmBlackBoxY, pitch = (w + 3) & ~(size_t)3; /* rows end on 4 bytes */
    if (!ok || shape.size() < pitch * h) return false;
    *out = {(int)w, (int)h, m.gmptGlyphOrigin.x, m.gmptGlyphOrigin.y, m.gmCellIncX, std::vector<uint8_t>(w * h * 4, 255)};
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++) out->rgba[(y * w + x) * 4 + 3] = (uint8_t)(shape[y * pitch + x] * 255 / 64); /* 65 greys */
    return true;
}
} // namespace symbols
