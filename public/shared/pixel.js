// Shared 32x8 pixel renderer — used by the server (to build frames for the clock)
// and by the browser (to draw previews). No dependencies.

export const W = 32;
export const H = 8;

export function hex(c) {
  if (typeof c === 'number') return c;
  if (Array.isArray(c)) return ((c[0] & 255) << 16) | ((c[1] & 255) << 8) | (c[2] & 255);
  if (!c) return 0xffffff;
  const s = String(c).replace('#', '');
  return parseInt(s.length === 3 ? s.split('').map(x => x + x).join('') : s, 16) || 0;
}
export function toHex(n) { return '#' + (n & 0xffffff).toString(16).padStart(6, '0').toUpperCase(); }
export function scale(c, f) {
  return (Math.round(((c >> 16) & 255) * f) << 16) | (Math.round(((c >> 8) & 255) * f) << 8) | Math.round((c & 255) * f);
}
export function mix(a, b, t) {
  const l = (x, y) => Math.round(x + (y - x) * t);
  return (l((a >> 16) & 255, (b >> 16) & 255) << 16) | (l((a >> 8) & 255, (b >> 8) & 255) << 8) | l(a & 255, b & 255);
}
export function hsv(h, s = 1, v = 1) {
  h = ((h % 360) + 360) % 360;
  const c = v * s, x = c * (1 - Math.abs(((h / 60) % 2) - 1)), m = v - c;
  const [r, g, b] = h < 60 ? [c, x, 0] : h < 120 ? [x, c, 0] : h < 180 ? [0, c, x] : h < 240 ? [0, x, c] : h < 300 ? [x, 0, c] : [c, 0, x];
  return (Math.round((r + m) * 255) << 16) | (Math.round((g + m) * 255) << 8) | Math.round((b + m) * 255);
}

// ---------- fonts ----------
const SMALL_SRC = {
  '0': '###/#.#/#.#/#.#/###', '1': '.#./##./.#./.#./###', '2': '###/..#/###/#../###', '3': '###/..#/.##/..#/###',
  '4': '#.#/#.#/###/..#/..#', '5': '###/#../###/..#/###', '6': '###/#../###/#.#/###', '7': '###/..#/..#/.#./.#.',
  '8': '###/#.#/###/#.#/###', '9': '###/#.#/###/..#/###',
  'A': '.#./#.#/###/#.#/#.#', 'B': '##./#.#/##./#.#/##.', 'C': '.##/#../#../#../.##', 'D': '##./#.#/#.#/#.#/##.',
  'E': '###/#../##./#../###', 'F': '###/#../##./#../#..', 'G': '.##/#../#.#/#.#/.##', 'H': '#.#/#.#/###/#.#/#.#',
  'I': '###/.#./.#./.#./###', 'J': '..#/..#/..#/#.#/.#.', 'K': '#.#/#.#/##./#.#/#.#', 'L': '#../#../#../#../###',
  'M': '#...#/##.##/#.#.#/#...#/#...#', 'N': '#..#/##.#/#.##/#..#/#..#', 'O': '.#./#.#/#.#/#.#/.#.',
  'P': '##./#.#/##./#../#..', 'Q': '.#./#.#/#.#/##./.##', 'R': '##./#.#/##./#.#/#.#', 'S': '.##/#../.#./..#/##.',
  'T': '###/.#./.#./.#./.#.', 'U': '#.#/#.#/#.#/#.#/###', 'V': '#.#/#.#/#.#/#.#/.#.', 'W': '#...#/#...#/#.#.#/##.##/#...#',
  'X': '#.#/#.#/.#./#.#/#.#', 'Y': '#.#/#.#/.#./.#./.#.', 'Z': '###/..#/.#./#../###',
  ' ': '../../../../..', ':': './#/./#/.', '.': '././././#', ',': './././#/#', '-': '.../.../###/.../...',
  '+': '.../.#./###/.#./...', '/': '..#/..#/.#./#../#..', '%': '#.#/..#/.#./#../#.#', '!': '#/#/#/./#',
  '?': '###/..#/.##/.../.#.', '°': '###/#.#/###/.../...', '(': '.#/#./#./#./.#', ')': '#./.#/.#/.#/#.',
  "'": '#/#/././.', '"': '#.#/#.#/.../.../...', '#': '#.#/###/#.#/###/#.#', '_': '.../.../.../.../###',
  '=': '.../###/.../###/...', '<': '..#/.#./#../.#./..#', '>': '#../.#./..#/.#./#..', '*': '.../#.#/.#./#.#/...',
  'Æ': '.###/#.#./####/#.#./#.##', 'Ø': '.##/#.#/###/#.#/##.', 'Å': '.#./.#./#.#/###/#.#', 'Ä': '#.#/.#./#.#/###/#.#',
  'Ö': '#.#/.#./#.#/#.#/.#.', 'Ü': '#.#/.../#.#/#.#/###',
  '&': '.#./#.#/.#./#.#/.##', '@': '.#./#.#/###/#../.##', '$': '.##/##./.#./.##/##.', '[': '##/#./#./#./##',
  ']': '##/.#/.#/.#/##', '|': '#/#/#/#/#', '~': '..../.#.#/#.#./..../....', ';': './#/./#/#',
};
const BIG_SRC = {
  '0': '.###./#...#/#...#/#...#/#...#/#...#/.###.', '1': '..#../.##../..#../..#../..#../..#../.###.',
  '2': '.###./#...#/....#/...#./..#../.#.../#####', '3': '#####/...#./..#../...#./....#/#...#/.###.',
  '4': '...#./..##./.#.#./#..#./#####/...#./...#.', '5': '#####/#..../####./....#/....#/#...#/.###.',
  '6': '..##./.#.../#..../####./#...#/#...#/.###.', '7': '#####/....#/...#./..#../.#.../.#.../.#...',
  '8': '.###./#...#/#...#/.###./#...#/#...#/.###.', '9': '.###./#...#/#...#/.####/....#/...#./.##..',
  ':': '././#/./#/./.', ' ': '../../../../../../..',
};
function compile(src) {
  const out = {};
  for (const [k, v] of Object.entries(src)) {
    const rows = v.split('/');
    out[k] = { w: rows[0].length, rows: rows.map(r => [...r].map(ch => ch === '#')) };
  }
  return out;
}
export const FONTS = { small: { h: 5, g: compile(SMALL_SRC) }, big: { h: 7, g: compile(BIG_SRC) } };

