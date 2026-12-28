#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <memory>
#include <vector>

namespace tw
{
// Audio that is immutable once built. Keeps decimated versions so it can be
// transposed up without aliasing.
struct Sample : juce::ReferenceCountedObject
{
    Sample() = default;
    Sample (const Sample&) = default;
    using Ptr = juce::ReferenceCountedObjectPtr<Sample>;
    static constexpr int kLevels = 5, kGuard = 4;

    juce::String name, source;      // source: "factory:id" or file path
    double sampleRate = 48000;
    int length = 0;                 // samples at level 0
    float root = 60;
    int loopStart = -1, loopEnd = -1;
    // Copies of a sample share its audio: a piano takes over 100 MB
    struct Audio
    {
        juce::AudioBuffer<float>& operator[] (int l) const noexcept { return (*data)[(size_t) l]; }
        bool isShared() const noexcept { return data.use_count() > 1; }
        std::shared_ptr<std::array<juce::AudioBuffer<float>, kLevels>> data = std::make_shared<std::array<juce::AudioBuffer<float>, kLevels>>();
    } level;
    juce::MemoryBlock flac;         // compressed copy embedded in the project

    void build (juce::AudioBuffer<float>&& audio, double sr);
    void encode();

    // 4-point Hermite read
    inline void read (int lv, double pos, float& l, float& r) const noexcept
    {
        pos *= 1.0 / (double) (1 << lv);
        const auto& b = level[lv];
        const int max = b.getNumSamples() - 2 * kGuard;
        if (pos < 0 || pos >= max) { l = r = 0; return; }
        const int i = (int) pos;
        const float f = (float) (pos - i);
        auto h = [f] (const float* p)
        {
            const float c = 0.5f * (p[1] - p[-1]);
            const float v = p[0] - p[1];
            const float w = c + v;
            const float a = w + v + 0.5f * (p[2] - p[0]);
            return ((((a * f) - (w + a)) * f + c) * f + p[0]);
        };
        l = h (b.getReadPointer (0) + kGuard + i);
        r = b.getNumChannels() > 1 ? h (b.getReadPointer (1) + kGuard + i) : l;
    }

    static int levelFor (double inc) noexcept
    {
        int lv = 0;
        for (double a = std::abs (inc); a > 1.3 && lv < kLevels - 1; a *= 0.5) ++lv;
        return lv;
    }
};

struct Zone { Sample::Ptr sample; int lo = 0, hi = 127, vlo = 0, vhi = 127; float root = 60; };

struct Bank : juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<Bank>;
    Sample::Ptr single;
    std::vector<Zone> multi;
    juce::String multiName;
    Sample::Ptr pads[8];
    juce::String kitName;

    const Zone* find (int note, int vel) const noexcept
    {
        const Zone* best = nullptr; int bd = 1000;
        for (auto& z : multi)
        {
            if (vel < z.vlo || vel > z.vhi) continue;
            const int d = note < z.lo ? z.lo - note : note > z.hi ? note - z.hi : 0;
            if (d < bd) { bd = d; best = &z; }
        }
        return best;
    }
};

struct FactoryItem { const char* id; const char* name; };
const std::vector<FactoryItem>& factorySingles();
const std::vector<FactoryItem>& factoryKits();
const std::vector<FactoryItem>& factoryMultis();

// Bytes of Resources/Sounds/<id>.twpk: built into the plugin, fetched by the web version
const void* factoryData (const juce::String& id, int& size);

Sample::Ptr factorySingle (const juce::String& id);
void factoryKit (const juce::String& id, Bank&);
void factoryMulti (const juce::String& id, Bank&);

Sample::Ptr loadFile (const juce::File&, juce::String& error, bool encode = true);
Sample::Ptr decode (const juce::MemoryBlock& flac, const juce::String& name, const juce::String& source, float root);
bool parseNoteName (const juce::String& fileName, int& note, int& velocity);
void layoutZones (std::vector<Zone>&, const std::vector<int>& velocities);
bool isAudioFile (const juce::File&);
}
