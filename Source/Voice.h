#pragma once
#include "Params.h"
#include "Samples.h"
#include "Fx.h"
#include "Sequencer.h"

namespace tw
{
enum VDest { VNone, VPitch, VStart, VPos, VSize, VDens, VSpray, VCut, VRes, VMorph, VBase, VDrive, VVol, VPan, VNum };

inline float lfoShape (int w, float p, uint32_t cycle, float drift)
{
    auto rnd = [] (uint32_t c) { c = (c ^ 61u) ^ (c >> 16); c *= 9u; c ^= c >> 4; c *= 0x27d4eb2du; c ^= c >> 15; return (float) c * 4.6566129e-10f - 1.f; };
    switch (w)
    {
        case 0: return std::sin (kTau * p);
        case 1: return p < 0.25f ? 4 * p : p < 0.75f ? 2 - 4 * p : 4 * p - 4;
        case 2: return 1 - 2 * p;
        case 3: return 2 * p - 1;
        case 4: return p < 0.5f ? 1.f : -1.f;
        case 5: return 2.f * std::exp (-5.f * p) - 1.f;
        case 6: return rnd (cycle);
        default: { juce::ignoreUnused (drift); const float t = 0.5f - 0.5f * std::cos (0.5f * kTau * p); return lerp (rnd (cycle), rnd (cycle + 1), t); }
    }
}

struct Adsr
{
    enum S { Off, A, D, R } st = Off; float v = 0;
    static float k (float secs, float sr) { return 1.f - std::exp (-1.f / juce::jmax (1.f, secs * sr * 0.22f)); }
    void on (bool reset) { st = A; if (reset) v = 0; }
    void off() { if (st != Off) st = R; }
    // Linear attack; exponential decay and release
    inline float next (float aInc, float dk, float s, float rk)
    {
        switch (st)
        {
            case A: v += aInc; if (v >= 1) { v = 1; st = D; } break;
            case D: v += dk * (s - v); break;
            case R: v -= rk * (v + 0.0008f); if (v <= 0.00005f) { v = 0; st = Off; } break;
            case Off: default: break;
        }
        return v;
    }
};

struct VoiceCtx
{
    const Values* G; float sr, bpm, bend, wheel, press;
    double freePhase[2]; const Bank* bank;
};

class Voice
{
public:
    bool active = false, held = false, sustained = false;
    int note = 0, src = 0, pad = -1, zoneLo = 0;
    juce::uint32 age = 0;
    // For the display
    float displayPos = 0;
    Sample::Ptr smp;

    void kill() { active = false; smp = nullptr; }

    void start (const VoiceCtx& c, int n, float velocity, int source, const Step* step, float fromPitch, juce::uint32 stamp)
    {
        numLocks = 0;
        if (step != nullptr) { numLocks = step->numLocks; for (int i = 0; i < numLocks; ++i) locks[i] = step->locks[i]; }
        G = c.G;
        mode = (int) (*G)[MODE]; note = n; src = source; vel = velocity; age = stamp;
        held = true; sustained = false; pad = -1; choking = false; killGain = 1; root = 60;
        smp = nullptr;

        if (mode == ModeKit)
        {
            pad = n - kPadBaseNote;
            if (pad < 0 || pad >= kPads) { active = false; return; }
            smp = c.bank->pads[pad];
        }
        else if (mode == ModeMulti)
        {
            if (auto* z = c.bank->find (n, juce::jlimit (1, 127, (int) (velocity * 127.f + 0.5f)))) { smp = z->sample; root = z->root; zoneLo = z->lo; }
        }
        else { smp = c.bank->single; if (smp != nullptr) root = smp->root; }

        if (smp == nullptr || smp->length < 8) { active = false; smp = nullptr; return; }
        active = true;
        target = (float) n; pitch = v (GLIDE) > 0.001f && fromPitch >= 0 ? fromPitch : target;
        amp = {}; fil = {}; mod = {};
        amp.on (true); fil.on (true); mod.on (true);
        for (auto& f : svf) for (auto& x : f) x.reset();
        for (auto& f : hpf) f.reset();
        for (auto& f : padF) f.reset();
        for (auto& x : drvX) x = 0;
        t = 0; padEnv = 1; first = true; ended = false; endFade = 1;
        for (int i = 0; i < 2; ++i)
        {
            const int o = i * (L2RATE - L1RATE);
            const int tr = (int) v (L1TRIG + o);
            lph[i] = tr == 0 ? 0 : v (L1PH + o);
            lcyc[i] = tr == 0 ? 0 : stamp * 31u + (juce::uint32) i;
            if (tr == 2) { const double p = c.freePhase[i] + v (L1PH + o); lhold[i] = lfoShape ((int) v (L1WAVE + o), (float) (p - std::floor (p)), (uint32_t) p, 0); }
        }
        rng.s = 0x9e3779b9u ^ (stamp * 2654435761u); if (rng.s == 0) rng.s = 1;
        // No two notes of a real instrument are the same
        offPitch = rng.bi(); offCut = rng.bi(); offLevel = rng.bi(); offPan = rng.bi(); wander = 0;
        dir = 1; pos = -1; head = 0; spawn = 0;
        for (auto& g : grains) g.len = 0;
    }

