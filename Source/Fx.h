#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <vector>
#include <array>

namespace tw
{
constexpr float kTau = 6.283185307f;

inline float dbGain (float db) { return db <= -59.9f ? 0.f : std::pow (10.f, db * 0.05f); }
inline float lerp (float a, float b, float t) { return a + (b - a) * t; }
inline float fastTanh (float x)
{
    x = juce::jlimit (-3.f, 3.f, x);
    return x * (27.f + x * x) / (27.f + 9.f * x * x);
}

struct Random32
{
    uint32_t s = 0x9e3779b9u;
    float uni() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) s * 2.3283064e-10f; }
    float bi()  { return uni() * 2.f - 1.f; }
};

// Delay line with 4-point interpolation
struct Delay
{
    std::vector<float> b; int w = 0, mask = 0;
    void prepare (int n) { int s = 16; while (s < n + 8) s <<= 1; b.assign ((size_t) s, 0.f); mask = s - 1; w = 0; }
    void clear() { std::fill (b.begin(), b.end(), 0.f); }
    void push (float x) { b[(size_t) w] = x; w = (w + 1) & mask; }
    float at (int d) const { return b[(size_t) ((w - d) & mask)]; }       // d=1: latest sample
    float read (float d) const
    {
        d = juce::jlimit (2.f, (float) mask - 3.f, d);
        const int i = (int) d; const float f = d - (float) i;
        const float ym = at (i - 1), y0 = at (i), y1 = at (i + 1), y2 = at (i + 2);
        const float c = 0.5f * (y1 - ym), v = y0 - y1, q = c + v, a = q + v + 0.5f * (y2 - y0);
        return (((a * f) - (q + a)) * f + c) * f + y0;
    }
};

// State variable filter (TPT)
struct Tpt
{
    float s1 = 0, s2 = 0, lp = 0, bp = 0, hp = 0;
    void reset() { s1 = s2 = 0; }
    static float coef (float fc, float sr) { return std::tan (3.14159265f * juce::jlimit (10.f, sr * 0.46f, fc) / sr); }
    inline void run (float x, float g, float k)
    {
        const float d = 1.f / (1.f + g * (g + k));
        hp = (x - (g + k) * s1 - s2) * d;
        const float v1 = g * hp; bp = v1 + s1; s1 = bp + v1;
        const float v2 = g * bp; lp = v2 + s2; s2 = lp + v2;
    }
    // Integrators that saturate a little, like the capacitors of an analogue filter
    inline void runWarm (float x, float g, float k) { run (x, g, k); s1 = soften (s1); s2 = soften (s2); }
    static float soften (float x) { const float a = juce::jlimit (-2.f, 2.f, x); return a - 0.03f * a * a * a; }
    float morph (float m, float k) const
    {
        return lp * juce::jmax (0.f, 1.f - 2.f * m) + bp * k * (1.f - std::abs (2.f * m - 1.f)) + hp * juce::jmax (0.f, 2.f * m - 1.f);
    }
};

struct OnePole { float z = 0; float lp (float x, float a) { z += a * (x - z); return z; } };
inline float opCoef (float fc, float sr) { return 1.f - std::exp (-kTau * fc / sr); }

//==============================================================================
// Tape-like finish for the whole instrument: fuller lows, rounded peaks with some even harmonics, softer top
struct Warmth
{
    float low[2] {}, top[2] {}, x1[2] {}, dc[2] {};
    void reset() { *this = {}; }
    static float lncosh (float x) { x = std::abs (x); return x + std::log1p (std::exp (-2.f * x)) - 0.69314718f; }
    inline float next (int c, float x, float w, float aLow, float aTop, float aDc)
    {
        low[c] += aLow * (x - low[c]);
        x += 0.28f * w * low[c];
        constexpr float room = 2.6f;                                                      // chords stay clear, peaks round off
        const float drive = 1.f + 1.6f * w, u = x * drive / room + 0.14f * w, d = u - x1[c];      // the offset adds even harmonics
        const float s = std::abs (d) > 1e-2f ? (lncosh (u) - lncosh (x1[c])) / d : std::tanh (0.5f * (u + x1[c]));
        x1[c] = u;
        float y = lerp (x, s * room / std::pow (drive, 0.85f), juce::jmin (1.f, w * 3.f));
        dc[c] += aDc * (y - dc[c]); y -= dc[c];
        top[c] += aTop * (y - top[c]);
        return y + 0.4f * w * (top[c] - y);
    }
};

