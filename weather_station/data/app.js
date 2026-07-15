/* ═══════════════════════════════════════════════════════
   WeatherOS — app.js
   REST API  → ESP32 (http://IP/api/summary)
   MQTT Web  → HiveMQ Cloud (wss://:8884/mqtt)
   ═══════════════════════════════════════════════════════ */

// ─── DOM refs ───
const $ = id => document.getElementById(id);
const $$ = sel => document.querySelectorAll(sel);

// ─── State global ───
let lastPayload    = null;
let mqttClient     = null;
let mqttConnected  = false;
let _pollInterval  = null;
let _booted        = false;
let _pahoLoadAttempted = false;

// ═══════════════════════════════════════════════════════
//  CONFIGURATION
// ═══════════════════════════════════════════════════════

const CONFIG = {
    apiInterval:   10000,
    assetsVersion: '2026-04-27-1',
    esp32IP:       '192.168.53.248',

    mqtt: {
        host:     '4cfffe2519a84320920d730a0ef8b222.s1.eu.hivemq.cloud',
        port:     8884,
        username: 'weather_Station_Web',
        password: 'malasoTeam12',
        clientId: 'web_' + Math.random().toString(16).slice(2, 10),
        topics: [
            'weather/station01/data',
            'weather/station01/advanced',
            'weather/station01/forecast',
            'weather/station01/alert',
            'weather/station01/status',
        ],
    },
};

// ─── Base URL API ────────────────────────────────────────
// Si la page est servie par l'ESP32 lui-même → chemins relatifs
// Si la page est sur Netlify / autre hôte   → URL absolue vers ESP32
const API_BASE = (
    window.location.hostname === 'localhost'      ||
    window.location.hostname === '127.0.0.1'     ||
    window.location.hostname === CONFIG.esp32IP
) ? '' : `http://${CONFIG.esp32IP}`;

// ═══════════════════════════════════════════════════════
//  WEATHER ANIMATIONS
// ═══════════════════════════════════════════════════════

const weatherAnimations = {
    sunny:         { emoji: '☀️',  cls: 'anim-sunny' },
    partly_cloudy: { emoji: '⛅',  cls: 'anim-cloud' },
    cloudy:        { emoji: '🌤️', cls: 'anim-cloud' },
    overcast:      { emoji: '☁️',  cls: 'anim-cloud' },
    rainy:         { emoji: '🌧️', cls: 'anim-rain'  },
    stormy:        { emoji: '⛈️', cls: 'anim-storm' },
    frost:         { emoji: '❄️',  cls: 'anim-frost' },
    unknown:       { emoji: '🌡️', cls: ''           },
};

// ═══════════════════════════════════════════════════════
//  MEGA CHART ENGINE  ← DÉCLARÉ EN PREMIER (avant boot)
// ═══════════════════════════════════════════════════════

