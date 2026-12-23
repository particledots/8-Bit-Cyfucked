// The engine's own tests: no JUCE, no host. The build workflow runs them on every push.

#include "cyf/Engine.h"
#include "cyf/Presets.h"
#include "cyf/Scales.h"
#include "circuit_solver.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace cyf;

static long long checks = 0, failures = 0;
#define CHECK(cond, ...)                                                                   \
    do {                                                                                   \
        ++checks;                                                                          \
        if (! (cond)) {                                                                    \
            if (++failures <= 40) { std::printf ("FAIL line %d: %s   ", __LINE__, #cond);  \
                                    std::printf (__VA_ARGS__); std::printf ("\n"); }       \
        }                                                                                  \
    } while (0)

// ------------------------------------------------------------------------------------------------ a stand-in host

struct Ev { long long at; char kind; int channel, number, value; };      // kind: n note, c CC, p passed message
static bool operator== (const Ev& a, const Ev& b) { return a.at == b.at && a.kind == b.kind && a.channel == b.channel && a.number == b.number && a.value == b.value; }

struct Recorder final : Sink
{
    std::vector<Ev> all;
    long long base = 0;
    int size = 0, lastOffset = 0, badOrder = 0, badOffset = 0;
    void look (int o) { badOffset += o < 0 || (size > 0 && o >= size) ? 1 : 0; }
    void note (int o, int ch, int n, int v) override { look (o); badOrder += o < lastOffset ? 1 : 0; lastOffset = o; all.push_back ({ base + o, 'n', ch, n, v }); }
    void cc (int o, int ch, int n, int v) override   { look (o); all.push_back ({ base + o, 'c', ch, n, v }); }
    void pass (int i) override                       { all.push_back ({ base + lastOffset, 'p', 0, i, 0 }); }
};

struct KeyAt { double q; bool on; int note; int nudge = 0; int channel = 0; };     // a key at a place in the song (nudge: samples of rounding)

struct Host
{
    Engine e;
    Settings s;
    Recorder r;
    double sr = 48000.0, bpm = 120.0, ppq = 0.0;
    int beats = 4, unit = 4;
    bool playing = true, looping = false;
    double loopStart = 0.0, loopEnd = 0.0;
    long long sample = 0;

    explicit Host (double rate = 48000.0) : sr (rate) { e.prepare (rate); }
    double qps() const { return bpm / 60.0 / sr; }

    void block (int n, const std::vector<InputEvent>& ev = {})
    {
        Block b;
        b.playing = playing; b.havePosition = true; b.looping = looping; b.ppq = ppq; b.bpm = bpm; b.sampleRate = sr;
        b.loopStart = loopStart; b.loopEnd = loopEnd; b.beats = beats; b.beatUnit = unit; b.numSamples = n;
        r.base = sample; r.size = n; r.lastOffset = 0;
        e.process (s, b, ev.data(), (int) ev.size(), r);
        sample += n;
        if (playing) ppq += n * qps();
        if (playing && looping && ppq >= loopEnd - 1.0e-9) ppq = loopStart + (ppq - loopEnd);
    }
    // Plays up to a place in the song. sizes: how big each block is.
    void playTo (double q, const std::function<int()>& sizes, const std::vector<KeyAt>& keys = {})
    {
        while (ppq < q - 1.0e-9)
        {
            int n = sizes();
            n = std::min (n, std::max (1, (int) std::llround ((q - ppq) / qps())));
            std::vector<InputEvent> ev;
            for (const auto& k : keys)
            {
                const long long o = std::llround ((k.q - ppq) / qps()) + k.nudge;
                if (o >= 0 && o < n) ev.push_back ({ (int) o, k.on ? InputEvent::noteOn : InputEvent::noteOff, (std::uint8_t) k.channel, (std::uint8_t) k.note });
            }
            std::stable_sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.offset < b.offset; });
            block (n, ev);
        }
    }
    void stop() { playing = false; block (64); }
};

static std::function<int()> fixed (int n) { return [n] { return n; }; }
static std::function<int()> mixed (unsigned seed)
{
    auto g = std::make_shared<std::mt19937> (seed);
    return [g] { static const int sizes[] = { 1, 7, 16, 32, 64, 100, 128, 256, 333, 512, 1024, 2048 }; return sizes[(*g)() % 12]; };
}

struct NoteEv { double q; int ch, pitch, vel; };
static std::vector<NoteEv> notesOf (const Host& h, double startQ, long long startSample = 0)
{
    std::vector<NoteEv> v;
    for (const auto& e : h.r.all) if (e.kind == 'n') v.push_back ({ startQ + (double) (e.at - startSample) * h.qps(), e.channel, e.number, e.value });
    return v;
}
// The same notes at the same places in the song (to within two samples)?
static bool sameNotes (const std::vector<NoteEv>& a, const std::vector<NoteEv>& b, double tol, const char* what)
{
    if (a.size() != b.size()) { std::printf ("   %s: %d against %d note messages\n", what, (int) a.size(), (int) b.size()); return false; }
    for (size_t i = 0; i < a.size(); ++i)
        if (std::fabs (a[i].q - b[i].q) > tol || a[i].ch != b[i].ch || a[i].pitch != b[i].pitch || a[i].vel != b[i].vel)
        {
            std::printf ("   %s: message %d: %.5f %d/%d against %.5f %d/%d\n", what, (int) i, a[i].q, a[i].pitch, a[i].vel, b[i].q, b[i].pitch, b[i].vel);
            return false;
        }
    return true;
}
static int leftOn (const std::vector<Ev>& all)
{
    std::map<std::pair<int, int>, bool> on;
    for (const auto& e : all) if (e.kind == 'n') on[{ e.channel, e.number }] = e.value > 0;
    int n = 0;
    for (auto& k : on) n += k.second ? 1 : 0;
    return n;
}

// ------------------------------------------------------------------------------------------------ 1. the circuit against the drawing

