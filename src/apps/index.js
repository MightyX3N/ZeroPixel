import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import * as pixel from '../../public/shared/pixel.js';
import { builtinApps, iconText, timeParts } from './builtin.js';
import { pingMinecraft } from '../net/minecraft.js';
import { queryA2S } from '../net/a2s.js';
import { PLUGIN_DIR, db } from '../store.js';

const registry = new Map(builtinApps.map(a => [a.id, { ...a, builtin: true }]));
export const pluginErrors = {};

export async function loadPlugins() {
  for (const [k, v] of registry) if (!v.builtin) registry.delete(k);
  for (const k of Object.keys(pluginErrors)) delete pluginErrors[k];
  for (const file of fs.readdirSync(PLUGIN_DIR).filter(f => f.endsWith('.js') || f.endsWith('.mjs'))) {
    const full = path.join(PLUGIN_DIR, file);
    try {
      const mod = await import(pathToFileURL(full).href + '?v=' + fs.statSync(full).mtimeMs);
      const app = mod.default;
      if (!app || typeof app.render !== 'function') throw new Error('export default { id, name, settings, schedule, render } is missing render()');
      const id = 'plugin:' + (app.id || file.replace(/\.m?js$/, ''));
      registry.set(id, { settings: [], schedule: () => ({ every: 60000 }), icon: 'globe', description: '', ...app, id, name: app.name || file, file, builtin: false });
    } catch (e) {
      pluginErrors[file] = String(e?.stack || e).split('\n').slice(0, 4).join('\n');
    }
  }
}

export const getApp = (id) => registry.get(id);
export const listApps = () => [...registry.values()].map(a => ({
  id: a.id, name: a.name, description: a.description, icon: a.icon, settings: a.settings || [], builtin: a.builtin, file: a.file,
}));

export function defaults(app) {
  return Object.fromEntries((app.settings || []).map(f => [f.key, f.default ?? '']));
}

export function allIcons() { return { ...pixel.DEFAULT_ICONS, ...db().icons }; }

export function makeCtx(app, settings, now, state = {}) {
  const icons = allIcons();
  const ctx = {
    settings: { ...defaults(app), ...settings }, now, state,
    icon: (name) => (Array.isArray(name) ? name : icons[name]) || null,
    async fetchJson(url, opts = {}) {
      const r = await fetch(url, { ...opts, signal: AbortSignal.timeout(opts.timeout || 8000) });
      if (!r.ok) throw new Error(`HTTP ${r.status} from ${new URL(url).host}`);
      return r.json();
    },
    async fetchText(url, opts = {}) {
      const r = await fetch(url, { ...opts, signal: AbortSignal.timeout(opts.timeout || 8000) });
      if (!r.ok) throw new Error(`HTTP ${r.status} from ${new URL(url).host}`);
      return r.text();
    },
    // helpers for plugins
    pixel, Canvas: pixel.Canvas, timeParts, pingMinecraft, queryA2S,
  };
  ctx.iconText = (...a) => iconText(ctx, ...a);
  return ctx;
}
