/* ═══════════════════════════════════════════════════════════════════
   GOLO Labs · Estación terrena · app.js
   - Estación terrena por Web Serial: lee el CSV de GS_GOLO2 (o GS_LAZARUS).
   - Golo por USB por Web Serial: protocolo JSON de usbcmd.cpp (F405_GOLO2).
   - Modo demostración: una estación y una Golo simuladas que hablan
     exactamente el mismo protocolo, para probar la interfaz sin hardware.
   Funciona en Chrome o Edge abriendo index.html (sin servidor ni internet).
   ═══════════════════════════════════════════════════════════════════ */
'use strict';
(() => {
const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)];
const NS = 'http://www.w3.org/2000/svg';
const fmt = (n, d = 0) => Number.isFinite(+n) ? Number(n).toLocaleString('es-MX', {minimumFractionDigits: d, maximumFractionDigits: d}) : '–';
const esc = s => String(s).replace(/[&<>"']/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'}[c]));
const fin = Number.isFinite;
const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
let toastT;
function toast(m, ms = 2800) { const t = $('#toast'); t.textContent = m; t.classList.add('show'); clearTimeout(toastT); toastT = setTimeout(() => t.classList.remove('show'), ms) }
const store = {get: (k, d) => { try { const v = localStorage.getItem('golo.' + k); return v === null ? d : JSON.parse(v) } catch { return d } }, set: (k, v) => { try { localStorage.setItem('golo.' + k, JSON.stringify(v)) } catch {} }};

/* ── Carga ── */
const boot = $('#boot'); const bootT = setTimeout(endBoot, 4300);
function endBoot() { clearTimeout(bootT); boot.classList.add('gone'); resize3d() }
boot.addEventListener('click', endBoot);

/* ── Navegación ── */
const I = {
 home: '<path d="M3 11 12 3l9 8M5 9.5V21h5v-6h4v6h5V9.5" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round"/>',
 live: '<path d="M12 2c3 2.5 4.5 6 4.5 10.5v4.5h-9v-4.5C7.5 8 9 4.5 12 2Z M7.5 14 4.5 17v3l3-1.5M16.5 14l3 3v3l-3-1.5M10 20.5h4" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round"/><circle cx="12" cy="9.5" r="1.6" fill="currentColor"/>',
 graf: '<path d="M3 20h18M5 17V11M9.5 17V7M14 17v-5M18.5 17V4" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/>',
 mapa: '<circle cx="12" cy="12" r="9" fill="none" stroke="currentColor" stroke-width="1.7"/><path d="M3 12h18M12 3c2.6 2.8 3.8 5.8 3.8 9s-1.2 6.2-3.8 9c-2.6-2.8-3.8-5.8-3.8-9S9.4 5.8 12 3Z" fill="none" stroke="currentColor" stroke-width="1.5"/>',
 cfg: '<path d="M4 6h10M18 6h2M4 12h4M12 12h8M4 18h12M20 18h0" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><circle cx="16" cy="6" r="2" fill="none" stroke="currentColor" stroke-width="1.7"/><circle cx="10" cy="12" r="2" fill="none" stroke="currentColor" stroke-width="1.7"/><circle cx="18" cy="18" r="2" fill="none" stroke="currentColor" stroke-width="1.7"/>',
 test: '<path d="M9 3h6M10 3v6L4.5 18.5A1.7 1.7 0 0 0 6 21h12a1.7 1.7 0 0 0 1.5-2.5L14 9V3M7.5 15h9" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linejoin="round"/>',
 dl: '<path d="M12 3v12M7 10l5 5 5-5M4 17v3h16v-3" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/>'};
const PAGES = [['inicio', 'home', 'Conexión'], ['vuelo', 'live', 'Vuelo en vivo'], ['graf', 'graf', 'Gráficas'], ['mapa', 'mapa', 'Mapa'], ['config', 'cfg', 'Configurar Golo'], ['test', 'test', 'Testeo de sensores'], ['vuelos', 'dl', 'Vuelos guardados']];
$('#nav').innerHTML = PAGES.map(p => `<button type="button" data-p="${p[0]}" aria-label="${p[2]}"><svg viewBox="0 0 24 24" aria-hidden="true">${I[p[1]]}</svg><span class="tip">${p[2]}</span>${p[0] === 'config' || p[0] === 'test' ? '<span class="badge usbB"></span>' : ''}</button>`).join('') + '<div id="ind"></div>';
let page = 'inicio';
function go(p) {
  const prev = page; page = p;
  $$('.page').forEach(s => s.classList.toggle('act', s.id === 'p-' + p));
  $$('#nav button').forEach(b => { if (b.dataset.p === p) b.setAttribute('aria-current', 'page'); else b.removeAttribute('aria-current') });
  const b = $(`#nav button[data-p="${p}"]`); $('#ind').style.top = b.offsetTop + 'px';
  if (p === 'vuelo') { resize3d(); renderAllLive() }
  if (p === 'graf') drawBig();
  if (p === 'mapa') drawMap();
  if (p === 'vuelos') renderFlights();
  if (p === 'config') renderCfg();
  if (p === 'test' || prev === 'test') setStream(p === 'test');
  window.scrollTo(0, 0);
}
$('#nav').addEventListener('click', e => { const b = e.target.closest('button'); if (b) go(b.dataset.p) });
const acc = () => getComputedStyle(document.documentElement).getPropertyValue('--acc').trim();

/* ── Misión ── */
$('#misName').value = store.get('mision', 'GOLO 2');
$('#misSite').value = store.get('sitio', '');
$('#misTitle').textContent = $('#misName').value || 'Sin nombre';
$('#misName').addEventListener('input', e => { $('#misTitle').textContent = e.target.value || 'Sin nombre'; store.set('mision', e.target.value); if (golo.cfg) { golo.edit.MISSION = e.target.value; setDirty(true) } });
$('#misSite').addEventListener('input', e => store.set('sitio', e.target.value));

/* ═══════════════════ Puertos serie ═══════════════════ */
const hasSerial = () => 'serial' in navigator;
class LinePort {
  constructor(onLine, onClose) { this.onLine = onLine; this.onClose = onClose; this.port = null; this.reader = null; this.alive = false }
  async open(baud, port) {
    this.port = port || await navigator.serial.requestPort();
    await this.port.open({baudRate: baud, bufferSize: 65536});
    this.alive = true; this.loop();
    return this.port;
  }
  async loop() {
    const dec = new TextDecoder(); let buf = '';
    while (this.alive && this.port && this.port.readable) {
      this.reader = this.port.readable.getReader();
      try {
        for (;;) {
          const {value, done} = await this.reader.read();
          if (done) break;
          buf += dec.decode(value, {stream: true});
          let i;
          while ((i = buf.indexOf('\n')) >= 0) {
            const l = buf.slice(0, i).replace(/\r$/, ''); buf = buf.slice(i + 1);
            try { this.onLine(l) } catch (e) { console.error(e) }
          }
          if (buf.length > 16384) buf = '';
        }
      } catch (e) { console.warn('serie:', e); this.alive = false }
      finally { try { this.reader.releaseLock() } catch {} this.reader = null }
      if (!this.alive) break;
    }
    await this.finish();
  }
  async write(s) {
    if (!this.port || !this.port.writable) throw new Error('puerto cerrado');
    const w = this.port.writable.getWriter();
    try { await w.write(new TextEncoder().encode(s)) } finally { w.releaseLock() }
  }
  async close() { this.alive = false; if (this.reader) { try { await this.reader.cancel() } catch {} } else await this.finish() }
  async finish() { if (!this.port) return; const p = this.port; this.port = null; try { await p.close() } catch {} this.onClose && this.onClose() }
}
function serialMissing() { toast('Este navegador no tiene Web Serial. Abre index.html en Chrome o Edge de escritorio.', 5000) }
function portKey(p) { try { const i = p.getInfo(); return (i.usbVendorId || 0) + ':' + (i.usbProductId || 0) } catch { return '' } }

/* ═══════════════════ Telemetría de la estación ═══════════════════ */
const NAMES = [['Calibrando', 'CALIBRATING'], ['Listo', 'READY'], ['Empuje', 'THRUSTING'], ['Inercia', 'COASTING'], ['Drogue', 'DROGUE'], ['Principal', 'MAIN'], ['Aterrizaje', 'TOUCHDOWN']];
const DEF_COLS = 't_ms,state,state_name,q0,q1,q2,q3,ax_g,gx_rads,alt_m,vel_ms,lat,lon,alt_gps_mm,speed_mms,sats,rssi,snr,gs_lat,gs_lon,gs_sats,vbat,ibat,bat_pct,cont1,cont2,pyro,flags'.split(',');
let cols = DEF_COLS.slice();
const S = {src: 'none', port: null, hist: [], raw: [], t0: null, lastTms: null, liftMs: null, tdMs: null, apo: 0, vmax: 0, gpk: 0, pk: 0, bad: 0, lastRx: 0, rxTimes: [], fired: [null, null], dirty: false};
let rec = null;

function resetSession() {
  S.hist = []; S.t0 = null; S.lastTms = null; S.liftMs = null; S.tdMs = null; S.apo = 0; S.vmax = 0; S.gpk = 0; S.pk = 0; S.bad = 0; S.fired = [null, null];
}
function pushRaw(l) { S.raw.push(l); if (S.raw.length > 8) S.raw.shift() }

function onStationLine(line) {
  line = line.trim(); if (!line) return;
  pushRaw(line); S.dirty = true;
  if (line.startsWith('t_ms')) { cols = line.split(',').map(x => x.trim()); return }
  if (!/^-?\d/.test(line)) { if (/^\[(ERROR|WARN)/.test(line)) toast('Estación: ' + line, 5000); return }
  const c = line.split(',');
  if (c.length < 16) { S.bad++; return }
  const ix = {}; cols.forEach((k, i) => ix[k] = i);
  const g = k => { const i = ix[k]; if (i === undefined || i >= c.length || c[i] === '') return NaN; return +c[i] };
  const r = {
    tms: g('t_ms'), st: g('state'), q: [g('q0'), g('q1'), g('q2'), g('q3')],
    ax: g('ax_g'), gx: g('gx_rads'), alt: g('alt_m'), vel: g('vel_ms'),
    lat: g('lat') / 1e7, lon: g('lon') / 1e7, altg: g('alt_gps_mm') / 1000, spd: g('speed_mms') / 1000, sats: g('sats'),
    rssi: g('rssi'), snr: g('snr'), gslat: g('gs_lat') / 1e7, gslon: g('gs_lon') / 1e7, gssats: g('gs_sats'),
    vbat: g('vbat'), ibat: g('ibat') / 1000, pct: g('bat_pct'), c1: g('cont1'), c2: g('cont2'), pyro: g('pyro'), flags: g('flags')
  };
  if (!fin(r.tms) || !fin(r.st) || r.st < 0 || r.st > 6) { S.bad++; return }
  ingest(r, line);
}

function ingest(r, line) {
  if (S.t0 === null || (S.lastTms !== null && r.tms < S.lastTms - 3000)) {  // primer paquete o la Golo se reinició
    if (S.t0 !== null && rec) stopRec('La Golo se reinició');
    resetSession(); S.t0 = r.tms;
  }
  S.lastTms = r.tms;
  r.t = (r.tms - S.t0) / 1000;
  Object.assign(r, ori(r.q));
  if (r.st >= 2 && S.liftMs === null) S.liftMs = r.tms;
  if (r.st === 6 && S.tdMs === null) S.tdMs = r.tms;
  if (r.st >= 2) { if (fin(r.alt)) S.apo = Math.max(S.apo, r.alt); if (fin(r.vel)) S.vmax = Math.max(S.vmax, Math.abs(r.vel)); if (fin(r.ax)) S.gpk = Math.max(S.gpk, Math.abs(r.ax)) }
  if (fin(r.pyro)) [0x08, 0x10].forEach((b, k) => { if ((r.pyro & b) && S.fired[k] === null) S.fired[k] = r.tms });
  S.pk++; const now = performance.now(); S.lastRx = now; S.rxTimes.push(now); while (S.rxTimes.length && now - S.rxTimes[0] > 2000) S.rxTimes.shift();
  S.hist.push(r); if (S.hist.length > 120000) S.hist.splice(0, 20000);
  // grabación automática: empieza al despegar, termina 10 s después del aterrizaje
  if (!rec && r.st >= 2 && r.st < 6) startRec(true);
  if (rec) { rec.lines.push(line); rec.rows++; if (r.st === 6 && S.tdMs !== null && r.tms - S.tdMs > 10000 && rec.auto) stopRec() }
  S.dirty = true;
}

/* Orientación: q de Mahony (cuerpo -> tierra, Z arriba). El eje largo del cohete es -Y del IMU
   (en LAZARUS g_net_accel = -(ay + 9.81)). Se pasa a three.js (Y arriba) con qC·q·qM. */
const qmul = (a, b) => [a[0]*b[0]-a[1]*b[1]-a[2]*b[2]-a[3]*b[3], a[0]*b[1]+a[1]*b[0]+a[2]*b[3]-a[3]*b[2], a[0]*b[2]-a[1]*b[3]+a[2]*b[0]+a[3]*b[1], a[0]*b[3]+a[1]*b[2]-a[2]*b[1]+a[3]*b[0]];
const qrot = (q, v) => { const p = qmul(qmul(q, [0, ...v]), [q[0], -q[1], -q[2], -q[3]]); return [p[1], p[2], p[3]] };
const QC = [Math.SQRT1_2, -Math.SQRT1_2, 0, 0], QM = [0, 1, 0, 0], QCi = [Math.SQRT1_2, Math.SQRT1_2, 0, 0], QMi = [0, -1, 0, 0];
const D = 180 / Math.PI;
function ori(q) {
  if (!q || !q.every(fin)) return {tilt: NaN, roll: NaN, pitch: NaN, yaw: NaN, q3: null};
  const n = Math.hypot(...q) || 1; const qq = q.map(x => x / n);
  const q3 = qmul(qmul(QC, qq), QM);
  const nose = qrot(q3, [0, 1, 0]), side = qrot(q3, [1, 0, 0]);
  const tilt = Math.acos(clamp(nose[1], -1, 1)) * D;
  const yaw = ((Math.atan2(nose[0], -nose[2]) * D) + 360) % 360;
  const roll = Math.atan2(-side[2], side[0]) * D;
  return {tilt, roll, pitch: 90 - tilt, yaw: tilt < 2 ? 0 : yaw, q3};
}
/* Inversa para la demostración: inclinación, giro y rumbo -> q de Mahony */
function qFromAngles(tiltD, rollD, yawD) {
  const ax = (a, i) => { const h = a / D / 2, q = [Math.cos(h), 0, 0, 0]; q[i] = Math.sin(h); return q };
  const q3 = qmul(qmul(ax(yawD, 2 + 0), ax(tiltD, 1)), ax(rollD, 2));
  return qmul(qmul(QCi, q3), QMi);
}

/* Conexión de la estación */
const conBtn = $('#btnCon');
async function stationConnect(savedPort) {
  if (!hasSerial()) return serialMissing();
  if (S.src !== 'none') await stationDisconnect();
  const lp = new LinePort(onStationLine, () => { if (S.src === 'serial') { S.src = 'none'; S.port = null; renderCon(); toast('Se desconectó la estación terrena') } });
  try {
    const p = await lp.open(+$('#baud').value, savedPort);
    if (golo.port && golo.port.port === p) { await lp.close(); return toast('Ese puerto es la Golo por USB. Elige el de la estación.') }
    S.src = 'serial'; S.port = lp; cols = DEF_COLS.slice(); resetSession();
    store.set('gsPort', portKey(p)); store.set('baud', $('#baud').value);
    renderCon(); toast('Estación terrena conectada'); if (page === 'inicio') go('vuelo');
  } catch (e) { if (e.name !== 'NotFoundError') toast('No se pudo abrir el puerto: ' + e.message, 5000) }
}
async function stationDisconnect() {
  const was = S.src; S.src = 'none';
  if (S.port) { const p = S.port; S.port = null; await p.close() }
  if (demo.st) { clearInterval(demo.st); demo.st = null }
  if (was !== 'none') { if (rec) stopRec(); renderCon() }
}
conBtn.addEventListener('click', () => S.src === 'none' ? stationConnect() : stationDisconnect());
$('#btnDemo').addEventListener('click', () => { if (S.src === 'demo') return stationDisconnect(); startDemo() });
$('#baud').value = store.get('baud', '115200');
function renderCon() {
  const on = S.src !== 'none';
  conBtn.textContent = on ? 'Desconectar' : 'Conectar estación'; conBtn.classList.toggle('pri', !on);
  $('#btnDemo').textContent = S.src === 'demo' ? 'Detener demostración' : 'Ver demostración sin hardware';
  $('#btnDemo').disabled = S.src === 'serial';
  $('#wsdot').style.opacity = on ? 1 : .2; $('#wsdot').style.animation = on ? '' : 'none';
  $('#serSrc').textContent = S.src === 'demo' ? 'Demostración, datos simulados' : S.src === 'serial' ? 'En vivo' : 'Sin conexión';
  S.dirty = true; renderConState();
}
function renderConState() {
  const on = S.src !== 'none', rate = S.rxTimes.length / 2, age = S.lastRx ? (performance.now() - S.lastRx) / 1000 : Infinity;
  const el = $('#conState'); el.classList.toggle('on', on && age < 2);
  el.querySelector('span:last-child').textContent = !on ? 'Sin conexión' : age > 2 ? (S.pk ? `Puerto abierto, sin paquetes hace ${fmt(age, 0)} s` : 'Puerto abierto, esperando paquetes…') : `${S.src === 'demo' ? 'Demostración' : 'Conectada'}, ${fmt(rate, 0)} paquetes/s`;
}
if (!hasSerial()) $('#serialHint').innerHTML = '<span class="warn">Este navegador no tiene Web Serial. Usa Chrome o Edge de escritorio; la demostración sí funciona aquí.</span>';

/* ── Batería ── */
let batCells = store.get('cells', 3);
const LIPO = [[3.30, 0], [3.61, 5], [3.69, 10], [3.73, 20], [3.77, 30], [3.80, 40], [3.84, 50], [3.87, 60], [3.95, 70], [4.02, 80], [4.11, 90], [4.20, 100]];
function pctCell(v) { if (v <= LIPO[0][0]) return 0; for (let i = 1; i < LIPO.length; i++) if (v <= LIPO[i][0]) { const a = LIPO[i - 1], b = LIPO[i]; return a[1] + (v - a[0]) / (b[0] - a[0]) * (b[1] - a[1]) } return 100 }
function batNow() {
  const L = golo.live && golo.live.vb > 1 ? {vbat: golo.live.vb, ibat: golo.live.ib, pct: golo.live.pct} : S.hist[S.hist.length - 1];
  if (!L || !fin(L.vbat)) return null;
  const vc = L.vbat / batCells, alert = golo.cfg ? golo.cfg.BAT_ALERT_CELL : 3.5;
  return {v: L.vbat, i: L.ibat, vc, p: fin(L.pct) && L.pct > 0 ? L.pct : pctCell(vc), low: vc < alert || (L.flags & 2) > 0};
}
function batHTML(b, big) {
  if (!b) return `<div class="mute">${S.src === 'none' && !golo.port ? 'Conecta la estación terrena o la Golo por USB para ver la batería.' : 'Sin dato de batería en los paquetes (una estación o Golo con firmware LAZARUS no lo manda).'}</div>`;
  return `<div class="bat"><div class="batico ${b.low ? 'low' : ''}"><i style="width:${clamp(b.p, 0, 100)}%"></i></div><div class="num" style="flex:1;white-space:nowrap;font-size:${big ? 26 : 20}px">${fmt(b.v, 2)} V</div><div class="num" style="white-space:nowrap;font-size:${big ? 22 : 17}px">${fmt(b.p, 0)} %</div></div><div style="display:flex;justify-content:space-between;gap:8px;margin-top:6px" class="lab"><span>${batCells}S, ${fmt(b.vc, 2)} V por celda${b.vc > 4.35 || (b.vc > 1 && b.vc < 2.8) ? ' <b class="warn">¿celdas bien puestas?</b>' : ''}</span><span style="white-space:nowrap">${fmt(b.i, 2)} A</span></div><div class="cells">${Array.from({length: batCells}, (_, k) => `<span class="${b.p > k / batCells * 100 + 2 ? 'on' : ''}"></span>`).join('')}</div>`;
}
function renderBat() {
  const b = batNow();
  $('#batHome').innerHTML = batHTML(b, true) + `<div class="mute" style="margin-top:6px">Leída por el INA226 de la Golo. Con ${batCells}S: lleno ${fmt(4.2 * batCells, 1)} V, vacío ${fmt(3.3 * batCells, 1)} V.</div>`;
  $('#batLive').innerHTML = `<div style="display:flex;justify-content:space-between;margin-bottom:8px"><span class="lab">Batería de la Golo</span><span class="lab">${b && b.low ? '<b style="color:var(--danger)">Baja</b>' : 'INA226'}</span></div>` + batHTML(b, false);
}

/* ── Gráficas ── */
function chart(svg, series, o) {
  const W = svg.clientWidth || 600, H = svg.clientHeight || 220; svg.setAttribute('viewBox', `0 0 ${W} ${H}`);
  const L = o.l ?? 44, R = o.r ?? 44, Tp = 10, B = 26, iw = W - L - R, ih = H - Tp - B;
  const X = v => L + (v - o.x0) / ((o.x1 - o.x0) || 1) * iw; let h = ''; const ac = acc();
  h += `<defs><linearGradient id="${svg.id}g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="${ac}" stop-opacity=".35"/><stop offset="1" stop-color="${ac}" stop-opacity="0"/></linearGradient></defs>`;
  const ax0 = series[0];
  for (let i = 0; i <= 4; i++) { const v = ax0.min + (ax0.max - ax0.min) * i / 4, y = Tp + ih - ih * i / 4; h += `<line x1="${L}" x2="${W - R}" y1="${y}" y2="${y}" stroke="rgba(255,255,255,.07)"/>`; if (o.axes !== false) h += `<text x="${L - 8}" y="${y + 4}" text-anchor="end">${fmt(v, ax0.dec || 0)}</text>`; if (series[1] && o.axes !== false) { const s1 = series[1], v1 = s1.min + (s1.max - s1.min) * i / 4; h += `<text x="${W - R + 8}" y="${y + 4}">${fmt(v1, s1.dec || 0)}</text>` } }
  if (o.axes !== false) for (let i = 0; i <= (o.xt || 6); i++) { const v = o.x0 + (o.x1 - o.x0) * i / (o.xt || 6); h += `<text x="${X(v)}" y="${H - 6}" text-anchor="middle">${fmt(v, 0)} s</text>` }
  series.forEach((s, k) => {
    const pts = s.pts.filter(p => fin(p[0]) && fin(p[1])); if (!pts.length) return;
    const Y = v => Tp + ih - (clamp(v, s.min, s.max) - s.min) / ((s.max - s.min) || 1) * ih;
    const d = pts.map((p, i) => (i ? 'L' : 'M') + X(p[0]).toFixed(1) + ' ' + Y(p[1]).toFixed(1)).join('');
    if (k === 0 && o.area !== false) h += `<path d="${d}L${X(pts[pts.length - 1][0]).toFixed(1)} ${Tp + ih}L${X(pts[0][0]).toFixed(1)} ${Tp + ih}Z" fill="url(#${svg.id}g)"/>`;
    const col = s.color || (k === 0 ? ac : '#7d8696'); h += `<path d="${d}" fill="none" stroke="${col}" stroke-width="${k === 0 ? 2.4 : 1.6}" stroke-linejoin="round" ${k ? 'stroke-dasharray="5 4"' : ''}/>`;
    if (o.dot !== false) { const lp = pts[pts.length - 1]; h += `<circle cx="${X(lp[0])}" cy="${Y(lp[1])}" r="4.5" fill="${col}" stroke="#121316" stroke-width="2"/>` }
  });
  svg.innerHTML = h; return {X, L, iw, Tp, ih};
}
const decim = (arr, n) => { if (arr.length <= n) return arr; const st = arr.length / n, o = []; for (let i = 0; i < arr.length; i += st) o.push(arr[Math.floor(i)]); o.push(arr[arr.length - 1]); return o };
const range = (vals, lo, hi) => { const v = vals.filter(fin); let mn = v.length ? Math.min(...v) : lo, mx = v.length ? Math.max(...v) : hi; mn = Math.min(mn, lo); mx = Math.max(mx, hi); const p = (mx - mn) * .08 || 1; return [mn - p, mx + p] };
function niceMax(v, floor) { v = Math.max(v, floor); const e = Math.pow(10, Math.floor(Math.log10(v))); const m = v / e; return (m <= 1 ? 1 : m <= 2 ? 2 : m <= 5 ? 5 : 10) * e }

/* ── Medidores ── */
function gauge(el, val, max, label, unit) { const r = 70, c = 2 * Math.PI * r, arc = c * .75, p = fin(val) ? clamp(Math.abs(val) / max, 0, 1) : 0; el.innerHTML = `<svg viewBox="0 0 180 180" aria-hidden="true"><g transform="rotate(135 90 90)"><circle cx="90" cy="90" r="${r}" fill="none" stroke="var(--card2)" stroke-width="10" stroke-linecap="round" stroke-dasharray="${arc} ${c}"/><circle cx="90" cy="90" r="${r}" fill="none" stroke="var(--acc)" stroke-width="10" stroke-linecap="round" stroke-dasharray="${arc * p} ${c}" style="filter:drop-shadow(0 0 6px var(--acc));transition:stroke-dasharray .25s"/></g></svg><div class="gv"><div class="lab">${label}</div><div class="num" style="font-size:20px">${fin(val) ? fmt(Math.abs(val), 0) : '–'}</div><div class="lab">${unit}</div></div>` }

/* ── Geografía ── */
const okLL = (la, lo) => fin(la) && fin(lo) && (Math.abs(la) > 1e-6 || Math.abs(lo) > 1e-6);
function enu(la0, lo0, la, lo) { const R = 6371000, k = Math.PI / 180; return [(lo - lo0) * k * R * Math.cos(la0 * k), (la - la0) * k * R] }
function lastGs() { for (let i = S.hist.length - 1; i >= 0 && i > S.hist.length - 400; i--) { const h = S.hist[i]; if (okLL(h.gslat, h.gslon)) return h } return null }
function lastFix() { for (let i = S.hist.length - 1; i >= 0; i--) { const h = S.hist[i]; if (okLL(h.lat, h.lon)) return h } return null }

/* ── Vuelo en vivo ── */
$('#phl').innerHTML = NAMES.slice(2).map(n => `<span>${n[0]}</span>`).join('');
$('#sig').innerHTML = [1, 2, 3, 4, 5].map(i => `<span style="height:${i * 20}%"></span>`).join('');
function renderLive() {
  const s = S.hist[S.hist.length - 1];
  renderConState();
  const age = S.lastRx ? (performance.now() - S.lastRx) / 1000 : Infinity;
  $('#age').textContent = S.pk ? (age < 1 ? 'ahora' : 'hace ' + fmt(age, age < 10 ? 1 : 0) + ' s') : '–';
  $('#ser').textContent = S.raw.slice(-6).join('\n');
  if (!s) { $('#fsm').innerHTML = NAMES.map(n => `<li><span class="dot"></span><span style="flex:1">${n[0]}</span><span style="font-size:11px;opacity:.6">${n[1]}</span></li>`).join(''); gauge($('#gVel'), NaN, 200, 'Velocidad', 'm/s'); gauge($('#gAlt'), NaN, 1000, 'Altitud', 'm'); renderPyLive(null); return }
  const tt = S.liftMs !== null ? Math.max(0, (s.tms - S.liftMs) / 1000) : 0;
  $('#clock').textContent = String(Math.floor(tt / 60)).padStart(2, '0') + ':' + (tt % 60).toFixed(1).padStart(4, '0');
  $('#phaseName').textContent = NAMES[s.st][0];
  const ph = clamp((s.st - 1) / 5, 0, 1); $('#phFill').style.width = ph * 100 + '%'; $('#phMark').style.left = ph * 100 + '%';
  $$('#phl span').forEach((e, i) => e.classList.toggle('cur', i + 2 === s.st));
  $('#fsm').innerHTML = NAMES.map((n, i) => `<li class="${i === s.st ? 'cur' : i < s.st ? 'past' : ''}"><span class="dot"></span><span style="flex:1">${n[0]}</span><span style="font-size:11px;opacity:.6">${n[1]}</span></li>`).join('');
  $('#roll').innerHTML = fmt(s.roll, 0) + '<span class=deg>°</span>'; $('#rollRate').textContent = fmt(s.gx, 2) + ' rad/s';
  const tEnd = s.t, w30 = S.hist.filter(h => h.t > tEnd - 30);
  chart($('#cRoll'), [{pts: decim(w30, 200).map(h => [h.t, h.roll]), min: -180, max: 180}], {x0: Math.max(0, tEnd - 30), x1: Math.max(30, tEnd), axes: false, l: 4, r: 4, dot: false});
  $('#rpy').innerHTML = [['Roll', s.roll], ['Pitch', s.pitch], ['Yaw', s.yaw]].map(a => `<div style="background:var(--card2);border-radius:12px;padding:10px 4px"><div class="lab">${a[0]}</div><div class="num" style="font-size:18px">${fmt(a[1], 0)}<span class=deg>°</span></div></div>`).join('');
  gauge($('#gVel'), s.vel, niceMax(S.vmax * 1.15, 100), 'Velocidad', 'm/s'); gauge($('#gAlt'), s.alt, niceMax(S.apo * 1.15, 100), 'Altitud', 'm');
  $('#mach').textContent = fmt(Math.abs(s.vel) / 343, 2); $('#apo').textContent = fmt(S.apo, 0) + ' m';
  $('#gf').textContent = fmt(Math.abs(s.ax), 1) + ' g'; $('#gpk').textContent = 'Pico ' + fmt(S.gpk, 1) + ' g';
  $('#sats').textContent = fin(s.sats) ? s.sats : '–';
  $('#gpsFix').textContent = okLL(s.lat, s.lon) ? 'GPS MAX‑M10S con posición' : 'GPS MAX‑M10S sin posición';
  const gs = lastGs(), fx = lastFix();
  if (gs) { $('#gsLL').textContent = gs.gslat.toFixed(6) + ', ' + gs.gslon.toFixed(6); $('#gsSats').textContent = fmt(gs.gssats) + ' satélites' } else { $('#gsLL').textContent = '–'; $('#gsSats').textContent = fin(s.gssats) ? `Sin posición, ${s.gssats} satélites` : 'Sin GPS en la estación' }
  if (gs && fx) { const [e, n] = enu(gs.gslat, gs.gslon, fx.lat, fx.lon), hd = Math.hypot(e, n); $('#dist').textContent = fmt(Math.hypot(hd, fin(s.alt) ? s.alt : 0), 0) + ' m'; $('#brg').textContent = 'Rumbo ' + fmt((Math.atan2(e, n) * D + 360) % 360, 0) + '°, horizontal ' + fmt(hd, 0) + ' m' }
  else { $('#dist').textContent = '– m'; $('#brg').textContent = gs ? 'La Golo todavía no tiene posición GPS' : 'Falta la posición de la estación' }
  $('#tilt').innerHTML = fmt(s.tilt, 0) + '<span class=deg>°</span>'; $('#gHud').textContent = fmt(s.ax, 2) + ' g';
  const sig = fin(s.rssi) ? clamp(Math.round((s.rssi + 125) / 14), 1, 5) : 0;
  $('#rssi').textContent = fin(s.rssi) ? fmt(s.rssi, 0) + ' dBm' : '–'; $('#snr').textContent = fin(s.snr) ? fmt(s.snr, 1) + ' dB' : '–';
  $('#pk').textContent = fmt(S.pk) + ', ' + fmt(S.rxTimes.length / 2, 0) + '/s'; $$('#sig span').forEach((e, i) => e.classList.toggle('on', i < sig && age < 2));
  const x1 = Math.max(30, tEnd), x0 = tEnd > 600 ? tEnd - 600 : 0, win = decim(S.hist.filter(h => h.t >= x0), 500);
  const ra = range(win.map(h => h.alt), 0, 10), rv = range(win.map(h => h.vel), -5, 5), rx = range(win.map(h => h.ax), -1, 2), rg = range(win.map(h => h.gx), -1, 1);
  chart($('#cAlt'), [{pts: win.map(h => [h.t, h.alt]), min: ra[0], max: ra[1]}, {pts: win.map(h => [h.t, h.vel]), min: rv[0], max: rv[1]}], {x0, x1});
  chart($('#cAcc'), [{pts: win.map(h => [h.t, h.ax]), min: rx[0], max: rx[1], dec: 1}, {pts: win.map(h => [h.t, h.gx]), min: rg[0], max: rg[1], dec: 1}], {x0, x1});
  if (rk && s.q3) { rk.quaternion.set(s.q3[1], s.q3[2], s.q3[3], s.q3[0]) }
  renderPyLive(s);
}
function renderPyLive(s) {
  const P = [['Pyro 1, drogue', 'Al entrar a DROGUE (apogeo)', 0x02, 0x08, 'c1'], ['Pyro 2, principal', 'Al entrar a MAIN (altura del principal)', 0x04, 0x10, 'c2']];
  const armed = s && fin(s.pyro) && (s.pyro & 0x20);
  $('#pyLive').innerHTML = (s && !fin(s.pyro) ? '<div class="mute" style="font-size:13px;margin-bottom:6px">Paquete sin datos de pirotecnia (firmware LAZARUS).</div>' : '') + P.map((p, k) => {
    const firing = s && (s.pyro & p[2]), fired = S.fired[k] !== null, c = s ? s[p[4]] : NaN;
    const txt = !s ? 'Sin datos' : firing ? 'Cerillo en alto' : fired ? 'Disparado T+' + fmt(S.liftMs !== null ? (S.fired[k] - S.liftMs) / 1000 : 0, 1) + ' s' : c === 1 ? 'Continuidad' : c === 0 ? 'Abierto' : 'Sin lectura';
    const dot = firing ? 'background:var(--danger);box-shadow:0 0 10px var(--danger)' : c === 0 && !fired ? 'background:var(--danger)' : '';
    return `<div class="pyr"><span class="dot ${c === 1 && !fired ? 'on' : ''}" style="${dot}"></span><div style="flex:1"><div style="font-weight:650">${p[0]}</div><div class="lab">${p[1]}</div></div><span class="lab" style="color:var(--ink)">${txt}</span></div>`;
  }).join('') + (s && fin(s.pyro) ? `<div class="lab" style="margin-top:8px">${armed ? '<b style="color:var(--ink)">Armada</b>: puede disparar' : 'Desarmada'}</div>` : '');
}
function renderAllLive() { renderLive(); renderBat() }
setInterval(() => { if (!S.dirty && page !== 'vuelo') return; const d = S.dirty; S.dirty = false; if (page === 'vuelo') renderLive(); else if (page === 'inicio') renderConState(); if (d && (page === 'vuelo' || page === 'inicio')) renderBat(); if (d && page === 'mapa') drawMap() }, 100);

/* Grabación */
function fileName() { const d = new Date(), p = n => String(n).padStart(2, '0'); return `${($('#misName').value || 'vuelo').replace(/[^\w-]+/g, '_')}_${d.getFullYear()}${p(d.getMonth() + 1)}${p(d.getDate())}_${p(d.getHours())}${p(d.getMinutes())}${p(d.getSeconds())}.csv` }
function startRec(auto) {
  rec = {name: fileName(), lines: [cols.join(',')], rows: 0, auto, date: Date.now()};
  if (!auto) S.raw.forEach(l => { if (/^\d/.test(l)) { rec.lines.push(l); rec.rows++ } });
  renderRec(); toast(auto ? 'Despegue detectado: grabando ' + rec.name : 'Grabando ' + rec.name);
}
async function stopRec(why) {
  if (!rec) return; const r = rec; rec = null; renderRec();
  if (!r.rows) return toast('Grabación vacía, no se guardó');
  const f = {name: r.name, date: r.date, csv: r.lines.join('\n') + '\n', rows: r.rows, apo: S.apo, mission: $('#misName').value, demo: S.src === 'demo'};
  try { await db.put(f); toast((why ? why + '. ' : '') + 'Vuelo guardado en Vuelos guardados: ' + r.name, 4500) } catch (e) { download(f.name, f.csv); toast('No se pudo guardar en el navegador; se descargó el CSV') }
  if (page === 'vuelos') renderFlights();
}
function renderRec() { $('#recTxt').textContent = rec ? 'Detener' : 'Grabar'; $('#recDot').classList.toggle('on', !!rec); $('#recDot').style.animation = rec ? 'blink 1s steps(2) infinite' : '' }
$('#btnRec').addEventListener('click', () => { if (rec) stopRec(); else if (S.src === 'none') toast('Conecta la estación terrena primero'); else startRec(false) });
function download(name, text) { const a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([text], {type: 'text/csv'})); a.download = name; document.body.appendChild(a); a.click(); setTimeout(() => { URL.revokeObjectURL(a.href); a.remove() }, 1000) }

/* Base de datos local (IndexedDB) */
const db = {
  h: null,
  open() { if (this.h) return Promise.resolve(this.h); return new Promise((res, rej) => { const r = indexedDB.open('golo-estacion', 1); r.onupgradeneeded = () => r.result.createObjectStore('vuelos', {keyPath: 'id', autoIncrement: true}); r.onsuccess = () => { this.h = r.result; res(this.h) }; r.onerror = () => rej(r.error) }) },
  async tx(mode, fn) { const h = await this.open(); return new Promise((res, rej) => { const t = h.transaction('vuelos', mode), st = t.objectStore('vuelos'); const q = fn(st); t.oncomplete = () => res(q && q.result); t.onerror = () => rej(t.error) }) },
  put(f) { return this.tx('readwrite', s => s.add(f)) },
  all() { return this.tx('readonly', s => s.getAll()) },
  get(id) { return this.tx('readonly', s => s.get(id)) },
  del(id) { return this.tx('readwrite', s => s.delete(id)) }
};

/* ── Cohete 3D (cohete.STL de tu visor anterior) ── */
let rk = null, ren = null, cam = null, scn = null;
function initThree() {
  const cv = $('#c3d'); if (!window.THREE) return fallback3d();
  try { ren = new THREE.WebGLRenderer({canvas: cv, antialias: true, alpha: true}) } catch (e) { return fallback3d() }
  ren.setPixelRatio(Math.min(2, devicePixelRatio)); scn = new THREE.Scene(); cam = new THREE.PerspectiveCamera(32, 1, 1, 10000); cam.position.set(0, 120, 3900); cam.lookAt(0, 0, 0);
  const m = new THREE.MeshStandardMaterial({color: 0xdfe3ea, metalness: .35, roughness: .42}); rk = new THREE.Group(); rk.add(new THREE.Mesh(rocketGeo(), m)); scn.add(rk);
  scn.add(new THREE.AmbientLight(0xffffff, .55)); const key = new THREE.DirectionalLight(0xffffff, 1.1); key.position.set(600, 900, 1200); scn.add(key); const rim = new THREE.DirectionalLight(acc(), 1.6); rim.position.set(-900, -300, -600); scn.add(rim);
  resize3d(); (function loop() { requestAnimationFrame(loop); if (page === 'vuelo') ren.render(scn, cam) })();
}
let stlPos = null;
function rocketGeo() {
  if (!stlPos) { const b = atob(window.COHETE_STL_B64 || ''), buf = new Uint8Array(b.length); for (let i = 0; i < b.length; i++) buf[i] = b.charCodeAt(i); const dv = new DataView(buf.buffer), n = buf.length > 84 ? dv.getUint32(80, true) : 0; stlPos = new Float32Array(n * 9); for (let i = 0; i < n; i++) for (let v = 0; v < 3; v++) for (let k = 0; k < 3; k++) stlPos[i * 9 + v * 3 + k] = dv.getFloat32(84 + i * 50 + 12 + v * 12 + k * 4, true) }
  const geo = new THREE.BufferGeometry(); geo.setAttribute('position', new THREE.BufferAttribute(stlPos.slice(), 3)); geo.computeVertexNormals(); geo.center(); geo.rotateZ(-Math.PI / 2); return geo;
}
let mini = null;
function initMini() {
  const cv = $('#c3dm'); if (!window.THREE) { $('#miniWrap').insertAdjacentHTML('afterbegin', '<svg viewBox="-60 -110 120 220" style="position:absolute;inset:8% 0 22%;margin:auto;height:62%" aria-hidden="true"><path d="M0-100C14-80 16-50 16 50L30 80 16 76 0 90-16 76-30 80-16 50C-16-50-14-80 0-100Z" fill="#dfe3ea"/></svg>'); return }
  let r; try { r = new THREE.WebGLRenderer({canvas: cv, antialias: true, alpha: true}) } catch (e) { return }
  r.setPixelRatio(Math.min(2, devicePixelRatio)); const sc = new THREE.Scene(), cm = new THREE.PerspectiveCamera(30, 1, 1, 12000); cm.position.set(0, 420, 5200); cm.lookAt(0, -60, 0);
  const g = new THREE.Group(); g.add(new THREE.Mesh(rocketGeo(), new THREE.MeshStandardMaterial({color: 0xe6e9ef, metalness: .3, roughness: .45})));
  const ax = new THREE.Group(); [[0xf2f4f7, [0, 1200, 0]], [0x7d8696, [520, 0, 0]], [0x7d8696, [0, 0, 520]]].forEach(a => { const gg = new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(0, 0, 0), new THREE.Vector3(...a[1])]); ax.add(new THREE.Line(gg, new THREE.LineBasicMaterial({color: a[0], transparent: true, opacity: .55}))) }); g.add(ax); sc.add(g);
  const ring = new THREE.Mesh(new THREE.RingGeometry(620, 632, 96), new THREE.MeshBasicMaterial({color: 0xf2f4f7, transparent: true, opacity: .35, side: THREE.DoubleSide})); ring.rotation.x = -Math.PI / 2; ring.position.y = -980; sc.add(ring);
  for (let i = 0; i < 36; i++) { const a = i / 36 * Math.PI * 2, l = i % 9 === 0 ? 90 : 40, gg = new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(Math.sin(a) * 632, -980, Math.cos(a) * 632), new THREE.Vector3(Math.sin(a) * (632 + l), -980, Math.cos(a) * (632 + l))]); sc.add(new THREE.Line(gg, new THREE.LineBasicMaterial({color: 0xf2f4f7, transparent: true, opacity: i % 9 === 0 ? .7 : .25}))) }
  sc.add(new THREE.AmbientLight(0xffffff, .6)); const k = new THREE.DirectionalLight(0xffffff, 1.1); k.position.set(600, 900, 1200); sc.add(k); const rim = new THREE.DirectionalLight(0xffffff, 1.2); rim.position.set(-900, -300, -600); sc.add(rim);
  mini = {r, sc, cm, g}; const fit = () => { const w = cv.clientWidth, h = cv.clientHeight; if (!w) return; r.setSize(w, h, false); cm.aspect = w / h; cm.updateProjectionMatrix() };
  (function loop() { requestAnimationFrame(loop); if (page !== 'test' || !golo.port) return; if (!mini.w || mini.w !== cv.clientWidth) { mini.w = cv.clientWidth; fit() } const L = golo.live; if (L && L.o && L.o.q3) g.quaternion.set(L.o.q3[1], L.o.q3[2], L.o.q3[3], L.o.q3[0]); r.render(sc, cm) })();
}
function resize3d() { if (!ren) return; const c = $('#mid'); const w = c.clientWidth, h = c.clientHeight; if (!w) return; ren.setSize(w, h, false); cam.aspect = w / h; cam.position.z = h > w ? 5200 : 3900; cam.updateProjectionMatrix() }
function fallback3d() { $('#mid').insertAdjacentHTML('afterbegin', '<svg viewBox="-60 -110 120 220" style="position:absolute;inset:10% 0;margin:auto;height:70%" aria-hidden="true"><path d="M0-100C14-80 16-50 16 50L30 80 16 76 0 90-16 76-30 80-16 50C-16-50-14-80 0-100Z" fill="#dfe3ea"/></svg>') }
addEventListener('resize', () => { resize3d(); S.dirty = true; if (page === 'graf') drawBig(); if (page === 'mapa') drawMap() });