//==============================================================================
// Reverb: input diffusers and an 8-delay network with a Hadamard matrix
struct Reverb
{
    float sr = 48000;
    Delay pre[2], ap[2][3], line[8];
    float lpz[8] {}, hpz[8] {}, ph = 0, sizeS = 0.6f, preS = 500;
    static constexpr float len[8] { 0.0297f, 0.0371f, 0.0411f, 0.0437f, 0.0533f, 0.0617f, 0.0683f, 0.0797f };
    static constexpr float apl[3] { 0.0047f, 0.0083f, 0.0127f };

    void prepare (float rate)
    {
        sr = rate;
        for (int c = 0; c < 2; ++c) { pre[c].prepare ((int) (sr * 0.25f)); for (auto& a : ap[c]) a.prepare ((int) (sr * 0.02f)); }
        for (auto& l : line) l.prepare ((int) (sr * 0.2f));
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { pre[c].clear(); for (auto& a : ap[c]) a.clear(); }
        for (auto& l : line) l.clear();
        for (int i = 0; i < 8; ++i) lpz[i] = hpz[i] = 0;
    }
    // Replaces L/R with the processed signal
    void process (float* L, float* R, int n, float size, float damp, float preMs)
    {
        const float t60 = 0.25f * std::pow (80.f, size);          // 0.25 s to 20 s
        const float dA = opCoef (lerp (14000.f, 900.f, damp), sr), hA = opCoef (70.f, sr);
        const float preT = juce::jmax (2.f, preMs * 0.001f * sr);
        float g[8];
        for (int s = 0; s < n; ++s)
        {
            sizeS += 0.0004f * (size - sizeS); preS += 0.001f * (preT - preS);
            const float scale = 0.45f + 1.25f * sizeS;
            if ((s & 15) == 0)
                for (int i = 0; i < 8; ++i) g[i] = std::pow (10.f, -3.f * len[i] * scale / t60);
            ph += 0.55f / sr; if (ph >= 1) ph -= 1;
            float in[2] { L[s], R[s] };
            for (int c = 0; c < 2; ++c)
            {
                pre[c].push (in[c]); float x = pre[c].read (preS);
                for (int k = 0; k < 3; ++k)
                {
                    const int d = (int) (apl[k] * (c ? 1.07f : 1.f) * sr);
                    const float z = ap[c][k].at (d), y = z - 0.62f * x;
                    ap[c][k].push (x + 0.62f * y); x = y;
                }
                in[c] = x;
            }
            float v[8];
            for (int i = 0; i < 8; ++i)
            {
                const float tri = std::abs (((ph + (float) i * 0.125f) - std::floor (ph + (float) i * 0.125f)) * 2.f - 1.f);
                float x = line[i].read (len[i] * scale * sr + tri * 14.f) * g[i];
                lpz[i] += dA * (x - lpz[i]); x = lpz[i];
                hpz[i] += hA * (x - hpz[i]); v[i] = x - hpz[i];
            }
            L[s] = 0.5f * (v[0] - v[2] + v[4] - v[6] + 0.5f * (v[1] - v[7]));
            R[s] = 0.5f * (v[1] - v[3] + v[5] - v[7] + 0.5f * (v[0] - v[6]));
            for (int h = 1; h < 8; h <<= 1)
                for (int i = 0; i < 8; i += h * 2)
                    for (int j = i; j < i + h; ++j) { const float a = v[j], b = v[j + h]; v[j] = a + b; v[j + h] = a - b; }
            for (int i = 0; i < 8; ++i) line[i].push (v[i] * 0.35355339f + in[i & 1] * 0.5f + 1e-20f);
        }
    }
};

