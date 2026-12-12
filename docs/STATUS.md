# Status (handoff between Claude sessions)

Updated at the end of each session. Read it after CLAUDE.md, docs/DECISIONS.md and docs/ORIGINAL.md.

## Where things are (2026-12-12)

- New app: port of SpinDrum (ixi software, Macromedia Director 8.5, 2003, "public beta 0.9") to JUCE,
  following https://github.com/enrike/ixi-juce-guide. Target version v0.1.0.
- Branch `original-analysis`: `docs/ORIGINAL.md`, the analysis of the original (objects, sound process,
  handlers, Director limitations, bugs, questions). The owner answered §7 (see `docs/DECISIONS.md`).
- `docs/DESIGN.md`: proposed app structure. **Waiting for the owner's approval**, and for the open points:
  speed / tempo / sync (§3), keys R / S / Space (§5).
- The original files (`spinDrum9.dir`) are not in the repo (owner rule: ask first). They were decompiled with
  ProjectorRays (built from source in the session); the Lingo source with comments is also inside the movie.

## Pending

- Owner approval of docs/DESIGN.md, then v0.1.0 in the order of DESIGN.md §8.
- Extract `Rided0` from the original movie (sound cast) as the demo sample.
- Later (owner: "could be interesting"): MIDI out of the hits / MIDI in.
