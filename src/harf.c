/* harf.c - Arabic text shaping and bidi for embedded displays. MIT licensed. */

#include "harf.h"
#include "harf_tables.h"

#define HARF_VERSION_STRING "0.2.0"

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

/* UAX #9 rule W4: a single separator between two digits is part of the
 * number, so "1,234" and "12:30" stay one left-to-right run instead of being
 * torn apart by the right-to-left text around them. */
static int is_number_separator(uint32_t cp)
{
    return cp == ',' || cp == '.' || cp == ':' || cp == '/' || cp == '+' ||
           cp == '-';
}


/* UAX #9 rule N0 needs the bracket pairs from BidiBrackets.txt, and rule L4
 * needs the mirrored character from BidiMirroring.txt. Both files are much
 * larger than this library is for, so the tables below carry what a display
 * meets: round, square and curly brackets in ASCII and fullwidth form, and the
 * mirrors of those plus the guillemets and the ornate Arabic parentheses. A
 * bracket outside the tables stays a neutral, which is what harf did before
 * bracket pairing existed. */
typedef struct {
    uint32_t cp;
    uint32_t pair;
    uint8_t opener;
} harf_bracket_t;

static const harf_bracket_t harf_brackets[] = {
    {0x0028u, 0x0029u, 1}, {0x0029u, 0x0028u, 0},
    {0x005Bu, 0x005Du, 1}, {0x005Du, 0x005Bu, 0},
    {0x007Bu, 0x007Du, 1}, {0x007Du, 0x007Bu, 0},
    {0xFF08u, 0xFF09u, 1}, {0xFF09u, 0xFF08u, 0},
    {0xFF3Bu, 0xFF3Du, 1}, {0xFF3Du, 0xFF3Bu, 0},
    {0xFF5Bu, 0xFF5Du, 1}, {0xFF5Du, 0xFF5Bu, 0}
};

#define HARF_BRACKET_COUNT (sizeof(harf_brackets) / sizeof(harf_brackets[0]))

static int bracket_index(uint32_t cp)
{
    size_t i;

    for (i = 0; i < HARF_BRACKET_COUNT; i++) {
        if (harf_brackets[i].cp == cp) {
            return (int)i;
        }
    }
    return -1;
}

static const uint32_t harf_mirrors[][2] = {
    {0x0028u, 0x0029u}, {0x005Bu, 0x005Du}, {0x007Bu, 0x007Du},
    {0x00ABu, 0x00BBu}, {0x2039u, 0x203Au}, {0xFD3Eu, 0xFD3Fu},
    {0xFF08u, 0xFF09u}, {0xFF3Bu, 0xFF3Du}, {0xFF5Bu, 0xFF5Du},
    {0xFF5Fu, 0xFF60u}, {0xFF62u, 0xFF63u}
};

static uint32_t mirror_of(uint32_t cp)
{
    size_t i;

    for (i = 0; i < sizeof(harf_mirrors) / sizeof(harf_mirrors[0]); i++) {
        if (harf_mirrors[i][0] == cp) {
            return harf_mirrors[i][1];
        }
        if (harf_mirrors[i][1] == cp) {
            return harf_mirrors[i][0];
        }
    }
    return cp;
}

/* The direction N0 looks for inside a bracket pair: a bracket it has already
 * resolved, a strong letter, or a number, which N0 treats as right-to-left.
 * A resolved bracket is recognised by its level: every bracket starts at 0xFF
 * and only N0 gives it a real one, so the level carries the direction and the
 * pass needs no second array of bracket directions. */
