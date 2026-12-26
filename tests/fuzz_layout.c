/* fuzz_layout.c - throw random Arabic at harf_layout and check what must
 * always hold, whatever the input and whatever the width.
 *
 *   ./harf_fuzz [iterations]      (default 20000)
 *
 * Build it with the sanitizers on when you change the layout code:
 *
 *   gcc -std=c99 -g -fsanitize=address,undefined -Isrc \
 *       -o harf_fuzz src/harf.c src/harf_tables.c tests/fuzz_layout.c
 *
 * It found two real bugs while the layout was being written: a line that
 * started with a mark when a space was followed by one, and a break that could
 * land between a lam and an alef when a word had to be split.
 *
 * The invariants, each of which a wrong implementation breaks:
 *
 *  1. Lines cover the text in order: no empty line, no overlap, nothing past
 *     the end, and a source range inside the input.
 *  2. width is the sum of the advances of the line's own glyphs.
 *  3. No line starts with a mark, unless the text itself does: a mark belongs
 *     to the letter before it.
 *  4. No break falls between a lam and an alef: they are one glyph.
 *  5. The layout always terminates with HARF_OK for a big enough buffer, and
 *     with HARF_ERR_BUFFER_TOO_SMALL, never a crash, for a small one.
 */

#include <stdio.h>
#include <stdlib.h>

#include "harf.h"

static const uint32_t alphabet[] = {
    0x0628, 0x062A, 0x064A, 0x0645, 0x0644, 0x0627, 0x0648, 0x0631, 0x062F,
    0x0633, 0x0639, 0x0647, 0x0629, 0x0649, 0x0621, 0x064E, 0x0650, 0x0020,
    0x200B, 0x200C, 0x200D, 0x0031, 0x0032, 0x002C, 0x0041, 0x0042, 0x00A0,
    0x060C, 0x0640,
    /* brackets, so the N0 pairing and the L4 mirroring are fuzzed too: an
     * unmatched or nested pair must not move a line or lose a character. */
    0x0028, 0x0029, 0x005B, 0x005D, 0x007B, 0x007D, 0x00AB, 0x00BB
};
#define ALPHABET_LEN (sizeof(alphabet) / sizeof(alphabet[0]))
#define MAX_INPUT 40

static uint32_t state = 12345u;

static uint32_t next_random(void)
{
    state = state * 1103515245u + 12345u;
    return state >> 8;
}

static int check(size_t iteration)
{
    uint32_t src[MAX_INPUT];
    uint8_t advances[4];
    harf_font_t font;
    harf_glyph_t glyphs[256];
    harf_line_t lines[64];
    size_t glyph_len = 0;
    size_t line_len = 0;
    size_t len = next_random() % MAX_INPUT;
    size_t covered = 0;
    size_t i;
    int32_t max_width = (int32_t)(next_random() % 210) - 10;

    for (i = 0; i < len; i++) {
        src[i] = alphabet[next_random() % ALPHABET_LEN];
    }
    for (i = 0; i < sizeof(advances); i++) {
        advances[i] = (uint8_t)(next_random() % 20);
    }
    font.first = 0x0620;
    font.last = 0x0630;
    font.advances = (next_random() % 2) ? advances : NULL;
    font.fallback = (uint16_t)(next_random() % 20);

    if (harf_layout(src, len, (int)(next_random() % 2), &font, max_width, glyphs,
                    sizeof(glyphs) / sizeof(glyphs[0]), &glyph_len, lines,
                    sizeof(lines) / sizeof(lines[0]), &line_len) != HARF_OK) {
        printf("iteration %lu: layout failed\n", (unsigned long)iteration);
        return 0;
    }

    for (i = 0; i < line_len; i++) {
        int32_t sum = 0;
        size_t k;

        if (lines[i].src_len == 0 || lines[i].src_start < covered ||
            lines[i].src_start + lines[i].src_len > len) {
            printf("iteration %lu: line %lu covers a bad range\n",
                   (unsigned long)iteration, (unsigned long)i);
            return 0;
        }
        if (lines[i].first_glyph + lines[i].glyph_count > glyph_len) {
            printf("iteration %lu: glyph range outside the array\n",
                   (unsigned long)iteration);
            return 0;
        }
        covered = lines[i].src_start + lines[i].src_len;

        for (k = 0; k < lines[i].glyph_count; k++) {
            sum += glyphs[lines[i].first_glyph + k].advance;
        }
        if (sum != lines[i].width) {
            printf("iteration %lu: width is not the sum of the advances\n",
                   (unsigned long)iteration);
            return 0;
        }
        if (lines[i].src_start > 0 &&
            (src[lines[i].src_start] == 0x064E || src[lines[i].src_start] == 0x0650)) {
            printf("iteration %lu: line starts with a mark\n",
                   (unsigned long)iteration);
            return 0;
        }
        if (covered < len && src[covered - 1] == 0x0644 && src[covered] == 0x0627) {
            printf("iteration %lu: lam-alef split across a line\n",
                   (unsigned long)iteration);
            return 0;
        }
    }

    /* A buffer that is too small must be reported, not overflowed. Text that
     * is nothing but spaces has no lines, and that is not an error. */
    if (line_len > 0) {
        harf_status status = harf_layout(src, len, 1, &font, max_width, glyphs,
                                         0, &glyph_len, lines, 0, &line_len);
        if (status != HARF_ERR_BUFFER_TOO_SMALL) {
            printf("iteration %lu: a zero-sized output was accepted\n",
                   (unsigned long)iteration);
            return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    long iterations = argc > 1 ? atol(argv[1]) : 20000;
    long i;

    for (i = 0; i < iterations; i++) {
        if (!check((size_t)i)) {
            return 1;
        }
    }
    printf("fuzz: %ld random layouts, every invariant held\n", iterations);
    return 0;
}
