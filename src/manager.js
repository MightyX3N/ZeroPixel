// Keeps each clock in sync: polls status, re-pushes apps after a reboot, runs every app on its schedule.
import { Awtrix, frameToDraw, iconToJpeg } from './awtrix.js';
import { getApp, makeCtx, allIcons } from './apps/index.js';
import { rasterNative, hex, toHex } from '../public/shared/pixel.js';
import { db, save } from './store.js';

const PREFIX = 'zp';
export const devName = (app) => PREFIX + app.id;

// kind: 'awtrix' (AWTRIX 3 firmware) or 'zeropixel' (ZeroPixel's own clock firmware)
export function toPayload(result, app, kind = 'awtrix') {
  if (!result) return null;
  let p;
  if (kind === 'zeropixel') {
    if (result.frame) p = { pixels: result.frame.toArray ? result.frame.toArray() : result.frame };
    else if (result.native) {
      p = { ...result.native };
      if (typeof p.icon === 'string') p.icon = allIcons()[p.icon] || p.icon;
      if (typeof p.color === 'number') p.color = toHex(p.color);
    } else return null;
    if (app?.duration) p.duration = +app.duration;
    return p;
  }
  if (result.frame) {
    p = { draw: frameToDraw(result.frame.toArray ? result.frame.toArray() : result.frame), text: '' };
  } else if (result.native) {
    const n = { ...result.native };
    if (Array.isArray(n.icon)) n.icon = iconToJpeg(n.icon);
    if (typeof n.color === 'number') n.color = toHex(n.color);
    p = n;
  } else return null;
  if (app?.duration) p.duration = +app.duration;
  return p;
}

export function toPixels(result, icons) {
  if (!result) return null;
  if (result.frame) return result.frame.toArray ? result.frame.toArray() : result.frame;
  if (result.native) return rasterNative({ ...result.native, color: typeof result.native.color === 'number' ? toHex(result.native.color) : result.native.color }, icons);
  return null;
}

class DeviceRunner {
  constructor(dev) {
    this.dev = dev;
    this.client = new Awtrix(dev);
    this.status = { online: false, stats: null, rtt: 0, lastSeen: 0, error: null };
    this.apps = new Map(); // app.id -> { timer, last, state, onDevice }
    this.stopped = false;
    this.pollTimer = null;
    this.poll();
  }

  get lead() { return Math.min(400, Math.max(0, this.status.rtt / 2)); }

  stop() {
    this.stopped = true;
    clearTimeout(this.pollTimer);
    for (const a of this.apps.values()) clearTimeout(a.timer);
  }

  async poll() {
    if (this.stopped) return;
    const wasOnline = this.status.online, prevUptime = this.status.stats?.uptime ?? 0;
    try {
      const t0 = Date.now();
      const stats = await this.client.stats();
      const rtt = Date.now() - t0;
      this.status.rtt = this.status.rtt ? Math.round(this.status.rtt * 0.7 + rtt * 0.3) : rtt;
      this.status.kind = stats?.zeropixel ? 'zeropixel' : 'awtrix';
      this.status.stats = stats; this.status.online = true; this.status.lastSeen = Date.now(); this.status.error = null;
      if (!wasOnline || (stats.uptime ?? 0) < prevUptime) await this.syncAll();
    } catch (e) {
      this.status.online = false; this.status.error = String(e.message || e);
    }
    this.pollTimer = setTimeout(() => this.poll(), 5000);
  }

  slot(app) {
    if (!this.apps.has(app.id)) this.apps.set(app.id, { timer: null, last: null, state: {}, onDevice: false });
    return this.apps.get(app.id);
  }

  // Push everything again in the configured order (after boot / reorder).
  async syncAll({ clean = false } = {}) {
    if (clean) await this.removeOurs();
    for (const a of this.apps.values()) a.onDevice = false;
    const enabled = this.dev.apps.filter(a => a.enabled);
    for (let i = 0; i < enabled.length; i++) await this.run(enabled[i], { pos: i });
    for (const app of this.dev.apps) this.schedule(app);
  }

  async removeOurs() {
    try {
      const loop = await this.client.loop();
      for (const name of Object.keys(loop || {})) if (name.startsWith(PREFIX)) await this.client.remove(name).catch(() => {});
    } catch { /* offline */ }
  }

  schedule(app) {
    const s = this.slot(app);
    clearTimeout(s.timer);
    if (!app.enabled || this.stopped) return;
    const def = getApp(app.type);
    if (!def) return;
    const { every = 60000, align = false } = def.schedule?.({ ...app.settings }) || {};
    if (!every) return;
    let target, wait;
    if (align) {
      const now = Date.now() + this.lead + 15;
      target = Math.ceil(now / every) * every;
      wait = target - this.lead - Date.now();
    } else {
      wait = every; target = null;
    }
    s.timer = setTimeout(async () => {
      await this.run(app, { now: target ? new Date(target) : new Date() });
      this.schedule(app);
    }, Math.max(0, wait));
  }

  async run(app, { now = new Date(), pos } = {}) {
    const def = getApp(app.type), s = this.slot(app);
    if (!def) { s.last = { error: `App type "${app.type}" not found`, at: Date.now() }; return; }
    try {
      const ctx = makeCtx(def, app.settings, now, s.state);
      const result = await def.render(ctx);
      const payload = toPayload(result, app, this.status.kind);
      s.last = { pixels: toPixels(result), at: Date.now(), error: null, hidden: !payload };
      if (!this.status.online) return;
      if (!payload) {
        if (s.onDevice) { await this.client.remove(devName(app)); s.onDevice = false; }
        return;
      }
      const sched = def.schedule?.({ ...app.settings }) || {};
      // If ZeroPixel stops, AWTRIX drops live apps instead of showing a frozen clock.
      if (sched.every) payload.lifetime = Math.ceil((sched.every * 3) / 1000) + 10;
      if (pos != null || !s.onDevice) payload.pos = pos ?? this.dev.apps.filter(a => a.enabled).indexOf(app);
      await this.client.custom(devName(app), payload);
      s.onDevice = true;
    } catch (e) {
      s.last = { ...(s.last || {}), error: String(e.message || e), at: Date.now() };
    }
  }

  async update(app) {
    if (!app.enabled) {
      clearTimeout(this.slot(app).timer);
      if (this.status.online) await this.client.remove(devName(app)).catch(() => {});
      this.slot(app).onDevice = false;
      return;
    }
    await this.run(app);
    this.schedule(app);
  }

  async removeApp(app) {
    const s = this.apps.get(app.id);
    if (s) clearTimeout(s.timer);
    this.apps.delete(app.id);
    if (this.status.online) await this.client.remove(devName(app)).catch(() => {});
  }
}

const runners = new Map();

export function startAll() { for (const d of db().devices) runners.set(d.id, new DeviceRunner(d)); }
export function runner(id) { return runners.get(id); }
export function addRunner(dev) { runners.get(dev.id)?.stop(); const r = new DeviceRunner(dev); runners.set(dev.id, r); return r; }
export function removeRunner(id) { runners.get(id)?.stop(); runners.delete(id); }
export function restartAllSchedules() { for (const r of runners.values()) for (const a of r.dev.apps) r.schedule(a); }

export { hex, save };
