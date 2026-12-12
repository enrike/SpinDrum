# Decisions

Decisions taken with the owner while building SpinDrum. Shared ones go to ixi-juce-guide.
Numbers refer to the questions in `docs/ORIGINAL.md` §7.

## From the analysis of the original (2026-12-12)

- **Port scope**: the spins (objects, interaction) and the sound process are ported; the Director GUI is not.
  The UI follows ixi-juce-guide (top bar, right panel in cards, toasts, sessions…).
- **(2) Spins**: at most **10**, as in the original.
- **(3) Pitch**: semitones; adjustable range (`pitchMin` / `pitchMax`, default −24…+24) and the common pitch
  Grid (Off / Cents / Scale / Harmonic + Scale menu, same as Slicer and Lauki) instead of "Microtones".
- **(4) Speed**: in BPM. Exact meaning and host sync still to be agreed (see `docs/DESIGN.md`).
- **(5) Direction**: clockwise only.
- **(6) Volume**: in dB, as the other apps; the spin's size still shows it.
- **(7) Look**: N squares on a ring + the numeral, as the original; the numeral turns with the spin; squares
  white, flashing in the shape's colour for 100 ms on each hit; a faint 12 o'clock mark on the field.
- **(8) Snapshots**: no "displays"; sessions as in the guide.
- **(9) Bugs of the original** (`ORIGINAL.md` §6): all fixed.
- **(10) Polyphony**: hits of the same spin overlap (no retrigger cut).
- **(11) MIDI**: none for now. Keep in mind for later (MIDI out of the hits, MIDI in to create / restart spins).
- **(12) Demo sample**: only `Rided0`, extracted from the original movie, goes into the repository.
