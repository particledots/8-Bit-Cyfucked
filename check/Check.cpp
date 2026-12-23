// CyfCheck: runs the plugin layer without a host. The build workflow runs it on every push and fails if any check fails.
// Built like CELLOMATA 1015's check.
//
//   1. The control list is exactly what each earlier version shipped (golden/layout-<version>.txt).
//   2. Projects saved by each earlier version load unchanged.
//   3. It is a MIDI effect: no audio buses, MIDI in and out, no latency, no tail, 54 controls.
//   4. The MIDI path: first load makes notes on Play; keys, controllers and sysex pass or stop as Keys says; CC on channel 8.
//      Every control is heard. The presets: each loads what it should and leaves Scale, Key and the track's settings alone;
//      opening a project never loads one.
//   5. Heavy automation of every control, Stop, reset, bypass, a pause in Logic's calls: no note is left on.
//   6. The panel at five zooms: the title inside its ornaments (in the drawn pixels), every text fits and none touches
//      another or a control, no controls overlap, every menu entry fits, every control moves only its own parameter, controls
//      that do nothing are dimmed.
//   7. The panel shows what the plugin does: stages, strobe, feedback, notes, note names, data scopes, place.
//   8. The fixed artwork is a stored picture; the live update is much lighter than drawing the whole panel; nothing is
//      redrawn when nothing changed.
//   --write-golden writes this version's golden files; --snapshot <folder> writes pictures of the panel.

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <set>
#include "Parameters.h"
#include <cyf/Presets.h>

#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <random>
#include <vector>

static int checks = 0, failures = 0;
#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

using namespace CyfParams;
static const char* const kVersions[] = { "0.1.0", "0.2.0", "0.3.0", "0.4.0" };   // every version that shipped a golden list and state

static std::vector<juce::RangedAudioParameter*> allParams (CyfProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base)) v.push_back (p);
    return v;
}
static juce::RangedAudioParameter* P (CyfProcessor& proc, const juce::String& id) { return proc.getValueTreeState().getParameter (id); }
static float realOf (CyfProcessor& proc, const juce::String& id) { return P (proc, id)->convertFrom0to1 (P (proc, id)->getValue()); }
static void setReal (CyfProcessor& proc, const juce::String& id, float v) { P (proc, id)->setValueNotifyingHost (P (proc, id)->convertTo0to1 (v)); }

struct Out { int pos; juce::MidiMessage m; };

// The plugin with a play head we can start, stop and move.
struct Runner final : juce::AudioPlayHead
{
    CyfProcessor proc;
    bool playing = false, looping = false;
    double ppq = 0.0, bpm = 120.0, sr = 48000.0, now = 0.0, loopStart = 0.0, loopEnd = 4.0;
    int beats = 4, unit = 4;
    std::map<std::pair<int, int>, bool> on;                     // what a synth has on
    std::vector<Out> last;

    Runner()
    {
        proc.clock = [this] { return now; };
        proc.setPlayHead (this);
        proc.setRateAndBufferSizeDetails (sr, 512);
        proc.prepareToPlay (sr, 512);
    }
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setIsPlaying (playing);
        i.setPpqPosition (ppq);
        i.setBpm (bpm);
        i.setTimeSignature (TimeSignature { beats, unit });
        i.setIsLooping (looping);
        i.setLoopPoints (LoopPoints { loopStart, loopEnd });
        return i;
    }
    std::vector<Out>& block (juce::MidiBuffer midi = {}, int n = 512, bool bypassed = false)
    {
        juce::AudioBuffer<float> audio (0, n);
        if (bypassed) proc.processBlockBypassed (audio, midi); else proc.processBlock (audio, midi);
        last.clear();
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            last.push_back ({ meta.samplePosition, m });
            if (m.isNoteOn()) on[{ m.getChannel(), m.getNoteNumber() }] = true;
            if (m.isNoteOff()) on[{ m.getChannel(), m.getNoteNumber() }] = false;
            if (m.isAllNotesOff()) for (auto& k : on) if (k.first.first == m.getChannel()) k.second = false;
        }
        now += 1000.0 * n / sr;
        if (playing) { ppq += n * bpm / 60.0 / sr; if (looping && ppq >= loopEnd) ppq -= loopEnd - loopStart; }
        return last;
    }
    int notesOn() const { int n = 0; for (auto& k : on) n += k.second ? 1 : 0; return n; }
    void playTo (double q) { playing = true; while (ppq < q) block(); }
};
static juce::MidiBuffer one (const juce::MidiMessage& m, int pos = 0) { juce::MidiBuffer b; b.addEvent (m, pos); return b; }

// ------------------------------------------------------------------------------------------------ 1, 2. control list, old projects

static juce::StringArray dumpLayout (CyfProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 3) << ".." << juce::String (r.end, 3) << " step " << juce::String (r.interval, 3)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 3);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

// The value every control gets in a golden project: away from its default. Never change this for a shipped version.
static float goldenValue (juce::RangedAudioParameter* p, int i, const juce::String& version)
{
    const int n = juce::jmin (p->getNumSteps(), 1000);
    int k = version == "0.1.0" ? (i * 7 + 3) % n : (i * 5 + 2) % n;
    float v = (float) k / (float) (n - 1);
    if (std::abs (v - p->getDefaultValue()) < 1.0e-3f) v = (float) ((k + 1) % n) / (float) (n - 1);
    return p->convertTo0to1 (p->convertFrom0to1 (v));
}

static void testControlList (const juce::File& dir, bool write)
{
    CyfProcessor proc;
    const auto now = dumpLayout (proc);
    if (write)
    {   // writes the golden files of THIS version only, and never overwrites a version that already shipped
        const juce::String version (JucePlugin_VersionString);
        const auto golden = dir.getChildFile ("layout-" + version + ".txt"), state = dir.getChildFile ("state-" + version + ".xml");
        if (golden.existsAsFile() || state.existsAsFile()) { std::printf ("golden files for %s already exist: not touched\n", version.toRawUTF8()); return; }
        golden.replaceWithText (now.joinIntoString ("\n") + "\n", false, false, "\n");
        auto params = allParams (proc);
        // the preset first: it moves other controls, which then get their own values
        for (int i = (int) params.size(); --i >= 0;) params[(size_t) i]->setValueNotifyingHost (goldenValue (params[(size_t) i], i, version));
        proc.setZoom (3);
        proc.setView (CyfProcessor::kViewRotary);
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        state.replaceWithText (juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize())->toString(), false, false, "\n");
        std::printf ("wrote %s (%d controls) and %s\n", golden.getFileName().toRawUTF8(), now.size(), state.getFileName().toRawUTF8());
        return;
    }
    for (const char* version : kVersions)
    {
        juce::StringArray old;
        old.addLines (dir.getChildFile (juce::String ("layout-") + version + ".txt").loadFileAsString());
        old.removeEmptyStrings();
        CHECK (old.size() >= kNumControls && now.size() >= old.size(), "%s shipped %d controls, now %d", version, old.size(), now.size());
        int same = 0;
        for (int i = 0; i < old.size() && i < now.size(); ++i)
        {
            if (old[i] == now[i]) ++same;
            else std::printf ("control %d differs from %s:\n   shipped: %s\n   now:     %s\n", i, version, old[i].toRawUTF8(), now[i].toRawUTF8());
        }
        CHECK (same == old.size(), "%d of %d controls identical to %s", same, old.size(), version);
        std::printf ("control list: %d controls, first %d identical to %s\n", now.size(), same, version);
    }
    for (int i = kNumControls; i < now.size(); ++i) CHECK (now[i].contains (" v2 "), "a control added after 0.1.0 must be version 2: %s", now[i].toRawUTF8());
}

