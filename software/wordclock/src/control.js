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
  // Colors of drawings and texts, in the order of the clock's palette. x is
  // the color of the letters, f is black.
  const PALETTE = ['ffffff', 'fbf305', 'ff6403', 'dd0907', 'f20884', '4700a5', '0000d3', '02abea',
    '1fb714', '006412', '562c05', '90713a', 'c0c0c0', '808080', '404040', '000000'];
  const INKS = ['White', 'Yellow', 'Orange', 'Red', 'Pink', 'Purple', 'Blue', 'Sky', 'Green', 'Dark green',
    'Brown', 'Tan', 'Light grey', 'Grey', 'Dark grey', 'Eraser'];
  // The letters are never fainter than this share of full brightness: below
  // it the LEDs are off.
  const DIMMEST = 0.2;
  const STATE_MS = 5000;
  const FRAME_MS = 1000;
  let state = null;
  let nightDirty = false;
  let letters = '';
  let clockSeconds = null;
  let clockAt = 0;
  let polledAt = 0;
  // The chosen color at full brightness, the brightness in percent and the
  // color last sent.
  let base = '#ffffff';
  let level = 100;
  let sentColor = '';
  let sentAt = 0;
  // What the LEDs show, and the connection that sends it.
  let frame = '';
  let live = null;
  let shown = [];
  // The drawing: 110 palette digits, or null when not drawing.
  let draft = null;
  let undo = [];
  let ink = '0';

  // The Italian face, and its letter with an apostrophe: the L of L'UNA.
  const ITALIAN = 3;
  const ITALIAN_APOSTROPHE = 13;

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

  // The LEDs give light in proportion to the value, a screen does not.
  const eye = (v) => 255 * Math.pow(v / 255, 1 / 2.6);
  const eyeColor = (hex) => 'rgb(' + hexToRgb('#' + hex).map((v) => Math.round(eye(v))).join(',') + ')';

  function scaled(hex, share) {
    return '#' + hexToRgb(hex).map((v) => two(Math.round(v * share).toString(16))).join('');
  }

  // Splits a color into the one at full brightness and its brightness.
  function setBase(hex) {
    const max = Math.max(...hexToRgb(hex));
    base = max ? scaled(hex, 255 / max) : '#ffffff';
    level = Math.max(1, Math.min(100, Math.round((max / 255 - DIMMEST) / (1 - DIMMEST) * 100)));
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
      clearTimeout(send.timer);
      send.timer = setTimeout(refresh, 400);
      if (!live) {
        setTimeout(loadFrame, 250);
      }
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

  // Calls fn with the newest value only, one call at a time, while a slider
  // moves or a finger draws.
  function newest(fn) {
    let next = null;
    let busy = false;
    return async function (value) {
      next = [value];
      if (busy) {
        return;
      }
      busy = true;
      while (next) {
        const args = next;
        next = null;
        await fn(...args);
        await new Promise((r) => setTimeout(r, 40));
      }
      busy = false;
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
    drawOn(face);
    // The slab leans a little towards the pointer.
    face.addEventListener('pointermove', (e) => {
      if (e.pointerType !== 'mouse' || face.classList.contains('drawing')) {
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

  // The name of the product, two of its letters lit like on the clock.
  function wordmark() {
    return h('span', { class: 'word', 'aria-label': 'sonole' }, 's', h('b', {}, 'o'), 'n', h('b', {}, 'o'), 'le');
  }

  // A clock that was given its own name shows that one.
  function showName(name) {
    const own = name && name !== 'WordClock' ? name : null;
    $('ctlName').replaceChildren(own || wordmark());
    document.title = own || 'sonole';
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
    Array.from($('ctlGrid').children).forEach((cell, i) => {
      cell.textContent = text[i];
      // L'UNA: the apostrophe shares the letter's LED.
      cell.classList.toggle('apostrophe', +lang === ITALIAN && i === ITALIAN_APOSTROPHE);
    });
  }

  // Paints a frame: 114 colors as hex, letters first, then the corners. The
  // fractions of the LED levels may follow, in the same order.
  function paintFrame(hex) {
    if (!shown.length) {
      shown = Array.from($('ctlGrid').children).concat(Array.from(document.querySelectorAll('.dot')))
        .map((cell) => ({ cell: cell, hex: '' }));
    }
    shown.forEach((led, i) => {
      const px = hex.substr(i * 6, 6);
      const part = hex.substr(684 + i * 6, 6) || '000000';
      if (px + part === led.hex) {
        return;
      }
      led.hex = px + part;
      const parts = hexToRgb('#' + part);
      const rgb = hexToRgb('#' + px).map((v, c) => eye(v + parts[c] / 256));
      const max = Math.max(...rgb);
      const on = max > eye(0.2);
      led.cell.classList.toggle('on', on);
      if (on) {
        // The faintest ones stay readable on a screen.
        const lift = Math.max(1, 80 / max);
        led.cell.style.setProperty('--px', 'rgb(' + rgb.map((v) => Math.round(v * lift)).join(',') + ')');
      }
    });
  }

  function gotFrame(hex) {
    if (hex.length === 684 || hex.length === 1368) {
      frame = hex;
      if (!draft) {
        paintFrame(hex);
      }
    }
  }

  // Follows the LEDs while the page is visible. When the clock has no room
  // for another page, poll() asks for a frame every second instead.
  function follow() {
    if (document.hidden) {
      if (live) {
        live.close();
        live = null;
      }
      return;
    }
    if (live) {
      return;
    }
    const source = new EventSource('live');
    live = source;
    source.onmessage = (e) => gotFrame(e.data);
    source.onerror = () => {
      if (source.readyState === EventSource.CLOSED && live === source) {
        live = null;
        setTimeout(follow, 15000);
      }
    };
  }

  async function loadFrame() {
    if (document.hidden) {
      return;
    }
    try {
      const response = await ask('frame');
      if (response.ok) {
        gotFrame(await response.text());
      }
    } catch (e) { }
  }

  function tickClock() {
    if (clockSeconds === null) {
      return;
    }
    const exact = clockSeconds + (Date.now() - clockAt) / 1000;
    const t = Math.floor(exact) % 86400;
    // Again right after the next second starts.
    clearTimeout(tickClock.timer);
    tickClock.timer = setTimeout(tickClock, 1010 - (exact % 1) * 1000);
    $('ctlNow').replaceChildren(two(Math.floor(t / 3600)) + ':' + two(Math.floor(t / 60) % 60),
      h('small', {}, two(t % 60)));
  }

  // ---- Panes ----

  // Shows the chosen color and brightness on their controls.
  function showColor() {
    const hue = hexToHue(base);
    if (hue !== null) {
      setValue('ctlHue', hue);
    }
    setValue('ctlColor', base);
    setValue('ctlLevel', level);
    $('ctlLevelValue').textContent = level + '%';
    $('ctlLevel').style.setProperty('--track', 'linear-gradient(90deg,' + scaled(base, DIMMEST) + ',' + base + ')');
    markWhite(base);
    document.querySelectorAll('.inks [data-ink=x]').forEach((b) => (b.style.background = base));
  }

  const sendColor = newest((hex) => send('light/color/set', hexToRgb(hex).join(',')));

  function pickColor(hex, percent) {
    base = hex;
    level = percent;
    sentColor = scaled(base, DIMMEST + (1 - DIMMEST) * (level - 1) / 99);
    sentAt = Date.now();
    setAccent(base);
    showColor();
    sendColor(sentColor);
  }

  function buildLight() {
    return [
      group('Color',
        h('input', {
          type: 'range', class: 'hue', id: 'ctlHue', min: 0, max: 359, 'aria-label': 'Hue',
          oninput: (e) => pickColor(hueToHex(+e.target.value), level),
        }),
        h('div', { class: 'row', style: 'margin-top:10px' },
          h('div', { class: 'whites' }, WHITES.map((hex) =>
            h('button', { type: 'button', 'data-hex': hex, title: hex, 'aria-label': 'White ' + hex, style: 'background:' + hex, onclick: () => pickColor(hex, level) }))),
          h('span', { style: 'flex:1' }),
          h('input', {
            type: 'color', id: 'ctlColor', title: 'Exact color', 'aria-label': 'Exact color',
            oninput: (e) => {
              const max = Math.max(...hexToRgb(e.target.value));
              pickColor(max ? scaled(e.target.value, 255 / max) : '#ffffff', level);
            },
          })),
        h('div', { class: 'row', style: 'margin-top:8px' },
          h('span', {}, 'Brightness'), h('span', { class: 'value', id: 'ctlLevelValue' })),
        h('input', {
          type: 'range', class: 'fat', id: 'ctlLevel', min: 1, max: 100, 'aria-label': 'Brightness',
          oninput: (e) => pickColor(base, +e.target.value),
        })),
      group('Effect', h('div', { class: 'seg', id: 'ctlEffects' })),
      group('Play an animation', h('div', { class: 'tiles', id: 'ctlAnimations' }),
        h('button', { type: 'button', class: 'quiet wide', onclick: () => send('light/animation/set', 'stop', 'Stopped') }, 'Stop the animation')),
      group('Get attention',
        h('div', { class: 'row' },
          h('input', { type: 'color', id: 'ctlFlashColor', value: '#ff3030', 'aria-label': 'Flash color' }),
          h('button', {
            type: 'button', class: 'quiet', style: 'flex:1',
            onclick: () => send('light/notify/set', JSON.stringify({ color: hexToRgb($('ctlFlashColor').value).join(','), count: 3 }), 'Flashed'),
          }, 'Flash 3 times'))),
    ];
  }

  // The palette as a row of buttons; pick gets the digit of the color.
  function inks(selected, digits, pick) {
    const row = h('div', { class: 'inks' }, digits.map((digit) => {
      const i = parseInt(digit, 16);
      const name = digit === 'x' ? 'Color of the letters' : INKS[i];
      return h('button', {
        type: 'button', 'data-ink': digit, title: name, 'aria-label': name, class: digit === selected ? 'sel' : '',
        style: digit === 'x' ? '' : 'background:' + eyeColor(PALETTE[i]),
        onclick: (e) => {
          row.querySelectorAll('button').forEach((b) => b.classList.toggle('sel', b === e.currentTarget));
          pick(digit);
        },
      });
    }));
    return row;
  }

  // ---- Drawing on the face ----

  const sendDrawing = newest((digits) => send('light/matrix/set', digits));

  function showDraft() {
    paintFrame(draft.map((d) => d === 'x' ? sentColor.substring(1) || state.color.substring(1).toLowerCase() : PALETTE[parseInt(d, 16)]).join('') + '0'.repeat(24));
    $('ctlUndo').disabled = !undo.length;
  }

  function changeDrawing(change) {
    undo.push(draft.slice());
    undo = undo.slice(-30);
    change();
    showDraft();
    sendDrawing(draft.join(''));
  }

  // Starts from the drawing on the clock, or from an empty face.
  function startDrawing() {
    if (!state || !state.on) {
      toast('Turn the display on to draw', true);
      return false;
    }
    if (!draft) {
      draft = Array.from({ length: 110 }, (_, i) => {
        const px = frame.substr(i * 6, 6);
        const digit = PALETTE.indexOf(px);
        return state.mode !== 'matrix' || !px ? 'f' : digit < 0 ? 'x' : digit.toString(16);
      });
      undo = [];
    }
    return true;
  }

  function showDrawing(on) {
    $('ctlFace').classList.toggle('drawing', on);
    if (!on && draft) {
      // Back to what the clock really shows.
      draft = null;
      paintFrame(frame);
    }
    if (on) {
      $('ctlUndo').disabled = true;
      $('ctlFace').style.setProperty('--rx', '0deg');
      $('ctlFace').style.setProperty('--ry', '0deg');
    }
  }

  function drawOn(face) {
    let last = null;
    let digit = ink;
    const cellAt = (e) => {
      const r = $('ctlGrid').getBoundingClientRect();
      const x = Math.floor((e.clientX - r.left) / r.width * 11);
      const y = Math.floor((e.clientY - r.top) / r.height * 10);
      return x >= 0 && x < 11 && y >= 0 && y < 10 ? [x, y] : null;
    };
    face.addEventListener('pointerdown', (e) => {
      const cell = cellAt(e);
      if (!face.classList.contains('drawing') || e.button || !cell || !startDrawing()) {
        return;
      }
      e.preventDefault();
      face.setPointerCapture(e.pointerId);
      const i = cell[1] * 11 + cell[0];
      // Drawing again over the same color erases it.
      digit = draft[i] === ink ? 'f' : ink;
      last = cell;
      changeDrawing(() => (draft[i] = digit));
    });
    face.addEventListener('pointermove', (e) => {
      const cell = last && draft && cellAt(e);
      if (!cell || (cell[0] === last[0] && cell[1] === last[1])) {
        return;
      }
      // Fill the letters a fast finger skipped.
      const steps = Math.max(Math.abs(cell[0] - last[0]), Math.abs(cell[1] - last[1]));
      for (let s = 1; s <= steps; s++) {
        const x = Math.round(last[0] + (cell[0] - last[0]) * s / steps);
        const y = Math.round(last[1] + (cell[1] - last[1]) * s / steps);
        draft[y * 11 + x] = digit;
      }
      last = cell;
      showDraft();
      sendDrawing(draft.join(''));
    });
    ['pointerup', 'pointercancel'].forEach((type) => face.addEventListener(type, () => (last = null)));
  }

  function buildDraw() {
    return [
      group('Draw on the letters',
        h('p', { class: 'hint', style: 'margin:0 0 14px' }, 'Pick a color, then tap or drag on the clock face. The clock follows as you draw.'),
        inks(ink, 'x0123456789abcdef'.split(''), (digit) => (ink = digit)),
        h('div', { class: 'row', style: 'margin-top:14px' },
          h('button', {
            type: 'button', class: 'quiet', id: 'ctlUndo', style: 'flex:1', disabled: true,
            onclick: () => {
              if (draft && undo.length) {
                draft = undo.pop();
                showDraft();
                sendDrawing(draft.join(''));
              }
            },
          }, 'Undo'),
          h('button', {
            type: 'button', class: 'quiet', style: 'flex:1',
            onclick: () => startDrawing() && changeDrawing(() => draft.fill('f')),
          }, 'Clear')),
        h('button', {
          type: 'button', class: 'wide',
          onclick: () => {
            draft = null;
            undo = [];
            $('ctlUndo').disabled = true;
            send('light/matrix/unset', '', 'Back to the time');
          },
        }, 'Back to the time'),
        h('p', { class: 'hint' }, 'The drawing stays on the clock until you go back to the time.')),
    ];
  }

  // ---- Scrolling text ----

  function buildText() {
    const saved = { speed: 60, color: 'x', rtl: false };
    try {
      Object.assign(saved, JSON.parse(localStorage.getItem('wcText') || '{}'));
    } catch (e) { }
    // Slider from slow to fast: time per step, in ms, in even ratios.
    const delay = () => Math.round(400 * Math.pow(0.1, saved.speed / 100));
    // The clock only knows plain letters.
    const plain = () => $('ctlText').value.normalize('NFD').replace(/[\u0300-\u036f]/g, '')
      .replace(/[\u2018\u2019]/g, "'").replace(/[^\x20-\x7e]/g, '').trim();
    const update = () => {
      const text = plain();
      const seconds = (text.length * 6 + 12) * delay() / 1000;
      $('ctlTextTime').textContent = text ? 'Takes about ' + (seconds < 90 ? Math.round(seconds) + ' s' : Math.round(seconds / 60) + ' min') : '';
      try {
        localStorage.setItem('wcText', JSON.stringify(saved));
      } catch (e) { }
    };
    const scroll = () => {
      const text = plain();
      if (!text) {
        toast('Write a text first', true);
      } else if (!state || !state.on) {
        toast('Turn the display on to scroll a text', true);
      } else if (state.mode === 'text') {
        toast('Wait for the end of the text, or stop it', true);
      } else {
        send('light/text/set', JSON.stringify({ text: text, delay: delay(), color: saved.color, rtl: saved.rtl ? 1 : 0 }), 'Scrolling');
      }
    };
    const direction = (rtl, label) => h('button', {
      type: 'button', class: saved.rtl === rtl ? 'sel' : '',
      onclick: (e) => {
        saved.rtl = rtl;
        e.currentTarget.parentElement.querySelectorAll('button').forEach((b) => b.classList.toggle('sel', b === e.currentTarget));
        update();
      },
    }, label);
    return [
      group('Scroll a text',
        h('input', {
          type: 'text', id: 'ctlText', maxlength: 199, placeholder: 'What should it say?', 'aria-label': 'Text to scroll',
          oninput: update, onkeydown: (e) => e.key === 'Enter' && scroll(),
        }),
        h('div', { class: 'row', style: 'margin-top:12px' },
          h('span', {}, 'Speed'), h('span', { class: 'hint', style: 'margin:0', id: 'ctlTextTime' })),
        h('div', { class: 'ends' }, h('span', {}, 'Slow'),
          h('input', {
            type: 'range', id: 'ctlTextSpeed', min: 0, max: 100, value: saved.speed, 'aria-label': 'Speed of the text',
            oninput: (e) => {
              saved.speed = +e.target.value;
              update();
            },
          }), h('span', {}, 'Fast')),
        h('label', {}, 'Color'),
        inks(saved.color, 'x0123456789abc'.split(''), (digit) => {
          saved.color = digit;
          update();
        }),
        h('label', {}, 'Moves'),
        h('div', { class: 'seg plain' }, direction(false, 'To the left'), direction(true, 'To the right')),
        h('div', { class: 'row', style: 'margin-top:16px' },
          h('button', { type: 'button', style: 'flex:1', onclick: scroll }, 'Scroll'),
          h('button', {
            type: 'button', class: 'quiet',
            onclick: () => state && state.mode === 'text' && send('light/matrix/unset', '', 'Stopped'),
          }, 'Stop'))),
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
    ['draw', 'Draw', buildDraw],
    ['text', 'Text', buildText],
    ['night', 'Night', buildNight],
    ['system', 'System', () => buildSystem().concat(buildStream())],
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
    showDrawing(key === 'draw');
  }

  function buildConsole() {
    const tabs = h('div', { class: 'tabs', role: 'tablist' }, h('span', { class: 'mark' }),
      TABS.map(([key, label]) => h('button', {
        type: 'button', role: 'tab', 'data-tab': key, onclick: () => showTab(key),
      }, label)));
    const panes = TABS.map(([key, , build]) => h('section', { class: 'pane', 'data-tab': key, role: 'tabpanel' }, build()));
    return h('div', { class: 'console', style: '--n:' + TABS.length }, tabs, panes);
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

    showName(s.name);
    setLetters(s.lang);
    const hms = s.time.substring(11, 19).split(':').map(Number);
    const seconds = hms[0] * 3600 + hms[1] * 60 + (hms[2] || 0);
    // The clock tells whole seconds: only correct a real difference, or the
    // seconds would jump back and forth.
    const off = clockSeconds === null ? 9 : clockSeconds + (Date.now() - clockAt) / 1000 - seconds;
    if (off < -0.2 || off > 1.4) {
      clockSeconds = seconds;
      clockAt = Date.now();
    }
    tickClock();
    $('ctlMode').textContent = s.on ? MODES[s.mode] || s.mode : 'Display off';
    $('ctlOn').checked = s.on;

    const color = s.color.toLowerCase();
    // Right after a change the state may still be the old one. The color sent
    // from here comes back rounded: keep the exact one.
    if (color !== sentColor && Date.now() - sentAt > 1500) {
      setBase(color);
      sentColor = '';
    }
    showColor();
    setAccent(s.on ? base : '#5b667c');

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
    if (!live) {
      await loadFrame();
    }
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
      h('div', { class: 'top' }, h('img', { class: 'mark', src: 'logo.svg', alt: '' }), h('h1', { id: 'ctlName' }, wordmark()), h('span', { class: 'link', id: 'ctlLink' }, 'Connecting')),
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
    follow();
    poll();
    document.addEventListener('visibilitychange', () => {
      follow();
      refresh();
    });
  });
})();
