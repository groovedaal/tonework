#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace tw;

//==============================================================================
namespace tw
{
const std::vector<Def>& defs()
{
    static const std::vector<Def> d = []
    {
        auto split = [] (const char* s) { juce::StringArray a; if (*s) a.addTokens (U (s), "|", ""); return a; };
        std::vector<Def> v;
#define X(e, id, nm, kind, lo, hi, def, mid, unit, ch, fl) v.push_back ({ id, U (nm), kind, (float) (lo), (float) (hi), (float) (def), (float) (mid), unit, split (ch), fl });
        TW_PARAMS (X)
#undef X
        for (int p = 0; p < kPads; ++p)
        {
            const auto n = juce::String (p + 1);
#define X(e, id, nm, kind, lo, hi, def, mid, unit, ch, fl) v.push_back ({ "p" + n + id, "Pad " + n + " " + U (nm), kind, (float) (lo), (float) (hi), (float) (def), (float) (mid), unit, split (ch), fl });
            TW_PADPARAMS (X)
#undef X
        }
        return v;
    }();
    return d;
}

static juce::NormalisableRange<float> rangeOf (const Def& d)
{
    juce::NormalisableRange<float> r (d.lo, d.hi, d.kind == Float ? 0.f : 1.f);
    if (d.kind == Float && d.mid > d.lo && d.mid < d.hi && std::abs (d.mid) > 0) r.setSkewForCentre (d.mid);
    else if (d.kind == Float && d.unit == "dB") r.setSkewForCentre (d.mid);
    return r;
}
static const juce::NormalisableRange<float>& cachedRange (int p)
{
    static const auto r = [] { std::vector<juce::NormalisableRange<float>> v; for (auto& d : defs()) v.push_back (rangeOf (d)); return v; }();
    return r[(size_t) p];
}
float toNorm (int p, float v)   { auto& d = defs()[(size_t) p]; return cachedRange (p).convertTo0to1 (juce::jlimit (d.lo, d.hi, v)); }
float fromNorm (int p, float n) { auto& r = cachedRange (p); return r.snapToLegalValue (r.convertFrom0to1 (juce::jlimit (0.f, 1.f, n))); }

juce::String formatValue (int p, float v)
{
    const auto& d = defs()[(size_t) p];
    if (! d.choices.isEmpty()) return d.choices[juce::jlimit (0, d.choices.size() - 1, juce::roundToInt (v))];
    if (d.kind == Int) return juce::String (juce::roundToInt (v)) + (d.unit.isNotEmpty() ? " " + d.unit : "");
    const auto& u = d.unit;
    if (u == "%")  return juce::String (juce::roundToInt (v * 100)) + " %";
    if (u == "dB") return v <= -59.9f ? juce::String ("-inf dB") : juce::String (v, 1) + " dB";
    if (u == "Hz") return v >= 1000 ? juce::String (v / 1000, v >= 10000 ? 1 : 2) + " kHz" : juce::String (v, v < 10 ? 2 : v < 100 ? 1 : 0) + " Hz";
    if (u == "s")  return v < 1 ? juce::String (v * 1000, v < 0.01f ? 1 : 0) + " ms" : juce::String (v, 2) + " s";
    if (u == "decay") return v >= 5.95f ? "Full" : v < 1 ? juce::String (juce::roundToInt (v * 1000)) + " ms" : juce::String (v, 2) + " s";
    if (u == "pan") { const int n = juce::roundToInt (std::abs (v) * 100); return n == 0 ? "Center" : juce::String (n) + (v < 0 ? " L" : " R"); }
    if (u == "morph") return v < 0.02f ? "Low pass" : v > 0.98f ? "High pass" : std::abs (v - 0.5f) < 0.02f ? "Band pass" : juce::String (juce::roundToInt (v * 100)) + " %";
    if (u == "lphp") return std::abs (v) < 0.01f ? "Open" : juce::String (juce::roundToInt (std::abs (v) * 100)) + (v < 0 ? " LP" : " HP");
    return juce::String (v, u == "x" ? 2 : 1) + (u.isNotEmpty() ? " " + u : "");
}
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout ToneworkProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    const auto& ds = defs();
    for (int i = 0; i < (int) ds.size(); ++i)
    {
        const auto& d = ds[(size_t) i];
        const juce::ParameterID id { d.id, 1 };
        if (! d.choices.isEmpty() && d.kind == Choice)
            l.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, d.choices, (int) d.def));
        else if (d.kind == Bool)
            l.add (std::make_unique<juce::AudioParameterBool> (id, d.name, d.def > 0.5f));
        else if (d.kind == Int)
            l.add (std::make_unique<juce::AudioParameterInt> (id, d.name, (int) d.lo, (int) d.hi, (int) d.def));
        else
            l.add (std::make_unique<juce::AudioParameterFloat> (id, d.name, rangeOf (d), d.def,
                juce::AudioParameterFloatAttributes().withStringFromValueFunction ([i] (float v, int) { return formatValue (i, v); })
                    .withValueFromStringFunction ([i] (const juce::String& s)
                    {
                        const auto& u = defs()[(size_t) i].unit;
                        float v = s.replaceCharacter (',', '.').getFloatValue();
                        if (u == "%" || u == "pan" || u == "morph" || u == "lphp") v *= 0.01f;
                        if (u == "pan" && s.containsIgnoreCase ("L")) v = -v;
                        if (u == "lphp" && s.containsIgnoreCase ("LP")) v = -v;
                        if (u == "Hz" && s.containsIgnoreCase ("k")) v *= 1000;
                        if ((u == "s" || u == "decay") && s.containsIgnoreCase ("ms")) v *= 0.001f;
                        if (u == "decay" && s.containsIgnoreCase ("Full")) v = 6;
                        if (s == "Center" || s == "Open") v = 0;
                        if (s == "Low pass") v = 0;
                        if (s == "High pass") v = 1;
                        if (s == "Band pass") v = 0.5f;
                        if (u == "dB" && s.containsIgnoreCase ("inf")) v = -60;
                        return v;
                    })));
    }
    return l;
}