static void testOldProjects (const juce::File& dir)
{
    for (const char* version : kVersions)
    {
        const auto xml = juce::parseXML (dir.getChildFile (juce::String ("state-") + version + ".xml"));
        CHECK (xml != nullptr, "golden state %s readable", version);
        if (xml == nullptr) continue;
        CHECK (xml->getStringAttribute ("pluginVersion") == version, "golden state is from %s", version);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*xml, mb);
        Runner r;
        const bool hasView = juce::String (version) != "0.1.0" && juce::String (version) != "0.2.0";
        r.proc.setView (hasView ? CyfProcessor::kViewLine : CyfProcessor::kViewRotary);   // the opposite of what must come
        r.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (r.proc.getView() == (hasView ? CyfProcessor::kViewRotary : CyfProcessor::kViewLine), "%s: the view it opens in (%d)", version, r.proc.getView());
        auto params = allParams (r.proc);
        int same = 0;
        for (int i = 0; i < kNumControls; ++i)
        {
            auto* p = params[(size_t) i];
            const float want = goldenValue (p, i, version);
            if (std::abs (p->convertFrom0to1 (p->getValue()) - p->convertFrom0to1 (want)) < 0.01f) ++same;
            else std::printf ("  %s: %f, saved %f\n", p->paramID.toRawUTF8(), p->getValue(), want);
        }
        CHECK (same == kNumControls, "project saved by %s: %d of %d controls restored", version, same, kNumControls);
        CHECK (r.proc.getZoom() == 3, "its zoom too (%d)", r.proc.getZoom());
        juce::MemoryBlock again;
        r.proc.getStateInformation (again);
        CyfProcessor second;
        second.setStateInformation (again.getData(), (int) again.getSize());
        auto p2 = allParams (second);
        int same2 = 0;
        for (int i = 0; i < kNumControls; ++i) same2 += juce::approximatelyEqual (p2[(size_t) i]->convertFrom0to1 (p2[(size_t) i]->getValue()), params[(size_t) i]->convertFrom0to1 (params[(size_t) i]->getValue())) ? 1 : 0;
        CHECK (same2 == kNumControls, "save and reopen: %d of %d", same2, kNumControls);
        r.playTo (32.0); r.playing = false; r.block();
        CHECK (r.notesOn() == 0, "it plays and stops with nothing left on");
        std::printf ("old projects: %s restored (%d controls)\n", version, same);
    }
    CyfProcessor proc;
    const char junk[] = "not a saved state";
    proc.setStateInformation (junk, (int) sizeof (junk));
    for (auto* p : allParams (proc)) CHECK (juce::approximatelyEqual (p->getValue(), p->getDefaultValue()), "a junk state is ignored (%s)", p->paramID.toRawUTF8());
    // Every start pattern, note and offset survives Logic's 0 to 1 values and saving.
    int wrong = 0;
    for (int x = 0; x < 256; ++x)
    {
        CyfProcessor a, b;
        setReal (a, startPattern, (float) x);
        setReal (a, offset[0], (float) (x % 101 - 50) / 10.0f);
        setReal (a, noteId (3), (float) (x % 128));
        juce::MemoryBlock mb; a.getStateInformation (mb); b.setStateInformation (mb.getData(), (int) mb.getSize());
        const auto s = b.getReader().read();
        wrong += s.startPattern != x || std::abs (s.lfo1.offset - (x % 101 - 50) / 10.0) > 1.0e-9 || s.note[3] != x % 128 ? 1 : 0;
    }
    CHECK (wrong == 0, "every start pattern, note and offset survives saving (%d wrong)", wrong);
}

// ------------------------------------------------------------------------------------------------ 3. flags

static void testFlags()
{
    CyfProcessor proc;
    CHECK (proc.isMidiEffect() && proc.acceptsMidi() && proc.producesMidi(), "MIDI effect, MIDI in and out");
    CHECK (proc.getBusCount (true) == 0 && proc.getBusCount (false) == 0, "no audio buses");
    CHECK (proc.getLatencySamples() == 0 && proc.getTailLengthSeconds() <= 0.0, "no latency, no tail");
    CHECK (proc.getName() == "8-Bit Cyfucked", "name: %s", proc.getName().toRawUTF8());
    CHECK ((int) allParams (proc).size() == kNumControls, "%d controls", (int) allParams (proc).size());
    std::map<juce::String, int> names;
    for (auto* p : allParams (proc)) { ++names[p->getName (100)]; CHECK (! p->paramID.containsAnyOf ("- ."), "plain id %s", p->paramID.toRawUTF8()); }
    CHECK ((int) names.size() == kNumControls, "every control has its own name");
    // Apple's validator fails a plugin whose control moves others without saying so ("meta"). Try every control.
    for (auto* p : allParams (proc))
    {
        CyfProcessor fresh;
        auto* own = P (fresh, p->paramID);
        int others = 0;
        for (float v : { 1.0f, 0.0f, 0.5f })
        {
            std::vector<float> before; for (auto* q : allParams (fresh)) before.push_back (q->getValue());
            own->setValueNotifyingHost (v);
            size_t i = 0; for (auto* q : allParams (fresh)) { others += q != own && ! juce::approximatelyEqual (q->getValue(), before[i]) ? 1 : 0; ++i; }
        }
        CHECK (others == 0 ? (! own->isMetaParameter() || p->paramID == preset) : own->isMetaParameter(), "%s moves %d other controls and is %sdeclared as a control that does", p->paramID.toRawUTF8(), others, own->isMetaParameter() ? "" : "not ");
    }
    // The controls' defaults are the engine's.
    const auto s = proc.getReader().read();
    const cyf::Settings d;
    bool same = s.step == d.step && s.restart == d.restart && s.startPattern == d.startPattern && s.data1 == d.data1 && s.data2 == d.data2 && s.lfo1 == d.lfo1 && s.lfo2 == d.lfo2
                && s.strobe == d.strobe && s.strobeSteps == d.strobeSteps && s.strobeWidth == d.strobeWidth && s.strobeKey == d.strobeKey && s.keys == d.keys && s.gatesOn == d.gatesOn
                && s.scale == 0 && s.key == d.key && s.velocity == d.velocity && s.gateMode == d.gateMode && s.lengthPercent == d.lengthPercent && s.noteChannel == d.noteChannel && s.ccChannel == 8;
    for (int i = 0; i < 9; ++i) same = same && s.note[i] == d.note[i];
    CHECK (same, "the defaults");
    auto* n1 = P (proc, noteId (0));
    int texts = 0;
    for (int i = 0; i < 128; ++i) texts += n1->getText (n1->convertTo0to1 ((float) i), 0) == noteName (i) && juce::roundToInt (n1->convertFrom0to1 (n1->getValueForText (noteName (i)))) == i ? 1 : 0;
    CHECK (texts == 128, "notes are shown and read by name (%d of 128)", texts);
    CHECK (noteName (48) == "C2" && noteName (60) == "C3" && noteName (51) == "D#2", "Logic's note names");
}

// ------------------------------------------------------------------------------------------------ 4. the MIDI path

