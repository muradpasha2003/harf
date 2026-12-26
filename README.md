# harf

Arabic text shaping, bidi and line breaking for displays that can only paint
one code point at a time.

Small C library, no dependencies, no `malloc`, no floating point. C99, compiles
as C and as C++. Written for TFT_eSPI, LovyanGFX, Adafruit_GFX, LVGL and
anything else that hands a font one character at a time.

```c
uint32_t visual[64];
size_t len;

/* shape then reorder, ready to draw right-to-left */
harf_render(codepoints, count, /*base_rtl=*/1, visual, 64, &len);
```

```c
harf_glyph_t glyphs[160];
harf_line_t lines[8];
size_t glyph_count, line_count;

/* break into lines that fit 240 pixels, shape and order each one */
harf_layout(codepoints, count, /*base_rtl=*/1, &font, 240,
            glyphs, 160, &glyph_count, lines, 8, &line_count);
```

## Why this exists

Passing Arabic to a display driver gives you disconnected letters in the wrong
order, and the drivers people actually use on a microcontroller have no answer
for it: TFT_eSPI, LovyanGFX and Adafruit_GFX hand the font one character at a
time and expect the caller to have dealt with the text already.

Three jobs have to happen before the first pixel. **Shaping**: picking the right
form of each letter and fusing the lam-alef pair. **Bidi**: putting
right-to-left runs, embedded Latin words and digits into visual order. And
**line breaking**, which has to come first, because it is the one that needs to
know which letters join: a break placed inside a connection leaves a final form
dangling at the edge of the screen and an initial form at the start of the next
line, which is not a word any more.

