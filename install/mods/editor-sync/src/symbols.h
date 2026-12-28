/* The arrows, which the game's font lacks. The F8 editor takes them from Windows' Segoe UI Symbol, and so does this; the
 * overlay has no such font, so they are drawn as pictures. */
#pragma once
#include <stdint.h>
#include <vector>

namespace symbols
{
/* A character at one size, in pixels: its picture (white, alpha the shape), where that sits from the pen on the
 * baseline (y up), and how far the pen goes on. */
struct Glyph { int width = 0, height = 0, left = 0, top = 0, advance = 0; std::vector<uint8_t> rgba; };

bool Read(uint32_t character, int emPixels, Glyph* out);
} // namespace symbols
