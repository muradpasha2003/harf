# harf in LVGL

`harf_lvgl.c` draws Arabic text in an LVGL 9 widget, with `harf_layout()` doing
the line breaking and the shaping.

## Why not LVGL's own Arabic support

LVGL can shape Arabic itself when `LV_USE_ARABIC_PERSIAN_CHARS` is on, and that
path shapes the whole string and then breaks it. A break that lands inside a
join therefore leaves a final form at the edge of the box and an initial form
at the start of the next line, which is not a word any more. `harf_layout()`
breaks first and shapes each line on its own, so the forms at a line edge are
the forms the line actually has.

## What the widget does

`harf_lvgl_label_create(parent, text, font)` makes an ordinary `lv_label` and
attaches a draw callback:

1. measure the font once for the presentation forms, U+FE70..U+FEFF, with
   `lv_font_get_glyph_dsc()`, into the 144-byte table `harf_font_t` wants;
2. run `harf_layout()` on the text at the widget's width;
3. for each line, for each glyph, call `lv_draw_character()` at the pen and add
   the advance.

That is the whole adapter: no new widget class, no private LVGL API.

## The font

The font must carry the presentation forms. LVGL's built-in fonts do not, and a
font without them measures zero, so the widget draws nothing rather than
drawing the wrong thing. Build one with
[`lv_font_conv`](https://github.com/lvgl/lv_font_conv):

```sh
lv_font_conv --font NotoNaskhArabic-Regular.ttf \
  -r 0x20-0x7F -r 0x0600-0x06FF -r 0xFE70-0xFEFF \
  --size 20 --bpp 4 --format lvgl -o noto_naskh_20.c
```

```c
extern const lv_font_t noto_naskh_20;
harf_lvgl_label_create(lv_screen_active(), "السلام عليكم", &noto_naskh_20);
```

## What was checked, and how

Compiled against LVGL 9.2.2 with `-std=c99 -Wall -Wextra -Werror`, then linked
into a headless program that builds a real 320x240 RAM display, puts the widget
on it with a Noto Naskh Arabic font built by `lv_font_conv` at size 20, and
runs LVGL's refresh loop. The frame came back with 2687 lit pixels of Arabic
text, five flush callbacks, and no crash. That proves the adapter draws through
LVGL's own pipeline; it does not prove the pixels look right on your display,
which depends on the font you build and its size.

## What it does not do

- The breaking is harf's: greedy, at spaces, no hyphenation and no
  justification.
- One paragraph per widget, right-to-left base direction, because that is what
  `harf_layout()` takes.
- The advance table is filled on every draw, which is cheap for a screenful and
  wasteful if you redraw the same text at the same size constantly; move
  `build_font()` to a one-time setup if that is your case.
- A line holds at most 256 code points and the widget draws at most 512
  glyphs, which are harf's and this example's limits.
