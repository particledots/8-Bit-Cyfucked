#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cyf/Presets.h>

CyfProcessor::CyfProcessor()
    : AudioProcessor (BusesProperties()),   // a MIDI effect: no audio buses
      apvts (*this, nullptr, "EightBitCyfucked", CyfParams::createLayout())
{
    events.reserve (4096);
    messages.reserve (4096);
    out.ensureSize (65536);
    presetSeen = presetNow();
    apvts.addParameterListener (CyfParams::preset, this);
}

CyfProcessor::~CyfProcessor()
{
    apvts.removeParameterListener (CyfParams::preset, this);
    cancelPendingUpdate();
}

void CyfProcessor::parameterChanged (const juce::String&, float value)
{
    const int now = juce::roundToInt (value);
    if (opening.load() || presetSeen.exchange (now) == now) return;
    if (juce::MessageManager::existsAndIsCurrentThread()) loadPreset();
    else triggerAsyncUpdate();                               // automation: the controls are moved from the message thread
}

void CyfProcessor::loadPreset() { CyfParams::write (apvts, cyf::presets::apply (presetNow(), reader.read())); }

bool CyfProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}

// Logic may call these when it stops, resets or rebuilds the plugin. A MIDI effect cannot send MIDI from here, so the
// next block starts by ending every note the plugin has on.
void CyfProcessor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    engine.prepare (rate);
    out.ensureSize (65536);
}
void CyfProcessor::releaseResources() { pendingReset = true; }
void CyfProcessor::reset()            { pendingReset = true; }

void CyfProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { process (m, b.getNumSamples(), false); }
void CyfProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m)         { process (m, b.getNumSamples(), false); }
void CyfProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { process (m, b.getNumSamples(), true); }
void CyfProcessor::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { process (m, b.getNumSamples(), true); }

namespace
{
    struct BufferSink final : cyf::Sink
    {
        juce::MidiBuffer& out;
        const std::vector<juce::MidiMessageMetadata>& messages;
        const std::vector<cyf::InputEvent>& events;
        const int last;
        BufferSink (juce::MidiBuffer& o, const std::vector<juce::MidiMessageMetadata>& m, const std::vector<cyf::InputEvent>& e, int l)
            : out (o), messages (m), events (e), last (l) {}
        void cc (int offset, int channel, int number, int value) override
        {
            out.addEvent (juce::MidiMessage::controllerEvent (channel, number, value), juce::jlimit (0, last, offset));
        }
        void note (int offset, int channel, int number, int velocity) override
        {
            out.addEvent (velocity > 0 ? juce::MidiMessage::noteOn (channel, number, (juce::uint8) velocity)
                                       : juce::MidiMessage::noteOff (channel, number), juce::jlimit (0, last, offset));
        }
        void pass (int i) override { const auto& m = messages[(size_t) i]; out.addEvent (m.data, m.numBytes, events[(size_t) i].offset); }
    };
}

void CyfProcessor::process (juce::MidiBuffer& midi, int numSamples, bool bypassed)
{
    const double now = clock();
    if (lastCall >= 0.0 && now - lastCall > kGapMs) pendingReset = true;
    lastCall = now;
    if (pendingReset.exchange (false)) engine.requestReset();

    out.clear();
    events.clear();
    messages.clear();
    const int last = juce::jmax (0, numSamples - 1);
    for (const auto meta : midi)
    {
        cyf::InputEvent e;
        e.offset = juce::jlimit (0, last, meta.samplePosition);
        messages.push_back (meta);                             // the bytes stay in `midi` until this block is done
        if (meta.numBytes > 3) { events.push_back (e); continue; }                 // sysex: only passes through
        const auto m = meta.getMessage();
        e.channel = (std::uint8_t) juce::jlimit (0, 15, m.getChannel() - 1);
        if (m.isNoteOn())                                   { e.type = cyf::InputEvent::noteOn;  e.note = (std::uint8_t) m.getNoteNumber(); }
        else if (m.isNoteOff())                             { e.type = cyf::InputEvent::noteOff; e.note = (std::uint8_t) m.getNoteNumber(); }   // includes velocity 0
        else if (m.isAllNotesOff() || m.isAllSoundOff())    e.type = cyf::InputEvent::allNotesOff;
        events.push_back (e);
    }

    BufferSink sink (out, messages, events, last);
    cyf::Block b;
    b.numSamples = numSamples;
    b.sampleRate = rate;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            b.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) lastBpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { b.ppq = *ppq; b.havePosition = true; }
            if (auto sig = pos->getTimeSignature()) { b.beats = sig->numerator; b.beatUnit = sig->denominator; }
            if (auto loop = pos->getLoopPoints())
            {
                b.looping = pos->getIsLooping();
                b.loopStart = loop->ppqStart;
                b.loopEnd = loop->ppqEnd;
            }
        }
    b.bpm = lastBpm;

    const auto settings = reader.read();
    if (bypassed) engine.bypass (events.data(), (int) events.size(), sink);
    else          engine.process (settings, b, events.data(), (int) events.size(), sink);
    midi.swapWith (out);

    publish (juce::jmax ((cyf::Tick) 75, (cyf::Tick) cyf::kTicksPerQuarter * 4 * juce::jmax (1, b.beats) / juce::jmax (1, b.beatUnit)), settings.step, engine.running() && settings.data1HasKeys() && engine.dataKeyDown (settings));
}

void CyfProcessor::publish (cyf::Tick bar, int step, bool dataKey)
{
    const auto& chip = engine.chip();
    display.gates.store ((int) chip.gates());
    display.stages.store (chip.stages);
    display.strobe.store (chip.strobe);
    display.dataKey.store (dataKey);
    display.sounding.store ((int) engine.sounding());
    display.melody.store (engine.melodyNote());
    display.clock.store (engine.stepInStretch());
    if (engine.running() && engine.stepsPlayed() != stepsSeen)
    {
        stepsSeen = engine.stepsPlayed();
        const auto at = engine.lastStepTick();
        auto barNumber = at / bar;
        if (at < 0 && barNumber * bar != at) --barNumber;
        const auto length = cyf::stepTicks (step, bar);
        display.bar.store ((int) barNumber + 1);
        display.step.store ((int) ((at - barNumber * bar) / length) + 1);
        display.stepsInBar.store ((int) ((bar + length - 1) / length));
        const unsigned n = display.count.load();
        display.history[n % CyfDisplay::kHistory].store (chip.outputs);
        display.count.store (n + 1);
    }
    // strobe can move between two clocks
    if (engine.running() && display.count.load() > 0) display.history[(display.count.load() - 1) % CyfDisplay::kHistory].store (chip.outputs);
    display.running.store (engine.running());
}

void CyfProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("view", view.load(), nullptr);
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void CyfProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            setView (tree.hasProperty ("view") ? (int) tree["view"] : kViewLine);   // projects from before 0.3.0: Line
            cancelPendingUpdate();
            opening = true;                                  // the saved settings, not the preset they once came from
            apvts.replaceState (tree);
            presetSeen = presetNow();
            opening = false;
        }
}

juce::AudioProcessorEditor* CyfProcessor::createEditor() { return new CyfEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CyfProcessor(); }
