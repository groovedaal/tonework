#include "Samples.h"
#include <algorithm>
#include <map>
#include <cmath>

namespace tw
{
//==============================================================================
static juce::AudioBuffer<float> withGuard (const juce::AudioBuffer<float>& in)
{
    const int n = in.getNumSamples(), g = Sample::kGuard;
    juce::AudioBuffer<float> b (in.getNumChannels(), n + 2 * g);
    b.clear();
    for (int c = 0; c < in.getNumChannels(); ++c)
        b.copyFrom (c, g, in, c, 0, n);
    return b;
}

static juce::AudioBuffer<float> halve (const juce::AudioBuffer<float>& in)
{
    constexpr int half = 23;
    static const auto k = []
    {
        std::array<float, 2 * half + 1> h {};
        double sum = 0;
        for (int i = -half; i <= half; ++i)
        {
            const double x = i * 0.46, pi = juce::MathConstants<double>::pi;
            const double s = i == 0 ? 1.0 : std::sin (pi * x) / (pi * x);
            const double t = (double) (i + half) / (2.0 * half);
            const double w = 0.42 - 0.5 * std::cos (2 * pi * t) + 0.08 * std::cos (4 * pi * t);
            h[(size_t) (i + half)] = (float) (s * w);
            sum += s * w;
        }
        for (auto& v : h) v = (float) (v / sum);
        return h;
    }();

    const int n = in.getNumSamples(), m = juce::jmax (1, (n + 1) / 2);
    juce::AudioBuffer<float> out (in.getNumChannels(), m);
    for (int c = 0; c < in.getNumChannels(); ++c)
    {
        auto* s = in.getReadPointer (c);
        auto* d = out.getWritePointer (c);
        for (int i = 0; i < m; ++i)
        {
            float a = 0;
            const int from = juce::jmax (-half, -2 * i), to = juce::jmin (half, n - 1 - 2 * i);
            for (int j = from; j <= to; ++j)
                a += s[2 * i + j] * k[(size_t) (j + half)];
            d[i] = a;
        }
    }
    return out;
}

void Sample::build (juce::AudioBuffer<float>&& audio, double sr)
{
    sampleRate = sr;
    length = audio.getNumSamples();
    auto cur = std::move (audio);
    for (int l = 0; l < kLevels; ++l)
    {
        level[l] = withGuard (cur);
        if (l + 1 < kLevels) cur = halve (cur);
    }
}

void Sample::encode()
{
    const int ch = level[0].getNumChannels();
    juce::AudioBuffer<float> tmp (ch, length);
    for (int c = 0; c < ch; ++c)
        tmp.copyFrom (c, 0, level[0], c, kGuard, length);

    flac.reset();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::MemoryOutputStream> (flac, false);
    juce::FlacAudioFormat fmt;
    auto w = fmt.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sampleRate)
                                          .withNumChannels (ch).withBitsPerSample (24));
    if (w != nullptr) { w->writeFromAudioSampleBuffer (tmp, 0, length); w.reset(); }
    else flac.reset();
}

static Sample::Ptr fromReader (juce::AudioFormatReader& r)
{
    // Limit: 10 minutes at 48 kHz
    const auto n = (int) juce::jmin ((juce::int64) 28800000, r.lengthInSamples);
    if (n < 2) return {};
    juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, r.numChannels), n);
    if (! r.read (&b, 0, n, 0, true, b.getNumChannels() > 1)) return {};
    const float peak = b.getMagnitude (0, n);
    if (! std::isfinite (peak)) return {};
    if (peak > 1.0f) b.applyGain (1.0f / peak);
    Sample::Ptr s = new Sample();
    s->build (std::move (b), r.sampleRate);
    return s;
}

Sample::Ptr decode (const juce::MemoryBlock& data, const juce::String& name, const juce::String& source, float root)
{
    juce::FlacAudioFormat fmt;
    std::unique_ptr<juce::AudioFormatReader> r (fmt.createReaderFor (new juce::MemoryInputStream (data, false), true));
    if (r == nullptr) return {};
    auto s = fromReader (*r);
    if (s != nullptr) { s->name = name; s->source = source; s->root = root; s->flac = data; }
    return s;
}

bool isAudioFile (const juce::File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;m4a;caf");
}

Sample::Ptr loadFile (const juce::File& f, juce::String& error, bool enc)
{
    juce::AudioFormatManager m;
    m.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (m.createReaderFor (f));
    if (r == nullptr)
    {
        error = juce::String::fromUTF8 ("Can't read ") + f.getFileName();
        return {};
    }
    auto s = fromReader (*r);
    if (s == nullptr)
    {
        error = juce::String::fromUTF8 ("Empty or damaged file: ") + f.getFileName();
        return {};
    }
    s->name = f.getFileNameWithoutExtension();
    s->source = f.getFullPathName();
    const auto& md = r->metadataValues;
    if (md.getValue ("NumSampleLoops", "0").getIntValue() > 0)
    {
        s->loopStart = md.getValue ("Loop0Start", "-1").getIntValue();
        s->loopEnd = md.getValue ("Loop0End", "-1").getIntValue();
    }
    int note = 60, vel = -1;
    const int unity = md.getValue ("MidiUnityNote", "0").getIntValue();
    if (parseNoteName (s->name, note, vel)) s->root = (float) note;
    else if (unity > 0 && unity < 128)      s->root = (float) unity;
    if (enc) s->encode();
    return s;
}

