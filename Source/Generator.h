#pragma once
#include "Sequencer.h"

// Generates notes, beats or variations of the steps. It keeps no state: a step depends only on the
// pattern, the controls and the pass, so a bounce sounds like what you heard and the interface can
// draw the same steps that the engine plays.
namespace tw
{
enum GenMode { GenOff, GenNotes, GenBeats, GenSteps, GenAll };

inline bool generatesRhythm (const Values& v) { return (int) v[GEN] == GenBeats || (int) v[GEN] == GenAll; }

struct Generator
{
    const Pattern& pat; const Values& v; bool kit;

    // Semitones of each scale, as a bit mask
    static int scaleMask (int i)
    {
        static const int m[] { 0xfff, 0xab5, 0x5ad, 0x6ad, 0x5ab, 0xad5, 0x6b5, 0x295, 0x4a9, 0x555, 0x9ad, 0x18d };
        return m[juce::jlimit (0, 11, i)];
    }

    Step at (int i, juce::int64 pass) const
    {
        const auto& own = pat.steps[(size_t) i]; const int mode = (int) v[GEN];
        if (mode == GenOff) return own;
        const float density = v[GNDEN];
        const bool rhythm = mode == GenBeats || mode == GenAll || isEmpty();
        Step s = own;

        if (rhythm)
        {
            if (kit) beats (s, i, pass, density);
            else
            {
                s.numNotes = 0;
                const auto e = era (i, 0, pass);
                if (rnd (i, 1, e) < thin (weight (i), density)) { if (own.numNotes > 0) s = own; else s.add (nearestNote (i)); }
                if (s.numNotes > 0) s.vel = velocity (i, e, weight (i));
            }
        }
        if (s.numNotes == 0) return rhythm ? Step {} : s;
        if ((mode == GenNotes && ! (kit && rhythm)) || (mode == GenAll && ! kit)) notes (s, i, pass);
        if (mode == GenSteps || mode == GenAll) vary (s, i, pass, mode == GenAll ? density * 0.5f : density);
        return s;
    }

private:
    int length() const { return juce::jlimit (1, kMaxSteps, (int) v[SLEN]); }
    bool isEmpty() const { for (int i = 0; i < length(); ++i) if (pat.steps[(size_t) i].numNotes > 0) return false; return true; }

    float rnd (int step, int what, juce::int64 pass) const
    {
        auto h = (juce::uint32) (int) v[GNSEED] * 0x9e3779b1u ^ (juce::uint32) step * 0x85ebca6bu ^ (juce::uint32) what * 0xc2b2ae35u ^ (juce::uint32) pass * 0x27d4eb2fu;
        for (int k = 0; k < 2; ++k) { h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15; }
        return (float) (h >> 8) / 16777216.f;
    }
    // The last pass in which this part of the step was drawn again
    juce::int64 era (int step, int part, juce::int64 pass) const
    {
        const float change = v[GNCHG]; if (change <= 0.0001f) return 0;
        const auto oldest = juce::jmax ((juce::int64) 0, pass - 512);
        for (auto p = pass; p > oldest; --p) if (rnd (step, 900 + part, p) < change) return p;
        return pass - pass % 512;
    }
    // Low density keeps the strong places, high density fills in the weak ones
    static float thin (float w, float d) { return d < 0.5f ? 2 * d * w : w + (1 - w) * (2 * d - 1); }
    static float weight (int i) { return i % 16 == 0 ? 1.f : i % 4 == 0 ? 0.75f : i % 2 == 0 ? 0.55f : 0.3f; }
    juce::uint8 velocity (int i, juce::int64 e, float w) const { return (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (62 + 34 * w + 26 * rnd (i, 2, e))); }

    int lowest() const { return ((int) v[GNRANGE] > 2 ? 36 : 48) + (int) v[GNROOT]; }
    int nearestNote (int i) const
    {
        for (int k = 1; k <= length(); ++k) { const auto& s = pat.steps[(size_t) ((i - k + length()) % length())]; if (s.numNotes > 0) return s.notes[0]; }
        return lowest();
    }

