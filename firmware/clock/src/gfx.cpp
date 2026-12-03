#include "zp.h"
#include "assets.h"

std::vector<std::pair<String, std::vector<int32_t>>> customIcons;

uint32_t hsv(float h, float s, float v) {
  h = fmodf(fmodf(h, 360) + 360, 360);
  float c = v * s, x = c * (1 - fabsf(fmodf(h / 60, 2) - 1)), m = v - c, r, g, b;
  if (h < 60) { r = c; g = x; b = 0; } else if (h < 120) { r = x; g = c; b = 0; } else if (h < 180) { r = 0; g = c; b = x; }
  else if (h < 240) { r = 0; g = x; b = c; } else if (h < 300) { r = x; g = 0; b = c; } else { r = c; g = 0; b = x; }
  return ((uint32_t)((r + m) * 255) << 16) | ((uint32_t)((g + m) * 255) << 8) | (uint32_t)((b + m) * 255);
}
uint32_t scaleColor(uint32_t c, float f) {
  return ((uint32_t)(((c >> 16) & 255) * f) << 16) | ((uint32_t)(((c >> 8) & 255) * f) << 8) | (uint32_t)((c & 255) * f);
}
uint32_t mixColor(uint32_t a, uint32_t b, float t) {
  auto l = [&](int sh) { int x = (a >> sh) & 255, y = (b >> sh) & 255; return (uint32_t)(x + (y - x) * t) << sh; };
  return l(16) | l(8) | l(0);
}
uint32_t Paint::at(int x) const {
  if (mode == 2) return hsv(x * 10 + shift * 6);
  if (mode == 1) return mixColor(a, b, constrain(x / 31.0f, 0.0f, 1.0f));
  return a;
}

uint32_t parseColor(const char* s, uint32_t def) {
  if (!s || !*s) return def;
  if (*s == '#') s++;
  size_t n = strlen(s);
  if (n == 3) {
    char e[7] = {s[0], s[0], s[1], s[1], s[2], s[2], 0};
    return strtoul(e, nullptr, 16);
  }
  return n == 6 ? strtoul(s, nullptr, 16) : def;
}
uint32_t parseColor(JsonVariantConst v, uint32_t def) {
  if (v.is<JsonArrayConst>()) { JsonArrayConst a = v; return ((uint32_t)(a[0] | 0) << 16) | ((uint32_t)(a[1] | 0) << 8) | (uint32_t)(a[2] | 0); }
  if (v.is<int>() || v.is<long>()) return v.as<uint32_t>() & 0xFFFFFF;
  if (v.is<const char*>()) return parseColor(v.as<const char*>(), def);
  return def;
}
String colorHex(uint32_t c) { char b[8]; snprintf(b, sizeof(b), "#%06X", (unsigned)(c & 0xFFFFFF)); return b; }