static void testCircuit()
{
    // The CV outputs, part by part: all 256 states of the eight outputs.
    double worst = 0.0;
    for (unsigned x = 0; x < 256; ++x)
    {
        const auto v = solver::cvOutputs (x, 12.0);
        for (int i = 0; i < 4; ++i) { worst = std::max (worst, std::fabs (v[(size_t) i] - cvVolts (x, i))); CHECK (std::fabs (v[(size_t) i] - cvVolts (x, i)) < 1.0e-6, "outputs %02x, CV%d: %.4f V, the drawing gives %.4f", x, i + 1, cvVolts (x, i), v[(size_t) i]); }
    }
    for (int i = 0; i < 4; ++i) CHECK (std::fabs (cvVolts (255, i) - 9.71) < 0.01 && cvValue (255, i) > 1.0 - 1e-12 && cvValue (0, i) < 1e-12, "CV%d runs from 0 to 9.7 V", i + 1);

    // The feedback circuit: high only when outputs 1 and 8 differ.
    double high[2];
    for (int a = 0; a < 2; ++a) for (int b = 0; b < 2; ++b)
    {
        const double v = solver::feedbackVolts (a != 0, b != 0, 12.0);
        if (a != b) { high[a] = v; CHECK (std::fabs (v - kFeedbackVolts) < 0.25, "feedback %d %d: %.3f V, the engine uses %.2f", a, b, v, kFeedbackVolts); }
        else CHECK (std::fabs (v) < 0.01, "feedback %d %d: %.4f V", a, b, v);
        Register r; r.load ((std::uint8_t) (a | b << 7)); CHECK (r.feedback() == (a != b), "the engine's feedback for %d %d", a, b);
    }

    // The data detector: every pair of voltages from -10 to +10 V in 0.1 V steps, and the open jacks.
    int wrong = 0, compared = 0;
    auto look = [&] (bool one, double v1, solver::Second two, double v2, bool engine) { ++compared; wrong += solver::dataHigh (one, v1, two, v2, 12.0) != engine ? 1 : 0; };
    for (int i = -100; i <= 100; ++i)
    {
        const double v = i * 0.1 + 0.0123;
        look (true, v, solver::nothing, 0, isHigh (DataInput::jack (v), DataInput::open()));
        look (false, 0, solver::plugged, v, isHigh (DataInput::open(), DataInput::jack (v)));
        for (int f = 0; f < 2; ++f) look (true, v, solver::feedback, f ? kFeedbackVolts : 0.0, isHigh (DataInput::jack (v), DataInput::feedback (f != 0)));
        for (int j = -100; j <= 100; j += 3) look (true, v, solver::plugged, j * 0.1, isHigh (DataInput::jack (v), DataInput::jack (j * 0.1)));
    }
    for (int f = 0; f < 2; ++f) look (false, 0, solver::feedback, f ? kFeedbackVolts : 0.0, isHigh (DataInput::open(), DataInput::feedback (f != 0)));
    look (false, 0, solver::nothing, 0, isHigh (DataInput::open(), DataInput::open()));
    checks += compared;
    CHECK (wrong == 0, "the data detector agrees with the drawing for %d voltages (%d wrong)", compared, wrong);
    const double t0 = tripVolts (DataInput::feedback (false)), t1 = tripVolts (DataInput::feedback (true)), t = tripVolts (DataInput::open());
    CHECK (std::fabs (t - 1.2) < 0.001 && std::fabs (t0 - 2.19) < 0.01 && std::fabs (t1 + 2.12) < 0.01, "a jack alone trips at %.2f V; with the feedback at %.2f and %.2f V", t, t0, t1);
    std::printf ("circuit: CVs within %.1e V of the parts list for all 256 states; feedback %.2f and %.2f V when 1 and 8 differ; the data trips at %.2f V alone, %.2f / %.2f V against the feedback; %d voltages agree\n",
                 worst, high[0], high[1], t, t0, t1, compared);
}

// The chip, written again from its data sheet with one variable per stage.
struct Chip4094
{
    int stage[9] = {}, latch[9] = {}, qs = 0;
    void rise (int data, bool strobe) { for (int i = 8; i > 1; --i) stage[i] = stage[i - 1]; stage[1] = data; qs = stage[8]; follow (strobe); }
    void follow (bool strobe) { if (strobe) for (int i = 1; i <= 8; ++i) latch[i] = stage[i]; }
    unsigned gates() const { unsigned g = qs ? 0x100u : 0u; for (int i = 1; i <= 8; ++i) if (latch[i]) g |= 1u << (i - 1); return g; }
};

static void testRegister()
{
    std::mt19937 g (4);
    int wrong = 0;
    for (int round = 0; round < 400; ++round)
    {
        Register r; Chip4094 c;
        const int start = (int) (g() % 256);
        r.load ((std::uint8_t) start); for (int i = 1; i <= 8; ++i) c.stage[i] = c.latch[i] = (start >> (i - 1)) & 1; c.qs = c.stage[8];
        bool strobe = true;
        for (int i = 0; i < 300; ++i)
        {
            if (g() % 3 == 0) { strobe = g() % 2 != 0; r.setStrobe (strobe); c.follow (strobe); wrong += r.gates() != c.gates(); }
            const int data = (int) (g() % 2); r.clock (data != 0); c.rise (data, strobe); wrong += r.gates() != c.gates();
        }
    }
    checks += 120000;
    CHECK (wrong == 0, "the register does what the CD4094's data sheet says (%d wrong)", wrong);
    // Strobe low: the outputs hold, the stages and the serial output go on; strobe high again: they are there at once.
    Register r; r.load (0x01); r.setStrobe (false);
    for (int i = 0; i < 7; ++i) r.clock (false);
    CHECK (r.outputs == 0x01 && r.stages == 0x80 && r.serial() && r.gates() == 0x101u, "strobe low: outputs hold, serial moves on");
    r.setStrobe (true); CHECK (r.outputs == 0x80, "strobe high: the outputs catch up at once");
    // Feedback alone: empty stays empty; every other start goes round in 63 steps (or 3).
    int lengths[64] = {};
    for (int x = 0; x < 256; ++x)
    {
        Register a; a.load ((std::uint8_t) x); int n = 0;
        do { a.clock (isHigh (DataInput::open(), DataInput::feedback (a.feedback()))); ++n; } while (a.stages != x && n < 300);
        CHECK (n == 1 || n == 3 || n == 63, "feedback alone from %02x: %d steps", x, n);
        ++lengths[n % 64];
    }
    CHECK (lengths[1] == 1 && lengths[3] == 3 && lengths[63] == 252, "one empty loop, one of 3, four of 63 (%d, %d, %d)", lengths[1], lengths[3], lengths[63]);
}

static Settings randomSettings (std::mt19937& g)
{
    Settings s;
    s.step = (int) (g() % kNumSteps); s.restart = (int) (g() % kNumRestarts); s.startPattern = (std::uint8_t) g();
    s.data1 = (int) (g() % kNumData1Sources); s.data2 = (int) (g() % kNumData2Sources);
    for (auto* l : { &s.lfo1, &s.lfo2 }) { l->shape = (int) (g() % kNumShapes); l->steps = 1 + (int) (g() % 64); l->level = (int) (g() % 101); l->offset = ((int) (g() % 101) - 50) / 10.0; }
    s.strobe = (int) (g() % kNumStrobeSources); s.strobeSteps = 1 + (int) (g() % 64); s.strobeWidth = 1 + (int) (g() % 99); s.strobeKey = 40 + (int) (g() % 12);
    s.keys = (int) (g() % 3); s.scale = (int) (g() % 29); s.key = (int) (g() % 12); s.velocity = 1 + (int) (g() % 127);
    for (auto& n : s.note) n = 30 + (int) (g() % 60);
    s.gatesOn = (g() | g()) & 0x1FFu; s.gateMode = (int) (g() % 2); s.lengthPercent = 5 + (int) (g() % 96);
    s.melodyOn = g() % 2 != 0; s.melodyFrom = (int) (g() % 4); s.melodyPlays = (int) (g() % 2); s.melodyLowest = (int) (g() % 7);
    s.melodyRange = 1 + (int) (g() % 4); s.melodyChannel = 1 + (int) (g() % 3);
    return s;
}

