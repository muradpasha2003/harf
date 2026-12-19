# HarfWrap

Lays out an Arabic string in lines that fit a pixel width, then draws them.

The layout itself is one call to `harf_layout()`, which needs three things you
already have: the text as code points, the width of the area in pixels, and the
advance width of each glyph. What it gives back is a list of lines, each with
its glyphs already shaped and in visual order, ready to draw left to right.

```
harf_layout(codepoints, count, /*base_rtl=*/1, &font, width,
            glyphs, MAX_GLYPHS, &glyph_count,
            lines, MAX_LINES, &line_count);
```

`font` is a `harf_font_t`: a `first`/`last` code point range, one byte of
advance per code point, and a fallback for anything outside the range. The
glyphs you get are presentation forms in U+FE70..U+FEFF, so that is the range
to fill. The sketch fills it in `build_font()` by asking the display for the
width of each code point.

## TFT_eSPI

The sketch does this already when you uncomment `#define HARF_WRAP_TFT_ESPI`.
The two calls it uses, both from `TFT_eSPI.h`:

```cpp
tft.drawChar((uint16_t)cp, x, y);   // draw one code point in the current font
int w = tft.textWidth(utf8);        // advance of one code point, in pixels
```

Set the font with `tft.setTextFont()` or `tft.setFreeFont()` before the first
layout, and use a font that actually has the presentation forms: a VLW font
made from an Arabic font, loaded with `tft.loadFont()`. A stock ASCII font has
none of them, and every advance comes back zero.

`y` is the top of the glyph cell, which is what TFT_eSPI's `drawChar` wants.
The sketch puts 26 pixels between lines; raise it if your font is taller.

## LovyanGFX

Same two calls, on your own `LGFX` instance:

```cpp
lgfx.drawChar((uint16_t)cp, x, y);
int w = lgfx.textWidth(utf8);
```

LovyanGFX applies the current text datum inside `drawChar`, so either set
`setTextDatum(top_left)` or add the offset yourself.

## Adafruit_GFX

Adafruit_GFX's own `drawChar` takes an 8-bit character, so it cannot address
U+FE70..U+FEFF at all: it has no way to reach the presentation forms. The
layout is still the part that was hard, and it does not care what you draw
with. Read the advance out of your `GFXfont` table instead of a display call:

```cpp
uint8_t advance_of(const GFXfont *font, uint32_t cp)
{
  if (cp < font->first || cp > font->last) return 0;
  return font->glyph[cp - font->first].xAdvance;
}
```

and draw the glyphs with your own blitter, or with a fork whose `drawChar`
takes a 16-bit code point. Note that a `GFXfont` built by the Adafruit font
converter only covers the range you gave it, so the font has to be generated
over U+FE70..U+FEFF.

## What it does not do

- No font rasterising and no glyph bitmaps: you bring the font.
- No justification and no kashida. Lines are right-aligned as they are.
- The bidi subset is per line: Arabic runs, Latin runs, digits. Brackets are
  not mirrored, explicit embedding codes are not understood, and a neutral
  character at the edge of a line takes the paragraph direction.
