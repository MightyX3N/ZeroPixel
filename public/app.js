import { Canvas, DEFAULT_ICONS, rasterNative, hex, toHex, hsv } from './shared/pixel.js';

// ---------------------------------------------------------------- state & helpers
const S = { data: null, view: 'device', devId: localStorage.getItem('zp.dev'), tab: 'apps', devSettings: {}, offset: 0, drag: null };
const $ = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => [...r.querySelectorAll(s)];
const main = $('#main');
const esc = (s) => String(s ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
const curDev = () => S.data?.devices.find((d) => d.id === S.devId);
const appType = (id) => S.data.appTypes.find((t) => t.id === id);

async function api(method, url, body) {
  const r = await fetch(url, { method, headers: body ? { 'Content-Type': 'application/json' } : {}, body: body ? JSON.stringify(body) : undefined });
  const j = await r.json().catch(() => ({}));
  if (!r.ok || j.error) throw new Error(j.error || `HTTP ${r.status}`);
  return j;
}
function toast(msg, bad = false) {
  const t = document.createElement('div');
  t.className = 'toast' + (bad ? ' bad' : '');
  t.textContent = msg;
  $('#toasts').append(t);
  setTimeout(() => t.remove(), bad ? 6000 : 3200);
}
const tryIt = (fn) => async (...a) => { try { return await fn(...a); } catch (e) { toast(e.message, true); } };

// ---------------------------------------------------------------- pixel drawing
function drawLeds(cv, px, { size = 16, glow = true } = {}) {
  const dpr = window.devicePixelRatio || 1;
  cv.width = 32 * size * dpr; cv.height = 8 * size * dpr;
  cv.style.width = 32 * size + 'px'; cv.style.maxWidth = '100%'; cv.style.height = 'auto';
  const g = cv.getContext('2d');
  g.scale(dpr, dpr);
  const pad = Math.max(1, size * 0.12), r = size * 0.24, s = size - pad * 2;
  const rr = (x, y) => { g.beginPath(); g.roundRect(x * size + pad, y * size + pad, s, s, r); g.fill(); };
  g.fillStyle = '#12151d';
  for (let y = 0; y < 8; y++) for (let x = 0; x < 32; x++) if (!px?.[y * 32 + x]) rr(x, y);
  if (!px) return;
  for (let y = 0; y < 8; y++) for (let x = 0; x < 32; x++) {
    const c = px[y * 32 + x];
    if (!c || c < 0) continue;
    const col = toHex(c);
    g.fillStyle = col;
    if (glow) { g.shadowColor = col; g.shadowBlur = size * 0.7; }
    rr(x, y);
  }
  g.shadowBlur = 0;
}
function drawIcon(cv, px) {
  cv.width = 8; cv.height = 8;
  const g = cv.getContext('2d');
  const img = g.createImageData(8, 8);
  (px || []).forEach((c, i) => {
    if (c == null || c < 0) return;
    img.data[i * 4] = (c >> 16) & 255; img.data[i * 4 + 1] = (c >> 8) & 255; img.data[i * 4 + 2] = c & 255; img.data[i * 4 + 3] = 255;
  });
  g.putImageData(img, 0, 0);
}
const iconCanvas = (name) => `<canvas data-icon="${esc(name)}"></canvas>`;
function paintIcons(root = document) {
  $$('canvas[data-icon]', root).forEach((cv) => drawIcon(cv, S.data.icons[cv.dataset.icon]));
}

// ---------------------------------------------------------------- data
async function load() {
  const t0 = Date.now();
  S.data = await api('GET', '/api/state');
  S.offset = S.data.serverTime + (Date.now() - t0) / 2 - Date.now();
  if (!curDev() && S.view === 'device') S.devId = S.data.devices[0]?.id || null;
}
async function refresh() {
  try { await load(); updateLive(); } catch { /* server restarting */ }
}

// ---------------------------------------------------------------- sidebar
function renderSide() {
  $('#devList').innerHTML = S.data.devices.map((d) => `
    <a data-dev="${d.id}" class="${S.view === 'device' && d.id === S.devId ? 'on' : ''}">
      <span class="dot ${d.status.online ? 'ok' : 'bad'}" data-dot="${d.id}"></span>${esc(d.name)}
    </a>`).join('') || '<span class="muted" style="padding:6px 10px;font-size:12.5px">No clocks yet</span>';
  $$('#libNav a').forEach((a) => a.classList.toggle('on', S.view === a.dataset.view));
  $$('#devList a').forEach((a) => a.onclick = () => go('device', a.dataset.dev));
}
$$('#libNav a').forEach((a) => a.onclick = () => go(a.dataset.view));
$('#addDev').onclick = () => addDeviceModal();

function go(view, devId) {
  S.view = view;
  if (devId) { S.devId = devId; localStorage.setItem('zp.dev', devId); }
  render();
}

function render() {
  closeModal();
  renderSide();
  ({ device: renderDevice, icons: renderIcons, plugins: renderPlugins, webhooks: renderWebhooks })[S.view]();
}

// logo + NAS clock
(() => {
  const c = new Canvas();
  c.textCenter('ZEROPX', 1, (x) => hsv(140 + x * 3, 0.75, 0.95));
  const cv = $('#logo'), g = cv.getContext('2d');
  c.px.forEach((p, i) => { g.fillStyle = p ? toHex(p) : '#1a1e28'; g.fillRect((i % 32) * 2, Math.floor(i / 32) * 2, 1.6, 1.6); });
})();
setInterval(() => {
  if (!S.data) return;
  const now = new Date(Date.now() + S.offset);
  $('#nasTime').textContent = now.toLocaleTimeString('en-GB', { timeZone: S.data.tz, hour12: false });
  $('#nasTz').textContent = S.data.tz;
}, 250);

// ---------------------------------------------------------------- device page
function renderDevice() {
  const d = curDev();
  if (!d) {
    const c = new Canvas(); c.textCenter('HELLO', 1, (x) => hsv(120 + x * 6));
    main.innerHTML = `<div class="page"><div class="empty">
      <canvas id="hello"></canvas>
      <h2>Add your Ulanzi TC001</h2>
      <p>Flash it with AWTRIX 3 first, then add it by IP — or let ZeroPixel scan your network.</p>
      <p><button class="btn primary" id="emptyAdd">+ Add clock</button></p></div></div>`;
    drawLeds($('#hello'), c.toArray(), { size: 12 });
    $('#emptyAdd').onclick = () => addDeviceModal();
    return;
  }
  main.innerHTML = `
  <div class="page">
    <div class="card hero">
      <div class="matrix-frame"><div class="live" id="liveTag"><i></i>LIVE</div><canvas id="bigLed"></canvas></div>
      <div class="hero-info">
        <h2>${esc(d.name)} <span id="statusPill"></span></h2>
        <div class="host mono">${esc(d.host)}</div>
        <div class="stats" id="stats"></div>
        <div class="controls">
          <button class="btn icon" data-cmd="prev" title="Previous app">◀</button>
          <button class="btn" id="powerBtn">⏻ Power</button>
          <button class="btn icon" data-cmd="next" title="Next app">▶</button>
          <div class="bright"><span title="Brightness">☀</span><input type="range" min="1" max="255" id="bri">
            <label class="row" style="gap:7px"><span class="sw"><input type="checkbox" id="abri"><i></i></span>Auto</label></div>
          <span class="spacer"></span>
          <button class="btn" id="editDev">Edit</button>
        </div>
      </div>
    </div>
    <div id="clockBanner"></div>
    <div class="tabs">
      ${[['apps', 'Apps'], ['notify', 'Send notification'], ['display', 'Display settings']].map(([k, l]) => `<a data-tab="${k}" class="${S.tab === k ? 'on' : ''}">${l}</a>`).join('')}
    </div>
    <div id="tabBody"></div>
  </div>`;
  drawLeds($('#bigLed'), null, { size: 17 });
  $$('[data-cmd]').forEach((b) => b.onclick = tryIt(() => api('POST', `/api/devices/${d.id}/command`, { cmd: b.dataset.cmd })));
  $('#powerBtn').onclick = tryIt(async () => {
    const on = !(curDev().status.stats?.matrix ?? true);
    await api('POST', `/api/devices/${d.id}/command`, { cmd: 'power', on });
    if (curDev().status.stats) curDev().status.stats.matrix = on;
    updateLive();
  });
  let briT;
  $('#bri').oninput = (e) => { clearTimeout(briT); briT = setTimeout(tryIt(() => api('POST', `/api/devices/${d.id}/settings`, { BRI: +e.target.value, ABRI: false })), 120); $('#abri').checked = false; };
  $('#abri').onchange = tryIt((e) => api('POST', `/api/devices/${d.id}/settings`, { ABRI: e.target.checked }));
  $('#editDev').onclick = () => editDeviceModal(d);
  $$('.tabs a').forEach((a) => a.onclick = () => { S.tab = a.dataset.tab; $$('.tabs a').forEach((x) => x.classList.toggle('on', x === a)); renderTab(); });
  renderTab();
  updateLive();
  loadDevSettings(d);
}

async function loadDevSettings(d) {
  try {
    const s = await api('GET', `/api/devices/${d.id}/settings`);
    S.devSettings[d.id] = s;
    if (curDev()?.id !== d.id) return;
    if ($('#bri') && s.BRI != null) $('#bri').value = s.BRI;
    if ($('#abri')) $('#abri').checked = !!s.ABRI;
    renderBanner();
    if (S.tab === 'display') renderTab();
  } catch { /* offline */ }
}

function renderBanner() {
  const d = curDev(), s = S.devSettings[d?.id], el = $('#clockBanner');
  if (!el) return;
  if (!s || s.TIM !== true) { el.innerHTML = ''; return; }
  el.innerHTML = `<div class="banner"><span class="bi">⏱</span><div>
    <b>The clock's built-in time app is still on</b>
    <span>It keeps its own time, which is why it drifts. Switch to ZeroPixel's clock: it runs on the NAS time (NTP) and arrives on the exact second.</span></div>
    <button class="btn primary" id="fixClock">Fix the clock</button></div>`;
  $('#fixClock').onclick = tryIt(async () => {
    await api('POST', `/api/devices/${d.id}/fixclock`);
    S.devSettings[d.id].TIM = false;
    toast('Built-in clock turned off — the clock is rebooting and will come back with the accurate clock.');
    await load(); renderDevice();
  });
}

function fmtUptime(s) {
  if (s == null) return '–';
  const d = Math.floor(s / 86400), h = Math.floor(s / 3600) % 24, m = Math.floor(s / 60) % 60;
  return d ? `${d}d ${h}h` : h ? `${h}h ${m}m` : `${m}m`;
}

function updateLive() {
  renderSide();
  const d = curDev();
  if (S.view !== 'device' || !d || !$('#stats')) return;
  const st = d.status.stats || {};
  $('#statusPill').outerHTML = `<span id="statusPill" class="pill ${d.status.online ? 'ok' : 'bad'}">${d.status.online ? '● Online' : '● Offline'}</span>`;
  const items = [
    ['Battery', st.bat != null ? st.bat + '%' : '–'], ['Wi-Fi', st.wifi_signal != null ? st.wifi_signal + ' dBm' : '–'],
    ['Temperature', st.temp != null ? st.temp + '°' : '–'], ['Humidity', st.hum != null ? st.hum + '%' : '–'],
    ['Light', st.lux != null ? Math.round(st.lux) + ' lx' : '–'], ['Uptime', fmtUptime(st.uptime)],
    ['Firmware', st.version || '–'], ['Ping', d.status.online ? d.status.rtt + ' ms' : '–'],
  ];
  $('#stats').innerHTML = items.map(([k, v]) => `<div class="stat"><span>${k}</span><b>${esc(v)}</b></div>`).join('');
  $('#powerBtn').innerHTML = st.matrix === false ? '⏻ Turn on' : '⏻ Turn off';
  for (const a of d.apps) {
    const cv = $(`canvas[data-mini="${a.id}"]`);
    if (cv) drawLeds(cv, a.last?.pixels, { size: 4, glow: false });
    const stEl = $(`[data-st="${a.id}"]`);
    if (stEl) stEl.innerHTML = appStatus(a);
  }
}

function appStatus(a) {
  const t = appType(a.type);
  const parts = [esc(t?.name || a.type)];
  if (!t) return `<span class="err">Missing app type "${esc(a.type)}"</span>`;
  if (a.last?.error) parts.push(`<span class="err">${esc(a.last.error)}</span>`);
  else if (a.last?.hidden) parts.push('hidden — nothing to show');
  if (a.duration) parts.push(`${a.duration}s`);
  return parts.join(' · ');
}

// live screen mirror
let screenBusy = false;
setInterval(async () => {
  const d = curDev(), cv = $('#bigLed');
  if (S.view !== 'device' || !d || !cv || screenBusy || document.hidden) return;
  screenBusy = true;
  try {
    if (!d.status.online) throw new Error('offline');
    const px = await api('GET', `/api/devices/${d.id}/screen`);
    if (Array.isArray(px)) drawLeds(cv, px, { size: 17 });
    $('#liveTag')?.classList.add('on');
  } catch {
    $('#liveTag')?.classList.remove('on');
    drawLeds(cv, d.apps.find((a) => a.enabled && a.last?.pixels)?.last.pixels, { size: 17 });
  }
  screenBusy = false;
}, 300);

function renderTab() {
  ({ apps: renderAppsTab, notify: renderNotifyTab, display: renderDisplayTab })[S.tab]();
}

// ---------------------------------------------------------------- apps tab
function renderAppsTab() {
  const d = curDev();
  $('#tabBody').innerHTML = `
    <div class="row" style="margin-bottom:12px">
      <span class="muted">Drag to change the order they rotate in. Apps update by themselves in the background.</span>
      <span class="spacer"></span><button class="btn primary" id="addApp">+ Add app</button>
    </div>
    <div class="applist" id="applist">
      ${d.apps.map((a) => `
      <div class="approw ${a.enabled ? '' : 'off'}" draggable="true" data-app="${a.id}">
        <div class="grip" title="Drag">⋮⋮</div>
        <canvas class="mini" data-mini="${a.id}"></canvas>
        <div class="meta"><b>${esc(a.name)}</b><span data-st="${a.id}">${appStatus(a)}</span></div>
        <div class="acts">
          <button class="btn sm" data-act="show" ${a.enabled && d.status.online ? '' : 'disabled'}>Show now</button>
          <button class="btn sm" data-act="edit">Edit</button>
          <button class="btn sm icon danger" data-act="del" title="Remove">✕</button>
          <label class="sw" title="Enabled"><input type="checkbox" data-act="toggle" ${a.enabled ? 'checked' : ''}><i></i></label>
        </div>
      </div>`).join('') || '<div class="card empty" style="padding:40px">No apps yet.</div>'}
    </div>`;
  $('#addApp').onclick = () => galleryModal();
  $$('.approw').forEach((row) => {
    const a = d.apps.find((x) => x.id === row.dataset.app);
    row.querySelector('[data-act=edit]').onclick = () => editorModal(a.type, a);
    row.querySelector('[data-act=show]').onclick = tryIt(() => api('POST', `/api/devices/${d.id}/show/${a.id}`));
    row.querySelector('[data-act=del]').onclick = tryIt(async () => {
      if (!confirm(`Remove "${a.name}"?`)) return;
      await api('DELETE', `/api/devices/${d.id}/apps/${a.id}`); await load(); renderAppsTab(); updateLive();
    });
    row.querySelector('[data-act=toggle]').onchange = tryIt(async (e) => {
      await api('PUT', `/api/devices/${d.id}/apps/${a.id}`, { enabled: e.target.checked }); await load(); renderAppsTab(); updateLive();
    });
    row.ondragstart = (e) => { S.drag = a.id; row.classList.add('drag'); e.dataTransfer.effectAllowed = 'move'; };
    row.ondragend = () => { row.classList.remove('drag'); $$('.approw').forEach((r) => r.classList.remove('over')); };
    row.ondragover = (e) => { e.preventDefault(); $$('.approw').forEach((r) => r.classList.toggle('over', r === row)); };
    row.ondrop = tryIt(async (e) => {
      e.preventDefault();
      if (!S.drag || S.drag === a.id) return;
      const ids = d.apps.map((x) => x.id).filter((x) => x !== S.drag);
      const after = e.offsetY > row.offsetHeight / 2;
      ids.splice(ids.indexOf(a.id) + (after ? 1 : 0), 0, S.drag);
      await api('POST', `/api/devices/${d.id}/order`, { ids });
      await load(); renderAppsTab(); updateLive();
      toast('Order saved and pushed to the clock');
    });
  });
  updateLive();
}

// ---------------------------------------------------------------- modals
function modal(html, { narrow = false } = {}) {
  const w = $('#modal');
  w.innerHTML = `<div class="modal ${narrow ? 'narrow' : ''}">${html}</div>`;
  w.classList.add('open');
  w.onclick = (e) => { if (e.target === w) closeModal(); };
  $$('[data-close]', w).forEach((b) => b.onclick = closeModal);
  return w;
}
let modalCleanup = null;
function closeModal() {
  $('#modal').classList.remove('open'); $('#modal').innerHTML = '';
  modalCleanup?.(); modalCleanup = null;
}
document.addEventListener('keydown', (e) => { if (e.key === 'Escape') closeModal(); });

function galleryModal() {
  const w = modal(`
    <div class="modal-h"><h2>Add an app</h2><button class="btn icon" data-close>✕</button></div>
    <div class="modal-b"><div class="gallery">
      ${S.data.appTypes.map((t) => `<button class="gal" data-type="${esc(t.id)}">${iconCanvas(t.icon)}
        <div><b>${esc(t.name)}${t.builtin ? '' : '<span class="tag">PLUGIN</span>'}</b><span>${esc(t.description || '')}</span></div></button>`).join('')}
    </div></div>`);
  paintIcons(w);
  $$('.gal', w).forEach((b) => b.onclick = () => editorModal(b.dataset.type));
}

function tzOptions(sel) {
  const zones = Intl.supportedValuesOf ? Intl.supportedValuesOf('timeZone') : [sel];
  if (!zones.includes(sel)) zones.unshift(sel);
  return zones.map((z) => `<option ${z === sel ? 'selected' : ''}>${esc(z)}</option>`).join('');
}

function iconStrip(key, value, { allowNone = true } = {}) {
  const names = Object.keys(S.data.icons);
  return `<input type="hidden" data-k="${key}" value="${esc(value || '')}">
    <div class="iconstrip" data-strip="${key}">
      ${allowNone ? `<button type="button" class="none ${!value ? 'on' : ''}" data-v="">None</button>` : ''}
      ${names.map((n) => `<button type="button" title="${esc(n)}" data-v="${esc(n)}" class="${n === value ? 'on' : ''}">${iconCanvas(n)}</button>`).join('')}
    </div>`;
}
function wireStrips(root, onChange) {
  $$('[data-strip]', root).forEach((strip) => {
    const input = $(`input[data-k="${strip.dataset.strip}"]`, root);
    $$('button', strip).forEach((b) => b.onclick = () => {
      $$('button', strip).forEach((x) => x.classList.toggle('on', x === b));
      input.value = b.dataset.v; onChange?.();
    });
  });
}

function fieldHtml(f, v) {
  const show = f.show ? ` data-show='${esc(JSON.stringify(f.show))}'` : '';
  if (f.type === 'bool') {
    return `<div class="field inline"${show}><label>${esc(f.label)}</label><label class="sw"><input type="checkbox" data-k="${f.key}" ${v ? 'checked' : ''}><i></i></label></div>`;
  }
  let input;
  switch (f.type) {
    case 'select': input = `<select data-k="${f.key}">${f.options.map(([val, l]) => `<option value="${esc(val)}" ${String(val) === String(v) ? 'selected' : ''}>${esc(l)}</option>`).join('')}</select>`; break;
    case 'color': input = `<input type="color" data-k="${f.key}" value="${esc(v || '#ffffff')}">`; break;
    case 'number': input = `<input type="number" step="any" data-k="${f.key}" value="${esc(v)}">`; break;
    case 'password': input = `<input type="password" data-k="${f.key}" value="${esc(v)}" autocomplete="off">`; break;
    case 'timezone': input = `<select data-k="${f.key}">${tzOptions(v)}</select>`; break;
    case 'datetime': input = `<input type="datetime-local" data-k="${f.key}" value="${esc(v)}">`; break;
    case 'icon': input = iconStrip(f.key, v); break;
    default: input = `<input type="text" data-k="${f.key}" value="${esc(v)}">`;
  }
  return `<div class="field"${show}><label>${esc(f.label)}</label>${input}${f.help ? `<small>${esc(f.help)}</small>` : ''}</div>`;
}
function collect(root) {
  const out = {};
  $$('[data-k]', root).forEach((el) => {
    out[el.dataset.k] = el.type === 'checkbox' ? el.checked : el.type === 'number' ? (el.value === '' ? '' : +el.value) : el.value;
  });
  return out;
}
function applyShow(root) {
  const vals = collect(root);
  $$('[data-show]', root).forEach((el) => {
    const cond = JSON.parse(el.dataset.show);
    el.style.display = Object.entries(cond).every(([k, v]) => (Array.isArray(v) ? v : [v]).includes(vals[k])) ? '' : 'none';
  });
}

function editorModal(typeId, existing) {
  const d = curDev(), t = appType(typeId);
  if (!t) return toast('That app type no longer exists', true);
  const vals = { ...Object.fromEntries(t.settings.map((f) => [f.key, f.default])), ...(existing?.settings || {}) };
  const w = modal(`
    <div class="modal-h"><h2>${existing ? 'Edit' : 'Add'} · ${esc(t.name)}</h2><button class="btn icon" data-close>✕</button></div>
    <div class="modal-b"><div class="editor">
      <div class="form" id="appForm">
        <div class="form two">
          <div class="field"><label>Name</label><input type="text" id="appName" value="${esc(existing?.name || t.name)}"></div>
          <div class="field"><label>Seconds on screen</label><input type="number" min="1" id="appDur" placeholder="Clock default" value="${esc(existing?.duration || '')}"></div>
        </div>
        ${t.settings.map((f) => fieldHtml(f, vals[f.key])).join('')}
      </div>
      <div class="pv">
        <div class="matrix-frame"><canvas id="pvLed"></canvas></div>
        <div class="note" id="pvNote">${esc(t.description || '')}</div>
      </div>
    </div></div>
    <div class="modal-f">
      ${existing ? '' : '<button class="btn left" id="backGal">← All apps</button>'}
      <button class="btn" data-close>Cancel</button>
      <button class="btn primary" id="saveApp">${existing ? 'Save' : 'Add to clock'}</button>
    </div>`);
  const form = $('#appForm', w);
  paintIcons(w);
  let timer, seq = 0;
  const preview = async () => {
    const my = ++seq;
    try {
      const r = await api('POST', '/api/preview', { type: typeId, settings: collect(form) });
      if (my !== seq || !$('#pvLed')) return;
      drawLeds($('#pvLed'), r.pixels, { size: 9.6 });
      $('#pvNote').innerHTML = r.error ? `<span style="color:var(--bad)">${esc(r.error)}</span>`
        : r.hidden ? 'Nothing to show right now — the app stays hidden from the loop until there is.'
        : r.native ? 'Long text is drawn and scrolled by the clock itself; this preview shows the start.'
        : esc(t.description || '');
    } catch (e) { $('#pvNote').textContent = e.message; }
  };
  const onChange = () => { applyShow(form); clearTimeout(timer); timer = setTimeout(preview, 250); };
  form.addEventListener('input', onChange);
  form.addEventListener('change', onChange);
  wireStrips(form, onChange);
  applyShow(form); preview();
  const live = setInterval(preview, typeId === 'clock' || typeId === 'countdown' ? 1000 : 60000);
  modalCleanup = () => clearInterval(live);
  $('#backGal', w)?.addEventListener('click', galleryModal);
  $('#saveApp', w).onclick = tryIt(async () => {
    const body = { name: $('#appName').value || t.name, duration: $('#appDur').value, settings: collect(form) };
    if (existing) await api('PUT', `/api/devices/${d.id}/apps/${existing.id}`, body);
    else await api('POST', `/api/devices/${d.id}/apps`, { type: typeId, ...body });
    closeModal(); await load(); renderAppsTab();
    toast(existing ? 'Saved' : `${t.name} added`);
  });
}

function deviceForm(d = {}) {
  return `<div class="form">
    <div class="field"><label>Name</label><input type="text" id="dvName" value="${esc(d.name || 'Pixel Clock')}"></div>
    <div class="field"><label>IP address / host</label><input type="text" id="dvHost" class="mono" placeholder="192.168.1.50" value="${esc(d.host || '')}"></div>
    <div class="form two">
      <div class="field"><label>Username <span class="muted">(only if you set one in AWTRIX)</span></label><input type="text" id="dvUser" value="${esc(d.user || '')}"></div>
      <div class="field"><label>Password</label><input type="password" id="dvPass" placeholder="${d.hasPass ? '•••••• (unchanged)' : ''}"></div>
    </div></div>`;
}

function addDeviceModal() {
  const w = modal(`
    <div class="modal-h"><h2>Add a clock</h2><button class="btn icon" data-close>✕</button></div>
    <div class="modal-b">
      ${deviceForm()}
      <div class="card" style="margin-top:16px;background:var(--panel2)">
        <div class="row"><b>Find it automatically</b><span class="spacer"></span>
          <input type="text" id="scanNet" class="mono" placeholder="192.168.1" style="width:140px">
          <button class="btn sm" id="scanBtn">Scan network</button></div>
        <div class="found" id="found"><span class="muted" style="font-size:12.5px">Leave the subnet empty to scan the network the NAS is on.</span></div>
      </div>
    </div>
    <div class="modal-f"><button class="btn" data-close>Cancel</button><button class="btn primary" id="saveDev">Add clock</button></div>`, { narrow: true });
  $('#scanBtn', w).onclick = tryIt(async () => {
    $('#scanBtn').disabled = true; $('#found').innerHTML = '<span class="muted">Scanning… (takes ~10 seconds)</span>';
    try {
      const r = await api('POST', '/api/scan', { subnet: $('#scanNet').value });
      $('#found').innerHTML = r.found.length
        ? r.found.map((f) => `<button class="btn" data-host="${esc(f.host)}">⬤ <span class="mono">${esc(f.host)}</span> <span class="muted">AWTRIX ${esc(f.version || '')}</span></button>`).join('')
        : `<span class="muted">No new clocks found on ${esc(r.subnet)}.x</span>`;
      $$('#found [data-host]').forEach((b) => b.onclick = () => { $('#dvHost').value = b.dataset.host; });
    } finally { if ($('#scanBtn')) $('#scanBtn').disabled = false; }
  });
  $('#saveDev', w).onclick = tryIt(async () => {
    const dev = await api('POST', '/api/devices', { name: $('#dvName').value, host: $('#dvHost').value, user: $('#dvUser').value, pass: $('#dvPass').value });
    await load(); go('device', dev.id);
    setTimeout(refresh, 1500);
  });
}

function editDeviceModal(d) {
  const w = modal(`
    <div class="modal-h"><h2>Edit clock</h2><button class="btn icon" data-close>✕</button></div>
    <div class="modal-b">${deviceForm(d)}</div>
    <div class="modal-f">
      <button class="btn danger left" id="delDev">Remove clock</button>
      <button class="btn" id="rebootDev">Reboot</button>
      <button class="btn" data-close>Cancel</button><button class="btn primary" id="saveDev">Save</button>
    </div>`, { narrow: true });
  $('#saveDev', w).onclick = tryIt(async () => {
    const body = { name: $('#dvName').value, host: $('#dvHost').value, user: $('#dvUser').value };
    if ($('#dvPass').value) body.pass = $('#dvPass').value;
    if (!body.user) body.clearPass = true;
    await api('PUT', `/api/devices/${d.id}`, body); await load(); render();
  });
  $('#rebootDev', w).onclick = tryIt(async () => { await api('POST', `/api/devices/${d.id}/command`, { cmd: 'reboot' }); toast('Rebooting…'); });
  $('#delDev', w).onclick = tryIt(async () => {
    if (!confirm(`Remove ${d.name}? Its ZeroPixel apps are taken off the clock.`)) return;
    await api('DELETE', `/api/devices/${d.id}`); S.devId = null; await load(); render();
  });
}

// ---------------------------------------------------------------- notify tab
const RTTTL = {
  '': 'No sound',
  'beep:d=16,o=6,b=200:c,p,c': 'Beep',
  'chime:d=8,o=6,b=180:e,g,2c7': 'Chime',
  'rise:d=16,o=5,b=200:c,e,g,c6,e6,4g6': 'Rise',
  'alert:d=16,o=6,b=240:a,p,a,p,a,p,4a': 'Alert',
  custom: 'Custom RTTTL…',
};
function renderNotifyTab() {
  const d = curDev();
  $('#tabBody').innerHTML = `
  <div class="card"><div class="editor">
    <div class="form" id="nf">
      <div class="field"><label>Message</label><input type="text" data-k="text" value="Hello from ZeroPixel!"></div>
      <div class="field"><label>Icon</label>${iconStrip('icon', 'bell')}</div>
      <div class="form two">
        <div class="field"><label>Colour</label><input type="color" data-k="color" value="#ffffff"></div>
        <div class="field"><label>Seconds on screen</label><input type="number" data-k="duration" value="8" min="1"></div>
      </div>
      <div class="form two">
        <div class="field"><label>Sound</label><select data-k="rtttl">${Object.entries(RTTTL).map(([k, v]) => `<option value="${esc(k)}">${v}</option>`).join('')}</select></div>
        <div class="field" data-show='{"rtttl":"custom"}'><label>RTTTL string</label><input type="text" data-k="custom" class="mono" placeholder="name:d=8,o=5,b=120:c,e,g"></div>
      </div>
      <div class="form two">
        <div class="field inline"><label>Rainbow text</label><label class="sw"><input type="checkbox" data-k="rainbow"><i></i></label></div>
        <div class="field inline"><label>Stay until dismissed</label><label class="sw"><input type="checkbox" data-k="hold"><i></i></label></div>
        <div class="field inline"><label>Wake the screen if off</label><label class="sw"><input type="checkbox" data-k="wakeup" checked><i></i></label></div>
        <div class="field inline"><label>Send to every clock</label><label class="sw"><input type="checkbox" data-k="all"><i></i></label></div>
      </div>
    </div>
    <div class="pv">
      <div class="matrix-frame"><canvas id="nLed"></canvas></div>
      <div class="row"><button class="btn primary" id="sendN">Send now</button><button class="btn" id="dismissN">Dismiss held</button></div>
      <div class="note">Want this from scripts, servers or Home Assistant? See <a style="color:var(--accent)" id="toApi">Notifications API</a>.</div>
    </div>
  </div></div>`;
  const f = $('#nf');
  paintIcons(f);
  const pv = () => {
    applyShow(f);
    const v = collect(f);
    drawLeds($('#nLed'), rasterNative({ text: v.text, icon: v.icon || undefined, color: v.color, rainbow: v.rainbow }, S.data.icons), { size: 9.6 });
  };
  f.addEventListener('input', pv); f.addEventListener('change', pv); wireStrips(f, pv); pv();
  $('#toApi').onclick = () => go('webhooks');
  $('#dismissN').onclick = tryIt(() => api('POST', `/api/devices/${d.id}/command`, { cmd: 'dismiss' }));
  $('#sendN').onclick = tryIt(async () => {
    const v = collect(f);
    const body = { text: v.text, icon: v.icon, color: v.color, duration: v.duration, rainbow: v.rainbow, hold: v.hold, wakeup: v.wakeup };
    const r = v.rtttl === 'custom' ? v.custom : v.rtttl;
    if (r) body.rtttl = r;
    const res = await api('POST', v.all ? '/api/notify' : `/api/devices/${d.id}/notify`, body);
    toast(res.failed ? `Sent to ${res.sent}, ${res.failed} failed` : 'Sent');
  });
}

// ---------------------------------------------------------------- display tab
const DISPLAY = [
  ['Screen', [
    ['ATRANS', 'Switch apps automatically', 'bool'], ['ATIME', 'Seconds per app', 'number'],
    ['TEFF', 'Transition', 'select', ['Random', 'Slide', 'Dim', 'Zoom', 'Rotate', 'Pixelate', 'Curtain', 'Ripple', 'Blink', 'Reload', 'Fade'].map((l, i) => [i, l])],
    ['TSPEED', 'Transition time (ms)', 'number'], ['SSPEED', 'Scroll speed (%)', 'number'],
    ['UPPERCASE', 'Uppercase text', 'bool'],
    ['OVERLAY', 'Weather overlay', 'select', [['clear', 'None'], ['snow', 'Snow'], ['rain', 'Rain'], ['drizzle', 'Drizzle'], ['storm', 'Storm'], ['thunder', 'Thunder'], ['frost', 'Frost']]],
    ['TCOL', 'Default text colour', 'color'],
  ]],
  ['Sound & buttons', [['VOL', 'Volume (0–30)', 'number'], ['BLOCKN', 'Lock the buttons on the clock', 'bool']]],
  ['Built-in apps (change needs a reboot)', [
    ['TIM', 'Built-in time (drifts — use ZeroPixel Clock instead)', 'bool'], ['DAT', 'Built-in date', 'bool'],
    ['TEMP', 'Temperature', 'bool'], ['HUM', 'Humidity', 'bool'], ['BAT', 'Battery', 'bool'],
  ]],
];
function renderDisplayTab() {
  const d = curDev(), s = S.devSettings[d.id];
  if (d.status.kind === 'zeropixel') {
    $('#tabBody').innerHTML = `<div class="card"><h3>This clock runs the ZeroPixel firmware</h3>
      <p class="muted">It keeps its own time and runs its own apps. Its display settings, time zone, Wi-Fi and firmware updates are on its own page. Apps you add here are sent to it on top of its own.</p>
      <a class="btn primary" href="http://${esc(d.host)}" target="_blank">Open the clock's page</a></div>`;
    return;
  }
  if (!s) {
    $('#tabBody').innerHTML = `<div class="card empty" style="padding:40px">${d.status.online ? 'Loading settings…' : 'The clock is offline — settings can be changed once it is reachable.'}</div>`;
    return;
  }
  const val = (k, type) => type === 'color' && Array.isArray(s[k]) ? toHex(hex(s[k])) : type === 'color' && typeof s[k] === 'number' ? toHex(s[k]) : s[k];
  $('#tabBody').innerHTML = `<div class="form two" id="dispForm">
    ${DISPLAY.map(([title, fields]) => `<div class="card"><h3>${title}</h3><div class="form">
      ${fields.map(([k, label, type, options]) => fieldHtml({ key: k, label, type, options }, val(k, type) ?? (type === 'color' ? '#ffffff' : ''))).join('')}
    </div></div>`).join('')}
    <div class="card"><h3>Apply</h3><div class="form">
      <span class="muted">Only changed settings are sent.</span>
      <div class="row"><button class="btn primary" id="saveDisp">Save to clock</button><button class="btn" id="rebootDisp">Reboot clock</button></div>
    </div></div></div>`;
  const before = collect($('#dispForm'));
  $('#saveDisp').onclick = tryIt(async () => {
    const now = collect($('#dispForm')), changed = {};
    for (const k of Object.keys(now)) if (now[k] !== before[k]) changed[k] = k === 'TEFF' ? +now[k] : now[k];
    if (!Object.keys(changed).length) return toast('Nothing changed');
    await api('POST', `/api/devices/${d.id}/settings`, changed);
    Object.assign(s, changed); Object.assign(before, now);
    const needsBoot = ['TIM', 'DAT', 'TEMP', 'HUM', 'BAT'].some((k) => k in changed);
    toast(needsBoot ? 'Saved — reboot the clock to apply the built-in app changes' : 'Saved');
    renderBanner();
  });
  $('#rebootDisp').onclick = tryIt(async () => { await api('POST', `/api/devices/${d.id}/command`, { cmd: 'reboot' }); toast('Rebooting…'); });
}

// ---------------------------------------------------------------- icons page
const PALETTE = ['#ffffff', '#9aa5b1', '#4b5563', '#000001', '#ff3b30', '#ff9f1c', '#ffc400', '#fff1a8', '#2bd96b', '#3ee0a1', '#22d3ee', '#3d9bff', '#2f4dff', '#8b5cf6', '#ff2d95', '#8b5a2b'];
const ED = { px: new Array(64).fill(-1), color: '#ffc400', tool: 'pen', name: '' };
function renderIcons() {
  const custom = new Set(S.data.customIcons);
  main.innerHTML = `<div class="page">
    <div class="page-h"><div><h1>Icons</h1><p>8×8 icons for your apps and notifications. Click one to copy it into the editor.</p></div></div>
    <div class="iconpage">
      <div class="card"><div class="icongrid">
        ${Object.keys(S.data.icons).map((n) => `<div class="ic" data-n="${esc(n)}">${custom.has(n) ? '<i class="own" title="Yours"></i>' : ''}${iconCanvas(n)}<span>${esc(n)}</span></div>`).join('')}
      </div></div>
      <div class="card form">
        <h3 style="margin:0">Editor</h3>
        <div class="paint" id="paint">${'<div></div>'.repeat(64)}</div>
        <div class="tools">
          ${[['pen', '✎ Pen'], ['erase', '⌫ Erase'], ['fill', '◧ Fill'], ['pick', '⊙ Pick']].map(([k, l]) => `<button class="btn sm ${ED.tool === k ? 'on' : ''}" data-tool="${k}">${l}</button>`).join('')}
          <span class="spacer"></span><button class="btn sm" id="clr">Clear</button>
        </div>
        <div class="row"><input type="color" id="edColor" value="${ED.color}" style="width:52px"><div class="swatches">${PALETTE.map((c) => `<button style="background:${c}" data-c="${c}"></button>`).join('')}</div></div>
        <div class="row"><button class="btn sm" id="imp">Import image…</button><input type="file" id="impFile" accept="image/*" hidden><span class="muted" style="font-size:12px">PNG/GIF/JPG, scaled to 8×8</span></div>
        <div class="field"><label>Name</label><input type="text" id="edName" value="${esc(ED.name)}" placeholder="my-icon"></div>
        <div class="row"><button class="btn primary" id="saveIcon">Save icon</button><button class="btn danger" id="delIcon" style="display:none">Delete</button></div>
      </div>
    </div></div>`;
  paintIcons(main);
  const cells = $$('#paint div');
  const draw = () => {
    cells.forEach((c, i) => { c.style.background = ED.px[i] >= 0 ? toHex(ED.px[i]) : ''; });
    $('#delIcon').style.display = custom.has($('#edName').value) ? '' : 'none';
  };
  const flood = (i, from, to) => {
    const st = [i];
    while (st.length) {
      const k = st.pop();
      if (k < 0 || k > 63 || ED.px[k] !== from || from === to) continue;
      ED.px[k] = to;
      const x = k % 8;
      st.push(k - 8, k + 8); if (x > 0) st.push(k - 1); if (x < 7) st.push(k + 1);
    }
  };
  const apply = (i) => {
    if (ED.tool === 'pick') { if (ED.px[i] >= 0) { ED.color = toHex(ED.px[i]); $('#edColor').value = ED.color; } return; }
    if (ED.tool === 'fill') return flood(i, ED.px[i], hex(ED.color)), draw();
    ED.px[i] = ED.tool === 'erase' ? -1 : hex(ED.color);
    draw();
  };
  let down = false;
  cells.forEach((c, i) => {
    c.onpointerdown = (e) => { down = true; e.target.releasePointerCapture?.(e.pointerId); apply(i); };
    c.onpointerenter = () => { if (down && (ED.tool === 'pen' || ED.tool === 'erase')) apply(i); };
  });
  window.onpointerup = () => { down = false; };
  $$('[data-tool]').forEach((b) => b.onclick = () => { ED.tool = b.dataset.tool; $$('[data-tool]').forEach((x) => x.classList.toggle('on', x === b)); });
  $$('.swatches button').forEach((b) => b.onclick = () => { ED.color = b.dataset.c; $('#edColor').value = ED.color; if (ED.tool === 'erase' || ED.tool === 'pick') $('[data-tool=pen]').click(); });
  $('#edColor').oninput = (e) => { ED.color = e.target.value; };
  $('#clr').onclick = () => { ED.px = new Array(64).fill(-1); draw(); };
  $('#edName').oninput = (e) => { ED.name = e.target.value; draw(); };
  $$('.ic').forEach((el) => el.onclick = () => {
    const n = el.dataset.n;
    ED.px = [...S.data.icons[n]]; ED.name = custom.has(n) ? n : n + '-2';
    $('#edName').value = ED.name; draw();
  });
  $('#imp').onclick = () => $('#impFile').click();
  $('#impFile').onchange = (e) => {
    const file = e.target.files[0]; if (!file) return;
    const img = new Image();
    img.onload = () => {
      const cv = document.createElement('canvas'); cv.width = cv.height = 8;
      const g = cv.getContext('2d'); g.imageSmoothingQuality = 'high';
      const s = Math.min(img.width, img.height);
      g.drawImage(img, (img.width - s) / 2, (img.height - s) / 2, s, s, 0, 0, 8, 8);
      const d = g.getImageData(0, 0, 8, 8).data;
      ED.px = Array.from({ length: 64 }, (_, i) => (d[i * 4 + 3] < 110 ? -1 : (d[i * 4] << 16) | (d[i * 4 + 1] << 8) | d[i * 4 + 2]));
      if (!$('#edName').value) { ED.name = file.name.replace(/\.\w+$/, '').toLowerCase().replace(/[^a-z0-9_-]/g, ''); $('#edName').value = ED.name; }
      draw(); URL.revokeObjectURL(img.src);
    };
    img.src = URL.createObjectURL(file);
  };
  $('#saveIcon').onclick = tryIt(async () => {
    const r = await api('POST', '/api/icons', { name: $('#edName').value, pixels: ED.px });
    ED.name = r.name; await load(); renderIcons(); toast(`Saved "${r.name}"`);
  });
  $('#delIcon').onclick = tryIt(async () => {
    await api('DELETE', '/api/icons/' + encodeURIComponent($('#edName').value)); await load(); renderIcons(); toast('Deleted');
  });
  draw();
}

// ---------------------------------------------------------------- plugins page
const TEMPLATE = `// ZeroPixel app plugin — save it, then add it to a clock with "+ Add app".
export default {
  name: 'Dice',
  description: 'Rolls a random number every 30 seconds.',
  icon: 'gamepad',              // icon shown in the app gallery
  settings: [                   // turned into a form automatically
    { key: 'sides', label: 'Sides', type: 'number', default: 6 },
    { key: 'color', label: 'Colour', type: 'color', default: '#3ee0a1' },
  ],
  // How often render() runs. align: true = exactly on the boundary (e.g. every full second).
  schedule: (settings) => ({ every: 30000 }),

  async render(ctx) {
    const n = 1 + Math.floor(Math.random() * (+ctx.settings.sides || 6));

    // Option 1: draw the 32x8 screen yourself (pixel-perfect, no scrolling)
    const c = new ctx.Canvas();
    c.icon(ctx.icon('gamepad'), 0, 0);
    c.textCenter(String(n), 1, ctx.pixel.hex(ctx.settings.color), 'small', 9, 32);
    return { frame: c };

    // Option 2: let the clock draw (and scroll) the text
    // return { native: { text: 'You rolled ' + n, icon: ctx.icon('gamepad'), color: '#ffffff' } };

    // Option 3: icon + text, drawn by ZeroPixel when it fits, scrolled by the clock when it doesn't
    // return ctx.iconText('gamepad', 'Rolled ' + n, '#ffffff');

    // Return null to hide the app from the loop until there is something to show.
  },
};
`;
const PL = { file: null };
async function renderPlugins() {
  const r = await api('GET', '/api/plugins');
  if (PL.file && !r.files.includes(PL.file) && PL.file !== '__new') PL.file = null;
  const code = PL.file && PL.file !== '__new' ? (await api('GET', '/api/plugins/' + PL.file)).code : TEMPLATE;
  main.innerHTML = `<div class="page">
    <div class="page-h"><div><h1>App plugins</h1><p>Write your own apps in JavaScript. Files live in <span class="mono">${esc(r.dir)}</span> — you can also drop .js files there and press Reload.</p></div>
      <button class="btn" id="reload">Reload</button></div>
    <div class="plugpage">
      <div class="card filelist">
        ${r.files.map((f) => `<a data-f="${esc(f)}" class="${PL.file === f ? 'on' : ''}">${esc(f)}${r.errors[f] ? ' <span style="color:var(--bad)">●</span>' : ''}</a>`).join('')}
        <a data-f="__new" class="${PL.file === '__new' || !PL.file ? 'on' : ''}" style="color:var(--accent)">+ New plugin</a>
      </div>
      <div class="form">
        <div class="row">
          <input type="text" id="plName" class="mono" style="max-width:260px" value="${esc(PL.file && PL.file !== '__new' ? PL.file : 'my-app.js')}">
          <span class="spacer"></span>
          ${PL.file && PL.file !== '__new' ? '<button class="btn danger" id="plDel">Delete</button>' : ''}
          <button class="btn primary" id="plSave">Save & load</button>
        </div>
        ${PL.file && r.errors[PL.file] ? `<pre class="err">${esc(r.errors[PL.file])}</pre>` : ''}
        <textarea class="code" id="plCode" spellcheck="false">${esc(code)}</textarea>
        <div class="card"><h3>What <span class="mono">ctx</span> gives you</h3><div class="kv">
          <code>ctx.settings</code><span>The values from the app's form</span>
          <code>ctx.now</code><span>The exact moment being drawn (Date)</span>
          <code>ctx.state</code><span>An object that survives between runs (until restart)</span>
          <code>new ctx.Canvas()</code><span>32×8 canvas: set, rect, hline, text, textCenter, icon, fill</span>
          <code>ctx.icon(name)</code><span>Pixels of an icon from the Icons page</span>
          <code>ctx.iconText(icon, text, color)</code><span>Icon + text, auto-scrolls if too long</span>
          <code>ctx.fetchJson(url, opts)</code><span>fetch + JSON with an 8 s timeout (also fetchText)</span>
          <code>ctx.timeParts(date, tz)</code><span>{ y, mo, d, h, m, s, wd } in any time zone</span>
          <code>ctx.pingMinecraft(host, port)</code><span>{ online, max, version, motd }</span>
          <code>ctx.queryA2S(host, port)</code><span>Source server { name, map, players, max, bots }</span>
          <code>ctx.pixel</code><span>hex, toHex, mix, scale, hsv, textWidth, fonts 'small' (3×5) and 'big' (5×7 digits)</span>
        </div></div>
      </div>
    </div></div>`;
  const ta = $('#plCode');
  ta.onkeydown = (e) => {
    if (e.key !== 'Tab') return;
    e.preventDefault();
    ta.setRangeText('  ', ta.selectionStart, ta.selectionEnd, 'end');
  };
  $$('.filelist a').forEach((a) => a.onclick = () => { PL.file = a.dataset.f; renderPlugins(); });
  $('#reload').onclick = tryIt(async () => { await api('POST', '/api/plugins/reload'); await load(); renderPlugins(); toast('Plugins reloaded'); });
  $('#plSave').onclick = tryIt(async () => {
    let name = $('#plName').value.trim();
    if (!/\.m?js$/.test(name)) name += '.js';
    const res = await api('PUT', '/api/plugins/' + encodeURIComponent(name), { code: ta.value });
    PL.file = name; await load(); renderPlugins();
    res.errors[name] ? toast('Saved, but it has an error', true) : toast('Saved — find it under "+ Add app"');
  });
  $('#plDel')?.addEventListener('click', tryIt(async () => {
    if (!confirm(`Delete ${PL.file}?`)) return;
    await api('DELETE', '/api/plugins/' + PL.file); PL.file = null; await load(); renderPlugins();
  }));
}

// ---------------------------------------------------------------- webhooks page
function renderWebhooks() {
  const o = location.origin, d = S.data.devices[0];
  main.innerHTML = `<div class="page">
    <div class="page-h"><div><h1>Notifications API</h1><p>Anything on your network can make the clocks pop up a message — scripts, game servers, Home Assistant, cron jobs.</p></div></div>
    <div class="card"><h3>Send to every clock</h3>
      <pre class="ex mono">curl -X POST ${esc(o)}/api/notify \\
  -H "Content-Type: application/json" \\
  -d '{"text":"Backup finished","icon":"check","color":"#3ee0a1","duration":8}'</pre>
      <p class="muted" style="margin:12px 0 0">Or as a plain link (handy for tools that can only do GET):</p>
      <pre class="ex mono">${esc(o)}/api/notify?text=Server%20up&icon=server&rtttl=beep:d=16,o=6,b=200:c,p,c</pre>
    </div>
    <div class="card"><h3>Send to one clock</h3>
      <pre class="ex mono">POST ${esc(o)}/api/devices/${esc(d?.id || '&lt;device-id&gt;')}/notify</pre>
      ${S.data.devices.length ? `<div class="kv" style="margin-top:12px">${S.data.devices.map((x) => `<span>${esc(x.name)}</span><code>${esc(x.id)}</code>`).join('')}</div>` : ''}
    </div>
    <div class="card"><h3>From a Garry's Mod server (Lua)</h3>
      <pre class="ex mono">HTTP({
  method = "POST", url = "${esc(o)}/api/notify", type = "application/json",
  body = util.TableToJSON({ text = ply:Nick() .. " joined", icon = "gamepad", duration = 6 })
})</pre>
    </div>
    <div class="card"><h3>Fields</h3><div class="kv">
      <code>text</code><span>Message (scrolls if long)</span>
      <code>icon</code><span>Name of an icon from the Icons page</span>
      <code>color</code><span>Hex colour, e.g. #ff3b30</span>
      <code>duration</code><span>Seconds on screen</span>
      <code>rtttl</code><span>Melody in RTTTL format</span>
      <code>hold</code><span>true = stays until dismissed with the middle button</span>
      <code>wakeup</code><span>true = turns the screen on for the message</span>
      <code>rainbow</code><span>true = rainbow text</span>
      <code>progress</code><span>0–100 progress bar</span>
    </div></div></div>`;
}

// ---------------------------------------------------------------- boot
(async () => {
  try { await load(); } catch (e) { main.innerHTML = `<div class="empty"><h2>Can't reach ZeroPixel</h2><p>${esc(e.message)}</p></div>`; return; }
  render();
  setInterval(refresh, 3000);
})();
