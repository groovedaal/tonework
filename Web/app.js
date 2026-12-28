{
const $ = i => document.getElementById(i), ix = {}; DEFS.forEach((d, i) => ix[d.id] = i);
const el = (t, p = {}, ...h) => { const e = Object.assign(document.createElement(t), p); e.append(...h); return e; };
const clamp = (v, a, b) => Math.min(b, Math.max(a, v));
// The canvases take their colours from finish.css
const colour = n => getComputedStyle(document.documentElement).getPropertyValue('--' + n).trim();
const [INK, SCREEN, PALE, LIT, ON_LIT, HOVER] = ['ink', 'screen', 'screen-ink', 'lit', 'on-lit', 'hover'].map(colour);
// Knobs, waveforms and lit edges are printed in dots over the page. Without WebGL2 it prints nothing, and plain shapes stay in their place.
const presses = [...document.querySelectorAll('.gd')].map(Halftone), print = () => presses.forEach(p => p.update()), printed = () => $('panel').classList.contains('printed');
const MODES = ['Sample', 'Multi', 'Kit', 'Grain'];
const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'], noteName = n => NOTE_NAMES[n % 12] + (Math.floor(n / 12) - 2);
// One basic shape per source: a disc, a stack of bars, four squares, a field of dots
const each = (n, f) => Array.from({ length: n }, (_, i) => f(i)).join(''), SHAPES = ['<circle cx="8" cy="8" r="8"/>', each(3, i => `<path d="M${i * 5.8} ${(2 - i) * 4}h4.5V16h-4.5z"/>`), each(4, i => `<path d="M${i % 2 * 9} ${(i >> 1) * 9}h7v7h-7z"/>`), each(9, i => `<circle cx="${2 + i % 3 * 6}" cy="${2 + (i / 3 | 0) * 6}" r="2"/>`)];
const PADS = ix.p1lev, NPAD = ix.p2lev - ix.p1lev;
const generating = () => V[ix.gen] > 0, rhythmMade = () => V[ix.gen] === 2 || V[ix.gen] === 4;
const emptyStep = () => ({ n: [], v: 100, c: 0, r: 1, len: .8, m: 0, l: [] });

const V = new Float32Array(DEFS.map(d => d.def)); V[ix.gain] = 0;
let steps = Array.from({ length: 64 }, emptyStep), preset = 15, tab = 0, page = 0, sel = -1, editMode = false, pad = 0, octave = 3, playing = false, heldKeys = 0;
let bank = { 0: [], 1: [], 2: Array(8).fill(null), name: ['', '', ''], idx: [0, 0, 0] }, info = new Float32Array(64).fill(-1), notice = '';
const mode = () => V[ix.mode] | 0, kind = m => m === 3 ? 0 : m, lockable = p => sel >= 0 && DEFS[p].lock;

// ---------- Audio
const bytes = Uint8Array.from(atob(ENGINE), c => c.charCodeAt(0)).buffer;
let ctx, port = null, queue = [];
const send = m => port ? port(m) : 'n play wheel'.includes(m.t) && queue.push(m);
const url = () => URL.createObjectURL(new Blob(['(' + core + ')()'], { type: 'text/javascript' }));
async function startAudio() {
  if (ctx) { if (ctx.state !== 'running') ctx.resume(); return; }
  if (navigator.audioSession) try { navigator.audioSession.type = 'playback'; } catch { }
  ctx = new (window.AudioContext || webkitAudioContext)({ latencyHint: 'interactive' }); ctx.resume();
  ctx.onstatechange = () => $('enable').hidden = ctx.state === 'running';
  let m;
  try {
    const u = url(); await ctx.audioWorklet.addModule(u);
    const w = new AudioWorkletNode(ctx, 'tonework', { numberOfInputs: 0, outputChannelCount: [2], processorOptions: { bytes } });
    w.port.onmessage = e => Array.isArray(e.data) ? hear(e.data) : info = e.data; w.connect(ctx.destination); m = x => w.port.postMessage(x, x.t === 'bank' ? x.samples.flatMap(s => s.levels.flat().map(d => d.buffer)) : []);
  } catch (x) {
    // No AudioWorklet: more latency, but it plays
    const k = core().engine(bytes, ctx.sampleRate), s = ctx.createScriptProcessor(1024, 0, 2);
    s.onaudioprocess = e => { const [l, r] = k.block(1024); e.outputBuffer.getChannelData(0).set(l); e.outputBuffer.getChannelData(1).set(r); info = k.info(); const h = k.heard(); if (h) hear(h); };
    s.connect(ctx.destination); window.__sp = s; m = k.msg;
  }
  m({ t: 'p', v: V }); m({ t: 'steps', l: wireSteps() });
  port = m; bank[0].forEach(s => handOver(0, [s])); if (bank[1].length) handOver(1, bank[1]);
  bank[2].forEach((s, i) => s && handOver(2, [s], i));
  queue.forEach(m); queue = [];
  $('enable').hidden = ctx.state === 'running';
}
// On iOS only touch end and click count as a gesture
for (const t of ['touchend', 'click', 'keydown']) addEventListener(t, () => startAudio(), { passive: true });
let heard = null;
const hear = l => { heard = l; drawSteps(); }, shownSteps = () => generating() && heard ? heard : steps;
const wireSteps = () => steps.map(s => ({ ...s, l: s.l }));

// ---------- Samples
let worker, pending = {}, nextId = 0, localShop;
try {
  worker = new Worker(url()); worker.postMessage({ bytes });
  worker.onmessage = e => { const p = pending[e.data.id]; delete pending[e.data.id]; e.data.error ? p[1](e.data.error) : p[0](e.data.r); };
  worker.onerror = () => { worker = null; for (const p of Object.values(pending)) p[0](runLocally(p[2])); pending = {}; };
} catch { worker = null; }
const runLocally = m => (localShop ||= core().workshop(bytes))(m);
const prepare = m => worker ? new Promise((a, b) => { m.id = ++nextId; pending[nextId] = [a, b, m]; worker.postMessage(m); }) : Promise.resolve(runLocally(m));
const peaks = s => {
  if (s.peaks) return s.peaks;
  const d = s.levels[0][0], n = s.inf[0], w = 560, up = new Float32Array(w), dn = new Float32Array(w);
  for (let x = 0; x < w; x++) { let a = 0, b = 0; for (let i = (x * n / w | 0) + 4, e = ((x + 1) * n / w | 0) + 4; i < e; i++) { const v = d[i]; if (v > a) a = v; if (v < b) b = v; } up[x] = a; dn[x] = -b; }
  return s.peaks = [up, dn];
};
// A piano takes over 100 MB decoded: the engine gets the only copy, the page keeps the outline
function handOver(c, ms, p = 0) {
  ms = ms.filter(s => s.levels); if (!port || !ms.length) return; ms.forEach(peaks);
  port({ t: 'bank', kind: c === 1 ? 2 : c === 2 ? 1 : 0, pad: p, samples: ms.map(s => ({ inf: s.inf, levels: s.levels })) }); ms.forEach(s => s.levels = null);
}
function install(c, ms, name, p = 0) {
  if (c === 2) ms.forEach((s, i) => bank[2][(p + i) % 8] = s); else bank[c] = ms;
  bank.name[c] = name;
  handOver(c, ms, p);
  drawKeys(); drawHeader(); dirty = true;
}
const scripts = {}, requested = {}; window.SOUNDS = {};
const download = id => scripts[id] ||= new Promise((ok, no) => document.head.append(el('script', { src: `sounds/${id}.js`, onload: ok, onerror: () => { delete scripts[id]; no(); } })));
async function factory(c, i) {
  bank.idx[c] = i; if (requested[c] === i) return false; requested[c] = i; const id = SOUND_IDS[c][i]; notify('Loading ' + FACTORY[c][i], null, true);
  try {
    await download(id); const ms = await prepare({ type: 'factory', mode: c, index: i, sound: id, pack: Uint8Array.from(atob(SOUNDS[id]), x => x.charCodeAt(0)) });
    if (requested[c] !== i) return false; delete requested[c]; notify(''); if (bank.idx[c] !== i) return false; install(c, ms, FACTORY[c][i]); return true;
  } catch (x) { console.error(x); if (requested[c] === i) { delete requested[c]; notify('Could not load ' + FACTORY[c][i], () => factory(c, i), true, 'Try again'); } return false; }
}
function applyLoop(s) {  // same as the plugin when loading a looped sample
  setValue(ix.start, 0); setValue(ix.end, 1); const [n, , , a, b] = s.inf;
  if (a >= 0 && b > a && b <= n) { setValue(ix.lstart, a / n); setValue(ix.end, b / n); setValue(ix.loop, 1); setValue(ix.xfade, 0); } else setValue(ix.loop, 0);
}
async function loadFiles(files) {
  files = [...files].filter(f => /^audio|^$/.test(f.type) || /\.(wav|aiff?|mp3|m4a|flac|ogg)$/i.test(f.name)); if (!files.length) return notify('No readable audio there');
  await startAudio(); const c = kind(mode()); delete requested[c]; files = files.slice(0, c === 1 ? 64 : c === 2 ? 8 : 1); notify('Preparing ' + (files.length > 1 ? files.length + ' files' : files[0].name));
  const ar = []; let failed = 0;
  for (const f of files) try { const b = await ctx.decodeAudioData(await f.arrayBuffer()); ar.push({ name: f.name.replace(/\.[^.]+$/, ''), l: b.getChannelData(0), r: b.numberOfChannels > 1 ? b.getChannelData(1) : null, sr: b.sampleRate }); } catch { failed++; }
  if (!ar.length) return notify('This browser can\'t read that audio');
  const ms = await prepare({ type: 'user', files: ar }); bank.idx[c] = -1;
  install(c, ms, c === 1 ? 'Your multisample' : c === 2 ? 'Your kit' : ms[0].name, c === 2 ? pad : 0); if (c === 0) { applyLoop(ms[0]); updateAll(); }
  notify(failed ? failed + ' files could not be read' : 'Done, now playing your audio');
}

// ---------- Values
const toNorm = (d, v) => { const x = clamp((v - d.lo) / (d.hi - d.lo), 0, 1), m = (d.mid - d.lo) / (d.hi - d.lo); return d.k === 0 && m > 0 && m < 1 ? x ** (Math.log(.5) / Math.log(m)) : x; };
const fromNorm = (d, n) => { n = clamp(n, 0, 1); const m = (d.mid - d.lo) / (d.hi - d.lo); const x = d.lo + (d.hi - d.lo) * (d.k === 0 && m > 0 && m < 1 ? n ** (Math.log(m) / Math.log(.5)) : n); return d.k === 0 ? x : Math.round(x); };
const fx = p => p >= ix.f1a && p <= ix.f1d ? [V[ix.f1t] | 0, p - ix.f1a] : p >= ix.f2a && p <= ix.f2d ? [V[ix.f2t] | 0, p - ix.f2a] : null;
const labelOf = p => { const f = fx(p); return f ? FXL[f[0]][f[1]] : DEFS[p].s; };
function readText(p, v) {
  const d = DEFS[p], u = d.u, f = fx(p); if (d.c) return d.c[Math.round(v)];
  if (f && f[1] === 0) { if (f[0] === 11) return ['1/32', '1/16T', '1/16', '1/8T', '1/16.', '1/8', '1/4T', '1/8.', '1/4'][v * 8.99 | 0]; if (f[0] === 14) return Math.round((v * 2 - 1) * 12) + ' st'; if (f[0] === 5) { const b = v * 2 - 1; return Math.round(b * Math.abs(b) * 2000) + ' Hz'; } }
  if (d.k === 1) return Math.round(v) + (u ? ' ' + u : '');
  const c = Math.round(Math.abs(v) * 100);
  switch (u) {
    case '%': return Math.round(v * 100) + ' %'; case 'dB': return v <= -59.9 ? '-inf dB' : v.toFixed(1) + ' dB'; case 'Hz': return v >= 1000 ? (v / 1000).toFixed(v >= 1e4 ? 1 : 2) + ' kHz' : v.toFixed(v < 10 ? 2 : 0) + ' Hz';
    case 's': return v < 1 ? (v * 1000).toFixed(v < .01 ? 1 : 0) + ' ms' : v.toFixed(2) + ' s'; case 'decay': return v >= 5.95 ? 'Full' : v < 1 ? Math.round(v * 1000) + ' ms' : v.toFixed(2) + ' s';
    case 'pan': return c ? c + (v < 0 ? ' L' : ' R') : 'Center'; case 'morph': return v < .02 ? 'Low pass' : v > .98 ? 'High pass' : Math.abs(v - .5) < .02 ? 'Band pass' : c + ' %'; case 'lphp': return c ? c + (v < 0 ? ' LP' : ' HP') : 'Open';
  }
  return v.toFixed(u === 'x' ? 2 : 1) + (u ? ' ' + u : '');
}
const lockOf = p => lockable(p) ? steps[sel].l.find(x => x[0] === p) : null, shown = p => lockOf(p)?.[1] ?? V[p];
function setValue(p, v) { V[p] = v; send({ t: 'v', i: p, v }); save(); }
function writeValue(p, v) {
  if (!lockable(p)) { setValue(p, v); if (p === ix.mode) modeChanged(); if (p === ix.f1t || p === ix.f2t) rebuild(); if (p === ix.slen) drawSteps(); if (p === ix.gen) { heard = null; drawSteps(); updateAll(); } return; }
  const b = lockOf(p); if (b) b[1] = v; else if (steps[sel].l.length < 12) steps[sel].l.push([p, v]); else return notify('This step already has 12 locked controls');
  patternChanged();
}
const resetValue = p => { if (lockable(p)) { steps[sel].l = steps[sel].l.filter(x => x[0] !== p); patternChanged(); } else writeValue(p, DEFS[p].def); };
const patternChanged = () => { send({ t: 'steps', l: wireSteps() }); drawSteps(); save(); };

// ---------- Controls
const DOTS = 21, dotAt = i => { const t = -2.4 + 4.8 * i / (DOTS - 1); return [1, 2].map(k => { const r = k > 1 ? 27.5 : 23; return `x${k}="${(28 + r * Math.sin(t)).toFixed(1)}" y${k}="${(28 - r * Math.cos(t)).toFixed(1)}"`; }).join(' '); };
let live = [];
function wheel({ name, read, onPick, norm, value, format, reset, bipolar = 0, locked = () => false }) {
  const box = el('div', { className: 'm' }), b = el('b'), i = el('i'), dial = el('div', { className: 'dial', innerHTML: `<svg viewBox="0 0 56 56">${each(DOTS, i => `<line ${dotAt(i)}/>`)}</svg><s></s><span><u></u></span>` });
  const marks = [...dial.querySelectorAll('line')], t = dial.querySelector('span'); Object.entries({ role: 'slider', tabindex: 0, 'aria-valuemin': 0, 'aria-valuemax': 100 }).forEach(([k, v]) => dial.setAttribute(k, v));
  box.append(dial, i, b); let ult;
  const update = () => {
    const v = read(), lk = locked(), n = norm(v), s = format(v), k = s + n + lk + name() + sel; if (k === ult) return; ult = k;
    const lo = Math.min(n, bipolar) - .01, hi = Math.max(n, bipolar) + .01; marks.forEach((m, i) => m.setAttribute('class', i / (DOTS - 1) >= lo && i / (DOTS - 1) <= hi ? 'on' : ''));
    dial.gdTurn = (-2.4 + n * 4.8) * 57.2958; t.style.transform = `rotate(${dial.gdTurn}deg)`; dial.classList.toggle('gd-knob', !lk); print();
    b.textContent = s; i.textContent = name().toUpperCase(); box.classList.toggle('lk', lk); dial.setAttribute('aria-label', name()); dial.setAttribute('aria-valuenow', Math.round(n * 100)); dial.setAttribute('aria-valuetext', s);
  };
  let y0, x0, n0, moved, lastTap = 0; const moveTo = n => { onPick(value(clamp(n, 0, 1))); update(); };
  dial.onpointerdown = e => { dial.setPointerCapture(e.pointerId); x0 = e.clientX; y0 = e.clientY; n0 = norm(read()); moved = false; };
  dial.onpointermove = e => { if (!dial.hasPointerCapture(e.pointerId)) return; const d = (e.clientX - x0) - (e.clientY - y0); if (!moved && Math.abs(d) < 4) return; moved = true; moveTo(n0 + d / (e.shiftKey ? 1000 : 190)); };
  dial.onpointerup = () => { if (moved) return; const h = performance.now(); if (h - lastTap < 350) { reset(); update(); lastTap = 0; } else lastTap = h; };
  dial.onkeydown = e => { const d = { ArrowUp: .02, ArrowRight: .02, ArrowDown: -.02, ArrowLeft: -.02 }[e.key]; if (!d) return; e.preventDefault(); const v = read(); let n = norm(v) + d; for (let k = 0; k < 50 && value(n) === v && n > 0 && n < 1; k++) n += d; moveTo(n); };
  dial.addEventListener('wheel', e => { e.preventDefault(); moveTo(norm(read()) - e.deltaY * .0008); }, { passive: false });
  box.update = update; update(); return box;
}
function choice(name, options, read, onPick, locked = () => false) {
  const s = el('select', { className: 'cap gd-button', ariaLabel: name() }), wide = options.some(o => o.length > 9) ? ' wide' : '', box = el('div', { className: 'm' + wide }, s, el('i', { textContent: name().toUpperCase() }));
  options.forEach((o, i) => s.append(el('option', { value: i, textContent: o }))); s.onchange = () => { onPick(+s.value); box.update(); };
  box.update = () => { s.value = Math.round(read()); box.classList.toggle('lk', locked()); }; box.update(); return box;
}
function control(p) {
  const d = DEFS[p], lk = () => !!lockOf(p); let c;
  if (d.k === 2) c = choice(() => d.s, d.c, () => shown(p), v => writeValue(p, v), lk);
  else if (d.k === 3) { const b = el('button', { className: 'cap gd-button' }); c = el('div', { className: 'm' }, b, el('i', { textContent: d.s.toUpperCase() })); b.onclick = () => { writeValue(p, shown(p) > .5 ? 0 : 1); c.update(); }; c.update = () => { b.textContent = shown(p) > .5 ? 'On' : 'Off'; b.ariaPressed = shown(p) > .5; b.ariaLabel = d.n; c.classList.toggle('lk', lk()); }; c.update(); }
  else c = wheel({ name: () => labelOf(p), read: () => shown(p), onPick: v => writeValue(p, v), norm: v => toNorm(d, v), value: n => fromNorm(d, n), format: v => readText(p, v), reset: () => resetValue(p), bipolar: d.lo < 0 && d.u !== 'dB' ? toNorm(d, 0) : 0, locked: lk });
  if (!d.lock) c.classList.add('free'); live.push(c); return c;
}
const G = s => s.split(' ').map(x => ix[x]);
function groups() {
  const m = mode();
  if (tab === 0) return [
    m === 2 ? ['Pad ' + (pad + 1), 5, Array.from({ length: NPAD }, (_, i) => PADS + pad * NPAD + i)] : m === 3 ? ['Grain', 6, G('gpos gscan gsize gdens gspray gshape gpitch gwidth grev tune drive drvpos')] : m === 1 ? ['Multi', 6, G('tune fine start loop rev drive drvpos')] : ['Sample', 6, G('tune fine start end rev drive loop lstart xfade glide bend drvpos')],
    ['Filter', 5, G('cut res morph base slope fenv fa fd fs fr')], m === 2 ? ['Output', 5, G('level pan vela drift tune fine drive drvpos')] : ['Amp', 5, G('aa ad as ar level pan vela drift poly ' + (m === 0 ? 'velf' : 'glide'))], ['Master', 1, G('warm gain')]];
  if (tab === 1) return [['LFO 1', 4, G('l1wave l1rate l1dep l1dest l1sync l1trig l1ph l1fade')], ['LFO 2', 4, G('l2wave l2rate l2dep l2dest l2sync l2trig l2ph l2fade')], ['Envelope', 3, G('ma md ms mr mdep mdest')], ['Expression', 3, G('keyt velf wdep wdest')]];
  if (tab === 2) return [['Insert 1', 3, G('f1t f1a f1b f1m f1c f1d')], ['Insert 2', 3, G('f2t f2a f2b f2m f2c f2d')], ['Effects LFO 1', 3, G('x1wave x1rate x1dep x1sync x1dest')], ['Effects LFO 2', 3, G('x2wave x2rate x2dep x2sync x2dest')]];
  if (tab === 4) return [['Generator', 4, G('gen gnden gnchg gnseed')], ['Scale', 3, G('gnroot gnscale gnrange')]];
  return [['Sends', 3, G('scho sdly srev')], ['Chorus', 2, G('crate cdepth')], ['Delay', 3, G('dtime dfb dtone dping drev')], ['Reverb', 3, G('rsize rdamp rpre')], ['Arpeggiator', 4, G('arp arate arange agate')]];
}
function rebuild() { live = []; $('controls').replaceChildren(...groups().map(([t, c, ps]) => { const s = el('section', {}, el('h2', { textContent: t.toUpperCase() }), el('div', { className: 'grid' }, ...ps.map(control))); s.style.setProperty('--c', c); return s; })); if (tab === 4) $('controls').append(patternPanel()); drawBar(); }
const GEN_HELP = [() => 'Choose what to generate, or press New idea to do it all.', kit => (kit ? 'Keeps your rhythm and moves it to other pads.' : 'Keeps your rhythm and writes the melody, in the scale.') + ' With an empty pattern it makes the rhythm too.', kit => kit ? 'Plays the eight pads, each one in its usual places of the bar.' : 'Writes the rhythm and keeps your notes.', () => 'Keeps your pattern and varies accents, repeats, lengths, timing, cutoff, pan and delay.', () => 'Rhythm, notes and variations at once.'];
function patternPanel() {
  const help = el('p'), write = el('button', { className: 'cap gd-button', textContent: 'Write to pattern', onclick: writeGenerated }), box = el('section', { className: 'panel' }, el('h2', { textContent: 'PATTERN' }), el('div', { className: 'row' }, el('button', { className: 'cap gd-button', textContent: 'New idea', onclick: newIdea }), write), help, el('p', { textContent: 'Change sets how many steps are new on each pass: at 0 % the pattern stays, at 100 % it never repeats. The same seed always plays the same.' }));
  box.style.setProperty('--c', 4); box.update = () => { help.textContent = GEN_HELP[V[ix.gen] | 0](mode() === 2); write.disabled = !generating(); }; box.update(); live.push(box); return box;
}
function newIdea() { if (!generating()) setValue(ix.gen, 4); setValue(ix.gnseed, 1 + (V[ix.gnseed] + 6 + Math.floor(Math.random() * 980)) % 999); updateAll(); if (!playing) play(); }
function writeGenerated() {
  if (!heard) return notify('Press Play first, so there is something to write'); const before = steps, was = V[ix.gen];
  steps = heard.map(s => ({ ...s, n: [...s.n], l: s.l.map(x => [...x]) })); setValue(ix.gen, 0); heard = null; patternChanged(); updateAll();
  notify('Written to the pattern. Every step is yours to edit.', () => { steps = before; setValue(ix.gen, was); patternChanged(); updateAll(); notify(''); });
}
const canEdit = () => !rhythmMade() || (notify('The rhythm is being generated. Write it to the pattern to edit it.', writeGenerated, false, 'Write'), false);
function drawBar() { print();
  $('controls').classList.toggle('ed', sel >= 0); const b = $('bar');
  if (sel < 0) {
    const pg = el('div', { className: 'seg pages' }, ...[0, 1, 2, 3].map(i => el('button', { className: 'cap gd-button', textContent: i * 16 + 1 + '-' + (i * 16 + 16), ariaPressed: i === page, onclick: () => { page = i; drawBar(); drawSteps(); } })));
    const ed = el('button', { className: 'cap gd-button', textContent: 'Edit', ariaPressed: editMode, onclick: () => { editMode = !editMode; drawBar(); } }), va = el('button', { className: 'cap gd-button', textContent: 'Clear', onclick: () => { backup = steps; steps = Array.from({ length: 64 }, emptyStep); patternChanged(); notify('Pattern cleared', () => { steps = backup; patternChanged(); notify(''); }); } });
    b.replaceChildren(...G('bpm slen srate swing').map(control), pg, ed, va); return;
  }
  const s = () => steps[sel] || emptyStep(), c = (k, lo, hi, name, format, reset, ent) => { const r = wheel({ name: () => name, read: () => s()[k], onPick: v => { if (sel < 0) return; s()[k] = ent ? Math.round(v) : v; patternChanged(); }, norm: v => (v - lo) / (hi - lo), value: n => ent ? Math.round(lo + n * (hi - lo)) : lo + n * (hi - lo), format, reset: () => { s()[k] = reset; patternChanged(); }, bipolar: lo < 0 ? .5 : 0 }); live.push(r); return r; };
  const cond = choice(() => 'Condition', CONDS, () => s().c, v => { s().c = v; patternChanged(); });
  b.replaceChildren(el('b', { textContent: 'STEP ' + (sel + 1), className: 'which' }), c('v', 1, 127, 'Velocity', v => '' + v, 100, 1), c('len', .05, 8, 'Length', v => v.toFixed(2), .8), c('r', 1, 8, 'Retrigs', v => 'x' + v, 1, 1), c('m', -.45, .45, 'Microtiming', v => Math.round(v * 100) + ' %', 0), cond,
    el('button', { className: 'cap gd-button', textContent: 'Clear locks', onclick: () => { s().l = []; patternChanged(); rebuild(); } }), el('button', { className: 'cap gd-button', textContent: 'Done', ariaPressed: true, onclick: () => selectStep(-1) }));
}
let backup, noticeTimer;
function notify(t, act, stay, label) { notice = t; clearTimeout(noticeTimer); if (t && !stay) noticeTimer = setTimeout(() => { notice = ''; showNotice(); }, act ? 8000 : 4000); showNotice(act, label); }
function showNotice(d, label = 'Undo') { const a = $('notice'); a.textContent = notice || (sel >= 0 ? 'Move a control to change it only on this step.' + (mode() === 2 ? '' : ' Play a key to change the note.') : ''); if (d) a.append(' ', el('button', { className: 'cap gd-button', textContent: label, onclick: d })); }

// ---------- Sequencer
const cells = Array.from({ length: 16 }, (_, i) => { const b = el('button'); let t, longPress, since = 0;
  b.onpointerdown = e => { longPress = false; since = e.timeStamp; t = setTimeout(() => { longPress = true; selectStep(i + page * 16); }, 380); }; for (const e of ['pointerup', 'pointerleave', 'pointercancel']) b.addEventListener(e, () => clearTimeout(t));
  b.oncontextmenu = e => e.preventDefault(); b.onclick = e => { const late = e.detail && e.timeStamp - since > 380; /* a busy page can miss the timer */ clearTimeout(t); if (longPress) { longPress = false; return; } const n = i + page * 16; if (late) return selectStep(n); editMode || sel >= 0 ? selectStep(sel === n ? -1 : n) : toggleStep(n); }; $('steps').append(b); return b; });
function selectStep(n) { if (n >= 0 && sel < 0 && !canEdit()) return; sel = n; if (n < 0) editMode = false; rebuild(); drawSteps(); showNotice(); dirty = true; }
function toggleStep(n) {
  if (!canEdit()) return;
  const s = steps[n]; if (mode() === 2) { const q = 36 + pad; s.n = s.n.includes(q) ? s.n.filter(x => x !== q) : [...s.n, q].slice(-8); } else if (s.n.length) s.n = []; else { let q = 60; for (let i = n; i--;) if (steps[i].n.length) { q = steps[i].n[0]; break; } s.n = [q]; }
  if (!s.n.length) steps[n] = emptyStep(); patternChanged();
}
function drawSteps() {
  const kit = mode() === 2, all = shownSteps();
  cells.forEach((b, i) => { const n = i + page * 16, s = all[n], on = kit ? s.n.includes(36 + pad) : s.n.length > 0;
    b.className = ['cap step gd-step', on && 'on', kit && !on && s.n.length && 'other', n >= V[ix.slen] && 'out', n === sel && 'sel', playing && n === info[56] && 'now'].filter(Boolean).join(' '); 
    const h = `<span>${n + 1}</span><em style="--v:${on ? (.46 + .24 * s.v / 127).toFixed(2) : .2}">${on && !kit ? noteName(s.n[0]) + (s.n.length > 1 ? '+' : '') : ''}</em><small>${s.n.length ? (s.c ? CONDS[s.c] + ' ' : '') + (s.r > 1 ? 'x' + s.r : '') : ''}</small>${s.l.length ? '<u></u>' : ''}`; if (b.h !== h) b.innerHTML = b.h = h;
    b.ariaLabel = `Step ${n + 1}${on ? ', on' : ''}`; b.ariaPressed = on; }); print();
}
function play() { playing = !playing; send({ t: 'play', on: +playing }); updatePlay(); drawSteps(); }
function updatePlay() { const b = $('play'); b.innerHTML = `<svg width="20" height="20" viewBox="0 0 20 20" fill="currentColor" style="vertical-align:middle"><path d="${playing ? 'M4 4h12v12H4z' : 'M5 2.5v15l12-7.5z'}"/></svg>`; b.ariaPressed = playing; b.ariaLabel = playing ? 'Stop the pattern' : 'Play the pattern'; }
$('play').onclick = play; updatePlay();

// ---------- Keyboard and pads
const down = new Map(), counts = {};
function noteOn(n, v = .8) { counts[n] = (counts[n] || 0) + 1; send({ t: 'n', on: 1, n, v }); highlight(n, true);
  if (sel >= 0 && mode() !== 2) { const s = steps[sel]; if (!heldKeys) s.n = []; if (!s.n.includes(n)) s.n = [...s.n, n].slice(-8); patternChanged(); } heldKeys++; }
function noteOff(n) { heldKeys = Math.max(0, heldKeys - 1); if (--counts[n] > 0) return; counts[n] = 0; send({ t: 'n', on: 0, n, v: 0 }); highlight(n, false); }
const highlight = (n, s) => $('keys').querySelector(`[data-n="${n}"]`)?.classList.toggle('down', s);
let keysWidth = 0;
function drawKeys() {
  const T = $('keys'), kit = mode() === 2; keysWidth = T.clientWidth; T.className = kit ? 'kit' : ''; $('octs').hidden = kit; T.parentNode.className = kit ? 'nokeys' : ''; keysWidth = T.clientWidth;
  if (kit) { T.replaceChildren(...bank[2].map((s, i) => { const d = el('div', { className: 'p cap gd-button' + (i === pad ? ' sel' : ''), role: 'button', ariaPressed: i === pad, textContent: (s ? s.name : 'Pad ' + (i + 1)).toUpperCase() }); d.dataset.n = 36 + i; return d; })); return; }
  const whites = clamp(Math.floor(keysWidth / 42 / 7), 1, 4) * 7 + 1, W = 100 / whites, sem = [0, 2, 4, 5, 7, 9, 11], base = octave * 12 + 24, h = [];
  for (let i = 0; i < whites; i++) { const n = base + 12 * (i / 7 | 0) + sem[i % 7]; h.push(`<div class="white" data-n="${n}">${n % 12 ? '' : noteName(n)}</div>`); if (i < whites - 1 && ![2, 6].includes(i % 7)) h.push(`<div class="black" data-n="${n + 1}" style="left:${(i + 1) * W - W * .31}%;width:${W * .62}%"></div>`); }
  T.innerHTML = h.join('');
}
{ const T = $('keys'), en = e => { const d = document.elementFromPoint(e.clientX, e.clientY)?.closest?.('[data-n]'); return d && T.contains(d) ? d : null; };
  const press = (e, d) => { const r = d.getBoundingClientRect(), n = +d.dataset.n; if (mode() === 2 && pad !== n - 36) { pad = n - 36; T.querySelectorAll('.p').forEach((x, i) => { x.classList.toggle('sel', i === pad); x.ariaPressed = i === pad; }); if (tab === 0) rebuild(); drawSteps(); drawHeader(); dirty = true; } down.set(e.pointerId, n); noteOn(n, clamp(.45 + .55 * (e.clientY - r.top) / r.height, .3, 1)); };
  T.onpointerdown = e => { const d = en(e); if (d) { e.preventDefault(); T.setPointerCapture(e.pointerId); press(e, d); } };
  T.onpointermove = e => { if (!down.has(e.pointerId)) return; const d = en(e), n = down.get(e.pointerId); if (d && +d.dataset.n !== n && mode() !== 2) { down.delete(e.pointerId); press(e, d); noteOff(n); } };
  const finish = e => { if (down.has(e.pointerId)) { noteOff(down.get(e.pointerId)); down.delete(e.pointerId); } }; T.onpointerup = finish; T.onpointercancel = finish; T.oncontextmenu = e => e.preventDefault(); }
const KEYMAP = 'awsedftgyhujkolp', fromKey = {};
addEventListener('keydown', e => { if (e.repeat || e.metaKey || e.ctrlKey || e.altKey || /SELECT|INPUT/.test(e.target.tagName)) return; if (e.key === ' ' && e.target.tagName !== 'BUTTON') { e.preventDefault(); return play(); } const i = KEYMAP.indexOf(e.key.toLowerCase()); if (i < 0 || fromKey[e.key]) return; const n = mode() === 2 ? 36 + i % 8 : octave * 12 + 24 + i; fromKey[e.key] = n; noteOn(n); });
addEventListener('keyup', e => { if (fromKey[e.key]) { noteOff(fromKey[e.key]); delete fromKey[e.key]; } });
const silence = () => { for (const n in counts) if (counts[n]) { counts[n] = 0; highlight(n, false); } down.clear(); heldKeys = 0; for (const k in fromKey) delete fromKey[k]; send({ t: 'silence' }); };
addEventListener('blur', () => { if (heldKeys) silence(); }); document.addEventListener('visibilitychange', () => { if (document.hidden) { if (playing) play(); silence(); } });
const shiftOctave = d => { silence(); octave = clamp(octave + d, 0, 6); drawKeys(); }; $('octDown').onclick = () => shiftOctave(-1); $('octUp').onclick = () => shiftOctave(1);

// ---------- Dot matrix
const cv = $('wave'), g = cv.getContext('2d'), PITCH = 5; let dirty = true, layer = null, layerKey = '';
// 5x7 letters, one number per column, lowest bit on top
const GLYPHS = {}; 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -.#'.split('').forEach((c, i) => GLYPHS[c] = [[126,9,9,9,126],[127,73,73,73,54],[62,65,65,65,34],[127,65,65,65,62],[127,73,73,73,65],[127,9,9,9,1],[62,65,73,73,58],[127,8,8,8,127],[0,65,127,65,0],[32,64,65,63,1],[127,8,20,34,65],[127,64,64,64,64],[127,2,12,2,127],[127,4,8,16,127],[62,65,65,65,62],[127,9,9,9,6],[62,65,81,33,94],[127,9,25,41,70],[38,73,73,73,50],[1,1,127,1,1],[63,64,64,64,63],[31,32,64,32,31],[63,64,56,64,63],[99,20,8,20,99],[7,8,112,8,7],[97,81,73,69,67],[62,81,73,69,62],[0,66,127,64,0],[66,97,81,73,70],[33,65,69,75,49],[24,20,18,127,16],[39,69,69,69,57],[60,74,73,73,48],[1,113,9,5,3],[54,73,73,73,54],[6,73,73,41,30],[0,0,0,0,0],[8,8,8,8,8],[0,96,96,0,0],[20,127,20,127,20]][i]);
const circle = (q, x, y, r) => { q.moveTo(x + r, y); q.arc(x, y, r, 0, 7); };
let title = '';
function drawTitle(t = title) { title = t; dotText($('title'), t, PALE); }
function dotText(c, t, color) {
  const w = c.clientWidth, r = Math.min(3, devicePixelRatio || 1); if (!w) return;
  const p = Math.min(3, Math.max(1.6, w / (t.length * 6 || 1))), n = Math.floor((w + p) / (p * 6)); c.style.height = Math.ceil(p * 7.3) + 'px'; c.width = w * r; c.height = Math.ceil(p * 7.3) * r;
  const q = c.getContext('2d'); q.scale(r, r); q.fillStyle = color; q.beginPath();
  [...t.toUpperCase()].slice(0, n).forEach((ch, k) => (GLYPHS[ch] || GLYPHS['-']).forEach((col, i) => { for (let y = 0; y < 7; y++) if (col >> y & 1) circle(q, (k * 6 + i + .6) * p, (y + .6) * p, p * .58); })); q.fill();
}
function dotWave(q, s, x, y, w, h, lit, unlit) {
  const cols = Math.max(1, w / PITCH | 0), half = Math.max(1, h / PITCH / 2 | 0), [u, d] = peaks(s), N = u.length, x0 = x + (w - cols * PITCH) / 2, mid = y + h / 2; let top = 1e-4; for (let i = 0; i < N; i++) top = Math.max(top, u[i], d[i]);
  const on = new Path2D(), off = new Path2D();
  for (let i = 0; i < cols; i++) { let a = 0, b = 0; for (let j = i * N / cols | 0, e = Math.max(j + 1, (i + 1) * N / cols | 0); j < e; j++) { a = Math.max(a, u[j]); b = Math.max(b, d[j]); }
    for (let k = -half; k < half; k++) { const v = ((k < 0 ? a : b) / top) ** .7 * half, n = k < 0 ? -k - 1 : k; circle(n < v - .5 || !n ? on : off, x0 + (i + .5) * PITCH, mid + (k + .5) * PITCH, PITCH * .33); } }
  if (unlit) { q.fillStyle = unlit; q.fill(off); } q.fillStyle = lit; q.fill(on);
}
function paint() {
  const w = cv.clientWidth, h = cv.clientHeight, r = Math.min(2, devicePixelRatio || 1), m = mode(); if (!w) return;
  if (cv.width !== Math.round(w * r) || cv.height !== Math.round(h * r)) { cv.width = Math.round(w * r); cv.height = Math.round(h * r); }
  const s = m === 2 ? bank[2][pad] : bank[0][0], cacheKey = [w, h, r, m, m === 1 ? bank[1][0] && (bank[1][0].k ||= ++nextId) : s && (s.k ||= ++nextId), printed()].join();
  if (cacheKey !== layerKey) {
    layer = document.createElement('canvas'); layer.width = cv.width; layer.height = cv.height; const q = layer.getContext('2d'), bare = !printed(); q.scale(r, r); layerKey = cacheKey;
    if (m === 1) for (const { z, x, y, w: W, h: H, dark } of zones(w, h)) {
      q.fillStyle = dark ? LIT : SCREEN; q.fillRect(x, y, W, H); q.strokeStyle = PALE; q.strokeRect(x + .5, y + .5, W - 1, H - 1); const c = dark ? ON_LIT : PALE;
      if (W > 60) { if (bare) dotWave(q, z, x + 4, y + 4, W - 8, H - 8, c); } else if (W > 26 && H > 20) { q.fillStyle = c; q.font = '400 12px FifteenTwenty,ui-monospace,monospace'; q.fillText(noteName(Math.round(z.inf[2])), x + 4, y + H - 4); }
    }
    else if (s && bare) dotWave(q, s, 0, 0, w, h, PALE);
  }
  g.setTransform(1, 0, 0, 1, 0, 0); g.clearRect(0, 0, cv.width, cv.height); if (layer) g.drawImage(layer, 0, 0); g.setTransform(r, 0, 0, r, 0, 0);
  const line = (x, p, top) => { x = clamp(x * w, 1, w - 1); g.fillStyle = p === (grab ? grab[0] : near) ? HOVER : PALE; g.fillRect(x - 1, 0, 2, h); g.fillRect(clamp(x - 6, 0, w - 12), top ? 0 : h - 9, 12, 9); };
  if (m === 0 || m === 3) {
    const a = shown(ix.start), b = shown(ix.end); if (!printed()) { g.fillStyle = SCREEN + 'cc'; g.fillRect(0, 0, a * w, h); g.fillRect(b * w, 0, w, h); } line(a, ix.start, true); line(b, ix.end, true);
    if (m === 0 && shown(ix.loop) > .5) line(shown(ix.lstart), ix.lstart, false);
    if (m === 3) line(a + shown(ix.gpos) * (b - a), ix.gpos, false);
  }
  g.fillStyle = PALE; for (let i = 0; i < 24; i++) if (m === 1) { if (info[24 + i] >= 0) g.fillRect(noteX(info[24 + i], w), 0, 3, h); } else if (info[i] >= 0 && (m !== 2 || info[24 + i] === 36 + pad)) g.fillRect(Math.min(1, info[i]) * w - 1, 0, 2.5, h);
}
// Multisamples: keys across and velocity upwards
const zones = (w, h) => bank[1].map((z, i) => { const [, , , , , , lo, hi, vlo, vhi] = z.inf, x = noteX(lo, w), y = h - (vhi + 1) / 128 * h + (vhi < 127 ? 2 : 0); return { z, x, y, w: noteX(hi + 1, w) - 2 - x, h: h - vlo / 128 * h - y, dark: (i * 5 + (vlo ? 2 : 0)) % 7 === 3 }; }).filter(z => z.w > 0);
// Ink of a waveform at (u, v): u from 0 to 1 along it, v from -1 to 1 across. Solid in the middle, falling apart towards its edge.
const waveInk = (s, u, v) => {
  if (!s || u < 0 || u > 1) return 0; const [up, dn] = peaks(s), l = v < 0 ? up : dn, x = u * (l.length - 1), i = x | 0; s.top ||= Math.max(1e-4, ...up, ...dn);
  const e = ((l[i] + ((l[i + 1] ?? l[i]) - l[i]) * (x - i)) / s.top) ** .7, d = Math.abs(v); return d < e ? .2 + .76 * (1 - d / e) ** .8 : 0;
};
cv.gdTone = (x, y, w, h) => {
  const m = mode(), v = y / h * 2 - 1; let area = null;
  if (m === 1) { const z = zones(w, h).find(z => z.w > 60 && x >= z.x + 4 && x <= z.x + z.w - 4 && y > z.y + 4 && y < z.y + z.h - 4); if (!z) return 0; const q = (y - z.y - 4) / (z.h - 8) * 2 - 1; return waveInk(z.z, (x - z.x - 4) / (z.w - 8), q) || (Math.abs(q) * z.h < 5 ? .5 : 0); }
  const ink = waveInk(m === 2 ? bank[2][pad] : bank[0][0], x / w, v) || (Math.abs(v) * h < 5 ? .5 : 0); if (m === 2 || !ink) return ink;
  // Outside the trimmed part the print fades; so does what the grains do not read
  const a = shown(ix.start), b = shown(ix.end), u = x / w; if (u < a || u > b) return ink * .15; return m === 3 && Math.abs(u - a - shown(ix.gpos) * (b - a)) > shown(ix.gspray) * .5 * (b - a) + 2 / w ? ink * .4 : ink;
};
// The free space beside the page buttons: a crescendo, which swells while the pattern plays
$('strip').gdTone = (x, y, w, h) => { const u = x / w, d = Math.abs(y / h * 2 - 1), e = clamp((u - d) * h / 10 + .3, 0, 1); return w < 120 || u <= 0 ? 0 : e * e * (3 - 2 * e) * (.1 + .72 * u) * (1 - .55 * (d / u) ** 2) * (playing && !still.matches ? 1 + .3 * Math.sin(u * 16 - performance.now() / 200) : 1); };
const still = matchMedia('(prefers-reduced-motion: reduce)');
const noteX = (n, w) => clamp((n - 18) / 90, 0, 1) * w;
let grab = null, near = -1;
const handleAt = (x, width) => { const m = mode(); if (m === 1 || m === 2) return -1; const c = [ix.start, ix.end]; if (m === 0 && shown(ix.loop) > .5) c.push(ix.lstart); const d = c.map(p => [Math.abs(shown(p) - x) * width, p]).sort((a, b) => a[0] - b[0])[0]; return d[0] < 22 ? d[1] : m === 3 ? ix.gpos : -1; };
cv.onpointerdown = e => {
  const m = mode(), r = cv.getBoundingClientRect(), x = (e.clientX - r.left) / r.width; cv.setPointerCapture(e.pointerId); if (m === 2) { noteOn(36 + pad, .85); grab = [-1, 36 + pad]; return; }
  if (m === 1) { const n = clamp(Math.floor(x * 90 + 18), 0, 127); noteOn(n, clamp(1 - (e.clientY - r.top) / r.height, .1, 1)); grab = [-1, n]; return; }
  const p = handleAt(x, r.width); grab = p < 0 ? null : [p]; cv.onpointermove(e);
};
cv.onpointerleave = () => { if (near >= 0) { near = -1; dirty = true; } };
cv.onpointermove = e => { const r = cv.getBoundingClientRect(); if (!grab && e.pointerType !== 'touch') { const n = handleAt((e.clientX - r.left) / r.width, r.width); if (n !== near) { near = n; dirty = true; } } if (!grab || grab[0] < 0) return; const a = shown(ix.start), b = shown(ix.end); let x = clamp((e.clientX - r.left) / r.width, 0, 1); const p = grab[0]; if (p === ix.start) x = Math.min(x, b - .002); if (p === ix.end) x = Math.max(x, a + .002); if (p === ix.gpos) x = clamp((x - a) / Math.max(.001, b - a), 0, 1); writeValue(p, x); live.forEach(c => c.update()); dirty = true; };
cv.onpointerup = cv.onpointercancel = () => { if (grab?.[0] === -1) noteOff(grab[1]); grab = null; dirty = true; };

// ---------- Header and presets
function drawHeader() {
  const m = mode(), c = kind(m), s = m === 2 ? bank[2][pad] : bank[c][0]; 
  $('info').textContent = !s ? 'Preparing the sound' : m === 2 ? `Pad ${pad + 1}: ${s.name}` : m === 1 ? bank[1].length + ' zones' : (s.inf[0] / s.inf[1]).toFixed(1) + ' s, root ' + noteName(Math.round(s.inf[2]));
  drawTitle(bank.name[c] || 'Tonework'); const f = $('factory'); f.replaceChildren(el('option', { value: -1, textContent: bank.name[c] || 'Your audio', hidden: true }), ...FACTORY[c].map((n, i) => el('option', { value: i, textContent: n }))); f.value = bank.idx[c];
}
function modeChanged() { sel = -1; editMode = false; silence(); [...$('modes').children].forEach((b, i) => b.ariaPressed = i === mode()); { const c = kind(mode()); if (!bank.name[c]) factory(c, Math.max(0, bank.idx[c])); } drawHeader(); rebuild(); drawKeys(); drawSteps(); showNotice(); dirty = true; }
const updateAll = () => { live.forEach(c => c.update()); dirty = true; };
function loadPreset(i) {
  preset = (i + PRESETS.length) % PRESETS.length; const P = PRESETS[preset]; DEFS.forEach((d, k) => { if (k !== ix.gain && k !== ix.bpm) V[k] = d.def; }); for (const k in P.p) V[ix[k]] = P.p[k]; V[ix.seq] = V[ix.seq] === 2 ? 2 : 0;
  steps = Array.from({ length: 64 }, emptyStep); heard = null; P.steps.forEach(s => steps[s.i] = { n: [...s.n], v: s.v, c: s.c, r: s.r, len: s.len, m: s.m, l: Object.entries(s.l).map(([k, v]) => [ix[k], v]) });
  send({ t: 'p', v: V.slice() }); send({ t: 'steps', l: wireSteps() }); { const c = kind(mode()); if (bank.idx[c] !== P.src[c] || !bank.name[c]) factory(c, P.src[c]); } $('preset').value = preset; page = 0;
  if (playing && !P.steps.length) play(); modeChanged(); save();
}
const snapshot = () => ({ v: Array.from(V), steps, preset, idx: bank.idx.map(x => Math.max(0, x)), octave });
let saveTimer; const save = () => { clearTimeout(saveTimer); saveTimer = setTimeout(() => { try { localStorage.setItem('tonework1', JSON.stringify(snapshot())); } catch { } }, 400); };
function restore(e) { V.set(e.v); steps = e.steps; preset = e.preset; octave = e.octave ?? 3; $('preset').value = preset; bank.idx = e.idx.slice(); send({ t: 'p', v: V.slice() }); send({ t: 'steps', l: wireSteps() }); modeChanged(); }

$('preset').append(...PRESETS.map((p, i) => el('option', { value: i, textContent: p.name }))); $('preset').onchange = e => loadPreset(+e.target.value); $('prev').onclick = () => loadPreset(preset - 1); $('next').onclick = () => loadPreset(preset + 1);
$('modes').append(...MODES.map((n, i) => { const b = el('button', { className: 'cap gd-button', innerHTML: `<svg width="16" height="16" fill="currentColor" aria-hidden="true">${SHAPES[i]}</svg>${n}`, onclick: () => { setValue(ix.mode, i); modeChanged(); } }); return b; }));
$('tabs').append(...['Sound', 'Modulation', 'Effects', 'Sends', 'Generate'].map((n, i) => { const b = el('button', { className: 'cap gd-button', textContent: n, ariaPressed: i === 0, onclick: () => { tab = i; [...$('tabs').children].forEach((x, k) => x.ariaPressed = k === i); rebuild(); } }); return b; }));
$('factory').onchange = async e => { const c = kind(mode()), i = +e.target.value; if (!await factory(c, i)) return; if (c === 0) applyLoop(bank[0][0]); if (c === 1) { setValue(ix.loop, bank[1][0].inf[3] >= 0 ? 1 : 0); setValue(ix.xfade, 0); } updateAll(); };
$('infoBtn').onclick = () => { $('about').showModal(); dotText($('maker'), 'Groovedaal', INK); };
$('aboutClose').onclick = () => $('about').close(); $('about').onclick = e => { if (e.target === $('about')) $('about').close(); };
$('load').onclick = () => $('files').click(); $('files').onchange = e => { loadFiles(e.target.files); e.target.value = ''; };
const F = $('source'); F.ondragover = e => { e.preventDefault(); F.classList.add('over'); }; F.ondragleave = () => F.classList.remove('over'); F.ondrop = e => { e.preventDefault(); F.classList.remove('over'); loadFiles(e.dataTransfer.files); };
new ResizeObserver(() => { dirty = true; drawTitle(); if ($('keys').clientWidth !== keysWidth) drawKeys(); }).observe(document.body);
document.fonts?.ready.then(() => { layerKey = ''; dirty = true; });

let lastStep = -2, wasActive = false, frames = 0;
const frame = () => { const active = info.subarray(0, 24).some(x => x >= 0); if (dirty || active || wasActive) paint(); if (dirty || playing && frames++ % 4 === 0 && innerWidth > 640) print(); dirty = false; wasActive = active; const p = playing ? info[56] : -1; if (p !== lastStep) { lastStep = p; drawSteps(); } requestAnimationFrame(frame); };
const boot = d => { let e = d?.v ? d : null; try { e ||= JSON.parse(localStorage.getItem('tonework1')); } catch { } if (e?.v?.length === DEFS.length - 7) e.v.splice(ix.gen, 0, ...DEFS.slice(ix.gen, ix.gen + 7).map(d => d.def)); /* saved before the generator existed */ if (e?.v?.length === DEFS.length && e.steps?.length === 64) restore(e); else loadPreset(15); requestAnimationFrame(frame); };
window.claude?.hot?.snapshot?.(snapshot); window.claude?.hot?.ready ? window.claude.hot.ready(boot) : boot(window.claude?.hot?.data);
window.__sed = { get info() { return info; }, get ctx() { return ctx; }, V, ix };
}