static void testMidiPath()
{
    {   // first load, stopped: silent. Play: notes at once.
        Runner r;
        int n = 0;
        for (int i = 0; i < 50; ++i) n += (int) r.block().size();
        CHECK (n == 0, "nothing is sent before Play (%d)", n);
        r.playing = true;
        r.block();
        int notes = 0, cc = 0;
        for (auto& o : r.last) { notes += o.m.isNoteOn() ? 1 : 0; cc += o.m.isController() && o.m.getChannel() == 8 ? 1 : 0; }
        CHECK (notes == 1 && cc >= 8, "first load: Play makes a note at once (%d notes, %d CC)", notes, cc);
        int ons = 0, wrong = 0;
        while (r.ppq < 64.0) for (auto& o : r.block()) { ons += o.m.isNoteOn() ? 1 : 0; if (o.m.isNoteOnOrOff()) wrong += o.m.getChannel() != 1; else wrong += ! (o.m.isController() && o.m.getChannel() == 8); }
        CHECK (ons > 200 && wrong == 0, "and goes on: %d notes in 16 bars, all on channel 1, the CC on channel 8 (%d wrong)", ons, wrong);
        r.playing = false; r.block();
        CHECK (r.notesOn() == 0, "Stop ends every note");
        std::printf ("first load: %d notes in 16 bars\n", ons);
    }
    for (int mode = 0; mode < 3; ++mode) for (int playing = 0; playing < 2; ++playing)
    {
        Runner r;
        setReal (r.proc, keys, (float) mode);
        for (int i = 0; i < 9; ++i) setReal (r.proc, onId (i), 0.0f);
        for (auto* id : cvOnIds) setReal (r.proc, id, 0.0f);
        r.playing = playing != 0;
        r.block();
        const juce::uint8 sys[] = { 0x43, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
        juce::MidiBuffer in;
        in.addEvent (juce::MidiMessage::noteOn (3, 60, (juce::uint8) 77), 5);
        in.addEvent (juce::MidiMessage::controllerEvent (1, 1, 64), 5);
        in.addEvent (juce::MidiMessage::pitchWheel (2, 9000), 6);
        in.addEvent (juce::MidiMessage::createSysExMessage (sys, 10), 7);
        in.addEvent (juce::MidiMessage::channelPressureChange (1, 40), 8);
        in.addEvent (juce::MidiMessage::controllerEvent (8, 20, 3), 9);
        in.addEvent (juce::MidiMessage::programChange (1, 4), 400);
        in.addEvent (juce::MidiMessage::noteOff (3, 60), 500);
        std::vector<Out> want;
        for (const auto meta : in) { const auto m = meta.getMessage(); if (mode > 0 || ! m.isNoteOnOrOff()) want.push_back ({ meta.samplePosition, m }); }
        const auto got = r.block (in);
        bool same = got.size() == want.size();
        for (size_t i = 0; same && i < got.size(); ++i)
            same = got[i].pos == want[i].pos && got[i].m.getRawDataSize() == want[i].m.getRawDataSize() && std::memcmp (got[i].m.getRawData(), want[i].m.getRawData(), (size_t) want[i].m.getRawDataSize()) == 0;
        CHECK (same, "%s, %s: messages pass byte for byte, at their place and in order (%d of %d)", keysNames[mode].toRawUTF8(), playing ? "playing" : "stopped", (int) got.size(), (int) want.size());
    }
    {   // every control is heard (from settings where it can be)
        int silent = 0;
        CyfProcessor names;
        for (auto* np : allParams (names))
        {
            const auto id = np->paramID;
            Runner a, b;
            for (auto* r : { &a, &b })
            {
                setReal (r->proc, source[1], id == source[1] ? 0.0f : 1.0f);               // both LFOs running
                setReal (r->proc, strobe, id == strobeKey ? 2.0f : 1.0f);
                setReal (r->proc, scale, 1.0f); setReal (r->proc, gate, 1.0f); setReal (r->proc, startPattern, 255.0f);
                setReal (r->proc, level[0], 60.0f); setReal (r->proc, level[1], 60.0f); setReal (r->proc, melodyOn, 1.0f);
            }
            auto* p = P (b.proc, id);
            p->setValueNotifyingHost (p->getValue() < 0.5f ? 1.0f : 0.0f);
            if (id == strobeKey) setReal (b.proc, id, 60.0f);
            if (id == restart) setReal (b.proc, id, 1.0f);                                 // every bar, inside the 3.7 bars played
            a.playing = b.playing = true;
            bool same = true;
            for (int i = 0; i < 700 && same; ++i)
            {
                juce::MidiBuffer in;
                if (i % 40 == 20) in.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 80), 3);
                if (i % 40 == 39) in.addEvent (juce::MidiMessage::noteOff (1, 60), 3);
                a.block (in); b.block (in);
                same = a.last.size() == b.last.size();
                for (size_t k = 0; same && k < a.last.size(); ++k) same = a.last[k].pos == b.last[k].pos && a.last[k].m.getDescription() == b.last[k].m.getDescription();
            }
            silent += same ? 1 : 0; CHECK (! same, "%s is heard", id.toRawUTF8());
        }
        std::printf ("controls: %d of %d heard\n", kNumControls - silent, kNumControls);
    }
}

static bool sameSettings (const cyf::Settings& a, const cyf::Settings& b)
{
    bool same = a.step == b.step && a.restart == b.restart && a.startPattern == b.startPattern && a.data1 == b.data1 && a.data2 == b.data2 && a.lfo1 == b.lfo1 && a.lfo2 == b.lfo2
                && a.strobe == b.strobe && a.strobeSteps == b.strobeSteps && a.strobeWidth == b.strobeWidth && a.strobeKey == b.strobeKey && a.keys == b.keys && a.gatesOn == b.gatesOn
                && a.scale == b.scale && a.key == b.key && a.velocity == b.velocity && a.gateMode == b.gateMode && a.lengthPercent == b.lengthPercent && a.noteChannel == b.noteChannel
                && a.ccChannel == b.ccChannel && a.melodyOn == b.melodyOn && a.melodyFrom == b.melodyFrom && a.melodyPlays == b.melodyPlays && a.melodyLowest == b.melodyLowest
                && a.melodyRange == b.melodyRange && a.melodyChannel == b.melodyChannel;
    for (int i = 0; i < 9; ++i) same = same && a.note[i] == b.note[i];
    for (int i = 0; i < 4; ++i) same = same && a.cvOn[i] == b.cvOn[i];
    return same;
}