/* ── Gráficas de análisis ── */
const VARS = [['alt', 'Altitud', 'm', 0], ['vel', 'Velocidad', 'm/s', 1], ['ax', 'Aceleración', 'g', 2], ['gx', 'Giro X', 'rad/s', 2], ['tilt', 'Inclinación', '°', 0], ['vbat', 'Batería', 'V', 2], ['rssi', 'RSSI', 'dBm', 0], ['snr', 'SNR', 'dB', 1]];
let sel = ['alt', 'vel'], flight = null, src = '';
$('#vars').innerHTML = VARS.map(v => `<button type="button" data-v="${v[0]}">${v[1]}</button>`).join('');
$('#vars').addEventListener('click', e => { const b = e.target.closest('button'); if (!b) return; const v = b.dataset.v; sel = sel.includes(v) ? sel.filter(x => x !== v) : [...sel.slice(-1), v]; if (!sel.length) sel = [v]; drawBig() });
let big = null;
function parseCsv(txt) {
  const lines = txt.trim().split(/\r?\n/); const hd = lines[0].split(',').map(x => x.trim()); const ix = n => hd.indexOf(n); const it = ix('t_ms');
  if (it < 0) throw new Error('No encontré la columna t_ms; usa el CSV de la estación o el logNNN.csv de la microSD');
  const map = {alt: ix('alt_m'), vel: ix('vel_ms'), ax: ix('ax_g'), gx: ix('gx_rads'), st: ix('state'), rssi: ix('rssi'), snr: ix('snr'), vbat: ix('vbat'), q0: ix('q0'), q1: ix('q1'), q2: ix('q2'), q3: ix('q3')};
  const rows = []; let t0 = null;
  for (const l of lines.slice(1)) { const c = l.split(','); const t = parseFloat(c[it]); if (!fin(t)) continue; if (t0 === null) t0 = t; const r = {t: (t - t0) / 1000}; for (const k in map) r[k] = map[k] >= 0 && c[map[k]] !== '' ? parseFloat(c[map[k]]) : NaN; r.tilt = ori([r.q0, r.q1, r.q2, r.q3]).tilt; rows.push(r) }
  if (rows.length < 2) throw new Error('El archivo no tiene filas de datos');
  return rows;
}
function drawBig() {
  $$('#vars button').forEach(b => b.setAttribute('aria-pressed', sel.includes(b.dataset.v)));
  $('#gSrc').textContent = src || 'Sin vuelo cargado';
  if (!flight || flight.length < 2) { $('#cBig').innerHTML = ''; $('#stats').innerHTML = `<div class="card empty" style="grid-column:1/-1"><strong>No hay vuelo para graficar</strong>Carga un CSV, abre uno en Vuelos guardados o usa la sesión actual de la estación.</div>`; big = null; return }
  const x0 = flight[0].t, x1 = flight[flight.length - 1].t, F = decim(flight, 1500);
  const ser = sel.map(k => { const r = range(F.map(q => q[k]), Infinity, -Infinity); const v = VARS.find(x => x[0] === k); return {k, pts: F.map(q => [q.t, q[k]]), min: fin(r[0]) ? r[0] : 0, max: fin(r[1]) ? r[1] : 1, dec: v[3] > 1 ? 1 : 0} });
  big = chart($('#cBig'), ser, {x0, x1, dot: false, xt: 8}); big.x0 = x0; big.x1 = x1;
  const a = flight.reduce((m, r) => (fin(r.alt) && r.alt > (m.alt || -Infinity)) ? r : m, flight[0]), vm = Math.max(0, ...flight.map(r => Math.abs(r.vel)).filter(fin)), am = Math.max(0, ...flight.map(r => Math.abs(r.ax)).filter(fin));
  const lift = flight.find(r => r.st >= 2), tl = lift ? lift.t : x0;
  $('#stats').innerHTML = [['Apogeo', fmt(a.alt, 0) + ' m'], ['Tiempo al apogeo', fmt(a.t - tl, 1) + ' s'], ['Velocidad máxima', fmt(vm, 0) + ' m/s'], ['Mach máximo', fmt(vm / 343, 2)], ['Aceleración máxima', fmt(am, 1) + ' g'], ['Duración', fmt(x1 - x0, 0) + ' s']].map(s => `<div class="card"><div class="lab">${s[0]}</div><div class="num" style="font-size:20px">${s[1]}</div></div>`).join('');
}
$('#cBig').addEventListener('pointermove', e => {
  if (!big) return; const r = e.currentTarget.getBoundingClientRect(), x = e.clientX - r.left, t = big.x0 + (x - big.L) / big.iw * (big.x1 - big.x0);
  if (t < big.x0 || t > big.x1) { $('#tip').style.display = 'none'; return }
  let lo = 0, hi = flight.length - 1; while (hi - lo > 1) { const m = (lo + hi) >> 1; if (flight[m].t < t) lo = m; else hi = m } const row = flight[lo];
  const tip = $('#tip'); tip.style.display = 'block'; tip.innerHTML = `<strong>t = ${fmt(row.t, 1)} s</strong><br>` + sel.map(k => { const v = VARS.find(q => q[0] === k); return `${v[1]}: ${fmt(row[k], v[3])} ${v[2]}` }).join('<br>'); tip.style.left = Math.min(x + 14, r.width - 180) + 'px'; tip.style.top = '20px';
  let ln = $('#cBig .hair'); if (!ln) { ln = document.createElementNS(NS, 'line'); ln.setAttribute('class', 'hair'); ln.setAttribute('stroke', 'rgba(255,255,255,.35)'); $('#cBig').appendChild(ln) } ln.setAttribute('x1', x); ln.setAttribute('x2', x); ln.setAttribute('y1', big.Tp); ln.setAttribute('y2', big.Tp + big.ih);
});
$('#cBig').addEventListener('pointerleave', () => { $('#tip').style.display = 'none' });
function loadFlight(rows, name) { flight = rows; src = name; if (page !== 'graf') go('graf'); else drawBig() }
$('#csv').addEventListener('change', e => { const f = e.target.files[0]; if (!f) return; f.text().then(txt => { try { const rows = parseCsv(txt); loadFlight(rows, f.name); toast(fmt(rows.length) + ' filas cargadas de ' + f.name) } catch (er) { toast(er.message, 5000) } e.target.value = '' }) });
$('#useLive').addEventListener('click', () => { if (S.hist.length < 2) return toast('Todavía no hay datos de la estación en esta sesión'); loadFlight(S.hist.map(h => ({t: h.t, alt: h.alt, vel: h.vel, ax: h.ax, gx: h.gx, st: h.st, rssi: h.rssi, snr: h.snr, vbat: h.vbat, tilt: h.tilt})), 'Sesión actual de la estación') });

