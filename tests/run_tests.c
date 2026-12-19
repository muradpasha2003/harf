/* run_tests.c - corpus runner for harf. No test framework, no dependencies.
 *
 * Reads the corpus files given on the command line:
 *   run_tests <corpus-dir>
 *
 * shaping.tsv:  input codepoints (hex, space separated) TAB expected codepoints
 * bidi.tsv:     base direction (0/1) TAB input codepoints TAB expected codepoints
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "harf.h"

#define MAX_CPS 512

static int parse_hex_list(const char *text, uint32_t *out, size_t cap, size_t *len)
{
    size_t count = 0;
    const char *cursor = text;

    while (*cursor != '\0' && *cursor != '\n' && *cursor != '\r') {
        char *end = NULL;
        unsigned long value;

        while (*cursor == ' ' || *cursor == '\t') {
            cursor++;
        }
        if (*cursor == '\0' || *cursor == '\n' || *cursor == '\r') {
            break;
        }
        value = strtoul(cursor, &end, 16);
        if (end == cursor || count >= cap) {
            return 0;
        }
        out[count++] = (uint32_t)value;
        cursor = end;
    }
    *len = count;
    return 1;
}

static void print_cps(const char *label, const uint32_t *cps, size_t len)
{
    size_t i;
    printf("  %s:", label);
    for (i = 0; i < len; i++) {
        printf(" %04X", cps[i]);
    }
    printf("\n");
}

static int run_shaping(const char *path)
{
    FILE *file = fopen(path, "r");
    char line[4096];
    int total = 0;
    int failed = 0;

    if (file == NULL) {
        printf("cannot open %s\n", path);
        return -1;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        char *tab;
        uint32_t input[MAX_CPS];
        uint32_t expected[MAX_CPS];
        uint32_t actual[MAX_CPS];
        size_t input_len = 0;
        size_t expected_len = 0;
        size_t actual_len = 0;
        harf_status status;

        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        tab = strchr(line, '\t');
        if (tab == NULL) {
            continue;
        }
        *tab = '\0';
        if (!parse_hex_list(line, input, MAX_CPS, &input_len) ||
            !parse_hex_list(tab + 1, expected, MAX_CPS, &expected_len)) {
            printf("malformed line: %s\n", line);
            failed++;
            continue;
        }

        total++;
        status = harf_shape(input, input_len, actual, MAX_CPS, &actual_len);
        if (status != HARF_OK) {
            printf("FAIL (status %d)\n", (int)status);
            print_cps("input   ", input, input_len);
            failed++;
            continue;
        }
        if (actual_len != expected_len ||
            memcmp(actual, expected, expected_len * sizeof(uint32_t)) != 0) {
            printf("FAIL shaping\n");
            print_cps("input   ", input, input_len);
            print_cps("expected", expected, expected_len);
            print_cps("actual  ", actual, actual_len);
            failed++;
        }
    }

    fclose(file);
    printf("shaping: %d cases, %d failed\n", total, failed);
    return failed;
}

static int run_bidi(const char *path)
{
    FILE *file = fopen(path, "r");
    char line[4096];
    int total = 0;
    int failed = 0;

    if (file == NULL) {
        printf("cannot open %s\n", path);
        return -1;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        char *first;
        char *second;
        int base_rtl;
        uint32_t input[MAX_CPS];
        uint32_t expected[MAX_CPS];
        uint32_t actual[MAX_CPS];
        size_t input_len = 0;
        size_t expected_len = 0;
        size_t actual_len = 0;
        harf_status status;

        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        first = strchr(line, '\t');
        if (first == NULL) {
            continue;
        }
        *first = '\0';
        second = strchr(first + 1, '\t');
        if (second == NULL) {
            continue;
        }
        *second = '\0';
        base_rtl = atoi(line);
        if (!parse_hex_list(first + 1, input, MAX_CPS, &input_len) ||
            !parse_hex_list(second + 1, expected, MAX_CPS, &expected_len)) {
            printf("malformed line\n");
            failed++;
            continue;
        }

        total++;
        status = harf_reorder(input, input_len, base_rtl, actual, MAX_CPS, &actual_len);
        if (status != HARF_OK) {
            printf("FAIL (status %d)\n", (int)status);
            failed++;
            continue;
        }
        if (actual_len != expected_len ||
            memcmp(actual, expected, expected_len * sizeof(uint32_t)) != 0) {
            printf("FAIL bidi (base_rtl=%d)\n", base_rtl);
            print_cps("input   ", input, input_len);
            print_cps("expected", expected, expected_len);
            print_cps("actual  ", actual, actual_len);
            failed++;
        }
    }

    fclose(file);
    printf("bidi: %d cases, %d failed\n", total, failed);
    return failed;
}


/* wrap.tsv: base TAB max width TAB advance TAB input hex TAB start:end,start:end
 *
 * The expected break positions are worked out from the rules by hand. The
 * glyphs of each line are then checked against harf_render of exactly that
 * slice: that is the promise of the layout, one line in visual order, and it
 * keeps this corpus about where the lines end rather than repeating the
 * shaping corpus.
 */
