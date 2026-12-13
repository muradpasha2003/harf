# harf

Arabic text shaping and bidi for displays that can only paint one code point at
a time.

Small C library, no dependencies, no `malloc`, no floating point. C99, compiles
as C and as C++. Written for LVGL, TFT_eSPI, LovyanGFX, Adafruit_GFX and
anything else that hands a font one character at a time.

```c
uint32_t visual[64];
size_t len;

/* shape then reorder, ready to draw right-to-left */
harf_render(codepoints, count, /*base_rtl=*/1, visual, 64, &len);
```

## Why this exists

Passing Arabic to a display driver gives you disconnected letters in the wrong
order. Two separate jobs have to happen first: **shaping** (picking the right
form of each letter, and fusing the lam-alef pair) and **bidi** (putting
right-to-left runs, embedded Latin words and digits into visual order).

LVGL, the most common embedded GUI, has a hand-written table for this. Its own
tracker says the table is incomplete:

Arabic text shaping and bidi for displays that can only paint one code point at
a time.

Small C library, no dependencies, no `malloc`, no floating point. C99, compiles
as C and as C++. Written for LVGL, TFT_eSPI, LovyanGFX, Adafruit_GFX and
anything else that hands a font one character at a time.

```c
uint32_t visual[64];
size_t len;

/* shape then reorder, ready to draw right-to-left */
harf_render(codepoints, count, /*base_rtl=*/1, visual, 64, &len);
```

## Why this exists

Passing Arabic to a display driver gives you disconnected letters in the wrong
order. Two separate jobs have to happen first: **shaping** (picking the right
form of each letter, and fusing the lam-alef pair) and **bidi** (putting
right-to-left runs, embedded Latin words and digits into visual order).

LVGL, the most common embedded GUI, has a hand-written table for this. Its own
tracker says the table is incomplete:

- https://github.com/lvgl/lvgl/issues/10960, "Text shaping interface with
  pluggable engines" (open): *"LVGL has its own shaping engine, but it covers
  only some scripts, and right now there's no clean way to plug in a more
  complete one."*
- A comment on that issue documents the failure mode: *"The built-in Arabic
  shaping ... uses a hand-written table. Letters that aren't in it (e.g., Urdu)
  aren't shaped, and joins break in a text area, which shapes its text more
  than once."*

`harf` is a shaping engine small enough to run on a 240x240 board, with a table
generated from Unicode's own data rather than typed by hand, and a corpus that
says exactly what the output should be.

## What it does

- **Shaping** to Unicode presentation forms (U+FE70..U+FEFF) using the joining
  types from `DerivedJoiningType.txt`. Covers Arabic, Persian, Urdu and the
  other Arabic-script languages.
- **Required ligatures**: lam followed by one of the four alef variants
  (U+0622, U+0623, U+0625, U+0627) becomes the single ligature glyph. Optional
  typographic ligatures are deliberately not applied.
- **Diacritics** are transparent for joining and are kept in the output, so a
  renderer can draw them.
- **ZWJ and ZWNJ** with the joining behaviour Unicode gives them: ZWJ is
  join-causing and stays in the output, ZWNJ breaks the join.
- **Bidi subset**: a single paragraph, right-to-left or left-to-right base
  direction, embedded Latin runs and digits ordered correctly. This is the part
  of UAX #9 a single-line display needs, not the whole algorithm.
- **UTF-8 helpers**, because embedded code often holds strings as UTF-8.
- Never longer than its input: one code point in, at most one out, and a
  lam-alef pair produces one.

## What it does not do yet

Named so nobody is surprised:

- No font rasterisation and no glyph atlas. You bring a font that has the
  presentation forms, or a bitmap font built from one.
- No line wrapping. Breaking a line *after* shaping is the next piece, because
  that is exactly the bug in LVGL text areas.
- No bracket pairing (UAX #9 rule N0), no explicit embedding codes (LRE/RLE/PDF),
  no multi-paragraph text.
- No kashida, no justification, no mark positioning for Uthmani text.

## Size

Measured with `gcc (Ubuntu 11.4.0-1ubuntu1~22.04) 11.4.0 -Os` on x86-64, `size` on
the object files:

| item | bytes |
|---|---|
| `src/harf_tables.c` (237 letters, 107 marks, 4 ligatures) | 3196 |
| `src/harf.c` | 2924 |
| total `.text` | 6120 |

About 6.1 KB of flash in total, and no static RAM: zero `.data`, zero `.bss`.

The only RAM is what you pass in, plus a fixed stack scratch inside the
convenience wrappers: 1 KB in `harf_render` (256 code points maximum per call)
and 2 KB in `harf_shape_utf8`. Call `harf_shape` and `harf_reorder` directly if
you would rather not spend that stack.

Fits in the flash of an ESP32 alongside everything else, and in an AVR if you
trim the table.

An earlier version of this section said 5.7 KB and 2,636 bytes for `harf.c`.
That was a measurement error, not a different build; the numbers above are what
`size` reports for these sources.

## Build and test

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
./build/harf_demo "لوحة ESP32 جاهزة"
```

Or without CMake:

```sh
make test
```

## API

See `src/harf.h`. Four functions do the work:

- `harf_shape()` - shape code points into presentation forms
- `harf_reorder()` - put a shaped run into visual order
- `harf_render()` - both, the usual pipeline
- `harf_shape_utf8()` - the shaping call for UTF-8 strings

## Where the expected outputs come from

`tests/corpus/shaping.tsv` is generated, not typed. `tools/gen_corpus.py`
implements the cursive joining rules from the Unicode Standard using:

- `DerivedJoiningType.txt` (Unicode 18.0.0) for joining types
- `UnicodeData.txt` for the presentation-form decompositions, which is how a
  letter is mapped to its isolated, final, initial and medial forms

The corpus was then checked against two independent implementations:

- **arabic_reshaper** (a separate Python implementation): 32 of 32 comparable
  cases identical. The one case not compared contains the Allah ligature, which
  is out of scope here; the difference in the other direction is that
  arabic_reshaper deletes diacritics by default and `harf` keeps them.
- **HarfBuzz** with Noto Naskh Arabic: identical glyph sequences for all 28
  non-ligature cases. The lam-alef cases are not comparable this way because
  that font draws lam-alef as two glyphs instead of a GSUB ligature.

`tests/corpus/bidi.tsv` cases are derived by hand from UAX #9 rule L2, with the
reasoning written in the file.

## Licence

MIT. See `LICENSE`.
