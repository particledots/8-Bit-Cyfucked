# Changelog

## 0.1.0 (milestone 1, waiting for the test in Logic)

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
