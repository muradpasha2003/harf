/* HarfWrap - break Arabic into lines that fit a pixel width, and draw them.
 *
 * Install this repository as an Arduino library (it has library.properties),
 * then open this sketch. It compiles for any board with nothing installed: the
 * layout is printed over Serial. Uncomment HARF_WRAP_TFT_ESPI to draw on a
 * TFT_eSPI display instead; the README next to this sketch shows the same
 * three calls for LovyanGFX and what to do on Adafruit_GFX.
 *
 * The whole job is one call: harf_layout() takes the text, the width in
 * pixels and a font, and hands back lines whose glyphs are already shaped and
 * in visual order. Draw them left to right, adding each advance to the pen.
 */

#include <string.h>

#include <harf.h>

// #define HARF_WRAP_TFT_ESPI

#if defined(HARF_WRAP_TFT_ESPI)
#include <TFT_eSPI.h>
static TFT_eSPI tft = TFT_eSPI();
#endif

#define SCREEN_WIDTH 240
#define LINE_HEIGHT 26
#define MAX_LINES 8
#define MAX_GLYPHS 160

// The glyphs harf returns are presentation forms in U+FE70..U+FEFF, so the
// advance table covers that range. 144 bytes of RAM, filled in setup().
static uint8_t advances[0xFEFF - 0xFE70 + 1];
static harf_font_t font;

static const char *text =
    "لوحة ESP32 جاهزة لعرض النص العربي على شاشة صغيرة";

/* Width of one code point in the current font, in pixels. On TFT_eSPI the
 * font is whatever setTextFont() or setFreeFont() selected, and it has to
 * contain the Arabic presentation forms for this to be anything but zero. */
static uint16_t measure_cp(uint32_t cp)
{
#if defined(HARF_WRAP_TFT_ESPI)
  char utf8[5];
  size_t n = harf_utf8_encode(cp, utf8, sizeof(utf8) - 1);

  if (n == 0) {
    return 0;
  }
  utf8[n] = '\0';
  return (uint16_t)tft.textWidth(utf8);
#else
  (void)cp;
  return 8; /* a fixed-width stand-in when there is no display */
#endif
}

static void build_font(void)
{
  uint32_t cp;

  font.first = 0xFE70;
  font.last = 0xFEFF;
  font.advances = advances;
  font.fallback = 8;

  for (cp = font.first; cp <= font.last; cp++) {
    advances[cp - font.first] = (uint8_t)measure_cp(cp);
  }
}

static void draw_glyph(int32_t x, int32_t y, uint32_t cp)
{
#if defined(HARF_WRAP_TFT_ESPI)
  tft.drawChar((uint16_t)cp, x, y);
#else
  Serial.print("(");
  Serial.print((int)x);
  Serial.print(",");
  Serial.print((int)y);
  Serial.print(")");
  Serial.print(cp, HEX);
  Serial.print(" ");
#endif
}

/* Right-align each line, then draw its glyphs left to right. */
static void draw_lines(const harf_line_t *lines, size_t count,
                       const harf_glyph_t *glyphs, int32_t left, int32_t top)
{
  size_t i;

  for (i = 0; i < count; i++) {
    int32_t x = left + (SCREEN_WIDTH - lines[i].width);
    int32_t y = top + (int32_t)i * LINE_HEIGHT;
    size_t k;

    for (k = 0; k < lines[i].glyph_count; k++) {
      const harf_glyph_t *glyph = &glyphs[lines[i].first_glyph + k];
      draw_glyph(x, y, glyph->cp);
      x += glyph->advance;
    }
    Serial.println();
  }
}

void setup()
{
  uint32_t codepoints[128];
  harf_glyph_t glyphs[MAX_GLYPHS];
  harf_line_t lines[MAX_LINES];
  size_t count = 0;
  size_t glyph_count = 0;
  size_t line_count = 0;
  size_t pos = 0;
  size_t len;
  harf_status status;

  Serial.begin(115200);
  delay(300);

#if defined(HARF_WRAP_TFT_ESPI)
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextFont(1);
#endif

  build_font();

  len = strlen(text);
  while (pos < len && count < sizeof(codepoints) / sizeof(codepoints[0])) {
    uint32_t cp = 0;
    size_t used = harf_utf8_decode(text + pos, len - pos, &cp);

    if (used == 0) {
      Serial.println("invalid UTF-8");
      return;
    }
    codepoints[count++] = cp;
    pos += used;
  }

  status = harf_layout(codepoints, count, 1, &font, SCREEN_WIDTH, glyphs,
                       MAX_GLYPHS, &glyph_count, lines, MAX_LINES, &line_count);
  if (status != HARF_OK) {
    Serial.print("harf_layout failed: ");
    Serial.println((int)status);
    return;
  }

  Serial.print("harf ");
  Serial.print(harf_version());
  Serial.print(": ");
  Serial.print((int)line_count);
  Serial.print(" lines, ");
  Serial.print((int)glyph_count);
  Serial.println(" glyphs");

  {
    size_t i;

    for (i = 0; i < line_count; i++) {
      Serial.print("line ");
      Serial.print((int)i);
      Serial.print(": ");
      Serial.print((int)lines[i].width);
      Serial.print(" px, source ");
      Serial.print((int)lines[i].src_start);
      Serial.print("+");
      Serial.println((int)lines[i].src_len);
    }
  }

  draw_lines(lines, line_count, glyphs, 0, 10);
}

void loop()
{
  delay(1000);
}
