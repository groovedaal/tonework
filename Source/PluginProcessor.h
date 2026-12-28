#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

class ToneworkProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    ToneworkProcessor();
    ~ToneworkProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Tonework"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Tonework"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- Parameters
    float value (int p) const { return raw[(size_t) p]->load(); }
    juce::RangedAudioParameter* param (int p) const { return params[(size_t) p]; }
    void setValue (int p, float v, bool gesture = true);

    // Hosts may restore state from any thread, so everything the interface reads is a copy taken under a lock

    // --- Pattern
    tw::Pattern pattern() const { const juce::SpinLock::ScopedLockType l (patLock); return edit; }
    tw::Step step (int i) const { const juce::SpinLock::ScopedLockType l (patLock); return edit.steps[(size_t) i]; }
    void editPattern (const std::function<void (tw::Pattern&)>&);
    tw::Pattern heardPattern() const;       // with what the generator plays on this pass
    void writeGenerated();                  // turns it into the pattern and stops generating
    void undoWrite();
    bool canUndoWrite() const { return undoGen > 0; }

    // --- Sounds (message thread)
    tw::Bank::Ptr bank() const { const juce::SpinLock::ScopedLockType l (bankLock); return shared; }
    void setSingle (tw::Sample::Ptr, bool applyLoop = true);
    void setPad (int, tw::Sample::Ptr);
    void useFactory (int mode, const juce::String& id);
    // Loads in the background for the active source. pad = -1: start from the first.
    void loadFiles (const juce::Array<juce::File>&, int pad);
    juce::String takeMessage() { const juce::ScopedLock l (textLock); return std::exchange (message, {}); }
    void notify (const juce::String& m) { say (m); }
    std::atomic<bool> loading { false };

    // --- Presets
    struct Preset { const char* name; std::function<void (ToneworkProcessor&)> apply; };
    static const std::vector<Preset>& factoryPresets();
    void loadFactoryPreset (int);
    juce::File presetFolder() const;
    bool savePreset (const juce::String& name);
    bool loadPreset (const juce::File&);
    juce::String getPresetName() const { const juce::ScopedLock l (textLock); return presetName; }
    int getPresetIndex() const { return presetIndex; }
    void setPresetInfo (const juce::String& name, int index) { const juce::ScopedLock l (textLock); presetName = name; presetIndex = index; }
    void initPatch();

    // --- Interface
    tw::Engine engine;
    juce::MidiKeyboardState keyboard;
    std::atomic<bool> internalPlay { false }, hostPlaying { false }, hostHasTransport { false };
    juce::AbstractFifo noteFifo { 128 }; std::array<int, 128> noteData {};   // >0 pressed, <0 released (n+1)
    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void timerCallback() override;
    void publish (tw::Bank::Ptr);
    void say (const juce::String& m) { const juce::ScopedLock l (textLock); message = m; }
    juce::ValueTree saveState();
    void restoreState (const juce::ValueTree&);

    std::array<std::atomic<float>*, (size_t) tw::kNumParams> raw {};
    std::array<juce::RangedAudioParameter*, (size_t) tw::kNumParams> params {};
    tw::Values block {};

    tw::Pattern edit, live; mutable juce::SpinLock patLock; bool patDirty = false;     // patDirty guarded by patLock
    tw::Bank::Ptr shared; mutable juce::SpinLock bankLock;
    // Nothing is freed on the audio thread: a reference always stays here
    std::vector<tw::Bank::Ptr> keepBanks; std::vector<tw::Sample::Ptr> keepSamples;
    juce::CriticalSection stateLock;
    tw::Pattern beforeWrite; std::atomic<int> undoGen { 0 };
    double internalPpq = 0; bool wasInternal = false;
    juce::CriticalSection textLock; juce::String message, presetName { "Init" }; std::atomic<int> presetIndex { 0 };
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (1) };
    JUCE_DECLARE_WEAK_REFERENCEABLE (ToneworkProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToneworkProcessor)
};
