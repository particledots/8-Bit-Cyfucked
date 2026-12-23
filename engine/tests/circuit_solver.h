// A small circuit calculator for the tests: resistors, voltage sources, ideal op-amps, diodes and a PNP transistor, solved
// from the parts list alone (nodal analysis, Newton's method). It knows nothing of the engine's formulas in Circuit.h, so
// it is an independent check of them. Units: volts, kilo-ohms, milliamps.

#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace solver
{
    struct Circuit
    {
        struct Resistor { int a, b; double k; };
        struct Source { int a; double v; };             // node a held at v against ground
        struct Amp { int plus, minus, out; };           // ideal: plus = minus
        struct Diode { int anode, cathode; };
        struct Pnp { int emitter, base, collector; };
        int nodes = 1;                                  // node 0 is ground
        std::vector<Resistor> r; std::vector<Source> v; std::vector<Amp> amps; std::vector<Diode> d; std::vector<Pnp> q;

        int node() { return nodes++; }
        void res (int a, int b, double k) { r.push_back ({ a, b, k }); }
        int source (double volts) { const int n = node(); v.push_back ({ n, volts }); return n; }

        std::vector<double> solve() const
        {
            const int extra = (int) (v.size() + amps.size()), n = nodes + extra;
            std::vector<double> x ((size_t) n, 0.0);
            const bool curved = ! d.empty() || ! q.empty();
            for (int turn = 0; turn < (curved ? 4000 : 1); ++turn)
            {
                std::vector<std::vector<double>> m ((size_t) n, std::vector<double> ((size_t) n + 1, 0.0));
                auto A = [&] (int i, int j) -> double& { return m[(size_t) i][(size_t) j]; };
                auto conduct = [&] (int a, int b, double g) { A (a, a) += g; A (b, b) += g; A (a, b) -= g; A (b, a) -= g; };
                for (int i = 1; i < nodes; ++i) if (curved) A (i, i) += 1.0e-9;
                for (auto& e : r) conduct (e.a, e.b, 1.0 / e.k);
                int row = nodes;
                for (auto& e : v)    { A (e.a, row) += 1.0; A (row, e.a) += 1.0; m[(size_t) row][(size_t) n] = e.v; ++row; }
                for (auto& e : amps) { A (e.out, row) += 1.0; A (row, e.plus) += 1.0; A (row, e.minus) -= 1.0; ++row; }
                // a junction: i = Is (exp (u / Vt) - 1), Is in mA, here near a small-signal silicon part
                auto junction = [&] (int a, int c, double is, double& i, double& g)
                {
                    const double vt = 0.02585, u = std::min (0.8, x[(size_t) a] - x[(size_t) c]);
                    i = is * (std::exp (u / vt) - 1.0); g = is / vt * std::exp (u / vt) + 1.0e-12;
                };
                for (auto& e : d)
                {
                    double i, g; junction (e.anode, e.cathode, 4.0e-9, i, g);
                    const double u = x[(size_t) e.anode] - x[(size_t) e.cathode], left = i - g * u;
                    conduct (e.anode, e.cathode, g);
                    m[(size_t) e.anode][(size_t) n] -= left; m[(size_t) e.cathode][(size_t) n] += left;
                }
                for (auto& e : q)       // Ebers-Moll: forward gain 200, reverse 4
                {
                    double ie, ge, ic, gc;
                    const double is = 1.0e-11, af = 200.0 / 201.0, ar = 4.0 / 5.0;
                    junction (e.emitter, e.base, is / af, ie, ge);
                    junction (e.collector, e.base, is / ar, ic, gc);
                    const double ue = x[(size_t) e.emitter] - x[(size_t) e.base], uc = x[(size_t) e.collector] - x[(size_t) e.base];
                    // current into the emitter: ie - ar ic; into the collector: ic - af ie
                    auto stamp = [&] (int into, double kE, double kC)
                    {
                        A (into, e.emitter) += kE * ge;   A (into, e.base) -= kE * ge;
                        A (into, e.collector) += kC * gc; A (into, e.base) -= kC * gc;
                        m[(size_t) into][(size_t) n] -= kE * (ie - ge * ue) + kC * (ic - gc * uc);
                    };
                    stamp (e.emitter, 1.0, -ar); stamp (e.collector, -af, 1.0); stamp (e.base, af - 1.0, ar - 1.0);
                }
                // ground
                for (int j = 0; j <= n; ++j) A (0, j) = 0.0;
                A (0, 0) = 1.0;
                // elimination with pivoting
                for (int c = 0; c < n; ++c)
                {
                    int best = c;
                    for (int i = c + 1; i < n; ++i) if (std::fabs (A (i, c)) > std::fabs (A (best, c))) best = i;
                    std::swap (m[(size_t) c], m[(size_t) best]);
                    if (std::fabs (A (c, c)) < 1.0e-18) continue;
                    for (int i = 0; i < n; ++i)
                    {
                        if (i == c || A (i, c) == 0.0) continue;
                        const double f = A (i, c) / A (c, c);
                        for (int j = c; j <= n; ++j) A (i, j) -= f * A (c, j);
                    }
                }
                double moved = 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const double want = std::fabs (A (i, i)) < 1.0e-18 ? 0.0 : A (i, n) / A (i, i);
                    double step = want - x[(size_t) i];
                    if (curved && i < nodes) step = std::max (-0.1, std::min (0.1, step));       // small steps: always settles
                    moved = std::max (moved, i < nodes ? std::fabs (step) : 0.0);
                    x[(size_t) i] += step;
                }
                if (moved < 1.0e-10) break;
            }
            return x;
        }
    };

    // The four CV outputs, part by part from the drawing.
    inline std::vector<double> cvOutputs (unsigned outputs, double supply)
    {
        Circuit c;
        int chip[8];
        for (int i = 0; i < 8; ++i) chip[i] = c.source ((outputs >> i) & 1u ? supply : 0.0);
        int minus1[4], out1[4], minus2[4], out2[4];
        for (int i = 0; i < 4; ++i)
        {
            minus1[i] = c.node(); out1[i] = c.node(); minus2[i] = c.node(); out2[i] = c.node();
            c.amps.push_back ({ 0, minus1[i], out1[i] });
            c.amps.push_back ({ 0, minus2[i], out2[i] });
            c.res (out1[i], minus1[i], 100.0);
            c.res (out1[i], minus2[i], 100.0);
            c.res (out2[i], minus2[i], 100.0);
        }
        c.res (chip[0], minus1[0], 470.0); c.res (chip[4], minus1[0], 220.0);
        c.res (chip[1], minus1[1], 220.0); c.res (chip[5], minus1[1], 470.0);
        c.res (chip[2], minus1[2], 220.0); c.res (chip[6], minus1[2], 470.0);
        c.res (chip[3], minus1[3], 470.0); c.res (chip[7], minus1[3], 220.0);
        c.res (out1[0], minus2[1], 470.0); c.res (out1[1], minus2[2], 470.0);
        c.res (out1[2], minus2[3], 470.0); c.res (out1[3], minus2[0], 470.0);
        const auto x = c.solve();
        return { x[(size_t) out2[0]], x[(size_t) out2[1]], x[(size_t) out2[2]], x[(size_t) out2[3]] };
    }

    // The feedback circuit's output (the collector, buffered) for outputs 1 and 8.
    inline double feedbackVolts (bool one, bool eight, double supply)
    {
        Circuit c;
        const int q1 = c.source (one ? supply : 0.0), q8 = c.source (eight ? supply : 0.0);
        const int a = c.node(), b = c.node(), top = c.node(), e = c.node(), base = c.node(), col = c.node();
        c.res (q1, a, 10.0); c.res (q8, b, 10.0); c.res (top, base, 10.0); c.res (col, 0, 10.0);
        c.d.push_back ({ top, a }); c.d.push_back ({ a, e }); c.d.push_back ({ top, b }); c.d.push_back ({ b, e });
        c.q.push_back ({ e, base, col });
        return c.solve()[(size_t) col];
    }

    // Does the data detector say 1? Jack voltages; the feedback circuit's voltage reaches jack 2's 10k through 1k.
    enum Second { nothing, plugged, feedback };
    inline bool dataHigh (bool one, double volts1, Second two, double volts2, double supply)
    {
        Circuit c;
        const int plus = c.node(), minus = c.node();
        c.res (plus, 0, 100.0);
        c.res (c.source (supply), minus, 100.0); c.res (minus, 0, 10.0);
        if (one) c.res (c.source (volts1), plus, 10.0);
        if (two == plugged) c.res (c.source (volts2), plus, 10.0);
        if (two == feedback) { const int jack = c.node(); c.res (c.source (volts2), jack, 1.0); c.res (jack, plus, 10.0); }
        const auto x = c.solve();
        return x[(size_t) plus] > x[(size_t) minus];
    }
}
