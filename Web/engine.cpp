// The plugin's own engine, exposed as C functions for WebAssembly.
#include "../Source/Engine.h"
#include <emscripten/emscripten.h>
using namespace tw;
#define API extern "C" EMSCRIPTEN_KEEPALIVE

static Engine* eng = nullptr;
static Values params {};
static Pattern pattern;
static Bank::Ptr bank = new Bank(), next = new Bank();
static juce::MidiBuffer midi;
static float outL[1024], outR[1024], info[64];
static int edits = 0; static float drawn[64 * 40];
static double rate = 48000, ppq = 0; static bool playing = false;

API void* mem (int n) { return std::malloc ((size_t) n); }
API void release (void* p) { std::free (p); }

API void start (double sr) { rate = sr; delete eng; eng = new Engine(); eng->prepare (sr); }
API float* values() { return params.data(); }
API float* left()  { return outL; }
API float* right() { return outR; }
API float* display() { return info; }

API void note (int on, int n, float vel) { midi.addEvent (on ? juce::MidiMessage::noteOn (1, n, vel) : juce::MidiMessage::noteOff (1, n), 0); }
API void wheel (int v) { midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, v), 0); }
API void silence() { eng->allNotesOff(); }
API void play (int on) { if (on && ! playing) ppq = 0; playing = on != 0; }

API void step (int i, int vel, int cond, int retrig, float len, float micro)
{
    auto& s = pattern.steps[(size_t) (i & 63)]; s = {}; ++edits;
    s.vel = (juce::uint8) vel; s.cond = (juce::uint8) cond; s.retrig = (juce::uint8) retrig; s.length = len; s.micro = micro;
}
API void stepNote (int i, int n) { pattern.steps[(size_t) (i & 63)].add (n); }
API void stepLock (int i, int p, float v) { if (p >= 0 && p < kNumParams) pattern.steps[(size_t) (i & 63)].setLock (p, v); }

API void process (int n)
{
    n = juce::jlimit (1, 1024, n);
    float* ch[] { outL, outR }; juce::AudioBuffer<float> b (ch, 2, n); b.clear();
    Engine::Transport t; t.bpm = params[BPM]; t.playing = playing; t.ppq = ppq;
    auto v = params; if (playing) v[SEQ] = 1;
    eng->process (b, midi, v, pattern, *bank, t); midi.clear();
    if (playing) ppq += n * t.bpm / 60.0 / rate;
    for (size_t i = 0; i < 24; ++i) { info[i] = eng->shown[i]; info[24 + i] = (float) eng->shownNote[i].load(); }
    for (size_t i = 0; i < 8; ++i) info[48 + i] = eng->padLight[i];
    info[56] = (float) eng->seq.currentStep.load(); info[57] = eng->peak[0]; info[58] = eng->peak[1];
}

// The steps the generator plays on this pass, for the page to draw. Null while nothing has changed.
API float* heard()
{
    static float last[10]; const float now[10] { params[GEN], params[GNDEN], params[GNCHG], params[GNSEED], params[GNROOT], params[GNSCALE], params[GNRANGE], params[SLEN], params[MODE], (float) (eng->seq.currentPass * 1000 + edits % 1000) };
    if ((int) params[GEN] == GenOff || std::equal (now, now + 10, last)) { if ((int) params[GEN] == GenOff) last[0] = 0; return nullptr; }
    std::copy (now, now + 10, last);
    const Generator g { pattern, params, (int) params[MODE] == ModeKit }; const int len = juce::jlimit (1, kMaxSteps, (int) params[SLEN]);
    for (int i = 0; i < kMaxSteps; ++i)
    {
        const auto s = i < len ? g.at (i, eng->seq.currentPass) : pattern.steps[(size_t) i]; auto* d = drawn + i * 40;
        *d++ = (float) s.numNotes; for (int n = 0; n < kMaxNotes; ++n) *d++ = s.notes[n];
        *d++ = s.vel; *d++ = s.cond; *d++ = s.retrig; *d++ = s.length; *d++ = s.micro; *d++ = (float) s.numLocks;
        for (int n = 0; n < kMaxLocks; ++n) { *d++ = s.locks[n].param; *d++ = s.locks[n].value; }
    }
    return drawn;
}

