/* harf.c - Arabic text shaping and bidi for embedded displays. MIT licensed. */

#include "harf.h"
#include "harf_tables.h"

#define HARF_VERSION_STRING "0.1.1"

const char *harf_version(void) { return HARF_VERSION_STRING; }

/* ---------- table lookups ---------- */

static const harf_letter_t *find_letter(uint32_t cp)
{
    size_t lo = 0;
    size_t hi = harf_letters_count;

    if (cp > 0xFFFFu) {
        return NULL;
    }

    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (harf_letters[mid].cp == (uint16_t)cp) {
            return &harf_letters[mid];
        }
        if (harf_letters[mid].cp < (uint16_t)cp) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return NULL;
}

static int is_transparent(uint32_t cp)
{
    size_t lo = 0;
    size_t hi = harf_transparent_count;

    if (cp > 0xFFFFu) {
        return 0;
    }

    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (harf_transparent[mid] == (uint16_t)cp) {
            return 1;
        }
        if (harf_transparent[mid] < (uint16_t)cp) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

static int is_join_causing(uint32_t cp)
{
    size_t lo = 0;
    size_t hi = harf_join_causing_count;

    if (cp > 0xFFFFu) {
        return 0;
    }

    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (harf_join_causing[mid] == (uint16_t)cp) {
            return 1;
        }
        if (harf_join_causing[mid] < (uint16_t)cp) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

static const harf_ligature_t *find_ligature(uint32_t first, uint32_t second)
{
    size_t i;

    for (i = 0; i < harf_ligatures_count; i++) {
        if (harf_ligatures[i].first == (uint16_t)first &&
            harf_ligatures[i].second == (uint16_t)second) {
            return &harf_ligatures[i];
        }
    }
    return NULL;
}

static uint8_t joining_of(uint32_t cp)
{
    const harf_letter_t *letter;

    /* ZWJ and the other join-causing format characters carry a join but have
     * no presentation form, so they are not in the letter table. */
    if (is_join_causing(cp)) {
        return HARF_JT_C;
    }

    letter = find_letter(cp);
    if (letter != NULL) {
        return letter->joining;
    }
    if (is_transparent(cp)) {
        return HARF_JT_T;
    }
    return HARF_JT_U;
}

/* Can the character at this position connect to the letter after it. */
static int joins_forward(uint32_t cp)
{
    uint8_t jt = joining_of(cp);
    return jt == HARF_JT_D || jt == HARF_JT_L || jt == HARF_JT_C;
}

/* Can the character at this position connect to the letter before it. */
static int joins_backward(uint32_t cp)
{
    uint8_t jt = joining_of(cp);
    return jt == HARF_JT_D || jt == HARF_JT_R || jt == HARF_JT_C;
}

static size_t previous_significant(const uint32_t *src, size_t index)
{
    size_t j = index;
    while (j > 0) {
        j--;
        if (!is_transparent(src[j])) {
            return j;
        }
    }
    return (size_t)-1;
}

static size_t next_significant(const uint32_t *src, size_t len, size_t index)
{
    size_t j = index + 1;
    while (j < len) {
        if (!is_transparent(src[j])) {
            return j;
        }
        j++;
    }
    return (size_t)-1;
}

/* ---------- shaping ---------- */

harf_status harf_shape(const uint32_t *src, size_t src_len, uint32_t *dst,
                       size_t dst_cap, size_t *dst_len)
{
    size_t i = 0;
    size_t out = 0;

    if (src == NULL || dst == NULL || dst_len == NULL) {
        return HARF_ERR_INVALID_UTF8;
    }

    while (i < src_len) {
        uint32_t cp = src[i];
        const harf_letter_t *letter = find_letter(cp);

        if (letter == NULL || letter->iso == 0) {
            /* Not a letter we can shape: copy through (diacritics, Latin,
             * digits, tatweel, punctuation). */
            if (out >= dst_cap) {
                *dst_len = out;
                return HARF_ERR_BUFFER_TOO_SMALL;
            }
            dst[out++] = cp;
            i++;
            continue;
        }

        {
            size_t prev_index = previous_significant(src, i);
            size_t next_index = next_significant(src, src_len, i);
            int prev_joins = 0;
            int next_joins = 0;

            if (prev_index != (size_t)-1) {
                prev_joins = joins_forward(src[prev_index]);
            }
            if (next_index != (size_t)-1) {
                next_joins = joins_backward(src[next_index]);
            }

            /* lam followed by an alef variant becomes one ligature glyph. */
            if (next_index != (size_t)-1) {
                const harf_ligature_t *lig = find_ligature(cp, src[next_index]);
                if (lig != NULL) {
                    if (out >= dst_cap) {
                        *dst_len = out;
                        return HARF_ERR_BUFFER_TOO_SMALL;
                    }
                    dst[out++] = prev_joins ? lig->fin : lig->iso;
                    /* Marks between the lam and the alef belong to the pair.
                     * They are transparent for joining, but dropping them
                     * would lose the harakat the caller typed, so they are
                     * emitted after the ligature glyph. */
                    {
                        size_t k;
                        for (k = i + 1; k < next_index; k++) {
                            if (out >= dst_cap) {
                                *dst_len = out;
                                return HARF_ERR_BUFFER_TOO_SMALL;
                            }
                            dst[out++] = src[k];
                        }
                    }
                    i = next_index + 1;
                    continue;
                }
            }

            {
                uint32_t form = cp;

                switch (letter->joining) {
                case HARF_JT_D:
                    if (prev_joins && next_joins) {
                        form = letter->med ? letter->med : letter->fin;
                    } else if (next_joins) {
                        form = letter->ini ? letter->ini : cp;
                    } else if (prev_joins) {
                        form = letter->fin ? letter->fin : cp;
                    } else {
                        form = letter->iso ? letter->iso : cp;
                    }
                    break;
                case HARF_JT_R:
                    form = prev_joins && letter->fin ? letter->fin
                                                     : (letter->iso ? letter->iso : cp);
                    break;
                case HARF_JT_L:
                    form = next_joins && letter->ini ? letter->ini
                                                     : (letter->iso ? letter->iso : cp);
                    break;
                case HARF_JT_U:
                    /* Non-joining, but some of them (hamza) still have an
                     * isolated presentation form that display fonts expect. */
                    form = letter->iso ? letter->iso : cp;
                    break;
                default:
                    form = cp;
                    break;
                }

                if (out >= dst_cap) {
                    *dst_len = out;
                    return HARF_ERR_BUFFER_TOO_SMALL;
                }
                dst[out++] = form;
                i++;
            }
        }
    }

    *dst_len = out;
    return HARF_OK;
}

/* ---------- bidi subset ---------- */

/* Character classes for the reordering pass. */
enum {
    HARF_CLASS_R = 1,  /* strong right-to-left */
    HARF_CLASS_L = 2,  /* strong left-to-right */
    HARF_CLASS_EN = 3, /* European digit */
    HARF_CLASS_ON = 4  /* neutral or separator */
};

static int is_arabic_range(uint32_t cp)
{
    return (cp >= 0x0600u && cp <= 0x06FFu) || (cp >= 0x0750u && cp <= 0x077Fu) ||
           (cp >= 0x08A0u && cp <= 0x08FFu) || (cp >= 0xFB50u && cp <= 0xFDFFu) ||
           (cp >= 0xFE70u && cp <= 0xFEFFu);
}

static int is_arabic_letter_or_mark(uint32_t cp)
{
    /* Arabic-Indic digits are numbers, not right-to-left letters. */
    if (cp >= 0x0660u && cp <= 0x0669u) {
        return 0;
    }
    if (cp >= 0x06F0u && cp <= 0x06F9u) {
        return 0;
    }
    return is_arabic_range(cp);
}

static int class_of(uint32_t cp)
{
    if (is_arabic_letter_or_mark(cp)) {
        return HARF_CLASS_R;
    }
    if ((cp >= '0' && cp <= '9') || (cp >= 0x0660u && cp <= 0x0669u) ||
        (cp >= 0x06F0u && cp <= 0x06F9u)) {
        return HARF_CLASS_EN;
    }
    if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
        (cp >= 0x00C0u && cp <= 0x024Fu)) {
        return HARF_CLASS_L;
    }
    return HARF_CLASS_ON;
}

static void reverse_range(uint32_t *buf, size_t start, size_t end)
{
    while (start + 1 < end) {
        uint32_t tmp = buf[start];
        buf[start] = buf[end - 1];
        buf[end - 1] = tmp;
        start++;
        end--;
    }
}

harf_status harf_reorder(const uint32_t *src, size_t src_len, int base_rtl,
                         uint32_t *dst, size_t dst_cap, size_t *dst_len)
{
    uint8_t levels[256];
    size_t i;
    int base = base_rtl ? 1 : 0;

    if (src == NULL || dst == NULL || dst_len == NULL) {
        return HARF_ERR_INVALID_UTF8;
    }
    if (src_len > dst_cap) {
        *dst_len = 0;
        return HARF_ERR_BUFFER_TOO_SMALL;
    }
    if (src_len > sizeof(levels)) {
        *dst_len = 0;
        return HARF_ERR_BUFFER_TOO_SMALL;
    }

    for (i = 0; i < src_len; i++) {
        dst[i] = src[i];
    }

    /* Strong types first: a right-to-left letter sits at level 1 in either
     * paragraph direction (odd, so its run is reversed), left-to-right text
     * keeps the paragraph level in an LTR paragraph and is raised above it in
     * an RTL one, and digits read left-to-right in both. */
    for (i = 0; i < src_len; i++) {
        int cls = class_of(src[i]);
        if (cls == HARF_CLASS_R) {
            levels[i] = 1;
        } else if (cls == HARF_CLASS_L) {
            levels[i] = (uint8_t)(base ? 2 : 0);
        } else if (cls == HARF_CLASS_EN) {
            levels[i] = 2;
        } else {
            levels[i] = 0xFF; /* resolved below */
        }
    }

    /* Neutrals, by UAX #9 rules N1 and N2: a run of neutrals between two
     * strong characters of the same direction takes that direction, otherwise
     * it takes the paragraph direction. Getting this wrong is what puts the
     * spaces on the wrong side of an embedded Latin word. */
    i = 0;
    while (i < src_len) {
        size_t start;
        size_t end;
        int before;
        int after;
        int resolved;
        size_t k;

        if (levels[i] != 0xFF) {
            i++;
            continue;
        }
        start = i;
        while (i < src_len && levels[i] == 0xFF) {
            i++;
        }
        end = i;

        before = base ? HARF_CLASS_R : HARF_CLASS_L;
        for (k = start; k > 0; k--) {
            int cls = class_of(src[k - 1]);
            if (cls == HARF_CLASS_R || cls == HARF_CLASS_L) {
                before = cls;
                break;
            }
            if (cls == HARF_CLASS_EN) {
                before = HARF_CLASS_R; /* numbers count as RTL for neutrals */
                break;
            }
        }
        after = base ? HARF_CLASS_R : HARF_CLASS_L;
        for (k = end; k < src_len; k++) {
            int cls = class_of(src[k]);
            if (cls == HARF_CLASS_R || cls == HARF_CLASS_L) {
                after = cls;
                break;
            }
            if (cls == HARF_CLASS_EN) {
                after = HARF_CLASS_R;
                break;
            }
        }

        resolved = (before == after) ? before : (base ? HARF_CLASS_R : HARF_CLASS_L);
        for (k = start; k < end; k++) {
            levels[k] = (uint8_t)(resolved == HARF_CLASS_R ? 1 : (base ? 2 : 0));
        }
    }

    /* UAX #9 rule L2: reverse every run at or above each level, from the
     * highest level down to the lowest odd level. */
    {
        int level;
        for (level = 2; level >= 1; level--) {
            size_t start = 0;
            int in_run = 0;
            for (i = 0; i <= src_len; i++) {
                int inside = (i < src_len) && (levels[i] >= level);
                if (inside && !in_run) {
                    start = i;
                    in_run = 1;
                } else if (!inside && in_run) {
                    reverse_range(dst, start, i);
                    in_run = 0;
                }
            }
        }
    }

    *dst_len = src_len;
    return HARF_OK;
}

harf_status harf_render(const uint32_t *src, size_t src_len, int base_rtl,
                        uint32_t *dst, size_t dst_cap, size_t *dst_len)
{
    uint32_t shaped[256];
    size_t shaped_len = 0;
    harf_status status;

    if (src_len > sizeof(shaped) / sizeof(shaped[0])) {
        *dst_len = 0;
        return HARF_ERR_BUFFER_TOO_SMALL;
    }

    status = harf_shape(src, src_len, shaped, sizeof(shaped) / sizeof(shaped[0]),
                        &shaped_len);
    if (status != HARF_OK) {
        *dst_len = 0;
        return status;
    }
    return harf_reorder(shaped, shaped_len, base_rtl, dst, dst_cap, dst_len);
}

/* ---------- UTF-8 ---------- */

size_t harf_utf8_decode(const char *src, size_t src_len, uint32_t *cp)
{
    unsigned char c0;
    uint32_t value;
    size_t need;
    size_t i;

    if (src == NULL || src_len == 0 || cp == NULL) {
        return 0;
    }

    c0 = (unsigned char)src[0];
    if (c0 < 0x80u) {
        *cp = c0;
        return 1;
    }
    if ((c0 & 0xE0u) == 0xC0u) {
        value = c0 & 0x1Fu;
        need = 2;
    } else if ((c0 & 0xF0u) == 0xE0u) {
        value = c0 & 0x0Fu;
        need = 3;
    } else if ((c0 & 0xF8u) == 0xF0u) {
        value = c0 & 0x07u;
        need = 4;
    } else {
        return 0;
    }
    if (src_len < need) {
        return 0;
    }
    for (i = 1; i < need; i++) {
        unsigned char c = (unsigned char)src[i];
        if ((c & 0xC0u) != 0x80u) {
            return 0;
        }
        value = (value << 6) | (c & 0x3Fu);
    }
    *cp = value;
    return need;
}

size_t harf_utf8_encode(uint32_t cp, char *dst, size_t dst_cap)
{
    if (dst == NULL) {
        return 0;
    }
    if (cp < 0x80u) {
        if (dst_cap < 1) {
            return 0;
        }
        dst[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800u) {
        if (dst_cap < 2) {
            return 0;
        }
        dst[0] = (char)(0xC0u | (cp >> 6));
        dst[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2;
    }
    if (cp < 0x10000u) {
        if (dst_cap < 3) {
            return 0;
        }
        dst[0] = (char)(0xE0u | (cp >> 12));
        dst[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        dst[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3;
    }
    if (cp < 0x110000u) {
        if (dst_cap < 4) {
            return 0;
        }
        dst[0] = (char)(0xF0u | (cp >> 18));
        dst[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        dst[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        dst[3] = (char)(0x80u | (cp & 0x3Fu));
        return 4;
    }
    return 0;
}

harf_status harf_shape_utf8(const char *src, char *dst, size_t dst_cap,
                            size_t *dst_len)
{
    uint32_t cps[256];
    uint32_t shaped[256];
    size_t count = 0;
    size_t shaped_len = 0;
    size_t i;
    size_t out = 0;
    size_t pos = 0;
    size_t src_len;

    if (src == NULL || dst == NULL || dst_len == NULL) {
        return HARF_ERR_INVALID_UTF8;
    }

    src_len = 0;
    while (src[src_len] != '\0') {
        src_len++;
    }

    while (pos < src_len) {
        uint32_t cp = 0;
        size_t used = harf_utf8_decode(src + pos, src_len - pos, &cp);
        if (used == 0) {
            return HARF_ERR_INVALID_UTF8;
        }
        if (count >= sizeof(cps) / sizeof(cps[0])) {
            return HARF_ERR_BUFFER_TOO_SMALL;
        }
        cps[count++] = cp;
        pos += used;
    }

    {
        harf_status status = harf_shape(cps, count, shaped,
                                        sizeof(shaped) / sizeof(shaped[0]),
                                        &shaped_len);
        if (status != HARF_OK) {
            return status;
        }
    }

    for (i = 0; i < shaped_len; i++) {
        char encoded[4];
        size_t written = harf_utf8_encode(shaped[i], encoded, sizeof(encoded));
        if (written == 0 || out + written > dst_cap) {
            *dst_len = out;
            return HARF_ERR_BUFFER_TOO_SMALL;
        }
        {
            size_t k;
            for (k = 0; k < written; k++) {
                dst[out + k] = encoded[k];
            }
        }
        out += written;
    }

    if (out < dst_cap) {
        dst[out] = '\0';
    }
    *dst_len = out;
    return HARF_OK;
}
