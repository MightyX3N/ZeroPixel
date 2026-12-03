import http from 'node:http';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { db, save, id, PLUGIN_DIR } from './store.js';
import { loadPlugins, listApps, getApp, makeCtx, defaults, allIcons, pluginErrors } from './apps/index.js';
import { startAll, runner, addRunner, removeRunner, restartAllSchedules, toPixels } from './manager.js';
import { Awtrix, iconToJpeg } from './awtrix.js';

const PORT = +process.env.PORT || 8090;
const PUBLIC = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../public');
const MIME = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css', '.svg': 'image/svg+xml', '.png': 'image/png', '.ico': 'image/x-icon', '.json': 'application/json' };

const routes = [];
const route = (method, pattern, fn) => routes.push({ method, re: new RegExp('^' + pattern.replace(/:(\w+)/g, '(?<$1>[^/]+)') + '$'), fn });

class HttpError extends Error { constructor(code, msg) { super(msg); this.code = code; } }
const need = (v, msg = 'Not found') => { if (!v) throw new HttpError(404, msg); return v; };
const device = (pid) => need(db().devices.find(d => d.id === pid), 'Device not found');

function publicDevice(d) {
  const r = runner(d.id);
  return {
    id: d.id, name: d.name, host: d.host, user: d.user || '', hasPass: !!d.pass,
    status: r ? r.status : { online: false },
    apps: d.apps.map(a => ({ ...a, last: r?.apps.get(a.id)?.last || null })),
  };
}

// ---------------- state ----------------
route('GET', '/api/state', () => ({
  devices: db().devices.map(publicDevice),
  appTypes: listApps(),
  icons: allIcons(),
  customIcons: Object.keys(db().icons),
  pluginErrors,
  tz: process.env.TZ || Intl.DateTimeFormat().resolvedOptions().timeZone,
  serverTime: Date.now(),
}));

// ---------------- devices ----------------
route('POST', '/api/devices', async ({ body }) => {
  if (!body.host) throw new HttpError(400, 'Host / IP is required');
  const dev = { id: id(), name: body.name || 'Pixel Clock', host: body.host.trim(), user: body.user || '', pass: body.pass || '', apps: [] };
  const stats = await new Awtrix(dev).stats().catch(() => null);
  if (!stats?.zeropixel) dev.apps.push({ id: id(), type: 'clock', name: 'Clock', enabled: true, settings: defaults(getApp('clock')) });
  db().devices.push(dev); save();
  addRunner(dev);
  return publicDevice(dev);
});
route('PUT', '/api/devices/:id', ({ p, body }) => {
  const d = device(p.id);
  for (const k of ['name', 'host', 'user']) if (body[k] != null) d[k] = String(body[k]).trim();
  if (body.pass) d.pass = body.pass;
  if (body.clearPass) d.pass = '';
  save(); addRunner(d);
  return publicDevice(d);
});
route('DELETE', '/api/devices/:id', async ({ p }) => {
  const d = device(p.id);
  await runner(d.id)?.removeOurs();
  removeRunner(d.id);
  db().devices = db().devices.filter(x => x !== d); save();
  return { ok: true };
});
route('POST', '/api/scan', async ({ body }) => {
  let base = String(body.subnet || '').trim().replace(/\.\d+\/\d+$/, '').replace(/\.$/, '');
  if (!/^\d+\.\d+\.\d+$/.test(base)) {
    // Prefer the home network over Docker's own 172.16–31.x bridges.
    const ips = Object.values(os.networkInterfaces()).flat().filter(i => i?.family === 'IPv4' && !i.internal).map(i => i.address);
    const ip = ips.find(a => !/^172\.(1[6-9]|2\d|3[01])\./.test(a)) || ips[0];
    base = ip ? ip.split('.').slice(0, 3).join('.') : '192.168.1';
  }
  const found = [];
  const hosts = Array.from({ length: 254 }, (_, i) => `${base}.${i + 1}`);
  await Promise.all(Array.from({ length: 48 }, async () => {
    while (hosts.length) {
      const host = hosts.shift();
      try {
        const r = await fetch(`http://${host}/api/stats`, { signal: AbortSignal.timeout(1500) });
        const j = await r.json();
        if (j && (j.matrix !== undefined || j.uid || j.version)) found.push({ host, version: j.version, uid: j.uid });
      } catch { /* nothing there */ }
    }
  }));
  return { subnet: base, found: found.filter(f => !db().devices.some(d => d.host === f.host)) };
});