static int parse_lines(const char *text, size_t *starts, size_t *ends, size_t cap,
                       size_t *len)
{
    size_t count = 0;
    const char *cursor = text;

    while (*cursor != '\0') {
        char *next = NULL;
        unsigned long start;
        unsigned long end;

        while (*cursor == ' ' || *cursor == '\t') {
            cursor++;
        }
        if (*cursor == '\0' || *cursor == '\n' || *cursor == '\r') {
            break;
        }
        start = strtoul(cursor, &next, 10);
        if (next == cursor || *next != ':') {
            return 0;
        }
        cursor = next + 1;
        end = strtoul(cursor, &next, 10);
        if (next == cursor || count >= cap) {
            return 0;
        }
        starts[count] = (size_t)start;
        ends[count] = (size_t)end;
        count++;
        cursor = next;
        if (*cursor == ',') {
            cursor++;
        }
    }
    *len = count;
    return 1;
}

static int run_wrap(const char *path)
{
    FILE *file = fopen(path, "r");
    char line[8192];
    int total = 0;
    int failed = 0;

    if (file == NULL) {
        printf("cannot open %s\n", path);
        return -1;
    }

    while (fgets(line, sizeof(line), file) != NULL) {
        char *field[5];
        char *cursor;
        int fields = 0;
        int base_rtl;
        long max_width;
        long advance;
        uint32_t input[MAX_CPS];
        size_t input_len = 0;
        size_t want_starts[64];
        size_t want_ends[64];
        size_t want_len = 0;
        harf_font_t font;
        harf_glyph_t glyphs[MAX_CPS];
        harf_line_t lines[64];
        size_t glyph_len = 0;
        size_t line_len = 0;
        harf_status status;
        size_t k;
        int case_failed = 0;

        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        line[strcspn(line, "\r\n")] = '\0';

        field[0] = line;
        cursor = line;
        while (fields < 4) {
            char *tab = strchr(cursor, '\t');
            if (tab == NULL) {
                break;
            }
            *tab = '\0';
            cursor = tab + 1;
            field[++fields] = cursor;
        }
        if (fields != 4) {
            printf("malformed wrap line: %s\n", line);
            failed++;
            continue;
        }

        base_rtl = atoi(field[0]);
        max_width = atol(field[1]);
        advance = atol(field[2]);
        if (!parse_hex_list(field[3], input, MAX_CPS, &input_len) ||
            !parse_lines(field[4], want_starts, want_ends, 64, &want_len)) {
            printf("malformed wrap line: %s\n", line);
            failed++;
            continue;
        }

        font.first = 0;
        font.last = 0;
        font.advances = NULL;
        font.fallback = (uint16_t)advance;

        total++;
        status = harf_layout(input, input_len, base_rtl, &font, (int32_t)max_width,
                             glyphs, MAX_CPS, &glyph_len, lines, 64, &line_len);
        if (status != HARF_OK) {
            printf("FAIL (status %d)\n", (int)status);
            print_cps("input   ", input, input_len);
            failed++;
            continue;
        }
        if (line_len != want_len) {
            printf("FAIL wrap: %d lines, expected %d\n", (int)line_len, (int)want_len);
            case_failed = 1;
        }
        for (k = 0; k < line_len && k < want_len; k++) {
            uint32_t want[MAX_CPS];
            size_t want_glyphs = 0;
            int32_t sum = 0;
            size_t g;

            if (lines[k].src_start != want_starts[k] || lines[k].src_len != want_ends[k] - want_starts[k]) {
                printf("FAIL wrap line %d: got %d:%d, expected %d:%d\n", (int)k,
                       (int)lines[k].src_start, (int)(lines[k].src_start + lines[k].src_len),
                       (int)want_starts[k], (int)want_ends[k]);
                case_failed = 1;
                continue;
            }
            status = harf_render(input + want_starts[k], want_ends[k] - want_starts[k],
                                 base_rtl, want, MAX_CPS, &want_glyphs);
            if (status != HARF_OK || want_glyphs != lines[k].glyph_count) {
                printf("FAIL wrap line %d: %d glyphs, expected %d\n", (int)k,
                       (int)lines[k].glyph_count, (int)want_glyphs);
                case_failed = 1;
                continue;
            }
            for (g = 0; g < want_glyphs; g++) {
                if (glyphs[lines[k].first_glyph + g].cp != want[g]) {
                    printf("FAIL wrap line %d: glyph %d differs\n", (int)k, (int)g);
                    case_failed = 1;
                    break;
                }
                sum += glyphs[lines[k].first_glyph + g].advance;
            }
            if (sum != lines[k].width) {
                printf("FAIL wrap line %d: width %d, advances add up to %d\n", (int)k,
                       (int)lines[k].width, (int)sum);
                case_failed = 1;
            }
        }
        if (case_failed) {
            print_cps("input   ", input, input_len);
            failed++;
        }
    }

    fclose(file);
    printf("wrap: %d cases, %d failed\n", total, failed);
    return failed;
}