//--- Factory packs: the page downloads each one when it is needed
static std::map<juce::String, juce::MemoryBlock> packs;
const void* tw::factoryData (const juce::String& id, int& size)
{
    const auto p = packs.find (id); size = p == packs.end() ? 0 : (int) p->second.getSize();
    return size > 0 ? p->second.getData() : nullptr;
}
API void packPut (const char* id, const void* data, int size) { packs[id] = juce::MemoryBlock (data, (size_t) size); }

//--- Samples: built in one instance and copied, already decimated, to the one that plays
static std::vector<Zone> made; static std::vector<int> vels;

API void bankBegin() { next = new Bank(); next->single = bank->single; next->multi = bank->multi; for (int i = 0; i < 8; ++i) next->pads[i] = bank->pads[i]; }
API void bankClearMulti() { next->multi.clear(); }
API void bankCommit() { bank = next; }
static Sample::Ptr incoming;
API void sampleNew (int len, double sr, float root, int ls, int le) { incoming = new Sample(); incoming->length = len; incoming->sampleRate = sr; incoming->root = root; incoming->loopStart = ls; incoming->loopEnd = le; }
API float* sampleLevel (int l, int c, int chans, int n) { auto& b = incoming->level[l]; if (c == 0) b.setSize (chans, n); return b.getWritePointer (c); }
API void samplePut (int kind, int i, int lo, int hi, int vlo, int vhi)
{
    if (kind == 0) next->single = incoming; else if (kind == 1) next->pads[i & 7] = incoming;
    else { Zone z; z.sample = incoming; z.lo = lo; z.hi = hi; z.vlo = vlo; z.vhi = vhi; z.root = incoming->root; next->multi.push_back (z); }
}

API int make (int mode, int index)
{
    made.clear(); Bank b;
    if (mode == ModeKit) { factoryKit (factoryKits()[(size_t) index].id, b); for (auto& p : b.pads) { Zone z; z.sample = p; made.push_back (z); } }
    else if (mode == ModeMulti) { factoryMulti (factoryMultis()[(size_t) index].id, b); made = b.multi; }
    else { Zone z; z.sample = factorySingle (factorySingles()[(size_t) index].id); made.push_back (z); }
    return (int) made.size();
}
API void userBegin() { made.clear(); vels.clear(); }
API void userAdd (const char* name, float* l, float* r, int n, double sr)
{
    juce::AudioBuffer<float> b (r != nullptr ? 2 : 1, n); b.copyFrom (0, 0, l, n); if (r != nullptr) b.copyFrom (1, 0, r, n);
    const float pk = b.getMagnitude (0, n); if (pk > 1) b.applyGain (1 / pk);
    Zone z; z.sample = new Sample(); z.sample->build (std::move (b), sr); z.sample->name = juce::String::fromUTF8 (name);
    int note = 60, vel = -1; if (parseNoteName (z.sample->name, note, vel)) z.sample->root = (float) note;
    z.root = z.sample->root; made.push_back (z); vels.push_back (vel);
}
API int userEnd() { layoutZones (made, vels); return (int) made.size(); }

API const char* madeName (int i) { return made[(size_t) i].sample->name.toRawUTF8(); }
API double madeInfo (int i, int k)
{
    const auto& z = made[(size_t) i]; const auto& s = *z.sample;
    const double v[] { (double) s.length, s.sampleRate, s.root, (double) s.loopStart, (double) s.loopEnd, (double) s.level[0].getNumChannels(), (double) z.lo, (double) z.hi, (double) z.vlo, (double) z.vhi };
    return v[k];
}
API int madeSize (int i, int l) { return made[(size_t) i].sample->level[l].getNumSamples(); }
API const float* madeData (int i, int l, int c) { return made[(size_t) i].sample->level[l].getReadPointer (c); }
