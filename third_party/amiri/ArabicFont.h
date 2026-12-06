// -----------------------------------------------------------------------------
// ArabicFont.h  --  the bitmap font format used by ArabicGFX
//
// Part of ArabicGFX. MIT licence.
//
// Why a custom format instead of reusing Adafruit's GFXfont?
//
//   GFXfont stores one contiguous block of characters starting at some ASCII
//   code. Arabic needs U+0020..U+007E *and* U+FE70..U+FEFF *and* a handful of
//   codepoints in between - three islands with a 65000-codepoint gap. A
//   contiguous format would waste ~64 kB of flash on empty glyphs.
//
// So this format keeps a sorted table of (codepoint -> glyph) and binary
// searches it. It also supports 4 bits per pixel, which gives 16 levels of
// anti-aliasing. That matters enormously for Arabic: the script is full of
// thin diagonal strokes and single dots, and at 16 px a pure black-and-white
// rendering turns "ب" and "ت" into the same smudge.
//
// Font headers are produced by tools/ttf2arabicfont.py from any TTF/OTF.
// -----------------------------------------------------------------------------
#pragma once

#include <stdint.h>

// ---------------------------------------------------------------------------
// Flash access
//
// On 32-bit chips (ESP32, RP2040, STM32, Teensy) constant data is memory
// mapped and can simply be dereferenced. On AVR and ESP8266 it must go through
// pgm_read_*. These macros hide the difference.
// ---------------------------------------------------------------------------
#if defined(__AVR__) || defined(ESP8266)
  #if defined(__AVR__)
    #include <avr/pgmspace.h>
  #else
    #include <pgmspace.h>
  #endif
  #define AR_PROGMEM PROGMEM
  #define AR_READ8(a)  pgm_read_byte((const void *)(a))
  #define AR_READ16(a) pgm_read_word((const void *)(a))
  #define AR_READ32(a) pgm_read_dword((const void *)(a))
#else
  #define AR_PROGMEM
  #define AR_READ8(a)  (*(const uint8_t *)(a))
  #define AR_READ16(a) (*(const uint16_t *)(a))
  #define AR_READ32(a) (*(const uint32_t *)(a))
#endif

/// One drawable picture.
///
/// All offsets are in pixels and are measured from the pen position, which
/// sits on the BASELINE - the invisible line letters stand on. yOffset is
/// negative for the usual case of ink above the baseline.
struct ArabicGlyph {
  uint32_t bitmapIndex;  ///< byte offset into ArabicFont::bitmap
  uint16_t codepoint;    ///< Unicode value, table is sorted by this
  uint8_t  width;        ///< ink width in pixels
  uint8_t  height;       ///< ink height in pixels
  int8_t   xOffset;      ///< pen x  ->  left edge of the ink
  int8_t   yOffset;      ///< baseline -> top edge of the ink (usually negative)
  uint8_t  xAdvance;     ///< how far the pen moves. 0 for diacritics.
  uint8_t  reserved;     ///< keeps the struct a tidy 12 bytes
};

/// A complete font.
///
/// Only `bitmap` and `glyphs` are large; both are declared AR_PROGMEM by the
/// generator. The struct itself is a couple of dozen bytes and stays in normal
/// memory so that reading it never needs pgm_read_ptr.
struct ArabicFont {
  const uint8_t     *bitmap;      ///< packed pixel data for every glyph
  const ArabicGlyph *glyphs;      ///< sorted by codepoint
  uint16_t           glyphCount;
  uint8_t            bpp;         ///< 1 = crisp and small, 4 = anti-aliased
  uint8_t            yAdvance;    ///< recommended distance between baselines
  int8_t             ascender;    ///< pixels from the top of a line to the baseline
  int8_t             descender;   ///< pixels below the baseline (positive)
  uint16_t           fallback;    ///< glyph drawn for anything missing, e.g. '?'
  const char        *name;
};

// ---------------------------------------------------------------------------
// Lookup
// ---------------------------------------------------------------------------

/// Copy the glyph for `cp` into `out`.
///
/// If the exact shape is missing, the letter's isolated form is tried, then
/// the plain base letter, then the font's fallback glyph. A missing medial
/// shape then shows up as a slightly disconnected letter rather than a hole.
///
/// @return true if anything at all was found.
bool arGetGlyph(const ArabicFont *font, uint16_t cp, ArabicGlyph *out);

/// Coverage test that does not walk the fallback chain.
bool arHasGlyph(const ArabicFont *font, uint16_t cp);

/// Alpha of one pixel of a glyph, always normalised to 0..15
/// (0 = background, 15 = full ink) whatever the font's bpp is.
static inline uint8_t arGlyphAlpha(const ArabicFont *font, const ArabicGlyph *g,
                                   uint8_t col, uint8_t row) {
  const uint32_t index = (uint32_t)row * g->width + col;
  if (font->bpp == 4) {
    const uint8_t byte = AR_READ8(font->bitmap + g->bitmapIndex + (index >> 1));
    return (index & 1) ? (uint8_t)(byte & 0x0F) : (uint8_t)(byte >> 4);
  }
  // bpp == 1: one bit per pixel, most significant bit first, no row padding
  const uint8_t byte = AR_READ8(font->bitmap + g->bitmapIndex + (index >> 3));
  return (byte & (0x80 >> (index & 7))) ? 15 : 0;
}

/// Blend a foreground colour into a background colour in RGB565 space.
/// `alpha` is 0..15. Used for anti-aliased text when the background colour is
/// known; a display cannot be read back, so the caller has to tell us.
static inline uint16_t arBlend565(uint16_t fg, uint16_t bg, uint8_t alpha) {
  if (alpha >= 15) return fg;
  if (alpha == 0) return bg;
  const uint8_t a = (uint8_t)(alpha + (alpha >> 3));   // 0..15 -> 0..16
  const uint8_t ia = (uint8_t)(16 - a);

  const uint8_t fr = (uint8_t)(fg >> 11), fgn = (uint8_t)((fg >> 5) & 0x3F), fb = (uint8_t)(fg & 0x1F);
  const uint8_t br = (uint8_t)(bg >> 11), bgn = (uint8_t)((bg >> 5) & 0x3F), bb = (uint8_t)(bg & 0x1F);

  const uint8_t r = (uint8_t)((fr * a + br * ia) >> 4);
  const uint8_t g = (uint8_t)((fgn * a + bgn * ia) >> 4);
  const uint8_t b = (uint8_t)((fb * a + bb * ia) >> 4);
  return (uint16_t)((r << 11) | (g << 5) | b);
}
