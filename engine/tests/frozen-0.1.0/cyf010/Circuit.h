// FROZEN: the engine exactly as shipped in 0.1.0 (commit f589179); only the namespace differs. Never edit. See ../unchanged_test.cpp.
// The circuit, as drawn in the module's published build guide (page 3). Plain C++17, no dependencies.
//
//   Supply       12 V (the drawing only says V+; Eurorack's is 12 V).
//   Detectors    data, clock and strobe each have one: 10k from the jack, 100k to ground, compared with V+ x 10k / 110k.
//   Data         both data jacks meet at ONE detector, each through its 10k: their voltages are mixed, not combined by logic.
//                Data 2's jack is fed by the feedback circuit through another 1k while nothing is plugged in.
//   Register     a CD4094: on a clock the data goes into stage 1 and every stage moves on. The eight outputs follow the
//                stages while strobe is high and hold while it is low; the stages move on either way. The serial output is
//                stage 8 itself, whatever strobe does.
//   Feedback     four diodes and a PNP transistor on outputs 1 and 8 (after the strobe): about 4.7 V when they differ, else 0.
//   CV outputs   CV1: outputs 1 (470k) and 5 (220k); CV2: 2 (220k) and 6 (470k); CV3: 3 (220k) and 7 (470k); CV4: 4 (470k)
//                and 8 (220k), each into 100k. Each also takes 100k / 470k of the one before it (CV1 takes it from CV4).
//
// The engine test compares all this with a separate calculation from the parts list (engine/tests/circuit_solver.h).

#pragma once

#include <cmath>
#include <cstdint>

namespace cyf010
{
    inline constexpr int kStages = 8, kGates = 9, kCvs = 4;        // gate 9 is the serial output

    inline constexpr double kSupply = 12.0;
    inline constexpr double kThreshold = kSupply * 10.0 / 110.0;   // R6 / (R2 + R6): 1.09 V at the detector
    inline constexpr double kFeedbackVolts = 4.74;                 // the feedback circuit's output when 1 and 8 differ
    inline constexpr double kKeyVolts = 5.0;                       // a held key (our own choice)

    // What a source adds to the data detector's current, in mA (kilo-ohms), and what it takes to trip it.
    struct DataInput
    {
        double conductance = 0.0, current = 0.0;
        static DataInput open() { return {}; }                                                // nothing connected
        static DataInput jack (double volts) { return { 1.0 / 10.0, volts / 10.0 }; }          // through 10k
        static DataInput feedback (bool differ) { return { 1.0 / 11.0, (differ ? kFeedbackVolts : 0.0) / 11.0 }; }   // 10k + 1k
    };
    inline double detectorVolts (const DataInput& a, const DataInput& b)
    {
        return (a.current + b.current) / (a.conductance + b.conductance + 1.0 / 100.0);
    }
    inline bool isHigh (const DataInput& a, const DataInput& b)            // detectorVolts (a, b) > kThreshold, without dividing
    {
        return a.current + b.current > kThreshold * (a.conductance + b.conductance + 1.0 / 100.0);
    }
    // The voltage at jack 1 (or 2) at which the data changes, with `other` on the other jack.
    inline double tripVolts (const DataInput& other)
    {
        return 10.0 * (kThreshold * (1.0 / 10.0 + other.conductance + 1.0 / 100.0) - other.current);
    }

    // The CD4094. Bit 0 = stage 1.
    struct Register
    {
        std::uint8_t stages = 0, outputs = 0;
        bool strobe = true;

        void load (std::uint8_t pattern) { stages = outputs = pattern; }     // Restart (our own; the chip has no such input)
        void setStrobe (bool high) { strobe = high; if (high) outputs = stages; }
        void clock (bool data)
        {
            stages = (std::uint8_t) ((stages << 1) | (data ? 1 : 0));
            if (strobe) outputs = stages;
        }
        bool serial() const { return (stages & 0x80) != 0; }
        bool feedback() const { return ((outputs ^ (outputs >> 7)) & 1) != 0; }                // XOR of outputs 1 and 8
        unsigned gates() const { return (unsigned) outputs | (serial() ? 0x100u : 0u); }
        bool operator== (const Register& o) const { return stages == o.stages && outputs == o.outputs && strobe == o.strobe; }
    };

    // The CV outputs in volts, and as 0..1 of the most each can reach (every output on: 9.7 V, the same for all four).
    inline constexpr double kCvResistor[kStages] = { 470, 220, 220, 470, 220, 470, 470, 220 };      // kilo-ohms, stage 1..8
    inline constexpr double kCvPass = 100.0 / 470.0;                                               // to the next CV
    inline double cvOwnVolts (unsigned outputs, int cv)
    {
        double v = 0.0;
        for (int stage = cv; stage < kStages; stage += kCvs)
            if ((outputs >> stage) & 1u) v += kSupply * 100.0 / kCvResistor[stage];
        return v;
    }
    inline double cvVolts (unsigned outputs, int cv) { return cvOwnVolts (outputs, cv) + kCvPass * cvOwnVolts (outputs, (cv + kCvs - 1) % kCvs); }
    inline double cvValue (unsigned outputs, int cv) { return cvVolts (outputs, cv) / cvVolts (0xFFu, cv); }

    // ---- our own signal sources (the module has jacks) ------------------------------------------------------------
    enum Shape { shapeSine, shapeTriangle, shapeSawUp, shapeSawDown, shapeSquare, shapeRandom, kNumShapes };
    inline constexpr int kMaxLfoSteps = 64;

    // -1..1 at a place 0..1 in the cycle.
    inline double shapeAt (int shape, double p)
    {
        p -= std::floor (p);
        switch (shape)
        {
            case shapeSine:     return std::sin (p * 6.283185307179586);
            case shapeTriangle: return p < 0.25 ? 4.0 * p : (p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0);
            case shapeSawUp:    return 2.0 * p - 1.0;
            case shapeSawDown:  return 1.0 - 2.0 * p;
            case shapeSquare:   return p < 0.5 ? 1.0 : -1.0;
            default:            return 0.0;
        }
    }
    // Random: a fixed series of voltages, one per step, the same every time round. The two inputs have different series.
    inline double randomAt (int input, int step)
    {
        std::uint64_t z = (std::uint64_t) (step + 1) * (std::uint64_t) 0x9E3779B97F4A7C15u + (std::uint64_t) (input + 1) * (std::uint64_t) 0xD1B54A32D192ED03u;
        z = (z ^ (z >> 30)) * (std::uint64_t) 0xBF58476D1CE4E5B9u;
        z = (z ^ (z >> 27)) * (std::uint64_t) 0x94D049BB133111EBu;
        return (double) ((z ^ (z >> 31)) >> 11) / 4503599627370496.0 - 1.0;                    // 2^52: -1..1
    }

    struct Lfo
    {
        int shape = shapeTriangle, steps = 5, level = 100;                                     // level in %
        double offset = 0.0;                                                                   // volts
        // The voltage at step n of the cycle. The clock looks at the middle of the step, so even a 2-step cycle is caught at
        // its peaks.
        double volts (int input, int n) const
        {
            const double x = shape == shapeRandom ? randomAt (input, n) : shapeAt (shape, ((double) n + 0.5) / (double) steps);
            return 5.0 * (double) level / 100.0 * x + offset;
        }
        bool operator== (const Lfo& o) const { return shape == o.shape && steps == o.steps && level == o.level && std::fabs (offset - o.offset) < 1.0e-6; }
    };
}
