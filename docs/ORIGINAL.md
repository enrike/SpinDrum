# SpinDrum (2003, Macromedia Director) — analysis of the original

Source: `spinDrum9.dir`, Macromedia Director 8.5 movie, "SPINDRUM. version public beta 0.9 —
www.ixi-software.net". The scripts were decompiled with ProjectorRays. The movie also keeps the Lingo source
with the author's comments, read with `strings`. The ten spin shapes are Flash members embedded in the movie,
parsed from their SWF data (shapes, button states, placement matrices, font glyphs). The original files are **not** in this repository.

References such as **`obj.checkPlaySounds`** mean *script `obj` (cast member 2), handler
`checkPlaySounds`*. `MOVIE` is the movie script (cast member 1). Script names are the cast member names; the
number is the cast slot (the ProjectorRays output file is `BehaviorScript <n> - <name>.ls`).

Movie facts: stage **800 × 600 px**, tempo **15 fps** (the `exitFrame` handlers that follow drags run at this
rate). Casts: `Internal` (scripts, UI bitmaps, fields), `shapes` (the 10 spin shapes, Flash), `sounds` (the
sample library). The movie holds 3 saved "displays" (snapshots) and at least the samples `Rided0`, `aerithm2`,
`aerithm3`, `platosrotos` and `ae2`.

---

## 1. The idea

A field (the stage) of **spins**: polygons with 1–10 vertices that turn on themselves. Each spin plays its
sample **N times per turn** (N = its number of vertices), at evenly spaced angles. Where it sits sets how it
sounds: **height → pitch**, **left–right → pan**. **Size → volume**. Several spins with different
shapes and speeds make polyrhythms: a 3-spin and a 4-spin at the same speed play 3 against 4.

Help text, verbatim (field `helpFile`):

> Keys 1 to 0 + click on the stage to create a Spin. · Keys 1 to 0 to change the number of sounds of selected
> Spins. · Click + drag to move Spins. · Arrow keys - to move selected Spins (+ SHIFT to move faster) · "A" to
> increase Volume of selected Spins. · "W" to decrease Volume … · "E" to hold the rotation … · "Q" to reset
> rotation to 0 degrees … · "Z" to mute / unmute … · "R" to stop current sounds of selected Spins. · "P" to
> toggle panning. "M" to toggle microtones. "X" to toggle pitch. "S" to sample from the sound in/mic …
> Sound Resource meter: how many sounds are currently playing (maximum of 8 simultaneous sounds). ·
> Settings Inspector: store the current situation to use it at any other point …

---

## 2. Objects in the 2D space

There is **one kind of object, the spin**. There are no connections, collisions or relations between spins:
each one runs on its own clock. The other things on the stage only serve the spins: a selection marker per
spin, the rubber-band selection box, and the info tooltip.

### 2.1 Spin — properties

| Property | Meaning | Values | Source |
|---|---|---|---|
| `myMode` | number of sounds per turn = number of vertices = shape | 1–10 (key `0` = 10) | `obj.initMe`, `MOVIE.doNew` |
| `mysound` | sample it plays (name of a `sounds` member) | sample name | `obj.initMe`, `obj.updatemySound` |
| `loc` | position (centre) on the stage | px, clamped to the stage on mouse-up | `obj.checkOffStage` |
| `myRate` | pitch (Director `rateShift`) from the height | see §3.3 | `MOVIE.dopitch` |
| `myPan` | pan from the horizontal position | −100…100 | `MOVIE.dopan` |
| `myVolume` | volume (Director 0–255), shown as the **size** | 0–255, default 128 | `obj.doVolume`, `obj.updateVol` |
| `width/height` | size; **encodes the volume** | member width ± 30 px | `obj.updateVol` |
| `rotation` | current angle, degrees | 0–359, integer steps | `obj.myrotate` |
| `myFramerate` | rotation clock: ms per 1° step | 6–80 ms, default 30 (`gRate`) | `obj.setMyRate` |
| `myCheckList`, `myCheckPointCounter` | trigger angles, next trigger | see §3.1 | `obj.setCheckList` |
| `gLoopSettings[i]` | region of the sample played: start/end | 0–100 % | `sliderBarLoop.setValueRange` |
| `myMuteFlag` | muted | 0/1 | `obj.muteUnmute` |
| `mystopped` | rotation held (by the Hold button) | 0/1 | `obj.stopMe` |
| `myBlinkColor` | flash colour on trigger, one per shape | table `gBlinkColors` | `MOVIE.prepareMovie` |
| `myspeed` | number shown as "speed" in the tooltip | display only | `obj.setMyRate` |