/* ── Mapa ── */
function drawMap() {
  const svg = $('#map'), W = svg.clientWidth || 800, H = svg.clientHeight || 480; svg.setAttribute('viewBox', `0 0 ${W} ${H}`); const ac = acc(); let h = '';
  for (let k = 0; k < 14; k++) { let d = ''; for (let x = -20; x <= W + 20; x += 20) { const y = H * (k / 13) + 28 * Math.sin(x / 140 + k * 1.3) + 14 * Math.sin(x / 53 + k); d += (x < 0 ? 'M' : 'L') + x + ' ' + y.toFixed(1) } h += `<path d="${d}" fill="none" stroke="rgba(255,255,255,${k % 4 ? 0.035 : 0.07})"/>` }
  const gs = lastGs(), pts = S.hist.filter(q => okLL(q.lat, q.lon)), cur = pts[pts.length - 1];
  const ref = gs ? [gs.gslat, gs.gslon] : cur ? [pts[0].lat, pts[0].lon] : null;
  if (!ref) { svg.innerHTML = h + `<text x="${W / 2}" y="${H / 2}" text-anchor="middle" fill="#9098a6" font-size="15">${S.src === 'none' ? 'Conecta la estación terrena para ver la trayectoria' : 'Esperando posición GPS de la Golo o de la estación…'}</text>`; $('#mLL').textContent = '–'; $('#mAlt').textContent = '–'; $('#mDist').textContent = '–'; $('#mBrg').textContent = '–'; return }
  const P = decim(pts, 800).map(q => enu(ref[0], ref[1], q.lat, q.lon)); const padQ = pts.find(q => q.st <= 1) || pts[0];
  const ext = Math.max(150, ...P.map(p => Math.hypot(p[0], p[1]))) * 1.25, step = niceMax(ext / 3, 50), sc = Math.min(W, H) / 2 / (step * 3.3), cx = W / 2, cy = H / 2, X = (e, n) => [cx + e * sc, cy - n * sc];
  const g0 = X(0, 0);
  [1, 2, 3].forEach(i => { const r = i * step; h += `<circle cx="${g0[0]}" cy="${g0[1]}" r="${r * sc}" fill="none" stroke="rgba(255,255,255,.12)" stroke-dasharray="4 6"/><text x="${g0[0]}" y="${g0[1] - r * sc - 6}" text-anchor="middle" fill="#9098a6" font-size="12">${r >= 1000 ? fmt(r / 1000, 1) + ' km' : fmt(r) + ' m'}</text>` });
  if (P.length > 1) h += `<path d="${P.map((p, i) => { const q = X(...p); return (i ? 'L' : 'M') + q[0].toFixed(1) + ' ' + q[1].toFixed(1) }).join('')}" fill="none" stroke="${ac}" stroke-width="3" style="filter:drop-shadow(0 0 6px ${ac})"/>`;
  if (padQ) { const p = X(...enu(ref[0], ref[1], padQ.lat, padQ.lon)); h += `<rect x="${p[0] - 6}" y="${p[1] - 6}" width="12" height="12" fill="#e9edf3"/><text x="${p[0] + 12}" y="${p[1] + 4}" fill="#e9edf3" font-size="13">Rampa</text>` }
  if (gs) h += `<path d="M${g0[0]} ${g0[1] - 10}l9 16h-18z" fill="#e9edf3"/><text x="${g0[0] + 14}" y="${g0[1] + 5}" fill="#e9edf3" font-size="13">Estación terrena</text>`;
  if (cur) { const [e, n] = enu(ref[0], ref[1], cur.lat, cur.lon), cp = X(e, n); h += `<circle cx="${cp[0]}" cy="${cp[1]}" r="14" fill="${ac}" fill-opacity=".25"/><circle cx="${cp[0]}" cy="${cp[1]}" r="6" fill="${ac}" stroke="#121316" stroke-width="2"/><text x="${cp[0] + 14}" y="${cp[1] - 10}" fill="#fff" font-size="13" font-weight="600">Golo</text>` }
  h += `<g transform="translate(${W - 46},40)"><circle r="20" fill="rgba(0,0,0,.4)" stroke="rgba(255,255,255,.15)"/><path d="M0-14l5 12h-10z" fill="${ac}"/><text y="14" text-anchor="middle" fill="#ccc" font-size="11">N</text></g>`;
  svg.innerHTML = h;
  if (cur) { $('#mLL').innerHTML = cur.lat.toFixed(6) + '<span class=deg>°</span><br>' + cur.lon.toFixed(6) + '<span class=deg>°</span>'; $('#mAlt').textContent = fmt(cur.altg, 1) + ' m'; $('#gmaps').href = 'https://www.google.com/maps?q=' + cur.lat.toFixed(6) + ',' + cur.lon.toFixed(6) } else { $('#mLL').textContent = 'Sin posición'; $('#mAlt').textContent = '–' }
  if (cur && gs) { const [e, n] = enu(gs.gslat, gs.gslon, cur.lat, cur.lon); $('#mDist').textContent = fmt(Math.hypot(e, n), 0) + ' m'; $('#mBrg').textContent = 'Rumbo ' + fmt((Math.atan2(e, n) * D + 360) % 360, 0) + '° desde la estación' } else { $('#mDist').textContent = '–'; $('#mBrg').textContent = gs ? 'La Golo no tiene posición' : 'La estación no tiene posición' }
}
$('#copyLL').addEventListener('click', () => { const t = $('#mLL').innerText.replace(/\n/, ', ').replace(/°/g, ''); navigator.clipboard.writeText(t).then(() => toast('Coordenadas copiadas'), () => toast('No se pudo copiar: ' + t)) });
$('#gmaps').addEventListener('click', e => { if ($('#gmaps').getAttribute('href') === '#') { e.preventDefault(); toast('Todavía no hay posición de la Golo') } });
$('#gmaps').target = '_blank'; $('#gmaps').rel = 'noopener';

