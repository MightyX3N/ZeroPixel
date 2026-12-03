// Built-in apps. Each app returns either { frame: Canvas } (drawn pixel-perfect by ZeroPixel),
// { native: {...} } (AWTRIX draws it — use for text that needs to scroll), or null (hide from loop).
import { Canvas, hex, scale, mix, hsv, textWidth } from '../../public/shared/pixel.js';
import { pingMinecraft } from '../net/minecraft.js';
import { queryA2S } from '../net/a2s.js';

const DEFAULT_TZ = process.env.TZ || Intl.DateTimeFormat().resolvedOptions().timeZone || 'UTC';
const DAYS = ['Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat', 'Sun'];
const MONTHS = ['JAN', 'FEB', 'MAR', 'APR', 'MAY', 'JUN', 'JUL', 'AUG', 'SEP', 'OCT', 'NOV', 'DEC'];

export function timeParts(date, tz) {
  const f = new Intl.DateTimeFormat('en-US', {
    timeZone: tz || DEFAULT_TZ, hourCycle: 'h23', year: 'numeric', month: 'numeric', day: 'numeric',
    hour: 'numeric', minute: 'numeric', second: 'numeric', weekday: 'short',
  });
  const p = Object.fromEntries(f.formatToParts(date).map(x => [x.type, x.value]));
  return { y: +p.year, mo: +p.month, d: +p.day, h: +p.hour % 24, m: +p.minute, s: +p.second, wd: DAYS.indexOf(p.weekday) };
}

const pad = (n) => String(n).padStart(2, '0');

// Colour helper shared by apps: solid / gradient / rainbow
function painter(s, t = 0) {
  const a = hex(s.color || '#ffffff'), b = hex(s.color2 || '#3d9bff');
  if (s.colorMode === 'rainbow') return (x) => hsv(x * 10 + t * 6);
  if (s.colorMode === 'gradient') return (x) => mix(a, b, Math.min(1, x / 31));
  return a;
}

// Icon + text: drawn by us when it fits, handed to AWTRIX (scrolling) when it doesn't.
export function iconText(ctx, iconName, text, color = '#ffffff', extra = {}) {
  const icon = iconName ? ctx.icon(iconName) : null;
  const x0 = icon ? 9 : 0;
  if (textWidth(text) <= 32 - x0) {
    const c = new Canvas();
    if (icon) c.icon(icon);
    c.textCenter(text, 1, typeof color === 'function' ? color : hex(color), 'small', x0, 32);
    return { frame: c };
  }
  return { native: { text, icon: icon || undefined, color: typeof color === 'function' ? '#ffffff' : color, ...extra } };
}

const colorFields = [
  { key: 'colorMode', label: 'Colour', type: 'select', default: 'solid', options: [['solid', 'Solid'], ['gradient', 'Gradient'], ['rainbow', 'Rainbow']] },
  { key: 'color', label: 'Main colour', type: 'color', default: '#ffffff' },
  { key: 'color2', label: 'Gradient end', type: 'color', default: '#3d9bff', show: { colorMode: 'gradient' } },
];