// The whole module in Logic: the engine, driven through process() like Logic does, against a second copy built only from the
// parts list (circuit_solver.h) and the data sheet (Chip4094), clock by clock.
static void testAgainstModule()
{
    std::mt19937 g (12);
    int clocks = 0, wrong = 0, held = 0;
    for (int round = 0; round < 60; ++round)
    {
        Settings s = randomSettings (g);
        s.step = step16; s.restart = round % 2 ? restart4 : restart2; s.keys = keysUse; s.scale = 0; s.gatesOn = 0x1FF; s.gateMode = gateHeld;
        for (int i = 0; i < kGates; ++i) s.note[i] = 60 + i;                          // one pitch per gate
        const bool one = s.data1 != data1Empty;
        const auto two = s.data2 == data2Feedback ? solver::feedback : (s.data2 == data2Lfo ? solver::plugged : solver::nothing);
        // keys: each held from somewhere inside a step to somewhere inside a later one
        std::vector<KeyAt> keys; std::vector<int> down (400, 0), strobeDown (400, 0);
        for (int k = 0; k < 14; ++k)
        {
            const bool isStrobe = k % 2 != 0; const int a = 1 + k * 8 + (int) (g() % 3), b = a + (int) (g() % 4), note = isStrobe ? s.strobeKey : 80;
            keys.push_back ({ a * 0.25 + 0.03 + (int) (g() % 100) * 0.001, true, note }); keys.push_back ({ b * 0.25 + 0.15 + (int) (g() % 80) * 0.001, false, note });
            for (int n = a + 1; n <= b; ++n) (isStrobe ? strobeDown : down)[(size_t) n] = 1;
            if (! isStrobe || ! s.strobeUsesKey()) down[(size_t) (a + 1)] = 1;         // struck since the last clock
            if (isStrobe && ! s.strobeUsesKey()) for (int n = a + 1; n <= b; ++n) down[(size_t) n] = 1;
        }
        const int perStretch = (s.restart == restart4 ? 4 : 2) * 16;
        Host h; h.s = s;
        Chip4094 c; const auto sizes = round % 3 == 0 ? fixed (64) : mixed ((unsigned) round);
        for (int step = 0; step < 124; ++step)
        {
            const int n = step % perStretch;
            const bool strobe = s.strobe == strobeOpen || (s.strobe == strobeLfo && (double) (n % s.strobeSteps) / s.strobeSteps < s.strobeWidth / 100.0 - 1e-9)
                                || (s.strobe == strobeKeyOpens && strobeDown[(size_t) step]) || (s.strobe == strobeKeyFreezes && ! strobeDown[(size_t) step]);
            if (n == 0) { for (int i = 1; i <= 8; ++i) c.stage[i] = c.latch[i] = (s.startPattern >> (i - 1)) & 1; c.qs = c.stage[8]; }
            else
            {
                // between the last clock and this one a strobe key may have opened and closed
                if (s.strobe == strobeKeyOpens && ! strobeDown[(size_t) step]) for (auto& k : keys) if (k.on && k.note == s.strobeKey && k.q > (step - 1) * 0.25 && k.q < step * 0.25) c.follow (true);
                if (s.strobe == strobeKeyFreezes && ! strobeDown[(size_t) step]) c.follow (true);
                c.follow (strobe);
                const bool pressed = down[(size_t) step] && (s.data1 == data1Keys || s.data1 == data1LfoAndKeys);
                const double v1 = pressed ? 5.0 : (s.data1 == data1Keys ? 0.0 : s.lfo1.volts (0, n % s.lfo1.steps));
                const double v2 = two == solver::feedback ? (c.latch[1] != c.latch[8] ? kFeedbackVolts : 0.0) : s.lfo2.volts (1, n % s.lfo2.steps);
                c.rise (solver::dataHigh (one, v1, two, v2, 12.0) ? 1 : 0, strobe);
            }
            h.playTo (step * 0.25 + 0.028, sizes, keys);
            wrong += h.e.chip().gates() != c.gates(); ++clocks; held += strobe ? 0 : 1;
            CHECK (h.e.chip().gates() == c.gates(), "round %d, clock %d: gates %03x, the module's %03x", round, step, h.e.chip().gates(), c.gates());
            CHECK (h.e.sounding() == c.gates(), "round %d, clock %d: the notes on are the gates that are high", round, step);
            const auto v = solver::cvOutputs (c.gates() & 255u, 12.0);
            if (round % 3 == 0) for (int i = 0; i < 4; ++i) CHECK (h.e.ccStream().lastSent (i) == toFourteenBit (v[(size_t) i] / solver::cvOutputs (255, 12.0)[(size_t) i]), "round %d, clock %d: CV%d", round, step, i + 1);
        }
    }
    std::printf ("against the module: %d clocks of the running engine, %d with strobe low, %d differ from the parts list\n", clocks, held, wrong);
}

static void testSources()
{
    for (int shape = 0; shape < kNumShapes; ++shape) for (int steps : { 1, 2, 3, 5, 8, 64 }) for (int input = 0; input < 2; ++input)
    {
        Lfo l { shape, steps, 100, 0.0 };
        for (int i = 0; i < steps; ++i) { CHECK (std::fabs (l.volts (input, i)) <= 5.0 + 1e-9, "shape %d stays within 5 V", shape); Lfo q = l; q.level = 40; q.offset = 1.5; CHECK (std::fabs (q.volts (input, i) - (0.4 * l.volts (input, i) + 1.5)) < 1e-9, "Level and Offset"); }
    }
    double mean = 0.0, lo = 9, hi = -9; int same = 0;
    for (int i = 0; i < 64; ++i) { const double r = randomAt (0, i); mean += r / 64.0; lo = std::min (lo, r); hi = std::max (hi, r); same += std::fabs (r - randomAt (1, i)) < 1e-6; }
    CHECK (std::fabs (mean) < 0.25 && lo < -0.85 && hi > 0.85 && same == 0, "Random is spread over the whole range (%.2f .. %.2f, mean %.2f)", lo, hi, mean);
    CHECK (shapeAt (shapeTriangle, 0.25) > 0.999 && shapeAt (shapeTriangle, 0.75) < -0.999 && shapeAt (shapeSine, 0.25) > 0.999 && shapeAt (shapeSawUp, 0.99) > 0.9 && shapeAt (shapeSawDown, 0.01) > 0.9 && shapeAt (shapeSquare, 0.4) > 0.9 && shapeAt (shapeSquare, 0.6) < -0.9, "the shapes");
    // the scales
    CHECK (scales::kNumScales == 28, "28 scales");
    for (int menu = 0; menu <= 28; ++menu) for (int k = 0; k < 12; ++k) for (int n = 0; n < 128; ++n)
    {
        const int p = quantize (n, menu, k);
        if (menu == 0) { CHECK (p == n, "Scale Off leaves the note alone"); continue; }
        const auto& sc = scales::kScales[menu - 1];
        auto in = [&] (int x) { for (int j = 0; j < sc.count; ++j) if ((x - k + 120) % 12 == sc.notes[(size_t) j]) return true; return false; };
        int nearest = 999; for (int x = 0; x < 128; ++x) if (in (x)) nearest = std::min (nearest, std::abs (x - n));
        CHECK (in (p) && std::abs (p - n) == nearest, "scale %d key %d note %d: %d", menu, k, n, p);
    }
}

// ------------------------------------------------------------------------------------------------ 2. the same place plays the same notes

