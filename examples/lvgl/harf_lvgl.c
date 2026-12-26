/* harf_lvgl.c - Arabic text in LVGL, laid out by harf.
 *
 * LVGL 9 can shape Arabic on its own when LV_USE_ARABIC_PERSIAN_CHARS is on,
 * but that path shapes the whole string and then breaks it, so a line edge can
 * land inside a join and leave a final form at the edge of the box. This hands
 * the breaking to harf_layout(), which breaks first and shapes each line on
 * its own, and then draws the glyphs it returns: one lv_draw_character() per
 * code point, at the x the layout gives, adding each advance to the pen.
 *
 * The font has to carry the Arabic presentation forms (U+FE70..U+FEFF). LVGL's
 * built-in fonts do not. Build one from a font that does, for example:
 *
 *   lv_font_conv --font NotoNaskhArabic-Regular.ttf \
 *     -r 0x20-0x7F -r 0x0600-0x06FF -r 0xFE70-0xFEFF \
 *     --size 20 --bpp 4 --format lvgl -o noto_naskh_20.c
 *
 * Then pass that font to harf_lvgl_label_create(). A glyph the font does not
 * have measures zero and is skipped, so a Latin-only font draws nothing rather
 * than drawing the wrong thing.
 */

#include <string.h>

#include "lvgl.h"
#include "harf.h"

#define HARF_LVGL_MAX_LINES 32
#define HARF_LVGL_MAX_GLYPHS 512

/* Advance table for the presentation forms: 144 bytes of RAM, filled from the
 * LVGL font when the widget is created. Everything outside the range (spaces,
 * digits, Latin) falls back to one measured advance. */
static uint8_t advances[0xFEFF - 0xFE70 + 1];
static harf_font_t harf_font;

static uint8_t measure(const lv_font_t *font, uint32_t cp)
{
    lv_font_glyph_dsc_t dsc;

    if (font == NULL) {
        return 0;
    }
    if (!lv_font_get_glyph_dsc(font, &dsc, cp, 0)) {
        return 0;
    }
    /* adv_w is in 1/16 px. Round to the nearest pixel: harf works in whole
     * pixels, and rounding here rather than truncating keeps a line from
     * ending a pixel short of the box. The table is 8 bits wide because a
     * display this is for has no glyph wider than 255 px. */
    if (((dsc.adv_w + 8) >> 4) > 255) {
        return 255;
    }
    return (uint8_t)((dsc.adv_w + 8) >> 4);
}

static void build_font(const lv_font_t *font, uint16_t fallback)
{
    uint32_t cp;

    for (cp = 0xFE70; cp <= 0xFEFF; cp++) {
        advances[cp - 0xFE70] = measure(font, cp);
    }
    harf_font.first = 0xFE70;
    harf_font.last = 0xFEFF;
    harf_font.advances = advances;
    harf_font.fallback = fallback;
}

/* harf_utf8_decode returns 0 at the end of the string and on a malformed byte,
 * so a bad byte stops the layout rather than being drawn as a replacement. */
static size_t to_codepoints(const char *utf8, uint32_t *out, size_t cap)
{
    size_t len = 0;
    size_t pos = 0;

    while (utf8[pos] != '\0' && len < cap) {
        uint32_t cp = 0;
        size_t used = harf_utf8_decode(utf8 + pos, strlen(utf8 + pos), &cp);

        if (used == 0) {
            break;
        }
        out[len++] = cp;
        pos += used;
    }
    return len;
}

static void draw_event_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t box;
    lv_draw_label_dsc_t dsc;
    const lv_font_t *font;
    const char *text;
    uint32_t cps[HARF_LVGL_MAX_GLYPHS];
    harf_glyph_t glyphs[HARF_LVGL_MAX_GLYPHS];
    harf_line_t lines[HARF_LVGL_MAX_LINES];
    size_t cp_len;
    size_t glyph_len = 0;
    size_t line_len = 0;
    size_t i;
    size_t g = 0;
    int32_t line_height;

    text = lv_label_get_text(obj);
    if (text == NULL || text[0] == '\0') {
        return;
    }
    font = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
    lv_obj_get_coords(obj, &box);

    build_font(font, measure(font, ' '));
    cp_len = to_codepoints(text, cps, HARF_LVGL_MAX_GLYPHS);
    if (cp_len == 0) {
        return;
    }
    if (harf_layout(cps, cp_len, 1, &harf_font, lv_area_get_width(&box),
                    glyphs, HARF_LVGL_MAX_GLYPHS, &glyph_len,
                    lines, HARF_LVGL_MAX_LINES, &line_len) != HARF_OK) {
        return;
    }

    lv_draw_label_dsc_init(&dsc);
    dsc.base.layer = layer;
    dsc.font = font;
    dsc.color = lv_obj_get_style_text_color(obj, LV_PART_MAIN);
    dsc.opa = lv_obj_get_style_text_opa(obj, LV_PART_MAIN);
    line_height = lv_font_get_line_height(font);

    for (i = 0; i < line_len; i++) {
        lv_point_t pen;

        pen.x = box.x1;
        pen.y = box.y1 + (int32_t)i * line_height;
        for (g = 0; g < lines[i].glyph_count; g++) {
            const harf_glyph_t *glyph = &glyphs[lines[i].first_glyph + g];

            /* A glyph the font has no form for measures zero: skip it rather
             * than drawing a box. */
            if (glyph->advance != 0) {
                lv_draw_character(layer, &dsc, &pen, glyph->cp);
            }
            pen.x += glyph->advance;
        }
    }
}

/* Create a label that draws its text with harf. The object is as wide as its
 * parent and as tall as its lines; give it a height in the usual LVGL way and
 * the layout uses that width for breaking. */
lv_obj_t *harf_lvgl_label_create(lv_obj_t *parent, const char *text,
                                 const lv_font_t *font)
{
    lv_obj_t *obj = lv_label_create(parent);

    lv_label_set_text(obj, text);
    if (font != NULL) {
        lv_obj_set_style_text_font(obj, font, LV_PART_MAIN);
    }
    lv_obj_set_width(obj, LV_PCT(100));
    lv_obj_add_flag(obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(obj, draw_event_cb, LV_EVENT_DRAW_MAIN, NULL);
    return obj;
}
