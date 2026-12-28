// Written by Tools/build_finish.py from the design system. Do not edit by hand.
window.Halftone = (() => {
const el = html => { const t = document.createElement('template'); t.innerHTML = html.trim(); return t.content.firstElementChild; };
const clamp = (v, a, b) => Math.min(b, Math.max(a, v)), still = matchMedia('(prefers-reduced-motion: reduce)');
/* Halftone: the printed surface of the directions that set --halftone ("on", for Halftone).
   One canvas per .gd. JavaScript keeps a small grid of tones, one sample every 4px: how much ink each knob, wave, envelope or lit control asks for.
   A fragment shader prints that grid as round dots on a 45 degree screen, which melt together as they grow. The canvas lies over everything and
   inverts what it covers, so words stay readable. It is drawn when something changes; only a playing instrument keeps it running. */
const CELL = 4, INKED = '.gd-button:not(.quiet),.gd-step,.gd-plate,.gd-pad,.gd-bend,.gd-knob';
const VERT = `#version 300 es
void main() { gl_Position = vec4(vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2. - 1., 0., 1.); }`;
const FRAG = `#version 300 es
precision highp float;
uniform sampler2D tones; uniform vec2 size, span; uniform float dpr; uniform vec3 ink, second; uniform vec4 hand; out vec4 color;
const mat2 TURN = mat2(.70710678, -.70710678, .70710678, .70710678); const float PITCH = 4.6;
void main() {
  vec2 p = vec2(gl_FragCoord.x, size.y - gl_FragCoord.y) / dpr, q = TURN * p / PITCH, b = floor(q); float sum = 0.;
  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
    vec2 c = b + vec2(i, j) + .5; float t = texture(tones, c * TURN * PITCH / span).r;
    if (t > .012) sum += exp(-14. * (length(q - c) - .76 * pow(t, .56)));
  }
  float a = sum > 0. ? smoothstep(.5, -.5, -log(sum) / 14. * PITCH * dpr) : 0.;
  // the control under the hand prints in the second ink
  bool held = p.x > hand.x && p.y > hand.y && p.x < hand.z && p.y < hand.w;
  color = vec4((held ? second : ink) * a, a);
}`;
const smooth = v => { const x = clamp(v, 0, 1); return x * x * (3 - 2 * x); };
const Halftone = root => {
  if (root.gdHalftone) return root.gdHalftone;
  const canvas = el('<canvas class="gd-halftone" aria-hidden="true"></canvas>');
  let gl, uni, on = false, W = 0, H = 0, tone, bytes, dpr = 1, k = 1, o, parts = [], shows = [], due = 0, frame = 0, playing = false, hot = null, held = null, ink = [1, 1, 1], second = [1, 1, 1];
  const start = () => {
    gl = canvas.getContext('webgl2', { alpha: true, antialias: false }); if (!gl) return false; const p = gl.createProgram();
    [[gl.VERTEX_SHADER, VERT], [gl.FRAGMENT_SHADER, FRAG]].forEach(([type, code]) => { const s = gl.createShader(type); gl.shaderSource(s, code); gl.compileShader(s); gl.attachShader(p, s); }); gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) { console.warn('Groovedaal halftone:', gl.getProgramInfoLog(p)); gl = null; return false; }
    gl.useProgram(p); uni = Object.fromEntries(['size', 'span', 'dpr', 'ink', 'second', 'hand'].map(n => [n, gl.getUniformLocation(p, n)])); gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]].forEach(([n, v]) => gl.texParameteri(gl.TEXTURE_2D, n, v)); return true;
  };
  const place = n => { const r = n.getBoundingClientRect(); return { n, x: (r.left - o.left) / k, y: (r.top - o.top) / k, w: r.width / k, h: r.height / k }; };
  const measure = () => {
    const w = root.offsetWidth, h = root.offsetHeight; if (!w || !h) return false; o = root.getBoundingClientRect(); k = o.width / w || 1; dpr = clamp(devicePixelRatio * k, 1, 2.5);
    const cw = Math.round(w * dpr), ch = Math.round(h * dpr); if (canvas.width !== cw || canvas.height !== ch) { canvas.width = cw; canvas.height = ch; }
    W = Math.ceil(w / CELL) + 1; H = Math.ceil(h / CELL) + 1; if (tone?.length !== W * H) { tone = new Float32Array(W * H); bytes = new Uint8Array(W * H * 4); }
    const list = css => [...root.querySelectorAll(css)].filter(n => !n.closest('dialog')); parts = list(INKED).map(n => ({ ...place(n.querySelector('.dial') || n), n })); shows = list('.gd-env,.gd-orbit,.gd-wave,.gd-seg.tabs,.gd-print').map(place); return true;
  };
  const fill = (x0, y0, x1, y1, f) => {
    const i0 = Math.max(0, Math.floor(x0 / CELL)), i1 = Math.min(W - 1, Math.ceil(x1 / CELL)), j1 = Math.min(H - 1, Math.ceil(y1 / CELL));
    for (let j = Math.max(0, Math.floor(y0 / CELL)); j <= j1; j++) for (let i = i0; i <= i1; i++) { const v = f((i + .5) * CELL, (j + .5) * CELL), n = j * W + i; if (v > tone[n]) tone[n] = v; }
  };
  /* A lit control bleeds a little ink over its edge */
  const bleed = ({ n, x, y, w, h }) => { if (n.getAttribute('aria-pressed') !== 'true' && !n.matches('.now') && n !== held) return; fill(x - 7, y - 7, x + w + 7, y + h + 7, (cx, cy) => { const d = Math.hypot(Math.max(x - cx, cx - x - w, 0), Math.max(y - cy, cy - y - h, 0)); return d > 0 && d < 7 ? .34 * (1 - d / 7) ** 1.6 : 0; }); };
  /* A knob is a ball, lit on the side where it points; in the hand it is solid */
  const ball = ({ n, x, y, w }) => {
    const a = (n.gdTurn ?? (parseFloat(n.querySelector('.rot')?.style.transform.slice(7)) || 0)) * Math.PI / 180, ux = Math.sin(a), uy = -Math.cos(a), R = w * .325, X = x + w / 2, Y = y + w / 2, dim = n.hasAttribute('aria-disabled') ? .35 : 1;
    fill(X - R, Y - R, X + R, Y + R, (cx, cy) => {
      const dx = cx - X, dy = cy - Y, r = Math.hypot(dx, dy), rim = smooth((R - r) / 2.5 + .35); if (r > R) return 0; if (n === held) return .97 * rim;
      const along = dx * ux + dy * uy, cut = along > 0 ? smooth(1.8 - Math.abs(dx * uy - dy * ux) / 5) * .97 : 0;
      return dim * rim * Math.max(cut, Math.min(.97, (.05 + .8 * ((1 + (r ? along / r : 0)) / 2) ** 1.7) * (.35 + .65 * smooth(r / R * 1.3))));
    });
  };
  const trail = ({ n, x, y, w, h }) => {
    const across = !n.matches('.v'), p = +(n.style.getPropertyValue('--p') || .5), pos = q => across ? x + 21 + q * (w - 42) : y + 16 + (1 - q) * (h - 62), from = parseFloat(getComputedStyle(n).getPropertyValue('--from')), a = pos(isNaN(from) ? .5 : from), b = pos(p); if (Math.abs(b - a) < 4) return;
    fill(x + 10, y + 10, x + w - 10, y + h - 10, (cx, cy) => { const at = across ? cx : cy, u = (at - a) / (b - a); return u > 0 && u < 1 && Math.abs(at - b) > (across ? 20 : 15) ? (.12 + .7 * u) * (across ? smooth((cx - x - 52) / 12) : smooth((y + h - 28 - cy) / 8)) : 0; });
  };
  const picture = ({ n, x, y, w, h }) => {
    // any element can bring its own picture: gdTone(x, y, width, height) returns the ink, 0 to 1, at a point inside it
    if (n.gdTone) fill(x, y, x + w, y + h, (cx, cy) => cx < x || cy < y || cx > x + w || cy > y + h ? 0 : clamp(n.gdTone(cx - x, cy - y, w, h), 0, .97));
    else if (n.matches('.gd-print')) return;
    else if (n.matches('.gd-wave')) {
      const l = n.gdLevels || [], m = l.length - 1, Y = y + h / 2;
      fill(x, y, x + w, y + h, (cx, cy) => { const u = clamp((cx - x) / w, 0, 1) * m, i = Math.floor(u), v = Math.min(1, l[i] + ((l[i + 1] ?? l[i]) - l[i]) * (u - i)), d = Math.abs(cy - Y) / (h / 2); return d < v ? .2 + .76 * (1 - d / v) ** .8 : Math.abs(cy - Y) < CELL * .75 ? .5 : 0; });
    } else if (n.matches('.gd-env')) {
      const c = n.gdCurve?.(); if (!c) return; const f = w / c.width, top = y + 8 * f, floor = top + c.height * f, pts = c.points.map(([a, l]) => [x + a * f, top + (1 - l) * c.height * f]);
      fill(x, y, x + w, floor, (cx, cy) => { const l = c.at((cx - x) / f); if (l === null) return 0; const v = top + (1 - l) * c.height * f, d = cy - v; if (d < 0) return 0; let clear = 1; for (const [a, b] of pts) clear = Math.min(clear, smooth((Math.max(Math.abs(cx - a), Math.abs(cy - b)) - 7) / 6)); return clear * .97 * (1 - d / Math.max(26, floor - v)) ** 1.25 + .02; });
    } else if (n.matches('.gd-orbit')) {
      const f = w / 480, X = x + 240 * f, Y = y + 240 * f, R = 220 * f, bodies = n.gdBodies?.() || [];
      fill(X - R, Y - R, X + R, Y + R, (cx, cy) => {
        const dy = (cy - Y) / R, r = Math.hypot((cx - X) / R, dy); if (r > 1) return 0; let t = dy >= 0 ? .1 + .62 * dy ** .8 + .22 * r ** 6 : dy > -.02 ? .1 : .34 * r ** 10;
        for (const b of bodies) t *= smooth((Math.hypot(cx - x - b.x * f, cy - y - b.y * f) - 19 * f) / 9); return Math.min(.95, t) * smooth((r * R - 34 * f) / 10);
      });
    } else {
      // the free space beside the page buttons: a crescendo, which swells while the instrument plays
      const end = root.offsetWidth - 16, x0 = x + w + 28, len = end - x0, time = performance.now() / 1000; if (len < 160 || !root.matches('.gd-shell')) return;
      fill(x0, y, end, y + h, (cx, cy) => { const u = (cx - x0) / len, d = Math.abs(cy - y - h / 2) / (h / 2), e = smooth((u - d) * h / 10 + .3); return u < 0 || u > 1 || !e ? 0 : e * clamp((.1 + .72 * u) * (1 - .55 * (d / u) ** 2) * (playing ? 1 + .3 * Math.sin(u * 16 - time * 5) : 1), 0, .95); });
    }
  };
  const draw = () => {
    due = 0; if (!on || !root.isConnected || (!playing || !(frame++ % 24) || !parts.length) && !measure()) return;
    tone.fill(0); shows.forEach(picture); parts.forEach(p => (p.n.matches('.gd-knob') ? ball : p.n.matches('.gd-bend') ? trail : bleed)(p)); for (let i = 0; i < tone.length; i++) bytes[i * 4] = tone[i] * 255;
    const n = held || hot, p = n && parts.find(q => q.n === n), own = p && (!n.closest('.gd-screen') || n === held || n.getAttribute('aria-pressed') === 'true');
    gl.viewport(0, 0, canvas.width, canvas.height); gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, W, H, 0, gl.RGBA, gl.UNSIGNED_BYTE, bytes);
    gl.uniform2f(uni.size, canvas.width, canvas.height); gl.uniform2f(uni.span, W * CELL, H * CELL); gl.uniform1f(uni.dpr, dpr); gl.uniform3fv(uni.ink, ink); gl.uniform3fv(uni.second, second); own ? gl.uniform4f(uni.hand, p.x - 2, p.y - 2, p.x + p.w + 2, p.y + p.h + 2) : gl.uniform4f(uni.hand, 0, 0, 0, 0);
    gl.clearColor(0, 0, 0, 0); gl.clear(gl.COLOR_BUFFER_BIT); gl.drawArrays(gl.TRIANGLES, 0, 3); if (playing && !still.matches) update();
  };
  const update = () => { if (on && !due) due = requestAnimationFrame(draw); };
  const refresh = () => {
    const c = getComputedStyle(root); on = c.getPropertyValue('--halftone').trim() === 'on' && !!(gl || start()); root.classList.toggle('printed', on); if (!on) return canvas.remove(); if (canvas.parentNode !== root) root.append(canvas);
    // the canvas shows the difference with what lies under it, so each ink carries the ground too
    const hex = n => (/^#(..)(..)(..)$/.exec(c.getPropertyValue(n).trim()) || [0, 'ff', 'ff', 'ff']).slice(1).map(v => parseInt(v, 16) / 255), ground = hex('--chassis'), mix = n => hex(n).map((v, i) => Math.min(1, v + ground[i])); ink = mix('--signal'); second = mix('--hover'); frame = 0; update();
  };
  root.addEventListener('pointerover', e => { const n = e.pointerType === 'touch' ? null : e.target.closest(INKED); if (n !== hot) { hot = n; update(); } }); root.addEventListener('pointerleave', () => { hot = null; update(); });
  root.addEventListener('pointerdown', e => { const n = e.target.closest(INKED); if (n && !n.disabled && !n.hasAttribute('aria-disabled')) { held = n; update(); } }); ['pointerup', 'pointercancel'].forEach(t => addEventListener(t, () => { if (held) { held = null; frame = 0; update(); } }));
  ['gd-change', 'gd-move', 'click', 'keyup'].forEach(t => root.addEventListener(t, () => { frame = 0; update(); })); root.addEventListener('gd-play', e => { playing = e.detail.playing; frame = 0; update(); });
  canvas.addEventListener('webglcontextlost', e => { e.preventDefault(); on = false; root.classList.remove('printed'); }); canvas.addEventListener('webglcontextrestored', () => { gl = null; refresh(); });
  const seen = new MutationObserver(refresh), watch = { attributes: true, attributeFilter: ['data-theme', 'data-instrument', 'data-tone'] }; new Set([document.documentElement, root, root.parentElement?.closest('[data-theme]')]).forEach(n => n && seen.observe(n, watch));
  new ResizeObserver(() => { frame = 0; update(); }).observe(root); document.fonts?.ready.then(update); refresh(); return root.gdHalftone = { refresh, update };
};
return Halftone;
})();