route('GET', '/api/devices/:id/screen', async ({ p }) => runner(device(p.id).id).client.screen());
route('GET', '/api/devices/:id/settings', async ({ p }) => runner(device(p.id).id).client.settings());
route('POST', '/api/devices/:id/settings', async ({ p, body }) => runner(device(p.id).id).client.setSettings(body));
route('POST', '/api/devices/:id/command', async ({ p, body }) => {
  const c = runner(device(p.id).id).client;
  switch (body.cmd) {
    case 'power': return c.power(body.on);
    case 'next': return c.next();
    case 'prev': return c.prev();
    case 'reboot': return c.reboot();
    case 'dismiss': return c.dismiss();
    case 'switch': return c.switchTo(body.name);
    case 'sound': return body.rtttl ? c.rtttl(body.rtttl) : c.sound(body.sound);
    case 'moodlight': return c.moodlight(body.value);
    default: throw new HttpError(400, 'Unknown command');
  }
});
route('POST', '/api/devices/:id/fixclock', async ({ p }) => {
  const d = device(p.id), r = runner(d.id);
  let clock = d.apps.find(a => a.type === 'clock');
  if (!clock) { clock = { id: id(), type: 'clock', name: 'Clock', enabled: true, settings: defaults(getApp('clock')) }; d.apps.unshift(clock); }
  clock.enabled = true;
  d.apps = [clock, ...d.apps.filter(a => a !== clock)];
  save();
  await r.client.setSettings({ TIM: false });
  await r.client.reboot().catch(() => {});
  return { ok: true };
});

// ---------------- apps on a device ----------------
route('POST', '/api/devices/:id/apps', async ({ p, body }) => {
  const d = device(p.id), def = need(getApp(body.type), 'Unknown app type');
  const app = { id: id(), type: def.id, name: body.name || def.name, enabled: true, duration: body.duration || '', settings: { ...defaults(def), ...(body.settings || {}) } };
  d.apps.push(app); save();
  await runner(d.id).update(app);
  return publicDevice(d);
});
route('PUT', '/api/devices/:id/apps/:app', async ({ p, body }) => {
  const d = device(p.id), app = need(d.apps.find(a => a.id === p.app));
  if (body.name != null) app.name = body.name;
  if (body.enabled != null) app.enabled = !!body.enabled;
  if (body.duration != null) app.duration = body.duration;
  if (body.settings) app.settings = { ...app.settings, ...body.settings };
  save();
  await runner(d.id).update(app);
  return publicDevice(d);
});
route('DELETE', '/api/devices/:id/apps/:app', async ({ p }) => {
  const d = device(p.id), app = need(d.apps.find(a => a.id === p.app));
  d.apps = d.apps.filter(a => a !== app); save();
  await runner(d.id).removeApp(app);
  return publicDevice(d);
});
route('POST', '/api/devices/:id/order', async ({ p, body }) => {
  const d = device(p.id);
  const order = body.ids || [];
  d.apps.sort((a, b) => order.indexOf(a.id) - order.indexOf(b.id)); save();
  await runner(d.id).syncAll({ clean: true });
  return publicDevice(d);
});
route('POST', '/api/devices/:id/show/:app', async ({ p }) => runner(device(p.id).id).client.switchTo('zp' + p.app));

route('POST', '/api/preview', async ({ body }) => {
  const def = need(getApp(body.type), 'Unknown app type');
  try {
    const result = await def.render(makeCtx(def, body.settings || {}, new Date(), {}));
    return { pixels: toPixels(result, allIcons()), native: !!result?.native, hidden: !result };
  } catch (e) { return { error: String(e.message || e) }; }
});

// ---------------- notifications / webhook ----------------
function notifyPayload(b, kind = 'awtrix') {
  const icons = allIcons();
  const n = {};
  for (const k of ['text', 'color', 'sound', 'rtttl', 'duration', 'hold', 'rainbow', 'wakeup', 'stack', 'repeat', 'effect', 'progress', 'background', 'loopSound', 'scrollSpeed']) {
    if (b[k] !== undefined && b[k] !== '') n[k] = b[k];
  }
  for (const k of ['duration', 'repeat', 'progress', 'scrollSpeed']) if (typeof n[k] === 'string') n[k] = +n[k];
  for (const k of ['hold', 'rainbow', 'wakeup', 'stack', 'loopSound']) if (typeof n[k] === 'string') n[k] = n[k] === 'true' || n[k] === '1';
  if (b.icon) n.icon = icons[b.icon] ? (kind === 'zeropixel' ? icons[b.icon] : iconToJpeg(icons[b.icon])) : b.icon;
  return n;
}
async function sendNotify(devs, b) {
  const res = await Promise.allSettled(devs.map(d => { const r = runner(d.id); return r.client.notify(notifyPayload(b, r.status.kind)); }));
  return { sent: res.filter(r => r.status === 'fulfilled').length, failed: res.filter(r => r.status === 'rejected').length };
}
route('POST', '/api/notify', ({ body }) => sendNotify(db().devices, body));
route('GET', '/api/notify', ({ query }) => sendNotify(db().devices, query));
route('POST', '/api/devices/:id/notify', ({ p, body }) => sendNotify([device(p.id)], body));
route('GET', '/api/devices/:id/notify', ({ p, query }) => sendNotify([device(p.id)], query));

