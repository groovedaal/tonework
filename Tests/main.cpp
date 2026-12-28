// Engine, state and interface tests. Usage: ToneworkTests [output folder]
#include <thread>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <iostream>
#include <set>
using namespace tw;

static int fails = 0, total = 0;
#define CHECK(c, msg) do { ++total; if (! (c)) { ++fails; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

struct Head : juce::AudioPlayHead
{
    double ppq = 0, bpm = 120; bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setPpqPosition (ppq); i.setIsPlaying (playing); return i; }
};
struct Ev { double t; juce::MidiMessage m; };

static juce::AudioBuffer<float> render (ToneworkProcessor& p, double secs, std::vector<Ev> ev, double sr = 48000, int bs = 256, Head* h = nullptr)
{
    const int N = (int) (secs * sr); juce::AudioBuffer<float> out (2, N); out.clear();
    for (int pos = 0; pos < N; pos += bs)
    {
        const int n = juce::jmin (bs, N - pos); juce::AudioBuffer<float> b (2, n); juce::MidiBuffer m;
        for (auto& e : ev) { const int s = (int) (e.t * sr); if (s >= pos && s < pos + n) m.addEvent (e.m, s - pos); }
        p.processBlock (b, m);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, n);
        if (h && h->playing) h->ppq += n * h->bpm / 60.0 / sr;
    }
    return out;
}
static bool finite (const juce::AudioBuffer<float>& b) { for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > 1.0001f) return false; return true; }
static float rms (const juce::AudioBuffer<float>& b, double t0, double t1, double sr = 48000) { return b.getRMSLevel (0, (int) (t0 * sr), (int) ((t1 - t0) * sr)); }
static double pitchOf (const juce::AudioBuffer<float>& b, double t0, double lo, double hi, double sr = 48000)
{
    const int st = (int) (t0 * sr), W = 8192; const float* d = b.getReadPointer (0) + st; double best = -1, bl = 0; std::vector<double> ac;
    const int a = (int) (sr / hi), z = (int) (sr / lo);
    for (int l = a; l <= z; ++l) { double s = 0, e = 0, f = 0; for (int i = 0; i < W; ++i) { s += d[i] * d[i + l]; e += d[i] * d[i]; f += d[i + l] * d[i + l]; } ac.push_back (s / std::sqrt (e * f + 1e-12)); }
    for (size_t i = 1; i + 1 < ac.size(); ++i) if (ac[i] > best + 0.01) { best = ac[i]; const double q = 0.5 * (ac[i - 1] - ac[i + 1]) / (ac[i - 1] - 2 * ac[i] + ac[i + 1]); bl = (double) (a + (int) i) + q; }
    return sr / bl;
}
static void wav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr = 48000)
{
    f.deleteFile(); std::unique_ptr<juce::OutputStream> os = f.createOutputStream(); juce::WavAudioFormat w;
    if (auto wr = w.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24))) wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
static std::vector<int> onsets (const juce::AudioBuffer<float>& b, float th)
{
    std::vector<int> o; float env = 0; int quiet = 100000; const float* d = b.getReadPointer (0);
    for (int i = 0; i < b.getNumSamples(); ++i) { env = juce::jmax (std::abs (d[i]), env * 0.997f); if (std::abs (d[i]) > th && quiet > 1500) o.push_back (i); quiet = env > th ? 0 : quiet + 1; }
    return o;
}
static juce::MidiMessage on (int n, float v = 0.8f) { return juce::MidiMessage::noteOn (1, n, v); }
static juce::MidiMessage off (int n) { return juce::MidiMessage::noteOff (1, n); }
static void clean (ToneworkProcessor& p) { p.initPatch(); p.setValue (SREV, 0); p.setValue (GAIN, 0); p.setValue (DRIFT, 0); p.setValue (WARM, 0); p.engine.reset(); for (auto& v : p.engine.voices) v.kill(); }
static void snap (ToneworkEditor& e, const juce::File& f) { auto im = e.createComponentSnapshot (e.getLocalBounds(), true, 1.5f); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (im, o); }