//==============================================================================
struct FxLabels { const char* p[4]; };
inline const FxLabels& fxLabels (int type)
{
    static const FxLabels t[] {
        { { "-", "-", "-", "-" } },
        { { "Rate", "Depth", "Width", "Tone" } },
        { { "Rate", "Depth", "Feedback", "Delay" } },
        { { "Rate", "Depth", "Feedback", "Center" } },
        { { "Tone", "Resonance", "Damping", "Spread" } },
        { { "Shift", "Fine", "Feedback", "Spread" } },
        { { "Bits", "Rate", "Jitter", "Tone" } },
        { { "Gain", "Bias", "Tone", "Body" } },
        { { "Low", "Low mid", "High mid", "High" } },
        { { "Threshold", "Ratio", "Attack", "Release" } },
        { { "Wow", "Flutter", "Wear", "Drive" } },
        { { "Time", "Feedback", "Drive", "Tone" } },
        { { "Size", "Damping", "Pre-delay", "Brightness" } },
        { { "Cutoff", "Resonance", "Shape", "Drive" } },
        { { "Interval", "Window", "Feedback", "Spread" } } };
    return t[juce::jlimit (0, 14, type)];
}

class FxSlot
{
public:
    void prepare (float rate)
    {
        sr = rate;
        for (auto& x : d) x.prepare ((int) (sr * 2.6f));
        rev.prepare (sr);
        reset();
    }
    void reset()
    {
        for (auto& x : d) x.clear();
        rev.reset();
        for (auto& c : f) for (auto& x : c) x.reset();
        for (auto& c : hil) for (auto& x : c) x = {};
        for (auto& c : ph) for (float& x : c) x = 0;
        for (auto& c : op) for (auto& x : c) x.z = 0;
        fb[0] = fb[1] = 0; env = 0; hold[0] = hold[1] = 0; cnt = 0; lfo = lfo2 = 0; dly = -1; osc = 0;
    }
    // p: A, B, C, D, Mix (0..1)
    void process (float* L, float* R, int n, int newType, const float* p, float bpm)
    {
        if (newType != type)
        {
            // Short fade out before switching algorithm
            fade -= (float) n / (0.008f * sr);
            if (fade <= 0) { type = newType; reset(); fade = 0; for (int i = 0; i < 5; ++i) s[i] = p[i]; }
        }
        else fade = juce::jmin (1.f, fade + (float) n / (0.008f * sr));

        const float a = 1.f - std::exp (-(float) n / (0.012f * sr));
        for (int i = 0; i < 5; ++i) s[i] += a * (p[i] - s[i]);
        if (type == 0) return;

        float wl[64], wr[64];
        jassert (n <= 64);
        for (int i = 0; i < n; ++i) { wl[i] = L[i]; wr[i] = R[i]; }
        run (wl, wr, n, bpm);
        const float target = s[4] * fade, step = (target - mixS) / (float) n;
        // Pure insert effects crossfade with the dry signal; echo and reverb keep it intact up to halfway
        const bool parallel = type == 11 || type == 12;
        for (int i = 0; i < n; ++i)
        {
            mixS += step;
            const float dry = parallel ? juce::jmin (1.f, 2.f - 2.f * mixS) : 1.f - mixS;
            const float wet = parallel ? juce::jmin (1.f, 2.f * mixS) : mixS;
            L[i] = L[i] * dry + wl[i] * wet;
            R[i] = R[i] * dry + wr[i] * wet;
        }
        mixS = target;
    }

private:
    float sr = 48000; int type = 0; float s[5] {}, fade = 1, mixS = 0;
    Delay d[2]; Reverb rev; Tpt f[2][4]; OnePole op[2][3];
    float ph[2][12] {}, fb[2] {}, hold[2] {}, env = 0, cnt = 0, lfo = 0, lfo2 = 0, dly = -1, osc = 0;
    struct Ap { float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
                float run (float x, float c) { const float y = c * (x + y2) - x2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; } };
    Ap hil[2][8]; float hz1[2] {};
    Random32 rnd;