    void retarget (int n) { note = n; target = (float) n; held = true; }
    void release() { held = false; if (mode != ModeKit) { amp.off(); fil.off(); mod.off(); } }
    void choke() { choking = true; }
    int chokeGroup() const { return pad < 0 ? 0 : (int) v (padParam (pad, PCHOKE)); }
    float currentPitch() const { return pitch; }
    bool isChoking() const { return choking; }

    // n <= 32. Adds into L/R and the per-pad sends.
    void render (const VoiceCtx& c, float* L, float* R, float* dl, float* rv, int n)
    {
        G = c.G;
        const float sr = c.sr, dt = (float) n / sr;
        float m[VNum] {};

        // --- Modulation
        const float fe = advance (fil, FA, n, sr), me = advance (mod, MA, n, sr);
        m[(int) v (MDEST)] += v (MDEP) * me * (0.5f + 0.5f * vel);
        for (int i = 0; i < 2; ++i)
        {
            const int o = i * (L2RATE - L1RATE);
            const int tr = (int) v (L1TRIG + o), wv = (int) v (L1WAVE + o);
            const float sb = syncBeats ((int) v (L1SYNC + o)), hzr = sb > 0 ? c.bpm / 60.f / sb : v (L1RATE + o);
            float x;
            if (tr == 0) { const double p = c.freePhase[i] + v (L1PH + o); x = lfoShape (wv, (float) (p - std::floor (p)), (uint32_t) p, 0); }
            else if (tr == 2) x = lhold[i];
            else
            {
                x = lfoShape (wv, juce::jmin (lph[i], 0.99999f), lcyc[i], 0);
                lph[i] += hzr * dt;
                if (lph[i] >= 1) { if (tr == 3) lph[i] = 1; else { lph[i] -= std::floor (lph[i]); ++lcyc[i]; } }
            }
            const float fd = v (L1FADE + o);
            m[(int) v (L1DEST + o)] += v (L1DEP + o) * x * (fd > 0.001f ? juce::jmin (1.f, t / fd) : 1.f);
        }
        m[(int) v (WDEST)] += v (WDEP) * c.wheel;
        m[(int) v (PDEST)] += v (PDEP) * c.press;
        t += dt;
        const float drift = v (DRIFT);
        wander += juce::jmin (1.f, dt * 2.5f) * (rng.bi() * 3.f - wander);

        // --- Pitch
        const float gl = v (GLIDE);
        pitch = gl > 0.001f ? pitch + (1.f - std::exp (-dt / (gl * 0.3f))) * (target - pitch) : target;
        float semis = v (TUNE) + v (FINE) * 0.01f + c.bend + 24.f * m[VPitch] * std::abs (m[VPitch]) + drift * (0.07f * offPitch + 0.05f * wander);
        semis += mode == ModeKit ? v (padParam (pad, PTUNE)) : pitch - root;
        const double inc = std::pow (2.0, semis / 12.0) * smp->sampleRate / sr;

        float l[32], r[32];
        if (mode == ModeGrain) renderGrains (l, r, n, inc, m, sr); else renderPlay (l, r, n, inc, m);

        // --- Drive, filters
        const float drv = juce::jlimit (0.f, 1.f, v (DRIVE) + m[VDrive]);
        const bool post = v (DRVPOS) > 0.5f;
        if (! post) saturate (l, r, n, drv, 0);

        if (pad >= 0)
        {
            saturate (l, r, n, v (padParam (pad, PDRV)), 2);
            const float pf = v (padParam (pad, PFILT));
            if (std::abs (pf) > 0.01f)
            {
                const float g = Tpt::coef (pf < 0 ? 18000.f * std::pow (0.006f, -pf) : 20.f * std::pow (400.f, pf), sr);
                for (int i = 0; i < n; ++i)
                {
                    padF[0].run (l[i], g, 1.1f); l[i] = pf < 0 ? padF[0].lp : padF[0].hp;
                    padF[1].run (r[i], g, 1.1f); r[i] = pf < 0 ? padF[1].lp : padF[1].hp;
                }
            }
        }

        const float oct = v (FENV) * 8.f * fe * lerp (1.f, vel, v (VELF)) + 6.f * m[VCut] + v (KEYT) * (mode == ModeKit ? 0.f : (pitch - 60.f) / 12.f) - v (VELF) * 2.5f * (1.f - vel) + drift * (0.35f * offCut + 0.12f * wander);
        const float fc = juce::jlimit (20.f, 20000.f, v (CUT) * std::pow (2.f, juce::jlimit (-12.f, 12.f, oct)));
        const float g1 = Tpt::coef (fc, sr);
        const float res = juce::jlimit (0.f, 1.f, v (RES) + m[VRes]), k = 2.f - 1.95f * res, mo = juce::jlimit (0.f, 1.f, v (MORPH) + m[VMorph]);
        const float base = juce::jlimit (20.f, 16000.f, v (BASE) * std::pow (2.f, 6.f * m[VBase]));
        const bool four = v (SLOPE) > 0.5f, useBase = base > 21.f, useF = fc < 19500.f || mo > 0.001f;
        if (first) { gz = g1; }
        if (useBase) { const float gb = Tpt::coef (base, sr); for (int i = 0; i < n; ++i) { hpf[0].run (l[i], gb, 1.35f); l[i] = hpf[0].hp; hpf[1].run (r[i], gb, 1.35f); r[i] = hpf[1].hp; } }
        if (useF)
        {
            const float step = (g1 - gz) / (float) n; float g = gz;
            const float trim = 1.f / (1.f + 0.6f * res);
            for (int i = 0; i < n; ++i)
            {
                g += step;
                svf[0][0].runWarm (l[i] * trim, g, k); l[i] = svf[0][0].morph (mo, k);
                svf[1][0].runWarm (r[i] * trim, g, k); r[i] = svf[1][0].morph (mo, k);
                if (four)
                {
                    svf[0][1].runWarm (l[i], g, 1.35f); l[i] = svf[0][1].morph (mo, 1.35f);
                    svf[1][1].runWarm (r[i], g, 1.35f); r[i] = svf[1][1].morph (mo, 1.35f);
                }
            }
        }
        gz = g1;
        if (post) saturate (l, r, n, drv, 0);

        // --- Amplitude
        float gain = lerp (1.f, vel * vel, v (VELA)) * dbGain (v (LEVEL)) * juce::jlimit (0.f, 2.f, 1.f + m[VVol]) * (1.f + 0.14f * drift * offLevel);
        float pan = v (PAN) + m[VPan] + 0.16f * drift * offPan;
        if (pad >= 0) { gain *= dbGain (v (padParam (pad, PLEV))); pan += v (padParam (pad, PPAN)); }
        pan = juce::jlimit (-1.f, 1.f, pan);
        const float gl1 = gain * std::cos ((pan + 1) * kTau / 8) * 1.41421f, gr1 = gain * std::sin ((pan + 1) * kTau / 8) * 1.41421f;
        if (first) { gL = gl1; gR = gr1; first = false; }
        const float sl = (gl1 - gL) / (float) n, srr = (gr1 - gR) / (float) n;

        const float aInc = 1.f / juce::jmax (sr * 0.0007f, v (AA) * sr), dk = Adsr::k (v (AD), sr), su = v (AS), rk = Adsr::k (juce::jmax (0.004f, v (AR)), sr);
        const float pd = pad >= 0 ? v (padParam (pad, PDEC)) : 6.f, pk = pad >= 0 && pd < 5.95f ? std::exp (-1.f / (pd * 0.3f * sr)) : 1.f;
        const float kk = 1.f / (0.004f * sr);
        const float sd = pad >= 0 ? v (padParam (pad, PSDLY)) : 0.f, srv = pad >= 0 ? v (padParam (pad, PSREV)) : 0.f;

        for (int i = 0; i < n; ++i)
        {
            float e;
            if (pad >= 0) { padEnv *= pk; e = padEnv * juce::jmin (1.f, amp.v + 0.02f); amp.v = juce::jmin (1.f, amp.v + 0.02f); }
            else e = amp.next (aInc, dk, su, rk);
            if (choking) { killGain -= kk; if (killGain <= 0) { active = false; killGain = 0; } }
            gL += sl; gR += srr;
            const float a = l[i] * e * killGain * gL, b = r[i] * e * killGain * gR;
            L[i] += a; R[i] += b;
            if (sd > 0) { dl[2 * i] += a * sd; dl[2 * i + 1] += b * sd; }
            if (srv > 0) { rv[2 * i] += a * srv; rv[2 * i + 1] += b * srv; }
        }
        gL = gl1; gR = gr1;
        if ((pad < 0 && amp.st == Adsr::Off) || (pad >= 0 && padEnv < 0.0001f) || (pad < 0 && amp.st == Adsr::D && su < 0.0001f && amp.v < 0.0001f)) active = false;
        if (mode != ModeGrain && ended) active = false;
    }

private:
    struct Grain { double pos = 0, inc = 1; float gl = 0, gr = 0; int age = 0, len = 0, lv = 0; };
    const Values* G = nullptr;
    LockVal locks[kMaxLocks]; int numLocks = 0;
    int mode = 0; float vel = 1, root = 60, target = 60, pitch = 60, t = 0;
    Adsr amp, fil, mod; float padEnv = 1, killGain = 1, endFade = 1; bool choking = false, first = true, ended = false;
    Tpt svf[2][2], hpf[2], padF[2]; float gz = 0.1f, gL = 0, gR = 0, drvX[4] {};
    float offPitch = 0, offCut = 0, offLevel = 0, offPan = 0, wander = 0;
    float lph[2] {}, lhold[2] {}; juce::uint32 lcyc[2] {};
    Random32 rng;
    double pos = -1, head = 0, spawn = 0; int dir = 1;
    std::array<Grain, 40> grains;