const MegaChart = (() => {
    const SERIES = {
        temperature: { label: 'Temp.',  unit: '°C',   color: '#ffb84d', key: 'temperature' },
        humidity:    { label: 'Humid.', unit: '%',    color: '#4dd9ff', key: 'humidity'    },
        pressure:    { label: 'Press.', unit: ' hPa', color: '#5ef7a0', key: 'pressure'    },
        lux:         { label: 'Lux',    unit: ' lx',  color: '#9fa8ff', key: 'light_lux'   },
    };

    let _history  = [];
    let _active   = new Set(['temperature', 'humidity', 'pressure']);
    let _range    = 'all';
    let _hovered  = -1;
    let _initDone = false;

    const cv    = () => $('megachart-canvas');
    const cwrap = () => document.querySelector('.megachart-canvas-wrap');
    const tip   = () => $('chart-tooltip');
    const cross = () => $('crosshair-line');

    function feed(history) {
        _history = history || [];
        _draw();
        _updateStatBar();
        _updateXAxis();
        _updateYAxis();
    }

    function redraw() {
        _draw();
        _updateXAxis();
        _updateYAxis();
    }

    function _sliced() {
        if (_range === 'all' || _history.length <= _range)
            return _history;
        return _history.slice(-_range);
    }

    // ── Accepte timestamp_unix OU ts (compatibilité ESP32) ──
    function _getTS(pt) {
        return pt.timestamp_unix ?? pt.ts ?? null;
    }

    function _fmtTime(ts) {
        if (!ts) return '--';
        const d  = new Date(ts * 1000);
        const hh = String(d.getHours()).padStart(2, '0');
        const mm = String(d.getMinutes()).padStart(2, '0');
        return `${hh}:${mm}`;
    }

    function _draw() {
        const canvas = cv();
        if (!canvas) return;
        const dpr = window.devicePixelRatio || 1;
        const W   = canvas.clientWidth ||
                    canvas.parentElement?.clientWidth || 600;
        const H   = Number(canvas.getAttribute('height')) || 260;
        canvas.width  = W * dpr;
        canvas.height = H * dpr;
        const ctx = canvas.getContext('2d');
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        ctx.clearRect(0, 0, W, H);

        const data = _sliced();
        if (!data.length) {
            ctx.fillStyle = 'rgba(255,255,255,0.06)';
            ctx.font      = '13px Outfit, sans-serif';
            ctx.textAlign = 'center';
            ctx.fillText('En attente des données…', W / 2, H / 2);
            return;
        }

        const PAD = { top: 10, right: 16, bottom: 4, left: 4 };
        const cW  = W - PAD.left - PAD.right;
        const cH  = H - PAD.top  - PAD.bottom;

        // Grille horizontale
        ctx.strokeStyle = 'rgba(255,255,255,0.05)';
        ctx.lineWidth   = 1;
        for (let i = 0; i <= 4; i++) {
            const y = PAD.top + (cH / 4) * i;
            ctx.beginPath();
            ctx.moveTo(PAD.left, y);
            ctx.lineTo(W - PAD.right, y);
            ctx.stroke();
        }

        // Grille verticale
        const gStep = Math.max(1, Math.floor(data.length / 10));
        ctx.strokeStyle = 'rgba(255,255,255,0.03)';
        data.forEach((_, i) => {
            if (i % gStep !== 0) return;
            const x = PAD.left + (i / Math.max(data.length - 1, 1)) * cW;
            ctx.beginPath();
            ctx.moveTo(x, PAD.top);
            ctx.lineTo(x, H - PAD.bottom);
            ctx.stroke();
        });

        // Séries
        [..._active].forEach(sKey => {
            const s = SERIES[sKey];
            if (!s) return;
            const vals = data.map(p => p[s.key] ?? null);
            const fin  = vals.filter(v => v !== null);
            if (!fin.length) return;

            const min   = Math.min(...fin);
            const max   = Math.max(...fin);
            const range = Math.max(max - min, 0.001);
            const toX   = i => PAD.left + (i / Math.max(data.length - 1, 1)) * cW;
            const toY   = v => PAD.top + cH - ((v - min) / range) * cH;

            // Area
            const grad = ctx.createLinearGradient(0, PAD.top, 0, H);
            grad.addColorStop(0, s.color + '28');
            grad.addColorStop(1, s.color + '00');
            ctx.beginPath();
            let started = false;
            vals.forEach((v, i) => {
                if (v === null) return;
                if (!started) { ctx.moveTo(toX(i), toY(v)); started = true; }
                else ctx.lineTo(toX(i), toY(v));
            });
            ctx.lineTo(toX(data.length - 1), H - PAD.bottom);
            ctx.lineTo(toX(0), H - PAD.bottom);
            ctx.closePath();
            ctx.fillStyle = grad;
            ctx.fill();

            // Ligne
            ctx.strokeStyle = s.color;
            ctx.lineWidth   = 2.2;
            ctx.lineJoin    = 'round';
            ctx.lineCap     = 'round';
            ctx.beginPath();
            started = false;
            vals.forEach((v, i) => {
                if (v === null) { started = false; return; }
                if (!started) { ctx.moveTo(toX(i), toY(v)); started = true; }
                else ctx.lineTo(toX(i), toY(v));
            });
            ctx.stroke();

            // Point hover
            if (_hovered >= 0 && _hovered < data.length) {
                const v = vals[_hovered];
                if (v !== null) {
                    ctx.beginPath();
                    ctx.arc(toX(_hovered), toY(v), 5, 0, Math.PI * 2);
                    ctx.fillStyle   = s.color;
                    ctx.fill();
                    ctx.strokeStyle = 'rgba(5,13,24,0.9)';
                    ctx.lineWidth   = 2;
                    ctx.stroke();
                }
            }
        });
    }

    function _updateStatBar() {
        const data = _sliced();
        [
            { id: 'stat-temp',  key: 'temperature', unit: '°C'   },
            { id: 'stat-hum',   key: 'humidity',    unit: '%'    },
            { id: 'stat-press', key: 'pressure',    unit: ' hPa' },
            { id: 'stat-lux',   key: 'light_lux',   unit: ' lx'  },
        ].forEach(s => {
            const el = $(s.id);
            if (!el) return;
            const vals = data.map(p => p[s.key]).filter(Number.isFinite);
            if (!vals.length) return;
            const mn  = Math.min(...vals).toFixed(1);
            const mx  = Math.max(...vals).toFixed(1);
            const cur = vals[vals.length - 1].toFixed(1);
            const minEl = el.querySelector('.sc-min');
            const curEl = el.querySelector('.sc-cur');
            const maxEl = el.querySelector('.sc-max');
            if (minEl) minEl.textContent = `min ${mn}`;
            if (curEl) curEl.textContent = `${cur}${s.unit}`;
            if (maxEl) maxEl.textContent = `max ${mx}`;
        });
    }

    function _updateXAxis() {
        const el = $('megachart-xaxis');
        if (!el) return;
        const data = _sliced();
        if (!data.length) { el.innerHTML = ''; return; }
        const pts  = Math.min(6, data.length);
        const step = Math.max(1, Math.floor(data.length / pts));
        const labels = [];
        for (let i = 0; i < data.length; i += step)
            labels.push(_fmtTime(_getTS(data[i])));  // ← fix ts/timestamp_unix
        el.innerHTML = labels.map(l => `<span>${l}</span>`).join('');
    }

    function _updateYAxis() {
        const el = $('megachart-yaxis');
        if (!el) return;
        const data = _sliced();
        if (!data.length || !_active.size) { el.innerHTML = ''; return; }
        const sKey = [..._active][0];
        const s    = SERIES[sKey];
        const vals = data.map(p => p[s.key]).filter(Number.isFinite);
        if (!vals.length) return;
        const mn   = Math.min(...vals);
        const mx   = Math.max(...vals);
        const step = (mx - mn) / 4;
        const labels = [];
        for (let i = 4; i >= 0; i--)
            labels.push((mn + step * i).toFixed(1));
        el.innerHTML = labels.map(l => `<span>${l}</span>`).join('');
    }

    function _onMouseMove(e) {
        const canvas = cv();
        const wrap   = cwrap();
        if (!canvas || !wrap) return;
        const rect = wrap.getBoundingClientRect();
        const x    = e.clientX - rect.left;
        const W    = rect.width;
        const data = _sliced();
        if (!data.length) return;

        const PAD_L = 4, PAD_R = 16;
        const cW    = W - PAD_L - PAD_R;
        const idx   = Math.round(((x - PAD_L) / cW) * (data.length - 1));
        _hovered = Math.max(0, Math.min(data.length - 1, idx));
        _draw();

        const xPos = PAD_L + (_hovered / Math.max(data.length - 1, 1)) * cW;
        const cl = cross();
        if (cl) { cl.style.display = 'block'; cl.style.left = xPos + 'px'; }

        const tt = tip();
        if (!tt) return;
        const pt = data[_hovered];
        const ctTime = $('ct-time');
        if (ctTime) ctTime.textContent = _fmtTime(_getTS(pt)); // ← fix

        let html = '';
        [..._active].forEach(sKey => {
            const s = SERIES[sKey];
            const v = pt[s.key];
            if (!Number.isFinite(v)) return;
            html += `<div class="ct-row">
                <span class="ct-label" style="color:${s.color}">${s.label}</span>
                <span class="ct-val"   style="color:${s.color}">${v.toFixed(1)}${s.unit}</span>
            </div>`;
        });
        const ctVals = $('ct-values');
        if (ctVals) ctVals.innerHTML = html;

        const tipW = 140;
        let tipX   = xPos - tipW / 2;
        tipX = Math.max(4, Math.min(W - tipW - 4, tipX));
        tt.style.display = 'block';
        tt.style.left    = tipX + 'px';
    }

    function _onMouseLeave() {
        _hovered = -1;
        _draw();
        const cl = cross();
        if (cl) cl.style.display = 'none';
        const tt = tip();
        if (tt) tt.style.display = 'none';
    }

    function init() {
        if (_initDone) return;
        _initDone = true;

        $$('.series-btn').forEach(btn => {
            btn.addEventListener('click', () => {
                const s = btn.dataset.series;
                if (_active.has(s)) {
                    if (_active.size <= 1) return;
                    _active.delete(s);
                    btn.classList.remove('active');
                } else {
                    _active.add(s);
                    btn.classList.add('active');
                }
                _draw();
                _updateYAxis();
            });
        });

        $$('.range-btn').forEach(btn => {
            btn.addEventListener('click', () => {
                $$('.range-btn').forEach(b => b.classList.remove('active'));
                btn.classList.add('active');
                _range = btn.dataset.range === 'all'
                    ? 'all'
                    : Number(btn.dataset.range);
                _draw();
                _updateStatBar();
                _updateXAxis();
                _updateYAxis();
            });
        });

        const wrap = cwrap();
        if (wrap) {
            wrap.addEventListener('mousemove',  _onMouseMove);
            wrap.addEventListener('mouseleave', _onMouseLeave);
            wrap.addEventListener('touchmove', e => {
                e.preventDefault();
                _onMouseMove(e.touches[0]);
            }, { passive: false });
            wrap.addEventListener('touchend', _onMouseLeave);
        }
    }

    return { init, feed, redraw };
})();