ToneworkProcessor::ToneworkProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TONEWORK", layout())
{
    const auto& ds = defs();
    for (size_t i = 0; i < ds.size(); ++i)
    {
        raw[i] = apvts.getRawParameterValue (ds[i].id);
        params[i] = apvts.getParameter (ds[i].id);
    }
    loadFactoryPreset (0);
    startTimerHz (2);
}

ToneworkProcessor::~ToneworkProcessor() { stopTimer(); pool.removeAllJobs (true, 10000); }

void ToneworkProcessor::prepareToPlay (double sr, int) { engine.prepare (sr); keyboard.reset(); wasInternal = false; }
void ToneworkProcessor::reset() { engine.allNotesOff(); }

bool ToneworkProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono();
}

void ToneworkProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buf.getNumSamples();
    keyboard.processNextMidiBuffer (midi, 0, n, true);
    buf.clear();
    if (n == 0) return;

    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOnOrOff())
        {
            const auto w = noteFifo.write (1);
            if (w.blockSize1 > 0) noteData[(size_t) w.startIndex1] = msg.isNoteOn() ? msg.getNoteNumber() + 1 : -(msg.getNoteNumber() + 1);
        }
    }

    for (size_t i = 0; i < raw.size(); ++i) block[i] = raw[i]->load (std::memory_order_relaxed);
    {
        const juce::SpinLock::ScopedTryLockType l (patLock);
        if (l.isLocked() && patDirty) { live = edit; patDirty = false; }
    }
    Bank::Ptr b;
    {
        const juce::SpinLock::ScopedLockType l (bankLock);     // only guards a pointer swap
        b = shared;
    }
    if (b == nullptr) return;

    Engine::Transport t; t.bpm = block[BPM];
    bool host = false;
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
        {
            if (auto bpm = p->getBpm(); bpm && *bpm > 1) t.bpm = *bpm;
            if (auto q = p->getPpqPosition()) { host = true; t.ppq = *q; t.playing = p->getIsPlaying() && *q >= 0; }
        }
    hostHasTransport = host; hostPlaying = t.playing;
    const bool internal = internalPlay && ! t.playing;
    if (internal)
    {
        if (! wasInternal) internalPpq = 0;
        t.playing = true; t.ppq = internalPpq; internalPpq += n * t.bpm / 60.0 / getSampleRate();
        block[SEQ] = 1;     // the play button always runs the pattern
    }
    wasInternal = internal;

    engine.process (buf, midi, block, live, *b, t);
    midi.clear();
}

//==============================================================================
void ToneworkProcessor::setValue (int p, float v, bool gesture)
{
    auto* q = param (p);
    if (gesture) q->beginChangeGesture();
    q->setValueNotifyingHost (q->convertTo0to1 (v));
    if (gesture) q->endChangeGesture();
}

void ToneworkProcessor::editPattern (const std::function<void (Pattern&)>& fn)
{
    const juce::ScopedLock sl (stateLock);
    undoGen = 0;       // undoing would lose this edit
    auto copy = edit;
    fn (copy);
    const juce::SpinLock::ScopedLockType l (patLock);
    edit = copy; patDirty = true;
}