/* ═══════════════════ Golo por USB ═══════════════════ */
const golo = {port: null, info: null, cfg: null, edit: {}, mission: '', pend: [], live: null, demo: false, log: []};
function usbLog(l) { golo.log.push(l); if (golo.log.length > 60) golo.log.shift(); const el = $('#usbLog'); if (el) { el.textContent = golo.log.join('\n'); el.scrollTop = el.scrollHeight } }
function goloLine(l) {
  l = l.trim(); if (!l) return;
  if (l[0] !== '{') return usbLog(l);
  let m; try { m = JSON.parse(l) } catch { return usbLog(l) }
  if (m.c === undefined && m.t !== undefined) return onStream(m);
  if (m.c === 'pyro_fire' && m.ok === undefined) return onFireEv(m);
  if (m.c === 'cal' && m.ok === undefined) return onCalProgress(m);
  const i = golo.pend.findIndex(p => p.c === m.c || m.c === '?');
  if (i >= 0) { const p = golo.pend.splice(i, 1)[0]; clearTimeout(p.to); p.res(m) } else usbLog(l);
}
function gcmd(o, ms = 2500) {
  return new Promise((res, rej) => {
    if (!golo.port) return rej(new Error('La Golo no está conectada'));
    const p = {c: o.c, res, to: setTimeout(() => { const k = golo.pend.indexOf(p); if (k >= 0) golo.pend.splice(k, 1); rej(new Error('La Golo no contestó (' + o.c + ')')) }, ms)};
    golo.pend.push(p);
    golo.port.write(JSON.stringify(o) + '\n').catch(e => { clearTimeout(p.to); const k = golo.pend.indexOf(p); if (k >= 0) golo.pend.splice(k, 1); rej(e) });
  });
}
async function goloConnect(savedPort) {
  if (!hasSerial()) return serialMissing();
  if (golo.port) await goloDisconnect();
  const lp = new LinePort(goloLine, goloClosed);
  try {
    const p = await lp.open(115200, savedPort);
    if (S.port && S.port.port === p) { await lp.close(); return toast('Ese puerto ya es la estación terrena') }
    golo.port = lp; golo.demo = false; store.set('goloPort', portKey(p));
    await goloHandshake();
  } catch (e) { if (e.name !== 'NotFoundError') toast('No se pudo abrir el puerto: ' + e.message, 5000) }
}
async function goloHandshake() {
  renderUsb();
  try {
    let info = null;
    for (let k = 0; k < 3 && !info; k++) { try { info = await gcmd({c: 'hello'}, 1500) } catch (e) { if (k === 2) throw e } }
    if (info.board !== 'golo2') toast('El puerto contestó, pero no se identificó como Golo 2');
    golo.info = info; await readCfg(); if (page === 'test') setStream(true);
    renderUsb(); renderCfg(); toast('Golo conectada por USB' + (golo.demo ? ' (demostración)' : ''));
  } catch (e) { toast(e.message + '. ¿Es el puerto de la Golo y está en modo USB (LED azul)?', 6000); renderUsb() }
}
function goloClosed() { if (!golo.port) return; golo.port = null; golo.info = null; golo.cfg = null; golo.live = null; golo.pend.forEach(p => { clearTimeout(p.to); p.res({ok: 0, msg: 'desconectada'}) }); golo.pend = []; renderUsb(); renderCfg(); toast('La Golo se desconectó del USB') }
async function goloDisconnect() { const p = golo.port; if (!p) return; try { await gcmd({c: 'stream', hz: 0}, 600) } catch {} await p.close(); if (golo.port) goloClosed() }
async function readCfg() {
  const m = await gcmd({c: 'cfg_get'}, 3000);
  golo.cfg = m.cfg || {}; golo.mission = m.mission || ''; golo.edit = {};
  if (fin(golo.cfg.BAT_CELLS)) { batCells = golo.cfg.BAT_CELLS; store.set('cells', batCells) }
  if (golo.mission) { $('#misName').value = golo.mission; $('#misTitle').textContent = golo.mission; store.set('mision', golo.mission) }
  setDirty(false);
}
async function setStream(on) { if (!golo.port || !golo.cfg) return; try { await gcmd({c: 'stream', hz: on ? 20 : 0}, 1500) } catch {} }
function onStream(m) {
  m.o = ori(m.q); golo.live = m; golo.liveT = performance.now();
  if (page === 'test') { renderImuLive(); renderGpsLive() }
  if (page === 'inicio' || page === 'vuelo') renderBat();
}