// ═══════════════════════════════════════════════════════
//  BOOT — point d'entrée unique
// ═══════════════════════════════════════════════════════

function boot() {
    if (_booted) return;
    _booted = true;

    console.log('[WeatherOS] Boot...');

    initNavigation();
    initBrightnessSlider();
    initSettingsForm();
    MegaChart.init();   // ← fonctionne car MegaChart est déclaré au-dessus

    loadSummary();
    loadSettings();

    if (_pollInterval) clearInterval(_pollInterval);
    _pollInterval = setInterval(loadSummary, CONFIG.apiInterval);

    loadPahoScript();

    console.log('[WeatherOS] ✓ Démarré');
}

// Déclenchement boot
if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', boot);
} else {
    boot();
}

// ═══════════════════════════════════════════════════════
//  NAVIGATION
// ═══════════════════════════════════════════════════════

const pageNames = {
    dashboard:  'Dashboard',
    prevision:  'Prévision & Météo',
    historique: 'Historique',
    alertes:    'Alertes',
    parametres: 'Paramètres',
    diagnostic: 'Diagnostic ESP32',
};

function initNavigation() {
    const sidebar = document.querySelector('.sidebar');
    if (!sidebar) return;

    const overlay = document.createElement('div');
    overlay.className = 'sidebar-overlay';
    document.body.appendChild(overlay);

    const closeSidebar = () => {
        sidebar.classList.remove('open');
        overlay.classList.remove('visible');
    };

    $('sidebar-toggle')?.addEventListener('click', () => {
        sidebar.classList.toggle('collapsed');
    });

    $('topbar-menu-btn')?.addEventListener('click', () => {
        sidebar.classList.toggle('open');
        overlay.classList.toggle('visible');
    });

    overlay.addEventListener('click', closeSidebar);

    $$('.nav-item').forEach(item => {
        item.addEventListener('click', e => {
            e.preventDefault();
            const page = item.dataset.page;
            if (!page) return;

            $$('.nav-item').forEach(n => n.classList.remove('active'));
            item.classList.add('active');

            $$('.page').forEach(p => p.classList.remove('active'));
            $(`page-${page}`)?.classList.add('active');

            const breadcrumb = $('topbar-breadcrumb');
            if (breadcrumb) {
                breadcrumb.querySelector('span')?.remove();
                const span = document.createElement('span');
                span.textContent = pageNames[page] || page;
                breadcrumb.appendChild(span);
            }

            if (window.innerWidth < 900) closeSidebar();
        });
    });
}

// ═══════════════════════════════════════════════════════
//  CLOCK (locale)
// ═══════════════════════════════════════════════════════

function updateClock() {
    const now = new Date();
    const pad = n => String(n).padStart(2, '0');
    if ($('topbar-time'))
        $('topbar-time').textContent =
            `${pad(now.getHours())}:${pad(now.getMinutes())}:${pad(now.getSeconds())}`;
    if ($('topbar-date'))
        $('topbar-date').textContent =
            `${pad(now.getDate())}/${pad(now.getMonth() + 1)}/${now.getFullYear()}`;
}
setInterval(updateClock, 1000);
updateClock();

// ═══════════════════════════════════════════════════════
//  CHART DRAWING
// ═══════════════════════════════════════════════════════

const CHART_COLORS = {
    temp:     '#ffb84d',
    humidity: '#4dd9ff',
    pressure: '#5ef7a0',
    lux:      '#9fa8ff',
};