Pattern ToneworkProcessor::heardPattern() const
{
    const auto own = pattern(); Values v {};
    for (int i = 0; i < kNumMain; ++i) v[(size_t) i] = value (i);
    if ((int) v[GEN] == GenOff) return own;
    const Generator g { own, v, (int) v[MODE] == ModeKit }; auto p = own;
    for (int i = 0, n = juce::jlimit (1, kMaxSteps, (int) v[SLEN]); i < n; ++i) p.steps[(size_t) i] = g.at (i, engine.seq.currentPass);
    return p;
}
void ToneworkProcessor::writeGenerated()
{
    const int gen = (int) value (GEN); if (gen == GenOff) return;
    const auto heard = heardPattern(); beforeWrite = pattern();
    editPattern ([&] (Pattern& p) { p = heard; }); setValue (GEN, 0); undoGen = gen;
}
void ToneworkProcessor::undoWrite()
{
    const int gen = undoGen.exchange (0); if (gen == 0) return;
    editPattern ([this] (Pattern& p) { p = beforeWrite; }); setValue (GEN, (float) gen);
}

void ToneworkProcessor::publish (Bank::Ptr b)
{
    const juce::ScopedLock sl (stateLock);
    keepBanks.push_back (b);
    auto keep = [this] (const Sample::Ptr& s)
    {
        if (s != nullptr && std::find (keepSamples.begin(), keepSamples.end(), s) == keepSamples.end()) keepSamples.push_back (s);
    };
    keep (b->single); for (auto& p : b->pads) keep (p); for (auto& z : b->multi) keep (z.sample);
    const juce::SpinLock::ScopedLockType l (bankLock);
    shared = b;
}

void ToneworkProcessor::timerCallback()
{
    const juce::ScopedLock sl (stateLock);
    keepBanks.erase (std::remove_if (keepBanks.begin(), keepBanks.end(), [] (const Bank::Ptr& b) { return b->getReferenceCount() == 1; }), keepBanks.end());
    keepSamples.erase (std::remove_if (keepSamples.begin(), keepSamples.end(), [] (const Sample::Ptr& s) { return s->getReferenceCount() == 1; }), keepSamples.end());
}

static Bank::Ptr copyOf (const Bank::Ptr& b)
{
    Bank::Ptr n = new Bank();
    if (b != nullptr)
    {
        n->single = b->single; n->multi = b->multi; n->multiName = b->multiName; n->kitName = b->kitName;
        for (int i = 0; i < 8; ++i) n->pads[i] = b->pads[i];
    }
    return n;
}

void ToneworkProcessor::setSingle (Sample::Ptr s, bool applyLoop)
{
    if (s == nullptr) return;
    auto b = copyOf (bank()); b->single = s; publish (b);
    if (! applyLoop) return;
    setValue (START, 0); setValue (END, 1);
    if (s->loopStart >= 0 && s->loopEnd > s->loopStart && s->loopEnd <= s->length)
    {
        setValue (LSTART, (float) s->loopStart / (float) s->length);
        setValue (END, (float) s->loopEnd / (float) s->length);
        setValue (LOOP, 1);
        // The file's loop is already prepared
        setValue (XFADE, 0);
    }
    else setValue (LOOP, 0);
}

void ToneworkProcessor::setPad (int i, Sample::Ptr s)
{
    if (s == nullptr || i < 0 || i >= kPads) return;
    auto b = copyOf (bank()); b->pads[i] = s; b->kitName = "Custom kit"; publish (b);
}

void ToneworkProcessor::useFactory (int mode, const juce::String& id)
{
    if (mode == ModeKit)        { auto b = copyOf (bank()); factoryKit (id, *b); publish (b); }
    else if (mode == ModeMulti) { auto b = copyOf (bank()); factoryMulti (id, *b); publish (b); setValue (LOOP, id == "strings" || id == "organ" || id == "analog" ? 1.f : 0.f); setValue (END, 1); setValue (XFADE, 0); }
    else setSingle (factorySingle (id));
}