static void testSamePlace()
{
    std::mt19937 g (1);
    int compared = 0, messages = 0;
    for (int round = 0; round < 260; ++round)
    {
        const Settings s = randomSettings (g);
        const int beats = round % 3 == 0 ? 7 : (round % 3 == 1 ? 4 : 6), unit = round % 3 == 1 ? 4 : 8;
        const double bpm = 60.0 + (double) (g() % 140);
        const double start = round % 5 == 0 ? -8.0 : 0.0, end = 40.0;
        auto play = [&] (double from, double rate, std::function<int()> sizes)
        {
            Host h (rate);
            h.s = s; h.bpm = bpm; h.beats = beats; h.unit = unit; h.ppq = from;
            h.playTo (end, sizes);
            CHECK (h.r.badOrder == 0 && h.r.badOffset == 0, "notes in order and inside the block");
            auto v = notesOf (h, from);
            while (! v.empty() && v.back().q > end - 0.05) v.pop_back();      // the test's own end falls on a step
            h.stop();
            CHECK (leftOn (h.r.all) == 0, "nothing left on after Stop");
            return v;
        };
        const auto ref = play (start, 48000.0, fixed (512));
        messages += (int) ref.size();
        const double tol = 2.5 * bpm / 60.0 / 44100.0;
        CHECK (sameNotes (ref, play (start, 48000.0, fixed (32)), tol, "blocks of 32"), "round %d", round);
        CHECK (sameNotes (ref, play (start, 48000.0, mixed ((unsigned) round)), tol, "mixed blocks"), "round %d", round);
        CHECK (sameNotes (ref, play (start, 44100.0, fixed (1024)), tol, "44.1 kHz"), "round %d", round);
        CHECK (sameNotes (ref, play (start, 96000.0, fixed (256)), tol, "96 kHz"), "round %d", round);
        // From anywhere: whatever sounds at the place the playback starts, then exactly the same messages.
        for (int k = 0; k < 3; ++k)
        {
            const double from = k == 0 ? (double) (g() % 30) : (double) (g() % 30000) / 1000.0;
            const auto v = play (from, 48000.0, mixed ((unsigned) round + 99));
            std::multiset<int> soundingRef, soundingNow;
            size_t i = 0, j = 0;
            const double edge = from + 0.021;                 // a start just before a step waits for the step
            for (; i < ref.size() && ref[i].q < edge; ++i) { const int key = ref[i].pitch + 128 * ref[i].ch; if (ref[i].vel > 0) soundingRef.insert (key); else { auto it = soundingRef.find (key); if (it != soundingRef.end()) soundingRef.erase (it); } }
            for (; j < v.size() && v[j].q < edge; ++j)     { const int key = v[j].pitch + 128 * v[j].ch; if (v[j].vel > 0) soundingNow.insert (key);   else { auto it = soundingNow.find (key); if (it != soundingNow.end()) soundingNow.erase (it); } }
            if (s.gateMode == gateEveryStep)                  // a note already under way is not struck again halfway
            {
                std::vector<NoteEv> a, b;
                for (; i < ref.size(); ++i) if (ref[i].vel > 0) a.push_back (ref[i]);
                for (; j < v.size(); ++j) if (v[j].vel > 0) b.push_back (v[j]);
                CHECK (sameNotes (a, b, tol, "started elsewhere, Every step"), "round %d from %.3f", round, from);
            }
            else
            {
                std::set<int> x (soundingRef.begin(), soundingRef.end()), y (soundingNow.begin(), soundingNow.end());
                CHECK (x == y, "round %d from %.3f: the same notes are sounding (%d, %d)", round, from, (int) x.size(), (int) y.size());
                CHECK (sameNotes ({ ref.begin() + (long) i, ref.end() }, { v.begin() + (long) j, v.end() }, tol, "started elsewhere, Held"), "round %d from %.3f", round, from);
            }
            ++compared;
        }
    }
    std::printf ("same place, same notes: 260 random settings, %d starts from elsewhere, %d note messages\n", compared, messages);
}

static void testCycleAndJumps()
{
    std::mt19937 g (2);
    for (int round = 0; round < 80; ++round)
    {
        Settings s = randomSettings (g);
        const double a = (double) (g() % 8), len = 1.0 + (double) (g() % 12) * 0.5;
        Host h;
        h.s = s; h.looping = true; h.loopStart = a; h.loopEnd = a + len; h.ppq = a;
        const auto sizes = mixed ((unsigned) round);
        // four times round, by samples
        const long long lap = std::llround (len / h.qps());
        while (h.sample < lap * 4) h.block ((int) std::min ((long long) sizes(), lap * 4 - h.sample));
        std::vector<Ev> laps[4];
        for (auto e : h.r.all) if (e.kind == 'n' && e.value > 0) { const int k = (int) std::min (3LL, e.at / lap); e.at -= k * lap; laps[k].push_back (e); }
        for (int k = 1; k < 4; ++k)
        {
            bool same = laps[k].size() == laps[0].size();
            for (size_t i = 0; same && i < laps[0].size(); ++i) same = std::llabs (laps[k][i].at - laps[0][i].at) <= 2 && laps[k][i].number == laps[0][i].number;
            CHECK (same, "round %d: time round %d plays the same notes (%d, %d)", round, k + 1, (int) laps[0].size(), (int) laps[k].size());
        }
        h.stop();
        CHECK (leftOn (h.r.all) == 0, "cycle: nothing left on");

        // a jump: as if started there
        Host j; j.s = s; j.playTo (3.3, fixed (256));
        const double to = (double) (g() % 20);
        j.ppq = to; const long long from = j.sample; const size_t mark = j.r.all.size();
        j.playTo (to + 8.0, fixed (256));
        Host k; k.s = s; k.ppq = to; k.playTo (to + 8.0, fixed (256));
        std::vector<Ev> x, y;
        for (size_t i = mark; i < j.r.all.size(); ++i) { auto e = j.r.all[i]; e.at -= from; if (e.kind == 'n' && e.value > 0) x.push_back (e); }
        for (auto& e : k.r.all) if (e.kind == 'n' && e.value > 0) y.push_back (e);
        CHECK (x == y, "round %d: a jump plays what a start there plays (%d, %d)", round, (int) x.size(), (int) y.size());
        j.stop();
        CHECK (leftOn (j.r.all) == 0, "jump: nothing left on");
    }
}

static void testTempoRamp()
{
    // The tempo sweeps while playing: every step exactly once.
    Host h; h.s.step = step16; h.s.restart = restartOff; h.s.gateMode = gateEveryStep;
    const auto sizes = mixed (5);
    while (h.ppq < 64.0) { h.bpm = 120.0 + 70.0 * std::sin (h.ppq * 0.7); h.block (sizes()); }
    CHECK (h.e.stepsPlayed() == 256 || h.e.stepsPlayed() == 257, "tempo changes: %u steps in 16 bars of 1/16", h.e.stepsPlayed());
    h.stop();
    CHECK (leftOn (h.r.all) == 0, "tempo changes: nothing left on");
}

// ------------------------------------------------------------------------------------------------ 3. keys