function drawLine(canvas, values, color) {
    if (!canvas || !values?.length) return;
    const dpr = window.devicePixelRatio || 1;
    const w   = canvas.clientWidth || 300;
    const h   = canvas.height || 60;
    canvas.width  = w * dpr;
    canvas.height = h * dpr;
    const ctx = canvas.getContext('2d');
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    // Grille
    ctx.strokeStyle = 'rgba(255,255,255,0.05)';
    ctx.lineWidth = 1;
    for (let i = 1; i < 4; i++) {
        const y = (h / 4) * i;
        ctx.beginPath();
        ctx.moveTo(0, y);
        ctx.lineTo(w, y);
        ctx.stroke();
    }

    const finite = values.filter(Number.isFinite);
    if (!finite.length) return;

    const min   = Math.min(...finite);
    const max   = Math.max(...finite);
    const range = Math.max(max - min, 0.01);
    const step  = values.length === 1 ? w : w / (values.length - 1);
    const pad   = 8;
    const toY   = v => h - ((v - min) / range) * (h - pad * 2) - pad;

    // Area
    const grad = ctx.createLinearGradient(0, 0, 0, h);
    grad.addColorStop(0, color + '33');
    grad.addColorStop(1, color + '00');
    ctx.beginPath();
    values.forEach((v, i) => {
        const x = step * i;
        i === 0 ? ctx.moveTo(x, toY(v)) : ctx.lineTo(x, toY(v));
    });
    ctx.lineTo(step * (values.length - 1), h);
    ctx.lineTo(0, h);
    ctx.closePath();
    ctx.fillStyle = grad;
    ctx.fill();

    // Ligne
    ctx.strokeStyle = color;
    ctx.lineWidth   = 2;
    ctx.lineJoin    = 'round';
    ctx.beginPath();
    values.forEach((v, i) => {
        const x = step * i;
        i === 0 ? ctx.moveTo(x, toY(v)) : ctx.lineTo(x, toY(v));
    });
    ctx.stroke();

    // Points
    ctx.fillStyle = color;
    values.forEach((v, i) => {
        ctx.beginPath();
        ctx.arc(step * i, toY(v), 2, 0, Math.PI * 2);
        ctx.fill();
    });

    // Label dernière valeur
    const last = values[values.length - 1];
    if (Number.isFinite(last)) {
        const lx = step * (values.length - 1);
        const ly = toY(last);
        ctx.fillStyle = color;
        ctx.font      = '10px Space Mono, monospace';
        ctx.textAlign = 'right';
        ctx.fillText(
            last.toFixed(1),
            Math.min(lx, w - 4),
            Math.max(ly - 4, 10)
        );
    }
}

function drawSparkline(el, values, color) {
    if (!el) return;
    let canvas = el.querySelector('canvas');
    if (!canvas) {
        canvas             = document.createElement('canvas');
        canvas.height      = 28;
        canvas.style.width = '100%';
        el.appendChild(canvas);
    }
    drawLine(canvas, values, color);
}

function updateTrend(id, values) {
    const el = $(id);
    if (!el) return;
    if (!values?.length || values.length < 2) {
        el.textContent = '--';
        return;
    }
    const delta = values[values.length - 1] - values[0];
    el.textContent = `${delta > 0 ? '+' : ''}${delta.toFixed(1)}`;
    el.style.color = delta > 0
        ? '#5ef7a0'
        : delta < 0 ? '#ff8fa3' : '#6e90b0';
}

// ═══════════════════════════════════════════════════════
//  RING PROGRESS
// ═══════════════════════════════════════════════════════

function setRing(id, value) {
    const el = $(id);
    if (!el) return;
    const circ   = 201;
    const offset = circ - (Math.max(0, Math.min(100, value)) / 100) * circ;
    el.style.strokeDashoffset = offset;
}

function updateComfort(advanced) {
    if (!advanced) return;
    if ($('val-comfort'))
        $('val-comfort').textContent = advanced.comfort_index    ?? '--';
    if ($('val-thermal'))
        $('val-thermal').textContent = advanced.comfort_thermal  ?? '--';
    if ($('val-hygro'))
        $('val-hygro').textContent   = advanced.comfort_humidity ?? '--';
    if ($('val-light'))
        $('val-light').textContent   = advanced.comfort_light    ?? '--';
    setRing('ring-comfort',  advanced.comfort_index    ?? 0);
    setRing('ring-thermal',  advanced.comfort_thermal  ?? 0);
    setRing('ring-hygro',    advanced.comfort_humidity ?? 0);
    setRing('ring-light',    advanced.comfort_light    ?? 0);
}

// ═══════════════════════════════════════════════════════
//  HELPERS FORMAT
// ═══════════════════════════════════════════════════════

const fmt = (v, d = 1) =>
    Number.isFinite(v) ? v.toFixed(d) : '--';

const fmtUptime = sec => {
    if (!Number.isFinite(sec)) return '--';
    const h = Math.floor(sec / 3600);
    const m = Math.floor((sec % 3600) / 60);
    const s = Math.floor(sec % 60);
    return `${h}h ${m}m ${s}s`;
};

function setDiagVal(id, text, cls) {
    const el = $(id);
    if (!el) return;
    el.textContent = text;
    el.className   = `diag-val${cls ? ' ' + cls : ''}`;
}

// ═══════════════════════════════════════════════════════
//  RENDER WEATHER
// ═══════════════════════════════════════════════════════

function renderWeatherAnim(containerId, icon) {
    const el = $(containerId);
    if (!el) return;
    const anim = weatherAnimations[icon] || weatherAnimations.unknown;
    el.innerHTML =
        `<span class="weather-icon-anim ${anim.cls}">${anim.emoji}</span>`;
}

