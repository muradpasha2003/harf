/* demo.c - shape and reorder a string, print the code points.
 *
 * Build: cmake -B build && cmake --build build
 *   ./build/harf_demo "مرحبا ESP32"
 *   ./build/harf_demo "مرحبا ESP32" 120     (lay out for a 120 pixel wide area)
 *
 * With a width, the text is broken into lines first and each line is printed
 * in visual order, which is what a display would draw. Advances are a fixed
 * 8 pixels here; a real font passes its own table to harf_layout.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "harf.h"

int main(int argc, char **argv)
{
    const char *text = argc > 1 ? argv[1] : "لوحة ESP32 جاهزة";
    uint32_t cps[256];
    uint32_t visual[256];
    size_t count = 0;
    size_t visual_len = 0;
    size_t pos = 0;
    size_t len;
    size_t i;
    harf_status status;

    len = strlen(text);
    while (pos < len) {
        uint32_t cp = 0;
        size_t used = harf_utf8_decode(text + pos, len - pos, &cp);
        if (used == 0) {
            printf("invalid UTF-8 at byte %lu\n", (unsigned long)pos);
            return 1;
        }
        if (count >= sizeof(cps) / sizeof(cps[0])) {
            printf("text too long for this demo\n");
            return 1;
        }
        cps[count++] = cp;
        pos += used;
    }

    printf("input   :");
    for (i = 0; i < count; i++) {
        printf(" %04X", cps[i]);
    }
    printf("\n");

    if (argc > 2) {
        harf_font_t font;
        harf_glyph_t glyphs[512];
        harf_line_t lines[16];
        size_t glyph_len = 0;
        size_t line_len = 0;
        int32_t width = (int32_t)atoi(argv[2]);

        font.first = 0;
        font.last = 0;
        font.advances = NULL;
        font.fallback = 8;

        status = harf_layout(cps, count, 1, &font, width, glyphs,
                             sizeof(glyphs) / sizeof(glyphs[0]), &glyph_len,
                             lines, sizeof(lines) / sizeof(lines[0]), &line_len);
        if (status != HARF_OK) {
            printf("harf_layout failed: %d\n", (int)status);
            return 1;
        }

        printf("%d lines in %d pixels, %d glyphs\n", (int)line_len, (int)width,
               (int)glyph_len);
        for (i = 0; i < line_len; i++) {
            size_t k;

            printf("line %2d: %4d px, source %lu+%lu:", (int)i,
                   (int)lines[i].width, (unsigned long)lines[i].src_start,
                   (unsigned long)lines[i].src_len);
            for (k = 0; k < lines[i].glyph_count; k++) {
                printf(" %04X", glyphs[lines[i].first_glyph + k].cp);
            }
            printf("\n");
        }
        return 0;
    }

    status = harf_render(cps, count, 1, visual, 256, &visual_len);
    if (status != HARF_OK) {
        printf("harf_render failed: %d\n", (int)status);
        return 1;
    }

    printf("visual  :");
    for (i = 0; i < visual_len; i++) {
        printf(" %04X", visual[i]);
    }
    printf("\n");

    return 0;
}