    void beats (Step& s, int i, juce::int64 pass, float density) const
    {
        // How likely each pad is at each place of the bar, in the order of the factory kits
        static const float odds[kPads][16] {
            { 1, .04f, .12f, .2f, .08f, .06f, .35f, .3f, .7f, .08f, .45f, .1f, .06f, .12f, .3f, .1f },
            { 0, .02f, .02f, .08f, 1, .03f, .04f, .2f, .02f, .16f, .05f, .03f, 1, .03f, .08f, .16f },
            { 0, 0, 0, .04f, .3f, 0, 0, .05f, 0, .04f, 0, .05f, .35f, 0, .05f, .06f },
            { .06f, .1f, .16f, .35f, .04f, .1f, .35f, .08f, .08f, .2f, .3f, .28f, .04f, .1f, .3f, .16f },
            { .9f, .3f, .95f, .3f, .9f, .3f, .95f, .35f, .9f, .3f, .95f, .3f, .9f, .35f, .9f, .4f },
            { 0, 0, .12f, 0, 0, 0, .2f, 0, 0, 0, .15f, 0, 0, 0, .4f, .04f },
            { .02f, .02f, .03f, .05f, .02f, .03f, .06f, .08f, .03f, .04f, .08f, .1f, .08f, .25f, .22f, .3f },
            { .25f, .5f, .3f, .55f, .25f, .5f, .3f, .55f, .25f, .5f, .3f, .55f, .25f, .5f, .3f, .55f } };
        s.numNotes = 0; float loudest = 0;
        for (int p = 0; p < kPads; ++p)
        {
            const float w = odds[p][i % 16]; const auto e = era (i, 10 + p, pass);
            const float chance = density < 0.5f ? 2 * density * w : std::pow (w, 1.f - 0.6f * (2 * density - 1));
            if (w <= 0 || rnd (i, 20 + p, e) >= chance) continue;
            if (p == 5) s.remove (kPadBaseNote + 4);       // open hat instead of closed
            s.add (kPadBaseNote + p); loudest = juce::jmax (loudest, p == 4 || p == 7 ? w * 0.4f : w);
        }
        if (s.numNotes > 0) s.vel = velocity (i, era (i, 0, pass), loudest);
    }

    void notes (Step& s, int i, juce::int64 pass) const
    {
        const auto e = era (i, 30, pass); const float dice = rnd (i, 31, e);
        if (kit) { for (int n = 0; n < s.numNotes; ++n) s.notes[n] = (juce::uint8) (kPadBaseNote + (int) (rnd (i, 40 + n, e) * 7.999f)); return; }

        const int mask = scaleMask ((int) v[GNSCALE]), span = 12 * juce::jlimit (1, 4, (int) v[GNRANGE]);
        auto pull = [&] (int st) -> float
        {
            const int c = st % 12; if ((mask >> c & 1) == 0) return 0;
            const bool chord = c == 0 || c == 3 || c == 4 || c == 7;
            const float centre = 1.f - 0.6f * std::abs ((float) st / (float) span - 0.45f);        // the edges of the range come up less
            return (c == 0 ? 2.4f : c == 7 ? 1.8f : chord ? 1.6f : i % 4 == 0 ? 0.35f : 1.f) * centre;
        };
        float total = 0; for (int st = 0; st <= span; ++st) total += pull (st);
        float x = dice * total; int pick = 0;
        for (int st = 0; st <= span; ++st) { const float w = pull (st); if (w <= 0) continue; pick = st; if ((x -= w) < 0) break; }
        // Chords keep their shape: the whole chord moves with its first note
        const int first = s.notes[0], count = s.numNotes, target = lowest() + pick; int from[kMaxNotes]; for (int n = 0; n < count; ++n) from[n] = s.notes[n];
        s.numNotes = 0; for (int n = 0; n < count; ++n) s.add (inScale (target + from[n] - first, mask));
    }
    int inScale (int n, int mask) const
    {
        for (int d = 0; d < 12; ++d) for (int q : { n - d, n + d }) if (mask >> (((q - (int) v[GNROOT]) % 12 + 12) % 12) & 1) return juce::jlimit (0, 127, q);
        return n;
    }