void ToneworkProcessor::loadFiles (const juce::Array<juce::File>& in, int pad)
{
    juce::Array<juce::File> files;
    for (auto& f : in)
    {
        if (f.isDirectory()) { auto k = f.findChildFiles (juce::File::findFiles, false); k.sort(); for (auto& c : k) if (isAudioFile (c)) files.add (c); }
        else if (isAudioFile (f)) files.add (f);
    }
    if (files.isEmpty()) { say (U ("No readable audio here (WAV, AIFF, FLAC, OGG).")); return; }

    const int mode = (int) value (MODE);
    juce::WeakReference<ToneworkProcessor> weak (this);
    loading = true;
    pool.addJob ([weak, files, mode, pad, firstUrlName = files[0].getParentDirectory().getFileName()]
    {
        juce::String err;
        std::vector<Zone> zones; std::vector<int> vels; std::vector<Sample::Ptr> list;
        const int limit = mode == ModeKit ? kPads : mode == ModeMulti ? 256 : 1;
        int skipped = 0;
        for (int i = 0; i < juce::jmin (limit, files.size()); ++i)
        {
            auto s = loadFile (files[i], err);
            if (s == nullptr) { ++skipped; continue; }
            if (mode == ModeMulti)
            {
                int note = 60, vel = -1; parseNoteName (s->name, note, vel);
                Zone z; z.sample = s; z.root = s->root; zones.push_back (z); vels.push_back (vel);
            }
            else list.push_back (s);
        }
        if (! zones.empty()) layoutZones (zones, vels);
        juce::MessageManager::callAsync ([weak, zones, list, mode, pad, err, skipped, firstUrlName]
        {
            auto* p = weak.get();
            if (p == nullptr) return;
            p->loading = false;
            if (zones.empty() && list.empty()) { p->say (err.isNotEmpty() ? err : U ("Couldn't load it.")); return; }
            if (mode == ModeMulti)
            {
                auto b = copyOf (p->bank()); b->multi = zones; b->multiName = firstUrlName; p->publish (b);
                p->say (juce::String (zones.size()) + (zones.size() == 1 ? " sample mapped across the keyboard" : " samples mapped across the keyboard"));
            }
            else if (mode == ModeKit)
                for (size_t i = 0; i < list.size(); ++i) p->setPad ((juce::jmax (0, pad) + (int) i) % kPads, list[i]);
            else p->setSingle (list[0]);
            if (skipped > 0) p->say (juce::String (skipped) + U (" files could not be read"));
            p->updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
        });
    });
}

//==============================================================================
static constexpr size_t kEmbedLimit = 96 * 1024 * 1024;

static void writeSample (juce::ValueTree& parent, const Sample::Ptr& s, juce::ValueTree extra, size_t& used)
{
    if (s == nullptr) return;
    extra.setProperty ("name", s->name, nullptr);
    extra.setProperty ("src", s->source, nullptr);
    extra.setProperty ("root", s->root, nullptr);
    extra.setProperty ("ls", s->loopStart, nullptr);
    extra.setProperty ("le", s->loopEnd, nullptr);
    if (! s->source.startsWith ("factory:") && used + s->flac.getSize() < kEmbedLimit)
    {
        extra.setProperty ("flac", juce::var (s->flac), nullptr);
        used += s->flac.getSize();
    }
    parent.appendChild (extra, nullptr);
}

static Sample::Ptr readSample (const juce::ValueTree& t, juce::String& missing)
{
    Sample::Ptr s;
    const juce::String src = t["src"];
    if (auto* mb = t["flac"].getBinaryData()) s = decode (*mb, t["name"], src, (float) t["root"]);
    else if (juce::File::isAbsolutePath (src))
    {
        const juce::File f (src);
        if (f.existsAsFile()) { juce::String e; s = loadFile (f, e); if (s != nullptr) s->root = (float) t["root"]; }
    }
    if (s == nullptr) { missing = t["name"].toString(); return {}; }
    s->loopStart = t["ls"]; s->loopEnd = t["le"];
    return s;
}