function renderWeather(weather, forecast, advanced) {
    if (!weather) return;

    const icon = forecast?.icon || 'unknown';
    renderWeatherAnim('weather-anim', icon);
    renderWeatherAnim('forecast-anim-big', icon);

    if ($('hero-condition'))
        $('hero-condition').textContent =
            forecast?.text || 'Données en cours...';
    if ($('hero-temp-big'))
        $('hero-temp-big').innerHTML =
            `${fmt(weather.temperature)}<span>°C</span>`;
    if ($('hero-heat'))
        $('hero-heat').textContent   = fmt(advanced?.heat_index);
    if ($('hero-dew'))
        $('hero-dew').textContent    = fmt(advanced?.dew_point);
    if ($('hero-pressure-small'))
        $('hero-pressure-small').textContent = fmt(weather.pressure, 0);
    if ($('hsm-clock'))
        $('hsm-clock').textContent   = weather.clock || '--:--:--';

    if ($('m-temp'))  $('m-temp').textContent  = fmt(weather.temperature);
    if ($('m-hum'))   $('m-hum').textContent   = fmt(weather.humidity, 0);
    if ($('m-press')) $('m-press').textContent = fmt(weather.pressure, 0);
    if ($('m-lux'))   $('m-lux').textContent   = fmt(weather.light_lux, 0);
    if ($('m-dew'))   $('m-dew').textContent   = fmt(advanced?.dew_point);
    if ($('m-heat'))  $('m-heat').textContent  = fmt(advanced?.heat_index);

    if ($('fc-condition'))
        $('fc-condition').textContent  = forecast?.text || '--';
    if ($('fc-confidence'))
        $('fc-confidence').textContent = `${forecast?.confidence ?? '--'}%`;
    if ($('fc-rain'))
        $('fc-rain').textContent =
            `${advanced?.rain_probability ?? '--'}%`;
    if ($('fc-score'))
        $('fc-score').textContent =
            `${forecast?.forecast_score ?? '--'}/100`;

    const dp3h = forecast?.delta_pressure_3h;
    const dp1h = forecast?.delta_pressure_1h;
    if ($('fc-dp3h'))
        $('fc-dp3h').textContent = Number.isFinite(dp3h)
            ? `${dp3h > 0 ? '+' : ''}${dp3h.toFixed(2)} hPa`
            : '-- hPa';
    if ($('fc-dp1h'))
        $('fc-dp1h').textContent = Number.isFinite(dp1h)
            ? `${dp1h > 0 ? '+' : ''}${dp1h.toFixed(2)} hPa`
            : '-- hPa';

    const trendMap = {
         '2': { icon: '⬆⬆', text: 'Hausse rapide', color: '#5ef7a0' },
         '1': { icon: '⬆',  text: 'Hausse lente',  color: '#9fa8ff' },
         '0': { icon: '→',  text: 'Stable',         color: '#6e90b0' },
        '-1': { icon: '⬇',  text: 'Baisse lente',  color: '#ffb84d' },
        '-2': { icon: '⬇⬇', text: 'Baisse rapide', color: '#ff8fa3' },
    };
    const tr = forecast?.trend != null
        ? trendMap[String(forecast.trend)] : null;

    if ($('fc-trend-tag'))
        $('fc-trend-tag').textContent =
            tr ? `Tendance : ${tr.text}` : '--';
    if ($('fc-trend-icon')) {
        $('fc-trend-icon').textContent = tr?.icon  || '→';
        $('fc-trend-icon').style.color = tr?.color || '#6e90b0';
    }
    if ($('fc-trend-text'))
        $('fc-trend-text').textContent = tr?.text || 'Stable';

    if ($('adv-humidex'))
        $('adv-humidex').textContent = fmt(advanced?.humidex);
    if ($('adv-density'))
        $('adv-density').textContent = Number.isFinite(advanced?.air_density)
            ? advanced.air_density.toFixed(4) : '--';
    if ($('adv-altitude'))
        $('adv-altitude').textContent = fmt(advanced?.altitude, 0);
    if ($('adv-slp'))
        $('adv-slp').textContent = fmt(advanced?.sea_level_pressure, 0);
    if ($('adv-abs-hum'))
        $('adv-abs-hum').textContent = fmt(advanced?.abs_humidity, 2);
    if ($('adv-uv'))
        $('adv-uv').textContent = fmt(advanced?.uv_index, 1);
    if ($('adv-dli'))
        $('adv-dli').textContent = Number.isFinite(advanced?.dli)
            ? advanced.dli.toFixed(3) : '--';
    if ($('adv-condensation')) {
        $('adv-condensation').textContent =
            advanced?.condensation_risk ? '⚠ Risque' : '✓ OK';
        $('adv-condensation').style.color =
            advanced?.condensation_risk ? '#ff8fa3' : '#5ef7a0';
    }

    updateComfort(advanced);
}

// ═══════════════════════════════════════════════════════
//  RENDER STATUS
// ═══════════════════════════════════════════════════════

function renderStatus(status) {
    if (!status) return;

    const wifi = status.wifi_connected;
    const mqtt = status.mqtt_connected;

    const pill = $('sync-pill');
    if (pill) pill.className = 'sync-pill' + (wifi ? '' : ' error');
    if ($('sync-label'))
        $('sync-label').textContent = wifi ? 'En ligne' : 'Hors ligne';

    const dot = $('conn-dot');
    if (dot) dot.className = 'status-dot ' + (wifi ? 'online' : 'offline');
    if ($('sidebar-ip'))
        $('sidebar-ip').textContent = status.ip_address || '0.0.0.0';
    if ($('sidebar-uptime'))
        $('sidebar-uptime').textContent = fmtUptime(status.uptime_sec);

    if ($('hsm-network')) {
        $('hsm-network').textContent = wifi ? 'Connecté' : 'Hors ligne';
        $('hsm-network').style.color = wifi ? '#5ef7a0' : '#ff8fa3';
    }
    if ($('hsm-mqtt')) {
        $('hsm-mqtt').textContent = mqtt ? 'OK' : 'KO';
        $('hsm-mqtt').style.color = mqtt ? '#5ef7a0' : '#ff8fa3';
    }
    if ($('hsm-rssi'))
        $('hsm-rssi').textContent = `${status.wifi_rssi ?? '--'} dBm`;

    setDiagVal('diag-wifi', wifi ? 'OK' : 'KO', wifi ? 'ok' : 'ko');
    setDiagVal('diag-mqtt', mqtt ? 'OK' : 'KO', mqtt ? 'ok' : 'ko');
    if ($('diag-rssi'))
        $('diag-rssi').textContent = `${status.wifi_rssi ?? '--'} dBm`;
    if ($('diag-ip'))
        $('diag-ip').textContent = status.ip_address || '0.0.0.0';
    if ($('diag-heap'))
        $('diag-heap').textContent =
            `${Math.round((status.free_heap ?? 0) / 1024)} KB`;
    if ($('diag-uptime'))
        $('diag-uptime').textContent = fmtUptime(status.uptime_sec);
    if ($('diag-errors'))
        $('diag-errors').textContent = String(status.sensor_errors ?? 0);
}

// ═══════════════════════════════════════════════════════
//  RENDER ALERT
// ═══════════════════════════════════════════════════════