static void testPresets()
{
    namespace presets = cyf::presets;
    CHECK (presetNames.size() == presets::kNum, "%d presets", presetNames.size());
    for (int i = 0; i < presets::kNum; ++i) CHECK (presetNames[i] == presets::kNames[i], "preset %d is %s in the menu and in the engine", i, presets::kNames[i]);
    const juce::StringArray kept { scale, key, keys, noteChannel, melodyChannel, ccChannel, cvOnIds[0], cvOnIds[1], cvOnIds[2], cvOnIds[3] };
    std::vector<std::vector<float>> all;
    for (int i = 0; i < presets::kNum; ++i)
    {
        CyfProcessor proc;
        proc.setZoom (3);
        std::map<juce::String, float> own;
        setReal (proc, preset, i == 0 ? 1.0f : 0.0f);
        for (auto* p : allParams (proc)) if (p->paramID != preset) { p->setValueNotifyingHost (goldenValue (p, 5, "0.2.0")); own[p->paramID] = p->getValue(); }
        const auto mine = proc.getReader().read();
        setReal (proc, preset, (float) i);
        std::vector<float> v;
        for (auto* p : allParams (proc))
        {
            if (kept.contains (p->paramID)) CHECK (juce::approximatelyEqual (p->getValue(), own[p->paramID]), "%s leaves %s alone", presets::kNames[i], p->paramID.toRawUTF8());
            else if (p->paramID != preset) v.push_back (p->getValue());
        }
        all.push_back (v);
        CHECK (juce::roundToInt (realOf (proc, preset)) == i && proc.getZoom() == 3, "the menu names it, the zoom stays");
        CHECK (sameSettings (proc.getReader().read(), presets::apply (i, mine)), "%s sets every control to exactly what the engine's preset says", presets::kNames[i]);
        // A change after loading survives saving and reopening: opening never loads the preset, in a fresh plugin or over another preset.
        setReal (proc, velocity, 11.0f); setReal (proc, noteId (2), 99.0f);
        juce::MemoryBlock mb; proc.getStateInformation (mb);
        for (int other = -1; other < presets::kNum; other += 7)
        {
            CyfProcessor reopened;
            if (other >= 0) setReal (reopened, preset, (float) other);
            reopened.setStateInformation (mb.getData(), (int) mb.getSize());
            CHECK (sameSettings (reopened.getReader().read(), proc.getReader().read()) && juce::roundToInt (realOf (reopened, preset)) == i, "%s: a changed sound reopens as saved", presets::kNames[i]);
            setReal (reopened, preset, (float) i);                       // a host repeating the value it already has
            CHECK (juce::roundToInt (realOf (reopened, velocity)) == 11, "the same value once more loads nothing");
            setReal (reopened, preset, (float) ((i + 1) % presets::kNum));
            CHECK (juce::roundToInt (realOf (reopened, noteId (2))) == presets::make ((i + 1) % presets::kNum).note[2], "and the menu still works after opening");
        }
        proc.loadPreset();
        CHECK (juce::roundToInt (realOf (proc, velocity)) == presets::make (i).velocity, "loading it again brings it back");
    }
    for (size_t i = 0; i < all.size(); ++i) for (size_t k = i + 1; k < all.size(); ++k) CHECK (all[i] != all[k], "presets %d and %d differ", (int) i, (int) k);
    { CyfProcessor proc; setReal (proc, velocity, 11.0f); setReal (proc, preset, 0.0f); CHECK (juce::roundToInt (realOf (proc, velocity)) == 11, "a host setting Preset to the Init it already shows changes nothing"); }
    {   // changed while playing, one after another: nothing left on
        Runner r; r.playing = true;
        for (int i = 0; i < 40; ++i) { setReal (r.proc, preset, (float) ((i * 5) % presets::kNum)); r.playTo (r.ppq + 1.3); }
        r.playing = false; r.block(); CHECK (r.notesOn() == 0, "changing presets while playing leaves nothing on (%d)", r.notesOn());
    }
    std::printf ("presets: %d, each loads, leaves Scale, Key and the track's settings alone, and never loads when a project is opened\n", presets::kNum);
}

// ------------------------------------------------------------------------------------------------ 5. rough treatment

static void testAutomation()
{
    std::mt19937 g (11);
    int messages = 0, blocks = 0, stuck = 0, bypassLeft = 0;
    for (int round = 0; round < 24; ++round)
    {
        Runner r;
        auto params = allParams (r.proc);
        r.playing = true;
        std::map<int, bool> down;
        for (int i = 0; i < 1500; ++i)
        {
            // every control moving all the time
            for (auto* p : params) if (g() % 6 == 0) p->setValueNotifyingHost ((float) (g() % 1001) / 1000.0f);
            juce::MidiBuffer in;
            if (g() % 5 == 0) { const int k = 36 + (int) (g() % 48); in.addEvent (down[k] ? juce::MidiMessage::noteOff (1, k) : juce::MidiMessage::noteOn (1, k, (juce::uint8) 80), 0); down[k] = ! down[k]; }
            if (g() % 60 == 0) r.playing = ! r.playing;
            if (g() % 60 == 0) r.ppq = (double) (g() % 4000) / 10.0;
            if (g() % 80 == 0) r.proc.reset();
            if (g() % 150 == 0) { r.proc.releaseResources(); r.proc.prepareToPlay (r.sr, 512); }
            if (g() % 100 == 0) r.now += 5000.0;
            const bool bypass = g() % 50 == 0;
            messages += (int) r.block (in, g() % 20 == 0 ? (int) (g() % 3) : 512, bypass).size();
            ++blocks;
            if (bypass) bypassLeft += r.proc.getDisplay().sounding.load() != 0 ? 1 : 0;
        }
        juce::MidiBuffer in;
        for (auto& k : down) if (k.second) in.addEvent (juce::MidiMessage::noteOff (1, k.first), 0);
        r.playing = false;
        r.block (in); r.block();
        stuck += r.notesOn();
    }
    CHECK (stuck == 0 && bypassLeft == 0, "every control automated in %d blocks, with stops, jumps, resets and bypass: %d notes left on", blocks, stuck);
    std::printf ("automation: %d blocks with every control moving, %d messages, %d notes left on\n", blocks, messages, stuck);
}

// ------------------------------------------------------------------------------------------------ 6. the panel

static juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id) return &c;
    for (auto* child : c.getChildren())
        if (auto* f = findById (*child, id)) return f;
    return nullptr;
}
static std::unique_ptr<CyfEditor> open (CyfProcessor& proc)
{
    std::unique_ptr<CyfEditor> ed (dynamic_cast<CyfEditor*> (proc.createEditor()));
    return ed;
}
static juce::MouseEvent mouse (juce::Component& c, float x, float y, juce::Point<float> from)
{
    const auto t = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), { x, y }, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, from, t, 1, false };
}
static void click (juce::Component& c, float x, float y) { const auto e = mouse (c, x, y, { x, y }); c.mouseDown (e); c.mouseUp (e); }