static int strong_dir(uint32_t cp, uint8_t level)
{
    int cls = class_of(cp);

    if (cls == HARF_CLASS_ON && level != 0xFF && bracket_index(cp) >= 0) {
        return level == 1 ? HARF_CLASS_R : HARF_CLASS_L;
    }
    if (cls == HARF_CLASS_R) {
        return HARF_CLASS_R;
    }
    if (cls == HARF_CLASS_L) {
        return HARF_CLASS_L;
    }
    if (cls == HARF_CLASS_EN) {
        return HARF_CLASS_R;
    }
    return 0;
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
        if (cls == HARF_CLASS_ON && is_number_separator(src[i]) && i > 0 &&
            i + 1 < src_len && class_of(src[i - 1]) == HARF_CLASS_EN &&
            class_of(src[i + 1]) == HARF_CLASS_EN) {
            cls = HARF_CLASS_EN;
        }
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

    /* UAX #9 rule N0: a bracket pair takes the direction of the strong text it
     * encloses, which is what keeps "(abc)" in an Arabic line from coming out
     * as ")abc(". The pairs are found with the stack BD16 describes and
     * resolved in the order their opening bracket appears, so an enclosing pair
     * is settled before the pairs inside it. */
    {
        size_t open_at[8];
        size_t close_at[8];
        size_t stack_at[8];
        int stack_idx[8];
        int pair_count = 0;
        int depth = 0;
        const int limit = (int)(sizeof(open_at) / sizeof(open_at[0]));
        size_t p;

        for (i = 0; i < src_len; i++) {
            int bi = bracket_index(src[i]);
            int found = -1;
            int k;

            if (bi < 0) {
                continue;
            }
            if (harf_brackets[bi].opener) {
                if (depth < limit) {
                    stack_at[depth] = i;
                    stack_idx[depth] = bi;
                    depth++;
                }
                continue;
            }
            for (k = depth - 1; k >= 0; k--) {
                if (harf_brackets[stack_idx[k]].pair == src[i]) {
                    found = k;
                    break;
                }
            }
            if (found < 0) {
                continue; /* BD16: an unmatched closer leaves the stack alone */
            }
            if (pair_count < limit) {
                int at = pair_count;

                while (at > 0 && open_at[at - 1] > stack_at[found]) {
                    open_at[at] = open_at[at - 1];
                    close_at[at] = close_at[at - 1];
                    at--;
                }
                open_at[at] = stack_at[found];
                close_at[at] = i;
                pair_count++;
            }
            depth = found;
        }

        for (p = 0; p < (size_t)pair_count; p++) {
            size_t open = open_at[p];
            size_t close = close_at[p];
            int e = base ? HARF_CLASS_R : HARF_CLASS_L;
            int o = base ? HARF_CLASS_L : HARF_CLASS_R;
            int found_e = 0;
            int found_o = 0;
            int dir;
            size_t k;

            for (k = open + 1; k < close; k++) {
                int cls = strong_dir(src[k], levels[k]);
                if (cls == e) {
                    found_e = 1;
                } else if (cls == o) {
                    found_o = 1;
                }
            }
            if (found_e) {
                dir = e;
            } else if (found_o) {
                int before = base ? HARF_CLASS_R : HARF_CLASS_L;

                for (k = open; k > 0; k--) {
                    int cls = strong_dir(src[k - 1], levels[k - 1]);
                    if (cls == HARF_CLASS_R || cls == HARF_CLASS_L) {
                        before = cls;
                        break;
                    }
                }
                dir = (before == o) ? o : e;
            } else {
                continue; /* nothing strong inside: N1 and N2 decide */
            }
            levels[open] = (uint8_t)(dir == HARF_CLASS_R ? 1 : (base ? 2 : 0));
            levels[close] = levels[open];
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

    /* UAX #9 rule L4: a character at an odd level is drawn with its mirror
     * image, so an opening bracket that resolved right-to-left comes out as the
     * closing one and the font draws it facing the right way. Mirroring is a
     * property of the character, so it is applied before reordering. */
    for (i = 0; i < src_len; i++) {
        if ((levels[i] & 1u) != 0u) {
            dst[i] = mirror_of(src[i]);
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

/* ---------- line layout ---------- */

/* A line never holds more than this many code points: it is the size of the
 * shaping scratch, and it is far wider than any display this library is for.
 * Text that would need more is broken at this limit. */
#define HARF_MAX_LINE_CODEPOINTS 256

/* Space and zero width space end a word and are dropped at a line break.
 * U+00A0 (no-break space) deliberately is not here. */
static int is_space_cp(uint32_t cp)
{
    return cp == 0x0020u || cp == 0x200Bu;
}

/* Format characters that carry a join or a break but paint nothing. */
static int is_format_cp(uint32_t cp)
{
    return cp == 0x200Bu || cp == 0x200Cu || cp == 0x200Du || cp == 0xFEFFu;
}

static uint16_t advance_of(const harf_font_t *font, uint32_t cp)
{
    if (is_format_cp(cp)) {
        return 0;
    }
    if (font->advances != NULL && cp >= font->first && cp <= font->last) {
        return (uint16_t)font->advances[cp - font->first];
    }
    return font->fallback;
}

/* A space before src[i], so a piece may end there. */
static int breaks_at_space(const uint32_t *src, size_t i)
{
    return i > 0 && is_space_cp(src[i - 1]);
}

/* The nearest letter at or after i, looking past marks. */
static size_t letter_at_or_after(const uint32_t *src, size_t len, size_t i)
{
    while (i < len && is_transparent(src[i])) {
        i++;
    }
    return i < len ? i : (size_t)-1;
}

/* Does a ligature start at src[i], with the letter before it? Lam-alef is one
 * glyph, so a break between the two would take it apart. */
static int starts_ligature(const uint32_t *src, size_t i)
{
    size_t prev = previous_significant(src, i);

    if (prev == (size_t)-1) {
        return 0;
    }
    return find_ligature(src[prev], src[i]) != NULL;
}

/* A position a word may be split at: never before a mark, which belongs to
 * the letter before it, never inside a lam-alef pair, which is one glyph, and
 * never after a ZWJ, which joins forwards. */
static int is_cluster_boundary(const uint32_t *src, size_t len, size_t i)
{
    if (i == 0 || i >= len) {
        return 0;
    }
    if (is_transparent(src[i])) {
        return 0;
    }
    if (src[i - 1] == 0x200Du) {
        return 0;
    }
    if (starts_ligature(src, i)) {
        return 0;
    }
    return 1;
}

/* Would a break before src[i] cut a connection between two letters? Marks are
 * transparent, so the test looks past them to the nearest letters, which is
 * what stops a break landing between a letter and its joining neighbour. */
static int splits_join(const uint32_t *src, size_t len, size_t i)
{
    size_t prev = previous_significant(src, i);
    size_t next = letter_at_or_after(src, len, i);

    if (prev == (size_t)-1 || next == (size_t)-1) {
        return 0;
    }
    return joins_forward(src[prev]) && joins_backward(src[next]);
}

/* End of the visible text: trailing spaces are dropped, they belong to the
 * break and not to the line. */
static size_t trim_end(const uint32_t *src, size_t from, size_t to)
{
    while (to > from && is_space_cp(src[to - 1])) {
        to--;
    }
    return to;
}

/* Shape and order one line, and add up its advances. On success buf holds the
 * line in visual order, ready to be copied into the glyph array. */
static harf_status layout_line(const uint32_t *src, size_t len, int base_rtl,
                               const harf_font_t *font, uint32_t *buf,
                               size_t *shaped_len, int32_t *width)
{
    size_t shaped = 0;
    size_t i;
    int32_t total = 0;
    harf_status status;

    status = harf_shape(src, len, buf, HARF_MAX_LINE_CODEPOINTS, &shaped);
    if (status != HARF_OK) {
        *shaped_len = 0;
        *width = 0;
        return status;
    }
    /* In place is safe: harf_reorder copies before it reverses. */
    status = harf_reorder(buf, shaped, base_rtl, buf, HARF_MAX_LINE_CODEPOINTS,
                          &shaped);
    if (status != HARF_OK) {
        *shaped_len = 0;
        *width = 0;
        return status;
    }
    for (i = 0; i < shaped; i++) {
        total += advance_of(font, buf[i]);
    }
    *shaped_len = shaped;
    *width = total;
    return HARF_OK;
}

/* No word break fits: break inside the word.
 *
 * A break that keeps the letters joined is worth a shorter line, so the last
 * boundary that does not split a join wins, provided the line stays at least
 * half full; otherwise the fullest boundary wins and the join is split, which
 * reshapes the two halves on their own. When not even one cluster fits, the
 * line overflows rather than standing still. */
static harf_status layout_force_break(const uint32_t *src, size_t src_len,
                                      size_t pos, int base_rtl,
                                      const harf_font_t *font, int32_t max_width,
                                      uint32_t *buf, size_t *end)
{
    size_t limit = pos + HARF_MAX_LINE_CODEPOINTS;
    size_t last_fit = 0;
    size_t last_clean = 0;
    size_t first_boundary = 0;
    int32_t last_clean_width = 0;
    size_t i;

    if (limit > src_len) {
        limit = src_len;
    }

    for (i = pos + 1; i <= limit; i++) {
        size_t shaped_len = 0;
        int32_t width = 0;
        harf_status status;

        if (!is_cluster_boundary(src, src_len, i)) {
            continue;
        }
        if (first_boundary == 0) {
            first_boundary = i;
        }
        status = layout_line(src + pos, i - pos, base_rtl, font, buf,
                             &shaped_len, &width);
        if (status != HARF_OK) {
            return status;
        }
        if (width > max_width) {
            break;
        }
        last_fit = i;
        if (!splits_join(src, src_len, i)) {
            last_clean = i;
            last_clean_width = width;
        }
    }

    if (last_clean != 0 && last_clean_width * 2 >= max_width) {
        *end = last_clean;
    } else if (last_fit != 0) {
        *end = last_fit;
    } else if (first_boundary != 0) {
        *end = first_boundary;
    } else {
        *end = limit;
    }
    return HARF_OK;
}

harf_status harf_layout(const uint32_t *src, size_t src_len, int base_rtl,
                        const harf_font_t *font, int32_t max_width,
                        harf_glyph_t *glyphs, size_t glyph_cap,
                        size_t *glyph_len, harf_line_t *lines, size_t line_cap,
                        size_t *line_len)
{
    uint32_t buf[HARF_MAX_LINE_CODEPOINTS];
    size_t pos = 0;
    size_t glyph_count = 0;
    size_t line_count = 0;

    if (src == NULL || font == NULL || glyphs == NULL || glyph_len == NULL ||
        lines == NULL || line_len == NULL) {
        return HARF_ERR_INVALID_UTF8;
    }
    *glyph_len = 0;
    *line_len = 0;

    while (pos < src_len) {
        size_t end = 0;
        size_t rest;
        size_t limit;
        size_t i;
        size_t shaped_len = 0;
        int32_t width = 0;
        harf_status status;

        /* Spaces at the start of a line were dropped at the break, and so is a
         * mark that follows one: UAX #14 LB9 gives such a mark the class of
         * what it attaches to, which is the space, and the space is not drawn.
         * A line that started with a mark would draw a mark with no letter. */
        {
            size_t before_spaces = pos;

            while (pos < src_len && is_space_cp(src[pos])) {
                pos++;
            }
            if (pos > before_spaces) {
                while (pos < src_len && is_transparent(src[pos])) {
                    pos++;
                }
            }
        }
        if (pos >= src_len) {
            break;
        }
        if (line_count >= line_cap || glyph_count >= glyph_cap) {
            *glyph_len = glyph_count;
            *line_len = line_count;
            return HARF_ERR_BUFFER_TOO_SMALL;
        }

        rest = trim_end(src, pos, src_len);
        if (rest <= pos) {
            break;
        }

        /* Does everything that is left fit on one line? */
        if (rest - pos <= HARF_MAX_LINE_CODEPOINTS) {
            status = layout_line(src + pos, rest - pos, base_rtl, font, buf,
                                 &shaped_len, &width);
            if (status != HARF_OK) {
                *glyph_len = glyph_count;
                *line_len = line_count;
                return status;
            }
            if (width <= max_width) {
                end = rest;
            }
        }

        /* Otherwise the last word break that fits. Widths grow as the piece
         * grows, so the first break that does not fit ends the search. */
        if (end == 0) {
            limit = pos + HARF_MAX_LINE_CODEPOINTS;
            if (limit > rest) {
                limit = rest;
            }
            for (i = pos + 1; i <= limit; i++) {
                size_t candidate;

                if (!breaks_at_space(src, i)) {
                    continue;
                }
                candidate = trim_end(src, pos, i);
                if (candidate <= pos) {
                    continue;
                }
                status = layout_line(src + pos, candidate - pos, base_rtl, font,
                                     buf, &shaped_len, &width);
                if (status != HARF_OK) {
                    *glyph_len = glyph_count;
                    *line_len = line_count;
                    return status;
                }
                if (width <= max_width) {
                    end = candidate;
                } else {
                    break;
                }
            }
        }

        if (end == 0) {
            status = layout_force_break(src, src_len, pos, base_rtl, font,
                                        max_width, buf, &end);
            if (status != HARF_OK) {
                *glyph_len = glyph_count;
                *line_len = line_count;
                return status;
            }
        }
        if (end <= pos) {
            end = pos + 1; /* never stand still */
        }

        status = layout_line(src + pos, end - pos, base_rtl, font, buf,
                             &shaped_len, &width);
        if (status != HARF_OK) {
            *glyph_len = glyph_count;
            *line_len = line_count;
            return status;
        }
        if (glyph_count + shaped_len > glyph_cap) {
            *glyph_len = glyph_count;
            *line_len = line_count;
            return HARF_ERR_BUFFER_TOO_SMALL;
        }

        lines[line_count].first_glyph = glyph_count;
        lines[line_count].glyph_count = shaped_len;
        lines[line_count].src_start = pos;
        lines[line_count].src_len = end - pos;
        lines[line_count].width = width;
        for (i = 0; i < shaped_len; i++) {
            glyphs[glyph_count].cp = buf[i];
            glyphs[glyph_count].advance = advance_of(font, buf[i]);
            glyph_count++;
        }
        line_count++;
        pos = end;
    }

    *glyph_len = glyph_count;
    *line_len = line_count;
    return HARF_OK;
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