// Recognises "Piano C#3 v100", "strings_A-1_64", "bass-048". C3 = 60, as in Live.
bool parseNoteName (const juce::String& in, int& note, int& velocity)
{
    velocity = -1;
    bool found = false;
    auto parts = juce::StringArray::fromTokens (in, " _.()[]", "");
    static const int semis[] { 9, 11, 0, 2, 4, 5, 7 };
    for (auto p : parts)
    {
        p = p.trimCharactersAtEnd ("-").trimCharactersAtStart ("-");
        // Allows "piano-C3": also try the last fragment after a hyphen
        juce::StringArray cands { p };
        if (p.containsChar ('-')) cands.add (p.fromLastOccurrenceOf ("-", false, false));
        for (auto& t : cands)
        {
            const auto low = t.toLowerCase();
            if (low.length() >= 2 && low[0] == 'v' && low.substring (low.startsWith ("vel") ? 3 : 1).containsOnly ("0123456789")
                && low.getLastCharacter() >= '0' && low.getLastCharacter() <= '9')
            {
                velocity = juce::jlimit (1, 127, low.substring (low.startsWith ("vel") ? 3 : 1).getIntValue());
                continue;
            }
            if (low.length() >= 2 && low[0] >= 'a' && low[0] <= 'g')
            {
                int i = 1, acc = 0;
                if (low[i] == '#' || low[i] == 's') { acc = 1; ++i; }
                else if (low[i] == 'b' && low.length() > 2) { acc = -1; ++i; }
                const auto oct = low.substring (i);
                const auto digits = oct.startsWithChar ('-') ? oct.substring (1) : oct;
                if (digits.isNotEmpty() && digits.length() == 1 && digits.containsOnly ("0123456789"))
                {
                    const int n = (oct.getIntValue() + 2) * 12 + semis[low[0] - 'a'] + acc;
                    if (n >= 0 && n < 128) { note = n; found = true; break; }
                }
            }
        }
    }
    if (! found)
    {
        // Bare MIDI number at the end: "pad_060"
        const auto last = parts[parts.size() - 1];
        if (parts.size() > 1 && last.isNotEmpty() && last.containsOnly ("0123456789"))
        {
            const int n = last.getIntValue();
            if (last.length() >= 2 && n >= 12 && n < 128) { note = n; found = true; }
        }
    }
    return found;
}

// Splits the keyboard between roots and velocity between layers.
void layoutZones (std::vector<Zone>& z, const std::vector<int>& vels)
{
    std::map<int, std::vector<std::pair<int, size_t>>> byRoot;
    for (size_t i = 0; i < z.size(); ++i)
        byRoot[(int) z[i].root].push_back ({ i < vels.size() ? vels[i] : -1, i });

    std::vector<int> roots;
    for (auto& r : byRoot) roots.push_back (r.first);
    for (size_t k = 0; k < roots.size(); ++k)
    {
        const int lo = k == 0 ? 0 : (roots[k - 1] + roots[k]) / 2 + 1;
        const int hi = k + 1 == roots.size() ? 127 : (roots[k] + roots[k + 1]) / 2;
        auto& layers = byRoot[roots[k]];
        std::sort (layers.begin(), layers.end());
        int v = 0;
        for (size_t j = 0; j < layers.size(); ++j)
        {
            auto& zone = z[layers[j].second];
            zone.lo = lo; zone.hi = hi;
            zone.vlo = v;
            const int top = layers[j].first > 0 ? layers[j].first : (int) ((j + 1) * 127 / layers.size());
            zone.vhi = j + 1 == layers.size() ? 127 : juce::jmax (v, juce::jmin (126, top));
            v = juce::jmin (127, zone.vhi + 1);
        }
    }
}

// Lossy coding blurs the join: meet the loop start exactly, and continue it past the end for the interpolator
static void sealLoop (juce::AudioBuffer<float>& b, int ls, int le)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        auto* d = b.getWritePointer (c);
        for (int i = 0; i < 64; ++i) { const float t = (float) (i + 1) / 65.f; d[le - 64 + i] += t * (d[ls - 64 + i] - d[le - 64 + i]); }
        for (int i = 0; le + i < b.getNumSamples(); ++i) d[le + i] = d[ls + i];
    }
}

