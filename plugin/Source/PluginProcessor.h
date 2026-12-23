// What Logic sees: a MIDI effect (AU type aumi) with no audio. The register follows Logic's song position; its notes and
// CC are added to the MIDI stream at their exact samples. Keys can be data or strobe; everything else passes through
// unchanged. Adapted from CELLOMATA 1015 0.2.0.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <cyf/Engine.h>
#include "Parameters.h"

#include <atomic>
#include <functional>
#include <vector>

// What the panel shows (written by the audio thread after every block, read by the panel).
struct CyfDisplay
{
    std::atomic<bool> running { false };
    std::atomic<int> gates { 0 }, stages { 0 }, sounding { 0 };      // one bit per gate / stage / note
    std::atomic<int> melody { -1 };                                  // the melody's note now, -1: none
    std::atomic<bool> strobe { true }, dataKey { false };            // the outputs follow; a data key is down
    std::atomic<int> clock { 0 };                                    // clocks since the last restart
    std::atomic<int> bar { 1 }, step { 1 }, stepsInBar { 8 };        // where the last step was
    // The eight outputs at the last steps, for the CV scopes: a ring, the newest at count - 1.
    static constexpr int kHistory = 32;
    std::atomic<int> history[kHistory] {};
    std::atomic<unsigned> count { 0 };
};

class CyfProcessor final : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    CyfProcessor();
    ~CyfProcessor() override;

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

    const juce::String getName() const override { return JucePlugin_Name; }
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
    const CyfDisplay& getDisplay() const { return display; }
    const CyfParams::Reader& getReader() const { return reader; }

    // Loads the preset the Preset control names. Also happens by itself whenever that control changes (on the panel or by
    // automation), but never when a project is opened: then the saved settings count.
    void loadPreset();

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

    // The panel's view of the register (saved with the project; not a control, so it cannot be automated).
    static constexpr int kViewLine = 0, kViewRotary = 1;
    int getView() const { return view.load(); }
    void setView (int v) { view = juce::jlimit (kViewLine, kViewRotary, v); }

    // If Logic stops calling the plugin for this long and then calls again, it starts afresh (a key released while the
    // plugin was not being run can never stay held). Replaceable for the checks.
    static constexpr double kGapMs = 1000.0;
    std::function<double()> clock = [] { return juce::Time::getMillisecondCounterHiRes(); };

private:
    void process (juce::MidiBuffer& midi, int numSamples, bool bypassed);
    void publish (cyf::Tick barTicks, int step, bool dataKey);
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override { loadPreset(); }
    int presetNow() const { return juce::roundToInt (apvts.getRawParameterValue (CyfParams::preset)->load()); }

    juce::AudioProcessorValueTreeState apvts;
    CyfParams::Reader reader { apvts };
    cyf::Engine engine;            // used by the audio thread only
    std::vector<cyf::InputEvent> events;
    std::vector<juce::MidiMessageMetadata> messages;
    juce::MidiBuffer out;
    std::atomic<bool> pendingReset { false }, opening { false };
    std::atomic<int> presetSeen { 0 };     // the same value once more is not a change
    std::atomic<int> zoom { kDefaultZoom };
    std::atomic<int> view { kViewLine };
    double rate = 48000.0, lastBpm = 120.0, lastCall = -1.0;
    unsigned stepsSeen = 0;
    CyfDisplay display;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CyfProcessor)
};
