/* HarfDemo - shape Arabic and print the visual order over Serial.
 *
 * Install this repository as an Arduino library (it has library.properties),
 * then open this sketch for any board. Nothing here needs a display: it prints
 * the code points a display would receive, which is the quickest way to check
 * that the engine is doing the right thing on your target.
 */

#include <string.h>

#include <harf.h>

static void printCodepoints(const char *label, const uint32_t *cps, size_t len)
{
  Serial.print(label);
  Serial.print(":");
  for (size_t i = 0; i < len; i++) {
    Serial.print(" ");
    Serial.print(cps[i], HEX);
  }
  Serial.println();
}

void setup()
{
  Serial.begin(115200);
  delay(300);

  const char *text = "لوحة ESP32 جاهزة";
  uint32_t codepoints[64];
  uint32_t visual[64];
  size_t count = 0;
  size_t pos = 0;
  size_t len = strlen(text);

  while (pos < len && count < 64) {
    uint32_t cp = 0;
    size_t used = harf_utf8_decode(text + pos, len - pos, &cp);
    if (used == 0) {
      Serial.println("invalid UTF-8");
      return;
    }
    codepoints[count++] = cp;
    pos += used;
  }

  size_t visual_len = 0;
  harf_status status = harf_render(codepoints, count, 1, visual, 64, &visual_len);
  if (status != HARF_OK) {
    Serial.print("harf_render failed: ");
    Serial.println((int)status);
    return;
  }

  printCodepoints("input ", codepoints, count);
  printCodepoints("visual", visual, visual_len);
  Serial.println(harf_version());
}

void loop()
{
  delay(1000);
}