function renderUsb() {
  const on = !!golo.port && !!golo.info, cf = golo.info;
  const desc = cf ? `Firmware ${esc(cf.fw || '?')}${cf.bench ? ', compilado con BENCH_TEST (banco)' : ', compilado para vuelo real'}. Flash ${cf.jedec ? 'JEDEC ' + Number(cf.jedec).toString(16).toUpperCase() : 'sin respuesta'}.` : '';
  $$('.usbBanner').forEach(el => {
    el.innerHTML = on ? `<div class="card usb"><svg width="34" height="58" viewBox="0 0 34 58" aria-hidden="true"><rect x="2" y="8" width="30" height="48" rx="5" fill="none" stroke="var(--acc)" stroke-width="2"/><rect x="15" y="0" width="4" height="9" fill="var(--acc)"/><rect x="9" y="14" width="16" height="14" rx="2" fill="none" stroke="var(--acc)" stroke-width="1.6"/></svg><div style="flex:1 1 260px"><h2 style="font-size:20px">Golo 2 conectada por USB${golo.demo ? '<span class="demo-tag">demostración</span>' : ''}</h2><div class="mute">${desc}</div></div><span class="pill on"><span class="dot"></span>Pirotecnia desarmada</span><button class="btn" type="button" data-usboff>Desconectar</button></div>`
      : `<div class="card usb off" style="justify-content:center;text-align:center;flex-direction:column;padding:40px 20px"><h2 style="font-size:22px">${golo.port ? 'Esperando respuesta de la Golo…' : 'Conecta la Golo por USB‑C'}</h2><p class="mute" style="margin:0;max-width:56ch">Enciéndela con el USB conectado: entra sola en modo configuración (LED azul) y no se arma. Usa un cable de datos, no solo de carga.</p><div style="display:flex;gap:10px;flex-wrap:wrap;justify-content:center"><button class="btn pri" type="button" data-usbon>Conectar Golo</button><button class="btn" type="button" data-usbdemo>Demostración sin hardware</button></div></div>`;
  });
  $$('.needUsb').forEach(el => el.style.display = on ? '' : 'none'); $$('.usbB').forEach(el => el.style.display = on ? '' : 'none'); $('#testAll').disabled = !on;
  $('#usbHome').innerHTML = on ? `<div class="pill on"><span class="dot"></span>Golo 2 conectada${golo.demo ? ' (demostración)' : ''}</div><div class="mute">${desc}</div><div style="display:flex;gap:10px;flex-wrap:wrap"><button class="btn" type="button" data-goto="config">Configurar</button><button class="btn" type="button" data-goto="test">Testeo</button><button class="btn" type="button" data-usboff>Desconectar</button></div>`
    : `<div class="pill"><span class="dot"></span>${golo.port ? 'Puerto abierto, sin respuesta' : 'No conectada'}</div><div class="mute">Conéctala por USB‑C para configurarla o probar sensores.</div><div style="display:flex;gap:10px;flex-wrap:wrap"><button class="btn pri" type="button" data-usbon>Conectar Golo</button><button class="btn" type="button" data-usbdemo>Demostración</button></div>`;
  renderSens(); renderPyro(); renderGoloRec();
}
document.addEventListener('click', e => {
  if (e.target.closest('[data-usbon]')) goloConnect();
  if (e.target.closest('[data-usboff]')) goloDisconnect();
  if (e.target.closest('[data-usbdemo]')) startGoloDemo();
  const g = e.target.closest('[data-goto]'); if (g) go(g.dataset.goto);
});

/* ── Configurar ── */
let cfgTab = 'vuelo', dirty = false;
const CFG = [['vuelo', 'Parámetros de vuelo'], ['pyro', 'Pirotecnia'], ['bat', 'Batería'], ['radio', 'Radio LoRa'], ['cal', 'Calibración']];
const FV = [
  ['Detección de eventos', [['LIFTOFF_THRESH', 'Umbral de despegue', 'm/s²', 'Aceleración total que cuenta como despegue'], ['THRESH_LIFTOFF', 'Muestras para despegue', 'a 100 Hz', 'Lecturas seguidas sobre el umbral'], ['THRESH_COASTING', 'Muestras para fin de empuje', 'a 100 Hz', 'Aceleración del Kalman negativa'], ['THRESH_APOGEE', 'Muestras para apogeo', 'a 100 Hz', 'Lecturas con velocidad negativa'], ['MIN_THRUST_APOGEE', 'Tiempo mínimo hasta el apogeo', 'ms', 'Si llega antes, se toma como falso despegue'], ['MAIN_ALTITUDE_M', 'Altura del paracaídas principal', 'm', 'Pyro 2 dispara bajando de esta altura'], ['THRESH_MAIN', 'Muestras para principal', 'a 100 Hz', 'Lecturas seguidas debajo de esa altura'], ['VEL_TOUCHDOWN', 'Velocidad de aterrizaje', 'm/s', 'Por debajo se considera en tierra'], ['THRESH_TOUCHDOWN', 'Muestras para aterrizaje', 'a 100 Hz', 'Lecturas seguidas bajo esa velocidad']]],
  ['Calibración en la rampa', [['THRESH_CALIB', 'Muestras quieta para pasar a Listo', 'a 100 Hz', '1000 = 10 s sin moverse'], ['ALLOWED_ACC_ERR', 'Tolerancia del acelerómetro', 'm/s²', 'Cambio máximo entre lecturas'], ['ALLOWED_GYRO_ERR', 'Tolerancia del giroscopio', 'rad/s', 'Cambio máximo entre lecturas'], ['MOTION_ALERT_MIN', 'Pitido de movimiento después de', 'muestras', 'Avisa si la mueven a media calibración']]],
  ['Filtro de Kalman y orientación', [['NOISE_IMU', 'Ruido del IMU', '', 'Q del modelo de aceleración'], ['NOISE_BARO', 'Ruido del barómetro en empuje', '', 'Ignora el baro con el motor encendido'], ['NOISE_BARO_INIT', 'Ruido del barómetro en rampa', '', 'R en calibración y Listo'], ['NOISE_OFFSET', 'Ruido del sesgo', '', 'Q del sesgo del acelerómetro'], ['twoKp', '2·Kp de Mahony', '', 'Corrección proporcional (LAZARUS 1.0)'], ['twoKi', '2·Ki de Mahony', '', 'Corrección integral (LAZARUS 0.02)']]]];