export const builtinApps = [
  {
    id: 'clock', name: 'Clock', icon: 'clock',
    description: 'Accurate clock driven by the NAS time (NTP synced) — replaces the drifting built-in one.',
    settings: [
      { key: 'style', label: 'Style', type: 'select', default: 'big', options: [['big', 'Big digits'], ['classic', 'Classic'], ['seconds', 'With seconds'], ['calendar', 'Calendar + time']] },
      { key: 'h24', label: '24-hour', type: 'bool', default: true },
      { key: 'tz', label: 'Time zone', type: 'timezone', default: DEFAULT_TZ },
      { key: 'blink', label: 'Blinking colon', type: 'bool', default: true },
      { key: 'weekday', label: 'Weekday bar', type: 'bool', default: true, show: { style: ['big', 'classic'] } },
      ...colorFields,
      { key: 'accent', label: 'Accent colour', type: 'color', default: '#ff3b30' },
    ],
    schedule: () => ({ every: 1000, align: true }),
    render(ctx) {
      const s = ctx.settings, t = timeParts(ctx.now, s.tz);
      const c = new Canvas(), col = painter(s, t.s), accent = hex(s.accent || '#ff3b30');
      let h = t.h;
      if (!s.h24) h = h % 12 || 12;
      const hh = s.h24 ? pad(h) : String(h);
      const colon = !s.blink || t.s % 2 === 0 ? ':' : ' ';
      const weekdayBar = () => {
        for (let i = 0; i < 7; i++) c.hline(2 + i * 4, 7, 3, i === t.wd ? accent : scale(hex(s.color || '#ffffff'), 0.22));
      };
      if (s.style === 'classic') {
        c.textCenter(`${hh}${colon}${pad(t.m)}`, s.weekday !== false ? 1 : 2, col);
        if (s.weekday !== false) weekdayBar();
      } else if (s.style === 'seconds') {
        c.textCenter(`${hh}${colon}${pad(t.m)}${colon}${pad(t.s)}`, 1, col);
        c.hline(0, 7, 32, scale(accent, 0.18));
        c.hline(0, 7, Math.round(32 * (t.s + 1) / 60), accent);
      } else if (s.style === 'calendar') {
        c.rect(0, 0, 8, 2, accent);
        c.rect(0, 2, 8, 6, 0xf2f2f2);
        c.textCenter(pad(t.d), 3, 0x000001, 'small', 0, 8);
        c.textCenter(`${hh}${colon}${pad(t.m)}`, 2, col, 'small', 9, 32);
      } else {
        // big 5x7 digits; colon width reserved so digits never jump
        const str = `${hh}:${pad(t.m)}`;
        const x = Math.floor((32 - textWidth(str, 'big')) / 2);
        const y = s.weekday !== false ? 0 : 1;
        let cx = x;
        for (const ch of str) {
          if (ch === ':') { if (colon === ':') c.text(':', cx, y, col, 'big'); cx += 2; }
          else { c.text(ch, cx, y, col, 'big'); cx += 6; }
        }
        if (s.weekday !== false) weekdayBar();
      }
      return { frame: c };
    },
  },
  {
    id: 'date', name: 'Date', icon: 'calendar', description: 'Today\'s date in your format.',
    settings: [
      { key: 'format', label: 'Format', type: 'select', default: 'dmon', options: [['dmon', '3 DEC'], ['dm', '03.12'], ['md', '12/03'], ['wd', 'THU 03'], ['iso', '26-12-03']] },
      { key: 'showIcon', label: 'Calendar icon', type: 'bool', default: true },
      { key: 'tz', label: 'Time zone', type: 'timezone', default: DEFAULT_TZ },
      ...colorFields,
    ],
    schedule: () => ({ every: 60000, align: true }),
    render(ctx) {
      const s = ctx.settings, t = timeParts(ctx.now, s.tz);
      const text = { dmon: `${t.d} ${MONTHS[t.mo - 1]}`, dm: `${pad(t.d)}.${pad(t.mo)}`, md: `${pad(t.mo)}/${pad(t.d)}`, wd: `${DAYS[t.wd].toUpperCase()} ${pad(t.d)}`, iso: `${String(t.y).slice(2)}-${pad(t.mo)}-${pad(t.d)}` }[s.format] || '';
      return iconText(ctx, s.showIcon !== false ? 'calendar' : null, text, painter(s));
    },
  },
  {
    id: 'text', name: 'Text', icon: 'bell', description: 'Your own text with an icon. Long text scrolls.',
    settings: [
      { key: 'text', label: 'Text', type: 'text', default: 'Hello!' },
      { key: 'icon', label: 'Icon', type: 'icon', default: 'heart' },
      ...colorFields,
    ],
    schedule: () => ({ every: 0 }),
    render(ctx) {
      const s = ctx.settings;
      const extra = s.colorMode === 'rainbow' ? { rainbow: true } : s.colorMode === 'gradient' ? { gradient: [s.color, s.color2] } : {};
      return iconText(ctx, s.icon, s.text || '', s.colorMode === 'solid' || !s.colorMode ? s.color : painter(s), extra);
    },
  },
  {
    id: 'weather', name: 'Weather', icon: 'partly', description: 'Current temperature and conditions (Open-Meteo, no API key).',
    settings: [
      { key: 'lat', label: 'Latitude', type: 'number', default: 55.68 },
      { key: 'lon', label: 'Longitude', type: 'number', default: 12.57 },
      { key: 'unit', label: 'Unit', type: 'select', default: 'celsius', options: [['celsius', '°C'], ['fahrenheit', '°F']] },
      { key: 'color', label: 'Text colour', type: 'color', default: '#ffffff' },
    ],
    schedule: () => ({ every: 10 * 60000 }),
    async render(ctx) {
      const s = ctx.settings;
      const j = await ctx.fetchJson(`https://api.open-meteo.com/v1/forecast?latitude=${s.lat}&longitude=${s.lon}&current=temperature_2m,weather_code,is_day&temperature_unit=${s.unit}`);
      const code = j.current.weather_code, day = j.current.is_day;
      const icon = code >= 95 ? 'storm' : (code >= 71 && code <= 77) || code === 85 || code === 86 ? 'snow'
        : code >= 51 ? 'rain' : code >= 45 ? 'fog' : code === 3 ? 'cloud' : code >= 1 ? (day ? 'partly' : 'cloud') : (day ? 'sun' : 'moon');
      return iconText(ctx, icon, `${Math.round(j.current.temperature_2m)}°`, s.color);
    },
  },
  {
    id: 'minecraft', name: 'Minecraft server', icon: 'block', description: 'Players online on a Java server (pings it directly).',
    settings: [
      { key: 'host', label: 'Host', type: 'text', default: 'localhost' },
      { key: 'port', label: 'Port', type: 'number', default: 25565 },
      { key: 'showMax', label: 'Show max players', type: 'bool', default: true },
      { key: 'hideOffline', label: 'Hide when offline', type: 'bool', default: false },
      { key: 'color', label: 'Text colour', type: 'color', default: '#5cff7a' },
    ],
    schedule: () => ({ every: 30000 }),
    async render(ctx) {
      const s = ctx.settings;
      try {
        const r = await pingMinecraft(s.host, +s.port || 25565);
        return iconText(ctx, 'block', s.showMax ? `${r.online}/${r.max}` : String(r.online), s.color);
      } catch {
        return s.hideOffline ? null : iconText(ctx, 'block', 'OFF', '#ff3b30');
      }
    },
  },
  {
    id: 'source', name: 'Source game server', icon: 'gamepad', description: 'Players on a Garry\'s Mod / CS:S / other Source server (A2S query).',
    settings: [
      { key: 'host', label: 'Host', type: 'text', default: 'localhost' },
      { key: 'port', label: 'Port', type: 'number', default: 27015 },
      { key: 'showMap', label: 'Show map (scrolls)', type: 'bool', default: false },
      { key: 'countBots', label: 'Count bots as players', type: 'bool', default: false },
      { key: 'hideOffline', label: 'Hide when offline', type: 'bool', default: false },
      { key: 'icon', label: 'Icon', type: 'icon', default: 'gamepad' },
      { key: 'color', label: 'Text colour', type: 'color', default: '#ffffff' },
    ],
    schedule: () => ({ every: 30000 }),
    async render(ctx) {
      const s = ctx.settings;
      try {
        const r = await queryA2S(s.host, +s.port || 27015);
        const n = s.countBots ? r.players : r.players - r.bots;
        return iconText(ctx, s.icon, `${n}/${r.max}${s.showMap ? ' ' + r.map : ''}`, s.color);
      } catch {
        return s.hideOffline ? null : iconText(ctx, s.icon, 'OFF', '#ff3b30');
      }
    },
  },
  {
    id: 'jellyfin', name: 'Jellyfin now playing', icon: 'play', description: 'Shows what is playing on your Jellyfin server; hides itself when idle.',
    settings: [
      { key: 'url', label: 'Server URL', type: 'text', default: 'http://192.168.1.10:8096' },
      { key: 'apiKey', label: 'API key', type: 'password', default: '' },
      { key: 'user', label: 'Only this user (optional)', type: 'text', default: '' },
      { key: 'progress', label: 'Progress bar', type: 'bool', default: true },
      { key: 'color', label: 'Text colour', type: 'color', default: '#ffffff' },
    ],
    schedule: () => ({ every: 10000 }),
    async render(ctx) {
      const s = ctx.settings;
      const sessions = await ctx.fetchJson(s.url.replace(/\/+$/, '') + '/Sessions', { headers: { 'X-Emby-Token': s.apiKey } });
      const ses = sessions.find(x => x.NowPlayingItem && (!s.user || x.UserName?.toLowerCase() === s.user.toLowerCase()));
      if (!ses) return null;
      const it = ses.NowPlayingItem;
      const title = it.Type === 'Audio' ? `${(it.Artists || [])[0] || it.AlbumArtist || ''} - ${it.Name}`
        : it.SeriesName ? `${it.SeriesName} S${it.ParentIndexNumber}E${it.IndexNumber}` : it.Name;
      const paused = ses.PlayState?.IsPaused;
      const prog = it.RunTimeTicks ? Math.round(100 * (ses.PlayState?.PositionTicks || 0) / it.RunTimeTicks) : -1;
      return { native: { text: title, icon: ctx.icon(it.Type === 'Audio' ? 'music' : 'play'), color: paused ? '#888888' : s.color, ...(s.progress && prog >= 0 ? { progress: prog, progressC: '#2bd96b', progressBC: '#222222' } : {}) } };
    },
  },
  {
    id: 'http', name: 'HTTP / JSON value', icon: 'globe', description: 'Show any value from a JSON API — e.g. "{value} viewers".',
    settings: [
      { key: 'url', label: 'URL', type: 'text', default: 'https://api.coinbase.com/v2/prices/BTC-USD/spot' },
      { key: 'path', label: 'JSON path', type: 'text', default: 'data.amount' },
      { key: 'template', label: 'Text', type: 'text', default: '${value}' },
      { key: 'round', label: 'Round numbers', type: 'bool', default: true },
      { key: 'header', label: 'Header (optional, "Name: value")', type: 'text', default: '' },
      { key: 'every', label: 'Refresh (seconds)', type: 'number', default: 60 },
      { key: 'icon', label: 'Icon', type: 'icon', default: 'globe' },
      { key: 'color', label: 'Text colour', type: 'color', default: '#ffffff' },
    ],
    schedule: (s) => ({ every: Math.max(5, +s.every || 60) * 1000 }),
    async render(ctx) {
      const s = ctx.settings, headers = {};
      if (s.header?.includes(':')) { const i = s.header.indexOf(':'); headers[s.header.slice(0, i).trim()] = s.header.slice(i + 1).trim(); }
      const j = await ctx.fetchJson(s.url, { headers });
      let v = String(s.path || '').split('.').filter(Boolean).reduce((o, k) => (o == null ? o : o[k]), j);
      if (s.round && v !== '' && !isNaN(v)) v = Math.round(+v).toLocaleString('en-US').replace(/,/g, ' ');
      return iconText(ctx, s.icon, String(s.template || '{value}').replace('{value}', v ?? '?'), s.color);
    },
  },
  {
    id: 'countdown', name: 'Countdown', icon: 'hourglass', description: 'Counts down to a date and time.',
    settings: [
      { key: 'target', label: 'Target', type: 'datetime', default: '' },
      { key: 'done', label: 'Text when reached', type: 'text', default: 'NOW!' },
      { key: 'icon', label: 'Icon', type: 'icon', default: 'hourglass' },
      { key: 'color', label: 'Text colour', type: 'color', default: '#ff9f1c' },
    ],
    schedule: () => ({ every: 1000, align: true }),
    render(ctx) {
      const s = ctx.settings;
      const ms = new Date(s.target).getTime() - ctx.now.getTime();
      if (isNaN(ms)) return iconText(ctx, s.icon, 'SET', s.color);
      if (ms <= 0) return iconText(ctx, s.icon, s.done || 'NOW!', s.color);
      const sec = Math.floor(ms / 1000), d = Math.floor(sec / 86400), h = Math.floor(sec / 3600) % 24, m = Math.floor(sec / 60) % 60;
      const txt = d > 0 ? `${d}D ${h}H` : `${pad(h)}:${pad(m)}:${pad(sec % 60)}`;
      return iconText(ctx, s.icon, txt, s.color);
    },
  },
];
