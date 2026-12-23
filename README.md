# 8-Bit Cyfucked

An original AU MIDI effect for Logic Pro: an eight-stage shift register that plays nine notes and moves four CVs. Inspired by the
Nonlinearcircuits 8 Bit Cipher. It is not a copy, contains no Nonlinearcircuits artwork, and is not affiliated with
Nonlinearcircuits. The module has no firmware; its published build guide was used to understand how it behaves.

In Logic: a MIDI FX slot of a Software Instrument track, **Audio Units > particledots > 8-Bit Cyfucked**.

Status: **version 0.4.0 (the melody's note on the panel), finished.** Tested in Logic on 2026-12-23 on the Intel Mac: everything works, no issues. 0.3.0 (the Rotary view) was tested in Logic on 2026-12-22 on the Intel Mac: works. 0.2.0 (milestone 2) was tested in Logic on 2026-12-22 on the Intel Mac: no faults found. The two Plays
settings of the melody could not be told apart by ear in Solo Line, where they differ on few steps (see "The melody"); that difference is
confirmed by the automatic tests only. 0.1.0 (milestone 1) was tested the same day on both Macs (M4 Mac mini and Intel Mac): no issues.

## What it does

Put it above an instrument and press Play. On every step a new 1 or 0 goes into stage 1 and everything already there moves one stage
on. A stage that is on holds its note. Four values that follow the stages go out as MIDI CC, which a Scripter mapper moves onto any
knob on the same track. It runs only while Logic plays.

## The controls

| Control | What it does |
|---|---|
| Step | How long a step is: 4 bars to 1/32, triplets included. |
| Restart | Every 1 to 32 bars the register begins again from the start pattern, and all LFOs from their beginning. Off: only at bar 1. |
| Start pattern | The eight stages at every restart. Click the lamps. |
| Data 1: Source | *LFO*, *Keys*, *LFO + keys* (a held key takes the LFO's place), *Empty*. A held key is 5 V, otherwise 0 V. |
| Data 2: Source | *Feedback* (as the module with nothing plugged in), *LFO*, *Feedback cut*. |
| Shape, Length | Sine, Triangle, Saw up, Saw down, Square, Random; one cycle is 1 to 64 steps. Random is a fixed series of voltages, one per step. |
| Level, Offset | 100% is 5 V up and down; Offset moves it by up to 5 V. |
| Strobe: Source | *Always open*; *LFO* (open for part of each cycle: Length, Open); *Key opens*; *Key freezes* (one chosen key, which then is not data). Shut, the notes and CVs hold while the stages move on underneath. |
| Keys | *Used only* (your notes are not heard themselves), *Used and heard*, *Only heard*. |
| Note 1 to 8, Serial | Each gate's note. The name under the knob is the note really played. |
| Send | Switches a gate's note off or on. |
| Scale, Key | Off, or the 28 scales of the other particledots plugins: each note goes to the nearest one of the scale (halfway: the lower). |
| Gate | *Held*: a note lasts as long as its gate is high, as on the module. *Every step*: every high gate is struck on every step; Length sets how long. |
| Velocity, Channel | For all notes. Drag the number. |
| CV 1 to 4 | Each with its switch and a scope of the last 13 steps. CC channel: drag the number. |
| Melody: On | One more voice, picked by a CV (see below). Everything else in Melody is dimmed while it is off. |
| From, Ch | Which CV picks its note; its own MIDI channel (2). |
| Plays | *When it changes*: a note lasts until the CV picks another. *On every step*: struck on every step. |
| Lowest, Range | With a Scale: the Key in the lowest octave, and 1 to 4 octaves above it. Dimmed with Scale Off. |
| Preset | Init and twelve presets (see below). Choosing the one shown loads it again. |
| Zoom | 75% to 200%, saved with the project. |

## Line and Rotary

Two lamps at the top right choose how the register is shown. **Line** is the eight stages in a row, with the gates under them.
**Rotary** is the eight stage lamps in a ring, stage 1 at the top and then clockwise, with the serial lamp in the middle, as the
module has its lamps. Each stage's note knob stands out from its lamp: the lamp left of the knob is Send, the small one under
the note name is Playing. The serial note is in the top right corner. XOR and strobe stand to the right of the ring.

The view is saved with the project, like the zoom; it is not a control and cannot be automated. New instances and projects from
before 0.3.0 open in Line. Nothing about the sound, the controls or the mapper changes.

The module's panel prints no stage numbers. The order comes from the board drawing on page 4 of the build guide, taken as seen
from behind (its sockets are mirrored against the front panel), which runs clockwise from the front.

## The melody

On every step the chosen CV picks one note:

- **With a Scale** 0 V is the Key in the Lowest octave, the CV's most (9.7 V) is Range octaves above it, and the notes of the scale lie
  evenly between.
- **With Scale Off** it picks from the nine gate notes, sorted from low to high: 0 V the lowest, 9.7 V the highest. All nine count,
  also those whose Send is off.

Its note lasts until its next note. It moves on steps only: when a strobe key moves the outputs between two steps, the melody follows on the
next step. It begins anew at a restart, like the gates, so every stretch repeats exactly. The panel shows the note it is holding at the top of the Melody box, with a lamp, in both views; a dash when it holds none.
There are no rests: an empty register is 0 V,
the lowest note. It uses Velocity; Gate and Length are for the gates.

The two Plays settings differ only on steps where the CV picks the same note again. In Solo Line with a seven-note scale that is 12 to 36
of 256 steps, so they sound nearly alike there. With an empty register it is plain: one long note, or the same note on every step. A CV whose switch is off still picks notes: the switch is for its CC.

## The presets

They set the clock, sources, start pattern, notes, Send, gate, length, velocity and the melody. They never change Scale, Key, the three
MIDI channels, the CV switches, Keys or Zoom. Opening a project never loads one: it opens as it was saved.

| Preset | What it is |
|---|---|
| Init | Every default (except what presets leave alone). |
| Slow Drift | Half notes that overlap for bars. |
| Pluck Code | Short sixteenths from three gates. |
| Bass Cipher | One low line, picked by CV 1 (melody only). |
| Strobe Gates | Sixteenths that move for one beat and hold for the next. |
| Nine Drums | General MIDI drum notes, for a drum kit. |
| Long Loop | The feedback alone: 63 steps before it repeats, never restarted. |
| Two Waves | Two LFOs of 10 and 8 steps in eighth triplets, no feedback. |
| Frozen Chords | One held chord a bar while the stages run on underneath. |
| Glass Steps | High short notes and a melody from CV 2 among them. |
| Half Open | Two bars of movement, then two bars held. |
| Random Walk | A fixed row of 64 random voltages against the feedback. |
| Solo Line | Only the melody, from CV 3. |

## The same place plays the same notes

- The register at any place is worked out from the last restart: the start pattern, then one step after another. So any start, jump or
  cycle lands on the same notes, at any buffer size. Changing a clock, data or strobe setting while playing works it out afresh from
  the next step.
- Keys act on the steps that follow them, until the next restart. If you start playing between two restarts, keys recorded earlier in
  that stretch have not been heard, so that stretch can differ until the next restart.
- A key exactly on a step counts for that step. To make that safe against a sample of rounding in Logic, every step comes 1/960 of a
  quarter note after its line (half a millisecond at 120 bpm).
- In Held, starting in the middle of a step starts the notes that would be sounding there.
- Bars are counted in the time signature at the playhead, as if the whole song were in it.

## Notes and other MIDI

- Every note-on is remembered with its channel and pitch and ended from that record. Changing a note, the scale, the channel or the
  velocity acts from each gate's next note; switching a gate off ends its note at once.
- A gate that stays high is one note, struck again only at a restart. Two gates on the same note: the second strikes it again; it ends
  when both are low.
- Stop, a jump, the end of the cycle, a restart, bypass, a reset and All Notes Off end every note the plugin has on.
- Everything that is not a key passes through unchanged, at its own sample. No latency.

## The four CVs in Logic

| | CV 1 | CV 2 | CV 3 | CV 4 |
|---|---|---|---|---|
| coarse CC + fine CC | 20 + 52 | 21 + 53 | 22 + 54 | 23 + 55 |

On MIDI channel 8, which no other particledots plugin uses. 0 to 100% is the module's 0 to 9.7 V. A value is sent when it has moved by
0.2% or after 100 ms, at most once per audio block, and stays where it is on Stop. An output switched off sends 0 once.

The **8-Bit Cyfucked Mapper** (a Scripter script, in the download as `8-Bit Cyfucked Mapper (paste into Scripter).txt`, source in
`tools/mapper/`) sits in a MIDI FX slot below. It has 8 lanes: a Source, a Target (*Learn plug-in parameter*), Min % and Max %.
`INSTALL.txt` has the steps. Two particledots plugins on one track must be set to different CC channels.

## From the module to the plugin

| Module | Plugin |
|---|---|
| Clock input | Logic's tempo and song position, Step |
| Data input 1 | Data 1: LFO, your keys, both, or empty |
| Data input 2 | Data 2: the feedback, an LFO, or the feedback cut |
| Strobe (sync) input | Strobe: always open, LFO, or a key |
| 9 gate outputs | 9 notes |
| CV1 to CV4 | CV 1 to 4 |

**From the build guide** (the circuit drawing on its page 3), all in `engine/include/cyf/Circuit.h`:

- Each input has a detector that trips at 1.2 V. With nothing plugged in, clock is low and strobe is high.
- The two data inputs share one detector: their voltages are mixed. Against the feedback, Data 1 makes a 1 above +2.2 V and a 0 below
  -2.1 V; in between the feedback decides. The dashed lines in the picture of the LFO show these places.
- Strobe holds the eight outputs, not the stages. The serial output (stage 8 itself) is never held.
- The feedback is high when outputs 1 and 8 differ.
- CV1 is stages 1 (2.6 V) and 5 (5.5 V), CV2 2 (5.5) and 6 (2.6), CV3 3 (5.5) and 7 (2.6), CV4 4 (2.6) and 8 (5.5). Each also gets 21%
  of the one before it, in a ring: CV1 gets CV4's.

**Where the guide's text and the drawing differ, the drawing counts:** the text gives the CVs as a chain, the drawing closes the ring; the
text says the feedback alone keeps the patterns going, but from an empty register it cannot start.

**What the drawing does not settle, and this version's choice:** the supply is taken as 12 V. The ninth gate has no drawn wire, only a note
naming the serial output (pin 9 of the CD4094). The feedback transistor's symbol points the wrong way for the part in the parts list; the
part in the list is used, the only one that works there.

**This version's own, not the module's:** Restart and the start pattern; the LFOs (the clock looks at the middle of each step); keys as 5 V;
a short key between two steps waits for the next one; notes, scales, Every step; the melody.

## Left out

- Pitch Snap: every gate plays a whole note, so it would have nothing to do.
- Clocking by incoming notes, swing, glide, and the analogue circuit's fine timing.

## Later (ideas, not built unless asked)

- Nothing at present.

## The panel

The "gold sections" look of Anamnesis 0.3.1 (`Style.h` copied; only the panel's size and the title's text and place differ), 1040 x 744
units. Blue lamps are the only colour and mean "on" or "chosen". Gold flow lines show how it works: the two data inputs, mixed, go into
stage 1; outputs 1 and 8 go through the XOR to Data 2; each gate goes to its note; the register feeds the CVs, and each CV the next. The
fixed artwork is drawn once into a stored picture; 30 times a second each live part looks at the plugin and redraws itself only if it
changed.

## Folders

| Folder | What it is |
|---|---|
| `engine/` | The engine, plain C++: `Circuit.h` (the module, new), `Engine` (song position, keys, notes, CVs, melody; adapted from CELLOMATA 1015), `Presets.h` (new presets, built like CELLOMATA 1015's), `Scales.h` (from COMPLICATOR), `CcStream` (from Func Tione, unchanged except the namespace). |
| `plugin/` | What Logic sees, the control list (`Parameters`) and the panel (`PluginEditor`, `Controls`, `Style`; fonts with their licences). |
| `check/` | `CyfCheck`: tests the plugin layer without a host; `golden/` holds the control list and a saved state of each version. |
| `tools/` | The mapper, the shared installer, `INSTALL.txt`. |

## Checks run on every push (each one can turn the build red)

- **Engine test** (Linux, Apple Silicon and Intel): the four CVs for all 256 states, the feedback and 14,000 data voltages against a separate
  circuit calculation made from the parts list (`engine/tests/circuit_solver.h`); the running engine, clock by clock, against a second copy
  of the module built from that calculation and the CD4094's data sheet; the feedback's 63-step loops; the same place plays the same notes for
  260 random settings from 780 random starts, at four block sizes and three sample rates; cycles, jumps, tempo changes; keys on the grid with
  rounding either way; strobe by key; the melody's note for 118,784 combinations against the parts list, and note by note while it plays; every
  preset plays in every one of 64 bars; passing through; Held, Every step, shared notes; the CC values; a stuck-note fuzz; CPU (limit 0.5% of
  one core at the busiest settings).
- **Unchanged test**: the engine of today with the melody off against a frozen copy of the 0.1.0 engine (`engine/tests/frozen-0.1.0/`, never
  edited): 2000 sessions of random settings, keys, jumps and cycles; every message must be identical.
- **Mapper test**: the real script on the engine's real stream, also chained with the Func Tione, Ogdoad and CELLOMATA mappers in every order.
- **Plugin-layer check**: golden control list and a saved state of every version; every control is heard; each preset sets what it should and
  leaves the rest alone, and opening a project never loads one; the MIDI path byte for byte; every control automated at once with stops, jumps, resets and bypass; the panel at five zooms (title in the
  drawn pixels, every text and menu entry fits, nothing touches or overlaps, every control moves only its own parameter, what does nothing is
  dimmed); the live parts against what the plugin really does; drawing cost. Pictures: artifact **8BitCyfucked-panel-pictures**.
- **macOS build**: universal, macOS 11 or newer, ad-hoc signed; `auval -v aumi Cphr Pdot` on Apple Silicon and on Intel; pluginval at strictness 5
  (AU and VST3); the name as macOS reads it; the package.

## Fixed names

Plugin code `Cphr`, manufacturer `Pdot`, bundle id `com.particledots.eightbitcyfucked`, AU type `aumi`, bundle `EightBitCyfucked`. The 54
controls (ids, order, ranges, menu lists) are in `check/golden/` (one list per version, so far identical) and never change; new ones are only added at the end.