static void testTextsInView (CyfProcessor&, const char*);
static void testTexts (CyfProcessor& proc, const char* what)
{
    for (int view = 0; view < 2; ++view)
    {
        const int was = proc.getView();
        proc.setView (view);
        testTextsInView (proc, (juce::String (what) + (view == 0 ? ", Line" : ", Rotary")).toRawUTF8());
        proc.setView (was);
    }
}
static void testTextsInView (CyfProcessor& proc, const char* what)
{
    auto ed = open (proc);
    auto& panel = ed->getPanel();
    std::vector<CyfDraw::Drawn> texts;
    panel.getBackdrop().setBufferedToImage (false);
    CyfDraw::recorder = &texts;
    ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    CyfDraw::recorder = nullptr;
    CHECK (texts.size() > 100, "%s: %d texts drawn", what, (int) texts.size());
    int bad = 0;
    auto say = [&] (const char* why, const juce::String& a, const juce::String& b) { if (++bad <= 12) std::printf ("   %s: %s: \"%s\" / \"%s\"\n", what, why, a.toRawUTF8(), b.toRawUTF8()); };
    const juce::Rectangle<float> all (8.0f, 6.0f, CyfStyle::panelW - 16.0f, CyfStyle::panelH - 12.0f);
    for (size_t i = 0; i < texts.size(); ++i)
    {
        if (! all.contains (texts[i].area)) say ("outside the panel", texts[i].text, {});
        for (size_t k = i + 1; k < texts.size(); ++k)
            if (texts[i].area.expanded (1.5f, 0.0f).intersects (texts[k].area.expanded (1.5f, 0.0f))) say ("two texts touch", texts[i].text, texts[k].text);
        for (auto* c : panel.getChildren())
        {
            if (c == &panel.getBackdrop()) continue;
            const bool own = c->getName() == texts[i].where;
            const bool control = dynamic_cast<CyfMenu*> (c) || dynamic_cast<CyfKnob*> (c) || dynamic_cast<CyfLamp*> (c) || dynamic_cast<CyfNumber*> (c)
                                 || dynamic_cast<CyfDataScope*> (c) || dynamic_cast<CyfCvScope*> (c) || dynamic_cast<CyfXor*> (c) || dynamic_cast<CyfIndicator*> (c) || dynamic_cast<juce::ComboBox*> (c)
                                 || dynamic_cast<CyfViewLamp*> (c);
            auto area = c->getBounds().toFloat();
            if (dynamic_cast<CyfKnob*> (c)) area = area.withTrimmedBottom (5.0f);           // the ring is open at the bottom
            if (own && dynamic_cast<CyfText*> (c) == nullptr && dynamic_cast<CyfWord*> (c) == nullptr)
            {
                if (dynamic_cast<juce::ComboBox*> (c)) area = area.withTrimmedLeft (6.0f).withTrimmedRight (16.0f);
                if (control && ! area.contains (texts[i].area)) say ("does not fit its control", texts[i].text, c->getName());
            }
            else if (control && ! own && area.intersects (texts[i].area)) say ("text on a control", texts[i].text, c->getName());
        }
    }
    CHECK (bad == 0, "%s: every text fits and none touches another or a control (%d problems)", what, bad);
}

// Line and Rotary: the two lamps, what moves and what does not, saving, and the ring itself.
static void testViews()
{
    CyfProcessor proc;
    auto ed = open (proc);
    auto& panel = ed->getPanel();
    auto bounds = [] (CyfPanel& p) { std::map<juce::String, juce::Rectangle<int>> m; int n = 0; for (auto* c : p.getChildren()) m[juce::String (n++) + " " + c->getName()] = c->getBounds(); return m; };
    auto values = [&] { std::vector<float> v; for (auto* p : allParams (proc)) v.push_back (p->getValue()); return v; };
    auto lamp = [&] (const char* id) { return dynamic_cast<CyfViewLamp*> (findById (panel, id)); };
    CHECK (proc.getView() == CyfProcessor::kViewLine && lamp ("view line")->isLit() && ! lamp ("view rotary")->isLit(), "a new instance shows Line");
    const auto line = bounds (panel);
    const auto before = values();
    click (*lamp ("view rotary"), 9.0f, 9.0f);
    CHECK (proc.getView() == CyfProcessor::kViewRotary && ! lamp ("view line")->isLit() && lamp ("view rotary")->isLit(), "a click on Rotary shows it");
    CHECK (before == values(), "choosing a view moves no control");
    const auto ring = bounds (panel);
    int moved = 0, wrong = 0;
    for (const auto& a : line)
    {
        if (a.second == ring.at (a.first)) continue;
        ++moved;
        const auto name = a.first.fromFirstOccurrenceOf (" ", false, false);
        const bool may = name.startsWith ("live stage ") || name.startsWith ("live playing ") || name == "live xor" || name == "live strobe" || name == "text"
                         || (name.startsWith ("note") && name != noteChannel) || (name.startsWith ("on") && name.length() == 3);
        if (! may) { ++wrong; std::printf ("   moved with the view: %s\n", name.toRawUTF8()); }
    }
    // 9 stages, 9 playing, 9 knobs, 9 note names, 9 send lamps, XOR, strobe and its word
    CHECK (moved == 48 && wrong == 0, "Rotary moves the register's and the gates' parts only (%d moved, %d wrong)", moved, wrong);

    const auto middle = panel.getStage (8).getBounds().getCentre().toFloat();
    for (int i = 0; i < 8; ++i)
    {
        const auto d = panel.getStage (i).getBounds().getCentre().toFloat() - middle;
        float angle = juce::radiansToDegrees (std::atan2 (d.x, -d.y));
        if (angle < -1.0f) angle += 360.0f;
        CHECK (std::abs (d.getDistanceFromOrigin() - 58.0f) < 1.0f && std::abs (angle - 45.0f * (float) i) < 1.0f, "stage %d is %.1f from the serial lamp at %.1f degrees", i + 1, d.getDistanceFromOrigin(), angle);
    }

    juce::MemoryBlock mb;
    proc.getStateInformation (mb);
    CyfProcessor second;
    second.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (second.getView() == CyfProcessor::kViewRotary, "the view is saved with the project");
    {
        auto again = open (second);
        CHECK (again->getPanel().shownViewNow() == CyfProcessor::kViewRotary && bounds (again->getPanel()) == ring, "the window opens in the saved view");
    }
    CyfProcessor third;
    auto open3 = open (third);
    third.setStateInformation (mb.getData(), (int) mb.getSize());
    open3->getPanel().tick();
    CHECK (open3->getPanel().shownViewNow() == CyfProcessor::kViewRotary && bounds (open3->getPanel()) == ring, "an open window follows a loaded setting");

    click (*lamp ("view line"), 9.0f, 9.0f);
    CHECK (proc.getView() == CyfProcessor::kViewLine && bounds (panel) == line, "a click on Line brings everything back");
}

