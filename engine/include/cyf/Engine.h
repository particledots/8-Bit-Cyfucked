// The 8-Bit Cyfucked engine: the host's song position and incoming MIDI in; notes and CC out. Plain C++17, no JUCE, no
// memory allocation while it runs. The circuit is in Circuit.h; the handling of the song position, the notes and the CC is
// adapted from CELLOMATA 1015 0.2.0.
//
// Rules (also in the README):
//   - Time is counted in ticks, 4800 to a quarter note, from bar 1. Every step length is a whole number of ticks.
//   - The song is cut into stretches by Restart. A stretch begins with the start pattern in the register (its step 0) and
//     both LFOs at their beginning; every later step is one clock. So the register at any place is worked out from the start
//     of its stretch: any start, jump or cycle lands on the same notes.
//   - A key at the same place as a step counts first. The host may round a key a sample to either side of the step, so every
//     clock comes kSettle ticks (half a millisecond at 120 bpm) after its line, and a key that close to a line belongs to it.
//   - A data key struck and let go between two clocks still counts for the next one. A restart is not a clock: a key exactly on
//     it counts for the first clock after it, and a short key before it is forgotten.
//   - Everything that happens at one instant is worked out before any note is sent, so there are no notes of no length.
//   - Every note-on is remembered with its channel and pitch and ended from that record, so changing a control can never
//     leave a note on.
//   - The melody is one more voice: on every step the chosen CV picks its note. It changes only on a step, lasts until its next
//     note, and begins anew at a restart, so every stretch repeats exactly.

#pragma once

#include "cyf/CcStream.h"
#include "cyf/Circuit.h"

#include <array>
#include <cstdint>

namespace cyf
{
    using Tick = std::int64_t;
    inline constexpr int kTicksPerQuarter = 4800;

    // ---- the menus -------------------------------------------------------------------------------------------------
    enum Step { step4Bars, step2Bars, stepBar, step2, step2T, step4, step4T, step8, step8T, step16, step16T, step32, kNumSteps };
    enum Restart { restartOff, restart1, restart2, restart4, restart8, restart16, restart32, kNumRestarts };
    enum Data1Source { data1Lfo, data1Keys, data1LfoAndKeys, data1Empty, kNumData1Sources };
    enum Data2Source { data2Feedback, data2Lfo, data2Cut, kNumData2Sources };
    enum StrobeSource { strobeOpen, strobeLfo, strobeKeyOpens, strobeKeyFreezes, kNumStrobeSources };
    enum KeysMode { keysUse, keysUseAndPass, keysPass };
    enum GateMode { gateHeld, gateEveryStep };
    enum MelodyPlays { melodyEveryStep, melodyOnChange };

    Tick stepTicks (int step, Tick barTicks);
    Tick restartTicks (int restart, Tick barTicks);      // 0 = Off

    // ---- fixed MIDI numbers ------------------------------------------------------------------------------------------
    inline constexpr int kDefaultCcChannel = 8;
    inline constexpr int kCoarseCc[kCvs] = { 20, 21, 22, 23 };
    inline constexpr int kFineCc[kCvs]   = { 52, 53, 54, 55 };

    // The nearest note of the scale (scaleMenu 0 = Off, then the 28 scales); halfway: the lower one.
    int quantize (int note, int scaleMenu, int key);

    struct Settings
    {
        int step = step8, restart = restart4;
        std::uint8_t startPattern = 0x01;                // bit 0 = stage 1
        int data1 = data1LfoAndKeys, data2 = data2Feedback;
        Lfo lfo1 { shapeTriangle, 5, 100, 0.0 }, lfo2 { shapeSquare, 7, 100, 0.0 };
        int strobe = strobeOpen, strobeSteps = 8, strobeWidth = 50, strobeKey = 36;              // width in %; key C1
        int keys = keysUse;
        int note[kGates] = { 48, 51, 53, 55, 58, 60, 63, 65, 67 };                              // C2 D#2 F2 G2 A#2 C3 D#3 F3 G3
        unsigned gatesOn = 0x1FF;
        int scale = 0, key = 0;                          // scale 0 = Off
        int velocity = 96, gateMode = gateHeld, lengthPercent = 50, noteChannel = 1;
        bool cvOn[kCvs] = { true, true, true, true };
        int ccChannel = kDefaultCcChannel;
        bool melodyOn = false;
        int melodyFrom = 0, melodyPlays = melodyOnChange, melodyLowest = 3, melodyRange = 2, melodyChannel = 2;   // CV 1..4 = 0..3; octaves