/* A few things the corpus cannot express. */
static int run_layout_checks(void)
{
    harf_font_t font;
    harf_glyph_t glyphs[8];
    harf_line_t lines[4];
    size_t glyph_len = 0;
    size_t line_len = 0;
    uint32_t text[2];
    int failed = 0;

    font.first = 0;
    font.last = 0;
    font.advances = NULL;
    font.fallback = 10;

    text[0] = 0x0628;
    text[1] = 0x062A;

    if (harf_layout(NULL, 2, 1, &font, 100, glyphs, 8, &glyph_len, lines, 4, &line_len) != HARF_ERR_INVALID_UTF8) {
        printf("FAIL layout: NULL input accepted\n");
        failed++;
    }
    if (harf_layout(text, 0, 1, &font, 100, glyphs, 8, &glyph_len, lines, 4, &line_len) != HARF_OK ||
        line_len != 0 || glyph_len != 0) {
        printf("FAIL layout: empty input produced %d lines\n", (int)line_len);
        failed++;
    }
    if (harf_layout(text, 2, 1, &font, 100, glyphs, 1, &glyph_len, lines, 4, &line_len) != HARF_ERR_BUFFER_TOO_SMALL ||
        glyph_len != 0 || line_len != 0) {
        printf("FAIL layout: a short glyph buffer was not reported\n");
        failed++;
    }
    if (harf_layout(text, 2, 1, &font, 100, glyphs, 8, &glyph_len, lines, 0, &line_len) != HARF_ERR_BUFFER_TOO_SMALL) {
        printf("FAIL layout: a zero line buffer was not reported\n");
        failed++;
    }
    if (failed == 0) {
        printf("layout: %d checks, 0 failed\n", 4);
    }
    return failed;
}

int main(int argc, char **argv)
{
    char shaping_path[1024];
    char bidi_path[1024];
    const char *dir = "tests/corpus";
    int failed;

    if (argc > 1) {
        dir = argv[1];
    }

    snprintf(shaping_path, sizeof(shaping_path), "%s/shaping.tsv", dir);
    snprintf(bidi_path, sizeof(bidi_path), "%s/bidi.tsv", dir);

    printf("harf %s\n", harf_version());

    failed = run_shaping(shaping_path);
    if (failed < 0) {
        return 2;
    }
    {
        int bidi_failed = run_bidi(bidi_path);
        if (bidi_failed < 0) {
            return 2;
        }
        failed += bidi_failed;
    }
    {
        char wrap_path[1024];
        int wrap_failed;

        snprintf(wrap_path, sizeof(wrap_path), "%s/wrap.tsv", dir);
        wrap_failed = run_wrap(wrap_path);
        if (wrap_failed < 0) {
            return 2;
        }
        failed += wrap_failed;
    }
    failed += run_layout_checks();

    if (failed != 0) {
        printf("FAILED: %d case(s)\n", failed);
        return 1;
    }
    printf("all corpus cases passed\n");
    return 0;
}
