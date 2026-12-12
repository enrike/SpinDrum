# Decisions

Decisions taken with the owner while building SpinDrum. Shared ones go to ixi-juce-guide.
Numbers refer to the questions in `docs/ORIGINAL.md` §7.

## From the analysis of the original (2026-12-12)

- **Port scope**: the spins (objects, interaction) and the sound process are ported; the Director GUI is not.
  The UI follows ixi-juce-guide (top bar, right panel in cards, toasts, sessions…).
- **(2) Spins**: at most **10**, as in the original.
- **(3) Pitch**: semitones; adjustable range (`pitchMin` / `pitchMax`, default −24…+24) and the common pitch
  Grid (Off / Cents / Scale / Harmonic + Scale menu, same as Slicer and Lauki) instead of "Microtones".
- **(4) Speed**: a global tempo in BPM (follows the host in a DAW) and per spin the length of a turn in beats;
  Sync to the host position while its transport plays, free at the tempo otherwise (`docs/DESIGN.md` §3).
- **(5) Direction**: clockwise only.
- **(6) Volume**: in dB, as the other apps; the spin's size still shows it.
- **(7) Look**: N squares on a ring + the numeral, as the original; the numeral turns with the spin; squares
  white, flashing in the shape's colour for 100 ms on each hit; a faint 12 o'clock mark on the field.
- **(8) Snapshots**: no "displays"; sessions as in the guide.
- **(9) Bugs of the original** (`ORIGINAL.md` §6): all fixed.
- **(10) Polyphony**: hits of the same spin overlap (no retrigger cut).
- **(11) MIDI**: none for now. Keep in mind for later (MIDI out of the hits, MIDI in to create / restart spins).
- **(12) Demo sample**: only `Rided0`, extracted from the original movie, goes into the repository.

## App structure (2026-12-12)

- `docs/DESIGN.md` approved by the owner.
- **Keys**: R = Sampling (guide, as every app); S = stop the sounds of the selected spins (R in the original);
  Space = pause / resume all rotations; M removed (the pitch Grid replaces Microtones). The rest as the original.
- **Q (restart)**: on the next beat, so restarted spins start together on the beat.