static void testKeys()
{
    // Keys on the grid, with the host rounding them a sample either way, at any block size and rate: always the same notes.
    for (int source : { data1Keys, data1LfoAndKeys }) for (int strobe : { strobeOpen, strobeKeyOpens, strobeKeyFreezes }) for (int restart : { restart1, restartOff })
    {
        std::vector<NoteEv> want;
        for (int variant = 0; variant < 12; ++variant)
        {
            std::vector<KeyAt> keys;
            for (int i = 0; i < 30; ++i)
            {
                const int note = i % 3 == 0 ? 36 : 60 + i, len = 1 + i % 4;
                keys.push_back ({ i * 0.5, true, note, variant % 3 - 1 }); keys.push_back ({ i * 0.5 + 0.25 * len, false, note, (variant + 1) % 3 - 1 });
            }
            Host h (variant < 9 ? 48000.0 : 44100.0); h.s.data1 = source; h.s.strobe = strobe; h.s.restart = restart; h.s.step = step8;
            h.playTo (15.9, variant < 3 ? fixed (512) : (variant < 6 ? fixed (32) : mixed ((unsigned) variant)), keys);
            const auto v = notesOf (h, 0.0);
            if (variant == 0) { want = v; CHECK (v.size() > 8, "keys make notes (%d)", (int) v.size()); }
            else CHECK (sameNotes (want, v, 1.2e-4, "keys on the grid"), "source %d strobe %d restart %d: rounding variant %d", source, strobe, restart, variant);
            for (size_t i = 0; i < v.size(); ++i) if (v[i].vel > 0) for (size_t k = i + 1; k < v.size(); ++k) if (v[k].pitch == v[i].pitch) { CHECK (v[k].q - v[i].q > 0.01, "no note shorter than an instant (%.5f at %.3f)", v[k].q - v[i].q, v[i].q); break; }
        }
    }
    // A key on a step counts for that step; a short key between two clocks for the next one; the strobe key is not data.
    auto stageOneAt = [] (std::vector<KeyAt> keys, double q, int strobe = strobeOpen, int restart = restartOff)
    {
        Host h; h.s.data1 = data1Keys; h.s.data2 = data2Cut; h.s.startPattern = 0; h.s.strobe = strobe; h.s.restart = restart;
        h.playTo (q, fixed (64), keys);
        return (h.e.chip().stages & 1) != 0;
    };
    for (int nudge = -1; nudge <= 1; ++nudge) CHECK (stageOneAt ({ { 1.0, true, 60, nudge }, { 1.5, false, 60, nudge } }, 1.1) && ! stageOneAt ({ { 1.0, true, 60, nudge }, { 1.5, false, 60, nudge } }, 1.6) && ! stageOneAt ({ { 1.0, true, 60, nudge } }, 0.9), "a key one step long, on the step, is one 1 (rounding %d)", nudge);
    CHECK (! stageOneAt ({ { 1.2, true, 60 }, { 1.25, false, 60 } }, 1.4) && stageOneAt ({ { 1.2, true, 60 }, { 1.25, false, 60 } }, 1.6) && ! stageOneAt ({ { 1.2, true, 60 }, { 1.25, false, 60 } }, 2.1), "a short key counts for the next clock, once");
    CHECK (stageOneAt ({ { 1.0, true, 60 } }, 3.1), "a held key goes on");
    CHECK (! stageOneAt ({ { 1.0, true, 36 } }, 1.1, strobeKeyFreezes) && stageOneAt ({ { 1.0, true, 37 } }, 1.1, strobeKeyFreezes), "the strobe key is not data, the others are");
    CHECK (stageOneAt ({ { 4.0, true, 60 }, { 4.2, false, 60 } }, 4.6, strobeOpen, restart1) && ! stageOneAt ({ { 3.7, true, 60 }, { 3.8, false, 60 } }, 4.6, strobeOpen, restart1), "a short key on a restart counts for the first clock after it, one before it does not");
    {   // the cycle: a key on its first step counts every time round, also when the host rounds it to just before
        for (int nudge = -1; nudge <= 1; ++nudge)
        {
            Host h; h.s.data1 = data1Keys; h.s.data2 = data2Cut; h.s.startPattern = 0; h.s.restart = restartOff; h.looping = true; h.loopStart = 1.0; h.loopEnd = 3.0; h.ppq = 1.0;
            int seen = 0; unsigned steps = 0;
            for (int i = 0; i < 48000 * 4 / 64; ++i)
            {
                std::vector<InputEvent> ev;
                const long long lap = 48000, at = h.sample % lap;
                for (int shift : { 0, 48000 }) { const long long on = nudge + shift - at, off = nudge + 9000 + shift - at; if (on >= 0 && on < 64 && h.sample + on >= 0) ev.push_back ({ (int) on, InputEvent::noteOn, 0, 60 }); if (off >= 0 && off < 64) ev.push_back ({ (int) off, InputEvent::noteOff, 0, 60 }); }
                h.block (64, ev);
                if (h.e.stepsPlayed() != steps) { steps = h.e.stepsPlayed(); if (h.e.lastStepTick() == 4800) seen += h.e.chip().stages & 1; }
            }
            CHECK (seen >= 3, "a key on the first step of a cycle counts every time round (rounding %d: %d of 4)", nudge, seen);
        }
    }
    // Strobe by key between two clocks: at once.
    {
        Host h; h.s.strobe = strobeKeyOpens; h.s.restart = restartOff; h.playTo (2.2, fixed (64));
        CHECK (h.e.chip().outputs == h.s.startPattern && h.e.chip().stages != h.s.startPattern, "closed: the outputs hold the start pattern");
        h.block (64, { { 5, InputEvent::noteOn, 0, 36 } });
        CHECK (h.e.chip().outputs == h.e.chip().stages && h.e.sounding() == h.e.chip().gates(), "the strobe key opens at once, and its notes start");
        const auto was = h.e.chip().outputs; h.block (64, { { 5, InputEvent::noteOff, 0, 36 } }); h.playTo (3.1, fixed (64)); CHECK (h.e.chip().outputs == was && h.e.chip().stages != was, "let go: they hold again");
    }
}

static void testPassing()
{
    auto run = [] (int mode, std::vector<InputEvent> ev) { Host h; h.s.keys = mode; h.playTo (0.1, fixed (64)); h.r.all.clear(); h.block (512, ev); std::vector<int> p; for (auto& e : h.r.all) if (e.kind == 'p') p.push_back (e.number); return p; };
    const std::vector<InputEvent> ev { { 0, InputEvent::other, 0, 0 }, { 10, InputEvent::noteOn, 0, 100 }, { 20, InputEvent::other, 4, 0 }, { 30, InputEvent::noteOff, 0, 100 }, { 40, InputEvent::other, 0, 0 } };
    CHECK ((run (keysUse, ev) == std::vector<int> { 0, 2, 4 }), "Used only: keys stop here, everything else passes in order");
    CHECK ((run (keysUseAndPass, ev) == std::vector<int> { 0, 1, 2, 3, 4 }), "Used and heard: everything passes in order");
    CHECK ((run (keysPass, ev) == std::vector<int> { 0, 1, 2, 3, 4 }), "Only heard: everything passes in order");
    for (int mode : { keysUse, keysPass })
    {
        Host h, r; h.s.keys = r.s.keys = mode; int differ = 0;
        h.playTo (0.1, fixed (64)); r.playTo (0.1, fixed (64)); h.block (64, { { 0, InputEvent::noteOn, 0, 100 } }); r.block (64);
        for (double q = 0.6; q < 15.0; q += 0.5) { h.playTo (q, fixed (64)); r.playTo (q, fixed (64)); differ += h.e.chip().gates() != r.e.chip().gates(); }
        CHECK ((differ > 0) == (mode == keysUse), "keys change the data only when they are used (mode %d: %d)", mode, differ);
    }
    {   // The mode changes while a key is down: its release follows its strike.
        Host h; h.s.keys = keysUseAndPass; h.playTo (0.1, fixed (64)); h.block (64, { { 0, InputEvent::noteOn, 0, 100 } }); h.s.keys = keysUse; h.r.all.clear();
        h.block (64, { { 0, InputEvent::noteOff, 0, 100 } }); int p = 0; for (auto& e : h.r.all) p += e.kind == 'p'; CHECK (p == 1, "a key passed on is released even after the mode changes");
    }
    {   // A key held on the pitch of a sounding gate is not cut off by the gate.
        Host h; h.s.keys = keysPass; for (auto& n : h.s.note) n = 48; h.s.gateMode = gateEveryStep;
        h.playTo (0.1, fixed (64)); h.block (64, { { 0, InputEvent::noteOn, 0, 48 } }); h.r.all.clear(); h.playing = false; h.block (64);
        int offs = 0; for (auto& e : h.r.all) offs += e.kind == 'n' && e.value == 0; CHECK (offs == 0, "a held key keeps its note when the gate on it ends");
    }
}

// ------------------------------------------------------------------------------------------------ 4. notes