juce::ValueTree ToneworkProcessor::saveState()
{
    const juce::ScopedLock sl (stateLock);
    juce::ValueTree root ("TONEWORK_STATE");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("preset", getPresetName(), nullptr);
    root.setProperty ("presetIndex", getPresetIndex(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);

    juce::ValueTree seq ("PATTERN");
    for (int i = 0; i < kMaxSteps; ++i)
    {
        const auto& s = edit.steps[(size_t) i];
        if (s.numNotes == 0 && s.numLocks == 0) continue;
        juce::ValueTree t ("STEP");
        juce::StringArray notes, locks;
        for (int k = 0; k < s.numNotes; ++k) notes.add (juce::String ((int) s.notes[k]));
        for (int k = 0; k < s.numLocks; ++k) locks.add (defs()[(size_t) s.locks[k].param].id + "=" + juce::String (s.locks[k].value));
        t.setProperty ("i", i, nullptr); t.setProperty ("n", notes.joinIntoString (","), nullptr);
        t.setProperty ("v", (int) s.vel, nullptr); t.setProperty ("c", (int) s.cond, nullptr); t.setProperty ("r", (int) s.retrig, nullptr);
        t.setProperty ("l", s.length, nullptr); t.setProperty ("m", s.micro, nullptr);
        if (! locks.isEmpty()) t.setProperty ("k", locks.joinIntoString (";"), nullptr);
        seq.appendChild (t, nullptr);
    }
    root.appendChild (seq, nullptr);

    juce::ValueTree b ("SOUNDS"); size_t used = 0; const auto current = bank();
    writeSample (b, current->single, juce::ValueTree ("SAMPLE"), used);
    for (int i = 0; i < kPads; ++i) { juce::ValueTree t ("PAD"); t.setProperty ("i", i, nullptr); writeSample (b, current->pads[i], t, used); }
    b.setProperty ("kit", current->kitName, nullptr);
    b.setProperty ("multi", current->multiName, nullptr);
    if (! current->multi.empty() && current->multi[0].sample->source.startsWith ("factory:"))
        b.setProperty ("multiFactory", current->multi[0].sample->source.fromFirstOccurrenceOf (":", false, false), nullptr);
    else
        for (auto& z : current->multi)
        {
            juce::ValueTree t ("ZONE");
            t.setProperty ("lo", z.lo, nullptr); t.setProperty ("hi", z.hi, nullptr); t.setProperty ("vlo", z.vlo, nullptr); t.setProperty ("vhi", z.vhi, nullptr);
            t.setProperty ("zr", z.root, nullptr);
            writeSample (b, z.sample, t, used);
        }
    root.appendChild (b, nullptr);
    return root;
}

void ToneworkProcessor::restoreState (const juce::ValueTree& root)
{
    if (! root.hasType ("TONEWORK_STATE")) return;
    const juce::ScopedLock sl (stateLock);
    setPresetInfo (root["preset"].toString(), root["presetIndex"]);
    if (auto p = root.getChildWithName (apvts.state.getType()); p.isValid()) apvts.replaceState (p.createCopy());

    Pattern pat;
    for (auto t : root.getChildWithName ("PATTERN"))
    {
        const int i = t["i"];
        if (i < 0 || i >= kMaxSteps) continue;
        auto& s = pat.steps[(size_t) i];
        for (auto& n : juce::StringArray::fromTokens (t["n"].toString(), ",", "")) if (n.isNotEmpty()) s.add (juce::jlimit (0, 127, n.getIntValue()));
        s.vel = (juce::uint8) juce::jlimit (1, 127, (int) t["v"]); s.cond = (juce::uint8) juce::jlimit (0, condNames().size() - 1, (int) t["c"]);
        s.retrig = (juce::uint8) juce::jlimit (1, 8, (int) t["r"]); s.length = juce::jlimit (0.05f, 64.f, (float) t["l"]); s.micro = juce::jlimit (-0.45f, 0.45f, (float) t["m"]);
        for (auto& k : juce::StringArray::fromTokens (t["k"].toString(), ";", ""))
        {
            const auto id = k.upToFirstOccurrenceOf ("=", false, false);
            for (int p = 0; p < kNumParams; ++p)
                if (const auto& d = defs()[(size_t) p]; d.id == id && (d.flags & Lock)) s.setLock (p, juce::jlimit (d.lo, d.hi, k.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
        }
    }
    editPattern ([&] (Pattern& x) { x = pat; });

    const auto b = root.getChildWithName ("SOUNDS");
    if (b.isValid())
    {
        Bank::Ptr n = new Bank(); juce::String missing;
        n->kitName = b["kit"].toString(); n->multiName = b["multi"].toString();
        for (auto t : b)
        {
            const juce::String src = t["src"]; const bool fab = src.startsWith ("factory:");
            if (t.hasType ("SAMPLE")) n->single = fab ? factorySingle (src.fromFirstOccurrenceOf (":", false, false)) : readSample (t, missing);
            else if (t.hasType ("PAD"))
            {
                const int i = juce::jlimit (0, kPads - 1, (int) t["i"]);
                if (fab)
                {
                    auto parts = juce::StringArray::fromTokens (src, ":", "");
                    Bank tmp; factoryKit (parts[1], tmp);
                    n->pads[i] = tmp.pads[juce::jlimit (0, 7, parts[2].getIntValue())];
                }
                else n->pads[i] = readSample (t, missing);
            }
            else if (t.hasType ("ZONE"))
            {
                Zone z; z.lo = t["lo"]; z.hi = t["hi"]; z.vlo = t["vlo"]; z.vhi = t["vhi"]; z.root = (float) t["zr"];
                z.sample = readSample (t, missing);
                if (z.sample != nullptr) n->multi.push_back (z);
            }
        }
        if (b.hasProperty ("multiFactory")) factoryMulti (b["multiFactory"].toString(), *n);
        publish (n);
        if (missing.isNotEmpty()) say ("Missing sample: " + missing);
    }
}

void ToneworkProcessor::getStateInformation (juce::MemoryBlock& mb)
{
    juce::MemoryOutputStream os (mb, false);
    saveState().writeToStream (os);
}
void ToneworkProcessor::setStateInformation (const void* d, int n)
{
    if (d != nullptr && n > 0) restoreState (juce::ValueTree::readFromData (d, (size_t) n));
}

//==============================================================================
juce::File ToneworkProcessor::presetFolder() const
{
   #if JUCE_IOS
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Presets");
   #elif JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/Groovedaal/Tonework");
   #else
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Tonework/Presets");
   #endif
}
bool ToneworkProcessor::savePreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty() || ! presetFolder().createDirectory()) return false;
    setPresetInfo (clean, -1);
    juce::MemoryBlock mb; getStateInformation (mb);
    return presetFolder().getChildFile (clean + ".tonework").replaceWithData (mb.getData(), mb.getSize());
}
bool ToneworkProcessor::loadPreset (const juce::File& f)
{
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb)) return false;
    const auto t = juce::ValueTree::readFromData (mb.getData(), mb.getSize());
    if (! t.hasType ("TONEWORK_STATE")) return false;
    restoreState (t); setPresetInfo (f.getFileNameWithoutExtension(), -1);
    return true;
}