        bool strobeUsesKey() const { return strobe == strobeKeyOpens || strobe == strobeKeyFreezes; }
        bool data1HasLfo() const { return data1 == data1Lfo || data1 == data1LfoAndKeys; }
        bool data1HasKeys() const { return data1 == data1Keys || data1 == data1LfoAndKeys; }
    };

    // The melody's note for these outputs. With a Scale: 0 V is the Key in the lowest octave, the CV's most (9.7 V) is Range
    // octaves above it, and the notes of the scale lie evenly between. Scale Off: the nine gate notes, lowest to highest.
    int melodyPitch (unsigned outputs, const Settings&);

    // What the host says at the start of an audio block.
    struct Block
    {
        bool playing = false, havePosition = false, looping = false;
        double ppq = 0.0;                                // quarter notes; bar 1 beat 1 = 0
        double bpm = 120.0, sampleRate = 48000.0;
        double loopStart = 0.0, loopEnd = 0.0;
        int beats = 4, beatUnit = 4;                     // the time signature
        int numSamples = 0;
    };

    // One incoming MIDI message, in time order. Everything that is not a note is "other".
    struct InputEvent
    {
        enum Type : std::uint8_t { noteOn, noteOff, allNotesOff, other };
        int offset = 0;
        Type type = other;
        std::uint8_t channel = 0;                        // 0..15
        std::uint8_t note = 0;
    };

    // Everything that goes out. Notes and passed messages come in time order, the CC after them (each has its own offset).
    struct Sink : MidiSink
    {
        virtual void pass (int eventIndex) = 0;          // the incoming message goes on unchanged
    };

    inline constexpr double kJumpTolerance  = 0.02;      // quarter notes: a bigger surprise in the position is a jump
    inline constexpr double kStartTicks     = 9.6;       // a step this far behind the start position still plays
    inline constexpr double kSettle         = 5.0;       // ticks; see the rules above
    inline constexpr Tick   kChaseRoom      = 48;        // starting this close before a step: wait for it

    class Engine
    {
    public:
        Engine();
        void prepare (double sampleRate);                // the next block ends every note and starts afresh

        void process (const Settings&, const Block&, const InputEvent* events, int numEvents, Sink&);
        // Bypassed: ends every note; messages pass untouched. Afterwards it starts afresh from the song position.
        void bypass (const InputEvent* events, int numEvents, Sink&);
        void requestReset() { resetPending = true; }

        // For the panel and the tests.
        bool running() const { return isRunning; }
        const Register& chip() const { return reg; }
        unsigned sounding() const;                       // gates whose note is on
        int melodyNote() const { return voices[kMelodyVoice].on ? voices[kMelodyVoice].pitch : -1; }
        bool dataKeyDown (const Settings&) const;
        Tick lastStepTick() const { return stepShown; }
        int stepInStretch() const { return (int) curN; }
        unsigned stepsPlayed() const { return stepCount; }
        const CcStream& ccStream() const { return stream; }

        // The register at a place, worked out from the start of its stretch, with no keys (also used by the tests).
        Register registerAt (const Settings&, Tick barTicks, Tick at) const;

