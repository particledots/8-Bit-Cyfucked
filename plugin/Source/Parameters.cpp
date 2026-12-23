#include "Parameters.h"
#include <cyf/Scales.h>

namespace CyfParams
{
const juce::StringArray stepNames     { "4 bars", "2 bars", "1 bar", "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
const juce::StringArray restartNames  { "Off", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars" };
const juce::StringArray data1Names    { "LFO", "Keys", "LFO + keys", "Empty" };
const juce::StringArray data2Names    { "Feedback", "LFO", "Feedback cut" };
const juce::StringArray shapeNames    { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random" };
const juce::StringArray strobeNames   { "Always open", "LFO", "Key opens", "Key freezes" };
const juce::StringArray keysNames     { "Used only", "Used and heard", "Only heard" };
const juce::StringArray keyNames      { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const juce::StringArray gateNames     { "Held (module)", "Every step" };
const juce::StringArray melodyFromNames  { "CV 1", "CV 2", "CV 3", "CV 4" };
const juce::StringArray melodyPlaysNames { "On every step", "When it changes" };
const juce::StringArray melodyRangeNames { "1 octave", "2 octaves", "3 octaves", "4 octaves" };
const juce::StringArray presetNames   { "Init", "Slow Drift", "Pluck Code", "Bass Cipher", "Strobe Gates", "Nine Drums", "Long Loop",
                                        "Two Waves", "Frozen Chords", "Glass Steps", "Half Open", "Random Walk", "Solo Line" };

juce::StringArray scaleNames()
{
    juce::StringArray a { "Off" };
    for (const auto& s : cyf::scales::kScales) a.add (s.name);
    return a;
}
juce::String noteId (int gate_) { return "note" + juce::String (gate_ + 1); }
juce::String onId (int gate_)   { return "on" + juce::String (gate_ + 1); }
juce::String noteName (int pitch) { return juce::MidiMessage::getMidiNoteName (pitch, true, true, 3); }

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

static void addChoice (Layout& l, const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
{
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
}
static void addBool (Layout& l, const juce::String& id, const juce::String& name, bool def)
{
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
}
static void addInt (Layout& l, const juce::String& id, const juce::String& name, int lo, int hi, int def, const juce::String& unit = {})
{
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def,
                                                      juce::AudioParameterIntAttributes().withLabel (unit)));
}
// A MIDI note, shown by its name ("D#2") in Logic's automation too.
static void addNote (Layout& l, const juce::String& id, const juce::String& name, int def)
{
    auto toText = [] (int v, int) { return noteName (v); };
    auto toValue = [] (const juce::String& t)
    {
        for (int i = 0; i < 128; ++i) if (noteName (i).equalsIgnoreCase (t.trim())) return i;
        return juce::jlimit (0, 127, t.getIntValue());
    };
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, 0, 127, def,
                                                      juce::AudioParameterIntAttributes().withStringFromValueFunction (toText).withValueFromStringFunction (toValue)));
}

Layout createLayout()
{
    const cyf::Settings d;
    Layout l;
    addChoice (l, step, "Step", stepNames, d.step);
    addChoice (l, restart, "Restart", restartNames, d.restart);
    addInt (l, startPattern, "Start pattern", 0, 255, d.startPattern);
    for (int i = 0; i < 2; ++i)
    {
        const juce::String name = "Data " + juce::String (i + 1) + " ";
        const auto& lfo = i == 0 ? d.lfo1 : d.lfo2;
        addChoice (l, source[i], name + "source", i == 0 ? data1Names : data2Names, i == 0 ? d.data1 : d.data2);
        addChoice (l, shape[i], name + "shape", shapeNames, lfo.shape);
        addInt (l, cycle[i], name + "length", 1, cyf::kMaxLfoSteps, lfo.steps, "steps");
        addInt (l, level[i], name + "level", 0, 100, lfo.level, "%");
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { offset[i], 1 }, name + "offset", juce::NormalisableRange<float> (-5.0f, 5.0f, 0.1f),
                                                            (float) lfo.offset, juce::AudioParameterFloatAttributes().withLabel ("V")));
    }
    addChoice (l, strobe, "Strobe source", strobeNames, d.strobe);
    addInt (l, strobeLength, "Strobe length", 1, cyf::kMaxLfoSteps, d.strobeSteps, "steps");
    addInt (l, strobeWidth, "Strobe open", 1, 99, d.strobeWidth, "%");
    addNote (l, strobeKey, "Strobe key", d.strobeKey);
    addChoice (l, keys, "Keys you play", keysNames, d.keys);
    for (int i = 0; i < 9; ++i) addNote (l, noteId (i), i == 8 ? juce::String ("Serial note") : "Stage " + juce::String (i + 1) + " note", d.note[i]);
    for (int i = 0; i < 9; ++i) addBool (l, onId (i), i == 8 ? juce::String ("Serial on") : "Stage " + juce::String (i + 1) + " on", true);
    addChoice (l, scale, "Scale", scaleNames(), d.scale);
    addChoice (l, key, "Key", keyNames, d.key);
    addInt (l, velocity, "Velocity", 1, 127, d.velocity);
    addChoice (l, gate, "Gate", gateNames, d.gateMode);
    addInt (l, gateLength, "Gate length", 5, 100, d.lengthPercent, "%");
    addInt (l, noteChannel, "Note channel", 1, 16, d.noteChannel);
    for (int i = 0; i < 4; ++i) addBool (l, cvOnIds[i], "CV " + juce::String (i + 1) + " on", true);
    addInt (l, ccChannel, "CC channel", 1, 16, d.ccChannel);
    // From 0.2.0
    addBool (l, melodyOn, "Melody on", false);
    addChoice (l, melodyFrom, "Melody from", melodyFromNames, 0);
    addChoice (l, melodyPlays, "Melody plays", melodyPlaysNames, 1);
    addInt (l, melodyLowest, "Melody lowest octave", 0, 6, 3);
    addChoice (l, melodyRange, "Melody range", melodyRangeNames, 1);
    addInt (l, melodyChannel, "Melody channel", 1, 16, 2);
    // "Meta": it moves other controls. Apple's validator insists that such a control says so.
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { preset, 1 }, "Preset", presetNames, 0,
                                                         juce::AudioParameterChoiceAttributes().withMeta (true)));
    return l;
}