    inline float v (int p) const { for (int i = 0; i < numLocks; ++i) if (locks[i].param == p) return locks[i].value; return (*G)[(size_t) p]; }

    float advance (Adsr& e, int a, int n, float sr)
    {
        const float ai = 1.f / juce::jmax (1.f, v (a) * sr), d = Adsr::k (v (a + 1), sr), s = v (a + 2), r = Adsr::k (v (a + 3), sr);
        for (int i = 0; i < n; ++i) e.next (ai, d, s, r);
        return e.v;
    }

    // tanh with first-order antiderivative (less aliasing)
    static float lncosh (float x) { x = std::abs (x); return x + std::log1p (std::exp (-2.f * x)) - 0.69314718f; }
    void saturate (float* l, float* r, int n, float d, int slot)
    {
        if (d < 0.002f) { drvX[slot] = l[n - 1]; drvX[slot + 1] = r[n - 1]; return; }
        const float g = std::pow (40.f, d), comp = lerp (1.f, std::pow (g, -0.5f) * 1.25f, juce::jmin (1.f, d * 8.f));
        float* io[2] { l, r };
        for (int c = 0; c < 2; ++c)
        {
            float x1 = drvX[slot + c] * g, F1 = lncosh (x1);
            for (int i = 0; i < n; ++i)
            {
                const float x = io[c][i] * g, F = lncosh (x), dx = x - x1;
                io[c][i] = comp * (std::abs (dx) > 1e-2f ? (F - F1) / dx : std::tanh (0.5f * (x + x1)));
                x1 = x; F1 = F;
            }
            drvX[slot + c] = x1 / g;
        }
    }

