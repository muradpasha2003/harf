/* harf.h - Arabic text shaping and bidi for embedded displays.
 *
 * MIT licensed. No dependencies, no dynamic allocation, no floating point.
 * Written for displays that can only paint a code point at a time, which is
 * what LVGL, TFT_eSPI, LovyanGFX and Adafruit_GFX give you.
 */

#ifndef HARF_H
#define HARF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HARF_OK = 0,
    HARF_ERR_BUFFER_TOO_SMALL = -1,
    HARF_ERR_INVALID_UTF8 = -2
} harf_status;

/* Shape Arabic text into Unicode presentation forms (U+FE70..U+FEFF),
 * applying the cursive joining rules and the lam-alef ligatures. Letters that
 * have no presentation form, non-Arabic text, and diacritics are copied
 * through unchanged, so the result is a drop-in replacement string for a
 * renderer that cannot shape text itself.
 *
 * src:      input code points (logical order)
 * dst:      output buffer, dst_cap code points
 * dst_len:  receives the number of code points written (always set when the
 *           return value is HARF_OK or HARF_ERR_BUFFER_TOO_SMALL)
 *
 * The output is never longer than the input: one input code point produces at
 * most one output code point, and a lam-alef pair produces one.
 */
harf_status harf_shape(const uint32_t *src, size_t src_len, uint32_t *dst,
                       size_t dst_cap, size_t *dst_len);

/* UTF-8 convenience wrapper around harf_shape. dst_cap is in bytes. */
harf_status harf_shape_utf8(const char *src, char *dst, size_t dst_cap,
                            size_t *dst_len);

/* Reorder a shaped run into visual order for display.
 *
 * This is the part of UAX #9 that a single-line display needs: right-to-left
 * letters, embedded left-to-right words, digits that stay left-to-right inside
 * a right-to-left line, and bracket pairs resolved by rule N0 and drawn with
 * rule L4's mirror image. It does not implement the full algorithm: there are
 * no explicit embedding codes, the bracket and mirror tables carry a subset of
 * the Unicode files, and there is one paragraph per call. Those are documented
 * in README.md under "What it does not do yet".
 *
 * base_rtl: 1 if the paragraph is right-to-left, 0 for left-to-right.
 */
harf_status harf_reorder(const uint32_t *src, size_t src_len, int base_rtl,
                         uint32_t *dst, size_t dst_cap, size_t *dst_len);

/* Convenience: shape then reorder, the usual pipeline for a display. */
harf_status harf_render(const uint32_t *src, size_t src_len, int base_rtl,
                        uint32_t *dst, size_t dst_cap, size_t *dst_len);

/* ---------- line layout ----------
 *
 * Shaping and ordering above work on one line. A display also has to decide
 * where the lines end, and that decision has to be made before shaping: an
 * Arabic letter takes its form from its neighbours, so a line broken after
 * shaping can cut a joined pair in half and leave a final form at the edge of
 * the screen. harf_layout does breaking, shaping and ordering in one pass.
 */

/* Advance widths for the font you are drawing with, in pixels.
 *
 * advances[] holds one byte per code point in [first, last]; anything outside
 * that range takes fallback. Pass advances = NULL to give every glyph the
 * same advance, which is enough for a fixed-width font or for checking a
 * layout before the real font is wired up. Format characters (ZWSP, ZWNJ,
 * ZWJ, BOM) always take zero.
 *
 * The glyphs harf_layout returns are presentation forms in U+FE70..U+FEFF,
 * so this table normally covers that range. See examples/arduino/HarfWrap for
 * how to fill it from a display library. */
typedef struct {
    uint16_t first;
    uint16_t last;
    const uint8_t *advances;
    uint16_t fallback;
} harf_font_t;

/* One glyph to draw. */
typedef struct {
    uint32_t cp;      /* code point, a presentation form */
    uint16_t advance; /* pixels */
} harf_glyph_t;

/* One laid-out line.
 *
 * Its glyphs are glyphs[first_glyph .. first_glyph + glyph_count), already in
 * visual order: draw them left to right, adding advance to the pen after
 * each, whatever the paragraph direction. width is the sum of the advances.
 * src_start and src_len say which part of the input the line came from. */
typedef struct {
    size_t first_glyph;
    size_t glyph_count;
    size_t src_start;
    size_t src_len;
    int32_t width;
} harf_line_t;

/* Break text into lines that fit max_width pixels, shape and order each line.
 *
 * src:        input code points, logical order, one paragraph
 * base_rtl:   1 for a right-to-left paragraph, 0 for left-to-right
 * font:       advance widths, see harf_font_t
 * max_width:  width available for one line, in pixels
 * glyphs:     output, glyph_cap entries; all lines share this array
 * lines:      output, line_cap entries
 * glyph_len, line_len: receive the number of glyphs and lines written; they
 *             are set on HARF_ERR_BUFFER_TOO_SMALL too, to what fitted
 *
 * Lines are filled greedily: the longest run of words that fits, broken at a
 * space. A word wider than the whole line is broken inside, at a boundary
 * where the letters do not join when there is one, otherwise between two
 * letters, which reshapes the two halves independently. A line never holds
 * more than 256 code points. Spaces at a line break belong to neither line.
 *
 * The stack cost is the same order as harf_render: 1 KB of shaping scratch,
 * which is why a line is capped at 256 code points.
 */
harf_status harf_layout(const uint32_t *src, size_t src_len, int base_rtl,
                        const harf_font_t *font, int32_t max_width,
                        harf_glyph_t *glyphs, size_t glyph_cap,
                        size_t *glyph_len, harf_line_t *lines, size_t line_cap,
                        size_t *line_len);

/* Number of bytes needed for a UTF-8 encoding of one code point, 0 if the
 * code point is not valid. Exposed because callers often need to size a
 * buffer before calling harf_shape_utf8. */
size_t harf_utf8_encode(uint32_t cp, char *dst, size_t dst_cap);

/* Decode one UTF-8 sequence. Returns the number of bytes consumed, 0 on a
 * malformed sequence. */
size_t harf_utf8_decode(const char *src, size_t src_len, uint32_t *cp);

/* Version string, e.g. "0.1.0". */
const char *harf_version(void);

#ifdef __cplusplus
}
#endif

#endif /* HARF_H */