function renderAlert(alert, settings) {
    const banner = $('current-alert-banner');
    if (!banner) return;
    const cabTitle = banner.querySelector('.cab-title');

    if (alert?.active) {
        if ($('cab-icon'))
            $('cab-icon').textContent =
                alert.severity >= 2 ? '🚨' : '⚠️';
        if (cabTitle)
            cabTitle.textContent = alert.message || 'Alerte active';
        if ($('cab-meta'))
            $('cab-meta').textContent =
                `Sévérité: ${['Info', 'Avertissement', 'Critique'][alert.severity ?? 0]}`;
        banner.className = 'current-alert-banner ' +
            (alert.severity >= 2 ? 'critical' : 'warning');
        if ($('cab-severity'))
            $('cab-severity').textContent =
                ['INFO', 'WARN', 'CRIT'][alert.severity ?? 0];
        if ($('nav-alert-badge'))
            $('nav-alert-badge').style.display = '';
    } else {
        if (cabTitle)
            cabTitle.textContent = 'Aucune alerte active';
        if ($('cab-meta'))
            $('cab-meta').textContent =
                'Tous les capteurs fonctionnent normalement';
        banner.className  = 'current-alert-banner';
        if ($('cab-severity')) $('cab-severity').textContent = '';
        if ($('nav-alert-badge'))
            $('nav-alert-badge').style.display = 'none';
    }

    if (settings?.alerts) {
        const a = settings.alerts;
        const chips = [
            { label: 'T° haute', val: a.temp_high,        unit: '°C'   },
            { label: 'T° basse', val: a.temp_low,         unit: '°C'   },
            { label: 'Gel',      val: a.temp_frost,       unit: '°C'   },
            { label: 'HR haute', val: a.humidity_high,    unit: '%'    },
            { label: 'HR basse', val: a.humidity_low,     unit: '%'    },
            { label: 'P basse',  val: a.pressure_low,     unit: ' hPa' },
            { label: 'ΔP 1h',   val: a.pressure_drop_1h, unit: ' hPa' },
            { label: 'HI haut', val: a.heat_index_high,  unit: '°C'   },
            { label: 'Lux haut',val: a.lux_high,         unit: ' lux' },
        ];
        const el = $('threshold-chips');
        if (el)
            el.innerHTML = chips.map(c =>
                `<span class="threshold-chip">
                    <b>${c.label}</b> ${c.val ?? '--'}${c.unit}
                </span>`
            ).join('');
    }
}

// ═══════════════════════════════════════════════════════
//  RENDER HISTORY
// ═══════════════════════════════════════════════════════

function renderHistory(history) {
    if (!history?.length) return;

    const datasets = {
        temp:  history.map(p => p.temperature),
        hum:   history.map(p => p.humidity),
        press: history.map(p => p.pressure),
        lux:   history.map(p => p.light_lux),
    };

    if ($('history-count'))
        $('history-count').textContent = `${history.length} pts`;

    drawLine($('chart-temp'),  datasets.temp,  CHART_COLORS.temp);
    drawLine($('chart-hum'),   datasets.hum,   CHART_COLORS.humidity);
    drawLine($('chart-press'), datasets.press, CHART_COLORS.pressure);
    drawLine($('chart-lux'),   datasets.lux,   CHART_COLORS.lux);

    drawLine($('histo-temp'),  datasets.temp,  CHART_COLORS.temp);
    drawLine($('histo-hum'),   datasets.hum,   CHART_COLORS.humidity);
    drawLine($('histo-press'), datasets.press, CHART_COLORS.pressure);
    drawLine($('histo-lux'),   datasets.lux,   CHART_COLORS.lux);

    drawLine($('chart-pressure-history'), datasets.press, CHART_COLORS.pressure);

    updateTrend('trend-temp',  datasets.temp);
    updateTrend('trend-hum',   datasets.hum);
    updateTrend('trend-press', datasets.press);
    updateTrend('trend-lux',   datasets.lux);

    drawSparkline($('spark-temp'),  datasets.temp.slice(-10),  CHART_COLORS.temp);
    drawSparkline($('spark-hum'),   datasets.hum.slice(-10),   CHART_COLORS.humidity);
    drawSparkline($('spark-press'), datasets.press.slice(-10), CHART_COLORS.pressure);
    drawSparkline($('spark-lux'),   datasets.lux.slice(-10),   CHART_COLORS.lux);

    MegaChart.feed(history);
}

// ═══════════════════════════════════════════════════════
//  FILL SETTINGS
// ═══════════════════════════════════════════════════════

function fillSettings(settings) {
    if (!settings) return;

    if ($('ssid'))       $('ssid').value       = settings.ssid || '';
    if ($('brightness')) {
        $('brightness').value = settings.brightness ?? 128;
        if ($('brightness-value'))
            $('brightness-value').textContent = settings.brightness ?? 128;
    }

    const cal = settings.calibration || {};
    if ($('cal-temp'))     $('cal-temp').value     = cal.temperature ?? 0;
    if ($('cal-humidity')) $('cal-humidity').value = cal.humidity    ?? 0;
    if ($('cal-pressure')) $('cal-pressure').value = cal.pressure    ?? 0;

    const al = settings.alerts || {};
    const setV = (id, val) => { if ($(id)) $(id).value = val; };
    setV('alert-temp-high',     al.temp_high        ?? 35);
    setV('alert-temp-low',      al.temp_low         ?? 5);
    setV('alert-temp-frost',    al.temp_frost       ?? 2);
    setV('alert-humidity-high', al.humidity_high    ?? 90);
    setV('alert-humidity-low',  al.humidity_low     ?? 20);
    setV('alert-pressure-low',  al.pressure_low     ?? 990);
    setV('alert-pressure-drop', al.pressure_drop_1h ?? 3);
    setV('alert-heat-index',    al.heat_index_high  ?? 38);
    setV('alert-lux-high',      al.lux_high         ?? 80000);
}

// ═══════════════════════════════════════════════════════
//  RENDER NOTIFICATIONS
// ═══════════════════════════════════════════════════════

