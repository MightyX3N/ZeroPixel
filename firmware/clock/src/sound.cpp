// Buzzer: plays RTTTL melodies without blocking the display.
#include "zp.h"

static const int CH = 0;
struct Note { uint16_t freq, ms; };
static std::vector<Note> notes;
static size_t idx = 0;
static uint32_t noteEnd = 0;
static bool playing = false;

void soundBegin() {
  ledcSetup(CH, 2000, 8);
  ledcAttachPin(PIN_BUZZER, CH);
  ledcWrite(CH, 0);
}

String namedSound(const String& n) {
  if (n == "beep") return "beep:d=16,o=6,b=200:c,p,c";
  if (n == "chime") return "chime:d=8,o=6,b=180:e,g,2c7";
  if (n == "rise") return "rise:d=16,o=5,b=200:c,e,g,c6,e6,4g6";
  if (n == "alert") return "alert:d=16,o=6,b=240:a,p,a,p,a,p,4a";
  if (n == "click") return "click:d=32,o=7,b=250:c";
  return n.indexOf(':') >= 0 ? n : "";
}

void playRtttl(const String& src) {
  String s = namedSound(src);
  if (!s.length()) return;
  static const float base[] = {261.63, 293.66, 329.63, 349.23, 392.00, 440.00, 493.88};  // c d e f g a b (octave 4)
  int p1 = s.indexOf(':'), p2 = s.indexOf(':', p1 + 1);
  if (p1 < 0 || p2 < 0) return;
  int defD = 4, defO = 6, bpm = 63;
  String head = s.substring(p1 + 1, p2);
  head.replace(" ", "");
  for (String part; head.length();) {
    int c = head.indexOf(','); part = c < 0 ? head : head.substring(0, c); head = c < 0 ? "" : head.substring(c + 1);
    if (part.startsWith("d=")) defD = part.substring(2).toInt();
    if (part.startsWith("o=")) defO = part.substring(2).toInt();
    if (part.startsWith("b=")) bpm = part.substring(2).toInt();
  }
  if (bpm <= 0) bpm = 63;
  if (defD <= 0) defD = 4;
  uint32_t whole = 60000UL * 4 / bpm;
  notes.clear();
  String body = s.substring(p2 + 1);
  body.replace(" ", ""); body.toLowerCase();
  int i = 0;
  while (i < (int)body.length() && notes.size() < 200) {
    int d = 0;
    while (i < (int)body.length() && isDigit(body[i])) d = d * 10 + (body[i++] - '0');
    if (!d) d = defD;
    uint32_t ms = whole / d;
    char n = i < (int)body.length() ? body[i++] : 'p';
    float f = 0;
    if (n >= 'a' && n <= 'g') f = base[(n - 'a' + 5) % 7];  // a->5, b->6, c->0 ...
    if (i < (int)body.length() && body[i] == '#') { f *= 1.059463f; i++; }
    if (i < (int)body.length() && body[i] == '.') { ms += ms / 2; i++; }
    int o = defO;
    if (i < (int)body.length() && isDigit(body[i])) o = body[i++] - '0';
    if (i < (int)body.length() && body[i] == '.') { ms += ms / 2; i++; }
    if (f > 0) f *= powf(2, o - 4);
    notes.push_back({(uint16_t)f, (uint16_t)ms});
    while (i < (int)body.length() && body[i] != ',') i++;
    i++;
  }
  idx = 0; noteEnd = 0; playing = !notes.empty();
}

void soundLoop() {
  if (!playing) return;
  if (noteEnd && (int32_t)(millis() - noteEnd) < 0) return;
  if (idx >= notes.size()) { ledcWrite(CH, 0); playing = false; return; }
  Note n = notes[idx++];
  if (n.freq) ledcWriteTone(CH, n.freq); else ledcWrite(CH, 0);
  noteEnd = millis() + n.ms;
}

bool soundPlaying() { return playing; }
void stopSound() { notes.clear(); playing = false; ledcWrite(CH, 0); }