static void testNotes()
{
    {   // First load: Play at bar 1 makes notes at once, and goes on making them.
        Host h; h.playTo (256.0, fixed (512));
        const auto v = notesOf (h, 0.0);
        CHECK (! v.empty() && v[0].vel == 96 && v[0].ch == 1 && v[0].pitch == 48 && v[0].q < 0.002, "the defaults play a note on the first beat");
        std::vector<int> perBar (64, 0); std::set<int> pitches; int ons = 0;
        for (auto& n : v) if (n.vel > 0) { ++perBar[(size_t) std::min (63, (int) (n.q / 4.0 + 1e-6))]; pitches.insert (n.pitch); ++ons; }
        const int fewest = *std::min_element (perBar.begin(), perBar.end());
        CHECK (fewest >= 4, "notes in every one of 64 bars (fewest %d)", fewest);
        CHECK (pitches.size() == 9, "all nine gates are heard (%d)", (int) pitches.size());
        std::printf ("defaults: %.1f notes a bar (fewest %d), all nine gates heard\n", ons / 64.0, fewest);
    }
    // Every step: each high gate struck on every clock, for the Length.
    for (int len : { 5, 50, 100 })
    {
        Host h; h.s.gateMode = gateEveryStep; h.s.lengthPercent = len; int expect = 0, bad = 0, n = 0; unsigned steps = 0;
        while (h.ppq < 16.0) { h.block (64); if (h.e.stepsPlayed() != steps) { steps = h.e.stepsPlayed(); for (unsigned x = h.e.chip().gates(); x; x &= x - 1) ++expect; } }
        std::map<int, long long> on; int ons = 0; const double want = 12000.0 * len / 100.0;
        for (auto& e : h.r.all) if (e.kind == 'n') { if (e.value > 0) { on[e.number] = e.at; ++ons; } else if (on.count (e.number)) { ++n; bad += std::fabs ((double) (e.at - on[e.number]) - want) > 1.5; } }
        CHECK (n > 60 && bad == 0 && ons == expect, "Every step, Length %d %%: %d notes for %d high gates, %d of another length", len, ons, expect, bad);
    }
    {   // Held: a gate that stays high is one note, except over a restart.
        Host h; h.s.data1 = data1Empty; h.s.data2 = data2Cut; h.s.startPattern = 0xFF; h.s.restart = restart1; h.s.lfo1.steps = 1; h.s.data1 = data1Lfo; h.s.lfo1.offset = 5.0;   // always 1
        h.playTo (3.9, fixed (64)); int ons = 0; for (auto& e : h.r.all) ons += e.kind == 'n' && e.value > 0; CHECK (ons == 9, "nine gates that stay high are nine notes (%d)", ons);
        h.playTo (4.1, fixed (64)); ons = 0; for (auto& e : h.r.all) ons += e.kind == 'n' && e.value > 0; CHECK (ons == 18, "and begin again at a restart (%d)", ons);
        h.stop(); CHECK (leftOn (h.r.all) == 0, "Stop ends them");
    }
    {   // Two gates on one note: struck again by the second, ended by the last.
        Host h; h.s.data1 = data1Empty; h.s.data2 = data2Cut; h.s.startPattern = 0x05; h.s.restart = restartOff; for (auto& n : h.s.note) n = 90; h.s.note[0] = h.s.note[2] = 50; h.s.gatesOn = 0x005;
        h.playTo (0.4, fixed (64)); int ons = 0; bool on = false; for (auto& e : h.r.all) if (e.kind == 'n') { ons += e.value > 0; on = e.value > 0; } CHECK (ons == 2 && on, "two gates on one note");
        h.playTo (0.6, fixed (64)); on = true; for (auto& e : h.r.all) if (e.kind == 'n') on = e.value > 0; CHECK (! on && h.e.sounding() == 0, "both fall: the note ends");
        Host k; k.s = h.s; k.s.startPattern = 0x02 | 0x01; k.s.note[1] = 50; k.s.gatesOn = 0x007; k.playTo (0.6, fixed (64)); on = false; for (auto& e : k.r.all) if (e.kind == 'n') on = e.value > 0; CHECK (on, "one of the two is still high: the note goes on");
    }
    {   // Settings changed under held notes: each keeps its pitch and channel until it ends; a gate switched off ends at once.
        Host h; h.playTo (4.1, fixed (64)); while (h.e.sounding() == 0) h.block (64);
        const auto was = h.e.sounding();
        h.r.all.clear(); h.s.key = 5; h.s.scale = 1; h.s.noteChannel = 9; h.s.velocity = 3; for (auto& n : h.s.note) n = 7; h.block (64);
        int n = 0; for (auto& e : h.r.all) n += e.kind == 'n'; CHECK (n == 0 && h.e.sounding() == was, "changing the notes does not touch what sounds (%d)", n);
        h.s.gatesOn = 0; h.block (64); n = 0; for (auto& e : h.r.all) n += e.kind == 'n' && e.value == 0 && e.channel == 1; int c = 0; for (int i = 0; i < 9; ++i) c += (was >> i) & 1;
        CHECK (n == c && h.e.sounding() == 0, "switching gates off ends their notes at once, on their own channel (%d of %d)", n, c);
    }
}

// ------------------------------------------------------------------------------------------------ the melody

// What the melody should play, worked out from the parts list's voltages and the scale tables, not from the engine's own rule.
static int wantedMelody (unsigned outputs, const Settings& s)
{
    const double part = solver::cvOutputs (outputs, 12.0)[(size_t) s.melodyFrom] / solver::cvOutputs (255, 12.0)[(size_t) s.melodyFrom];
    std::vector<int> choices;
    if (s.scale == 0) { choices.assign (std::begin (s.note), std::end (s.note)); std::sort (choices.begin(), choices.end()); }
    else
    {
        const auto& sc = scales::kScales[s.scale - 1];
        for (int o = 0; o < s.melodyRange; ++o) for (int i = 0; i < sc.count; ++i) choices.push_back (24 + 12 * (s.melodyLowest + o) + s.key + sc.notes[(size_t) i]);
        choices.push_back (24 + 12 * (s.melodyLowest + s.melodyRange) + s.key);
    }
    int p = choices[(size_t) std::floor (part * (double) (choices.size() - 1) + 0.5)];
    while (p > 127) p -= 12;
    return p;
}