    private:
        struct Stretch { Tick start, length; };          // length 0 = no end
        struct Clock { Tick step = 1, restart = 0, bar = 19200; };
        struct Plan                                      // everything the register depends on; a change works it out again
        {
            Clock c; std::uint8_t start = 0;
            int data1 = 0, data2 = 0; Lfo lfo1, lfo2;
            int strobe = 0, strobeSteps = 8, strobeWidth = 50;
            bool operator== (const Plan& o) const
            {
                return c.step == o.c.step && c.restart == o.c.restart && c.bar == o.c.bar && start == o.start && data1 == o.data1
                    && data2 == o.data2 && lfo1 == o.lfo1 && lfo2 == o.lfo2 && strobe == o.strobe && strobeSteps == o.strobeSteps
                    && strobeWidth == o.strobeWidth;
            }
        };
        struct Tables { DataInput one[kMaxLfoSteps], two[kMaxLfoSteps]; };                      // each step's voltages
        struct Keys                                                                            // one bit per MIDI note
        {
            std::uint64_t bits[2] = {};
            bool has (int n) const { return ((bits[n >> 6] >> (n & 63)) & 1u) != 0; }
            void set (int n, bool on) { const auto b = (std::uint64_t) 1 << (n & 63); if (on) bits[n >> 6] |= b; else bits[n >> 6] &= ~b; }
            void clear() { bits[0] = bits[1] = 0; }
        };
        struct Voice { bool on = false; int channel = 1, pitch = 0; double off = -1.0; };      // off < 0: until the gate falls
        struct Segment { double from, to, qps; int offset, last; };
        struct KeyEvent { double at; std::uint8_t note; bool down; };                          // at: quarter notes, settled

        static Plan planFor (const Settings&, Tick bar);
        static void fill (const Plan&, Tables&);
        static Stretch stretchAt (const Clock&, Tick t);
        static Tick nextStep (const Clock&, Tick from);                                        // the first step at or after
        static bool strobeAt (const Plan&, Tick n, bool keyDown);
        static bool dataAt (const Plan&, const Tables&, Tick n, bool keyDown, bool feedback);
        static Register workOut (const Plan&, const Tables&, Tick n);
        static double heard (Tick at) { return ((double) at + kSettle) / (double) kTicksPerQuarter; }

        static int offsetOf (double q, const Segment&);
        static constexpr int kMelodyVoice = kGates;
        void startNote (int gate, int offset, double off, const Settings&, Sink&);
        void startVoice (int voice, int pitch, int wantChannel, int offset, double off, const Settings&, Sink&);
        void startMelody (int offset, const Settings&, Sink&);
        void endNote (int voice, int offset, Sink&);
        void endAll (int offset, Sink&);
        void sendGates (const Settings&, int offset, double q, bool clocked, bool again, Sink&);
        void playStep (const Settings&, Tick at, int offset, Sink&);
        void jumpTo (const Settings&, double q, const Segment&, Sink&);
        void render (const Settings&, const Segment&, const InputEvent*, int numEvents, int upTo, Sink&);
        void takeEvent (const InputEvent&, int index, double q, bool useKeys, int keysMode, Sink&);
        void considerValues (int offset);
        void queueKey (double q, int note, bool down);
        void applyKey (const KeyEvent&);
        void forgetKeys (bool heldToo);

        CcStream stream;

        // the register
        Register reg;
        Plan plan;
        Tables tables;
        bool stateValid = false;
        Tick curStretch = 0, curN = 0, lastTick = 0, stepShown = 0;
        unsigned stepCount = 0, gatesNow = 0;            // gatesNow: as last sent

        // notes
        std::array<Voice, kGates + 1> voices {};         // the gates', then the melody's
        std::uint8_t voiceCount[17][128] {};             // our notes on, per channel (1..16) and pitch
        bool passedOn[16][128] {};                       // keys passed on and still down

        // keys
        static constexpr int kMaxKeyEvents = 512;
        std::array<KeyEvent, kMaxKeyEvents> keyQueue {};
        int keyCount = 0;
        Keys down, struck;                               // held now; struck since the last clock
        bool keysOnRestart = false;                      // struck holds keys struck exactly on the restart that is due

        // the position
        bool isRunning = false, resetPending = true;
        double expected = 0.0, overshoot = -1.0, previousQps = 0.0;
        int previousSamples = 0, eventIndex = 0;
        long long absSample = 0;
        double rate = 48000.0;
        int ccChannel = kDefaultCcChannel;
    };
}