static void testControlsInView (int view)
{
    CyfProcessor proc;
    proc.setView (view);
    auto ed = open (proc);
    auto& panel = ed->getPanel();
    const char* const name = view == 0 ? "Line" : "Rotary";

    // No two controls overlap, and all are inside the panel.
    std::vector<juce::Component*> controls;
    for (auto* c : panel.getChildren())
        if (c->getComponentID().isNotEmpty() && ! c->getComponentID().startsWith ("word ") && c->getComponentID() != "text") controls.push_back (c);
    int overlaps = 0;
    for (size_t i = 0; i < controls.size(); ++i)
    {
        CHECK (panel.getLocalBounds().contains (controls[i]->getBounds()), "%s is inside the panel", controls[i]->getName().toRawUTF8());
        for (size_t k = i + 1; k < controls.size(); ++k)
        {
            auto a = controls[i]->getBounds(), b = controls[k]->getBounds();
            if (! a.intersects (b)) continue;
            ++overlaps; std::printf ("   overlap: %s / %s\n", controls[i]->getName().toRawUTF8(), controls[k]->getName().toRawUTF8());
        }
    }
    CHECK (overlaps == 0 && controls.size() == 22 + 14 + 8 + 9 + 4 + 1 + 4 + 6 + 9 + 9 + 3 + 2 + 1, "no controls overlap (%d of %d)", overlaps, (int) controls.size());

    // Every control on the panel moves its own parameter and no other.
    const auto params = allParams (proc);
    auto snapshot = [&] { std::vector<float> v; for (auto* p : params) v.push_back (p->getValue()); return v; };
    std::map<juce::String, int> moved;
    for (auto* c : controls)
    {
        const auto id = c->getComponentID().upToFirstOccurrenceOf (":", false, false);
        if (id == "zoom" || id.startsWith ("view ") || id.startsWith ("live ") || id.startsWith ("scope ")) continue;
        if (id == preset) { moved[id] = 1; continue; }                 // checked in testPresets and below
        setReal (proc, source[0], 0.0f); setReal (proc, source[1], 1.0f); setReal (proc, scale, 1.0f); setReal (proc, gate, 1.0f); setReal (proc, strobe, id == strobeKey ? 2.0f : 1.0f); setReal (proc, melodyOn, 1.0f);   // all live
        panel.tick();
        CHECK (c->isEnabled(), "%s is live", id.toRawUTF8());
        const auto before = snapshot();
        std::vector<float> after;
        if (auto* m = dynamic_cast<CyfMenu*> (c)) { m->setSelectedItemIndex (m->getSelectedItemIndex() == 0 ? 1 : 0, juce::sendNotificationSync); after = snapshot(); }
        else if (auto* k = dynamic_cast<CyfKnob*> (c)) { k->setValue (k->getValue() > k->getMinimum() ? k->getMinimum() : k->getMaximum(), juce::sendNotificationSync); after = snapshot(); }
        else if (auto* n = dynamic_cast<CyfNumber*> (c))
        {
            const int was = juce::roundToInt (realOf (proc, id));
            n->mouseDown (mouse (*c, 9, 40, { 9, 40 })); n->mouseDrag (mouse (*c, 9, 40 - 5 * 3, { 9, 40 })); after = snapshot(); n->mouseUp (mouse (*c, 9, 25, { 9, 40 }));
            CHECK (juce::roundToInt (realOf (proc, id)) == was + 3, "%s: a drag of 15 up is 3 more", id.toRawUTF8());
        }
        else if (dynamic_cast<CyfLamp*> (c)) { const bool was = static_cast<CyfLamp*> (c)->isLit(); click (*c, 9.0f, 9.0f); after = snapshot(); CHECK (static_cast<CyfLamp*> (c)->isLit() != was, "%s changes over", c->getComponentID().toRawUTF8()); }
        else { CHECK (false, "unknown control %s", id.toRawUTF8()); continue; }
        int own = 0, others = 0;
        for (size_t i = 0; i < params.size(); ++i) if (! juce::approximatelyEqual (before[i], after[i])) (params[i]->paramID == id ? own : others)++;
        CHECK (own == 1 && others == 0, "%s moves its own parameter only (%d, %d others)", c->getComponentID().toRawUTF8(), own, others);
        moved[id] += own;
        if (auto* n = dynamic_cast<CyfNumber*> (c)) { n->mouseDoubleClick (mouse (*c, 9, 9, { 9, 9 })); CHECK (juce::approximatelyEqual (P (proc, id)->getValue(), P (proc, id)->getDefaultValue()), "%s: a double-click brings back its default", id.toRawUTF8()); }
    }
    CHECK (proc.getReader().pattern() == (0x01 ^ 0xFF), "the start pattern's eight lamps are its eight bits (%02x)", proc.getReader().pattern());
    int missing = 0;
    for (auto* p : params) if (moved[p->paramID] == 0) { ++missing; std::printf ("   not on the panel: %s\n", p->paramID.toRawUTF8()); }
    CHECK (missing == 0, "all 54 controls are on the panel (%d missing)", missing);

    std::printf ("controls: %d in the %s view, none overlapping\n", (int) controls.size(), name);
}

static void testPanel()
{
    using namespace CyfStyle;
    const float w = titleWidth();
    CHECK (w > 60.0f && w <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", w, titleRight - titleLeft);
    for (int z = 0; z < CyfProcessor::kNumZooms; ++z)
    {
        CyfProcessor proc;
        proc.setZoom (z);
        proc.setView (z % 2);                                      // the header is the same in both
        auto ed = open (proc);
        const float s = CyfProcessor::kZooms[z];
        CHECK (ed != nullptr && ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s), "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        // in the drawn pixels: the title inside its area, nothing in the gaps between it and the ornament lines
        int spill = 0, inside = 0, first = 100000, final = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) { ++inside; first = juce::jmin (first, x); final = juce::jmax (final, x); }
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x) spill += img.getPixelAt (x, y).getBrightness() > 0.3f ? 1 : 0;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x) spill += img.getPixelAt (x, y).getBrightness() > 0.3f ? 1 : 0;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn inside its area (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
        std::printf ("title at zoom %.0f%%: from %.1f to %.1f, between the ornaments at %.0f and %.0f\n", s * 100.0f, first / s, final / s, ornamentLeftEnd, ornamentRightStart);
    }

    {   // the texts: first load, playing, everything live, and with the widest values
        CyfProcessor first; first.setZoom (1); testTexts (first, "first load");
        Runner r; r.playTo (4.0 * 999 + 2.1); testTexts (r.proc, "bar 1000");
        for (int wideNote : { 25, 126 })
        {
            Runner ww;
            setReal (ww.proc, preset, 8.0f);                            // first: it moves the others
            setReal (ww.proc, step, (float) cyf::step32); setReal (ww.proc, restart, 5.0f); setReal (ww.proc, scale, 13.0f); setReal (ww.proc, key, 6.0f); setReal (ww.proc, gate, 1.0f);
            setReal (ww.proc, gateLength, 100.0f); setReal (ww.proc, velocity, 127.0f); setReal (ww.proc, noteChannel, 16.0f); setReal (ww.proc, ccChannel, 16.0f); setReal (ww.proc, melodyChannel, 16.0f);
            setReal (ww.proc, source[0], 2.0f); setReal (ww.proc, source[1], 1.0f); setReal (ww.proc, strobe, wideNote == 25 ? 1.0f : 3.0f); setReal (ww.proc, strobeLength, 64.0f); setReal (ww.proc, strobeWidth, 99.0f); setReal (ww.proc, strobeKey, 25.0f);
            setReal (ww.proc, keys, 1.0f); setReal (ww.proc, melodyOn, 1.0f); setReal (ww.proc, melodyPlays, 1.0f); setReal (ww.proc, melodyRange, 3.0f);
            for (int i = 0; i < 2; ++i) { setReal (ww.proc, shape[i], 3.0f); setReal (ww.proc, cycle[i], 64.0f); setReal (ww.proc, offset[i], -4.9f); }
            for (int i = 0; i < 9; ++i) { setReal (ww.proc, noteId (i), (float) wideNote); setReal (ww.proc, onId (i), 0.0f); }
            ww.beats = 12; ww.unit = 4;
            ww.ppq = 12.0 * 9998; ww.playTo (12.0 * 9999 - 0.2);
            testTexts (ww.proc, "widest values");
        }
    }

    testViews();
    for (int view = 0; view < 2; ++view) testControlsInView (view);

    CyfProcessor proc;
    auto ed = open (proc);
    auto& panel = ed->getPanel();

    // Every menu entry fits its menu, for every key.
    int menus = 0, tooWide = 0;
    for (int k = 0; k < 12; ++k)
    {
        setReal (proc, key, (float) k);
        panel.tick();
        for (auto* c : panel.getChildren())
            if (auto* m = dynamic_cast<juce::ComboBox*> (c))
            {
                ++menus;
                for (int i = 0; i < m->getNumItems(); ++i)
                    if (widthOf (CyfMenu::shortName (m->getItemText (i)), CyfDraw::labelFont()) > CyfMenu::textRoom ((float) m->getWidth()))
                    { if (k == 0) std::printf ("   too wide for its menu (%s): %s\n", m->getName().toRawUTF8(), m->getItemText (i).toRawUTF8()); ++tooWide; }
            }
    }
    setReal (proc, key, 0.0f);
    panel.tick();
    CHECK (tooWide == 0 && menus == 12 * 22, "every entry of the 22 menus fits (%d do not, %d menus)", tooWide, menus / 12);

    // Dimming: a control is live exactly when it does something.
    auto live = [&] (const char* id) { panel.tick(); return findById (panel, id)->isEnabled(); };
    for (int v = 0; v < 4; ++v)
    {
        setReal (proc, source[0], (float) v); setReal (proc, strobe, (float) v);
        for (const char* id : { shape[0], cycle[0], level[0], offset[0] }) CHECK (live (id) == (v == 0 || v == 2), "Data 1 on %s: %s", data1Names[v].toRawUTF8(), id);
        CHECK (live (strobeLength) == (v == 1) && live (strobeWidth) == (v == 1) && live (strobeKey) == (v >= 2), "Strobe on %s", strobeNames[v].toRawUTF8());
        if (v < 3) { setReal (proc, source[1], (float) v); for (const char* id : { shape[1], cycle[1], level[1], offset[1] }) CHECK (live (id) == (v == 1), "Data 2 on %s: %s", data2Names[v].toRawUTF8(), id); }
        if (v < 2) { setReal (proc, scale, (float) v); setReal (proc, gate, (float) v); CHECK (live (key) == (v == 1) && live (gateLength) == (v == 1), "Key with a scale, Length in Every step"); }
    }
    for (int on = 0; on < 2; ++on) for (int sc = 0; sc < 2; ++sc)
    {
        setReal (proc, melodyOn, (float) on); setReal (proc, scale, (float) sc);
        CHECK (live (melodyOn), "the melody's switch is always live");
        for (const char* id : { melodyFrom, melodyPlays, melodyChannel }) CHECK (live (id) == (on == 1), "melody %d, scale %d: %s", on, sc, id);
        for (const char* id : { melodyLowest, melodyRange }) CHECK (live (id) == (on == 1 && sc == 1), "melody %d, scale %d: %s", on, sc, id);
    }
    {   // the Preset menu: another entry loads it, the same entry again brings it back
        auto* m = dynamic_cast<CyfPresetMenu*> (findById (panel, preset));
        CHECK (m != nullptr && m->isEnabled(), "the Preset menu is live");
        m->chosen (3);
        CHECK (proc.getReader().read().melodyOn && proc.getReader().read().velocity == 104 && m->getSelectedItemIndex() == 3, "choosing Bass Cipher loads it");
        setReal (proc, velocity, 3.0f); m->chosen (3);
        CHECK (proc.getReader().read().velocity == 104, "choosing it again brings back what was changed");
        m->chosen (0);
        cyf::Settings d; const auto now = proc.getReader().read();
        CHECK (sameSettings (now, cyf::presets::apply (0, now)) && now.velocity == d.velocity && ! now.melodyOn, "Init brings back the defaults");
    }
    {   // no trace of the milestones on the panel
        std::vector<CyfDraw::Drawn> texts;
        panel.getBackdrop().setBufferedToImage (false);
        CyfDraw::recorder = &texts; ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); CyfDraw::recorder = nullptr;
        panel.getBackdrop().setBufferedToImage (true);
        int left = 0; for (auto& t : texts) left += t.text.containsIgnoreCase ("milestone") || t.text == "M2" ? 1 : 0;
        CHECK (left == 0 && texts.size() > 100, "no milestone labels are left (%d)", left);
    }
    {   // and it shows: a dimmed knob's cap is much darker
        auto cap = [&] (float on) { setReal (proc, source[1], on); panel.tick(); auto* k = findById (panel, level[1]); const auto c = k->createComponentSnapshot (k->getLocalBounds(), true, 1.0f).getPixelAt (21, 12); return c.getBrightness() * c.getFloatAlpha(); };
        const float dark = cap (0.0f), bright = cap (1.0f);
        CHECK (dark < 0.6f * bright && dark > 0.1f, "a dimmed knob is drawn darker (%.2f against %.2f)", dark, bright);
    }
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.getItemText (1) == "100%", "Zoom menu");
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());
}