function formatNotificationAge(ageSec) {
    if (!Number.isFinite(ageSec)) return '--';
    if (ageSec < 60) return `il y a ${ageSec}s`;
    if (ageSec < 3600) return `il y a ${Math.floor(ageSec / 60)} min`;
    return `il y a ${Math.floor(ageSec / 3600)} h`;
}

function renderNotifications(notifications) {
    const el = $('notifications-list');
    if (!el) return;

    if (!notifications?.length) {
        el.innerHTML =
            '<div class="notif-empty">Aucune notification recente</div>';
        return;
    }

    const severityIcon = {
        info:     'ℹ️',
        warning:  '⚠️',
        critical: '🚨',
    };

    el.innerHTML = notifications.slice().reverse().map(notif => {
        const icon = severityIcon[notif.severity_key] ||
            weatherAnimations[notif.icon]?.emoji || '🔔';
        const age = formatNotificationAge(notif.age_sec);
        return `
            <div class="notif-item">
                <div class="notif-icon">${icon}</div>
                <div class="notif-message">${notif.message || 'Notification'}</div>
                <div class="notif-time">${age}</div>
            </div>`;
    }).join('');
}

// ═══════════════════════════════════════════════════════
//  RENDER SUMMARY
// ═══════════════════════════════════════════════════════

function renderSummary(payload) {
    lastPayload = payload;
    const { weather, advanced, forecast,
            status, alert, history, settings, notifications } = payload;

    renderWeather(weather, forecast, advanced);
    renderStatus(status);
    renderAlert(alert, settings);
    renderNotifications(notifications || []);
    renderHistory(history || []);
    fillSettings(settings);

    if (weather?.bme280_ok !== undefined) {
        setDiagVal('diag-bme',
            weather.bme280_ok ? 'OK' : 'KO',
            weather.bme280_ok ? 'ok' : 'ko');
        setDiagVal('diag-rtc',
            weather.rtc_ok ? 'OK' : 'KO',
            weather.rtc_ok ? 'ok' : 'ko');
        const bh = $('diag-bh');
        if (bh) {
            bh.textContent = weather.bh1750_ok ? 'OK' : 'KO';
            bh.className   = `diag-val ${weather.bh1750_ok ? 'ok' : 'ko'}`;
        }
    }
}

// ═══════════════════════════════════════════════════════
//  MQTT — HiveMQ Cloud WebSocket TLS
// ═══════════════════════════════════════════════════════

function loadPahoScript() {
    if (_pahoLoadAttempted || typeof Paho !== 'undefined') {
        if (typeof Paho !== 'undefined') initMQTT();
        return;
    }

    _pahoLoadAttempted = true;

    const script = document.createElement('script');
    script.src =
        `https://cdnjs.cloudflare.com/ajax/libs/paho-mqtt/1.1.0/paho-mqtt.min.js?v=${CONFIG.assetsVersion}`;
    script.async       = true;
    script.crossOrigin = 'anonymous';

    script.onload = () => {
        console.info('[WeatherOS] Paho chargé, activation MQTT live');
        initMQTT();
    };

    script.onerror = () => {
        console.info('[WeatherOS] Paho indisponible → mode REST uniquement');
    };

    document.head.appendChild(script);
}

function initMQTT() {
    if (mqttClient) return;

    const { host, port, clientId } = CONFIG.mqtt;

    mqttClient = new Paho.Client(host, port, '/mqtt', clientId);

    mqttClient.onConnectionLost = resp => {
        mqttConnected = false;
        _updateMqttIndicator(false);
        console.warn('[MQTT] Connexion perdue:', resp.errorMessage);
        setTimeout(connectMQTT, 5000);
    };

    mqttClient.onMessageArrived = msg => {
        _handleMqttMessage(msg.destinationName, msg.payloadString);
    };

    connectMQTT();
}

function connectMQTT() {
    if (!mqttClient) return;

    mqttClient.connect({
        useSSL:            true,
        userName:          CONFIG.mqtt.username,
        password:          CONFIG.mqtt.password,
        keepAliveInterval: 60,
        cleanSession:      true,

        onSuccess: () => {
            mqttConnected = true;
            _updateMqttIndicator(true);
            console.log('[MQTT] ✓ Connecté à HiveMQ Cloud');
            CONFIG.mqtt.topics.forEach(t => {
                mqttClient.subscribe(t);
                console.log('[MQTT] Souscrit:', t);
            });
        },

        onFailure: err => {
            mqttConnected = false;
            _updateMqttIndicator(false);
            console.error('[MQTT] Échec:', err.errorMessage);
            setTimeout(connectMQTT, 10000);
        },
    });
}

function _handleMqttMessage(topic, payload) {
    try {
        const data = JSON.parse(payload);
        if (!lastPayload) lastPayload = {};

        if (topic.endsWith('/data')) {
            // Normalisation des clés
            data.light_lux    ??= data.lux;
            data.timestamp_ms ??= data.ts;
            lastPayload.weather = { ...(lastPayload.weather || {}), ...data };
            renderWeather(lastPayload.weather,
                          lastPayload.forecast,
                          lastPayload.advanced);

        } else if (topic.endsWith('/advanced')) {
            lastPayload.advanced = { ...(lastPayload.advanced || {}), ...data };
            renderWeather(lastPayload.weather,
                          lastPayload.forecast,
                          lastPayload.advanced);

        } else if (topic.endsWith('/forecast')) {
            data.delta_pressure_3h ??= data.delta_3h;
            data.forecast_score    ??= data.score;
            // Conversion icône numérique → string
            if (typeof data.icon === 'number') {
                const iconMap = {
                    0: 'sunny', 1: 'partly_cloudy', 2: 'cloudy',
                    3: 'overcast', 4: 'rainy', 5: 'stormy', 6: 'frost',
                };
                data.icon = iconMap[data.icon] || 'unknown';
            }
            lastPayload.forecast = { ...(lastPayload.forecast || {}), ...data };
            renderWeather(lastPayload.weather,
                          lastPayload.forecast,
                          lastPayload.advanced);

        } else if (topic.endsWith('/alert')) {
            data.timestamp_ms ??= data.timestamp;
            lastPayload.alert = { ...(lastPayload.alert || {}), ...data };
            renderAlert(lastPayload.alert, lastPayload.settings);

        } else if (topic.endsWith('/status')) {
            data.wifi_connected ??= data.wifi;
            data.mqtt_connected ??= data.mqtt;
            data.free_heap      ??= data.ram_free;
            data.uptime_sec     ??= data.uptime;
            data.sensor_errors  ??= data.errors;
            data.ip_address     ??= data.ip;
            data.wifi_rssi      ??= data.rssi;
            lastPayload.status = { ...(lastPayload.status || {}), ...data };
            renderStatus(lastPayload.status);
        }

    } catch (e) {
        console.error('[MQTT] Parse erreur:', e.message, payload);
    }
}