    static float sn (float p) { return std::sin (kTau * p); }
    static void wrap (float& p) { p -= std::floor (p); }

    void run (float* L, float* R, int n, float bpm)
    {
        float* io[2] { L, R };
        const float A = s[0], B = s[1], C = s[2], D = s[3];
        switch (type)
        {
            case 1: // Chorus
            {
                const float w = 0.05f * std::pow (100.f, A) / sr, dep = B * 0.006f * sr, base = 0.012f * sr, t = opCoef (600.f * std::pow (30.f, D), sr);
                for (int i = 0; i < n; ++i)
                {
                    lfo += w; wrap (lfo);
                    d[0].push (0.5f * (L[i] + R[i]) + 0.5f * C * (L[i] - R[i])); d[1].push (0.5f * (L[i] + R[i]) - 0.5f * C * (L[i] - R[i]));
                    for (int c = 0; c < 2; ++c)
                    {
                        float y = 0;
                        for (int v = 0; v < 3; ++v) y += d[c].read (base * (1.f + 0.35f * (float) v) + dep * (1.f + sn (lfo + (float) v / 3.f + (c ? 0.25f * C : 0.f))));
                        io[c][i] = op[c][0].lp (y * 0.55f, t);
                    }
                }
                break;
            }
            case 2: // Flanger
            {
                const float w = 0.02f * std::pow (250.f, A) / sr, dep = B * 0.004f * sr, base = (0.0003f + D * D * 0.008f) * sr, k = C * 0.94f;
                for (int i = 0; i < n; ++i)
                {
                    lfo += w; wrap (lfo);
                    for (int c = 0; c < 2; ++c)
                    {
                        const float x = io[c][i], y = d[c].read (base + dep * (1.f + sn (lfo + (c ? 0.25f : 0.f))));
                        d[c].push (fastTanh (x + y * k)); io[c][i] = (x + y) * 0.7f;
                    }
                }
                break;
            }
            case 3: // 8-stage phaser
            {
                const float w = 0.02f * std::pow (400.f, A) / sr, k = C * 0.88f;
                for (int i = 0; i < n; ++i)
                {
                    lfo += w; wrap (lfo);
                    for (int c = 0; c < 2; ++c)
                    {
                        const float fc = 120.f * std::pow (50.f, juce::jlimit (0.f, 1.f, D + 0.5f * B * sn (lfo + (c ? 0.2f : 0.f))));
                        const float g = std::tan (3.14159f * juce::jmin (fc, sr * 0.45f) / sr), a = (g - 1) / (g + 1);
                        const float x = io[c][i]; float y = x + fb[c] * k;
                        for (int j = 0; j < 8; ++j) { const float o = a * y + ph[c][j]; ph[c][j] = y - a * o; y = o; }
                        fb[c] = fastTanh (y); io[c][i] = (x + y) * 0.65f;
                    }
                }
                break;
            }
            case 4: // Tuned comb
            {
                const float f0 = 27.5f * std::pow (2.f, A * 6.f), k = 0.6f + 0.395f * B, da = opCoef (lerp (16000.f, 700.f, C), sr);
                for (int c = 0; c < 2; ++c)
                {
                    const float del = sr / (f0 * (1.f + (c ? 1.f : -1.f) * D * D * 0.06f));
                    for (int i = 0; i < n; ++i)
                    {
                        ph[c][0] += 0.002f * (del - ph[c][0]);
                        const float y = op[c][0].lp (d[c].read (ph[c][0]), da);
                        d[c].push (fastTanh (io[c][i] + y * k)); io[c][i] = y * 0.8f;
                    }
                }
                break;
            }
            case 5: // Frequency shifter (Niemitalo's IIR Hilbert)
            {
                static const float ca[4] { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f };
                static const float cb[4] { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f };
                const float bip = A * 2 - 1, shift = bip * std::abs (bip) * 2000.f + (B * 2 - 1) * 20.f;
                for (int i = 0; i < n; ++i)
                    for (int c = 0; c < 2; ++c)
                    {
                        float& p = ph[c][0];
                        p += shift * (c ? 1.f : 1.f - 2.f * (D > 0.5f ? (D - 0.5f) * 2.f : 0.f)) / sr; wrap (p);
                        const float x = io[c][i] + fb[c] * C * 0.9f;
                        float u = x, v = x;
                        for (int j = 0; j < 4; ++j) { u = hil[c][j].run (u, ca[j] * ca[j]); v = hil[c][j + 4].run (v, cb[j] * cb[j]); }
                        const float re = hz1[c]; hz1[c] = u;
                        const float y = re * std::cos (kTau * p) + v * sn (p);
                        fb[c] = fastTanh (y); io[c][i] = y;
                    }
                break;
            }
            case 6: // Degrader
            {
                const float levels = std::pow (2.f, lerp (16.f, 1.6f, A)) * 0.5f, rate = sr * std::pow (0.012f, B), t = opCoef (500.f * std::pow (40.f, D), sr);
                for (int i = 0; i < n; ++i)
                {
                    cnt += rate / sr * (1.f + C * 0.9f * rnd.bi());
                    if (cnt >= 1)
                    {
                        cnt -= std::floor (cnt);
                        for (int c = 0; c < 2; ++c) hold[c] = std::round (io[c][i] * levels) / levels;
                    }
                    for (int c = 0; c < 2; ++c) io[c][i] = op[c][0].lp (hold[c], t);
                }
                break;
            }
            case 7: // Saturator
            {
                const float g = std::pow (60.f, A), bias = (B - 0.5f) * 1.4f, off = std::tanh (bias), comp = 1.f / std::pow (g, 0.42f);
                const float t = opCoef (400.f * std::pow (45.f, C), sr), bod = opCoef (220.f, sr), dc = opCoef (8.f, sr);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        // 2x oversampling by linear interpolation
                        const float x = io[c][i] + op[c][1].lp (io[c][i], bod) * (D * 3.f - 1.f) * 0.6f;
                        const float y = 0.5f * (std::tanh (0.5f * (x + ph[c][1]) * g + bias) + std::tanh (x * g + bias)) - off;
                        ph[c][1] = x;
                        const float z = op[c][0].lp (y, t);
                        io[c][i] = (z - op[c][2].lp (z, dc)) * comp * 1.6f;
                    }
                break;
            }
            case 8: // 4 bands
            {
                static const float fc[3] { 180, 900, 4200 };
                float g[3], gain[4];
                for (int j = 0; j < 3; ++j) g[j] = Tpt::coef (fc[j], sr);
                for (int j = 0; j < 4; ++j) { const float v = s[j]; gain[j] = v < 0.5f ? 4.f * v * v : std::pow (10.f, (v - 0.5f) * 1.5f); }
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        float x = io[c][i], y = 0;
                        for (int j = 0; j < 3; ++j) { f[c][j].run (x, g[j], 2.f); y += f[c][j].lp * gain[j]; x -= f[c][j].lp; }
                        io[c][i] = y + x * gain[3];
                    }
                break;
            }
            case 9: // Compressor
            {
                const float th = -48.f * A, sl = 1.f - 1.f / (1.f + 19.f * B * B), at = 1.f - std::exp (-1.f / ((0.0002f + 0.08f * C * C) * sr)),
                            rl = 1.f - std::exp (-1.f / ((0.02f + 0.9f * D * D) * sr)), mk = std::pow (10.f, -th * sl * 0.55f / 20.f);
                for (int i = 0; i < n; ++i)
                {
                    const float x = juce::jmax (std::abs (L[i]), std::abs (R[i]));
                    const float over = juce::jmax (0.f, 20.f * std::log10 (x + 1e-6f) - th) * sl;
                    env += (over > env ? at : rl) * (over - env);
                    const float g = std::pow (10.f, -env / 20.f) * mk;
                    L[i] *= g; R[i] *= g;
                }
                break;
            }
            case 10: // Tape
            {
                const float t = opCoef (lerp (17000.f, 1800.f, C), sr), g = 1.f + 6.f * D, hp = opCoef (lerp (10.f, 180.f, C), sr);
                for (int i = 0; i < n; ++i)
                {
                    lfo += 0.7f / sr; wrap (lfo); lfo2 += 8.3f / sr; wrap (lfo2);
                    osc += 0.0004f * (rnd.bi() - osc);
                    const float del = 0.012f * sr + A * A * 0.0045f * sr * (sn (lfo) + 14.f * osc) + B * B * 0.0004f * sr * (sn (lfo2) + 0.4f * sn (lfo2 * 2 + 0.3f));
                    const float hiss = rnd.bi() * C * C * 0.004f;
                    for (int c = 0; c < 2; ++c)
                    {
                        d[c].push (io[c][i]);
                        float y = fastTanh (d[c].read (del) * g) / std::sqrt (g) + hiss;
                        y = op[c][0].lp (y, t); io[c][i] = y - op[c][1].lp (y, hp);
                    }
                }
                break;
            }
            case 11: // Saturated echo, always in tempo
            {
                static const float bt[] { 0.125f, 1.f/6, 0.25f, 1.f/3, 0.375f, 0.5f, 2.f/3, 0.75f, 1.f };
                const float beats = bt[juce::jlimit (0, 8, (int) (A * 8.99f))], target = juce::jmin (2.5f * sr, beats * 60.f / bpm * sr);
                if (dly < 0) dly = target;
                const float t = opCoef (500.f * std::pow (30.f, D), sr), g = 1.f + 5.f * C, hp = opCoef (90.f, sr);
                for (int i = 0; i < n; ++i)
                {
                    dly += 0.0002f * (target - dly);
                    const float y0 = d[0].read (dly), y1 = d[1].read (dly);
                    const float in[2] { L[i] + y1 * B * 1.02f, R[i] + y0 * B * 1.02f };
                    for (int c = 0; c < 2; ++c)
                    {
                        float x = fastTanh (in[c] * g) / g * (1.f + C * 0.6f);
                        x = op[c][0].lp (x, t); d[c].push (x - op[c][1].lp (x, hp));
                    }
                    L[i] = y0; R[i] = y1;
                }
                break;
            }
            case 12: // Reverb
            {
                rev.process (L, R, n, A, B, C * C * 200.f);
                const float t = opCoef (2500.f, sr), g = D * 2.f;
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i) { const float lo = op[c][0].lp (io[c][i], t); io[c][i] = 1.6f * (lo + (io[c][i] - lo) * g); }
                break;
            }
            case 13: // Filter
            {
                const float g = Tpt::coef (25.f * std::pow (720.f, A), sr), k = 2.f - 1.94f * B, dr = 1.f + 12.f * D * D;
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const float x = D > 0.001f ? fastTanh (io[c][i] * dr) / std::sqrt (dr) : io[c][i];
                        f[c][0].run (x, g, k); io[c][i] = f[c][0].morph (C, k);
                    }
                break;
            }
            case 14: // Pitch shifter
            {
                const float st = std::round ((A * 2 - 1) * 12.f), win = (0.02f + 0.13f * B) * sr;
                for (int c = 0; c < 2; ++c)
                {
                    const float ratio = std::pow (2.f, (st + (c ? 1.f : -1.f) * D * D * 0.35f) / 12.f);
                    for (int i = 0; i < n; ++i)
                    {
                        d[c].push (io[c][i] + fb[c] * C * 0.9f);
                        float& p = ph[c][0]; p += (1.f - ratio) / win; wrap (p);
                        const float q = p < 0.5f ? p + 0.5f : p - 0.5f;
                        const float y = d[c].read (4 + p * win) * (0.5f - 0.5f * std::cos (kTau * p)) + d[c].read (4 + q * win) * (0.5f - 0.5f * std::cos (kTau * q));
                        fb[c] = fastTanh (y); io[c][i] = y;
                    }
                }
                break;
            }
            default: break;
        }
    }
};
}
