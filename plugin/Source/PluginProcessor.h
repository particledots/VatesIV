// The Vates IV plugin: an AU MIDI effect (type aumi) for Logic's MIDI FX slot. No audio.
// The wrapper hands the engine the notes, the control values, Logic's transport and the stored settings; the engine
// hands notes back.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vates/Engine.h>
#include <vates/Edit.h>
#include <atomic>
#include <functional>
#include <vector>

// What the panel shows (written by the audio thread, read by the panel).
struct VtDisplay
{
    std::atomic<uint32_t> seq { 0 };   // odd while being written
    std::atomic<int> outPitch[4], outCh[4], harmony { 0 }, harmonyFrom { 0 }, transpose { 0 };
    std::atomic<bool> inActive[4], gate[4];
    VtDisplay() { for (int k = 0; k < 4; ++k) { outPitch[k] = -1; outCh[k] = k; inActive[k] = false; gate[k] = false; } }

    struct Snapshot
    {
        int outPitch[4] { -1, -1, -1, -1 }, outCh[4] { 0, 1, 2, 3 }, harmony = 0, harmonyFrom = 0, transpose = 0;
        bool inActive[4] {}, gate[4] {};
        bool operator== (const Snapshot&) const;
    };
    bool read (Snapshot& s) const;     // false if it was being written (try again next frame)
};

class VatesAudioProcessor final : public juce::AudioProcessor
{
public:
    VatesAudioProcessor();
    ~VatesAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Vates IV"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    const VtDisplay& getDisplay() const { return display; }

    // The stored settings (scales, settings per channel and harmony, slots, routing). The panel reads a copy and edits
    // through editState(); the audio thread picks up a new version at the start of its next block.
    vates::State getStateCopy() const;
    void editState (const std::function<void (vates::State&)>& change);
    uint32_t getStateVersion() const { return stateVersion.load(); }

    // The panel's own view (saved with the project, not part of the sound).
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    struct ViewState { int channel = 0; int editHarmony = 0; bool follow = true; bool allHarmonies = false; int zoom = kDefaultZoom; };
    ViewState view;

private:
    juce::AudioProcessorValueTreeState apvts;
    vates::Engine engine;                 // audio thread only
    vates::State state;                   // guarded by stateLock
    mutable juce::SpinLock stateLock;
    std::atomic<uint32_t> stateVersion { 1 };
    uint32_t engineVersion = 0;           // audio thread only
    std::atomic<bool> pendingReset { false };
    double sampleRate = 48000.0, engineRate = 48000.0;
    juce::MidiBuffer out;
    std::vector<vates::InEvent> events;
    struct Raw { const juce::uint8* data; int size; int pos; };
    std::vector<Raw> raws;
    VtDisplay display;

    void process (juce::MidiBuffer& midi, int numSamples, bool bypassed);
    void publish();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VatesAudioProcessor)
};
