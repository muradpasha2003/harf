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

    if (failed != 0) {
        printf("FAILED: %d case(s)\n", failed);
        return 1;
    }
    printf("all corpus cases passed\n");
    return 0;
}