void ToneworkProcessor::initPatch()
{
    for (int i = 0; i < kNumParams; ++i) if (i != BPM && i != GAIN) setValue (i, defs()[(size_t) i].def);
    editPattern ([] (Pattern& p) { p = {}; });
}
void ToneworkProcessor::loadFactoryPreset (int i)
{
    const auto& l = factoryPresets();
    if (! juce::isPositiveAndBelow (i, (int) l.size())) return;
    initPatch();
    if (bank() == nullptr) { Bank::Ptr b = new Bank(); factoryKit ("studio", *b); factoryMulti ("upright", *b); b->single = factorySingle ("harp"); publish (b); }
    l[(size_t) i].apply (*this);
    setPresetInfo (U (l[(size_t) i].name), i);
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
}

namespace
{
using P = ToneworkProcessor;
void set (P& p, std::initializer_list<std::pair<int, float>> l) { for (auto& x : l) p.setValue (x.first, x.second); }
void hit (Pattern& p, int pad, std::initializer_list<int> steps, int vel = 100) { for (int s : steps) { auto& x = p.steps[(size_t) s]; x.add (kPadBaseNote + pad); x.vel = (juce::uint8) vel; } }
int fxType (const char* n) { return defs()[F1T].choices.indexOf (U (n)); }
}