function _updateMqttIndicator(connected) {
    const pill  = $('sync-pill');
    const label = $('sync-label');
    if (!pill || !label) return;

    if (connected) {
        pill.className    = 'sync-pill online';
        label.textContent = 'MQTT ✓';
    } else {
        pill.className    = 'sync-pill';
        label.textContent = 'REST...';
    }
}

// ═══════════════════════════════════════════════════════
//  API REST
// ═══════════════════════════════════════════════════════

async function requestJson(url, options) {
    // Préfixer avec API_BASE si l'URL est un chemin relatif
    const fullUrl = url.startsWith('http') ? url : `${API_BASE}${url}`;

    const res  = await fetch(fullUrl, {
        signal: AbortSignal.timeout(8000),
        cache:  'no-store',
        ...options,
    });
    const data = await res.json();
    if (!res.ok || data.ok === false)
        throw new Error(data.error || 'request_failed');
    return data;
}

async function loadSummary() {
    try {
        const payload = await requestJson('/api/summary');
        renderSummary(payload);
        if (!mqttConnected) {
            const label = $('sync-label');
            if (label) label.textContent = 'Synchronisé';
        }
    } catch (err) {
        if (!mqttConnected) {
            const pill  = $('sync-pill');
            const label = $('sync-label');
            if (pill)  pill.className    = 'sync-pill error';
            if (label) label.textContent = 'Hors ligne';
        }
        console.warn('[REST] loadSummary:', err.message);
    }
}

async function loadSettings() {
    try {
        const payload = await requestJson('/api/settings');
        fillSettings(payload.settings);
        setFormStatus('Réglages rechargés');
    } catch (err) {
        setFormStatus(`Erreur: ${err.message}`, true);
    }
}

async function sendCommand(action) {
    showToast(`Commande: ${action}...`);
    try {
        await requestJson('/api/command', {
            method:  'POST',
            headers: { 'Content-Type': 'application/json' },
            body:    JSON.stringify({ action }),
        });
        showToast(`✓ ${action} exécutée`, 'success');
        await loadSummary();
    } catch (err) {
        showToast(`Échec ${action}: ${err.message}`, 'error');
    }
}

// ═══════════════════════════════════════════════════════
//  SETTINGS FORM
// ═══════════════════════════════════════════════════════

function setFormStatus(msg, isErr = false) {
    const el = $('form-status');
    if (!el) return;
    el.textContent = msg;
    el.style.color = isErr
        ? 'var(--danger, #ff4d6d)'
        : 'var(--text-muted, #6e90b0)';
}

function initSettingsForm() {
    $('settings-form')?.addEventListener('submit', async e => {
        e.preventDefault();
        setFormStatus('Sauvegarde...');

        const getN = id => Number($(id)?.value || 0);
        const getS = id => $(id)?.value || '';

        const payload = {
            ssid:           getS('ssid').trim(),
            password:       getS('password'),
            brightness:     getN('brightness') || 128,
            reconnect_wifi: getS('reconnect-wifi') === 'true',
            calibration: {
                temperature: getN('cal-temp'),
                humidity:    getN('cal-humidity'),
                pressure:    getN('cal-pressure'),
            },
            alerts: {
                temp_high:        getN('alert-temp-high')     || 35,
                temp_low:         getN('alert-temp-low')      || 5,
                temp_frost:       getN('alert-temp-frost')    || 2,
                humidity_high:    getN('alert-humidity-high') || 90,
                humidity_low:     getN('alert-humidity-low')  || 20,
                pressure_low:     getN('alert-pressure-low')  || 990,
                pressure_drop_1h: getN('alert-pressure-drop') || 3,
                heat_index_high:  getN('alert-heat-index')    || 38,
                lux_high:         getN('alert-lux-high')      || 80000,
            },
        };

        if (!payload.password) delete payload.password;

        try {
            await requestJson('/api/settings', {
                method:  'POST',
                headers: { 'Content-Type': 'application/json' },
                body:    JSON.stringify(payload),
            });
            if ($('password')) $('password').value = '';
            setFormStatus('✓ Sauvegardé');
            showToast('Paramètres sauvegardés', 'success');
            await loadSummary();
        } catch (err) {
            setFormStatus(`Erreur: ${err.message}`, true);
            showToast(`Erreur: ${err.message}`, 'error');
        }
    });

    $('refresh-settings')?.addEventListener('click', loadSettings);

    $('brightness')?.addEventListener('input', () => {
        if ($('brightness-value'))
            $('brightness-value').textContent = $('brightness').value;
    });
}

function initBrightnessSlider() {
    // Géré dans initSettingsForm()
}

// ═══════════════════════════════════════════════════════
//  TOAST
// ═══════════════════════════════════════════════════════

function showToast(msg, type = '') {
    const wrap = $('toast-wrap');
    if (!wrap) return;
    const t       = document.createElement('div');
    t.className   = `toast${type ? ' ' + type : ''}`;
    t.textContent = msg;
    wrap.appendChild(t);
    setTimeout(() => {
        t.classList.add('hide');
        setTimeout(() => t.remove(), 400);
    }, 3200);
}

// ═══════════════════════════════════════════════════════
//  RESIZE
// ═══════════════════════════════════════════════════════

window.addEventListener('resize', () => {
    if (lastPayload?.history) renderHistory(lastPayload.history);
    MegaChart.redraw();
});