// Parameter and preset table for the web version (Web/data.js)
static void dumpWeb (ToneworkProcessor& p, const juce::File& f)
{
    juce::Array<juce::var> ds, ps, fx, conds; auto obj = [] { return juce::DynamicObject::Ptr (new juce::DynamicObject()); };
    for (int i = 0; i < kNumParams; ++i)
    {
        const auto& d = defs()[(size_t) i]; auto o = obj();
        o->setProperty ("id", d.id); o->setProperty ("n", d.name); o->setProperty ("s", ui::shortName (i)); o->setProperty ("k", (int) d.kind); o->setProperty ("lo", d.lo); o->setProperty ("hi", d.hi); o->setProperty ("def", d.def);
        o->setProperty ("mid", fromNorm (i, 0.5f)); o->setProperty ("u", d.unit); o->setProperty ("lock", (d.flags & Lock) != 0);
        if (! d.choices.isEmpty()) { juce::Array<juce::var> c; for (auto& x : d.choices) c.add (x); o->setProperty ("c", c); }
        ds.add (o.get());
    }
    for (int i = 0; i < (int) ToneworkProcessor::factoryPresets().size(); ++i)
    {
        p.loadFactoryPreset (i); auto o = obj(), v = obj(); juce::Array<juce::var> st;
        for (int k = 0; k < kNumParams; ++k) if (std::abs (p.value (k) - defs()[(size_t) k].def) > 1e-5f && k != GAIN && k != BPM) v->setProperty (defs()[(size_t) k].id, p.value (k));
        for (int k = 0; k < kMaxSteps; ++k)
        {
            const auto s = p.step (k); if (s.numNotes == 0) continue;
            auto q = obj(), l = obj(); juce::Array<juce::var> n; for (int j = 0; j < s.numNotes; ++j) n.add ((int) s.notes[j]); for (int j = 0; j < s.numLocks; ++j) l->setProperty (defs()[(size_t) s.locks[j].param].id, s.locks[j].value);
            q->setProperty ("i", k); q->setProperty ("n", n); q->setProperty ("v", (int) s.vel); q->setProperty ("c", (int) s.cond); q->setProperty ("r", (int) s.retrig); q->setProperty ("len", s.length); q->setProperty ("m", s.micro); q->setProperty ("l", l.get()); st.add (q.get());
        }
        o->setProperty ("name", U (ToneworkProcessor::factoryPresets()[(size_t) i].name)); o->setProperty ("p", v.get()); o->setProperty ("steps", st);
        auto b = p.bank(); auto idx = [] (const std::vector<FactoryItem>& l, const juce::String& id) { for (size_t q = 0; q < l.size(); ++q) if (id == l[q].id) return (int) q; return 0; };
        const auto part = [] (const juce::String& s) { return juce::StringArray::fromTokens (s, ":", "")[1]; };
        o->setProperty ("src", juce::Array<juce::var> { idx (factorySingles(), part (b->single->source)), idx (factoryMultis(), part (b->multi[0].sample->source)), idx (factoryKits(), part (b->pads[0]->source)) });
        ps.add (o.get());
    }
    for (int i = 0; i < 15; ++i) { juce::Array<juce::var> l; for (auto* x : fxLabels (i).p) l.add (U (x)); fx.add (l); }
    for (auto& c : condNames()) conds.add (c);
    juce::Array<juce::var> names, ids; for (auto* l : { &factorySingles(), &factoryMultis(), &factoryKits() }) { juce::Array<juce::var> a, q; for (auto& x : *l) { a.add (U (x.name)); q.add (U (x.id)); } names.add (a); ids.add (q); }
    auto line = [] (const juce::String& n, const juce::Array<juce::var>& a) { juce::String s = "const " + n + " = [\n"; for (auto& x : a) s << "  " << juce::JSON::toString (x, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::singleLine).withEncoding (juce::JSON::Encoding::utf8)) << ",\n"; return s + "];\n"; };
    f.replaceWithText ("// Generated from the plugin: ToneworkTests folder web\n" + line ("DEFS", ds) + line ("PRESETS", ps) + line ("FXL", fx) + line ("CONDS", conds) + line ("FACTORY", names) + line ("SOUND_IDS", ids), false, false, "\n");
    // One script per pack, so that the page only downloads the sounds it uses
    const auto dir = f.getSiblingFile ("sounds"); dir.createDirectory();
    for (auto* l : { &factorySingles(), &factoryMultis(), &factoryKits() }) for (auto& x : *l)
    {
        int size = 0; const auto* data = factoryData (x.id, size);
        dir.getChildFile (U (x.id) + ".js").replaceWithText ("SOUNDS." + U (x.id) + " = \"" + juce::Base64::toBase64 (data, (size_t) size) + "\";\n", false, false, "\n");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out = argc > 1 ? juce::File (juce::String (argv[1])) : juce::File::getCurrentWorkingDirectory().getChildFile ("output"); out.createDirectory();
    ToneworkProcessor p; Head head; p.setPlayHead (&head);
    p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256);

    if (argc > 2 && juce::String (argv[2]) == "web") { dumpWeb (p, out.getChildFile ("data.js")); return 0; }

    std::cout << "Pitch\n";
    clean (p); p.useFactory (ModeSingle, "organ");
    for (int n : { 48, 60, 72, 79 })
    {
        for (auto& v : p.engine.voices) v.kill();
        auto b = render (p, 1.2, { { 0.0, on (n) } }); const double f = 440 * std::pow (2, (n - 69) / 12.0);
        const double got = pitchOf (b, 0.6, f * 0.8, f * 1.3); CHECK (std::abs (1200 * std::log2 (got / f)) < 8, "note " << n << ": " << got << " Hz, expected " << f);
    }
    std::cout << "Endless loop and release\n";
    { for (auto& v : p.engine.voices) v.kill(); auto b = render (p, 12, { { 0.0, on (60) }, { 10.0, off (60) } }); CHECK (rms (b, 9, 9.9) > 0.05f, "the loop dies out"); CHECK (rms (b, 11.5, 12) < 1e-4f, "the voice never ends"); 
      // The largest jump while looping must not exceed what the wave already has before repeating
      float mx = 0, ref = 0; int at = 0; const float* d = b.getReadPointer (0); for (int i = 9600; i < 9 * 48000; ++i) { auto& m = i < 144000 ? ref : mx; const float q = std::abs (d[i] - d[i - 1]); if (q > m) { m = q; at = i; } } CHECK (mx < ref * 1.15f, "click in the loop: " << mx << " versus " << ref << " at sample " << at); }

    std::cout << "Factory presets\n";
    {
        // The same sound twice must not take twice the memory, and a pack still in use must stay the same object
        Bank a, b; factoryMulti ("upright", a); factoryMulti ("upright", b);
        CHECK (a.multi.size() == b.multi.size() && a.multi[0].sample->level[0].getReadPointer (0) == b.multi[0].sample->level[0].getReadPointer (0), "factory audio is duplicated");
        const auto t0 = juce::Time::getMillisecondCounterHiRes(); Bank c; factoryMulti ("vibes", c);
        std::cout << "  vibraphone loads in " << juce::Time::getMillisecondCounterHiRes() - t0 << " ms\n";
        CHECK (a.multi[0].sample->level[0].getNumSamples() > 1000, "audio in use was dropped");
    }
    const auto& pr = ToneworkProcessor::factoryPresets(); double worst = 0;
    for (int i = 0; i < (int) pr.size(); ++i)
    {
        p.loadFactoryPreset (i); p.engine.reset(); for (auto& v : p.engine.voices) v.kill();
        const int m = (int) p.value (MODE); std::vector<Ev> ev; const bool seq = p.value (SEQ) > 0.5f; const juce::String nm = U (pr[(size_t) i].name);
        const bool low = nm == "Double Bass" || nm == "Low Circuit";
        if (! seq)
        {
            if (low) { const int q[] { 36, 36, 43, 39, 41, 36, 46, 43 }; for (int k = 0; k < 16; ++k) { ev.push_back ({ k * 0.25, on (q[k % 8], 0.9f) }); ev.push_back ({ k * 0.25 + 0.2, off (q[k % 8]) }); } }
            else { const int ch[3][4] { { 48, 60, 63, 67 }, { 44, 60, 63, 68 }, { 46, 58, 62, 65 } }; for (int k = 0; k < 3; ++k) for (int q = 0; q < 4; ++q) { ev.push_back ({ k * 2.4 + (m == ModeSingle && i == 0 ? q * 0.12 : 0), on (ch[k][q], 0.75f) }); ev.push_back ({ k * 2.4 + 2.2, off (ch[k][q]) }); } }
        }
        head.ppq = 0; head.bpm = 112; head.playing = seq;
        const auto t0 = juce::Time::getMillisecondCounterHiRes(); auto b = render (p, 10, ev, 48000, 256, &head); const double ms = juce::Time::getMillisecondCounterHiRes() - t0; worst = juce::jmax (worst, ms / 100);
        head.playing = false;
        const float pk = b.getMagnitude (0, b.getNumSamples());
        std::cout << "  " << nm << ": peak " << juce::Decibels::gainToDecibels (pk) << " dB, rms " << juce::Decibels::gainToDecibels (rms (b, 0, 7)) << " dB, CPU " << ms / 100 << " %\n";
        CHECK (finite (b), nm << " is not finite"); CHECK (rms (b, 0, 5) > 0.01f, nm << " is nearly silent"); CHECK (pk < 0.99f, nm << " clips");
        b.applyGainRamp (b.getNumSamples() - 24000, 24000, 1, 0); wav (out.getChildFile (juce::String (i + 1).paddedLeft ('0', 2) + " " + nm + ".wav"), b);
    }

    std::cout << "Generator\n";
    {
        clean (p); p.useFactory (ModeMulti, "kalimba"); p.setValue (MODE, ModeMulti); p.editPattern ([] (Pattern& t) { t = {}; for (int i : { 0, 3, 6, 10 }) t.steps[(size_t) i].add (60); });
        auto values = [&] { Values v {}; for (int i = 0; i < kNumParams; ++i) v[(size_t) i] = p.value (i); return v; };
        auto same = [] (const Step& a, const Step& b) { return a.numNotes == b.numNotes && std::equal (a.notes, a.notes + a.numNotes, b.notes) && a.vel == b.vel && a.retrig == b.retrig && a.numLocks == b.numLocks; };
        const auto own = p.pattern(); auto v = values();
        { Generator g { own, v, false }; bool eq = true; for (int i = 0; i < 16; ++i) eq &= same (g.at (i, 5), own.steps[(size_t) i]); CHECK (eq, "off changes the pattern"); }

        v[GEN] = GenNotes; v[GNSCALE] = 2; v[GNROOT] = 9; v[GNRANGE] = 2; v[GNCHG] = 1;
        { Generator g { own, v, false }; int bad = 0, off = 0; std::set<int> heard;
          for (int pass = 0; pass < 200; ++pass) for (int i = 0; i < 16; ++i) { const auto s = g.at (i, pass); if ((s.numNotes > 0) != (own.steps[(size_t) i].numNotes > 0)) ++off; for (int n = 0; n < s.numNotes; ++n) { heard.insert (s.notes[n]); if (! (Generator::scaleMask (2) >> ((s.notes[n] - 9 + 120) % 12) & 1) || s.notes[n] < 57 || s.notes[n] > 81) ++bad; } }
          CHECK (bad == 0, bad << " generated notes out of the scale or range"); CHECK (off == 0, "Notes changes the rhythm"); CHECK (heard.size() > 8, "only " << heard.size() << " different notes"); }

        v[GEN] = GenBeats; int last = -1; bool rises = true;
        for (float d : { 0.f, 0.25f, 0.5f, 0.75f, 1.f }) { v[GNDEN] = d; Generator g { own, v, false }; int n = 0; for (int pass = 0; pass < 100; ++pass) for (int i = 0; i < 16; ++i) n += g.at (i, pass).numNotes > 0; rises &= n > last; last = n; if (d == 0.f) CHECK (n == 0, "density 0 plays"); if (d == 1.f) CHECK (n == 1600, "density 1 leaves gaps"); }
        CHECK (rises, "density does not add steps");
        v[GNDEN] = 0.5f; { Generator g { own, v, true }; int kick = 0, snare = 0; for (int pass = 0; pass < 100; ++pass) { kick += g.at (0, pass).has (36); snare += g.at (4, pass).has (37); } CHECK (kick > 95 && snare > 95, "the beat loses its kick or snare: " << kick << ", " << snare); }

        auto changed = [&] (float amount) { v[GEN] = GenAll; v[GNCHG] = amount; Generator g { own, v, false }; int n = 0; for (int pass = 1; pass < 60; ++pass) for (int i = 0; i < 16; ++i) n += ! same (g.at (i, pass), g.at (i, pass - 1)); return n; };
        const int none = changed (0), some = changed (0.1f), lots = changed (1); CHECK (none == 0 && some > 0 && some < lots, "change: " << none << ", " << some << ", " << lots);
        { v[GNCHG] = 0; auto w = v; w[GNSEED] = 2; Generator a { own, v, false }, b { own, w, false }; int n = 0; for (int i = 0; i < 16; ++i) n += ! same (a.at (i, 0), b.at (i, 0)); CHECK (n > 4, "the seed changes only " << n << " steps"); }

        // What is written plays exactly what was being generated
        p.setValue (SEQ, 1); p.setValue (GEN, GenAll); p.setValue (GNCHG, 0); p.setValue (GNDEN, 0.6f); p.setValue (DRIFT, 0);
        auto play = [&] { p.engine.reset(); for (auto& x : p.engine.voices) x.kill(); head = {}; head.playing = true; auto b = render (p, 4, {}, 48000, 256, &head); head.playing = false; return b; };
        const auto live = play(); p.writeGenerated(); CHECK (p.value (GEN) < 0.5f && p.canUndoWrite(), "writing does not stop the generator"); const auto written = play();
        float diff = 0; for (int i = 0; i < live.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (live.getSample (0, i) - written.getSample (0, i)));
        CHECK (rms (live, 0, 4) > 0.005f, "the generator is silent"); CHECK (diff < 1e-3f, "the written pattern differs by " << diff);
        p.undoWrite(); CHECK (p.value (GEN) > 3.5f && same (p.step (3), own.steps[3]) && same (p.step (1), own.steps[1]), "undo does not bring the pattern back");
        clean (p); p.setValue (GEN, 0);
    }

    std::cout << "Effects\n";
    for (int t = 1; t < 15; ++t)
        for (float v : { 0.f, 0.5f, 1.f })
        {
            clean (p); p.useFactory (ModeSingle, "organ"); p.setValue (F1T, (float) t); for (int k = 0; k < 4; ++k) p.setValue (F1A + k, v); p.setValue (F1M, 1);
            auto b = render (p, 1.5, { { 0.0, on (60, 1.f) } }); CHECK (finite (b), "effect " << t << " with " << v); const float r = rms (b, 0.5, 1.5);
            CHECK ((r > 0.002f || (t == 8 && v < 0.1f) || t == 13) && r < (t == 8 ? 0.95f : 0.8f), "effect " << t << " with " << v << ": rms " << r);
        }
    { clean (p); p.setValue (F1T, 9); p.setValue (F1A, 0); p.setValue (F1M, 1); }

    std::cout << "Sequencer\n";
    clean (p); p.useFactory (ModeKit, "studio"); p.setValue (MODE, ModeKit); p.setValue (SEQ, 1); p.setValue (VELA, 0);
    for (int bs : { 64, 480, 1024, 333 })
    {
        p.editPattern ([] (Pattern& t) { t = {}; for (int i = 0; i < 16; i += 4) t.steps[(size_t) i].add (kPadBaseNote + 3); });
        p.engine.reset(); for (auto& v : p.engine.voices) v.kill(); render (p, 0.1, {});
        head = {}; head.playing = true; auto b = render (p, 4, {}, 48000, bs, &head); head.playing = false; auto o = onsets (b, 0.05f);
        CHECK (o.size() == 8, "block " << bs << ": " << (int) o.size() << " hits, expected 8");
        for (size_t i = 1; i < o.size(); ++i) CHECK (std::abs (o[i] - o[i - 1] - 24000) <= 4, "block " << bs << " hit " << (int) i << " spaced " << o[i] - o[i - 1]);
    }
    p.editPattern ([] (Pattern& t) { t = {}; t.steps[0].add (kPadBaseNote + 3); t.steps[0].cond = 11; t.steps[8].add (kPadBaseNote + 3); t.steps[8].cond = 8; });
    { p.engine.reset(); render (p, 0.3, {}); head = {}; head.playing = true; auto b = render (p, 8, {}, 48000, 256, &head); head.playing = false; auto o = onsets (b, 0.05f); CHECK (o.size() == 3, "conditions: " << (int) o.size() << " hits, expected 3 (2:2 twice plus 1st pass)"); }
    { // Pad level lock on step 5
      p.editPattern ([] (Pattern& t) { t = {}; t.steps[0].add (kPadBaseNote + 3); t.steps[4].add (kPadBaseNote + 3); t.steps[4].setLock (padParam (3, PLEV), -60); });
      p.engine.reset(); render (p, 0.3, {}); head = {}; head.playing = true; auto b = render (p, 1, {}, 48000, 256, &head); head.playing = false; CHECK (onsets (b, 0.05f).size() == 1, "parameter lock has no effect"); }

    std::cout << "Hanging notes\n";
    clean (p); p.useFactory (ModeSingle, "cello");
    { juce::Random r (3); std::vector<Ev> ev; for (int i = 0; i < 600; ++i) { const double t = r.nextDouble() * 4; const int n = 40 + r.nextInt (40); ev.push_back ({ t, on (n, r.nextFloat()) }); ev.push_back ({ t + 0.05 + r.nextDouble() * 0.5, off (n) }); }
      for (float poly : { 0.f, 1.f, 2.f }) for (float arp : { 0.f, 2.f }) { p.engine.reset(); p.setValue (POLY, poly); p.setValue (ARP, arp); auto b = render (p, 8, ev); CHECK (finite (b), "not finite"); CHECK (rms (b, 7, 8) < 1e-3f, "hanging note, voices " << poly << " arp " << arp << ": " << rms (b, 7, 8)); } }

    std::cout << "Random parameters\n";
    { juce::Random r (99); for (int i = 0; i < 60; ++i) { for (int k = 0; k < kNumParams; ++k) if (k != GAIN && k != SEQ) p.setValue (k, fromNorm (k, r.nextFloat())); auto b = render (p, 0.5, { { 0.0, on (36 + r.nextInt (8)) }, { 0.1, on (60) }, { 0.2, on (90) }, { 0.3, off (60) } }, 48000, 1 + r.nextInt (700)); if (! finite (b)) { CHECK (false, "not finite in round " << i); break; } } CHECK (true, ""); }

    std::cout << "Sample rates\n";
    for (double sr : { 44100.0, 96000.0, 192000.0 }) { clean (p); p.prepareToPlay (sr, 512); p.setRateAndBufferSizeDetails (sr, 512); p.useFactory (ModeSingle, "organ"); auto b = render (p, 1.2, { { 0.0, on (69) } }, sr, 512); const double f = pitchOf (b, 0.6, 360, 560, sr); CHECK (std::abs (1200 * std::log2 (f / 440)) < 8, sr << ": " << f); }
    p.setRateAndBufferSizeDetails (48000, 256); p.prepareToPlay (48000, 256);

    std::cout << "Files and state\n";
    {
        juce::AudioBuffer<float> s (1, 24000); for (int i = 0; i < 24000; ++i) s.setSample (0, i, 0.5f * std::sin (kTau * 440.f * (float) i / 44100.f));
        auto dir = out.getChildFile ("tmp"); dir.createDirectory(); auto f = dir.getChildFile ("test_A3_v90.wav"); f.deleteFile(); { std::unique_ptr<juce::OutputStream> os = f.createOutputStream(); auto w = juce::WavAudioFormat().createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (1).withBitsPerSample (24)); w->writeFromAudioSampleBuffer (s, 0, 24000); }
        juce::String err; auto smp = loadFile (f, err); CHECK (smp != nullptr && smp->root == 69, "root read from the name"); clean (p); p.setSingle (smp); p.setValue (CUT, 1234); p.editPattern ([] (Pattern& t) { t.steps[3].add (64); t.steps[3].setLock (CUT, 500); t.steps[3].cond = 12; });
        juce::MemoryBlock mb; p.getStateInformation (mb); f.deleteFile(); dir.deleteRecursively();
        ToneworkProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize()); q.setRateAndBufferSizeDetails (48000, 256); q.prepareToPlay (48000, 256);
        CHECK (std::abs (q.value (CUT) - 1234) < 2, "cutoff " << q.value (CUT)); CHECK (q.bank()->single != nullptr && q.bank()->single->length == 24000, "the sample is not embedded in the state"); CHECK (q.pattern().steps[3].has (64) && q.pattern().steps[3].cond == 12 && q.pattern().steps[3].lock (CUT) != nullptr, "pattern");
        q.setValue (SREV, 0); q.setValue (CUT, 20000); q.setValue (DRIFT, 0); auto b = render (q, 0.6, { { 0.0, on (69) } }); const double hz = pitchOf (b, 0.1, 350, 550); CHECK (std::abs (1200 * std::log2 (hz / 440)) < 5, "pitch after reload " << hz);
        q.setStateInformation ("junk__", 6); render (q, 0.1, {});
        int n, v; CHECK (parseNoteName ("Piano C#3 v100", n, v) && n == 61 && v == 100, "C#3"); CHECK (parseNoteName ("strings_A-1_64", n, v) && n == 21, "A-1 " << n); CHECK (parseNoteName ("pad_048", n, v) && n == 48, "048"); CHECK (! parseNoteName ("Kick", n, v), "Kick is not a note"); CHECK (parseNoteName ("Bass-Eb2", n, v) && n == 51, "Eb2 " << n);
    }
    { // Value -> text -> value
      int bad = 0; for (int k = 0; k < kNumParams; ++k) for (float x : { 0.f, 0.3f, 0.77f, 1.f }) { auto* q = p.param (k); const float y = q->getValueForText (q->getText (q->convertTo0to1 (q->convertFrom0to1 (x)), 64)); if (std::abs (y - q->convertTo0to1 (q->convertFrom0to1 (x))) > 0.03f) { ++bad; if (bad < 6) std::cout << "  text: " << defs()[(size_t) k].id << " " << q->getText (x, 64) << " -> " << y << " of " << x << "\n"; } } CHECK (bad == 0, bad << " parameters don't round-trip through text"); }

    std::cout << "Interface\n";
    { ToneworkEditor e (p);
      auto shot = [&] (int preset, int page, int step, const char* n) { p.loadFactoryPreset (preset); juce::MessageManager::getInstance()->runDispatchLoopUntil (80); head = {}; head.playing = p.value (SEQ) > 0; render (p, 1.1, p.value (SEQ) > 0 ? std::vector<Ev> {} : std::vector<Ev> { { 0, on (48) }, { 0, on (60) }, { 0, on (67) } }, 48000, 256, &head); juce::MessageManager::getInstance()->runDispatchLoopUntil (80); e.content.showPage (page); e.content.shared.step = step; e.content.shared.changed(); snap (e, out.getChildFile (n)); e.content.shared.step = -1; p.engine.allNotesOff(); head.playing = false; };
      shot (9, 0, -1, "ui-sample.png"); shot (0, 1, -1, "ui-multi-mod.png"); shot (13, 0, 14, "ui-kit-step.png"); shot (10, 2, -1, "ui-grain-fx.png"); shot (15, 3, -1, "ui-sends.png"); shot (2, 0, -1, "ui-multi.png"); shot (16, 4, -1, "ui-generate.png");
      { // Hover and press only change colour. One of each, held still.
        p.loadFactoryPreset (13); juce::MessageManager::getInstance()->runDispatchLoopUntil (80); e.content.showPage (0);
        juce::Array<ui::Control*> dials; juce::Array<ui::Cap*> caps; for (auto* q : e.content.getChildren()) { if (auto* d = dynamic_cast<ui::Control*> (q); d != nullptr && d->isVisible()) dials.add (d); if (auto* b = dynamic_cast<ui::Cap*> (q); b != nullptr && b->isVisible()) caps.add (b); }
        const auto now = juce::Time::getCurrentTime(); auto at = [&] (juce::Component& q) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { 20, 20 }, {}, 1.f, 0, 0, 0, 0, &q, &q, now, { 20, 20 }, now, 1, false); };
        auto* over = dials[9]; auto* held = dials[12]; const float before = p.value (held->getParam()); over->mouseEnter (at (*over)); held->mouseEnter (at (*held)); held->mouseDown (at (*held)); caps[1]->setState (juce::Button::buttonOver); caps[4]->setState (juce::Button::buttonDown);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (250); snap (e, out.getChildFile ("ui-hover.png"));
        held->mouseUp (at (*held)); held->mouseExit (at (*held)); over->mouseExit (at (*over)); caps[1]->setState (juce::Button::buttonNormal); caps[4]->setState (juce::Button::buttonNormal);
        CHECK (juce::approximatelyEqual (before, p.value (held->getParam())), "a press without a drag moves the value"); }
      { // Printing the dots must not hold up the interface
        juce::Image im (juce::Image::ARGB, 2420, 1668, true); auto draw = [&] { const auto t = juce::Time::getMillisecondCounterHiRes(); juce::Graphics g (im); g.addTransform (juce::AffineTransform::scale (2)); e.paintEntireComponent (g, true); return juce::Time::getMillisecondCounterHiRes() - t; };
        p.loadFactoryPreset (9); juce::MessageManager::getInstance()->runDispatchLoopUntil (80); const double first = draw(), again = draw(); for (int k : { (int) CUT, (int) RES, (int) DRIVE, (int) LEVEL }) p.setValue (k, 0.4f); const double four = draw(); std::cout << "  whole window at 2x: " << first << " ms the first time, " << again << " ms after, " << four << " ms with four knobs moving\n"; CHECK (again < first + 20, "the printed pictures are not kept"); }
      e.content.showAbout (true); snap (e, out.getChildFile ("ui-about.png"));
      auto* panel = e.content.getComponentAt (600, 500); CHECK (dynamic_cast<ui::AboutPanel*> (panel) != nullptr, "the about panel does not cover the window");
      if (auto* a = dynamic_cast<ui::AboutPanel*> (panel)) { a->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); CHECK (! a->isVisible(), "Escape does not close the about panel"); } }

    std::cout << "State from another thread\n";
    { // Hosts may restore state off the message thread while the window is open
      ToneworkProcessor q; q.prepareToPlay (48000, 256);
      std::vector<juce::MemoryBlock> states (4);
      for (int i = 0; i < 4; ++i)
      {
          // No factory sounds inside, so restoring is quick and overlaps the interface as often as possible
          juce::ValueTree t ("TONEWORK_STATE"), sounds ("SOUNDS"), pad ("PAD");
          t.setProperty ("preset", "A name long enough to live on the heap, number " + juce::String (i), nullptr);
          pad.setProperty ("i", i, nullptr); pad.setProperty ("name", "Lost sample with a long name, number " + juce::String (i), nullptr);
          sounds.appendChild (pad, nullptr); t.appendChild (sounds, nullptr);
          juce::MemoryOutputStream os (states[(size_t) i], false); t.writeToStream (os);
      }
      ToneworkEditor e (q);
      std::atomic<bool> done { false }; std::atomic<int> restored { 0 };
      std::thread host ([&] { for (int i = 0; ! done; ++i) { const auto& m = states[(size_t) i % 4]; q.setStateInformation (m.getData(), (int) m.getSize()); ++restored; } });
      const auto until = juce::Time::getMillisecondCounter() + 4000;
      while (juce::Time::getMillisecondCounter() < until) { juce::MessageManager::getInstance()->runDispatchLoopUntil (5); e.createComponentSnapshot (e.getLocalBounds(), true, 0.5f); }
      done = true; host.join();
      CHECK (restored > 0, "state restored from another thread"); }

    std::cout << (fails ? "FAILURES: " : "All good: ") << (fails ? fails : total) << " of " << total << "\n";
    return fails ? 1 : 0;
}