const std::vector<ToneworkProcessor::Preset>& ToneworkProcessor::factoryPresets()
{
    static const std::vector<Preset> l {
        { "Felt Upright", [] (P& p) {
            p.useFactory (ModeMulti, "upright");
            set (p, { { MODE, ModeMulti }, { AR, 0.45f }, { CUT, 2600 }, { VELF, 0.55f }, { KEYT, 0.45f }, { SREV, 0.2f }, { RSIZE, 0.5f }, { WARM, 0.55f }, { F1T, (float) fxType ("Tape") }, { F1A, 0.16f }, { F1B, 0.12f }, { F1C, 0.2f }, { F1D, 0.25f }, { F1M, 1 } }); } },
        { "Open Upright", [] (P& p) {
            p.useFactory (ModeMulti, "upright");
            set (p, { { MODE, ModeMulti }, { AR, 0.35f }, { CUT, 15000 }, { VELF, 0.25f }, { SREV, 0.16f }, { RSIZE, 0.55f } }); } },
        { "Chamber Strings", [] (P& p) {
            p.useFactory (ModeMulti, "strings");
            set (p, { { MODE, ModeMulti }, { AA, 0.18f }, { AR, 0.8f }, { CUT, 7000 }, { WDEP, 0.3f }, { SCHO, 0.12f }, { SREV, 0.35f }, { RSIZE, 0.7f }, { DRIFT, 0.5f }, { LEVEL, -4 } }); } },
        { "Dusk Vibes", [] (P& p) {
            p.useFactory (ModeMulti, "vibes");
            set (p, { { MODE, ModeMulti }, { AR, 1.6f }, { CUT, 5200 }, { VELF, 0.3f }, { L1DEST, VVol }, { L1DEP, 0.22f }, { L1RATE, 4.6f }, { SDLY, 0.2f }, { SREV, 0.3f }, { RSIZE, 0.7f }, { WARM, 0.5f } }); } },
        { "Thumb Piano", [] (P& p) {
            p.useFactory (ModeMulti, "kalimba");
            set (p, { { MODE, ModeMulti }, { AR, 1.2f }, { CUT, 9000 }, { VELF, 0.4f }, { SDLY, 0.28f }, { SREV, 0.25f }, { DFB, 0.45f }, { DRIFT, 0.4f } }); } },
        { "Quiet Organ", [] (P& p) {
            p.useFactory (ModeMulti, "organ");
            set (p, { { MODE, ModeMulti }, { LEVEL, -7 }, { AA, 0.04f }, { AR, 0.5f }, { CUT, 5000 }, { SREV, 0.42f }, { RSIZE, 0.85f }, { WARM, 0.5f } }); } },
        { "FM Suitcase", [] (P& p) {
            p.useFactory (ModeMulti, "fm");
            set (p, { { MODE, ModeMulti }, { AR, 0.4f }, { CUT, 6500 }, { VELF, 0.3f }, { SCHO, 0.35f }, { SREV, 0.18f }, { WARM, 0.6f }, { DRIFT, 0.5f }, { F1T, (float) fxType ("Tape") }, { F1A, 0.22f }, { F1B, 0.15f }, { F1C, 0.25f }, { F1D, 0.35f }, { F1M, 1 } }); } },
        { "Analog Haze", [] (P& p) {
            p.useFactory (ModeMulti, "analog");
            set (p, { { MODE, ModeMulti }, { LEVEL, -4 }, { AA, 0.5f }, { AR, 1.8f }, { CUT, 1100 }, { RES, 0.2f }, { FENV, 0.18f }, { FA, 0.9f }, { FD, 2 }, { FS, 0.4f }, { KEYT, 0.4f }, { SCHO, 0.4f }, { SREV, 0.35f }, { RSIZE, 0.75f }, { DRIFT, 0.8f }, { WARM, 0.6f } }); } },
        { "Double Bass", [] (P& p) {
            p.useFactory (ModeSingle, "bass");
            set (p, { { POLY, 1 }, { AR, 0.12f }, { CUT, 4500 }, { VELF, 0.4f }, { SREV, 0.07f }, { RSIZE, 0.35f }, { WARM, 0.6f }, { F1T, (float) fxType ("Compressor") }, { F1A, 0.35f }, { F1B, 0.35f }, { F1C, 0.4f }, { F1D, 0.35f }, { F1M, 0.8f } }); } },
        { "Low Circuit", [] (P& p) {
            p.useFactory (ModeSingle, "sub");
            set (p, { { POLY, 2 }, { GLIDE, 0.06f }, { DRIVE, 0.22f }, { CUT, 700 }, { RES, 0.25f }, { SLOPE, 1 }, { FENV, 0.25f }, { FD, 0.3f }, { AR, 0.1f }, { WARM, 0.6f }, { DRIFT, 0.4f }, { SREV, 0.02f } }); } },
        { "Frozen Cellos", [] (P& p) {
            p.useFactory (ModeGrain, "cello");
            set (p, { { MODE, ModeGrain }, { GPOS, 0.4f }, { GSCAN, 0.04f }, { GSIZE, 420 }, { GDENS, 14 }, { GSPRAY, 0.18f }, { GWIDTH, 0.8f }, { LOOP, 0 }, { AA, 1.1f }, { AR, 3 }, { CUT, 4200 },
                      { L1DEST, VCut }, { L1DEP, 0.12f }, { L1RATE, 0.1f }, { SREV, 0.45f }, { RSIZE, 0.85f }, { DRIFT, 0.5f } }); } },
        { "Breath Cloud", [] (P& p) {
            p.useFactory (ModeGrain, "recorder");
            set (p, { { MODE, ModeGrain }, { GPOS, 0.3f }, { GSCAN, 0.12f }, { GSIZE, 260 }, { GDENS, 20 }, { GSPRAY, 0.25f }, { GPITCH, 0.06f }, { GWIDTH, 1 }, { LOOP, 0 }, { AA, 0.6f }, { AR, 2.2f }, { CUT, 6000 }, { SDLY, 0.25f }, { SREV, 0.45f }, { RSIZE, 0.8f }, { WARM, 0.5f } }); } },
        { "Falling Chimes", [] (P& p) {
            p.useFactory (ModeGrain, "chimes");
            set (p, { { MODE, ModeGrain }, { GPOS, 0.12f }, { GSCAN, 0.3f }, { GSIZE, 300 }, { GDENS, 18 }, { GSPRAY, 0.1f }, { GWIDTH, 1 }, { TUNE, -12 }, { AA, 0.4f }, { AR, 3 }, { CUT, 7000 }, { SDLY, 0.2f }, { SREV, 0.5f }, { RSIZE, 0.85f }, { WARM, 0.6f } }); } },
        { "Studio Kit (pattern)", [] (P& p) {
            p.useFactory (ModeKit, "studio");
            set (p, { { MODE, ModeKit }, { SEQ, 1 }, { SREV, 0.04f }, { RSIZE, 0.4f }, { SWING, 0.56f }, { WARM, 0.6f }, { padParam (0, PTUNE), -5 }, { padParam (0, PLEV), 1 }, { padParam (4, PCHOKE), 1 }, { padParam (5, PCHOKE), 1 }, { padParam (1, PSREV), 0.14f }, { padParam (3, PSDLY), 0.35f }, { padParam (4, PLEV), -9 }, { padParam (5, PLEV), -12 }, { padParam (7, PLEV), -8 },
                      { F1T, (float) fxType ("Compressor") }, { F1A, 0.4f }, { F1B, 0.4f }, { F1C, 0.45f }, { F1D, 0.35f }, { F1M, 0.7f } });
            p.editPattern ([] (Pattern& t) {
                hit (t, 4, { 0, 2, 4, 6, 8, 10, 12 }, 84); hit (t, 5, { 14 }, 84); hit (t, 7, { 1, 5, 9, 13 }, 70); hit (t, 3, { 3, 11 }, 78); hit (t, 0, { 0, 7, 10 }, 115); hit (t, 1, { 4, 12 }, 108); hit (t, 6, { 15 }, 85);
                t.steps[15].cond = 11; t.steps[14].setLock (padParam (5, PDEC), 0.6f); t.steps[11].setLock (padParam (3, PTUNE), 5); }); } },
        { "Hand Kit (pattern)", [] (P& p) {
            p.useFactory (ModeKit, "hands");
            set (p, { { MODE, ModeKit }, { SEQ, 1 }, { SREV, 0.1f }, { RSIZE, 0.45f }, { SWING, 0.54f }, { WARM, 0.5f }, { padParam (0, PTUNE), -3 }, { padParam (4, PLEV), -9 }, { padParam (5, PLEV), -9 }, { padParam (3, PLEV), -6 }, { padParam (7, PSDLY), 0.3f }, { padParam (3, PSREV), 0.25f } });
            p.editPattern ([] (Pattern& t) {
                hit (t, 4, { 0, 2, 4, 6, 8, 10, 12, 14 }, 82); hit (t, 0, { 0, 6, 8 }, 112); hit (t, 1, { 4, 12 }, 100); hit (t, 2, { 3, 7, 11 }, 88); hit (t, 6, { 10, 13, 15 }, 80); hit (t, 5, { 12 }, 75); hit (t, 3, { 5 }, 70); hit (t, 7, { 14 }, 85);
                t.steps[13].cond = 11; t.steps[5].cond = 6; t.steps[15].retrig = 2; t.steps[14].setLock (padParam (7, PTUNE), 5); }); } },
        { "Harp Sequence", [] (P& p) {
            p.useFactory (ModeSingle, "harp");
            set (p, { { SEQ, 1 }, { AD, 1.2f }, { AS, 0.2f }, { AR, 0.5f }, { CUT, 3800 }, { RES, 0.15f }, { VELF, 0.4f }, { SDLY, 0.28f }, { SREV, 0.25f }, { WARM, 0.5f }, { DRIFT, 0.45f },
                      { F1T, (float) fxType ("Comb") }, { F1A, 0.42f }, { F1B, 0.35f }, { F1C, 0.5f }, { F1D, 0.4f }, { F1M, 0 } });
            p.editPattern ([] (Pattern& t) {
                const int n[] { 48, 0, 60, 55, 0, 63, 0, 58, 48, 0, 67, 0, 55, 63, 0, 70 };
                for (int i = 0; i < 16; ++i) if (n[i]) { t.steps[(size_t) i].add (n[i]); t.steps[(size_t) i].vel = (juce::uint8) (i % 4 == 0 ? 112 : 84); }
                t.steps[5].setLock (CUT, 9000); t.steps[10].setLock (F1M, 0.5f); t.steps[10].setLock (SDLY, 0.7f); t.steps[13].setLock (REV, 1); t.steps[15].cond = 11; t.steps[7].retrig = 2; t.steps[3].cond = 6; }); } },
        { "Endless Kalimba", [] (P& p) {
            p.useFactory (ModeMulti, "kalimba");
            set (p, { { MODE, ModeMulti }, { SEQ, 1 }, { AR, 1.4f }, { CUT, 6500 }, { VELF, 0.5f }, { SDLY, 0.35f }, { DFB, 0.55f }, { SREV, 0.35f }, { RSIZE, 0.8f }, { WARM, 0.55f }, { DRIFT, 0.5f },
                      { GEN, GenAll }, { GNDEN, 0.42f }, { GNCHG, 0.12f }, { GNSEED, 7 }, { GNROOT, 9 }, { GNSCALE, 8 }, { GNRANGE, 2 } }); } },
        { "Restless Kit", [] (P& p) {
            p.useFactory (ModeKit, "studio");
            set (p, { { MODE, ModeKit }, { SEQ, 1 }, { SREV, 0.05f }, { RSIZE, 0.4f }, { SWING, 0.56f }, { WARM, 0.6f }, { padParam (0, PTUNE), -5 }, { padParam (4, PCHOKE), 1 }, { padParam (5, PCHOKE), 1 }, { padParam (3, PSDLY), 0.3f }, { padParam (4, PLEV), -9 }, { padParam (5, PLEV), -12 }, { padParam (7, PLEV), -11 },
                      { GEN, GenBeats }, { GNDEN, 0.48f }, { GNCHG, 0.1f }, { GNSEED, 3 } }); } } };
    return l;
}

juce::AudioProcessorEditor* ToneworkProcessor::createEditor() { return new ToneworkEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ToneworkProcessor(); }
