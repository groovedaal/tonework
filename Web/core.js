// Runs in three places from the same source text: the AudioWorklet (sound),
// a Worker (generates and prepares samples) and, if the browser allows neither, the page itself.
function core() {
  const open_ = bytes => {
    const m = new WebAssembly.Module(bytes), none = new Proxy({}, { get: () => () => 0 });
    const e = new WebAssembly.Instance(m, new Proxy({}, { get: () => none })).exports;
    e._initialize();
    return e;
  };
  const F = (e, p, n) => new Float32Array(e.memory.buffer, p, n);

  // Prepares samples: factory or user
  const workshop = bytes => {
    let e = open_(bytes);
    const putText = t => { const u = unescape(encodeURIComponent(t)), q = e.mem(u.length + 1), b = new Uint8Array(e.memory.buffer); for (let i = 0; i < u.length; i++) b[q + i] = u.charCodeAt(i); b[q + u.length] = 0; return q; };
    const readText = p => { const b = new Uint8Array(e.memory.buffer); let q = p, s = []; while (b[q]) s.push(b[q++]); return decodeURIComponent(s.map(x => '%' + x.toString(16).padStart(2, '0')).join('')); };
    const putArray = a => { const p = e.mem(a.length * 4); F(e, p, a.length).set(a); return p; };
    return m => {
      let n;
      if (m.type === 'factory') {
        e = open_(bytes); // a decoded pack is big: start clean rather than keep them all
        const p = e.mem(m.pack.length); new Uint8Array(e.memory.buffer, p, m.pack.length).set(m.pack);
        e.packPut(putText(m.sound), p, m.pack.length); e.release(p); n = e.make(m.mode, m.index);
      }
      else {
        e.userBegin();
        for (const f of m.files) {
          const q = putText(f.name), l = putArray(f.l), r = f.r ? putArray(f.r) : 0;
          e.userAdd(q, l, r, f.l.length, f.sr); [q, l, r].forEach(x => x && e.release(x));
        }
        n = e.userEnd();
      }
      const out = [];
      for (let i = 0; i < n; i++) {
        const inf = Array.from({ length: 10 }, (_, k) => e.madeInfo(i, k)), levels = [];
        for (let l = 0; l < 5; l++) { const c = []; for (let k = 0; k < inf[5]; k++) c.push(F(e, e.madeData(i, l, k), e.madeSize(i, l)).slice()); levels.push(c); }
        out.push({ name: readText(e.madeName(i)), inf, levels });
      }
      return out;
    };
  };

  // Plays
  const engine = (bytes, sr) => {
    const e = open_(bytes); e.start(sr);
    const steps = l => { for (let i = 0; i < 64; i++) { const s = l[i]; e.step(i, s.v, s.c, s.r, s.len, s.m); for (const n of s.n) e.stepNote(i, n); for (const [p, v] of s.l) e.stepLock(i, p, v); } };
    return {
      block: n => { e.process(n); return [F(e, e.left(), n), F(e, e.right(), n)]; },
      info: () => F(e, e.display(), 64).slice(),
      // Generated steps, or null if they are the ones already given
      heard: () => { const p = e.heard(); if (!p) return null; const f = F(e, p, 2560); return Array.from({ length: 64 }, (_, i) => { const s = f.subarray(i * 40, i * 40 + 40); return { n: [...s.subarray(1, 1 + s[0])], v: s[9], c: s[10], r: s[11], len: s[12], m: s[13], l: Array.from({ length: s[14] }, (_, k) => [s[15 + k * 2], s[16 + k * 2]]) }; }); },
      msg: m => {
        if (m.t === 'p') F(e, e.values(), m.v.length).set(m.v);
        else if (m.t === 'v') F(e, e.values(), m.i + 1)[m.i] = m.v;
        else if (m.t === 'n') e.note(m.on, m.n, m.v);
        else if (m.t === 'wheel') e.wheel(m.v);
        else if (m.t === 'play') e.play(m.on);
        else if (m.t === 'silence') e.silence();
        else if (m.t === 'steps') steps(m.l);
        else if (m.t === 'bank') {
          e.bankBegin(); if (m.kind === 2) e.bankClearMulti();
          m.samples.forEach((s, i) => {
            const f = s.inf; e.sampleNew(f[0], f[1], f[2], f[3], f[4]);
            s.levels.forEach((cs, l) => cs.forEach((d, c) => { const p = e.sampleLevel(l, c, cs.length, d.length); F(e, p, d.length).set(d); }));
            e.samplePut(m.kind, (m.pad + i) & 7, f[6], f[7], f[8], f[9]);
          });
          e.bankCommit();
        }
      }
    };
  };

  if (typeof AudioWorkletProcessor !== 'undefined') registerProcessor('tonework', class extends AudioWorkletProcessor {
    constructor(o) { super(); this.m = engine(o.processorOptions.bytes, sampleRate); this.k = 0; this.port.onmessage = ev => this.m.msg(ev.data); }
    process(_, [out]) {
      const [l, r] = this.m.block(out[0].length); out[0].set(l); if (out[1]) out[1].set(r);
      if (++this.k % 10 === 0) { this.port.postMessage(this.m.info()); const h = this.m.heard(); if (h) this.port.postMessage(h); }
      return true;
    }
  });
  else if (typeof document === 'undefined' && typeof postMessage === 'function') {
    let t; onmessage = ev => { const m = ev.data; if (m.bytes) { t = workshop(m.bytes); return; }
      try { const r = t(m); postMessage({ id: m.id, r }, r.flatMap(s => s.levels.flat().map(x => x.buffer))); } catch (x) { postMessage({ id: m.id, error: String(x) }); } };
  }
  return { workshop, engine };
}
