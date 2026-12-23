// Every control of 8-Bit Cyfucked, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change.
// Saved projects and automation refer to them. Melody and Preset were reserved in 0.1.0 and work from 0.2.0.
// If something must be added one day, add it at the END with ParameterID version 2.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <cyf/Engine.h>

namespace CyfParams
{
    inline constexpr const char* step         = "step";
    inline constexpr const char* restart      = "restart";
    inline constexpr const char* startPattern = "startPattern";       // bit 0 = stage 1 .. bit 7 = stage 8
    // Data 1, Data 2
    inline constexpr const char* source[2]    = { "data1Source", "data2Source" };
    inline constexpr const char* shape[2]     = { "data1Shape", "data2Shape" };
    inline constexpr const char* cycle[2]     = { "data1Length", "data2Length" };
    inline constexpr const char* level[2]     = { "data1Level", "data2Level" };
    inline constexpr const char* offset[2]    = { "data1Offset", "data2Offset" };
    inline constexpr const char* strobe       = "strobeSource";
    inline constexpr const char* strobeLength = "strobeLength";
    inline constexpr const char* strobeWidth  = "strobeWidth";
    inline constexpr const char* strobeKey    = "strobeKey";
    inline constexpr const char* keys         = "keys";
    juce::String noteId (int gate);                                   // note1 .. note9 (9 = serial)
    juce::String onId (int gate);                                     // on1 .. on9
    inline constexpr const char* scale        = "scale";
    inline constexpr const char* key          = "key";
    inline constexpr const char* velocity     = "velocity";
    inline constexpr const char* gate         = "gate";
    inline constexpr const char* gateLength   = "gateLength";
    inline constexpr const char* noteChannel  = "noteChannel";
    inline constexpr const char* cvOnIds[4]   = { "cv1On", "cv2On", "cv3On", "cv4On" };
    inline constexpr const char* ccChannel    = "ccChannel";
    // from 0.2.0
    inline constexpr const char* melodyOn      = "melodyOn";
    inline constexpr const char* melodyFrom    = "melodyFrom";
    inline constexpr const char* melodyPlays   = "melodyPlays";
    inline constexpr const char* melodyLowest  = "melodyLowest";      // the Key in this octave
    inline constexpr const char* melodyRange   = "melodyRange";
    inline constexpr const char* melodyChannel = "melodyChannel";
    inline constexpr const char* preset        = "preset";

    inline constexpr int kNumControls = 54;

    extern const juce::StringArray stepNames, restartNames, data1Names, data2Names, shapeNames, strobeNames, keysNames, keyNames, gateNames,
                                   melodyFromNames, melodyPlaysNames, melodyRangeNames, presetNames;
    juce::StringArray scaleNames();                                   // Off, then the 28 scales

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Reads every control the engine uses, without looking anything up by name while audio runs.
    class Reader
    {
    public:
        explicit Reader (juce::AudioProcessorValueTreeState&);
        cyf::Settings read() const;
        int pattern() const { return get (iPattern); }
    private:
        enum { iStep, iRestart, iPattern, iData, iStrobe = iData + 10, iStrobeLength, iStrobeWidth, iStrobeKey, iKeys, iNote1, iOn1 = iNote1 + 9,
               iScale = iOn1 + 9, iKey, iVelocity, iGate, iGateLength, iNoteChannel, iCv1, iCcChannel = iCv1 + 4,
               iMelodyOn, iMelodyFrom, iMelodyPlays, iMelodyLowest, iMelodyRange, iMelodyChannel, kNum };
        int get (int i) const { return juce::roundToInt (v[i]->load()); }
        std::atomic<float>* v[kNum] {};
    };

    // Moves the controls to these settings (a preset). A control that already has its value is not touched.
    void write (juce::AudioProcessorValueTreeState&, const cyf::Settings&);

    juce::String noteName (int pitch);      // "C2" = 48, as Logic writes it
}