Maximum **10 spins**: they live in the fixed sprite channels 951–960 (`gDummySpChans`). A free channel shows the
member `dummy` (`MOVIE.findFreeSp`). Creating an 11th does nothing.

### 2.2 Spin — look (reference only)

- Shapes (cast `shapes`, members named `"1"`…`"10"`, Flash, 90 × 90 px frame). What is visible: **N small
  squares** (~14 px, white fill, 1 px black outline) evenly spaced on a ring of radius ~24–32 px around the
  centre, each one turned along the ring (diamonds or tilted squares), and the **numeral N** in the middle,
  black, in a blocky pixel font (~15 px high). The whole member rotates, numeral included. Each Flash member is a
  button: its *up/over/down* states show the squares; its *hit* state is an invisible polygon (`#0066cc` in
  the file) that covers the ring, so a click anywhere inside the ring grabs the spin. Rendered sheet: see the
  screenshot sent in the chat (not in the repo).
- **Trigger mark**: at rotation 0 every shape has one square exactly at 12 o'clock (shape 2: top and
  bottom). The trigger angles are `2° + k·360/N` (§3.1), so **a hit sounds each time a square passes 12
  o'clock** (2° later). The rhythm is visible.
- Size: the member is ~82 px wide. Size = `82 − 30 + volume / 4.25`, so **52 px (volume 0) to 112 px
  (volume 255)**, 82 px at the default 128. The saved displays confirm it: sizes 82, 90 and 112.
- Drawn with ink 36 (background transparent). When it plays, the sprite colour turns `myBlinkColor` and goes
  back to the stage colour after **100 ms** (how Director tinted a Flash member with the sprite colour is not
  certain: probably the squares flash in that colour; the 2026 HTML reconstruction instead paints every
  square with that colour all the time) (`obj.playThis`, `obj.exitFrame`). Colours per shape 1…10:
  `(0,0,100) (100,0,0) (0,100,0) (255,100,0) (0,100,255) (100,255,0) (0,100,255) (100,255,10) (10,255,50)
  (255,150,50)` (5 and 7 are the same).
- Muted: blend 30 % (`obj.doMute`).
- Selected: a marker sprite (channel = spin − 948) sits on the spin (`obj.showmarquee`). The clicked spin goes
  on top (`obj.zOrder`).
- Hover: a text tooltip at +65, −20 px from the spin (to the left near the right edge), giving `sound`,
  `volume`, `pitch`, `panning`, `speed` (`obj.mouseEnter`, `obj.doSets`, `obj.checkFieldLoc`).
- Cursor: open hand over a spin, closed hand while dragging.

### 2.3 Spin — automatic motion