static void testMelody()
{
    // The note itself: every state of the outputs, CV, scale and range. And no CV value lies on the edge between two notes,
    // where Intel and Apple Silicon could round differently.
    int wrong = 0, compared = 0; double edge = 1.0;
    for (int scale = 0; scale <= 28; ++scale) for (int range = 1; range <= 4; ++range) for (int from = 0; from < 4; ++from)
    {
        Settings s; s.scale = scale; s.melodyRange = range; s.melodyFrom = from; s.key = (scale * 5 + range) % 12; s.melodyLowest = (scale + from) % 7;
        for (int i = 0; i < 9; ++i) s.note[i] = 40 + (i * 7 + scale) % 30;
        const int n = scale == 0 ? 8 : scales::kScales[scale - 1].count * range;
        for (unsigned x = 0; x < 256; ++x)
        {
            ++compared; wrong += melodyPitch (x, s) != wantedMelody (x, s);
            const double at = cvValue (x, from) * n; edge = std::min (edge, std::fabs (at - std::floor (at) - 0.5));
        }
        CHECK (scale == 0 || melodyPitch (0, s) == 24 + 12 * s.melodyLowest + s.key, "0 V is the Key in the lowest octave");
        if (scale > 0 && s.melodyLowest + range < 8) CHECK (melodyPitch (255, s) == melodyPitch (0, s) + 12 * range, "the most is Range octaves above");
        if (scale == 0) CHECK (melodyPitch (0, s) == *std::min_element (std::begin (s.note), std::end (s.note)) && melodyPitch (255, s) == *std::max_element (std::begin (s.note), std::end (s.note)), "Scale Off: from the lowest gate note to the highest");
    }
    checks += compared;
    CHECK (wrong == 0, "the melody's note for %d combinations (%d wrong)", compared, wrong);
    CHECK (edge > 1.0e-4, "no value on the edge between two notes (nearest %.6f)", edge);

    // Running: one note at a time, the right one after every step, on its own channel.
    std::mt19937 g (31);
    int notes = 0, steps = 0, held = 0;
    for (int round = 0; round < 120; ++round)
    {
        Settings s = randomSettings (g);
        s.melodyOn = true; s.melodyChannel = 9; s.noteChannel = 1; s.keys = keysUse;
        if (round % 4 == 0) s.gatesOn = 0;
        Host h; h.s = s; const auto sizes = mixed ((unsigned) round);
        int on = -1, bad = 0, before = -1; unsigned seen = 0; size_t mark = 0;
        while (h.ppq < 32.0)
        {
            h.playTo (std::min (32.0, h.ppq + 0.01), sizes);
            int struck = 0;
            for (; mark < h.r.all.size(); ++mark)
            {
                const auto& e = h.r.all[mark]; if (e.kind != 'n' || e.channel != 9) continue;
                if (e.value > 0) { bad += on >= 0; on = e.number; ++struck; ++notes; } else { bad += e.number != on; on = -1; }
            }
            const unsigned done = h.e.stepsPlayed() - seen; seen = h.e.stepsPlayed();
            const int want = wantedMelody (h.e.chip().outputs, s);
            if (done > 1) { before = want; ++bad; continue; }                                    // every step is longer than what we play at a time
            if (done == 1)
            {
                ++steps; const bool again = want != before || h.e.stepInStretch() == 0 || s.melodyPlays == melodyEveryStep;
                bad += struck != (again ? 1 : 0); held += again ? 0 : 1; before = want;
            }
            else bad += struck;
            bad += on != want || h.e.melodyNote() != want;
        }
        CHECK (bad == 0, "round %d: the melody plays the CV's note, one at a time (%d wrong)", round, bad);
        h.stop(); CHECK (h.e.melodyNote() < 0 && leftOn (h.r.all) == 0, "Stop ends the melody");
    }
    CHECK (notes > 2000 && held > 100, "%d notes, %d steps on which the note stayed", notes, held);

    {   // A strobe key between two steps moves the outputs at once and the melody on the next step.
        Host h; h.s.melodyOn = true; h.s.melodyFrom = 1; h.s.strobe = strobeKeyOpens; h.s.restart = restartOff; h.playTo (1.2, fixed (64));
        const int was = h.e.melodyNote(); const auto outputs = h.e.chip().outputs;
        h.block (64, { { 5, InputEvent::noteOn, 0, 36 } });
        CHECK (h.e.chip().outputs != outputs && h.e.melodyNote() == was && melodyPitch (h.e.chip().outputs, h.s) != was, "between two steps the melody waits");
        h.playTo (1.6, fixed (64)); CHECK (h.e.melodyNote() == melodyPitch (h.e.chip().outputs, h.s), "and moves on the step");
    }
    {   // Its controls while it plays: off at once; the rest from its next note.
        Host h; h.s.melodyOn = true; h.s.gatesOn = 0; h.s.lfo1.level = 0; h.s.startPattern = 0; h.s.restart = restartOff; h.playTo (0.6, fixed (64));
        CHECK (h.e.melodyNote() == 48, "an empty register is 0 V: the lowest note (%d)", h.e.melodyNote());
        auto ons = [&] { int n = 0; for (auto& e : h.r.all) n += e.kind == 'n' && e.value > 0; return n; };
        h.playTo (3.1, fixed (64)); CHECK (ons() == 1, "which lasts while nothing changes (%d)", ons());
        h.s.melodyChannel = 5; h.block (64); CHECK (ons() == 1, "another channel waits for the step"); h.playTo (3.6, fixed (64)); CHECK (ons() == 2 && h.r.all.back().channel == 5, "and plays there");
        h.s.scale = 5; h.s.melodyLowest = 4; h.playTo (4.1, fixed (64)); CHECK (h.e.melodyNote() == 72 && ons() == 3, "another scale and octave (%d)", h.e.melodyNote());
        h.block (64, { { 3, InputEvent::allNotesOff, 0, 0 } }); CHECK (h.e.melodyNote() < 0, "All Notes Off ends it"); h.playTo (4.6, fixed (64)); CHECK (h.e.melodyNote() == 72, "until the next step");
        h.s.melodyOn = false; h.block (64); CHECK (h.e.melodyNote() < 0 && leftOn (h.r.all) == 0, "switched off it ends at once");
    }
    std::printf ("melody: %d combinations of outputs, scale and range right; %d notes in %d steps, one at a time (nearest to an edge: %.4f of a note)\n", compared, notes, steps, edge);
}

static void testPresets()
{
    for (int p = 0; p < presets::kNum; ++p)
    {
        Host h; h.s = presets::make (p);
        std::vector<int> perBar (64, 0); size_t mark = 0;
        h.playTo (255.9, fixed (512));
        for (; mark < h.r.all.size(); ++mark) if (h.r.all[mark].kind == 'n' && h.r.all[mark].value > 0) ++perBar[(size_t) std::min (63.0, (double) h.r.all[mark].at * h.qps() / 4.0 + 1e-6)];
        CHECK (*std::min_element (perBar.begin(), perBar.end()) > 0, "%s plays in every one of 64 bars", presets::kNames[p]);
        h.stop(); CHECK (leftOn (h.r.all) == 0, "%s stops clean", presets::kNames[p]);
        std::mt19937 g ((unsigned) p); const Settings mine = randomSettings (g), got = presets::apply (p, mine);
        CHECK (got.scale == mine.scale && got.key == mine.key && got.keys == mine.keys && got.noteChannel == mine.noteChannel && got.melodyChannel == mine.melodyChannel && got.ccChannel == mine.ccChannel, "%s leaves the track's settings alone", presets::kNames[p]);
    }
    std::printf ("presets: %d, each plays in every one of 64 bars and stops clean\n", presets::kNum);
}

// ------------------------------------------------------------------------------------------------ 5. the CVs

static void testValues()
{
    Host h; h.s.step = step16;
    std::map<int, int> coarse, value;
    long long bad = 0, sent = 0;
    while (h.ppq < 64.0)
    {
        const size_t mark = h.r.all.size();
        h.block (256);
        std::map<int, int> perBlock;
        for (size_t i = mark; i < h.r.all.size(); ++i)
        {
            const auto& e = h.r.all[i];
            if (e.kind != 'c') continue;
            ++sent;
            bad += e.channel != 8;
            for (int k = 0; k < kCvs; ++k) { if (e.number == kCoarseCc[k]) coarse[k] = e.value; if (e.number == kFineCc[k]) { value[k] = coarse[k] * 128 + e.value; ++perBlock[k]; } }
        }
        for (auto& p : perBlock) bad += p.second > 1;
        if (h.e.stepsPlayed() > 0) for (int k = 0; k < kCvs; ++k) bad += value[k] != toFourteenBit (cvValue (h.e.chip().outputs, k));     // steps are far apart: always up to date
    }
    CHECK (bad == 0 && sent > 500, "the CC on channel 8 follow the four CVs exactly (%lld messages, %lld wrong)", sent, bad);
    while (cvValue (h.e.chip().outputs, 1) < 0.01) h.block (256);
    const size_t mark = h.r.all.size();
    h.stop(); for (int i = 0; i < 100; ++i) h.block (512);
    int cc = 0; for (size_t i = mark; i < h.r.all.size(); ++i) cc += h.r.all[i].kind == 'c'; CHECK (cc == 0, "Stop: the CVs stay where they are (%d)", cc);
    h.playing = true; h.s.cvOn[1] = false; h.r.all.clear(); h.block (4096);
    bool zero = false, others = false; for (auto& e : h.r.all) { if (e.kind == 'c' && e.number == kFineCc[1]) zero = e.value == 0; if (e.kind == 'c' && e.number == kFineCc[0]) others = true; }
    CHECK (zero && others, "an output switched off sends 0 once; Play sends the others afresh");
    h.r.all.clear(); h.playTo (h.ppq + 8.0, fixed (256)); int off = 0; for (auto& e : h.r.all) off += e.kind == 'c' && (e.number == kFineCc[1] || e.number == kCoarseCc[1]); CHECK (off == 0, "and then nothing");
    h.s.ccChannel = 11; h.r.all.clear(); h.block (256); int old = 0, neu = 0; for (auto& e : h.r.all) if (e.kind == 'c') { if (e.channel == 8) { old += e.value != 0; } else neu += e.channel == 11; }
    CHECK (old == 0 && neu >= 2, "another channel: 0 on the old one, the values on the new one");
}