function glyph(font, ch) {
  const f = FONTS[font] || FONTS.small;
  return f.g[ch] || f.g[String(ch).toUpperCase()] || f.g['?'] || f.g[' '];
}
export function textWidth(str, font = 'small') {
  let w = 0;
  for (const ch of String(str)) w += glyph(font, ch).w + 1;
  return Math.max(0, w - 1);
}

// ---------- canvas ----------
export class Canvas {
  constructor(w = W, h = H) { this.w = w; this.h = h; this.px = new Array(w * h).fill(0); }
  set(x, y, c) {
    x = Math.round(x); y = Math.round(y);
    if (x < 0 || y < 0 || x >= this.w || y >= this.h) return;
    this.px[y * this.w + x] = typeof c === 'function' ? c(x, y) : c;
  }
  get(x, y) { return this.px[y * this.w + x]; }
  fill(c) { this.px.fill(c); return this; }
  rect(x, y, w, h, c) { for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) this.set(x + i, y + j, c); return this; }
  hline(x, y, w, c) { return this.rect(x, y, w, 1, c); }
  // color may be a number or (x, y) => number
  text(str, x, y, color = 0xffffff, font = 'small') {
    let cx = x;
    for (const ch of String(str)) {
      const g = glyph(font, ch);
      g.rows.forEach((row, j) => row.forEach((on, i) => { if (on) this.set(cx + i, y + j, color); }));
      cx += g.w + 1;
    }
    return cx - x - 1;
  }
  textCenter(str, y, color, font = 'small', x0 = 0, x1 = this.w) {
    const w = textWidth(str, font);
    return this.text(str, x0 + Math.floor((x1 - x0 - w) / 2), y, color, font);
  }
  // icon = array of 64 ints, -1 = transparent
  icon(pixels, x = 0, y = 0) {
    if (!pixels) return this;
    for (let j = 0; j < 8; j++) for (let i = 0; i < 8; i++) {
      const c = pixels[j * 8 + i];
      if (c != null && c >= 0) this.set(x + i, y + j, c);
    }
    return this;
  }
  toArray() { return this.px.slice(); }
}