// ---- fonts ----
static const Glyph* findGlyph(uint16_t code, int font) {
  const Glyph* tab = font ? FONT_BIG : FONT_SMALL;
  int n = font ? FONT_BIG_N : FONT_SMALL_N;
  if (code >= 'a' && code <= 'z') code -= 32;
  if (code == 0xE6 || code == 0xF8 || code == 0xE5 || code == 0xE4 || code == 0xF6 || code == 0xFC) code -= 0x20;  // æøåäöü
  for (int i = 0; i < n; i++) if (tab[i].code == code) return &tab[i];
  if (font) return findGlyph(code, 0);  // big font only has digits: fall back to small
  for (int i = 0; i < n; i++) if (tab[i].code == '?') return &tab[i];
  return &tab[0];
}
// tiny UTF-8 decoder: enough for ° and other Latin-1 characters
template <typename F> static void eachCode(const String& s, F f) {
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t ch = s[i];
    if (ch < 0x80) f(ch);
    else if ((ch & 0xE0) == 0xC0 && i + 1 < s.length()) { f(((ch & 0x1F) << 6) | (s[i + 1] & 0x3F)); i++; }
    else if ((ch & 0xF0) == 0xE0) { i += 2; f('?'); }
    else if ((ch & 0xF8) == 0xF0) { i += 3; f('?'); }
  }
}
int textWidth(const String& s, int font) {
  int w = 0;
  eachCode(s, [&](uint16_t c) { w += findGlyph(c, font)->w + 1; });
  return w ? w - 1 : 0;
}
int drawText(Canvas& c, const String& s, int x, int y, const Paint& p, int font) {
  int cx = x;
  eachCode(s, [&](uint16_t code) {
    const Glyph* g = findGlyph(code, font);
    int h = (font && g >= FONT_BIG && g < FONT_BIG + FONT_BIG_N) ? FONT_BIG_H : FONT_SMALL_H;
    for (int r = 0; r < h; r++)
      for (int i = 0; i < g->w; i++)
        if (g->rows[r] & (0x80 >> i)) c.set(cx + i, y + r, p.at(cx + i));
    cx += g->w + 1;
  });
  return cx - x - 1;
}
void drawTextCenter(Canvas& c, const String& s, int y, const Paint& p, int font, int x0, int x1) {
  if (x1 < 0) x1 = c.w;
  drawText(c, s, x0 + (x1 - x0 - textWidth(s, font)) / 2, y, p, font);
}

// Split text into lines no wider than `width`: words first, long words cut into pieces.
static std::vector<String> wrapLines(const String& text, int width) {
  std::vector<String> out;
  String word;
  auto flushWord = [&]() {
    if (!word.length()) return;
    String piece;
    for (size_t i = 0; i < word.length(); i++) {
      String next = piece + word[i];
      // keep UTF-8 pairs together (°)
      if ((uint8_t)word[i] == 0xC2 && i + 1 < word.length()) { next += word[i + 1]; i++; }
      if (piece.length() && textWidth(next) > width) { out.push_back(piece); piece = next.substring(piece.length()); }
      else piece = next;
    }
    if (piece.length()) out.push_back(piece);
    word = "";
  };
  for (size_t i = 0; i < text.length(); i++) {
    if (text[i] == ' ' || text[i] == '\n') flushWord(); else word += text[i];
  }
  flushWord();
  return out;
}

void vText(Canvas& c, const int32_t* icon, const String& text, const Paint& p, uint32_t shownMs, uint32_t& wantMs, int progress, uint32_t pc, uint32_t pbg) {
  int y0 = icon ? 9 : 0, area = c.h - y0 - (progress >= 0 ? 2 : 0);
  auto lines = wrapLines(text, c.w);
  int total = lines.size() * 6 - 1;
  int y;
  if (total <= area) y = y0 + (area - total) / 2;
  else {
    const int stepMs = 80;
    int cycle = area + total + 4;
    int off = (shownMs / stepMs) % cycle;
    y = c.h - off;
    wantMs = max<uint32_t>(wantMs, (uint32_t)cycle * stepMs + 300);
  }
  for (auto& l : lines) { drawTextCenter(c, l, y, p); y += 6; }
  if (icon) { c.rect(0, 0, c.w, 9, 0); c.icon(icon, (c.w - 8) / 2, 0); }
  if (progress >= 0) {
    c.rect(0, c.h - 2, c.w, 2, 0);
    c.hline(0, c.h - 1, c.w, pbg);
    c.hline(0, c.h - 1, c.w * constrain(progress, 0, 100) / 100, pc);
  }
}

const int32_t* findIcon(const String& name) {
  if (!name.length()) return nullptr;
  for (auto& ci : customIcons) if (ci.first == name) return ci.second.data();
  for (int i = 0; i < BUILTIN_ICON_N; i++) if (name == BUILTIN_ICONS[i].name) return BUILTIN_ICONS[i].px;
  return nullptr;
}

const char* builtinIconName(int i) { return BUILTIN_ICONS[i].name; }
int builtinIconCount() { return BUILTIN_ICON_N; }
