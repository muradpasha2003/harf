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
 * letters, embedded left-to-right words, and digits that stay left-to-right
 * inside a right-to-left line. It does not implement the full algorithm:
 * there are no explicit embedding codes, no bracket pairing (rule N0), and
 * one paragraph per call. Those are documented in README.md under
 * "What this does not do yet".
 *
 * base_rtl: 1 if the paragraph is right-to-left, 0 for left-to-right.
 */
harf_status harf_reorder(const uint32_t *src, size_t src_len, int base_rtl,
                         uint32_t *dst, size_t dst_cap, size_t *dst_len);

/* Convenience: shape then reorder, the usual pipeline for a display. */
harf_status harf_render(const uint32_t *src, size_t src_len, int base_rtl,
                        uint32_t *dst, size_t dst_cap, size_t *dst_len);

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
