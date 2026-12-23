// See include/cyf/Engine.h.

#include "cyf/Engine.h"
#include "cyf/Scales.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace cyf
{
    namespace
    {
        constexpr double kTicks = (double) kTicksPerQuarter;

        Tick floorDiv (Tick a, Tick b)
        {
            const Tick q = a / b;
            return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
        }
        Tick ceilDiv (Tick a, Tick b) { return -floorDiv (-a, b); }
        int between (int lo, int v, int hi) { return std::max (lo, std::min (hi, v)); }
    }

    // ------------------------------------------------------------------------------------------------ the menus

    Tick stepTicks (int step, Tick bar)
    {
        constexpr Tick q = kTicksPerQuarter;
        switch (step)
        {
            case step4Bars: return bar * 4;
            case step2Bars: return bar * 2;
            case stepBar:   return bar;
            case step2:     return q * 2;
            case step2T:    return q * 4 / 3;
            case step4:     return q;
            case step4T:    return q * 2 / 3;
            case step8:     return q / 2;
            case step8T:    return q / 3;
            case step16:    return q / 4;
            case step16T:   return q / 6;
            case step32:    return q / 8;
            default:        return q / 2;
        }
    }
    Tick restartTicks (int restart, Tick bar)
    {
        return restart <= restartOff || restart >= kNumRestarts ? 0 : bar * ((Tick) 1 << (restart - restart1));
    }

    int quantize (int note, int scaleMenu, int key)
    {
        note = between (0, note, 127);
        if (scaleMenu <= 0 || scaleMenu > scales::kNumScales) return note;
        const auto& s = scales::kScales[scaleMenu - 1];
        auto in = [&] (int n)
        {
            if (n < 0 || n > 127) return false;
            const int d = (n - key + 120) % 12;
            for (int i = 0; i < s.count; ++i) if (s.notes[(std::size_t) i] == d) return true;
            return false;
        };
        for (int away = 0; away < 12; ++away)
        {
            if (in (note - away)) return note - away;
            if (in (note + away)) return note + away;
        }
        return note;
    }

    int melodyPitch (unsigned outputs, const Settings& s)
    {
        const double value = cvValue (outputs & 0xFFu, between (0, s.melodyFrom, kCvs - 1));
        if (s.scale <= 0 || s.scale > scales::kNumScales)
        {
            std::array<int, kGates> notes;
            std::copy (std::begin (s.note), std::end (s.note), notes.begin());
            std::sort (notes.begin(), notes.end());
            return between (0, notes[(std::size_t) std::lround (value * (kGates - 1))], 127);
        }
        const auto& scale = scales::kScales[s.scale - 1];
        const int d = (int) std::lround (value * scale.count * between (1, s.melodyRange, 4));
        int p = 24 + 12 * between (0, s.melodyLowest, 6) + s.key + 12 * (d / scale.count) + scale.notes[(std::size_t) (d % scale.count)];
        while (p > 127) p -= 12;
        return std::max (0, p);
    }

    // ------------------------------------------------------------------------------------------------ the place in the song

    Engine::Plan Engine::planFor (const Settings& s, Tick bar)
    {
        Plan p;
        p.c = { stepTicks (s.step, bar), restartTicks (s.restart, bar), bar };
        p.start = s.startPattern;
        p.data1 = s.data1; p.data2 = s.data2; p.lfo1 = s.lfo1; p.lfo2 = s.lfo2;
        p.lfo1.steps = between (1, s.lfo1.steps, kMaxLfoSteps);
        p.lfo2.steps = between (1, s.lfo2.steps, kMaxLfoSteps);
        p.strobe = s.strobe; p.strobeSteps = between (1, s.strobeSteps, kMaxLfoSteps); p.strobeWidth = between (0, s.strobeWidth, 100);
        return p;
    }

    void Engine::fill (const Plan& p, Tables& t)
    {
        for (int i = 0; i < p.lfo1.steps; ++i)
            t.one[i] = p.data1 == data1Empty ? DataInput::open()
                                             : DataInput::jack (p.data1 == data1Keys ? 0.0 : p.lfo1.volts (0, i));
        for (int i = 0; i < p.lfo2.steps; ++i)
            t.two[i] = p.data2 == data2Lfo ? DataInput::jack (p.lfo2.volts (1, i)) : DataInput::open();
    }

    Engine::Stretch Engine::stretchAt (const Clock& c, Tick t)
    {
        if (c.restart > 0) return { floorDiv (t, c.restart) * c.restart, c.restart };
        if (t >= 0) return { 0, 0 };
        const Tick before = c.bar * 32;                       // before bar 1 (a count-in): stretches of 32 bars
        return { floorDiv (t, before) * before, before };
    }

    Tick Engine::nextStep (const Clock& c, Tick from)
    {
        const Stretch st = stretchAt (c, from);
        const Tick b = st.start + ceilDiv (from - st.start, c.step) * c.step;
        return st.length > 0 ? std::min (b, st.start + st.length) : b;
    }

    // Strobe at step n. The LFO opens at the start of each of its cycles, together with a clock; where it closes at the same
    // place as a clock, it closes first. So looking at it once per clock is exact.
    bool Engine::strobeAt (const Plan& p, Tick n, bool keyDown)
    {
        switch (p.strobe)
        {
            case strobeLfo:        return (n % p.strobeSteps) * 100 < (Tick) p.strobeWidth * p.strobeSteps;
            case strobeKeyOpens:   return keyDown;
            case strobeKeyFreezes: return ! keyDown;
            default:               return true;
        }
    }

    bool Engine::dataAt (const Plan& p, const Tables& t, Tick n, bool keyDown, bool feedback)
    {
        const bool keyed = keyDown && (p.data1 == data1Keys || p.data1 == data1LfoAndKeys);
        return isHigh (keyed ? DataInput::jack (kKeyVolts) : t.one[n % p.lfo1.steps],
                       p.data2 == data2Feedback ? DataInput::feedback (feedback) : t.two[n % p.lfo2.steps]);
    }

    // Step n of a stretch, from its start, with no key down.
    Register Engine::workOut (const Plan& p, const Tables& t, Tick n)
    {
        Register r;
        r.load (p.start);
        r.strobe = strobeAt (p, 0, false);
        const bool feedback = p.data2 == data2Feedback;
        int a = 0, b = 0;                                      // the places in the two LFOs
        for (Tick i = 1; i <= n; ++i)
        {
            if (++a == p.lfo1.steps) a = 0;
            if (++b == p.lfo2.steps) b = 0;
            if (p.strobe != strobeOpen) r.setStrobe (strobeAt (p, i, false));
            r.clock (isHigh (t.one[a], feedback ? DataInput::feedback (r.feedback()) : t.two[b]));
        }
        return r;
    }

    Register Engine::registerAt (const Settings& s, Tick bar, Tick at) const
    {
        const Plan p = planFor (s, bar);
        Tables t;
        fill (p, t);
        const Stretch st = stretchAt (p.c, at);
        return workOut (p, t, floorDiv (at - st.start, p.c.step));
    }

    // ------------------------------------------------------------------------------------------------ notes

    int Engine::offsetOf (double q, const Segment& g)
    {
        const double o = (double) g.offset + (q - g.from) / g.qps;
        if (! (o > (double) g.offset)) return std::min (g.offset, g.last);
        if (o >= (double) g.last) return g.last;
        return std::min (g.last, (int) std::lround (o));
    }

    void Engine::startNote (int gate, int offset, double off, const Settings& s, Sink& out)
    {
        startVoice (gate, quantize (s.note[gate], s.scale, s.key), s.noteChannel, offset, off, s, out);
    }

    void Engine::startMelody (int offset, const Settings& s, Sink& out)
    {
        if (s.melodyOn) startVoice (kMelodyVoice, melodyPitch (reg.outputs, s), s.melodyChannel, offset, -1.0, s, out);
    }

    void Engine::startVoice (int voice, int pitch, int wantChannel, int offset, double off, const Settings& s, Sink& out)
    {
        endNote (voice, offset, out);
        auto& v = voices[(std::size_t) voice];
        const int channel = between (1, wantChannel, 16);
        auto& count = voiceCount[channel][pitch];
        if (count > 0) out.note (offset, channel, pitch, 0);          // two voices on one note: strike it again
        ++count;
        v = { true, channel, pitch, off };
        out.note (offset, channel, pitch, between (1, s.velocity, 127));
    }

    void Engine::endNote (int voice, int offset, Sink& out)
    {
        auto& v = voices[(std::size_t) voice];
        if (! v.on) return;
        v.on = false;
        auto& count = voiceCount[v.channel][v.pitch];
        if (count > 0) --count;
        // Still wanted by another voice, or by a key passed on and held: its own end will come.
        if (count == 0 && ! passedOn[v.channel - 1][v.pitch]) out.note (offset, v.channel, v.pitch, 0);
    }

    void Engine::endAll (int offset, Sink& out)
    {
        for (int i = 0; i <= kMelodyVoice; ++i) endNote (i, offset, out);
        gatesNow = 0;
    }

    unsigned Engine::sounding() const
    {
        unsigned m = 0;
        for (int i = 0; i < kGates; ++i) if (voices[(std::size_t) i].on) m |= 1u << i;
        return m;
    }

    // The nine gates as they are now become notes. clocked: a step (else strobe moved between two steps). again: every note
    // begins anew (a restart). The melody moves on a step only.
    void Engine::sendGates (const Settings& s, int offset, double q, bool clocked, bool again, Sink& out)
    {
        const unsigned gates = reg.gates(), risen = gates & ~gatesNow, on = gates & s.gatesOn;
        gatesNow = gates;
        const bool everyStep = s.gateMode == gateEveryStep;
        for (int i = 0; i < kGates; ++i)
        {
            const auto& v = voices[(std::size_t) i];
            if (v.on && (((on >> i) & 1u) == 0 || again || (clocked && (everyStep || v.off >= 0.0)))) endNote (i, offset, out);
        }
        if (clocked)                                           // the melody's note, if this step changes it, ends with the others
        {
            const auto& m = voices[kMelodyVoice];
            if (m.on && (! s.melodyOn || again || s.melodyPlays == melodyEveryStep || m.channel != between (1, s.melodyChannel, 16) || m.pitch != melodyPitch (reg.outputs, s)))
                endNote (kMelodyVoice, offset, out);
        }
        const double off = everyStep ? q + (double) (nextStep (plan.c, stepShown + 1) - stepShown) * between (1, s.lengthPercent, 100) / 100.0 / kTicks : -1.0;
        for (int i = 0; i < kGates; ++i)
            if (((on >> i) & 1u) != 0 && ! voices[(std::size_t) i].on && (clocked || ((risen >> i) & 1u) != 0)) startNote (i, offset, off, s, out);
        if (clocked && ! voices[kMelodyVoice].on) startMelody (offset, s, out);
        considerValues (offset);
    }

    // ------------------------------------------------------------------------------------------------ keys

    bool Engine::dataKeyDown (const Settings& s) const
    {
        Keys k;
        k.bits[0] = down.bits[0] | struck.bits[0];
        k.bits[1] = down.bits[1] | struck.bits[1];
        if (s.strobeUsesKey()) k.set (between (0, s.strobeKey, 127), false);       // the strobe key is not data
        return (k.bits[0] | k.bits[1]) != 0;
    }

    void Engine::queueKey (double q, int note, bool isDown)
    {
        if (keyCount == kMaxKeyEvents)
        {
            applyKey (keyQueue[0]);
            std::move (keyQueue.begin() + 1, keyQueue.end(), keyQueue.begin());
            --keyCount;
        }
        const double t = q * kTicks;
        const Tick line = nextStep (plan.c, (Tick) std::ceil (t - kSettle));
        const double at = (double) line <= t + kSettle ? heard (line) : (t + kSettle) / kTicks;
        keyQueue[(std::size_t) keyCount++] = { at, (std::uint8_t) note, isDown };
    }

    void Engine::applyKey (const KeyEvent& e)
    {
        down.set (e.note, e.down);
        if (e.down) struck.set (e.note, true);
    }

    // heldToo false (the cycle comes round): keys held stay held, and keys on the cycle's first step count for it.
    void Engine::forgetKeys (bool heldToo)
    {
        struck.clear();
        keysOnRestart = keyCount > 0 && ! heldToo;
        for (int i = 0; i < keyCount; ++i) applyKey (keyQueue[(std::size_t) i]);
        keyCount = 0;
        if (heldToo) { down.clear(); struck.clear(); }
    }

    // ------------------------------------------------------------------------------------------------ a step

    void Engine::considerValues (int offset)
    {
        for (int i = 0; i < kCvs; ++i)
            stream.consider (i, absSample + offset, offset, toFourteenBit (cvValue (reg.outputs, i)), false);
    }

    void Engine::playStep (const Settings& s, Tick at, int offset, Sink& out)
    {
        const Stretch st = stretchAt (plan.c, at);
        const Tick n = (at - st.start) / plan.c.step;
        const bool strobe = strobeAt (plan, n, down.has (between (0, s.strobeKey, 127)));
        if (n == 0)
        {
            reg.load (plan.start);                             // a restart
            reg.strobe = strobe;
            if (! keysOnRestart) struck.clear();               // a key on the restart itself counts for the first clock after it
        }
        else
        {
            if (! stateValid || st.start != curStretch || n != curN + 1) reg = workOut (plan, tables, n - 1);
            reg.setStrobe (strobe);                            // strobe and keys first, then the clock
            reg.clock (dataAt (plan, tables, n, dataKeyDown (s), reg.feedback()));
            struck.clear();
        }
        keysOnRestart = false;
        stateValid = true;
        curStretch = st.start;
        curN = n;
        stepShown = at;
        ++stepCount;
        sendGates (s, offset, heard (at), true, n == 0, out);
    }

    // Start, a jump, or the cycle coming round: the register at this place. In Held the notes that would be sounding here
    // start now, unless the next step is about to arrive; so does the melody's, in either mode.
    void Engine::jumpTo (const Settings& s, double q, const Segment& g, Sink& out)
    {
        const double t = q * kTicks - kSettle;
        const Tick next = nextStep (plan.c, (Tick) std::ceil (t - kStartTicks));
        lastTick = next - 1;
        stateValid = false;
        gatesNow = 0;
        if ((double) next <= t + kStartTicks) return;                 // on a step: it plays by itself

        const Tick here = std::min ((Tick) std::floor (t), next - 1);
        const Stretch st = stretchAt (plan.c, here);
        const Tick n = (here - st.start) / plan.c.step;
        reg = workOut (plan, tables, n);
        stateValid = true;
        curStretch = st.start;
        curN = n;
        stepShown = st.start + n * plan.c.step;
        ++stepCount;
        const bool room = (double) next - t >= (double) kChaseRoom;
        if (s.gateMode == gateHeld && room) sendGates (s, offsetOf (q, g), q, true, false, out);
        else
        {
            gatesNow = reg.gates();
            if (room) startMelody (offsetOf (q, g), s, out);
            considerValues (offsetOf (q, g));
        }
    }

    // ------------------------------------------------------------------------------------------------ incoming messages

    void Engine::takeEvent (const InputEvent& e, int index, double q, bool useKeys, int keysMode, Sink& out)
    {
        const int ch = e.channel & 15, note = e.note & 127;
        switch (e.type)
        {
            case InputEvent::noteOn:
                if (useKeys && keysMode != keysPass) queueKey (q, note, true);
                if (keysMode == keysUse) return;
                passedOn[ch][note] = true;
                break;
            case InputEvent::noteOff:
                if (useKeys) queueKey (q, note, false);
                if (passedOn[ch][note]) passedOn[ch][note] = false;           // its note-on went on, so does this
                else if (keysMode == keysUse || voiceCount[ch + 1][note] > 0) return;
                break;
            case InputEvent::allNotesOff:
                endAll (e.offset, out);
                gatesNow = reg.gates();                                       // they sound again when they next rise or step
                forgetKeys (true);
                for (auto& p : passedOn[ch]) p = false;
                break;
            case InputEvent::other: break;
        }
        out.pass (index);
    }

    // ------------------------------------------------------------------------------------------------ a stretch of a block

    void Engine::render (const Settings& s, const Segment& g, const InputEvent* events, int numEvents, int upTo, Sink& out)
    {
        constexpr double kNever = 1.0e300, kSame = 1.0e-9;
        for (int guard = 0; guard < 100000; ++guard)
        {
            const Tick next = nextStep (plan.c, std::max (lastTick + 1, (Tick) std::ceil ((g.from - kJumpTolerance) * kTicks - kSettle)));
            const double stepAt = heard (next) < g.to - kSame ? heard (next) : kNever;
            const double keyAt = keyCount > 0 && keyQueue[0].at < g.to - kSame ? keyQueue[0].at : kNever;

            int ending = -1;
            double endAt = kNever;
            for (int i = 0; i < kGates; ++i)
            {
                const auto& v = voices[(std::size_t) i];
                if (v.on && v.off >= 0.0 && v.off < g.to - kSame && v.off < endAt) { ending = i; endAt = v.off; }
            }
            const double first = std::min (stepAt, std::min (keyAt, endAt));
            const int firstOffset = first < kNever ? offsetOf (std::max (first, g.from), g) : INT_MAX;

            if (eventIndex < numEvents && events[eventIndex].offset < upTo && events[eventIndex].offset <= firstOffset)
            {
                const auto& e = events[eventIndex];
                takeEvent (e, eventIndex, g.from + (e.offset - g.offset) * g.qps, true, s.keys, out);
                ++eventIndex;
            }
            else if (first >= kNever) break;
            else if (endAt <= first + kSame) endNote (ending, firstOffset, out);
            else if (keyAt <= first + kSame)
            {
                // Every key of this instant; then, unless a step comes with it, what strobe makes of them.
                if (stepAt <= keyAt + kSame && next == stretchAt (plan.c, next).start && ! keysOnRestart)
                {
                    struck.clear();
                    keysOnRestart = true;
                }
                int taken = 0;
                while (taken < keyCount && keyQueue[(std::size_t) taken].at <= keyAt + kSame) applyKey (keyQueue[(std::size_t) taken++]);
                std::move (keyQueue.begin() + taken, keyQueue.begin() + keyCount, keyQueue.begin());
                keyCount -= taken;
                if (stateValid && s.strobeUsesKey() && plan.strobe == s.strobe && stepAt > keyAt + kSame)
                {
                    const bool open = strobeAt (plan, curN, down.has (between (0, s.strobeKey, 127)));
                    if (open != reg.strobe)
                    {
                        reg.setStrobe (open);
                        if (open) sendGates (s, firstOffset, keyAt, false, false, out);
                    }
                }
            }
            else
            {
                playStep (s, next, firstOffset, out);
                lastTick = next;
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ a block

    Engine::Engine()
    {
        for (int i = 0; i < kCvs; ++i) stream.setLane (i, kCoarseCc[i], kFineCc[i]);
        stream.prepare (rate);
        fill (plan, tables);
    }

    void Engine::prepare (double sampleRate)
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        stream.prepare (rate);
        resetPending = true;
    }

    void Engine::bypass (const InputEvent* events, int numEvents, Sink& out)
    {
        endAll (0, out);
        forgetKeys (true);
        isRunning = false;
        resetPending = false;
        overshoot = -1.0;
        for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, 0.0, false, keysPass, out);
    }

    void Engine::process (const Settings& s, const Block& b, const InputEvent* events, int numEvents, Sink& out)
    {
        eventIndex = 0;
        if (b.numSamples <= 0)                                 // no room for a step; messages still go through
        {
            for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, expected, isRunning, s.keys, out);
            return;
        }

        // Switches that act at once
        for (int i = 0; i < kGates; ++i)
            if (((s.gatesOn >> i) & 1u) == 0) endNote (i, 0, out);
        if (! s.melodyOn) endNote (kMelodyVoice, 0, out);
        const int wantChannel = between (1, s.ccChannel, 16);
        if (wantChannel != ccChannel)
        {
            stream.moveChannel (ccChannel, 0, out);
            ccChannel = wantChannel;
        }
        for (int i = 0; i < kCvs; ++i) stream.setEnabled (i, s.cvOn[i], absSample, 0);

        const bool run = b.playing && b.havePosition && b.sampleRate > 0.0 && std::isfinite (b.ppq) && std::fabs (b.ppq) < 1.0e6;
        if (resetPending || (! run && isRunning))
        {
            endAll (0, out);
            forgetKeys (true);
            isRunning = false;
            resetPending = false;
        }
        if (! run)
        {
            overshoot = -1.0;
            for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, 0.0, false, s.keys, out);
            stream.flush (ccChannel, out);
            absSample += b.numSamples;
            return;
        }

        const int unit = between (1, b.beatUnit, 64), beats = between (1, b.beats, 99);
        const Tick bar = std::max ((Tick) 75, (Tick) kTicksPerQuarter * 4 * beats / unit);
        const Plan now = planFor (s, bar);
        if (! (now == plan))                                   // the next step is worked out afresh
        {
            plan = now;
            fill (plan, tables);
            stateValid = false;
        }

        const double bpm = std::isfinite (b.bpm) && b.bpm > 0.0 ? std::min (b.bpm, 2000.0) : 120.0;
        const double qps = bpm / 60.0 / b.sampleRate;
        const int last = b.numSamples - 1;
        const bool loop = b.looping && std::isfinite (b.loopStart) && std::isfinite (b.loopEnd) && b.loopEnd > b.loopStart + kJumpTolerance;
        Segment g { b.ppq, b.ppq + b.numSamples * qps, qps, 0, last };

        if (! isRunning)
        {
            isRunning = true;
            stream.flush (ccChannel, out);                     // an output just switched off still sends its 0
            stream.forget();                                   // every value is sent afresh
            jumpTo (s, b.ppq, g, out);
        }
        else if (std::fabs (b.ppq - expected) > kJumpTolerance + std::fabs (qps - previousQps) * previousSamples)
        {
            const bool cameRound = loop && std::fabs (b.ppq - b.loopStart) <= kJumpTolerance && expected >= b.loopEnd - kJumpTolerance;
            const bool alreadyRound = loop && overshoot >= 0.0 && b.ppq >= b.loopStart - kJumpTolerance
                                      && b.ppq <= b.loopStart + overshoot + kJumpTolerance;
            if (! alreadyRound)                                // else: the last block already played past the cycle end
            {
                endAll (0, out);
                forgetKeys (! cameRound);                      // a key held while the cycle comes round is still held
                jumpTo (s, cameRound ? std::min (b.ppq, b.loopStart) : b.ppq, g, out);
            }
        }
        previousQps = qps;
        previousSamples = b.numSamples;
        if (stateValid) considerValues (0);                    // whatever could not be sent yet; not before the first step

        // A block that runs over the cycle end continues from the cycle start (several times for a tiny cycle).
        bool wrapped = false;
        for (int turns = 0; loop && turns < 64 && g.from < b.loopEnd - 1.0e-9 && g.to > b.loopEnd + 1.0e-9; ++turns)
        {
            const double over = g.to - b.loopEnd;
            const int at = offsetOf (b.loopEnd, g);
            Segment before = g;
            before.to = b.loopEnd;
            render (s, before, events, numEvents, at, out);
            endAll (at, out);
            forgetKeys (false);
            g = { b.loopStart, b.loopStart + over, qps, at, last };
            jumpTo (s, b.loopStart, g, out);
            wrapped = true;
        }
        render (s, g, events, numEvents, INT_MAX, out);
        expected = g.to;
        overshoot = wrapped ? g.to - b.loopStart : -1.0;
        stream.flush (ccChannel, out);
        absSample += b.numSamples;
    }
}
