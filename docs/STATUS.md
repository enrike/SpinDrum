# Status (handoff between Claude sessions)

Updated at the end of each session. Read it after CLAUDE.md, docs/DECISIONS.md and docs/ORIGINAL.md.

## Where things are (2026-12-12)

- New app: port of SpinDrum (ixi software, Macromedia Director 8.5, 2003, "public beta 0.9") to JUCE,
  following https://github.com/enrike/ixi-juce-guide. Target version v0.1.0.
- Branch `original-analysis`: `docs/ORIGINAL.md`, the analysis of the original (objects, sound process,
  handlers, Director limitations, bugs, questions). **Waiting for the owner to confirm it and answer the
  questions in §7.** Then: propose the app structure (before writing code).
- The original files (`spinDrum9.dir`) are not in the repo (owner rule: ask first). They were decompiled with
  ProjectorRays (built from source in the session); the Lingo source with comments is also inside the movie.

## Pending

- Owner answers to docs/ORIGINAL.md §7.
- App structure proposal, then the JUCE project from the guide's templates.
