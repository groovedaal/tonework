#pragma once
#include "Params.h"

namespace tw
{
struct LockVal { short param = -1; float value = 0; };
constexpr int kMaxLocks = 12, kMaxNotes = 8, kMaxSteps = 64;

struct Step
{
    int numNotes = 0;
    juce::uint8 notes[kMaxNotes] {};
    juce::uint8 vel = 100;
    juce::uint8 cond = 0;       // index into condNames()
    juce::uint8 retrig = 1;     // 1..8 hits within the step
    float length = 0.8f;        // in steps
    float micro = 0;            // -0.45..0.45 steps
    int numLocks = 0;
    LockVal locks[kMaxLocks];

    bool has (int n) const { for (int i = 0; i < numNotes; ++i) if (notes[i] == n) return true; return false; }
    void add (int n) { if (! has (n) && numNotes < kMaxNotes) notes[numNotes++] = (juce::uint8) n; }
    void remove (int n)
    {
        for (int i = 0; i < numNotes; ++i)
            if (notes[i] == n) { for (int j = i; j + 1 < numNotes; ++j) notes[j] = notes[j + 1]; --numNotes; return; }
    }
    const float* lock (int p) const { for (int i = 0; i < numLocks; ++i) if (locks[i].param == p) return &locks[i].value; return nullptr; }
    bool setLock (int p, float v)
    {
        for (int i = 0; i < numLocks; ++i) if (locks[i].param == p) { locks[i].value = v; return true; }
        if (numLocks >= kMaxLocks) return false;
        locks[numLocks++] = { (short) p, v };
        return true;
    }
    void clearLock (int p)
    {
        for (int i = 0; i < numLocks; ++i)
            if (locks[i].param == p) { for (int j = i; j + 1 < numLocks; ++j) locks[j] = locks[j + 1]; --numLocks; return; }
    }
};

struct Pattern { std::array<Step, kMaxSteps> steps; };

// Conditions: always, probabilities, first pass and A:B
inline const juce::StringArray& condNames()
{
    static const juce::StringArray n = []
    {
        juce::StringArray a { "Always", "10 %", "25 %", "33 %", "50 %", "67 %", "75 %", "90 %", U ("1st pass"), U ("Not 1st") };
        for (int b = 2; b <= 4; ++b) for (int i = 1; i <= b; ++i) a.add (juce::String (i) + ":" + juce::String (b));
        return a;
    }();
    return n;
}

inline bool condPasses (int cond, juce::int64 cycle, juce::int64 stepIndex)
{
    if (cond == 0) return true;
    if (cond <= 7)
    {
        static const float p[] { 1, 0.1f, 0.25f, 0.33f, 0.5f, 0.67f, 0.75f, 0.9f };
        auto x = (juce::uint64) stepIndex * 0x9E3779B97F4A7C15ull + 0x1234567ull;    // same result on every render
        x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 27; x *= 0x94D049BB133111EBull; x ^= x >> 31;
        return (float) (x >> 40) / 16777216.f < p[cond];
    }
    if (cond == 8) return cycle == 0;
    if (cond == 9) return cycle != 0;
    int c = cond - 10;
    for (int b = 2; b <= 4; ++b) { if (c < b) return cycle % b == c; c -= b; }
    return true;
}

struct Event { int offset; bool on; int note; float vel; int src; const Step* step; };

struct EventList
{
    std::array<Event, 192> e; int n = 0;
    void clear() { n = 0; }
    // Stable order; ending notes go before starting ones
    void add (const Event& x)
    {
        if (n >= (int) e.size()) return;
        int i = n++;
        while (i > 0 && (e[(size_t) i - 1].offset > x.offset || (e[(size_t) i - 1].offset == x.offset && e[(size_t) i - 1].on && ! x.on)))
        { e[(size_t) i] = e[(size_t) i - 1]; --i; }
        e[(size_t) i] = x;
    }
};

class Arp
{
public:
    void reset() { nHeld = 0; phase = 0; idx = 0; lastNote = -1; }
    void noteOn (int n, float v)
    {
        for (int i = 0; i < nHeld; ++i) if (held[(size_t) i].n == n) return;
        if (nHeld == 0) { phase = 0; idx = 0; }
        if (nHeld < (int) held.size()) held[(size_t) nHeld++] = { n, v };
    }
    void noteOff (int n)
    {
        for (int i = 0; i < nHeld; ++i)
            if (held[(size_t) i].n == n) { for (int j = i; j + 1 < nHeld; ++j) held[(size_t) j] = held[(size_t) j + 1]; --nHeld; return; }
    }
    void stop (EventList& out, int offset) { if (lastNote >= 0) out.add ({ offset, false, lastNote, 0, 2, nullptr }); lastNote = -1; }

    void collect (const Values& G, double beats, double samplesPerBeat, int base, int limit, EventList& out)
    {
        const double rate = divBeats ((int) G[ARATE]);
        auto toOff = [&] (double t) { return base + juce::jlimit (0, limit - 1, (int) (t * samplesPerBeat + 0.5)); };
        if (lastNote >= 0)
        {
            if (offIn < beats) { out.add ({ toOff (offIn), false, lastNote, 0, 2, nullptr }); lastNote = -1; }
            else offIn -= beats;
        }
        if (nHeld == 0) return;
        while (phase < beats)
        {
            if (lastNote >= 0) { out.add ({ toOff (phase), false, lastNote, 0, 2, nullptr }); lastNote = -1; }
            float v = 0.8f; const int n = pick ((int) G[ARP], (int) G[ARANGE], v);
            out.add ({ toOff (phase), true, n, v, 2, nullptr });
            lastNote = n;
            const double end = phase + rate * G[AGATE];
            if (end < beats) { out.add ({ toOff (end), false, n, 0, 2, nullptr }); lastNote = -1; }
            else offIn = end - beats;
            phase += rate;
        }
        phase -= beats;
    }

private:
    struct H { int n; float v; };
    std::array<H, 16> held; int nHeld = 0, idx = 0, lastNote = -1; double phase = 0, offIn = 0; juce::Random rnd { 7 };

    int pick (int mode, int range, float& vel)
    {
        std::array<H, 16> h = held;
        if (mode != 1) std::sort (h.begin(), h.begin() + nHeld, [] (const H& a, const H& b) { return a.n < b.n; });
        const int total = nHeld * juce::jmax (1, range); int i = 0;
        switch (mode)
        {
            case 3: i = total - 1 - idx % total; break;
            case 4: { const int cyc = juce::jmax (1, 2 * total - 2); i = idx % cyc; if (i >= total) i = cyc - i; break; }
            case 5: i = rnd.nextInt (total); break;
            default: i = idx % total; break;
        }
        ++idx;
        const auto& x = h[(size_t) (i % nHeld)];
        vel = x.v;
        return juce::jlimit (0, 127, x.n + 12 * (i / nHeld));
    }
};
}