const val = k => golo.edit[k] !== undefined ? golo.edit[k] : golo.cfg ? golo.cfg[k] : undefined;
function F(k, l, u, h, scale = 1) { const v = val(k); return `<label class="f">${l}<span class="unit"><input class="fld" type="number" step="any" value="${fin(v) ? +(v * scale).toPrecision(7) : ''}" data-k="${k}" data-sc="${scale}"><span>${u}</span></span><small>${h}</small></label>` }
function seqHTML(en, pu, id) { const tot = Math.max(en + pu, 1000), W = v => v / tot * 100; return `<div class="seq" ${id ? `id="${id}"` : ''}><span class="tl">PYRO_EN</span><div class="tr"><i style="left:0;width:${W(en + pu)}%"></i><b></b></div><span class="tl">Cerillo</span><div class="tr"><i style="left:${W(en)}%;width:${W(pu)}%"></i><b></b></div><span></span><div class="ax"><span>0 ms</span><span>${fmt(en)} ms</span><span>${fmt(en + pu)} ms</span></div></div>` }
const CONT_DIV = 8.2 / (75 + 8.2);
function renderCfg() {
  $('#cfgTabs').innerHTML = CFG.map(c => `<button type="button" data-c="${c[0]}" aria-pressed="${cfgTab === c[0]}">${c[1]}</button>`).join('');
  if (!golo.cfg) { $('#cfgBody').innerHTML = ''; return }
  let h = '';
  if (cfgTab === 'vuelo') h = `<div class="card" style="margin-bottom:16px;display:flex;flex-wrap:wrap;gap:12px 24px;align-items:center"><strong>Modo</strong><span class="pill ${golo.info && golo.info.bench ? '' : 'on'}"><span class="dot"></span>${golo.info && golo.info.bench ? 'Banco de pruebas (BENCH_TEST)' : 'Vuelo real'}</span><span class="mute">Se elige al compilar, con #define BENCH_TEST en config.h. Los umbrales de despegue, principal y aterrizaje se guardan por separado para cada modo.</span></div>` + FV.map(g => `<div class="card" style="margin-bottom:16px"><h3 style="font-size:16px;margin-bottom:14px">${g[0]}</h3><div class="grid">${g[1].map(f => F(...f)).join('')}</div></div>`).join('');
  if (cfgTab === 'pyro') { const en = +val('PYRO_EN_LEAD_MS') || 0, pu = +val('PYRO_PULSE_MS') || 0, b = batNow(), vb = b ? b.v : 4.0 * batCells;
    h = `<div class="card" style="margin-bottom:16px"><div style="display:flex;flex-wrap:wrap;justify-content:space-between;gap:10px"><h3 style="font-size:16px">Secuencia de disparo</h3><span class="mute">Primero se habilita la potencia (PYRO_EN), luego se cierra el canal del cerillo.</span></div><div id="seqCfg">${seqHTML(en, pu)}</div><div class="grid" style="margin-top:12px">${F('PYRO_EN_LEAD_MS', 'Adelanto de PYRO_EN', 'ms', 'En alto antes de encender el cerillo') + F('PYRO_PULSE_MS', 'Pulso del cerillo', 'ms', 'Igual para los dos canales')}</div></div>
    <div class="grid" style="grid-template-columns:repeat(auto-fit,minmax(300px,1fr));margin-bottom:16px">${[['Pyro 1, drogue', 'PB8', 'Al entrar a DROGUE (apogeo detectado)'], ['Pyro 2, principal', 'PB9', 'Al entrar a MAIN, bajando de ' + fmt(val('MAIN_ALTITUDE_M'), 0) + ' m']].map(p => `<div class="card" style="display:flex;flex-direction:column;gap:8px"><h3 class="num" style="font-size:18px;font-weight:400">${p[0]}</h3><div class="lab">${p[1]}</div><div>${p[2]}</div></div>`).join('')}</div>
    <div class="card"><h3 style="font-size:16px;margin-bottom:12px">Continuidad</h3><label style="display:flex;align-items:center;gap:10px;min-height:44px"><input type="checkbox" data-k="PYRO_CONT_ENABLE" ${val('PYRO_CONT_ENABLE') ? 'checked' : ''} style="width:20px;height:20px;accent-color:var(--acc)">No pasar a Listo sin continuidad en los dos canales</label><div class="grid" style="margin-top:8px">${F('CONT_THRESHOLD_V', 'Umbral de continuidad', 'V', 'En el ADC (PC0 y PC1). Abajo de esto el canal está abierto')}</div><p class="mute" style="margin:12px 0 0">Divisor de 75 kΩ y 8.2 kΩ. Con ${fmt(vb, 1)} V de batería, un cerillo bueno da unos ${fmt((vb - .4) * CONT_DIV, 2)} V en el ADC y un canal abierto casi 0 V. PYRO_EN se enciende 30 ms cada 250 ms para leer.</p></div>` }
  if (cfgTab === 'bat') { const C = +val('BAT_CELLS') || batCells, al = +val('BAT_ALERT_CELL') || 3.5;
    h = `<div class="card" style="margin-bottom:16px"><h3 style="font-size:16px;margin-bottom:12px">Celdas de la batería</h3><div class="seg" role="radiogroup" aria-label="Número de celdas">${[1, 2, 3, 4, 5, 6].map(n => `<button type="button" role="radio" data-cells="${n}" aria-checked="${n === C}">${n}S</button>`).join('')}</div>${C > 3 ? '<p class="warn" style="margin:12px 0 0;max-width:70ch">La TVS de entrada de esta placa (SMAJ15CA) empieza a conducir arriba de 16.7 V. Con más de 3S cámbiala por una SMAJ26CA antes de conectar la batería.</p>' : '<p class="mute" style="margin:12px 0 0">La Golo calcula el porcentaje y la alerta con este número.</p>'}</div>
    <div class="grid" style="grid-template-columns:repeat(auto-fit,minmax(300px,1fr))"><div class="card"><h3 style="font-size:16px;margin-bottom:14px">Medición</h3><div class="grid" style="grid-template-columns:1fr 1fr">${F('BAT_ALERT_CELL', 'Alerta de batería baja', 'V/celda', 'Se avisa en la telemetría') + F('SHUNT_OHM', 'Resistencia del shunt R39', 'mΩ', 'Para medir corriente con el INA226', 1000)}</div></div>
    <div class="card" style="padding:4px 4px 0;overflow-x:auto"><table><thead><tr><th>Con ${C}S</th><th>Voltaje</th></tr></thead><tbody>${[['Lleno', 4.2], ['Alerta', al], ['Vacío', 3.3]].map(r => `<tr><td>${r[0]}</td><td class="num" style="font-size:14px">${fmt(r[1] * C, 1)} V</td></tr>`).join('')}</tbody></table></div></div>` }
  if (cfgTab === 'radio') { const chg = (+val('LORA_MHZ') !== 916 || +val('LORA_BW') !== 250 || +val('LORA_SF') !== 7 || +val('LORA_CR') !== 5);
    h = `<div class="card"><p class="mute" style="margin:0 0 14px">E22‑900M22S en la Golo. La estación (RFM95W con GS_GOLO2) está fija en 916 MHz, BW 250 kHz, SF7 y CR 4/5: si cambias esos cuatro, cámbialos también en gs_radio.cpp o no recibirá paquetes.</p>${chg ? '<p class="warn" style="margin:0 0 14px">Estos valores ya no coinciden con la estación GS_GOLO2.</p>' : ''}<div class="grid">${F('LORA_MHZ', 'Frecuencia', 'MHz', 'Banda ISM 902 a 928 MHz') + F('LORA_BW', 'Ancho de banda', 'kHz', 'Más ancho: más rápido, menos alcance') + F('LORA_SF', 'Factor de dispersión', 'SF', 'De 5 a 12; más alto llega más lejos') + F('LORA_CR', 'Tasa de codificación', '4/x', 'De 5 a 8') + F('LORA_POWER', 'Potencia', 'dBm', 'Máximo 22 en el E22‑900M22S') + F('LORA_TX_MS', 'Intervalo de envío', 'ms', '25 = manda en cuanto termina el anterior (~20 Hz)')}</div><p class="mute" style="margin:14px 0 0">Al guardar, la Golo se los pasa al G071 en ese momento.</p></div>` }
  if (cfgTab === 'cal') { const ax = ['X', 'Y', 'Z'];
    h = `<div class="card" style="padding:4px 4px 0;overflow-x:auto"><table><thead><tr><th>Eje</th><th>Acelerómetro, m/s²</th><th>Giroscopio, rad/s</th></tr></thead><tbody>${ax.map(a => `<tr><td><b>${a}</b></td><td>${fmt(val('A' + a + '_OFF'), 5)}</td><td>${fmt(val('G' + a + '_OFF'), 5)}</td></tr>`).join('')}</tbody></table></div><div style="display:flex;flex-wrap:wrap;gap:10px;margin-top:16px;align-items:center"><button class="btn pri" type="button" id="calImu">Calibrar IMU (5 s quieta)</button><span class="mute" id="calTxt">Pon la Golo quieta sobre la mesa, con el eje que quieras que marque 1 g hacia abajo o arriba.</span></div><p class="mute">Los offsets se guardan en la flash junto con los demás parámetros; ya no hace falta recompilar.</p>` }
  $('#cfgBody').innerHTML = h; setDirty(dirty);
}
function setDirty(d) { dirty = d; const n = Object.keys(golo.edit).length; $('#dirty').textContent = d && n ? `${n} cambio${n > 1 ? 's' : ''} sin guardar` : golo.cfg ? 'Todo guardado en la Golo' : '' }
$('#cfgTabs').addEventListener('click', e => { const b = e.target.closest('button'); if (b) { cfgTab = b.dataset.c; renderCfg() } });
$('#cfgBody').addEventListener('input', e => {
  const k = e.target.dataset && e.target.dataset.k; if (!k || !golo.cfg) return;
  let v = e.target.type === 'checkbox' ? (e.target.checked ? 1 : 0) : parseFloat(e.target.value) / (+e.target.dataset.sc || 1);
  if (!fin(v)) return;
  if (v === golo.cfg[k]) delete golo.edit[k]; else golo.edit[k] = v;
  setDirty(true);
  if (k === 'PYRO_EN_LEAD_MS' || k === 'PYRO_PULSE_MS') $('#seqCfg').innerHTML = seqHTML(+val('PYRO_EN_LEAD_MS') || 0, +val('PYRO_PULSE_MS') || 0);
});
$('#cfgBody').addEventListener('click', async e => {
  const c = e.target.closest('[data-cells]');
  if (c) { const n = +c.dataset.cells; if (n === golo.cfg.BAT_CELLS) delete golo.edit.BAT_CELLS; else golo.edit.BAT_CELLS = n; batCells = n; store.set('cells', n); setDirty(true); renderCfg(); renderBat() }
  if (e.target.id === 'calImu') {
    e.target.disabled = true; e.target.textContent = 'Calibrando, no la muevas…';
    try { const m = await gcmd({c: 'cal', s: 'imu'}, 20000); if (m.ok) { const keep = golo.edit; await readCfg(); golo.edit = keep; toast('IMU calibrada y guardada en la Golo') } else toast('No se calibró: ' + (m.msg || 'error'), 5000) } catch (er) { toast(er.message) }
    renderCfg();
  }
});
function onCalProgress(m) { const t = $('#calTxt'); if (t) t.textContent = 'Calibrando… ' + fmt(m.progress) + ' %' }
document.addEventListener('click', e => { const g = e.target.closest('[data-goc]'); if (g) { cfgTab = g.dataset.goc; go('config') } });
$('#save').addEventListener('click', async () => {
  if (!golo.cfg) return toast('Conecta la Golo primero');
  const keys = Object.keys(golo.edit); const btn = $('#save'); btn.disabled = true;
  try {
    for (const k of keys) {
      const m = await gcmd({c: 'cfg_set', k, v: golo.edit[k]});
      if (!m.ok) { toast(`${k}: ${m.msg || 'rechazado'}${fin(m.lo) ? ` (de ${m.lo} a ${m.hi})` : ''}`, 6000); btn.disabled = false; return }
    }
    const s = await gcmd({c: 'cfg_save'}, 4000);
    if (!s.ok) throw new Error('La Golo no pudo escribir la flash');
    await readCfg(); renderCfg(); toast(keys.length ? `${keys.length} parámetro${keys.length > 1 ? 's' : ''} guardado${keys.length > 1 ? 's' : ''} en la Golo` : 'Configuración guardada en la Golo');
  } catch (er) { toast(er.message, 5000) }
  btn.disabled = false;
});
$('#readBack').addEventListener('click', async () => { if (!golo.port) return toast('Conecta la Golo primero'); try { await readCfg(); renderCfg(); toast('Parámetros leídos de la Golo') } catch (er) { toast(er.message) } });
$('#defaults').addEventListener('click', async () => {
  if (!golo.port) return toast('Conecta la Golo primero');
  try { await gcmd({c: 'cfg_defaults'}); const before = golo.cfg; await readCfg(); golo.edit = {}; for (const k in golo.cfg) if (before && before[k] !== golo.cfg[k]) golo.edit[k] = golo.cfg[k]; golo.cfg = before ? Object.assign({}, before) : golo.cfg; renderCfg(); setDirty(true); toast('Valores del firmware cargados. Pulsa Guardar en la Golo para que se queden') } catch (er) { toast(er.message) }
});

