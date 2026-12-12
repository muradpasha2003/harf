/* demo.c - shape and reorder a string, print the code points.
 *
 * Build: cmake -B build && cmake --build build && ./build/harf_demo "مرحبا ESP32"
 */

#include <stdio.h>

#include "harf.h"

int main(int argc, char **argv)
{
    const char *text = argc > 1 ? argv[1] : "لوحة ESP32 جاهزة";
    uint32_t cps[256];
    uint32_t visual[256];
    size_t count = 0;
    size_t visual_len = 0;
    size_t pos = 0;
    size_t len = 0;
    size_t i;
    harf_status status;

    while (text[len] != '\0') {
        len++;
    }
    while (pos < len) {
        uint32_t cp = 0;
        size_t used = harf_utf8_decode(text + pos, len - pos, &cp);
        if (used == 0) {
            printf("invalid UTF-8 at byte %lu\n", (unsigned long)pos);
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