// ---------- icons ----------
const ICON_SRC = {
  sun: [{ y: 0xffc400 }, '...y....', '.y.y.y..', '..yyy...', 'yyyyyyy.', '..yyy...', '.y.y.y..', '...y....', '........'],
  moon: [{ y: 0xfff1a8 }, '..yyy...', '.yy.....', 'yy......', 'yy......', 'yy......', '.yy.....', '..yyy...', '........'],
  cloud: [{ w: 0xe8eef5, g: 0x8a97a6 }, '........', '...www..', '..wwwww.', '.wwwwwww', 'wwwwwwww', '.gggggg.', '........', '........'],
  partly: [{ y: 0xffc400, w: 0xe8eef5, g: 0x8a97a6 }, 'y.y.....', '.yyy....', 'yyyww...', '.ywwww..', '.wwwwww.', 'wwwwwwww', '.gggggg.', '........'],
  rain: [{ w: 0xc9d3de, b: 0x3d9bff }, '..www...', '.wwwww..', 'wwwwwwww', 'wwwwwwww', '........', '.b..b..b', 'b..b..b.', '........'],
  snow: [{ w: 0xe8eef5 }, '..www...', '.wwwww..', 'wwwwwwww', 'wwwwwwww', '........', '.w..w..w', '........', 'w..w..w.'],
  storm: [{ g: 0x7d8794, y: 0xffd400 }, '..ggg...', '.ggggg..', 'gggggggg', 'ggggyggg', '...yy...', '..yyyy..', '....y...', '...y....'],
  fog: [{ g: 0x9aa5b1 }, '........', 'gggggg..', '........', '..gggggg', '........', 'gggggg..', '........', '..gggggg'],
  heart: [{ r: 0xff2d55 }, '........', '.rr.rr..', 'rrrrrrr.', 'rrrrrrr.', '.rrrrr..', '..rrr...', '...r....', '........'],
  bell: [{ y: 0xffc400 }, '...y....', '..yyy...', '.yyyyy..', '.yyyyy..', '.yyyyy..', 'yyyyyyy.', '...y....', '........'],
  play: [{ g: 0x2bd96b }, '........', '..g.....', '..gg....', '..ggg...', '..gggg..', '..ggg...', '..gg....', '..g.....'],
  music: [{ c: 0x22d3ee }, '..ccccc.', '..c...c.', '..c...c.', '..c...c.', 'ccc.ccc.', 'ccc.ccc.', '........', '........'],
  server: [{ g: 0x7d8794, l: 0x2bd96b }, 'gggggggg', 'gl.....g', 'gggggggg', '........', 'gggggggg', 'gl.....g', 'gggggggg', '........'],
  gamepad: [{ p: 0x8b5cf6, w: 0xffffff, r: 0xff4d6d }, '........', '........', '.pppppp.', 'pwpppprp', 'wwwpprpr', 'pwpppprp', 'pp....pp', '........'],
  check: [{ g: 0x2bd96b }, '........', '.......g', '......gg', 'g....gg.', 'gg..gg..', '.gggg...', '..gg....', '........'],
  cross: [{ r: 0xff3b30 }, 'r......r', '.r....r.', '..r..r..', '...rr...', '...rr...', '..r..r..', '.r....r.', 'r......r'],
  clock: [{ w: 0xe8eef5, r: 0xff3b30 }, '..wwww..', '.w....w.', 'w...r..w', 'w...r..w', 'w...rr.w', 'w......w', '.w....w.', '..wwww..'],
  calendar: [{ r: 0xff3b30, w: 0xf2f2f2, k: 0x000001 }, 'rrrrrrrr', 'wwwwwwww', 'wkwkwkww', 'wwwwwwww', 'wkwkwkww', 'wwwwwwww', 'wkwkwwww', 'wwwwwwww'],
  block: [{ g: 0x5cb83c, G: 0x3f8f2a, n: 0x8b5a2b, N: 0x6b4220 }, 'gggggggg', 'gGgggGgg', 'ngnnngnn', 'nnnnnnnn', 'nNnnnnNn', 'nnnnnnnn', 'nnNnnnnn', 'nnnnnnnn'],
  globe: [{ b: 0x2f7dff, g: 0x2bd96b }, '..bbbb..', '.bggbbb.', 'bggggbbb', 'bbgggbgb', 'bbbggggb', 'bbbbggbb', '.bbbggb.', '..bbbb..'],
  hourglass: [{ o: 0xff9f1c, y: 0xffe08a }, 'oooooooo', '.o....o.', '..oyyo..', '...oo...', '...oo...', '..o..o..', '.oyyyyo.', 'oooooooo'],
  gear: [{ g: 0x9aa5b1 }, '...gg...', '.gggggg.', '.gg..gg.', 'ggg..ggg', 'ggg..ggg', '.gg..gg.', '.gggggg.', '...gg...'],
  folder: [{ y: 0xffc400, Y: 0xd89a00 }, '........', 'YYY.....', 'YYYYYYYY', 'yyyyyyyy', 'yyyyyyyy', 'yyyyyyyy', 'yyyyyyyy', '........'],
  back: [{ w: 0xe8eef5 }, '........', '..w.....', '.ww.....', 'wwwwwwww', '.ww.....', '..w.....', '........', '........'],
  rotate: [{ c: 0x22d3ee }, '..ccc...', '.c...c..', 'c.....c.', 'c....ccc', 'c.....c.', '.c......', '..ccc...', '........'],
  battery: [{ w: 0xe8eef5, g: 0x2bd96b }, '........', '........', 'wwwwwww.', 'wgggggww', 'wgggggww', 'wwwwwww.', '........', '........'],
  thermo: [{ w: 0xe8eef5, r: 0xff3b30 }, '...w....', '..w.w...', '..wrw...', '..wrw...', '..wrw...', '.wrrrw..', '.wrrrw..', '..www...'],
  drop: [{ b: 0x3d9bff, B: 0x9cd0ff }, '...b....', '...b....', '..bbb...', '.bbbbb..', '.bBbbb..', '.bBbbb..', '..bbb...', '........'],
  phone: [{ g: 0x2bd96b }, '.gg.....', 'ggg.....', 'gg......', 'gg......', '.gg.....', '..gg.gg.', '...ggggg', '....ggg.'],
  chat: [{ b: 0x3d9bff }, '........', '.bbbbbb.', 'bbbbbbbb', 'bbbbbbbb', 'bbbbbbbb', '.bbbbbb.', '.bb.....', 'b.......'],
  mail: [{ w: 0xe8eef5, b: 0x3d9bff }, '........', 'wwwwwwww', 'ww....ww', 'w.w..w.w', 'w..ww..w', 'w......w', 'wwwwwwww', '........'],
  score: [{ r: 0xff3b30, b: 0x3d9bff }, '........', 'rrr..bbb', 'r.r..b.b', 'r.r..b.b', 'r.r..b.b', 'rrr..bbb', '........', '........'],
  update: [{ g: 0x2bd96b, w: 0xe8eef5 }, '...gg...', '...gg...', '.gggggg.', '..gggg..', '...gg...', 'w......w', 'wwwwwwww', '........'],
  candle: [{ y: 0xffd24a, o: 0xff8000, k: 0x302018, w: 0xf2eee4, r: 0xd01818, g: 0x1e7a32 }, '...y....', '...o....', '...k....', '..wwr...', '..wrw...', '..rww...', '..wwr...', 'gggggggg'],
};
export const DEFAULT_ICONS = Object.fromEntries(Object.entries(ICON_SRC).map(([name, [pal, ...rows]]) => [
  name, rows.flatMap(r => [...r].map(ch => (ch === '.' ? -1 : pal[ch] ?? -1))),
]));

// ---------- native (AWTRIX-rendered) payload preview ----------
// Rough static raster of what the clock will show for a text app.
export function rasterNative(n, icons = DEFAULT_ICONS) {
  const c = new Canvas();
  if (n.background) c.fill(hex(n.background));
  const icon = Array.isArray(n.icon) ? n.icon : icons[n.icon];
  const x0 = icon ? 9 : 0;
  if (icon) c.icon(icon, 0, 0);
  const text = Array.isArray(n.text) ? n.text.map(f => f.t).join('') : String(n.text ?? '');
  const col = n.rainbow ? (x) => hsv(x * 12) : hex(n.color || '#ffffff');
  const tw = textWidth(text);
  const x = tw <= W - x0 ? x0 + Math.floor((W - x0 - tw) / 2) : x0;
  c.text(text, x, 1, col);
  if (n.progress != null && n.progress >= 0) {
    const bw = W - x0;
    c.hline(x0, 7, bw, hex(n.progressBC || '#333333'));
    c.hline(x0, 7, Math.round(bw * n.progress / 100), hex(n.progressC || '#2bd96b'));
  }
  return c.toArray();
}
