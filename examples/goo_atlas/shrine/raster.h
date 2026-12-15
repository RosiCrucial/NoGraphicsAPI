#pragma once

namespace goo_text {
// Look in the requested face first. Foil fixes the fallback order in both
// packages. The native host can open a system face if a pack is absent.
template<class Fonts>
inline unsigned resolve(Fonts& fonts, FT_Face& face, unsigned cp) {
    unsigned index = FT_Get_Char_Index(face, cp);
    for (int i = 0; !index && i < foil_input::fallbackCount; ++i) {
        FT_Face candidate = fonts.fallback_face(i);
        if (candidate && (index = FT_Get_Char_Index(candidate, cp))) face = candidate;
    }
    return index;
}

inline bool load(FT_Face face, int pixels, unsigned index) {
    return !FT_Set_Pixel_Sizes(face, 0, pixels) && !FT_Load_Glyph(face, index, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP);
}

inline bool render(FT_GlyphSlot slot, Glyph& g) {
    if (FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL)) return false;
    g.advance = float(slot->linearHoriAdvance) / 65536.f;
    g.left = slot->bitmap_left;
    g.top = slot->bitmap_top;
    g.w = int(slot->bitmap.width);
    g.h = int(slot->bitmap.rows);
    g.ready = true;
    return true;
}

// A one-pixel transparent border keeps linear filtering inside this glyph.
inline void mask(const FT_Bitmap& bitmap, unsigned char* dst) {
    const unsigned stride = bitmap.width + 2;
    memset(dst, 0, stride * (bitmap.rows + 2));
    for (unsigned y = 0; y < bitmap.rows; ++y)
        memcpy(dst + (y + 1) * stride + 1, bitmap.buffer + y * bitmap.pitch, bitmap.width);
}
}