// ------------------------------------------------------------------------------------------------ 6. rough treatment

static void testFuzz()
{
    std::mt19937 g (77);
    long long events = 0, notes = 0, left = 0;
    for (int round = 0; round < 300; ++round)
    {
        Host h; h.s = randomSettings (g); h.ppq = (double) (g() % 64) - 8.0;
        std::map<std::pair<int, int>, int> rx;                                  // what a synth has on: per channel and note
        std::map<std::pair<int, int>, bool> player;                             // keys down
        std::vector<InputEvent> ev;
        auto feed = [&]
        {
            for (const auto& e : h.r.all)
            {
                if (e.kind == 'n') { rx[{ e.channel, e.number }] = e.value > 0; ++notes; }
                if (e.kind == 'p')
                {
                    const auto& i = ev[(size_t) e.number];
                    if (i.type == InputEvent::noteOn) rx[{ i.channel + 1, i.note }] = 1;
                    if (i.type == InputEvent::noteOff) rx[{ i.channel + 1, i.note }] = 0;
                    if (i.type == InputEvent::allNotesOff) for (auto& k : rx) if (k.first.first == i.channel + 1) k.second = 0;
                }
            }
            h.r.all.clear();
        };
        for (int b = 0; b < 400; ++b)
        {
            const int n = (int) (g() % 10 == 0 ? g() % 3 : 1 + g() % 1500);
            ev.clear();
            std::vector<int> places;
            for (int k = (int) (g() % 4); k > 0 && n > 0; --k) places.push_back ((int) (g() % (unsigned) n));
            std::sort (places.begin(), places.end());
            for (int place : places)
            {
                const int ch = (int) (g() % 2), note = 40 + (int) (g() % 40); const bool down = player[{ ch, note }];
                InputEvent e { place, down ? InputEvent::noteOff : InputEvent::noteOn, (std::uint8_t) ch, (std::uint8_t) note };
                if (g() % 40 == 0) { e.type = InputEvent::allNotesOff; for (auto& p : player) if (p.first.first == ch) p.second = false; } else player[{ ch, note }] = ! down;
                ev.push_back (e); ++events;
            }
            if (g() % 12 == 0) { const auto keep = h.s; h.s = randomSettings (g); if (g() % 2) h.s.keys = keep.keys; h.s.noteChannel = 1 + (int) (g() % 3); }                    // often the melody's channel too
            if (g() % 30 == 0) h.playing = ! h.playing;
            if (g() % 40 == 0) h.ppq = (double) (g() % 64000) / 1000.0;
            if (g() % 50 == 0) { h.looping = ! h.looping; h.loopStart = std::floor (h.ppq); h.loopEnd = h.loopStart + (g() % 3 == 0 ? 0.05 : 2.0); }
            if (g() % 60 == 0) h.e.requestReset();
            if (g() % 70 == 0) h.e.prepare (h.sr);
            if (g() % 40 == 0) { h.r.lastOffset = 0; h.e.bypass (ev.data(), (int) ev.size(), h.r); feed(); CHECK (h.e.sounding() == 0, "bypass ends every gate"); }
            else { h.block (n, ev); feed(); }
        }
        // Let every key go, stop: nothing may be left on.
        ev.clear();
        for (auto& p : player) if (p.second) ev.push_back ({ 0, InputEvent::noteOff, (std::uint8_t) p.first.first, (std::uint8_t) p.first.second });
        h.playing = false; h.block (64, ev); feed();
        int stuck = 0; for (auto& k : rx) stuck += k.second;
        left += stuck;
        CHECK (stuck == 0 && h.e.sounding() == 0, "round %d: %d notes left on", round, stuck);
        CHECK (h.r.badOffset == 0 && h.r.badOrder == 0, "round %d: every message inside its block, in order", round);
    }
    std::printf ("stuck-note fuzz: 300 sessions, %lld keys, %lld note messages, %lld left on\n", events, notes, left);
}

// ------------------------------------------------------------------------------------------------ 7. the load

static void testCpu()
{
    using clk = std::chrono::steady_clock;
    // The busiest setting: 1/32 steps, every gate struck on every step, no restart, both LFOs, the melody, tempo 240,
    // short blocks and two keys in each.
    double worst = 0.0;
    for (int kind = 0; kind < 2; ++kind)
    {
        Host h;
        if (kind == 1) { h.s.step = step32; h.s.gateMode = gateEveryStep; h.s.restart = restartOff; h.bpm = 240.0; h.s.data2 = data2Lfo; h.s.strobe = strobeKeyFreezes; h.s.scale = 12; h.s.melodyOn = true; h.s.melodyPlays = melodyEveryStep; h.s.melodyRange = 4; }
        const std::vector<InputEvent> ev { { 0, InputEvent::noteOn, 0, 60 }, { 20, InputEvent::noteOff, 0, 60 } };
        const int n = kind == 1 ? 64 : 256;
        const double seconds = 120.0;
        const auto t0 = clk::now();
        for (long long i = 0; i < (long long) (seconds * h.sr / n); ++i) { h.block (n, kind == 1 ? ev : std::vector<InputEvent> {}); if (h.r.all.size() > 50000) h.r.all.clear(); }
        const double load = 100.0 * std::chrono::duration<double> (clk::now() - t0).count() / seconds;
        std::printf ("CPU: %s: %.4f %% of one core\n", kind == 1 ? "busiest settings, 64-sample blocks" : "defaults, 256-sample blocks", load);
        worst = std::max (worst, load);
    }
    CHECK (worst < 0.5, "the engine stays under 0.5 %% of one core (%.4f)", worst);
    // Starting far into a song without restarts: the whole way is worked out at once.
    Host h; h.s.step = step32; h.s.restart = restartOff; h.s.data2 = data2Lfo; h.ppq = 4.0 * 2000.0 + 0.3;
    const auto t0 = clk::now(); h.block (128);
    const double ms = 1000.0 * std::chrono::duration<double> (clk::now() - t0).count();
    std::printf ("CPU: starting at bar 2001 without restarts, 1/32 steps: %.3f ms once\n", ms);
    CHECK (ms < 4.0, "starting at bar 2001 takes %.3f ms", ms);
}

int main()
{
    testCircuit();
    testRegister();
    testAgainstModule();
    testSources();
    testSamePlace();
    testCycleAndJumps();
    testTempoRamp();
    testKeys();
    testPassing();
    testNotes();
    testMelody();
    testPresets();
    testValues();
    testFuzz();
    testCpu();
    if (failures == 0) std::printf ("engine tests: %lld checks passed\n", checks);
    else               std::printf ("engine tests: %lld of %lld checks FAILED\n", failures, checks);
    return failures == 0 ? 0 : 1;
}