/* ── Testeo ── */
const SENS = [['imu', 'Acelerómetro y giroscopio', 'LSM6DSO32'], ['mag', 'Magnetómetro', 'IIS2MDC'], ['baro', 'Barómetro', 'MS5611'], ['gps', 'GPS', 'MAX‑M10S, por el G071'], ['radio', 'Radio', 'E22‑900M22S, por el G071'], ['flash', 'Memoria flash', 'W25Q128'], ['ina', 'Batería', 'INA226'], ['sd', 'Tarjeta microSD', 'Ranura TF, por el G071']];
const ss = {};
function renderSens() {
  $('#sensors').innerHTML = SENS.map(s => { const r = ss[s[0]] || {st: 'idle'}; const lab = {idle: 'Sin probar', run: 'Probando…', ok: 'Correcto', err: 'Revisar'}[r.st];
    return `<div class="row"><div style="flex:1 1 180px"><div style="font-weight:650">${s[1]}</div><div class="lab">${s[2]}</div></div><div style="flex:2 1 200px;font-variant-numeric:tabular-nums;color:${r.st === 'idle' ? 'var(--mute)' : 'var(--ink)'}">${r.st === 'idle' ? 'Aún sin lectura' : r.st === 'run' ? 'Leyendo…' : esc(r.msg || '')}</div><span class="pill st ${r.st}">${lab}</span><button class="btn" type="button" data-t="${s[0]}" aria-label="Probar ${s[1]}" ${golo.info && r.st !== 'run' ? '' : 'disabled'}>Probar</button></div>` }).join('');
}
async function test(id) { ss[id] = {st: 'run'}; renderSens(); try { const m = await gcmd({c: 'test', s: id}, 4000); ss[id] = {st: m.ok ? 'ok' : 'err', msg: m.msg} } catch (e) { ss[id] = {st: 'err', msg: e.message} } renderSens() }
$('#sensors').addEventListener('click', e => { const b = e.target.closest('[data-t]'); if (b) test(b.dataset.t) });
$('#testAll').addEventListener('click', async () => { for (const s of SENS) await test(s[0]) });
document.addEventListener('click', async e => { const b = e.target.closest('[data-out]'); if (!b) return; if (!golo.info) return toast('Conecta la Golo primero'); b.disabled = true; try { await gcmd({c: 'out', o: b.dataset.out}, 4000); toast({buzz: 'Buzzer: 1 kHz durante 200 ms', led: 'LED en blanco 300 ms', servo: 'Servos PWM 1 a 4 a 90° y de regreso a 0°'}[b.dataset.out]) } catch (er) { toast(er.message) } b.disabled = false });
/* GPS en vivo: el G071 manda GpsMsg al F405 a 10 Hz y el F405 lo agrega al stream */
const gpsL = {t0: 0, ttff: null, last: 0};
function renderGpsLive() {
  const m = golo.live, el = $('#gpsLive'); if (!m || !el) return;
  const now = performance.now(); if (now - gpsL.last < 250) return; gpsL.last = now;
  const g = m.gps;
  if (!g) { el.innerHTML = '<div class="mute">Este firmware no manda el GPS por USB. Carga el F405_GOLO2 nuevo.</div>'; return }
  if (!gpsL.t0) gpsL.t0 = now;
  const link = g.age >= 0 && g.age < 1500, mod = !!(g.st & 2), fx = !!(g.st & 4), la = g.la / 1e7, lo = g.lo / 1e7, pos = okLL(la, lo);
  if (fx && gpsL.ttff === null) gpsL.ttff = (now - gpsL.t0) / 1000;
  const [txt, cls] = !link ? [g.age < 0 ? 'El G071 no ha mandado nada' : `Sin datos del G071 hace ${fmt(g.age / 1000, 1)} s`, 'err'] : !mod ? ['El G071 no encontró el MAX‑M10S', 'err'] : fx ? ['Fix 3D', 'ok'] : ['Buscando satélites…', ''];
  const hint = !link ? 'Revisa la UART entre F405 y G071 (PA9/PA10 ↔ PB7/PB6) y que el G071 tenga su firmware.' : !mod ? 'El G071 prueba 9600 y 115200 baudios al arrancar. Revisa PA2/PA3, el reset PB8 y la alimentación del GPS; luego reinicia.' : fx ? (gpsL.ttff !== null ? `Primer fix en ${fmt(gpsL.ttff, 0)} s desde que abriste Testeo.` : '') : 'En arranque en frío tarda de 30 s a varios minutos. Necesita cielo abierto: dentro de casa casi nunca fija. Es normal ver 0 satélites al principio.';
  el.innerHTML = `<div style="display:flex;align-items:center;gap:18px;flex-wrap:wrap;margin-bottom:10px"><div><div class="lab">Satélites</div><div class="num" style="font-size:34px;line-height:1.1">${link && mod ? g.n : '–'}</div></div><span class="pill st ${cls}">${txt}</span></div>
  <div style="display:grid;grid-template-columns:1fr 1fr;gap:8px 16px;font-variant-numeric:tabular-nums">
  <div><div class="lab">Latitud</div><div class="num" style="font-size:16px">${pos ? la.toFixed(7) + '°' : '–'}</div></div>
  <div><div class="lab">Longitud</div><div class="num" style="font-size:16px">${pos ? lo.toFixed(7) + '°' : '–'}</div></div>
  <div><div class="lab">Altura sobre el mar</div><div class="num" style="font-size:16px">${pos ? fmt(g.h / 1000, 1) + ' m' : '–'}</div></div>
  <div><div class="lab">Velocidad</div><div class="num" style="font-size:16px">${pos ? fmt(g.v / 1000, 1) + ' m/s' : '–'}</div></div></div>
  <p class="mute" style="margin:10px 0 0;font-size:13px">${hint}</p>
  ${pos ? `<div style="display:flex;gap:10px;flex-wrap:wrap;margin-top:10px"><button class="btn" type="button" data-gcopy="${la.toFixed(7)},${lo.toFixed(7)}">Copiar coordenadas</button><a class="btn" style="text-decoration:none;color:inherit;display:grid;place-items:center" target="_blank" rel="noopener" href="https://www.google.com/maps?q=${la.toFixed(7)},${lo.toFixed(7)}">Abrir en Google Maps</a></div>` : ''}`;
}
document.addEventListener('click', e => { const b = e.target.closest('[data-gcopy]'); if (b) navigator.clipboard.writeText(b.dataset.gcopy).then(() => toast('Coordenadas copiadas'), () => toast(b.dataset.gcopy)) });
function renderImuLive() {
  const m = golo.live; if (!m) return; const o = m.o;
  $('#miniRpy').innerHTML = [['Roll', o.roll], ['Pitch', o.pitch], ['Yaw', o.yaw]].map(a => `<div><div class="lab" style="font-size:11px">${a[0]}</div><div class="num" style="font-size:15px">${fmt(a[1], 0)}<span class=deg>°</span></div></div>`).join('');
  const v = [['ax', m.a[0]], ['ay', m.a[1]], ['az', m.a[2]], ['gx', m.g[0]], ['gy', m.g[1]], ['gz', m.g[2]]];
  $('#imuLive').innerHTML = v.map(a => `<div style="display:grid;grid-template-columns:28px 1fr 74px;gap:10px;align-items:center;margin:6px 0;font-variant-numeric:tabular-nums"><span class="lab">${a[0]}</span><div style="height:6px;border-radius:6px;background:var(--card2);position:relative"><i style="position:absolute;left:50%;top:0;bottom:0;width:${Math.min(50, Math.abs(a[1]) / (a[0][0] === 'a' ? 10 : 1) * 50)}%;background:var(--acc);border-radius:6px;${a[1] < 0 ? 'transform:translateX(-100%)' : ''}"></i></div><span style="text-align:right">${fmt(a[1], 2)}</span></div>`).join('') + `<div class="lab" style="margin-top:8px">Presión ${fmt(m.p, 0)} Pa · campo magnético ${fmt(Math.hypot(...(m.m || [0, 0, 0])), 1)} µT</div>`;
  if (!contBusy && !fireCh) updateContLive();
}
let pyroAsk = 0, contRead = null, contBusy = false, fireCh = 0, fireInfo = null;
function contState(v) { const thr = golo.cfg ? golo.cfg.CONT_THRESHOLD_V : .3; return !fin(v) ? ['Sin leer', ''] : v > thr ? ['Continuidad', 'ok'] : ['Abierto', 'err'] }
function renderPyro() {
  const on = !!golo.info, b = batNow(), exp = b ? (b.v - .4) * CONT_DIV : NaN;
  const en = golo.cfg ? golo.cfg.PYRO_EN_LEAD_MS : 500, pu = golo.cfg ? golo.cfg.PYRO_PULSE_MS : 500;
  const C = contRead || [NaN, NaN];
  $('#pyroTest').innerHTML = `<div style="display:flex;justify-content:space-between;align-items:center;gap:10px;flex-wrap:wrap;margin-bottom:4px"><h3 style="font-size:16px">Canales pirotécnicos</h3><button class="btn" type="button" id="contBtn" ${contBusy || !on ? 'disabled' : ''}>${contBusy ? 'Leyendo…' : 'Leer continuidad'}</button></div><p class="mute" style="margin:0 0 4px;font-size:13px">La continuidad solo existe con PYRO_EN en alto; la Golo lo enciende 30 ms cada 250 ms para leerla.</p>` + [1, 2].map(n => {
    const v = C[n - 1], st = contState(v);
    return `<div class="row"><div style="flex:1 1 120px"><strong>Pyro ${n}</strong><div class="lab">${n === 1 ? 'Drogue, V_PYRO1 en PC0' : 'Principal, V_PYRO2 en PC1'}</div></div><div class="num" style="font-size:15px;flex:1 1 120px" data-cv="${n}">${fin(v) ? fmt(v, 2) + ' V' : '–'}<div class="lab" style="font-family:inherit">${fin(exp) ? 'con cerillo ~' + fmt(exp, 2) + ' V' : ''}</div></div><span class="pill st ${st[1]}" data-cs="${n}">${st[0]}</span>${pyroAsk === n || fireCh === n ? '' : `<button class="btn" type="button" data-pa="${n}" ${fireCh || !on ? 'disabled' : ''}>Disparo de prueba</button>`}
    ${pyroAsk === n ? `<div style="flex-basis:100%;border:1px solid var(--danger);border-radius:12px;padding:12px;display:flex;flex-direction:column;gap:10px"><strong>Retira la carga pirotécnica antes de seguir.</strong><span class="mute">PYRO_EN sube ${fmt(en)} ms y luego el cerillo ${fmt(pu)} ms, con la batería conectada. La Golo pide un código que vence en 10 s.</span><div style="display:flex;gap:10px;flex-wrap:wrap"><button class="btn pri" type="button" data-pf="${n}">Disparar Pyro ${n}</button><button class="btn" type="button" data-pc>Cancelar</button></div></div>` : ''}
    ${fireCh === n ? `<div style="flex-basis:100%">${seqHTML(en, pu, 'seqRun')}<div class="lab" id="seqTxt">Pidiendo código de confirmación…</div></div>` : ''}</div>`;
  }).join('');
}
function updateContLive() {
  const m = golo.live; if (!m || !fin(m.c1)) return;
  [m.c1, m.c2].forEach((v, k) => { const n = k + 1, a = $(`[data-cv="${n}"]`), p = $(`[data-cs="${n}"]`); if (!a || !p) return; a.firstChild.textContent = fmt(v, 2) + ' V'; const st = contState(v); p.textContent = st[0]; p.className = 'pill st ' + st[1] });
}
async function runFire(n) {
  fireCh = n; pyroAsk = 0; renderPyro();
  try {
    const c = await gcmd({c: 'confirm'}); if (!c.ok) throw new Error('La Golo no dio código');
    const m = await gcmd({c: 'pyro_fire', ch: n, code: String(c.code)}, 3000);
    if (!m.ok) throw new Error(m.msg || 'disparo rechazado');
    fireInfo = {t0: performance.now(), en: m.enMs, pu: m.pulseMs, n}; animFire();
  } catch (e) { fireCh = 0; renderPyro(); toast('Pyro ' + n + ': ' + e.message, 5000) }
}
function animFire() {
  const f = fireInfo; if (!f) return; const tot = Math.max(f.en + f.pu, 1000), bars = $$('#seqRun .tr b'); bars.forEach(x => x.style.display = 'block');
  (function step() { if (fireInfo !== f) return; const t = performance.now() - f.t0, x = Math.min(t, f.en + f.pu) / tot * 100; bars.forEach(b => b.style.left = x + '%'); const tx = $('#seqTxt'); if (tx && !f.done) tx.textContent = t < f.en ? 'PYRO_EN alto, esperando ' + fmt(Math.max(0, f.en - t)) + ' ms' : t < f.en + f.pu ? 'Cerillo ' + f.n + ' en alto' : 'Esperando confirmación de la Golo…'; if (t < f.en + f.pu + 2500 && !f.done) requestAnimationFrame(step); else if (!f.done) { fireCh = 0; fireInfo = null; renderPyro(); toast('La Golo no confirmó el fin del disparo', 4000) } })();
}
function onFireEv(m) {
  if (!fireInfo) return;
  if (m.ev === 'fire_on') { fireInfo.t0 = performance.now() - fireInfo.en; const tx = $('#seqTxt'); if (tx) tx.textContent = 'Cerillo ' + fireInfo.n + ' en alto' }
  if (m.ev === 'fire_off') { const f = fireInfo; f.done = true; const tx = $('#seqTxt'); if (tx) tx.textContent = 'Listo: cerillo y PYRO_EN en bajo'; setTimeout(() => { if (fireInfo === f) { fireCh = 0; fireInfo = null; renderPyro(); toast('Pyro ' + f.n + ': PYRO_EN ' + fmt(f.en) + ' ms y cerillo ' + fmt(f.pu) + ' ms') } }, 700) }
}
$('#pyroTest').addEventListener('click', async e => {
  const a = e.target.closest('[data-pa]'), f = e.target.closest('[data-pf]');
  if (e.target.closest('#contBtn')) { contBusy = true; renderPyro(); try { const m = await gcmd({c: 'cont'}, 3000); contRead = m.ch.map(c => c.v) } catch (er) { toast(er.message) } contBusy = false; renderPyro(); return }
  if (f) return runFire(+f.dataset.pf);
  if (a) pyroAsk = +a.dataset.pa; if (e.target.closest('[data-pc]')) pyroAsk = 0; renderPyro();
});

/* ── Vuelos guardados ── */
let recs = null;
function renderGoloRec() {
  const el = $('#golorec'); if (!el) return;
  if (!golo.info) { el.innerHTML = `<div style="display:flex;justify-content:space-between;gap:10px;flex-wrap:wrap;align-items:center"><div><strong>Flash de la Golo</strong><div class="mute">Conecta la Golo por USB para leer los registros de apogeo y aterrizaje.</div></div><button class="btn" type="button" data-usbon>Conectar Golo</button></div>`; return }
  el.innerHTML = `<div style="display:flex;justify-content:space-between;gap:10px;flex-wrap:wrap;align-items:center;margin-bottom:8px"><div><strong>Flash de la Golo</strong><div class="mute">Máximos que guarda al entrar a DROGUE y al aterrizar (como LAZARUS). Siguiente vuelo: ${fmt(golo.info.nextFlight)}.</div></div><div style="display:flex;gap:10px;flex-wrap:wrap"><button class="btn" type="button" id="recRead">Leer registros</button><button class="btn" type="button" id="recErase">Borrar registros</button></div></div>` +
    (recs === null ? '' : !recs.length ? '<div class="empty">No hay registros en la flash.</div>' : `<div style="overflow-x:auto"><table><thead><tr><th>Vuelo</th><th>Momento</th><th>Altura máx.</th><th>Velocidad máx.</th><th>Aceleración máx.</th><th>t</th></tr></thead><tbody>${recs.map(r => `<tr><td>${r.vuelo}</td><td>${r.fase === 1 ? 'Apogeo' : r.fase === 2 ? 'Aterrizaje' : r.fase}</td><td class="num" style="font-size:14px">${fmt(r.alt, 1)} m</td><td class="num" style="font-size:14px">${fmt(r.vel, 1)} m/s</td><td class="num" style="font-size:14px">${fmt(r.acc / 9.81, 1)} g</td><td>${fmt(r.t / 1000, 1)} s</td></tr>`).join('')}</tbody></table></div>`);
}
document.addEventListener('click', async e => {
  if (e.target.id === 'recRead') { try { const m = await gcmd({c: 'rec_list'}, 4000); recs = m.rec || []; renderGoloRec() } catch (er) { toast(er.message) } }
  if (e.target.id === 'recErase') { if (!confirmInline(e.target, '¿Borrar todos los registros? Pulsa otra vez')) return; try { const c = await gcmd({c: 'confirm'}); const m = await gcmd({c: 'rec_erase', code: String(c.code)}, 8000); toast(m.ok ? 'Registros borrados' : 'No se borraron: ' + (m.msg || '')); recs = []; renderGoloRec() } catch (er) { toast(er.message) } }
});
function confirmInline(btn, msg) { if (btn.dataset.armed) { delete btn.dataset.armed; return true } btn.dataset.armed = 1; const old = btn.textContent; btn.textContent = msg; setTimeout(() => { if (btn.dataset.armed) { delete btn.dataset.armed; btn.textContent = old } }, 4000); return false }
async function renderFlights() {
  renderGoloRec();
  let list = []; try { list = await db.all() } catch {}
  list.sort((a, b) => b.date - a.date);
  const cur = S.hist.length > 1 && !rec ? `<div class="row"><div style="flex:1 1 200px"><div style="font-weight:650">Sesión actual sin grabar</div><div class="lab">${fmt(S.hist.length)} paquetes${S.src === 'demo' ? ', demostración' : ''}</div></div><button class="btn pri" type="button" id="saveSession">Guardar sesión</button></div>` : '';
  $('#flights').innerHTML = `<div style="display:flex;justify-content:space-between;margin-bottom:6px"><strong>En esta computadora</strong><span class="mute">${list.length} vuelo${list.length === 1 ? '' : 's'}</span></div>` + cur + (list.length ? list.map(f => `<div class="row"><div style="flex:1 1 220px"><div style="font-weight:650">${esc(f.name)}${f.demo ? '<span class="demo-tag">demostración</span>' : ''}</div><div class="lab">${new Date(f.date).toLocaleString('es-MX', {dateStyle: 'medium', timeStyle: 'short'})}</div></div><div style="flex:1 1 110px" class="num">${fmt(f.apo, 0)} m</div><div style="flex:1 1 90px" class="mute">${fmt(f.rows)} filas</div><button class="btn" type="button" data-fdl="${f.id}">Descargar CSV</button><button class="btn" type="button" data-fview="${f.id}">Ver en gráficas</button><button class="btn" type="button" data-fdel="${f.id}">Borrar</button></div>`).join('') : '<div class="empty"><strong>Todavía no hay vuelos grabados</strong>Se graban solos al detectar el despegue, o con el botón Grabar en Vuelo en vivo.</div>');
}
$('#flights').addEventListener('click', async e => {
  const id = b => +b.dataset[Object.keys(b.dataset)[0]];
  let b;
  if ((b = e.target.closest('[data-fdl]'))) { const f = await db.get(id(b)); if (f) download(f.name, f.csv) }
  if ((b = e.target.closest('[data-fview]'))) { const f = await db.get(id(b)); if (f) try { loadFlight(parseCsv(f.csv), f.name) } catch (er) { toast(er.message) } }
  if ((b = e.target.closest('[data-fdel]'))) { if (!confirmInline(b, '¿Seguro? Pulsa otra vez')) return; await db.del(id(b)); renderFlights() }
  if (e.target.id === 'saveSession') { const lines = [DEF_COLS.join(',')]; const rows = S.hist.map(h => [h.tms, h.st, NAMES[h.st][1], ...h.q.map(x => x.toFixed(5)), h.ax, h.gx, h.alt, h.vel, Math.round(h.lat * 1e7), Math.round(h.lon * 1e7), Math.round(h.altg * 1000), Math.round(h.spd * 1000), h.sats, h.rssi, h.snr, Math.round(h.gslat * 1e7), Math.round(h.gslon * 1e7), h.gssats, h.vbat, Math.round(h.ibat * 1000), h.pct, h.c1, h.c2, h.pyro, h.flags].map(v => fin(+v) || typeof v === 'string' ? v : '').join(',')); await db.put({name: fileName(), date: Date.now(), csv: lines.concat(rows).join('\n') + '\n', rows: rows.length, apo: S.apo, demo: S.src === 'demo'}); toast('Sesión guardada'); renderFlights() }
});