    void renderPlay (float* l, float* r, int n, double inc, const float* m)
    {
        const double len = smp->length;
        const float stN = pad >= 0 ? v (padParam (pad, PSTART)) : v (START);
        const double end = pad >= 0 ? len : juce::jmax (16.0, (double) v (END) * len);
        const double st = juce::jlimit (0.0, juce::jmax (0.0, end - 16.0), (stN + m[VStart]) * len);
        const bool rev = pad < 0 && v (REV) > 0.5f;
        int loop = pad < 0 ? (int) v (LOOP) : 0;

        double ls = v (LSTART) * len, le = end;
        // In multisamples each zone uses its own loop if it has one
        if (mode == ModeMulti && smp->loopStart >= 0) { ls = smp->loopStart; le = juce::jmin (end, (double) smp->loopEnd); }
        // The parameter is a normalised float: unrounded, the loop can read one sample too many
        ls = std::round (ls); le = std::round (le);
        ls = juce::jmin (ls, le - 32.0);
        if (ls < 0 || le - ls < 32) loop = 0;
        const double ll = le - ls;
        double xf = v (XFADE) * 0.5 * ll;
        xf = rev ? juce::jmin (xf, len - le) : juce::jmin (xf, ls);
        if (loop == 2) xf = 0;

        if (pos < 0) { pos = rev ? end - 2 : st; dir = rev ? -1 : 1; }
        const int lv = Sample::levelFor (inc);
        const double fadeLen = juce::jmin (96.0 * inc, len * 0.25);

        for (int i = 0; i < n; ++i)
        {
            if (ended) { l[i] = r[i] = 0; continue; }
            float a, b;
            smp->read (lv, pos, a, b);
            if (loop > 0)
            {
                if (xf > 1 && dir > 0 && pos > le - xf && pos < le)
                {
                    const float x = (float) ((pos - (le - xf)) / xf); float a2, b2;
                    smp->read (lv, pos - ll, a2, b2);
                    const float g0 = std::sqrt (1 - x), g1 = std::sqrt (x);
                    a = a * g0 + a2 * g1; b = b * g0 + b2 * g1;
                }
                else if (xf > 1 && dir < 0 && pos < ls + xf && pos >= ls)
                {
                    const float x = (float) ((ls + xf - pos) / xf); float a2, b2;
                    smp->read (lv, pos + ll, a2, b2);
                    const float g0 = std::sqrt (1 - x), g1 = std::sqrt (x);
                    a = a * g0 + a2 * g1; b = b * g0 + b2 * g1;
                }
            }
            else
            {
                // Avoids clicks at the end point
                const double left = dir > 0 ? end - pos : pos - st;
                if (left < fadeLen && (dir < 0 || end < len - 1)) { const float g = (float) juce::jmax (0.0, left / fadeLen); a *= g; b *= g; }
            }
            l[i] = a; r[i] = b;
            pos += dir * inc;

            if (loop == 1)
            {
                if (dir > 0) { if (pos >= le) pos = ls + std::fmod (pos - ls, ll); }
                else if (pos < ls) pos = le - std::fmod (ls - pos, ll);
            }
            else if (loop == 2)
            {
                if (dir > 0 && pos >= le) { pos = juce::jmax (ls, 2 * le - pos); dir = -1; }
                else if (dir < 0 && pos < ls) { pos = juce::jmin (le - 1, 2 * ls - pos); dir = 1; }
            }
            else if (dir > 0 ? pos >= end : pos <= st) ended = true;
        }
        displayPos = (float) (pos / len);
    }