Reader::Reader (juce::AudioProcessorValueTreeState& a)
{
    auto at = [&] (int i, const juce::String& id) { v[i] = a.getRawParameterValue (id); jassert (v[i] != nullptr); };
    at (iStep, step); at (iRestart, restart); at (iPattern, startPattern);
    for (int i = 0; i < 2; ++i)
    {
        const int b = iData + 5 * i;
        at (b, source[i]); at (b + 1, shape[i]); at (b + 2, cycle[i]); at (b + 3, level[i]); at (b + 4, offset[i]);
    }
    at (iStrobe, strobe); at (iStrobeLength, strobeLength); at (iStrobeWidth, strobeWidth); at (iStrobeKey, strobeKey); at (iKeys, keys);
    for (int i = 0; i < 9; ++i) { at (iNote1 + i, noteId (i)); at (iOn1 + i, onId (i)); }
    at (iScale, scale); at (iKey, key); at (iVelocity, velocity); at (iGate, gate); at (iGateLength, gateLength); at (iNoteChannel, noteChannel);
    for (int i = 0; i < 4; ++i) at (iCv1 + i, cvOnIds[i]);
    at (iCcChannel, ccChannel);
    at (iMelodyOn, melodyOn); at (iMelodyFrom, melodyFrom); at (iMelodyPlays, melodyPlays);
    at (iMelodyLowest, melodyLowest); at (iMelodyRange, melodyRange); at (iMelodyChannel, melodyChannel);
}

cyf::Settings Reader::read() const
{
    cyf::Settings s;
    s.step = get (iStep); s.restart = get (iRestart); s.startPattern = (std::uint8_t) pattern();
    s.data1 = get (iData); s.data2 = get (iData + 5);
    for (int i = 0; i < 2; ++i)
    {
        const int b = iData + 5 * i;
        // the offset in whole tenths, so the same setting always gives the same number
        (i == 0 ? s.lfo1 : s.lfo2) = cyf::Lfo { get (b + 1), get (b + 2), get (b + 3), (double) juce::roundToInt (v[b + 4]->load() * 10.0f) / 10.0 };
    }
    s.strobe = get (iStrobe); s.strobeSteps = get (iStrobeLength); s.strobeWidth = get (iStrobeWidth); s.strobeKey = get (iStrobeKey);
    s.keys = get (iKeys);
    s.gatesOn = 0;
    for (int i = 0; i < 9; ++i)
    {
        s.note[i] = get (iNote1 + i);
        if (v[iOn1 + i]->load() >= 0.5f) s.gatesOn |= 1u << i;
    }
    s.scale = get (iScale); s.key = get (iKey); s.velocity = get (iVelocity); s.gateMode = get (iGate); s.lengthPercent = get (iGateLength);
    s.noteChannel = get (iNoteChannel);
    for (int i = 0; i < 4; ++i) s.cvOn[i] = v[iCv1 + i]->load() >= 0.5f;
    s.ccChannel = get (iCcChannel);
    s.melodyOn = v[iMelodyOn]->load() >= 0.5f; s.melodyFrom = get (iMelodyFrom); s.melodyPlays = get (iMelodyPlays);
    s.melodyLowest = get (iMelodyLowest); s.melodyRange = get (iMelodyRange) + 1; s.melodyChannel = get (iMelodyChannel);
    return s;
}

void write (juce::AudioProcessorValueTreeState& a, const cyf::Settings& s)
{
    auto move = [&a] (const juce::String& id, double value)
    {
        auto* p = a.getParameter (id);
        if (p == nullptr || std::abs ((double) p->convertFrom0to1 (p->getValue()) - value) < 0.01) return;      // the finest control moves in steps of 0.1
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
        p->endChangeGesture();
    };
    move (step, s.step); move (restart, s.restart); move (startPattern, s.startPattern);
    for (int i = 0; i < 2; ++i)
    {
        const auto& lfo = i == 0 ? s.lfo1 : s.lfo2;
        move (source[i], i == 0 ? s.data1 : s.data2);
        move (shape[i], lfo.shape); move (cycle[i], lfo.steps); move (level[i], lfo.level); move (offset[i], lfo.offset);
    }
    move (strobe, s.strobe); move (strobeLength, s.strobeSteps); move (strobeWidth, s.strobeWidth); move (strobeKey, s.strobeKey); move (keys, s.keys);
    for (int i = 0; i < 9; ++i) { move (noteId (i), s.note[i]); move (onId (i), (s.gatesOn >> i) & 1u); }
    move (scale, s.scale); move (key, s.key); move (velocity, s.velocity); move (gate, s.gateMode); move (gateLength, s.lengthPercent);
    move (noteChannel, s.noteChannel);
    for (int i = 0; i < 4; ++i) move (cvOnIds[i], s.cvOn[i] ? 1 : 0);
    move (ccChannel, s.ccChannel);
    move (melodyOn, s.melodyOn ? 1 : 0); move (melodyFrom, s.melodyFrom); move (melodyPlays, s.melodyPlays);
    move (melodyLowest, s.melodyLowest); move (melodyRange, s.melodyRange - 1); move (melodyChannel, s.melodyChannel);
}
}