    void vary (Step& s, int i, juce::int64 pass, float amount) const
    {
        const auto e = era (i, 50, pass);
        auto hit = [&] (int what, float odds) { return rnd (i, what, e) < odds * amount; };
        auto two = [&] (int what) { return rnd (i, what, e) * 2 - 1; };
        if (hit (51, 1.2f)) s.vel = (juce::uint8) juce::jlimit (20, 127, s.vel + (int) (two (52) * 38));
        if (hit (53, 0.35f)) s.retrig = (juce::uint8) (2 + (int) (rnd (i, 54, e) * 2.999f));
        if (hit (55, 0.7f)) s.length = juce::jlimit (0.1f, 4.f, s.length * std::pow (2.f, two (56) * 1.6f));
        if (hit (57, 0.5f)) s.micro = juce::jlimit (-0.45f, 0.45f, s.micro + two (58) * 0.09f);
        if (hit (59, 0.8f)) s.setLock (CUT, juce::jlimit (120.f, 20000.f, juce::jmin (v[CUT], 9000.f) * std::pow (2.f, two (60) * 1.8f)));
        if (hit (61, 0.6f)) s.setLock (PAN, juce::jlimit (-1.f, 1.f, v[PAN] + two (62) * 0.6f));
        if (hit (63, 0.25f)) s.setLock (SDLY, juce::jmin (1.f, v[SDLY] + 0.45f));
    }
};

class Sequencer
{
public:
    std::atomic<int> currentStep { -1 };
    std::atomic<int> currentPass { 0 };
    void reset() { nOff = 0; currentStep = -1; }

    void stop (EventList& out, int offset)
    {
        for (int i = 0; i < nOff; ++i) out.add ({ offset, false, off[(size_t) i].note, 0, 1, nullptr });
        nOff = 0; currentStep = -1;
    }

    // Emits what falls in [p0, p1) (quarter notes). transpose and velScale serve "Key held" mode.
    void collect (const Pattern& pat, const Values& G, double p0, double p1, double samplesPerBeat, int base, int limit,
                  EventList& out, int transpose, float velScale, bool kit)
    {
        const int len = juce::jlimit (1, kMaxSteps, (int) G[SLEN]);
        const double st = divBeats ((int) G[SRATE]);
        const double sw = (G[SWING] - 0.5) * 2.0;
        auto toOff = [&] (double t) { return base + juce::jlimit (0, limit - 1, (int) std::floor ((t - p0) * samplesPerBeat + 0.5)); };

        const Generator gen { pat, G, kit }; const bool generating = (int) G[GEN] != GenOff;
        const auto k0 = (juce::int64) std::floor (p0 / st) - 1, k1 = (juce::int64) std::floor (p1 / st) + 1;
        for (auto k = juce::jmax ((juce::int64) 0, k0); k <= k1; ++k)
        {
            const auto& s = generating ? generated (gen, k, len) : pat.steps[(size_t) (k % len)];
            if (s.numNotes == 0) continue;
            const double t0 = ((double) k + ((k & 1) ? sw : 0.0) + s.micro) * st;
            for (int r = 0; r < juce::jmax (1, (int) s.retrig); ++r)
            {
                const double t = juce::jmax (0.0, t0) + r * st / juce::jmax (1, (int) s.retrig);
                if (t < p0 || t >= p1 || ! condPasses (s.cond, k / len, k)) continue;
                const double dur = s.retrig > 1 ? juce::jmin ((double) s.length, 0.9 / s.retrig) : (double) s.length;
                for (int i = 0; i < s.numNotes; ++i)
                {
                    const int note = juce::jlimit (0, 127, s.notes[i] + (kit ? 0 : transpose));
                    out.add ({ toOff (t), true, note, s.vel / 127.f * velScale, 1, &s });
                    if (nOff < (int) off.size()) off[(size_t) nOff++] = { note, t + dur * st };
                }
            }
        }
        for (int i = 0; i < nOff;)
        {
            if (off[(size_t) i].t < p1)
            {
                out.add ({ toOff (juce::jmax (p0, off[(size_t) i].t)), false, off[(size_t) i].note, 0, 1, nullptr });
                off[(size_t) i] = off[(size_t) --nOff];
            }
            else ++i;
        }
        currentStep = (int) (juce::jmax ((juce::int64) 0, (juce::int64) std::floor (p0 / st)) % len);
        currentPass = (int) (juce::jmax ((juce::int64) 0, (juce::int64) std::floor (p0 / st)) / len);
    }
    // The controls and the pattern can only change between blocks
    void newBlock() { for (auto& m : made) m.k = -1; }

private:
    struct Made { juce::int64 k = -1; Step step; };
    std::array<Made, 8> made;      // events point into it until the end of their chunk
    const Step& generated (const Generator& g, juce::int64 k, int len)
    {
        auto& m = made[(size_t) (k & 7)];
        if (m.k != k) { m.step = g.at ((int) (k % len), k / len); m.k = k; }
        return m.step;
    }
    struct Off { int note; double t; };
    std::array<Off, 128> off; int nOff = 0;
};
}
