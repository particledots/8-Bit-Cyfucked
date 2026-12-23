# Changelog

## 0.4.0 (finished 2026-12-23)

- Tested in Logic on the Intel Mac: everything works, no issues. The test list covered install; with Solo Line, the panel's note changing
  with the melody heard, in Line and in Rotary; a dash on Stop; and the Note line dimming with the melody off.
- Automatic checks (GitHub run 51339337685), none failed: engine test 339,987 checks (Linux, Intel Mac, Apple Silicon), mapper test
  152, the plugin-layer check; auval passed on macOS 15 (Intel) and macOS 26 (Apple Silicon); pluginval passed at strictness 5 (AU
  and VST3 on Intel, AU on Apple Silicon); universal binary. The Apple Silicon job ran on its third attempt: GitHub had no runner for
  the first two.
- **The melody's note, live on the panel**: at the top of the Melody box, with a blue lamp, in both views. A dash when stopped or
  bypassed; dimmed while the melody is off.
- No change to the engine, the control list or the mapper.
- The check compares the panel's note with the melody's MIDI, block by block, in both views.

## 0.3.0 (finished 2026-12-22)

- Tested in Logic on the Intel Mac: works. The test list covered install; the Line view on opening; Rotary while playing, with the
  lamps moving clockwise from the top and no break in the music; a note knob and a Send lamp changed in Rotary and showing in Line;
  Zoom at 75% and at the usual size; and a saved project reopening in Rotary with both changes.
- Automatic checks (GitHub run 51252866102), none failed: engine test 339,987 checks (Linux, Intel Mac, Apple Silicon), mapper test
  152, the plugin-layer check; auval passed on macOS 15 (Intel) and macOS 26 (Apple Silicon); pluginval passed at strictness 5 (AU
  and VST3 on Intel, AU on Apple Silicon); universal binary.
- **The Rotary view**: a second view of the register, chosen with the lamps Line and Rotary. Eight stage lamps in a ring, the
  serial lamp in the middle, each gate's knob, Send and Playing around it. Saved with the project; projects from before open in Line.
- No change to the engine, the control list or the mapper. The Line view looks as in 0.2.0, apart from the two new lamps.
- The check now runs the layout, texts, controls, live parts and drawing cost in both views.

## 0.2.0 (milestone 2, finished 2026-12-22)

- Tested in Logic on the Intel Mac: a 0.1.0 project sounds as before; all presets good; Lowest and Range move and widen the melody; a preset
  leaves Scale and Key alone; a changed control comes back with a saved project. "When it changes" and "On every step" could not be told
  apart by ear in Solo Line, where they differ on 12 to 36 of 256 steps; that difference is confirmed by the automatic tests only.
- Automatic checks (GitHub run 51223711903), none failed: engine test 339,987 checks (Linux, Intel Mac, Apple Silicon), about 1.6 million
  messages identical to 0.1.0, mapper test 152, plugin-layer check 975; auval passed on macOS 15 (Intel) and macOS 26 (Apple Silicon);
  pluginval passed at strictness 5 (AU and VST3 on Intel, AU on Apple Silicon); universal binary.

- **The melody**: one more voice; on every step the chosen CV picks a note of the scale (Lowest, Range), or one of the nine gate notes with
  Scale Off. When it changes or on every step, on its own channel (2).
- **Presets**: Init and twelve. They never change Scale, Key, the channels, the CV switches or Keys; opening a project never loads one.
- Songs made with 0.1.0 sound the same: checked message by message against a frozen copy of the 0.1.0 engine. The control list and the
  mapper are unchanged.
- The milestone labels are gone from the panel. The melody's settings are dimmed while it is off, Lowest and Range also with Scale Off.

## 0.1.0 (milestone 1, finished 2026-12-22)

- Tested in Logic on both Macs (M4 Mac mini and Intel Mac): works, no issues. The test list covered install, notes on the first Play with
  nothing touched, Stop and the same notes again from bar 1, and zoom and settings coming back with a saved project; on the Intel Mac also
  strobe by LFO, keys as data, Scale and Every step, and the mapper moving a filter cutoff.
- Automatic checks (GitHub run 51216874574), none failed: engine test 220,194 checks (Linux, Intel Mac, Apple Silicon), mapper test 152,
  plugin-layer check 591; auval passed on macOS 15 (Intel) and macOS 26 (Apple Silicon); pluginval passed at strictness 5 (AU and VST3);
  universal binary.

- First build. AU MIDI effect (type `aumi`) and VST3, no audio buses, no latency. Codes `Cphr` / `Pdot`.
- **The circuit** of the module's published drawing: the mixed data detector, the CD4094 with strobe, the XOR feedback, nine gates
  and the four CVs with the ring between them. Checked against a separate calculation from the parts list.
- **The sources**: an LFO on each data input (six shapes, 1 to 64 steps, level, offset), your keys, and strobe by LFO or by a key.
- **Notes**: nine, each with its own pitch and switch; Scale and Key; Held or Every step. No stuck notes.
- **CC**: the four CVs as 14-bit CC on channel 8, and the 8-Bit Cyfucked Mapper for Scripter.
- **The same place plays the same notes**: Restart, the start pattern, and everything worked out from the last restart.
- **The panel** as approved in the draft (2026-12-22), in the look of Anamnesis 0.3.1.
- **The complete control list for both milestones** (54 controls), stored in `check/golden/layout-0.1.0.txt`. Preset and Melody are
  reserved and do nothing yet.
