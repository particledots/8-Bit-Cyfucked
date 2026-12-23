// The factory presets: Init and twelve of our own. Their names and order were fixed in 0.1.0 (the Preset control's menu).
//
// A preset sets the clock, the data and strobe sources, the nine notes, the feel and the melody. It never touches Scale or
// Key, nor what belongs to the track: the three MIDI channels, the four CV switches, Keys you play, the zoom.
// The notes are written for Scale Off (all from C minor and its neighbours); with a scale chosen each goes to its nearest one.
// Built like CELLOMATA 1015's.

#pragma once

#include "cyf/Engine.h"

namespace cyf
{
namespace presets
{
    inline constexpr int kNum = 13;
    inline constexpr const char* kNames[kNum] = { "Init", "Slow Drift", "Pluck Code", "Bass Cipher", "Strobe Gates", "Nine Drums", "Long Loop",
                                                  "Two Waves", "Frozen Chords", "Glass Steps", "Half Open", "Random Walk", "Solo Line" };

    // Stages or gates from a word like "#..# .#.. #", stage 1 first: '#' = on.
    constexpr unsigned bits (const char* word)
    {
        unsigned m = 0;
        int i = 0;
        for (const char* c = word; *c != 0; ++c)
            if (*c == '#' || *c == '.') { if (*c == '#') m |= 1u << i; ++i; }
        return m;
    }