// ---------------- icons ----------------
route('POST', '/api/icons', ({ body }) => {
  const name = String(body.name || '').toLowerCase().replace(/[^a-z0-9_-]/g, '');
  if (!name) throw new HttpError(400, 'Give the icon a name (a-z, 0-9, - and _)');
  if (!Array.isArray(body.pixels) || body.pixels.length !== 64) throw new HttpError(400, 'Icon must be 8x8');
  db().icons[name] = body.pixels.map(v => (v == null || v < 0 ? -1 : v & 0xffffff)); save();
  restartAllSchedules();
  return { name };
});
route('DELETE', '/api/icons/:name', ({ p }) => { delete db().icons[p.name]; save(); return { ok: true }; });

// ---------------- plugins ----------------
const pluginFile = (f) => { if (!/^[\w-]+\.m?js$/.test(f)) throw new HttpError(400, 'File name must look like my-app.js'); return path.join(PLUGIN_DIR, f); };
route('GET', '/api/plugins', () => ({ files: fs.readdirSync(PLUGIN_DIR).filter(f => /\.m?js$/.test(f)), errors: pluginErrors, dir: PLUGIN_DIR }));
route('GET', '/api/plugins/:file', ({ p }) => ({ code: fs.readFileSync(pluginFile(p.file), 'utf8') }));
route('PUT', '/api/plugins/:file', async ({ p, body }) => {
  fs.writeFileSync(pluginFile(p.file), String(body.code ?? ''));
  await loadPlugins(); restartAllSchedules();
  return { errors: pluginErrors, appTypes: listApps() };
});
route('DELETE', '/api/plugins/:file', async ({ p }) => {
  fs.rmSync(pluginFile(p.file), { force: true });
  await loadPlugins(); restartAllSchedules();
  return { ok: true };
});
route('POST', '/api/plugins/reload', async () => { await loadPlugins(); restartAllSchedules(); return { errors: pluginErrors }; });

// ---------------- http plumbing ----------------
async function readBody(req) {
  const chunks = [];
  for await (const c of req) chunks.push(c);
  const s = Buffer.concat(chunks).toString('utf8');
  if (!s) return {};
  try { return JSON.parse(s); } catch { return Object.fromEntries(new URLSearchParams(s)); }
}

function serveStatic(req, res, pathname) {
  const file = path.join(PUBLIC, path.normalize(pathname === '/' ? '/index.html' : pathname));
  if (!file.startsWith(PUBLIC) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) {
    return fs.createReadStream(path.join(PUBLIC, 'index.html')).pipe(res.writeHead(200, { 'Content-Type': MIME['.html'] }));
  }
  res.writeHead(200, { 'Content-Type': MIME[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-cache' });
  fs.createReadStream(file).pipe(res);
}

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, 'http://x');
  if (!url.pathname.startsWith('/api/')) return serveStatic(req, res, decodeURIComponent(url.pathname));
  const hit = routes.find(r => r.method === req.method && r.re.test(url.pathname));
  const send = (code, obj) => { res.writeHead(code, { 'Content-Type': 'application/json', 'Access-Control-Allow-Origin': '*' }); res.end(JSON.stringify(obj ?? { ok: true })); };
  if (req.method === 'OPTIONS') { res.writeHead(204, { 'Access-Control-Allow-Origin': '*', 'Access-Control-Allow-Headers': 'Content-Type', 'Access-Control-Allow-Methods': 'GET,POST,PUT,DELETE' }); return res.end(); }
  if (!hit) return send(404, { error: 'Not found' });
  try {
    const p = url.pathname.match(hit.re).groups || {};
    const body = ['POST', 'PUT'].includes(req.method) ? await readBody(req) : {};
    const out = await hit.fn({ p, body, query: Object.fromEntries(url.searchParams), req });
    send(200, out === undefined || typeof out === 'string' ? { ok: true, result: out } : out);
  } catch (e) {
    send(e.code && e.code < 600 ? e.code : 502, { error: String(e.message || e) });
  }
});

await loadPlugins();
startAll();
server.listen(PORT, () => console.log(`ZeroPixel running on http://localhost:${PORT}  (data: ${path.resolve(PLUGIN_DIR, '..')})`));