Spins do not move across the field; they **only rotate**, clockwise (Director's rotation), each one driven by its own
Lingo `timeout` (`obj.initMe`):

- every `myFramerate` ms: `rotation += 1`; at 360 it wraps to 0 (`obj.myrotate`);
- before the step, if `rotation` equals the next trigger angle, the spin plays (`obj.checkPlaySounds`).

So one turn = **360 × myFramerate ms**: 10.8 s at the default 30 ms, 2.16 s at 6 ms, 28.8 s at 80 ms (in
theory; see §5 on timer precision).

Held when: the Hold button is down, or key **E** is held, **and the spin is selected** (`obj.myrotate` checks
`gSelectedSplist.getOne(spriteNum)`). Deselecting a held spin makes it turn again.

### 2.4 What the user does (mouse)

| Action | Result | Source |
|---|---|---|
| Hold a number key 1…9, 0 + click on empty stage | new spin with that many vertices at the mouse; it becomes the only selection | `gotheframe.mouseDown` → `MOVIE.doNew` |
| Click on empty stage (no number key) | clear the selection (unless Shift) and start a **rubber-band box** | `gotheframe.mouseDown`, `selectionScrpt` |
| Drag the box, release | select the spins it touches; with Shift, add them | `selectionScrpt.checkIntersect` |
| Click a spin | select only it (Shift: add it) and make its sound the current one in the sound menu | `obj.mouseDown`, `obj.selectme` |
| Drag a spin | move it; pitch/pan update while dragging (15 fps) and on release | `obj.exitFrame`, `obj.mouseUp` |
| Drag one of several selected spins | move the whole group (offsets kept) | `obj.mouseDown`, `obj.mouseWithin` |
| Release outside the stage | the centre is clamped to the stage | `obj.checkOffStage` |
| Create button (palette) | new spin with the knob's number of vertices at the centre of the stage | `createScr` |

New spins take from the palette: the current sound, the loop region, the volume slider, the Mute check box
and the general speed `gRate` (`MOVIE.doNew`, `obj.initMe`). The first trigger angle is 2° and a new spin
starts at 2°, so **it sounds at once**.

### 2.5 What the user does (keyboard)

Mac key codes in the original; the meaning is what matters (`MOVIE.keyDown`, `MOVIE.keyUp`).

| Key | Action |
|---|---|
| 1…9, 0 (with selection) | change the number of vertices (0 = 10) of the selected spins (`obj.changeShape`) |
| 1…9, 0 + click | create a spin (above) |
| ← → ↑ ↓ | move the selected spins 1 px (Shift: 5 px) |
| ↑ / ↓ without selection | master volume ±5 (0–255) — **has no effect**, see §6 |
| A / W | selected spins bigger / smaller by 1 px = volume up / down (`obj.scaleUpDown`) |
| E (held) | hold the rotation of the selected spins |
| Q | restart: rotation = 2°, next trigger = first (`obj.relaunch`) — the spin plays at once; with several selected they start in sync |
| Z | mute / unmute the selected spins |
| R | stop the sounds currently playing of the selected spins (`obj.stopObjSounds`) |
| Delete / Backspace | delete the selected spins (`deleteScr` → `MOVIE.deleteMe`) |
| Cmd/Ctrl + A | select all spins |
| P / M / X | toggle panning / microtones / pitch (global) |
| S | start / stop sampling |
| Ctrl+N/O/I/S/D/Q, Ctrl+H | menu: new, open, import sound, save, save as, quit; help. Ctrl+B/G/T show the Object / General / Settings palettes |

### 2.6 Palette controls that act on spins (behaviour only; the GUI is not ported)

- **Sound menu** (`soundMenuScr`): picks the current sound; picking applies it to the selected spins.
  Import (WAV/AIFF, `MOVIE.importSoundFile`), rename (`displayField`, names ≤ 10 characters), delete
  (`deleteSoundBut`; the member is erased later, once no channel plays it).
- **Loop** range slider (`sliderBarLoop`): the start–end region, 0–100 % of the sample. It is applied to the selected spins on
  release; a double click resets it to 0–100. It shows the region of the selected spin.
- **Volume** slider (`volScrp`): 0–255, applied to the selected spins on release (and resizes them).
- **Mute** check box (`muteScr`), **Hold** button (momentary: held while pressed, `holdScr`), **Reset**
  (= Q, `resetScr`), **Stop sounds** (= R, `panicScr`), **Delete** (`deleteScr`).
- **Shape**: knob −140…140° → 1…10 (`knobScr.calculateValue`: `integer((rot+140)/31)+1`) and ▲/▼ buttons
  (`upShapeNumber`, `downShapeNumber`); both change the selected spins.
- **Speed**, per spin (`rateScrip`): ms per degree = `|x − right| × 0.4`, clamped 6–80 (slider right = fast).
- **General speed** (`generalRate`): `gRate` = slider position + 1, the speed of new spins; on release it
  shifts the selected spins by `oldRate − newRate` (relative). The direction is not consistent, see §6.

---

## 3. Sound process

### 3.1 Triggers (the rhythm)

Trigger angles per shape (`obj.setCheckList`): `2 + k·360/N`, rounded, k = 0…N−1:

| N | angles |
|---|---|
| 1 | 2 |
| 2 | 2, 182 |
| 3 | 2, 122, 242 |
| 4 | 2, 92, 182, 272 |
| 5 | 2, 74, 146, 218, 290 |
| 6 | 2, 62, 122, 182, 242, 302 |
| 7 | 2, 53, 105, 156, 208, 259, 311 (uneven: 51/52°) |
| 8 | 2, 47, 92, 137, 182, 227, 272, 317 |
| 9 | 2, 42, 82, … 322 |
| 10 | 2, 38, 74, … 326 |

Interval between hits = `360/N × myFramerate` ms (default 30 ms: N=4 → 2.7 s, N=10 → 1.08 s). Changing the
shape keeps the angle and moves the "next trigger" to the first angle ≥ the current one (`obj.changeShape`).
Spins are not synchronised to each other or to any tempo; Q restarts them together.

### 3.2 Voice / audio flow

```
trigger (spin at a trigger angle, not muted)
 └─ find a free Director sound channel out of 8 (MOVIE.findSoundChan; none free → the hit is dropped)
     └─ sound(ch).play(member = spin's sample,
                       startTime = start% × duration, endTime = end% × duration,   (one shot, never looped)
                       rateShift = myRate)                                         (pitch, tape-style: also speed)
        sound(ch).pan    = myPan     (−100…100)
        sound(ch).volume = myVolume  (0–255)
 └─ the channel is remembered in the spin's list (gSpriteChans) for mute / stop
Director mixes the 8 channels → output
```

- Pitch, pan and volume are **fixed when the hit starts**; moving the spin affects the next hits only.
- **Mute** sets the volume of the spin's sounding channels to 0 and prevents new hits; unmute restores the volume
  of the channels still sounding (`obj.doMute`).
- **Stop sounds (R)** and **delete** stop the spin's channels at once (hard cut, `obj.stopObjSounds`).
- Overlap: hits of the same spin overlap freely while channels are free (no retrigger cut).
- **Resource meter** (`leadDisplay.lead`): number of busy channels, red at 8 (updated on every hit).

### 3.3 Parameters and formulas

Stage height `H` = 600, width `W` = 800, `y` from the top.

- **Pitch** (`MOVIE.dopitch`): `rate = scope / H × (H − y) + low`, i.e. linear from `low` at the bottom to
  `low + scope` at the top. Default `low = −100, scope = 200` (−100…+100). With **Microtones** off the value
  is rounded to an integer (`integer()`). With **Pitch** off (X) the value is constant `1`.
  The general **Pitch range** is a two-handle slider (`sliderbarPitch.setValueRange`): `low` and `high` = 2 ×
  the handles' pixel offsets from the bar's centre; double click resets it to −100…100. Saved display example:
  −20…42. Unit: Director's `rateShift`, in **semitones** (the help says "the Tone"; see question 3).
- **Pan** (`MOVIE.dopan`): `pan = 200/W × x − 100` → −100 (left edge) … +100 (right edge), integer. With
  **Panning** off (P) every spin plays at 0.
- **Volume**: `0–255` (Director's linear-ish channel volume). From the slider: `(x − left − 4) × 3.806`.
  From the size: `(width − memberWidth + 30) × 4.25` (`obj.doVolume`). Default 128.
- **Region**: start, end in % of the sample duration, integers (the slider bar is 100 px wide; `handlerScr`
  keeps range handles ≥ 12 px apart, so the region is probably ≥ 12 %).
- **Speed**: ms per degree, 6–80, default 30 → see §2.3.
- **Master volume** `gMasterVolume` 0–255 exists but is never applied (§6).

### 3.4 Sampling

`S` / Rec button (`recButton`, `MOVIE.recSound`, `MOVIE.stopRec`, `recTimer`): records the sound input with
the RecSndXtra at 44.1 kHz / 16 bit / stereo, stops by itself after **11 s** (`recTimer`, 11000 ms) or on a
second press. The recording becomes a new sound `sample N`; with **Overwrite** on it replaces the current
sound (`gOverWrite`), so every spin that uses it plays the new recording.

### 3.5 Snapshots ("displays" / Settings Inspector) and files

- **Displays** (`MOVIE.saveDisplay`, `MOVIE.setDisplay`, `displayPatterns`, `saveDisplayScr`, `loadDisplay`,
  `deleteDisplay`): named snapshots, kept as a Lingo list in the text field `setsData` inside the movie.
  Each holds the name (`sequenceN` by default; Overwrite replaces the one shown), the global Panning and Microtones flags, the pitch range,
  and per spin: channel, position, shape, sound, next trigger, colour, region, size (= volume), mute,
  rotation. **Not stored: the speed** (a restored spin takes the current general speed `gRate`, `obj.initMe`) and
  the Pitch on/off flag. Loading deletes every spin and rebuilds them **with their
  rotation**, so a rhythm comes back in phase.
- **Sessions** (`MOVIE.saveFile`, `saveFileAs`, `openFile`, `doNewFile`): the whole Director movie is saved
  as `*.spd` (`saveMovie`), samples, spins and displays included. The help warns that the menus stop the
  sound.
- **Background colour** (`greyScaleScript`, `colorpicker`, `backgColor`): grey slider and colour table; it
  sets the stage colour, which is also the resting colour of the spins.

---

## 4. Handler index

| Topic | Handlers |
|---|---|
| Globals, defaults | `MOVIE.prepareMovie` |
| Create / delete | `gotheframe.mouseDown`, `createScr.mouseUp`, `MOVIE.doNew`, `MOVIE.findFreeSp`, `MOVIE.deleteMe`, `deleteScr` |
| Rotation and triggers | `obj.initMe`, `obj.myrotate`, `obj.checkPlaySounds`, `obj.setCheckList`, `obj.changeShape`, `obj.relaunch`, `obj.stopMe`, `obj.setMyRate` |
| Playing | `obj.playThis`, `MOVIE.playme`, `MOVIE.findSoundChan`, `MOVIE.checkChan`, `obj.stopObjSounds`, `obj.doMute` |
| Position → sound | `MOVIE.dopitch`, `MOVIE.dopan`, `obj.updatepitchpan`, `sliderbarPitch.setValueRange` |
| Size ↔ volume | `obj.doVolume`, `obj.updateVol`, `obj.scaleUpDown`, `obj.showVolShape`, `volScrp` |
| Selection | `selectionScrpt`, `obj.mouseDown`, `obj.selectme`, `obj.mouseWithin`, `MOVIE.keyDown` (Cmd+A) |
| Keys | `MOVIE.keyDown`, `MOVIE.keyUp` |
| Region | `sliderBarLoop`, `handlerScr`, `sliderBack` |
| Sound library | `soundMenuScr`, `displayField`, `deleteSoundBut`, `import`, `MOVIE.importSoundFile` |
| Sampling | `recButton`, `recTimer`, `MOVIE.recSound`, `MOVIE.stopRec`, `overWrite2Scr` |
| Displays | `MOVIE.saveDisplay`, `MOVIE.setDisplay`, `displayPatterns`, `saveDisplayScr`, `loadDisplay`, `deleteDisplay`, `overWriteScr` |
| Tooltip | `obj.mouseEnter`, `obj.doSets`, `obj.checkFieldLoc` |
| GUI only (not ported) | `pullBarSc`, `minimiseScr`, `closewinScr`, `helpScr`, `helpfield`, `colorpicker`, `greyScaleScript`, `backgColor`, `leadDisplay`, `pulldownField`, `pullDownButton`, `soundMenuScr_OLD` (unused), `nothing` |

---

## 5. Director limitations and a modern equivalent

| In 2003 | Why | Proposal |
|---|---|---|
| 8 sound channels, hits dropped when full | Director's mixer | voice pool on the audio thread (e.g. 64 voices) with stealing of the oldest; the meter shows voices in use |
| 10 spins (sprite channels 951–960) | fixed score channels | many more (e.g. 64), or keep a limit for the look |
| Rotation by a Lingo `timeout` per spin, 1° per tick | no audio clock in Lingo; timer precision depends on the OS and on idle time, so the real speed was probably slower and jittery | rotation as a phase on the **audio thread**: hits are sample-accurate and keep running with the editor closed (guide §6); the UI only draws the angle |
| Speed as "ms per degree" 6–80 | the timeout period | the same range as **seconds per turn** (2.16–28.8 s) or turns per minute; optional sync to the host tempo (turn = n beats) |
| `rateShift` (semitones, tape style) | Director sound | resampling with interpolation (cubic Hermite as Lauki), same semitone meaning |
| start/end time, one shot | Director sound | region start/end % per spin, short fades at the ends (2 ms) to avoid clicks |
| volume 0–255, pan −100…100 | Director channel | gain in dB or linear 0–1 shown as size; pan law equal-power (like Lauki) |
| Hard cut on stop | `sound.stop()` | 30 ms fade-out (guide §6) |
| Pixels of an 800 × 600 stage | fixed stage | normalised coordinates (0–1) so the field can resize |
| Flash members for the shapes | vector drawing in Director 8.5 | drawn by code: N squares on a ring + the numeral; the ring (or a circle) as the hit area |
| exitFrame at 15 fps for drags | movie tempo | guide: 15 fps animation, 60 fps while dragging |
| Movie saved as `.spd` (`saveMovie`) with the samples inside | Director | JSON session of the common guide (samples by path), with the displays inside |
| RecSndXtra, 11 s, overwrite option | Xtra | SAMPLING card of the guide (R, 1 min, files in ~/Music/SpinDrum/recordings) |
| FileXtra4 dialogs | Xtra | `juce::FileChooser` |
| Mac key codes, `the keyPressed` polling for E | Lingo | `KeyPress` / real key state (guide's held-key note) |
| Sample names ≤ 10 characters | field size | no limit |

---

## 6. Bugs or oddities in the original (to decide: copy or fix)

1. **Master volume does nothing**: ↑/↓ change `gMasterVolume`, never used (and `sendSprite(n, …)` with an undefined `n`).
2. **Pitch off gives rateShift 1**, not 0 (`MOVIE.dopitch` returns `1`): with pitch off every hit plays a semitone up.
3. **General speed is inconsistent**: new spins get `gRate` as ms per degree (slider right = slower), but the
   selected ones are shifted by `old − new` (slider right = faster).
4. **Hold/E only work while the spin is selected**; deselecting resumes it.
5. **Snapshots do not store the speed** nor the Pitch on/off flag.
6. A/W: the limits in `obj.scaleUpDown` are odd (at the limit the size moves the other way without changing
   the volume); the volume can leave 0–255 by keys.
7. The 7-vertex trigger angles are uneven (rounding, ≤ 1°).
8. `gSpriteChans` keeps channels of finished hits; a later hit on that channel may be attributed to another
   spin (`MOVIE.checkChan` fixes it only partly), so R or mute can affect another spin's sound.
9. Muted spins keep turning (correct), but a mute set while hits sound only silences them; unmuting brings them
   back if they are still playing.

---

## 7. Questions for the owner

1. **Designs**: I have the `.dir` and the HTML reconstruction made by another AI (`spinDrum.html`, used only to
   check the shapes and the palette layout). Anything else (screenshots of the 2003 app, the ReadMe the help
   mentions)?
2. **Spin count**: keep a limit (10 as in the original) or allow many more (e.g. 64)?
3. **Pitch unit and range**: Director's `rateShift` is in semitones; the default range was −100…+100, which is
   absurd for semitones (Director probably clamped it). Proposal: semitones, default −24…+24, adjustable range
   as in Lauki/Slicer (`pitchMin`/`pitchMax`), with the common Grid (Off / Cents / Scale / Harmonic) replacing
   "Microtones" (Microtones off = semitone grid). OK?
4. **Speed**: keep "ms per degree" (6–80) or show seconds per turn / turns per minute? Add host-tempo sync
   (a turn = 1, 2, 4… beats)? Is speed per spin (as the original) plus a global multiplier enough?
5. **Direction**: the original only turns clockwise. Add counter-clockwise per spin (it changes nothing in
   the rhythm, only the look), or leave it?
6. **Volume ↔ size**: keep size as the volume display (52–112 px)? Volume in dB (−60…+6, like Lauki's pads)
   or linear?
7. **Look of the spins**: squares on a ring + the numeral, as in the original. (a) Should the numeral keep
   rotating with the spin (original) or stay upright (the HTML reconstruction)? (b) Colour: squares white
   that flash in the shape's colour for 100 ms on each hit (my reading of the original), or always coloured
   (HTML)? (c) Add a faint 12 o'clock mark on the field to show where hits happen?
8. **Snapshots ("displays")**: keep them, inside the session (a list of named states you recall live,
   rotation phase included)? Or are the guide's sessions enough?
9. **Bugs in §6**: fix all of them (my proposal), or keep any on purpose?
10. **Polyphony**: voice stealing (oldest first) instead of dropping hits when full. OK? Same-spin hits:
    overlap (as the original) or cut the previous hit of that spin (a "retrigger" switch, like Lauki)?
11. **MIDI**: Lauki/Slicer are instruments. For SpinDrum, MIDI in (note = create / restart a spin?) or MIDI
    out (each hit sends a note, so spins can drive other instruments)? Or neither for now?
12. **The original samples** (`Rided0`, `aerithm2`…): extract them from the movie as demo sounds for the app
    and screenshots? (Only if you agree, they would go in the repo.)