    static float window (float x, float shape)
    {
        const float e = 0.02f + 0.48f * shape;
        const float y = x < e ? x / e : x > 1 - e ? (1 - x) / e : 1.f;
        return y >= 1 ? 1.f : 0.5f - 0.5f * std::cos (0.5f * kTau * y);
    }

    void renderGrains (float* l, float* r, int n, double inc, const float* m, float sr)
    {
        const double len = smp->length, st = v (START) * len, end = juce::jmax (st + 64.0, v (END) * len), span = end - st;
        const float dens = juce::jlimit (0.5f, 200.f, v (GDENS) * std::pow (2.f, 3.f * m[VDens])), size = juce::jlimit (0.003f, 2.f, v (GSIZE) * 0.001f * std::pow (2.f, 3.f * m[VSize]));
        const float spray = juce::jlimit (0.f, 1.f, v (GSPRAY) + m[VSpray]), shape = v (GSHAPE), width = v (GWIDTH);
        head += v (GSCAN) * n * smp->sampleRate / sr;
        double base = (v (GPOS) + m[VPos]) * span + head;
        base -= std::floor (base / span) * span;
        displayPos = (float) ((st + base) / len);

        for (int i = 0; i < n; ++i) l[i] = r[i] = 0;
        const double every = sr / dens;
        while (spawn < n)
        {
            for (auto& g : grains)
                if (g.len == 0)
                {
                    const float gs = v (GPITCH) * rng.bi();
                    const bool back = rng.uni() < v (GREV);
                    const double gi = inc * std::pow (2.0, gs / 12.0);
                    double p = base + spray * rng.bi() * 0.5 * span;
                    p -= std::floor (p / span) * span;
                    g.len = juce::jmax (32, (int) (size * sr)); g.age = -(int) juce::jmax (0.0, spawn);
                    // If the grain would run past the end, move it earlier so it fits
                    const double need = gi * g.len;
                    p = st + (need < span ? juce::jmin (p, span - need) : 0.0);
                    g.pos = back ? p + juce::jmin (need, span) : p; g.inc = back ? -gi : gi; g.lv = Sample::levelFor (gi);
                    const float pn = width * rng.bi();
                    g.gl = std::cos ((pn + 1) * kTau / 8) * 1.41421f; g.gr = std::sin ((pn + 1) * kTau / 8) * 1.41421f;
                    break;
                }
            spawn += every * (1.0 + 0.7 * spray * rng.bi());
        }
        spawn -= n;

        const float norm = 1.f / std::sqrt (juce::jmax (1.f, dens * size * 0.6f));
        for (auto& g : grains)
        {
            if (g.len == 0) continue;
            const float il = 1.f / (float) g.len;
            for (int i = 0; i < n; ++i)
            {
                if (g.age++ < 0) continue;
                if (g.age >= g.len) { g.len = 0; break; }
                float a, b; smp->read (g.lv, g.pos, a, b); g.pos += g.inc;
                const float w = window ((float) g.age * il, shape) * norm;
                l[i] += a * w * g.gl; r[i] += b * w * g.gr;
            }
        }
    }
};
}
