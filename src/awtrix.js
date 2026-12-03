// Minimal AWTRIX 3 HTTP client.
import jpeg from 'jpeg-js';
import { toHex } from '../public/shared/pixel.js';

export class Awtrix {
  constructor({ host, user, pass }) {
    this.base = 'http://' + String(host).replace(/^https?:\/\//, '').replace(/\/+$/, '');
    this.auth = user ? 'Basic ' + Buffer.from(`${user}:${pass || ''}`).toString('base64') : null;
  }

  async req(path, { method = 'GET', body, timeout = 4000 } = {}) {
    const headers = {};
    if (this.auth) headers.Authorization = this.auth;
    let payload;
    if (body !== undefined && body !== null && body !== '') {
      payload = typeof body === 'string' ? body : JSON.stringify(body);
      headers['Content-Type'] = 'application/json';
    }
    const res = await fetch(this.base + path, { method, headers, body: payload ?? (method === 'POST' ? '' : undefined), signal: AbortSignal.timeout(timeout) });
    if (!res.ok) throw new Error(`${method} ${path} -> HTTP ${res.status}`);
    const text = await res.text();
    try { return JSON.parse(text); } catch { return text; }
  }

  stats() { return this.req('/api/stats'); }
  loop() { return this.req('/api/loop'); }
  screen() { return this.req('/api/screen'); }
  settings() { return this.req('/api/settings'); }
  setSettings(s) { return this.req('/api/settings', { method: 'POST', body: s }); }
  custom(name, payload) { return this.req('/api/custom?name=' + encodeURIComponent(name), { method: 'POST', body: payload ?? '' }); }
  remove(name) { return this.custom(name, null); }
  notify(payload) { return this.req('/api/notify', { method: 'POST', body: payload }); }
  dismiss() { return this.req('/api/notify/dismiss', { method: 'POST' }); }
  power(on) { return this.req('/api/power', { method: 'POST', body: { power: !!on } }); }
  next() { return this.req('/api/nextapp', { method: 'POST' }); }
  prev() { return this.req('/api/previousapp', { method: 'POST' }); }
  switchTo(name) { return this.req('/api/switch', { method: 'POST', body: { name } }); }
  sound(sound) { return this.req('/api/sound', { method: 'POST', body: { sound } }); }
  rtttl(str) { return this.req('/api/rtttl', { method: 'POST', body: str }); }
  reboot() { return this.req('/api/reboot', { method: 'POST' }); }
  moodlight(m) { return this.req('/api/moodlight', { method: 'POST', body: m ?? '' }); }
}

// 32x8 pixel array -> AWTRIX draw instructions. Picks whichever encoding is smaller:
// horizontal runs (dp/df) or one full bitmap (db).
export function frameToDraw(px, w = 32, h = 8) {
  const runs = [];
  for (let y = 0; y < h; y++) {
    let x = 0;
    while (x < w) {
      const c = px[y * w + x];
      if (!c) { x++; continue; }
      let len = 1;
      while (x + len < w && px[y * w + x + len] === c) len++;
      runs.push(len === 1 ? { dp: [x, y, toHex(c)] } : { df: [x, y, len, 1, toHex(c)] });
      x += len;
    }
  }
  const bitmap = [{ db: [0, 0, w, h, px.map(c => c | 0)] }];
  return JSON.stringify(runs).length <= JSON.stringify(bitmap).length ? runs : bitmap;
}

// 8x8 icon (ints, -1 transparent) -> base64 JPEG for the "icon" field.
export function iconToJpeg(icon) {
  const data = Buffer.alloc(64 * 4);
  icon.forEach((c, i) => {
    const v = c < 0 ? 0 : c;
    data[i * 4] = (v >> 16) & 255; data[i * 4 + 1] = (v >> 8) & 255; data[i * 4 + 2] = v & 255; data[i * 4 + 3] = 255;
  });
  return jpeg.encode({ data, width: 8, height: 8 }, 100).data.toString('base64');
}