// ------------------------------------------------------------------------------------------------ 7. the panel shows what happens

static void testLive()
{
    for (int view = 0; view < 2; ++view) for (int kind = 0; kind < 3; ++kind)
    {
        Runner r;
        r.proc.setView (view);
        if (kind == 1) { setReal (r.proc, strobe, 1.0f); setReal (r.proc, source[1], 1.0f); }
        if (kind == 2) { setReal (r.proc, strobe, 3.0f); setReal (r.proc, source[0], 1.0f); setReal (r.proc, scale, 13.0f); }
        auto ed = open (r.proc);
        auto& panel = ed->getPanel();
        panel.tick();
        CHECK (panel.placeText() == "runs while Logic plays", "stopped: %s", panel.placeText().toRawUTF8());
        int wrong = 0, held = 0, high = 0, flashes = 0, keyed = 0;
        r.playing = true;
        for (int i = 0; r.ppq < 40.0; ++i)
        {
            juce::MidiBuffer in;
            if (kind > 0 && i % 90 == 30) { in.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 80), 0); in.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 80), 9); }
            if (kind > 0 && i % 90 == 75) { in.addEvent (juce::MidiMessage::noteOff (1, 36), 0); in.addEvent (juce::MidiMessage::noteOff (1, 64), 9); }
            r.block (in);
            panel.tick();
            const auto& d = r.proc.getDisplay();
            int heard = 0;
            for (int k = 0; k < 9; ++k)
            {
                const bool stage = k < 8 ? ((d.stages.load() >> k) & 1) != 0 : (d.stages.load() >> 7) != 0;
                wrong += panel.getStage (k).isLit() != stage;
                wrong += panel.getPlaying (k).isLit() != (((d.gates.load() >> k) & 1) != 0);
                heard += panel.getPlaying (k).isLit() ? 1 : 0;
            }
            if (kind == 0) wrong += heard != r.notesOn();                  // nine different notes: as many lamps as notes
            wrong += panel.getStrobe().isLit() != d.strobe.load();
            wrong += d.strobe.load() && (d.gates.load() & 255) != d.stages.load();
            const bool differ = ((d.gates.load() ^ (d.gates.load() >> 7)) & 1) != 0;
            wrong += panel.getXor().isLit() != differ;
            if (kind != 1) wrong += std::abs (panel.getDataScope (1).shownVolts() - (differ ? 4.74f : 0.0f)) > 0.01f;
            keyed += kind == 2 && panel.getDataScope (0).shownVolts() > 4.9f;
            held += ! d.strobe.load(); high += differ; flashes += panel.getClock().isLit();
        }
        CHECK (wrong == 0, "playing: stages, notes, strobe and feedback show exactly what happens (%d wrong)", wrong);
        CHECK (high > 0 && flashes > 0 && (held > 0) == (kind > 0) && (keyed > 0) == (kind == 2), "they all move (%d, %d, %d, %d)", high, flashes, held, keyed);
        CHECK (panel.placeText().startsWith ("Bar "), "the place: %s", panel.placeText().toRawUTF8());
        for (int k = 0; k < 9; ++k) { const auto s = r.proc.getReader().read(); CHECK (panel.noteText (k) == noteName (cyf::quantize (s.note[k], s.scale, s.key)), "gate %d shows the note it plays", k + 1); }
        const auto trips = panel.getDataScope (0).tripLines();
        if (kind == 0) CHECK (trips.size() == 2 && std::abs (trips[0] - 2.19f) < 0.01f && std::abs (trips[1] + 2.12f) < 0.01f, "the lines are where the data changes");
        if (kind == 1) CHECK (trips.empty(), "no lines against another LFO");
        juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 36), 0); off.addEvent (juce::MidiMessage::noteOff (1, 64), 0);
        r.playing = false; r.block (off); panel.tick();
        CHECK (panel.placeText() == "runs while Logic plays" && r.notesOn() == 0 && ! panel.getStage (0).isLit() && ! panel.getXor().isLit(), "stopped again");
        for (int i = 0; i < 5; ++i) panel.tick();
        CHECK (panel.tick() == 0, "nothing is redrawn while nothing changes");
    }
}