/* ═══════════════════ Demostración sin hardware ═══════════════════
   Genera exactamente las líneas que imprimiría GS_GOLO2 y contesta el
   mismo JSON que usbcmd.cpp. Sirve para revisar la interfaz. */
const demo = {st: null, t: 0};
function sim(t) {
  const tA = 18, tM = 48.6, tT = 81.9; let alt = 0, vel = 0, st = t < 2 ? 0 : 1, ax = 1, tilt = 2, roll = 0;
  if (t < 3) {} else if (t < 5.2) { const s = t - 3; alt = 35 * s * s; vel = 70 * s; st = 2; ax = 8.1; tilt = 2 + s; roll = s * s * 40 }
  else if (t < tA) { const s = t - 5.2; alt = 169 + 154 * s - 6 * s * s; vel = 154 - 12 * s; st = 3; ax = -1.2; tilt = 5 + s * .9; roll = 194 + s * 55 }
  else if (t < tM) { const s = t - tA; alt = 1157 - 28 * s; vel = -28; st = s < 3 ? 4 : 4; ax = .3; tilt = 120 + 40 * Math.sin(s * 1.7); roll = 900 + s * 30; if (alt < 450) st = 5 }
  else if (t < tT) { const s = t - tM; alt = Math.max(0, 300 - 9 * s); vel = -9; st = 5; ax = .9; tilt = 168 + 10 * Math.sin(s * 2.3); roll = 1800 + s * 12 }
  else { st = 6; tilt = 92; roll = 2200 }
  const gx = st >= 4 && st < 6 ? 2.2 * Math.sin(t * .8) + .3 * Math.sin(t * 2.1) : (st === 2 ? .6 : .02); const drift = t < tA ? t * 1.5 : 27 + (t - tA) * 4;
  return {alt, vel, st, ax, tilt, roll, gx, drift, yaw: (drift * 3) % 360};
}
function demoLine(t) {
  const s = sim(t), q = qFromAngles(s.tilt, ((s.roll % 360) + 540) % 360 - 180, s.yaw), dE = s.drift * .8 + 30, dN = s.drift * .6 + 20;
  const la0 = 28.632410, lo0 = -106.069870, lat = la0 + dN / 111320, lon = lo0 + dE / 97800, gl = la0 - 120 / 111320, go_ = lo0 + 350 / 97800;
  const dist = Math.hypot(dE - 350, dN + 120, s.alt), rssi = -52 - 20 * Math.log10(Math.max(dist, 50) / 50) + (Math.random() - .5) * 3, snr = Math.max(-6, 11 - dist / 160);
  const vb = 3.93 * 3 - t * .002 - (s.st === 2 ? .3 : 0), fired1 = t >= 18, fired2 = t >= 18 + (1157 - 450) / 28, firing1 = t >= 18.5 && t < 19, firing2 = fired2 && t < 18 + (1157 - 450) / 28 + 1;
  const cont = (fired1 ? 0 : 1), cont2 = (fired2 ? 0 : 1), pyro = (s.st >= 1 && s.st < 6 ? 0x20 : 0) | (firing1 ? 0x02 : 0) | (firing2 ? 0x04 : 0) | (fired1 ? 0x08 : 0) | (fired2 ? 0x10 : 0);
  return [Math.round(412300 + t * 1000), s.st, NAMES[s.st][1], ...q.map(x => x.toFixed(5)), (s.ax + (Math.random() - .5) * .05).toFixed(3), s.gx.toFixed(3), s.alt.toFixed(2), s.vel.toFixed(3), Math.round(lat * 1e7), Math.round(lon * 1e7), Math.round((s.alt + 1542) * 1000), Math.round(Math.abs(s.vel) * 1000), 14, rssi.toFixed(1), snr.toFixed(1), Math.round(gl * 1e7), Math.round(go_ * 1e7), 11, vb.toFixed(2), Math.round(210 + (firing1 || firing2 ? 3800 : 0)), 72, cont, cont2, pyro, 0x04 | (0x0F << 3)].join(',');
}
function startDemo() {
  stationDisconnect().then(() => {
    S.src = 'demo'; cols = DEF_COLS.slice(); resetSession(); demo.t = 0; renderCon();
    onStationLine(DEF_COLS.join(',')); onStationLine('Listo.');
    demo.st = setInterval(() => { demo.t += .05; if (demo.t > 95) { demo.t = 0 } onStationLine(demoLine(demo.t)) }, 50);
    toast('Demostración: datos simulados con el formato de GS_GOLO2'); go('vuelo');
  });
}
/* Golo simulada */
function demoGps(t) { const fx = t > 12, n = Math.min(Math.floor(t / 1.5), 16); return {la: fx ? Math.round(286326143 + 20 * Math.sin(t / 7)) : 0, lo: fx ? Math.round(-1060695258 + 20 * Math.cos(t / 9)) : 0, h: fx ? 1542088 + Math.round(800 * Math.sin(t / 5)) : 0, v: fx ? 120 : 0, n, st: 0x0B | (fx ? 4 : 0), age: 40 + Math.round(Math.random() * 60)} }
function startGoloDemo() {
  const cfg = {LIFTOFF_THRESH: 12, MAIN_ALTITUDE_M: 3, VEL_TOUCHDOWN: 1, MIN_THRUST_APOGEE: 200, ALLOWED_ACC_ERR: .6, ALLOWED_GYRO_ERR: 10, THRESH_CALIB: 1000, THRESH_LIFTOFF: 10, THRESH_COASTING: 10, THRESH_APOGEE: 30, THRESH_MAIN: 30, THRESH_TOUCHDOWN: 100, MOTION_ALERT_MIN: 50, NOISE_IMU: .004, NOISE_BARO: 900, NOISE_BARO_INIT: 9, NOISE_OFFSET: .000001, AX_OFF: -.09909, AY_OFF: .15323, AZ_OFF: 0, GX_OFF: .00087, GY_OFF: .00666, GZ_OFF: .00529, twoKp: 1, twoKi: .02, PYRO_EN_LEAD_MS: 500, PYRO_PULSE_MS: 500, PYRO_CONT_ENABLE: 1, CONT_THRESHOLD_V: .3, BAT_CELLS: 3, SHUNT_OHM: .01, BAT_ALERT_CELL: 3.5, LORA_MHZ: 916, LORA_BW: 250, LORA_SF: 7, LORA_CR: 5, LORA_POWER: 22, LORA_TX_MS: 25};
  const saved = Object.assign({}, cfg), defs = Object.assign({}, cfg); let mission = $('#misName').value || 'GOLO 2', hz = 0, timer = null, code = 0, recsD = [{vuelo: 3, fase: 1, t: 61234, alt: 812.4, vel: 151.2, acc: 79.4}, {vuelo: 3, fase: 2, t: 142880, alt: 812.4, vel: 151.2, acc: 79.4}];
  const out = o => setTimeout(() => goloLine(JSON.stringify(o)), 30 + Math.random() * 60);
  const fake = {port: {}, write: async s => { s.trim().split('\n').forEach(l => handle(JSON.parse(l))) }, close: async () => { clearInterval(timer); goloClosed() }};
  function handle(m) {
    const c = m.c;
    if (c === 'hello') out({ok: 1, c, board: 'golo2', fw: '2.0.0', mode: 'usb', bench: 1, cfgFromFlash: true, mission, jedec: 0xEF4018, recPage: 2, nextFlight: 4});
    else if (c === 'cfg_get') out({ok: 1, c, mission, seq: 7, cfg: Object.assign({}, saved)});
    else if (c === 'cfg_set') { if (m.k === 'MISSION') { mission = m.v; out({ok: 1, c}) } else if (!(m.k in cfg)) out({ok: 0, c, k: m.k, msg: 'fuera de rango o campo desconocido'}); else { cfg[m.k] = m.v; out({ok: 1, c}) } }
    else if (c === 'cfg_save') { Object.assign(saved, cfg); out({ok: 1, c, seq: 8}) }
    else if (c === 'cfg_defaults') { Object.assign(cfg, defs); Object.assign(saved, defs); out({ok: 1, c, msg: 'falta cfg_save para guardarlos'}) }
    else if (c === 'test') { const R = {imu: [1, 'ax 0.03 ay -9.80 az 0.05 m/s2, |g| 9.80'], mag: [1, '41.8 uT'], baro: [1, '84512 Pa, 24.6 C'], gps: [1, '14 satelites, fix 1'], radio: [1, 'SX1262 codigo 0, ruido -112 dBm'], flash: [1, 'JEDEC EF4018, lectura y escritura correctas'], ina: [1, '11.84 V, 0.21 A, 3S al 72 %'], sd: [0, 'sin microSD']}[m.s] || [0, 'sensor desconocido']; setTimeout(() => out({ok: R[0], c, s: m.s, msg: R[1]}), 400 + Math.random() * 600) }
    else if (c === 'stream') { hz = m.hz; clearInterval(timer); if (hz) timer = setInterval(() => { const t = performance.now() / 1000, roll = 28 * Math.sin(t * .9), tilt = 14 + 12 * Math.sin(t * .55), yaw = 35 * Math.sin(t * .25), q = qFromAngles(Math.abs(tilt), roll, yaw); goloLine(JSON.stringify({t: Math.round(t * 1000), q, a: [0.3 * Math.sin(t), -9.78 + .05 * Math.random(), 0.2 * Math.cos(t)], g: [.3 * Math.cos(t * .9), .02, .1 * Math.sin(t * .55)], m: [21, -8, 36], p: 84512 + Math.random() * 3, vb: 11.84 - Math.random() * .02, ib: .21, pct: 72, c1: .96 + Math.random() * .01, c2: .02, cont: 0x09, gps: demoGps(t)})) }, 1000 / hz); out({ok: 1, c}) }
    else if (c === 'cal') { let p = 0; const k = setInterval(() => { p += 20; if (p < 100) goloLine(JSON.stringify({c: 'cal', s: 'imu', progress: p})); else { clearInterval(k); saved.AX_OFF = cfg.AX_OFF = -.0871; saved.AY_OFF = cfg.AY_OFF = .1412; saved.GX_OFF = cfg.GX_OFF = .0011; out({ok: 1, c, s: 'imu', off: [-.0871, .1412, 0, .0011, .0066, .0053]}) } }, 900) }
    else if (c === 'cont') setTimeout(() => out({ok: 1, c, vbat: 11.84, expected: (11.84 - .4) * CONT_DIV, ch: [{v: .97, ok: true}, {v: .02, ok: false}]}), 300);
    else if (c === 'confirm') { code = 1000 + Math.floor(Math.random() * 9000); out({ok: 1, c, code, validMs: 10000}) }
    else if (c === 'pyro_fire') { if (+m.code !== code) return out({ok: 0, c, msg: 'codigo de confirmacion invalido o vencido'}); code = 0; out({ok: 1, c, ch: m.ch, ev: 'en_on', enMs: cfg.PYRO_EN_LEAD_MS, pulseMs: cfg.PYRO_PULSE_MS}); setTimeout(() => goloLine(JSON.stringify({c, ch: m.ch, ev: 'fire_on'})), cfg.PYRO_EN_LEAD_MS); setTimeout(() => goloLine(JSON.stringify({c, ch: m.ch, ev: 'fire_off'})), cfg.PYRO_EN_LEAD_MS + cfg.PYRO_PULSE_MS) }
    else if (c === 'rec_list') out({ok: 1, c, rec: recsD});
    else if (c === 'rec_erase') { if (+m.code !== code) return out({ok: 0, c, msg: 'codigo invalido'}); recsD = []; out({ok: 1, c}) }
    else if (c === 'out') setTimeout(() => out({ok: 1, c}), 250);
    else out({ok: 0, c, msg: 'comando desconocido'});
  }
  (async () => { if (golo.port) await goloDisconnect(); golo.port = fake; golo.demo = true; ['REC vuelo 3 fase 1 t=61234 alt=812.40 vel=151.20 acc=79.40', 'FLASH ok, pagina 2, vuelo 4'].forEach(usbLog); await goloHandshake() })();
}

/* ── Reconexión automática a puertos ya autorizados ── */
async function autoPorts() {
  if (!hasSerial()) return;
  try {
    const ports = await navigator.serial.getPorts(); const gk = store.get('gsPort', ''), uk = store.get('goloPort', '');
    const gsP = ports.filter(p => portKey(p) === gk), uP = ports.filter(p => portKey(p) === uk);
    if (gk && gk !== uk && gsP.length === 1) stationConnect(gsP[0]);
    if (uk && uk !== gk && uP.length === 1) goloConnect(uP[0]);
  } catch {}
  navigator.serial.addEventListener('connect', e => { const k = portKey(e.target); if (!golo.port && k && k === store.get('goloPort', '') && k !== store.get('gsPort', '')) setTimeout(() => goloConnect(e.target), 800); if (S.src === 'none' && k && k === store.get('gsPort', '') && k !== store.get('goloPort', '')) setTimeout(() => stationConnect(e.target), 800) });
}

/* ── Arranque ── */
renderCon(); renderUsb(); renderCfg(); renderBat(); initThree(); initMini(); go('inicio'); drawBig(); autoPorts();
window.GOLO = {S, golo, go, onStationLine, goloLine, ori, qFromAngles};   // para depurar desde la consola
})();
