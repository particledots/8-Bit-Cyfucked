// Prints the engine's real MIDI stream, for the mapper test: "sample channel cc value" per CC, and
// "note sample channel number velocity" per note. Plays the defaults, then 1/16 steps, then 1/32 steps.
// Usage: cyf_ccdump [seconds] [CC channel]

#include "cyf/Engine.h"

#include <cstdio>
#include <cstdlib>

using namespace cyf;

struct Printer final : Sink
{
    long long base = 0;
    void cc (int o, int ch, int n, int v) override   { std::printf ("%lld %d %d %d\n", base + o, ch, n, v); }
    void note (int o, int ch, int n, int v) override { std::printf ("note %lld %d %d %d\n", base + o, ch, n, v); }
    void pass (int) override {}
};

int main (int argc, char** argv)
{
    const double seconds = argc > 1 ? std::atof (argv[1]) : 30.0;
    Engine e;
    e.prepare (48000.0);
    Settings s;
    s.ccChannel = argc > 2 ? std::atoi (argv[2]) : kDefaultCcChannel;
    Printer p;
    Block b;
    b.playing = b.havePosition = true;
    b.numSamples = 512;
    const long long total = (long long) (seconds * 48000.0);
    for (long long t = 0; t < total; t += 512)
    {
        s.step = t < total / 3 ? step8 : (t < 2 * total / 3 ? step16 : step32);
        b.ppq = (double) t * 2.0 / 48000.0;
        p.base = t;
        e.process (s, b, nullptr, 0, p);
    }
    for (int i = 0; i < kCvs; ++i) std::printf ("final %d %d\n", i + 1, toFourteenBit (cvValue (e.chip().outputs, i)));
    return 0;
}