Most libraries offer the first two, if any. `harf` does all three in about 8 KB
of flash, with a table generated from Unicode's own data rather than typed by
hand, and a corpus that says exactly what the output should be. LVGL has a
hand-written shaper of its own and a tracker full of requests to plug in better
ones ([issue #10960](https://github.com/lvgl/lvgl/issues/10960)); the drivers
below have nothing at all.

## What it does

- **Shaping** to Unicode presentation forms (U+FE70..U+FEFF) using the joining
  types from `DerivedJoiningType.txt`. Covers Arabic, Persian, Urdu and the
  other Arabic-script languages; the one place it is not complete is described
  under [letters without every form](#letters-without-every-form).
- **Required ligatures**: lam followed by one of the four alef variants
  (U+0622, U+0623, U+0625, U+0627) becomes the single ligature glyph. Optional
  typographic ligatures are deliberately not applied.
- **Diacritics** are transparent for joining and are kept in the output, so a
  renderer can draw them.
- **ZWJ and ZWNJ** with the joining behaviour Unicode gives them: ZWJ is
  join-causing and stays in the output, ZWNJ breaks the join.
- **Bidi subset**: a single paragraph, right-to-left or left-to-right base
  direction, embedded Latin runs and digits ordered correctly, a separator
  between two digits (the comma in `1,234`, the colon in `12:30`) kept inside
  the number instead of being pulled out of it, and bracket pairs resolved by
  UAX #9 rule N0 with rule L4's mirroring, so `(abc)` in an Arabic line keeps
  the shape and the order a reader expects. This is the part of UAX #9 a
  single-line display needs, not the whole algorithm.
- **Line breaking and layout** in one call: break at spaces, never inside a
  joined pair, shape each line on its own, order it for the display, and hand
  back the glyphs with their advances.
- **UTF-8 helpers**, because embedded code often holds strings as UTF-8.
- Never longer than its input: one code point in, at most one out, and a
  lam-alef pair produces one.

### Letters without every form

A few letters have fewer presentation forms than their joining type implies.
U+06BA NOON GHUNNA is dual-joining in `DerivedJoiningType.txt`, but
`UnicodeData.txt` gives it only an isolated form (FB9E) and a final form (FB9F),
so there is nothing to draw when it has to join the letter that follows.

harf uses the form the position asks for when the letter has it, and otherwise
falls back: medial to final, initial to the raw code point, final to isolated.
So:

| input | output | what happened |
|---|---|---|
| `06BA` | `FB9E` | isolated form exists |
| `0628 06BA` | `FE91 FB9F` | final form exists |
| `0628 06BA 0628` | `FE91 FB9F FE90` | medial form missing, final used |
| `06BA 0628` | `06BA FE90` | initial form missing, the letter stays as itself |

The last row is the one to know about: the noon ghunna comes out as a bare code
point while the letter after it still takes its final form. Leaving the letter
alone was chosen over inventing a glyph or dropping it, because both of those
hide the problem. A font that wants to draw that context has to do it with its
own contextual rules, and the same applies to any other letter in the table
whose `UnicodeData` entry lists fewer forms than its joining type requires.

## Line layout

`harf_layout()` is the whole pipeline: it takes code points, a pixel width and a
font, and returns lines whose glyphs are ready to draw.

```c
harf_font_t font;            /* advance per code point, in pixels */
harf_glyph_t glyphs[160];    /* all lines share this array */
harf_line_t lines[8];

font.first = 0xFE70;         /* the range the glyphs come from */
font.last = 0xFEFF;
font.advances = advances;    /* uint8_t per code point */
font.fallback = 8;           /* anything outside the range */

harf_layout(codepoints, count, 1, &font, 240,
            glyphs, 160, &glyph_count, lines, 8, &line_count);

for (i = 0; i < line_count; i++) {
    int32_t x = 240 - lines[i].width;   /* right-align an RTL line */
    for (k = 0; k < lines[i].glyph_count; k++) {
        harf_glyph_t *g = &glyphs[lines[i].first_glyph + k];
        draw(x, y, g->cp);
        x += g->advance;
    }
    y += line_height;
}
```

Glyphs come back in visual order, so you draw them left to right whatever the
paragraph direction. The rules behind the breaks:

- **Words first.** A line takes the longest run of words that fits. Words end at
  a space or a zero width space; U+00A0 is not a break.
- **A line never ends between a letter and its marks.** A mark travels with the
  letter it belongs to.
- **A word is only split when it is wider than the whole line.** Then the break
  goes at a boundary where the two letters do not join, if there is one that
  keeps the line at least half full. Otherwise the fullest boundary wins and the
  join is split, which reshapes the two halves on their own: the reader sees two
  fragments of a word instead of one word broken across two lines. That is the
  one case where a connection is lost, and it is unavoidable without
  hyphenation, which Arabic does not have.
- **Lam-alef is one glyph** and is never split.
- **Spaces at a break belong to neither line.** They do not count towards the
  width and they are not drawn. A mark that follows a space goes with it, since
  it has no letter to attach to.

Bidi is applied per line, which is what UAX #9 rule L1 asks for at the end of a
line. What that does not cover is listed under "What it does not do yet".

The example in `examples/arduino/HarfWrap` is the version to start from: it
fills the advance table from the display and draws the lines. For LVGL 9 there
is `examples/lvgl/harf_lvgl.c`, which draws through `lv_draw_character()` with
the presentation-form font built by `lv_font_conv`; its README says what was
measured and what was not.

## What it does not do yet

Named so nobody is surprised:

- No font rasterisation and no glyph atlas. You bring a font that has the
  presentation forms, or a bitmap font built from one.
- Line breaking is greedy and word based. No hyphenation, no optimal
  (Knuth-Plass) breaking, no justification, no kashida.
- The bidi subset is not the whole of UAX #9. Bracket pairing covers round,
  square and curly brackets in ASCII and fullwidth form, and mirroring covers
  those plus the guillemets, the fullwidth forms and the ornate Arabic
  parentheses; the rest of `BidiBrackets.txt` and `BidiMirroring.txt` is not
  carried, so an exotic bracket stays a neutral and pairs nested deeper than
  eight stay neutral too. No explicit embedding codes (LRE/RLE/PDF/isolates);
  no multi-paragraph text. A
  neutral character at the edge of a line takes the paragraph direction, because
  each line is resolved on its own.
- No mark positioning for Uthmani text: marks are emitted after their letter and
  the font decides where they land.
- A line holds at most 256 code points. Text that would need more is broken
  there, which is wider than any display this is for.

## Size

Measured with `gcc (Ubuntu 11.4.0-1ubuntu1~22.04) 11.4.0 -Os` on x86-64, `size` on
the object files:

| item | bytes |
|---|---|
| `src/harf_tables.c` (238 letters, 107 marks, 4 ligatures) | 3240 |
| `src/harf.c` (shaping, bidi, line breaking, brackets) | 6086 |
| total `.text` | 9326 |

About 9.1 KB of flash in total, and no static RAM: zero `.data`, zero `.bss`.

The only RAM is what you pass in, plus fixed stack scratch inside the
convenience wrappers: 1 KB in `harf_render` and in `harf_layout` (256 code
points per line, 256 bytes of bidi levels) plus 128 bytes for the bracket-pair
stack, and 2 KB in `harf_shape_utf8`. Call
`harf_shape` and `harf_reorder` directly, or pass smaller buffers, if you would
rather not spend that stack.

Fits in the flash of an ESP32 alongside everything else, and in an AVR if you
trim the table.

Measured on the current sources, 26 Dec 2026. An earlier version of this
section said 5.7 KB, which was a measurement error, then 6.3 KB before line
breaking existed, then 8.4 KB before bracket pairing. Re-measure with `size`
rather than adjusting these by hand.

## Conformance

It passes all 37 vectors in the [Arabic shaping conformance
kit](https://github.com/divan-eg/arabic-shaping-conformance), 33 shaping
and 4 bidi, a set whose every expected value is derived from the Unicode data
files rather than copied from an implementation:

```sh
git clone https://github.com/divan-eg/arabic-shaping-conformance
make -C arabic-shaping-conformance/adapters/harf HARF_DIR=$PWD
node arabic-shaping-conformance/run.mjs \
  --adapter "arabic-shaping-conformance/adapters/harf/harf_adapter"
```

That kit's `RESULTS.md` records the version, date and command behind every row
it publishes, including the rows that fail. Passing 36 vectors is not a claim of
correctness: the kit says plainly what those vectors do not cover. It covers
shaping, not line breaking.

## Build and test

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/harf_demo "لوحة ESP32 جاهزة"
./build/harf_demo "لوحة ESP32 جاهزة" 120
```

Or without CMake:

```sh
make test
make fuzz     # random inputs against the layout invariants, with the sanitizers
```

## API

See `src/harf.h`. Five functions do the work:

- `harf_shape()` - shape code points into presentation forms
- `harf_reorder()` - put a shaped run into visual order
- `harf_render()` - both, for one line
- `harf_layout()` - break into lines, then both, for each line
- `harf_shape_utf8()` - the shaping call for UTF-8 strings

## Where the expected outputs come from

`tests/corpus/shaping.tsv` is generated, not typed. `tools/gen_corpus.py`
implements the cursive joining rules from the Unicode Standard using:

- `DerivedJoiningType.txt` (Unicode 18.0.0) for joining types
- `UnicodeData.txt` for the presentation-form decompositions, which is how a
  letter is mapped to its isolated, final, initial and medial forms

The corpus was then checked against two independent implementations:

- **arabic_reshaper** (a separate Python implementation): 48 of 48 comparable
  cases identical. The three cases not compared are the Allah ligature, which is
  out of scope here, and the two ZWJ sequences, where arabic_reshaper drops the
  joiner and `harf` keeps it; the difference in the other direction is that
  arabic_reshaper deletes diacritics by default and `harf` keeps them.
- **HarfBuzz** with Noto Naskh Arabic: identical glyph sequences for all 45
  non-ligature cases, including the ten added on 23 December for heh with yeh
  above, heh goal and yeh barree. The six lam-alef cases, two of them with a
  mark between the lam and the alef, are not comparable this way because that
  font draws lam-alef as two glyphs instead of a GSUB ligature.

`tests/corpus/bidi.tsv` cases are derived by hand from UAX #9 rules L2, W4, N0
and L4, with the reasoning written in the file. The bracket cases were checked
against two other implementations: Chrome's rendering agrees with every one of
them on the order of the characters, and python-bidi agrees on all but the line
with two bracket pairs, where it resolves the brackets as neutrals instead of by
N0 and so leaves the two runs in the wrong order.

`tests/corpus/wrap.tsv` cases are derived by hand from the breaking rules above:
each one records where the lines should start and end, and the runner checks the
glyphs of every line against `harf_render()` of exactly that slice. The cases are
the ones a naive implementation gets wrong: a word wider than the line with
every letter joined, a break that would land between a letter and its joining
neighbour, a mark at the boundary, lam-alef at the boundary, Arabic mixed with
Latin and digits, a zero width space, an exact fit, and text that does not fit
even one letter.

## Licence

MIT. See `LICENSE`.