    inline Settings make (int preset)
    {
        Settings s;                                              // Init: every default
        auto start = [&s] (const char* word) { s.startPattern = (std::uint8_t) bits (word); };
        auto notes = [&s] (std::initializer_list<int> l) { int i = 0; for (int n : l) s.note[i++] = n; };
        switch (preset)
        {
            case 1:  // Slow Drift: half notes that overlap for bars
                s.step = step2; s.restart = restart16; start ("#..#....");
                s.lfo1 = { shapeSawUp, 9, 70, -1.0 };
                s.gatesOn = bits ("#.#.#.#.#"); s.velocity = 64;
                notes ({ 48, 50, 55, 57, 60, 62, 63, 67, 70 });
                break;
            case 2:  // Pluck Code: short sixteenths, a few at a time
                s.step = step16; s.restart = restart4; start ("#.......");
                s.lfo1 = { shapeSawUp, 9, 80, -1.0 };
                s.gateMode = gateEveryStep; s.lengthPercent = 25; s.gatesOn = bits ("#..#..#.."); s.velocity = 88;
                notes ({ 60, 62, 63, 67, 70, 72, 74, 75, 79 });
                break;
            case 3:  // Bass Cipher: one low line, picked by CV 1 from nine low notes
                s.step = step8; s.restart = restart2; start ("#.......");
                s.lfo1 = { shapeSawDown, 9, 70, -1.0 };
                s.gatesOn = 0; s.velocity = 104;
                notes ({ 36, 36, 39, 41, 43, 46, 48, 51, 53 });
                s.melodyOn = true; s.melodyFrom = 0; s.melodyPlays = melodyOnChange; s.melodyLowest = 1; s.melodyRange = 1;
                break;
            case 4:  // Strobe Gates: the pattern runs and holds, runs and holds
                s.step = step16; s.restart = restart4; start ("#.......");
                s.lfo1 = { shapeSquare, 6, 100, 0.0 };
                s.strobe = strobeLfo; s.strobeSteps = 8; s.strobeWidth = 50;
                s.gateMode = gateEveryStep; s.lengthPercent = 40; s.gatesOn = bits ("##.#.##.."); s.velocity = 92;
                break;
            case 5:  // Nine Drums: General MIDI drum notes; the snare is the kick four steps later, and so on down the register
                s.step = step16; s.restart = restart2; start ("#.......");
                s.data1 = data1Lfo; s.lfo1 = { shapeSawDown, 8, 100, 0.0 };
                s.data2 = data2Lfo; s.lfo2 = { shapeRandom, 5, 60, 0.0 };
                s.gateMode = gateEveryStep; s.lengthPercent = 25; s.velocity = 100;
                notes ({ 36, 44, 42, 37, 38, 45, 46, 48, 51 });
                break;
            case 6:  // Long Loop: the feedback alone, 63 steps before it repeats, never restarted
                s.step = step8; s.restart = restartOff; start ("#.......");
                s.data1 = data1Keys;
                s.gatesOn = bits ("#.#..#.#."); s.velocity = 86;
                break;
            case 7:  // Two Waves: two LFOs of 10 and 8 steps, no feedback
                s.step = step8T; s.restart = restart8; start ("#.......");
                s.data1 = data1Lfo; s.lfo1 = { shapeSawUp, 10, 80, 1.0 };
                s.data2 = data2Lfo; s.lfo2 = { shapeTriangle, 8, 100, 0.0 };
                s.gatesOn = bits ("#..#.#..."); s.velocity = 84;
                notes ({ 48, 51, 53, 60, 62, 67, 68, 70, 72 });
                break;
            case 8:  // Frozen Chords: one chord a bar, while the register runs on underneath
                s.step = step8; s.restart = restart8; start ("#.#.#...");
                s.lfo1 = { shapeTriangle, 5, 100, 0.0 };
                s.strobe = strobeLfo; s.strobeSteps = 8; s.strobeWidth = 5; s.gatesOn = bits ("########."); s.velocity = 70;
                notes ({ 48, 55, 58, 60, 63, 65, 67, 70, 74 });
                break;
            case 9:  // Glass Steps: high notes, one step each, with a line picked by CV 2 among them
                s.step = step8; s.restart = restart8; start ("#.......");
                s.lfo1 = { shapeSawUp, 9, 70, 0.0 };
                s.gateMode = gateEveryStep; s.lengthPercent = 60; s.gatesOn = bits ("#...#...."); s.velocity = 72;
                notes ({ 72, 74, 75, 79, 82, 84, 86, 87, 91 });
                s.melodyOn = true; s.melodyFrom = 1; s.melodyPlays = melodyOnChange; s.melodyLowest = 5; s.melodyRange = 1;
                break;
            case 10: // Half Open: two bars of movement, two bars held
                s.step = step8; s.restart = restart8; start ("##......");
                s.lfo1 = { shapeSine, 11, 100, 0.0 };
                s.strobe = strobeLfo; s.strobeSteps = 32; s.strobeWidth = 50; s.gatesOn = bits ("#..#..#.#"); s.velocity = 80;
                notes ({ 48, 51, 55, 58, 60, 62, 65, 67, 70 });
                break;
            case 11: // Random Walk: a fixed row of 64 random voltages against the feedback
                s.step = step16; s.restart = restart4; start ("#.......");
                s.lfo1 = { shapeRandom, 64, 100, 0.0 };
                s.gatesOn = bits ("#..#..#.."); s.velocity = 90;
                break;
            case 12: // Solo Line: only the melody
                s.step = step8; s.restart = restart8; start ("#..#.#..");
                s.lfo1 = { shapeSawDown, 11, 60, 0.0 };
                s.gatesOn = 0; s.velocity = 94;
                notes ({ 48, 51, 55, 58, 60, 63, 65, 67, 70 });
                s.melodyOn = true; s.melodyFrom = 2; s.melodyPlays = melodyOnChange; s.melodyLowest = 2; s.melodyRange = 2;
                break;
            default: break;
        }
        return s;
    }

    // These settings with the preset in them; what a preset leaves alone stays as it is.
    inline Settings apply (int preset, const Settings& now)
    {
        Settings s = make (preset);
        s.scale = now.scale;
        s.key = now.key;
        s.noteChannel = now.noteChannel;
        s.melodyChannel = now.melodyChannel;
        s.ccChannel = now.ccChannel;
        s.keys = now.keys;
        for (int i = 0; i < kCvs; ++i) s.cvOn[i] = now.cvOn[i];
        return s;
    }
}
}