// The melody's note on the panel against the MIDI that really goes out on its channel, in both views.
static void testLiveMelody()
{
    for (int view = 0; view < 2; ++view) for (int plays = 0; plays < 2; ++plays) for (int sc : { 0, 13 })
    {
        Runner r;
        r.proc.setView (view);
        setReal (r.proc, melodyOn, 1.0f); setReal (r.proc, melodyPlays, (float) plays); setReal (r.proc, scale, (float) sc); setReal (r.proc, melodyChannel, 5.0f);
        auto ed = open (r.proc);
        auto& panel = ed->getPanel();
        panel.tick();
        CHECK (panel.melodyNoteText() == "-" && ! panel.getMelodyLamp().isLit(), "stopped: no melody note");
        int held = -1, wrong = 0, shownBlocks = 0;
        std::set<int> seen;
        auto step = [&] (bool bypass)
        {
            for (const auto& o : r.block ({}, 512, bypass))
            {
                if (o.m.getChannel() != 5) continue;
                if (o.m.isNoteOn()) held = o.m.getNoteNumber();
                else if (o.m.isNoteOff() && o.m.getNoteNumber() == held) held = -1;
            }
            panel.tick();
            wrong += panel.melodyNoteText() != (held < 0 ? juce::String ("-") : noteName (held));
            wrong += panel.getMelodyLamp().isLit() != (held >= 0);
            if (held >= 0) { ++shownBlocks; seen.insert (held); }
        };
        r.playing = true;
        while (r.ppq < 40.0) step (false);
        CHECK (wrong == 0 && shownBlocks > 1000 && seen.size() > 2, "the panel shows the melody's note (view %d, plays %d, scale %d: %d wrong, %d blocks, %d notes)", view, plays, sc, wrong, shownBlocks, (int) seen.size());
        r.playing = false; step (false);
        CHECK (wrong == 0 && held == -1, "Stop: a dash again");
        r.playing = true; step (false); step (false);
        CHECK (wrong == 0 && held >= 0, "playing again");
        step (true);
        CHECK (wrong == 0 && held == -1, "bypassed: a dash");
        step (false); step (false);
        setReal (r.proc, melodyOn, 0.0f); step (false);
        CHECK (wrong == 0 && held == -1 && ! panel.getMelodyLamp().isEnabled(), "melody off: a dash, dimmed");
    }
}

// ------------------------------------------------------------------------------------------------ 8. drawing cost

static void testDrawingCost()
{
    Runner r;
    r.playTo (6.2);
    for (int view = 0; view < 2; ++view) for (int z : { 1, 4 })
    {
        r.proc.setView (view);
        r.proc.setZoom (z);
        auto ed = open (r.proc);
        const float s = CyfProcessor::kZooms[z];
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : ed->getPanel().liveAreas())
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = ed->getPanel().getBackdrop();
        CHECK (backdrop.getCachedComponentImage() != nullptr, "the fixed artwork is stored as a picture");
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%% (view %d): live update with everything changed %.2f ms, whole panel %.2f ms\n", s * 100.0f, view, tick, whole);
        CHECK (tick < 0.5 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 8.0, "zoom %.0f%%: the live update takes %.2f ms", s * 100.0f, tick);
    }
}

// ------------------------------------------------------------------------------------------------ pictures

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (CyfProcessor& proc, const juce::String& name)
    {
        auto ed = open (proc);
        ed->getPanel().tick();
        const auto image = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    { Runner r; shoot (r.proc, "panel-first-load-100.png"); }
    {
        Runner r;
        r.playTo (6.2);
        for (int z = 0; z < CyfProcessor::kNumZooms; ++z)
        {
            r.proc.setZoom (z);
            shoot (r.proc, "panel-playing-" + juce::String (juce::roundToInt (CyfProcessor::kZooms[z] * 100.0f)) + ".png");
        }
    }
    {
        Runner r;
        for (auto p : { std::pair<const char*, float> { step, 9.0f }, { restart, 2.0f }, { startPattern, 0x2D }, { source[1], 1.0f }, { shape[0], 0.0f }, { level[0], 80.0f }, { offset[0], 1.2f }, { shape[1], 5.0f },
                        { strobe, 1.0f }, { strobeLength, 6.0f }, { scale, 13.0f }, { key, 6.0f }, { gate, 1.0f }, { cvOnIds[2], 0.0f } })
            setReal (r.proc, p.first, p.second);
        for (int i : { 0, 5 }) setReal (r.proc, onId (i), 0.0f);
        r.proc.setZoom (4);
        r.playTo (5.1);
        shoot (r.proc, "panel-other-settings-200.png");
    }
    {
        Runner r;
        setReal (r.proc, source[0], 1.0f); setReal (r.proc, strobe, 3.0f); setReal (r.proc, source[1], 2.0f);
        r.playTo (3.1); r.block (one (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 90))); r.playTo (4.6);
        shoot (r.proc, "panel-keys-100.png");
    }
    { Runner r; setReal (r.proc, preset, 9.0f); setReal (r.proc, scale, 13.0f); setReal (r.proc, key, 6.0f); r.playTo (6.2); r.proc.setZoom (4); shoot (r.proc, "panel-melody-200.png"); }
    {
        Runner r;
        r.proc.setView (CyfProcessor::kViewRotary);
        shoot (r.proc, "rotary-first-load-100.png");
        r.playTo (6.2);
        for (int z = 0; z < CyfProcessor::kNumZooms; ++z)
        {
            r.proc.setZoom (z);
            shoot (r.proc, "rotary-playing-" + juce::String (juce::roundToInt (CyfProcessor::kZooms[z] * 100.0f)) + ".png");
        }
    }
    {
        Runner r;
        r.proc.setView (CyfProcessor::kViewRotary);
        setReal (r.proc, preset, 9.0f); setReal (r.proc, scale, 13.0f); setReal (r.proc, key, 6.0f);
        setReal (r.proc, strobe, 1.0f); setReal (r.proc, strobeLength, 6.0f);
        for (int i : { 0, 5, 8 }) setReal (r.proc, onId (i), 0.0f);
        r.proc.setZoom (4);
        r.playTo (5.1);
        shoot (r.proc, "rotary-other-settings-200.png");
    }
    for (int i = 0; i < cyf::presets::kNum; ++i)
    {
        Runner r;
        setReal (r.proc, preset, (float) i);
        r.playTo (6.2);
        shoot (r.proc, "preset-" + presetNames[i].replaceCharacter (' ', '-').toLowerCase() + "-100.png");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    bool writeGolden = false;
    const juce::File goldenDir (CYF_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") writeGolden = true;
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[i + 1])); return 0; }
    }
    testControlList (goldenDir, writeGolden);
    if (writeGolden) return 0;
    testOldProjects (goldenDir);
    testFlags();
    testMidiPath();
    testPresets();
    testAutomation();
    testPanel();
    testLive();
    testLiveMelody();
    testDrawingCost();
    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