//==============================================================================
// Factory sounds: packs built by Tools/build_sounds.py, mostly from CC0 recordings.
namespace
{
std::vector<Zone> loadPack (const juce::String& id)
{
    std::vector<Zone> out;
    int size = 0;
    const auto* data = factoryData (id, size);
    if (data == nullptr) return out;
    juce::MemoryInputStream in (data, (size_t) size, false);
    if (in.readInt() != juce::ByteOrder::littleEndianInt ("TWPK")) return out;

    juce::OggVorbisAudioFormat ogg;
    for (int i = in.readInt(); --i >= 0;)
    {
        char name[33] {}; in.read (name, 32);
        Zone z; z.root = in.readFloat();
        z.lo = in.readInt(); z.hi = in.readInt(); z.vlo = in.readInt(); z.vhi = in.readInt();
        const int ls = in.readInt(), le = in.readInt(), bytes = in.readInt();
        const auto* start = static_cast<const char*> (data) + in.getPosition();
        in.skipNextBytes (bytes);

        std::unique_ptr<juce::AudioFormatReader> r (ogg.createReaderFor (new juce::MemoryInputStream (start, (size_t) bytes, false), true));
        if (r == nullptr || r->lengthInSamples < 2) continue;
        const int n = (int) r->lengthInSamples;
        juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, r->numChannels), n);
        if (! r->read (&b, 0, n, 0, true, b.getNumChannels() > 1)) continue;
        if (ls >= 64 && le > ls && le < n) sealLoop (b, ls, le);

        z.sample = new Sample();
        z.sample->build (std::move (b), r->sampleRate);
        z.sample->name = juce::String::fromUTF8 (name);
        z.sample->root = z.root; z.sample->loopStart = ls; z.sample->loopEnd = le;
        out.push_back (z);
    }
    return out;
}

// Every instance of the plugin shares one decoded copy of each pack. Packs nobody uses any more are dropped.
std::vector<Zone> pack (const juce::String& id)
{
    static juce::CriticalSection lock;
    static std::map<juce::String, std::vector<Zone>> loaded;
    const juce::ScopedLock sl (lock);
    if (const auto it = loaded.find (id); it != loaded.end()) return it->second;
    for (auto it = loaded.begin(); it != loaded.end();)
    {
        const bool used = std::any_of (it->second.begin(), it->second.end(), [] (const Zone& z) { return z.sample->level.isShared(); });
        it = used ? std::next (it) : loaded.erase (it);
    }
    auto p = loadPack (id);
    if (! p.empty()) loaded[id] = p;
    return p;
}

// Each use gets its own object: the source text says where to find it again
Sample::Ptr named (const Sample& s, const juce::String& name, const juce::String& source)
{
    Sample::Ptr c = new Sample (s);
    c->name = name; c->source = source;
    return c;
}

const char* nameOf (const std::vector<FactoryItem>& items, const juce::String& id)
{
    for (auto& i : items) if (id == i.id) return i.name;
    return items[0].name;
}
}

const std::vector<FactoryItem>& factorySingles()
{
    static const std::vector<FactoryItem> v { { "harp", "Harp" }, { "bass", "Double Bass" }, { "sub", "Analog Bass" }, { "glass", "Wine Glass" },
                                              { "cello", "Cellos" }, { "recorder", "Bass Recorder" }, { "chimes", "Wind Chimes" } };
    return v;
}
const std::vector<FactoryItem>& factoryKits()
{
    static const std::vector<FactoryItem> v { { "studio", "Studio Kit" }, { "hands", "Hand Kit" } };
    return v;
}
const std::vector<FactoryItem>& factoryMultis()
{
    static const std::vector<FactoryItem> v { { "upright", "Upright Piano" }, { "strings", "Strings" }, { "vibes", "Vibraphone" }, { "kalimba", "Kalimba" },
                                              { "organ", "Pipe Organ" }, { "fm", "FM Piano" }, { "analog", "Analog Poly" } };
    return v;
}

Sample::Ptr factorySingle (const juce::String& id)
{
    // A multisample id gives its middle zone
    const auto p = pack (id);
    for (auto& z : p)
        if (z.lo <= 60 && z.hi >= 60) return named (*z.sample, p.size() == 1 ? nameOf (factorySingles(), id) : nameOf (factoryMultis(), id), "factory:" + id);
    return id == "harp" ? Sample::Ptr() : factorySingle ("harp");
}

void factoryKit (const juce::String& id, Bank& bank)
{
    const auto z = pack (id);
    if (z.size() < 8) { if (id != "studio") factoryKit ("studio", bank); return; }
    bank.kitName = nameOf (factoryKits(), id);
    for (int i = 0; i < 8; ++i) bank.pads[i] = named (*z[(size_t) i].sample, z[(size_t) i].sample->name, "factory:" + id + ":" + juce::String (i));
}

void factoryMulti (const juce::String& id, Bank& bank)
{
    auto z = pack (id);
    if (z.empty()) { if (id != "upright") factoryMulti ("upright", bank); return; }
    bank.multiName = nameOf (factoryMultis(), id);
    for (auto& q : z) q.sample = named (*q.sample, bank.multiName, "factory:" + id);
    bank.multi = std::move (z);
}
}
