// Console of the configuration page: a live copy of the clock face next to
// tabs for the light, the night mode, streams, the system and the settings
// form. Talks to /state, /frame and /control, which use the page's login.
(function () {
  'use strict';

  // Letters of each clock face, row by row (English, Dutch, French, Italian).
  const FACES = [
    'ITLISASAMPMACQUARTERDCTWENTYFIVEXHALFSTENFTOPASTERUNINEONESIXTHREEFOURFIVETWOEIGHTELEVENSEVENTWELVETENSEOCLOCK',
    'HETKISAVIJFTIENATZVOOROVERMEKWARTHALFSPMOVERVOORTHGEENSTWEEAMCDRIEVIERVIJFZESZEVENONEGENACHTTIENELFTWAALFPMUUR',
    'ILNESTODEUXQUATRETROISNEUFUNESEPTHUITSIXCINQMIDIXMINUITONZERHEURESMOINSOLEDIXETRQUARTPMDVINGT-CINQUETSDEMIEPAM',
    'SONORLEBORE\u00c8RLUNASDUEZTREOTTONOVEDIECIUNDICIDODICISETTEQUATTROCSEICINQUEAMENOECUNOQUARTOVENTICINQUEDIECIPMEZZA',
  ];
  const DAYS = ['Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat', 'Sun'];
  const WHITES = ['#ffc98a', '#ffffff', '#cfe3ff'];
  const MODES = {
    boot: 'Starting up', clock: 'Showing the time', matrix: 'Showing a drawing',
    text: 'Scrolling a text', animation: 'Playing an animation', stream: 'Showing a stream',
  };
  const STATE_MS = 5000;
  const FRAME_MS = 1000;
  let state = null;
  let nightDirty = false;
  let letters = '';
  let clockSeconds = null;
  let clockAt = 0;
  let polledAt = 0;

  // Tiny element builder: h('div', {class: 'x', onclick: f}, child, ...).
  function h(tag, attrs, ...children) {
    const el = document.createElement(tag);
    for (const [key, value] of Object.entries(attrs || {})) {
      if (key.startsWith('on')) {
        el.addEventListener(key.substring(2), value);
      } else if (value === true) {
        el.setAttribute(key, '');
      } else if (value !== false && value != null) {
        el.setAttribute(key, value);
      }
    }
    for (const child of children.flat()) {
      if (child != null) {
        el.append(child.nodeType ? child : document.createTextNode(child));
      }
    }
    return el;
  }

  const $ = (id) => document.getElementById(id);
  const two = (n) => String(n).padStart(2, '0');

  function hexToRgb(hex) {
    const n = parseInt(hex.substring(1), 16);
    return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
  }

  function hueToHex(hue) {
    const f = (n) => {
      const k = (n + hue / 60) % 6;
      return Math.round(255 * (1 - Math.max(0, Math.min(k, 4 - k, 1))));
    };
    return '#' + [f(5), f(3), f(1)].map((v) => two(v.toString(16))).join('');
  }

  function hexToHue(hex) {
    const [r, g, b] = hexToRgb(hex).map((v) => v / 255);
    const max = Math.max(r, g, b);
    const d = max - Math.min(r, g, b);
    if (!d) {
      return null;
    }
    const hue = max === r ? (g - b) / d : max === g ? (b - r) / d + 2 : (r - g) / d + 4;
    return Math.round((hue * 60 + 360) % 360);
  }

  function duration(seconds) {
    const d = Math.floor(seconds / 86400);
    const hh = Math.floor((seconds % 86400) / 3600);
    const mm = Math.floor((seconds % 3600) / 60);
    return (d ? d + 'd ' : '') + (d || hh ? hh + 'h ' : '') + mm + 'm';
  }

  function toast(text, isError) {
    const el = $('ctlToast');
    el.textContent = text;
    el.className = 'toast show' + (isError ? ' error' : '');
    clearTimeout(toast.timer);
    toast.timer = setTimeout(() => (el.className = 'toast'), 2200);
  }

  async function send(cmd, value, doneText) {
    try {
      const response = await ask('control', {
        method: 'POST',
        body: new URLSearchParams({ cmd: cmd, value: value }),
      });
      if (!response.ok) {
        throw new Error(response.status);
      }
      if (doneText) {
        toast(doneText);
      }
      setTimeout(refresh, 400);
      setTimeout(loadFrame, 250);
    } catch (e) {
      toast('The clock did not accept it (' + e.message + ')', true);
    }
  }

  // The clock serves one request at a time: ask for one thing after the
  // other, or the requests pile up and the page stalls.
  let queue = Promise.resolve();
  function ask(url, options) {
    const answer = queue.then(() => fetch(url, Object.assign({ cache: 'no-store', signal: AbortSignal.timeout(8000) }, options)));
    // The next request waits until this answer is read completely.
    queue = answer.then((r) => r.clone().arrayBuffer()).catch(() => { });
    return answer;
  }

  // Sends at most one command per interval while a slider moves.
  function throttled(fn, interval) {
    let last = 0;
    let pending = null;
    return function (value) {
      clearTimeout(pending);
      const wait = last + interval - Date.now();
      if (wait <= 0) {
        last = Date.now();
        fn(value);
      } else {
        pending = setTimeout(() => {
          last = Date.now();
          fn(value);
        }, wait);
      }
    };
  }

  function toggle(id, label, onchange) {
    return h('div', { class: 'row' },
      h('span', {}, label),
      h('label', { class: 'switch' },
        h('input', { type: 'checkbox', id: id, 'aria-label': label, onchange: (e) => onchange(e.target.checked) }),
        h('i', {})));
  }

  function group(title, ...children) {
    return h('div', { class: 'group' }, title ? h('h2', {}, title) : null, children);
  }

  // ---- The face ----

  function buildFace() {
    const cells = [];
    for (let i = 0; i < 110; i++) {
      cells.push(h('span', { style: '--r:' + Math.floor(i / 11) }));
    }
    const face = h('div', { class: 'face boot', id: 'ctlFace' },
      h('div', { class: 'grid', id: 'ctlGrid' }, cells),
      [0, 1, 2, 3].map(() => h('i', { class: 'dot' })));
    setTimeout(() => face.classList.remove('boot'), 1900);
    // The slab leans a little towards the pointer.
    face.addEventListener('pointermove', (e) => {
      if (e.pointerType !== 'mouse') {
        return;
      }
      const r = face.getBoundingClientRect();
      face.style.setProperty('--ry', ((e.clientX - r.left) / r.width - 0.5) * 8 + 'deg');
      face.style.setProperty('--rx', (0.5 - (e.clientY - r.top) / r.height) * 8 + 'deg');
    });
    face.addEventListener('pointerleave', () => {
      face.style.setProperty('--rx', '0deg');
      face.style.setProperty('--ry', '0deg');
    });
    return face;
  }

  function setLetters(lang) {
    const text = FACES[lang] || FACES[0];
    if (text === letters) {
      return;
    }
    letters = text;
    try {
      localStorage.setItem('wcLang', lang);
    } catch (e) { }
    Array.from($('ctlGrid').children).forEach((cell, i) => (cell.textContent = text[i]));
  }

  // Paints a frame: 114 colors as hex, letters first, then the corners.
  function paintFrame(hex) {
    const colors = [];
    let brightest = 1;
    for (let i = 0; i < 114; i++) {
      const rgb = [0, 2, 4].map((o) => parseInt(hex.substr(i * 6 + o, 2), 16) || 0);
      brightest = Math.max(brightest, ...rgb);
      colors.push(rgb);
    }
    const cells = Array.from($('ctlGrid').children).concat(Array.from(document.querySelectorAll('.dot')));
    cells.forEach((cell, i) => {
      const rgb = colors[i];
      const max = Math.max(...rgb);
      const on = max > 6;
      cell.classList.toggle('on', on);
      if (on) {
        // Full color, with its strength relative to the brightest pixel.
        cell.style.setProperty('--px', 'rgb(' + rgb.map((v) => Math.round(v * 255 / max)).join(',') + ')');
        cell.style.setProperty('--a', (0.4 + 0.6 * max / brightest).toFixed(2));
      }
    });
  }

  // Recolors the lit letters at once, before the next frame comes.
  function tintFace(hex) {
    document.querySelectorAll('#ctlGrid .on, .dot.on').forEach((cell) => cell.style.setProperty('--px', hex));
  }

  async function loadFrame() {
    if (document.hidden) {
      return;
    }
    try {
      const response = await ask('frame');
      if (response.ok) {
        paintFrame(await response.text());
      }
    } catch (e) { }
  }

  function tickClock() {
    if (clockSeconds === null) {
      return;
    }
    const t = Math.floor(clockSeconds + (Date.now() - clockAt) / 1000) % 86400;
    $('ctlNow').replaceChildren(two(Math.floor(t / 3600)) + ':' + two(Math.floor(t / 60) % 60),
      h('small', {}, two(t % 60)));
  }

  // ---- Panes ----

  function buildLight() {
    const sendColor = throttled((hex) => send('light/color/set', hexToRgb(hex).join(',')), 150);
    const pick = (hex) => {
      setAccent(hex);
      tintFace(hex);
      $('ctlColor').value = hex;
      markWhite(hex);
      sendColor(hex);
    };
    return [
      group('Color',
        h('input', {
          type: 'range', class: 'hue', id: 'ctlHue', min: 0, max: 359, 'aria-label': 'Hue',
          oninput: (e) => pick(hueToHex(+e.target.value)),
        }),
        h('div', { class: 'row', style: 'margin-top:10px' },
          h('div', { class: 'whites' }, WHITES.map((hex) =>
            h('button', { type: 'button', 'data-hex': hex, title: hex, 'aria-label': 'White ' + hex, style: 'background:' + hex, onclick: () => pick(hex) }))),
          h('span', { style: 'flex:1' }),
          h('input', { type: 'color', id: 'ctlColor', title: 'Exact color', 'aria-label': 'Exact color', oninput: (e) => pick(e.target.value) })),
        h('p', { class: 'hint' }, 'Lasts until the settings are saved again.')),
      group('Effect', h('div', { class: 'seg', id: 'ctlEffects' })),
      group('Play an animation', h('div', { class: 'tiles', id: 'ctlAnimations' })),
      group('Flash or write',
        h('div', { class: 'row' },
          h('input', { type: 'color', id: 'ctlFlashColor', value: '#ff3030', 'aria-label': 'Flash color' }),
          h('button', {
            type: 'button', class: 'quiet', style: 'flex:1',
            onclick: () => send('light/notify/set', JSON.stringify({ color: hexToRgb($('ctlFlashColor').value).join(','), count: 3 }), 'Flashed'),
          }, 'Flash 3 times'),
          h('button', { type: 'button', class: 'quiet', onclick: () => send('light/animation/set', 'stop', 'Stopped') }, 'Stop')),
        h('div', { class: 'row', style: 'margin-top:8px' },
          h('input', { type: 'text', id: 'ctlText', maxlength: 199, placeholder: 'Text to scroll', 'aria-label': 'Text to scroll' }),
          h('button', {
            type: 'button',
            onclick: () => {
              const text = $('ctlText').value.trim();
              if (text) {
                send('light/text/set', JSON.stringify({ text: text, delay: 150 }), 'Scrolling');
              }
            },
          }, 'Scroll'))),
    ];
  }

  function buildNight() {
    const mark = () => (nightDirty = true);
    return [
      group(null,
        h('div', { class: 'row' }, h('span', {}, 'Right now'), h('span', { class: 'pill', id: 'ctlNightActive' })),
        toggle('ctlNightEnabled', 'Dim at night', mark),
        h('div', { class: 'row' },
          h('input', { type: 'time', id: 'ctlNightStart', 'aria-label': 'From', oninput: mark }),
          h('span', { style: 'flex:none;color:var(--dim)' }, 'to'),
          h('input', { type: 'time', id: 'ctlNightEnd', 'aria-label': 'To', oninput: mark })),
        h('div', { class: 'days' }, DAYS.map((day, i) =>
          h('label', {},
            h('input', { type: 'checkbox', value: i + 1, class: 'ctlDay', onchange: mark }),
            h('span', {}, day)))),
        h('div', { class: 'row', style: 'margin-top:14px' },
          h('span', {}, 'Brightness'),
          h('span', { class: 'value', id: 'ctlNightValue' })),
        h('input', {
          type: 'range', id: 'ctlNightBrightness', min: 0, max: 100, step: 5, 'aria-label': 'Night brightness',
          oninput: (e) => {
            mark();
            $('ctlNightValue').textContent = e.target.value == 0 ? 'Off' : e.target.value + '%';
          },
        }),
        h('button', { type: 'button', class: 'wide', onclick: saveNight }, 'Save night mode')),
    ];
  }

  function buildStream() {
    const showLimit = (v) => ($('ctlLimitValue').textContent = v + ' mA');
    return [
      group('Power budget',
        h('div', { class: 'row' }, h('span', {}, 'LED current limit'), h('span', { class: 'value', id: 'ctlLimitValue' })),
        h('input', {
          type: 'range', id: 'ctlLimit', step: 50, 'aria-label': 'LED current limit',
          oninput: (e) => showLimit(e.target.value),
          onchange: (e) => send('light/limit/set', e.target.value, 'Limit set to ' + e.target.value + ' mA'),
        }),
        h('p', { class: 'hint' }, 'Dims the whole display to stay within what the power supply gives.')),
      group('WLED and DDP',
        h('div', { class: 'row' }, h('span', {}, 'Stream'), h('span', { class: 'pill', id: 'ctlLive' })),
        toggle('ctlWledRealtime', 'Accept streams', (on) => send('wled/realtime/set', on ? 'ON' : 'OFF')),
        toggle('ctlWledOverlay', 'Color only the time', (on) => send('wled/overlay/set', on ? 'ON' : 'OFF')),
        toggle('ctlWledSync', 'Follow WLED sync', (on) => send('wled/sync/set', on ? 'ON' : 'OFF')),
        h('p', { class: 'hint' }, 'Senders must use 114 LEDs: the 110 letters, then the 4 corner dots.')),
      h('div', { class: 'group', id: 'ctlDiscoveryRow' },
        h('h2', {}, 'Home Assistant'),
        toggle('ctlDiscovery', 'Discovery over MQTT', (on) => send('discovery/set', on ? 'ON' : 'OFF'))),
    ];
  }

  function buildSystem() {
    return [
      group(null, h('dl', { id: 'ctlDiag' })),
      group('Events',
        h('pre', { id: 'ctlLogText' }, '\u2026'),
        h('button', { type: 'button', class: 'quiet wide', onclick: loadLog }, 'Reload events')),
    ];
  }

  const TABS = [
    ['light', 'Light', buildLight],
    ['night', 'Night', buildNight],
    ['stream', 'Stream', buildStream],
    ['system', 'System', buildSystem],
    ['setup', 'Setup', () => []],
  ];

  function showTab(key) {
    document.querySelectorAll('.tabs button').forEach((b) => b.setAttribute('aria-selected', b.dataset.tab === key));
    document.querySelectorAll('.pane').forEach((p) => p.classList.toggle('show', p.dataset.tab === key));
    document.querySelector('.tabs .mark').style.setProperty('--t', TABS.findIndex((t) => t[0] === key));
    try {
      localStorage.setItem('wcTab', key);
    } catch (e) { }
    if (key === 'system') {
      loadLog();
    }
  }

  function buildConsole() {
    const tabs = h('div', { class: 'tabs', role: 'tablist' }, h('span', { class: 'mark' }),
      TABS.map(([key, label]) => h('button', {
        type: 'button', role: 'tab', 'data-tab': key, onclick: () => showTab(key),
      }, label)));
    const panes = TABS.map(([key, , build]) => h('section', { class: 'pane', 'data-tab': key, role: 'tabpanel' }, build()));
    return h('div', { class: 'console' }, tabs, panes);
  }

  function setAccent(hex) {
    document.documentElement.style.setProperty('--c', hex);
  }

  function markWhite(hex) {
    document.querySelectorAll('.whites button').forEach((b) => b.classList.toggle('sel', b.dataset.hex === hex));
  }

  function saveNight() {
    const days = Array.from(document.querySelectorAll('.ctlDay'))
      .filter((box) => box.checked)
      .map((box) => box.value)
      .join('');
    send('night/set', JSON.stringify({
      enabled: $('ctlNightEnabled').checked,
      start: $('ctlNightStart').value,
      end: $('ctlNightEnd').value,
      days: days,
      brightness: parseInt($('ctlNightBrightness').value, 10),
    }), 'Night mode saved');
    nightDirty = false;
  }

  async function loadLog() {
    try {
      const response = await ask('state?log=1');
      const data = await response.json();
      const lines = (data.log || '').trim().split('\n').filter((l) => l);
      $('ctlLogText').textContent = lines.length ? lines.reverse().join('\n') : 'Nothing happened since the start.';
    } catch (e) {
      $('ctlLogText').textContent = 'The events did not load. Try again.';
    }
  }

  // Sets a value unless the person is editing that field.
  function setValue(id, value) {
    const el = $(id);
    if (document.activeElement !== el && el.value != value) {
      el.value = value;
    }
  }

  function render(s) {
    const first = state === null;
    state = s;

    $('ctlName').textContent = s.name;
    setLetters(s.lang);
    const hms = s.time.substring(11, 19).split(':').map(Number);
    clockSeconds = hms[0] * 3600 + hms[1] * 60 + (hms[2] || 0);
    clockAt = Date.now();
    tickClock();
    $('ctlMode').textContent = s.on ? MODES[s.mode] || s.mode : 'Display off';
    $('ctlOn').checked = s.on;

    const color = s.color.toLowerCase();
    setAccent(s.on ? color : '#5b667c');
    setValue('ctlColor', color);
    const hue = hexToHue(color);
    if (hue !== null) {
      setValue('ctlHue', hue);
    }
    markWhite(color);

    if (first) {
      $('ctlEffects').replaceChildren(...s.effects.map((name) =>
        h('button', { type: 'button', 'data-name': name, onclick: () => send('light/effect/set', name, 'Effect: ' + name) }, name)));
      $('ctlAnimations').replaceChildren(...s.animations.map((name) =>
        h('button', {
          type: 'button',
          onclick: (e) => {
            const tile = e.currentTarget;
            tile.classList.remove('fired');
            void tile.offsetWidth; // Restarts the animation.
            tile.classList.add('fired');
            send('light/animation/set', name);
          },
        }, name)));
      $('ctlLimit').min = s.limit_min;
      $('ctlLimit').max = s.limit_max;
    }
    document.querySelectorAll('#ctlEffects button').forEach((b) => b.classList.toggle('sel', b.dataset.name === s.effect));
    setValue('ctlLimit', s.limit);
    if (document.activeElement !== $('ctlLimit')) {
      $('ctlLimitValue').textContent = s.limit + ' mA';
    }

    if (first || !nightDirty) {
      $('ctlNightEnabled').checked = s.night.enabled;
      $('ctlNightStart').value = s.night.start;
      $('ctlNightEnd').value = s.night.end;
      document.querySelectorAll('.ctlDay').forEach((box) => (box.checked = s.night.days.includes(box.value)));
      $('ctlNightBrightness').value = s.night.brightness;
      $('ctlNightValue').textContent = s.night.brightness == 0 ? 'Off' : s.night.brightness + '%';
    }
    const nightPill = $('ctlNightActive');
    nightPill.textContent = s.night.active ? 'Dimmed' : 'Not dimmed';
    nightPill.classList.toggle('on', s.night.active);

    $('ctlWledRealtime').checked = s.wled.realtime;
    $('ctlWledOverlay').checked = s.wled.overlay;
    $('ctlWledSync').checked = s.wled.sync;
    $('ctlLive').textContent = s.wled.live ? 'Receiving' : 'Waiting';
    $('ctlLive').classList.toggle('on', s.wled.live);
    $('ctlDiscoveryRow').style.display = s.mqtt ? '' : 'none';
    $('ctlDiscovery').checked = s.discovery;

    const rssi = s.rssi;
    const level = rssi >= -60 ? 4 : rssi >= -67 ? 3 : rssi >= -75 ? 2 : 1;
    const items = [
      ['Firmware', s.version],
      ['Running for', duration(s.uptime) + ', last start: ' + s.reset.toLowerCase()],
      ['Time source', s.ntp ? (s.ntp_synced ? 'Internet (NTP)' : 'Waiting for the internet time') : 'Set by hand'],
      ['WiFi', [s.ssid + ', ' + rssi + ' dBm', h('span', { class: 'bars' },
        [1, 2, 3, 4].map((n) => h('s', { class: n <= level ? 'on' : '', style: 'height:' + (n * 2 + 3) + 'px' })))]],
      ['Address', s.ip + ' (' + s.mac + ')'],
      ['MQTT', s.mqtt ? (s.mqtt_connected ? 'Connected' : 'Not connected') : 'Turned off'],
      ['Free memory', Math.round(s.heap / 1024) + ' KB, lowest ' + Math.round(s.heap_min / 1024) + ' KB'],
      ['Temperature', s.temperature != null ? s.temperature.toFixed(1) + ' \u00b0C inside' : 'Not measured'],
      ['Light sensor', s.ldr + ' of 4095'],
    ];
    $('ctlDiag').replaceChildren(...items.flatMap(([k, v]) => [h('dt', {}, k), h('dd', {}, v)]));
  }

  async function refresh() {
    if (document.hidden) {
      return;
    }
    try {
      const response = await ask('state');
      if (response.ok) {
        render(await response.json());
        document.body.classList.remove('offline');
        $('ctlLink').textContent = 'Connected';
      }
    } catch (e) {
      document.body.classList.add('offline');
      $('ctlLink').textContent = 'No answer';
    }
  }

  // Each round starts after the previous one was answered.
  async function poll() {
    if (Date.now() - polledAt >= STATE_MS) {
      polledAt = Date.now();
      await refresh();
    }
    await loadFrame();
    setTimeout(poll, FRAME_MS);
  }

  document.addEventListener('DOMContentLoaded', () => {
    // Only on the configuration page itself.
    const form = document.querySelector('form');
    if (!form || !document.getElementById('iwcThingName')) {
      return;
    }
    const wrap = form.parentElement;
    // The network fieldset has no legend.
    const sys = document.getElementById('iwcSys');
    if (sys && !sys.querySelector(':scope > legend')) {
      sys.prepend(h('legend', {}, 'Network'));
    }
    const stage = h('div', { class: 'stage' },
      h('div', { class: 'top' }, h('h1', { id: 'ctlName' }, 'WordClock'), h('span', { class: 'link', id: 'ctlLink' }, 'Connecting')),
      buildFace(),
      h('div', { class: 'readout' },
        h('div', {}, h('div', { class: 'now', id: 'ctlNow' }, '--:--'), h('span', { class: 'mode', id: 'ctlMode' })),
        h('label', { class: 'power' }, 'Display',
          h('input', { type: 'checkbox', id: 'ctlOn', onchange: (e) => send('light/switch/set', e.target.checked ? 'ON' : 'OFF', e.target.checked ? 'Display on' : 'Display off') }),
          h('i', {}))));
    const consoleEl = buildConsole();
    wrap.prepend(h('div', { id: 'ctl' }, stage, consoleEl, h('div', { id: 'ctlToast', class: 'toast', role: 'status' })));
    // The settings form and the notes under it go to the last tab.
    const setup = consoleEl.querySelector('.pane[data-tab=setup]');
    const notes = Array.from(wrap.children).filter((el) => el.tagName === 'DIV' && el.id !== 'ctl');
    setup.append(form, h('div', { class: 'foot' }, notes));
    let tab = 'light';
    let lang = 0;
    try {
      tab = localStorage.getItem('wcTab') || tab;
      lang = +localStorage.getItem('wcLang') || 0;
    } catch (e) { }
    showTab(TABS.some((t) => t[0] === tab) ? tab : 'light');
    setLetters(lang);
    poll();
    setInterval(tickClock, 1000);
    document.addEventListener('visibilitychange', () => {
      refresh();
      loadFrame();
    });
  });
})();
