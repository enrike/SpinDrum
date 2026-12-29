// SpinDrum — quick help. SPDX-License-Identifier: GPL-3.0-or-later
#include "HelpOverlay.h"

namespace spindrum
{
using namespace juce;
using namespace ixi::ui;

const char* const HELP_TEXT = R"(THE IDEA
SpinDrum is a rhythm machine of spinning wheels. Each spin is a ring of 1 to 10 squares (the number in the middle) that turns clockwise and plays its sample every time one of its squares passes 12 o'clock, where the small mark above it is. A spin with 3 squares plays 3 hits per turn; a 3 and a 4 with the same turn play 3 against 4. Where a spin is sets how it sounds: left <-> right = stereo pan, bottom <-> top = pitch (from the minimum to the maximum of the Pitch Range, -12 to +12 semitones by default); its size is its volume. Up to 10 spins.

GET STARTED
- The first time, SpinDrum has a sound of its own, plasma, so the first spin already sounds. It is a sample like any other, and deleting it removes it for good.
- Load a sample: Load Sample(s) in the SPIN card, or drop audio files on the window. The first one becomes the current sound and goes to the selected spins. Drop it on a spin instead and that spin alone gets it (the whole selection, if that spin is selected); the spins that will get it are ringed while you drag. Files longer than 10 minutes are not loaded.
- Hold a number key (1 to 9, 0 = 10) and click on the field: a spin with that many squares appears there and plays at once. Or press Create (it uses the shape chosen in the panel).
- A new spin takes the panel's sound, region, reverse, volume, turn and mute.

TIME
- Every spin turns at the Tempo (GENERAL card, in BPM). Turn (SPIN card) is the length of one turn in beats: 4 beats = one bar of 4/4. A spin with N squares plays N hits every turn, so its hits fall on an even grid of the beat.
- In a DAW the host's tempo is used. With Sync to host on, while the host plays every spin is placed by the song position: the hits fall on the beats and the song plays the same every time (also when rendering). When the host stops, the spins go on turning on their own from where they were. The badge of the GENERAL card says which clock the spins follow.
- Restart (Q), Hold (E), Mute (Z), Stop sounds (S) and A / W act on the selected spins, or on all of them with nothing selected.
- Restart (Q) starts the spins again from their first square on the next beat: spins restarted together play together.
- Hold (keep the button or E down) stops the rotation of the spins until you let go: they go on a little behind, as a hand on a record.
- Play / Stop (top bar, or Space): Stop holds every spin and fades out what sounds; Play goes on from where they were. A spin created while stopped waits for Play. A session or preset opened while stopped stays stopped.

SPINS
- Click selects a spin (its values show in the SPIN card). Shift / Ctrl / Cmd + click adds or removes spins; drag on empty space to box-select (with those keys it adds).
- Drag a spin to move it (the selected spins move together). Arrow keys move the selection (Shift: faster). With a pitch Grid, a dragged spin sticks to it.
- Changes in the SPIN card apply to every selected spin and to the next spins you create. With nothing selected they apply to all the spins: the card says ALL SPINS in amber. Volume then moves them all and keeps the mix (the slider shows the loudest; double-click: all at -6 dB). A switch with no side lit, or an empty Turn or Sample, means that the spins differ: a choice sets them all. The Delete button then deletes all the spins, but asks first (Sure?). Region and Clone need a selected spin. A sound loaded or recorded with nothing selected goes only to the next spins.
- Shape 1-10 (or the number keys) = squares on the ring. Volume -60 to +6 dB (A / W: +1 / -1 dB); bigger = louder.
- Mute (Z): it keeps turning in silence (its sounding hits fade out); muted spins are pale.
- Reverse (SPIN card): the sound plays backwards, from the end of its region to its start.
- Right-click a spin: its menu (it acts on the selection when the spin is part of it): mute, reverse sound, import sound, sound, copy sound to, copy all to; restart, stop sounds, squares, turn, full region, clone, delete; then stop or play.
- Drag a spin with the right button (Ctrl + drag on a Mac) onto another spin: that spin gets its sound (sample, region and reverse). Dropped on a selected spin, the whole selection gets it. Dropped on the field, or Esc: nothing. With Shift it gets everything: the sound, the shape, the turn and the volume; it keeps its place, angle and mute (and its own sound, if the first spin has none). The label next to the pointer says which: copy sound or copy all.
- Clone (in the menu) makes a copy of the selected spins next to them, with the same sound and pitch.
- Stop sounds (S) fades out the hits of the selected spins, or of all of them with nothing selected. The spins go on turning; to silence everything, Stop (Space).
- Esc never stops the sound. Each press does one thing: it cancels a drag, closes a menu or this help, leaves full screen, or else deselects the spins.
- Delete (button, Del or Backspace) removes the selected spins. With nothing selected the keys do nothing; the button removes all, after a second click on Sure? Ctrl / Cmd + A selects all.
- Hits of the same spin overlap. Up to 32 hits sound at the same time: more stop the oldest (the top bar shows how many are sounding). Each hit flashes its spin's squares in the colour of its shape.
- Hover over a spin to see its sound, volume, pitch, pan and turn.

SAMPLE AND REGION
- Sample: the sound of the selected spins (and of new spins). Under it: Load Sample(s); delete (click twice) removes the sample shown from the library and the spins that play it go silent; delete all (click twice) empties the library. The files on disk are never touched.
- Region: the part of the sample each hit plays. Drag the dark handles for Start and End (a click outside the band moves the nearest edge there), drag the band to move it; Full or a double-click = the whole sample. Under it: In, Dur and Out in seconds.

PITCH AND PAN
- Pitch Range (SETTINGS card) sets the pitch at the bottom and top of the field (-36 to +36 st; double-click: +/-12). Drag between its two thumbs (or Shift + drag one) to move the whole range with its width unchanged. The numbers on the left of the field are semitones, closer together when the range is narrow, so some are always in view. Pitch (X, GENERAL card) off: every sample plays as it is.
- Grid (under Pitch Range) sets what a dragged spin sticks to (pitch only): Off = free, Cents = the cent marks on the left (10 or 50 cents, by the size of the window), Scale = the notes of the chosen scale, Harmonic = the harmonic series (h1, h2, h3...) of the lowest pitch of the range. With Scale and Harmonic every spin also plays on the grid wherever it is (the scale's root is each sample's own pitch). Pelog has the tuning of a Javanese gamelan, so its notes fall between the semitones.
- Pan (P, GENERAL card) off: every spin in the centre.
- Background (SETTINGS card) changes the field colour; Guides (G) shows or hides the pitch lines and the pan centre.
- Image (SETTINGS card) puts a picture of yours (PNG or JPG) behind the field, to play over it: a score, a graphic score, a map, a photo, a drawing. Load Image chooses it, or drop the file on the window; the x removes it. It is only seen: it never changes the sound.
- Amount is how much of the image is seen over the background colour (double-click: 35 %). Fit: Stretch shows the whole image, and each spin stays on the same point of it when the window changes size; Crop fills the field and keeps the proportions of the image. The image stays with the guides hidden and in full screen, and the sessions remember where its file is, as they do with the samples: to open one on another computer, take the image too, next to the session file.

LIMITER
- Limiter (SETTINGS card, on at first): when many hits sound at once and the output goes over 0 dB, it turns the volume down for a moment instead of distorting. Under 0 dB the sound is the same. While it works, an amber label next to its name says how much it turns down (-3.2 dB); a lower Vol makes it go. The meters show what comes out after it, so with it on they never go over 0 dB. Everything comes out 3 ms late, with it on or off.

SAMPLING
- Records a sound into the library. Source: Input 1, Input 2, Input 1+2 (stereo), SpinDrum output (after the master Vol) or Input + SpinDrum output. Inputs 1 and 2 make mono samples, the rest stereo.
- The inputs are the ones chosen in Options > Audio/MIDI Settings. In a plugin the host has to give SpinDrum an audio input (not every host does it for an instrument); SpinDrum output can always be recorded. The input is never heard through SpinDrum.
- Gain (-24 to +24 dB, one per source; double-click: its default) is applied before the meter and Start at, so the meter shows what is recorded. The inputs start at 0 dB; the SpinDrum output at +6 dB, because a spin plays its sound at -6 dB by default: so a recording of the output plays as loud as what was sampled, also when you sample it again and again.
- Start at (off when all the way left) waits until the sound reaches that level (the amber mark on the meter).
- Sample (or R) starts, and again stops. Each recording is saved at once as Music/SpinDrum/recordings/rec-001.wav, rec-002.wav... (32-bit float), added to the library and given to the selected spins. Recordings stop by themselves after 1 minute, and, as Rec WAV, when the sample rate changes: what there was until then is saved.

SESSIONS, SETTINGS, TOP BAR
- SAMPLING, SESSIONS and SETTINGS open and close with a click on their title line, and stay as you leave them. Closed, SAMPLING still shows its meter and state (R samples anyway), SESSIONS the name of the session and SETTINGS the grid.
- The Session menu comes with four presets: 1 Calm, 2 Rhythm, 3 Melody and 4 Extreme. They have no sounds of their own: they use yours. Each spin keeps the sound it had (spin 1 the one of spin 1, and so on), the others take the current one; your background image stays too. With nothing loaded, load a sample to hear them.
- Session: Save writes everything to a .json file (spindrum-<sample>-<date>.json): the settings, every spin with its phase (so the rhythm comes back in time) and the list of samples. The audio itself is not copied: samples are found by their path or, if they moved, next to the .json file; missing ones are listed and link automatically once you load them.
- Saved and imported sessions go to the menu (kept when you close SpinDrum). Pick one to load it; pick the current one again to go back to how it was saved. Import accepts several files (also dropped .json files): the first one is loaded. Sessions of other apps are refused. The x removes the selected session from the menu (the file stays).
- new session (click twice): no spins and the default settings; the samples and the menu are kept. reset to default (click twice; at the end of SETTINGS): every setting back to default; spins, samples and sessions are kept.
- The plugin state saved by your DAW includes the spins (with their place in the song) and the sample paths, which are reloaded automatically.
- Top bar: the ixi logo opens www.ixi-audio.net; voices sounding; L/R meters in dBFS with peak values (red above 0 dB, click to reset); master Vol; Rec WAV records the master output (24-bit stereo) to Music/SpinDrum until you press Stop Rec.
- The panel button (top bar, a frame with its right part split off) hides or shows the side panel.
- The full screen button (the four corners of a frame, at the end of the top bar; V or F11): only the field, for playing live or recording video. Mouse, menus and keys go on working. Esc, V or F11 come back, and so does the button that shows at the top right when the pointer is near the top. In a plugin the field fills the plugin's window.
- Standalone app: Options only has the audio settings; use Session to save and load.

SHORTCUTS
1 ... 9, 0 + click .... Create a spin with 1 ... 10 squares
1 ... 9, 0 ............ Shape of the selected spins
Arrows (+Shift) ....... Move the selected spins
A / W ................. Volume +1 / -1 dB
Q ..................... Restart on the next beat
E (held) .............. Hold the spins
Z ..................... Mute / unmute
Right-click a spin .... Its menu
Right-drag a spin ..... Copy its sound to another (Shift: all)
S ..................... Stop the sounds of the spins
Space ................. Play / Stop
Del / Backspace ....... Delete the selected spins
Ctrl / Cmd + A ........ Select all
P / X ................. Pan / pitch on or off
G ..................... Show / hide guides
R ..................... Sampling on / off
V / F11 ............... Full screen: only the field
Esc ................... Cancel a drag / close / leave full screen / deselect
H / ? ................. This help

SpinDrum was first made by ixi software in 2003 (Macromedia Director); this is its JUCE version, by www.ixi-audio.net.
SpinDrum is free software under the GNU GPL v3 or later.)";

HelpOverlay::HelpOverlay()
{
    body.setMultiLine (true, true);
    body.setReadOnly (true);
    body.setScrollbarsShown (true);
    body.setCaretVisible (false);
    body.setFont (sans (12.5f));
    body.setColour (TextEditor::backgroundColourId, Colours::white);
    body.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    body.setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
    body.setColour (TextEditor::textColourId, slate700);
    body.setText (String::fromUTF8 (HELP_TEXT), false);
    body.setWantsKeyboardFocus (false);
    addAndMakeVisible (body);
    closeBtn.onClick = [this] { setVisible (false); };
    addAndMakeVisible (closeBtn);
}

void HelpOverlay::paint (Graphics& g)
{
    g.fillAll (slate900.withAlpha (0.45f));
    g.setColour (Colours::white); g.fillRoundedRectangle (panelArea.toFloat(), 8.0f);
    g.setColour (slate800); g.drawRoundedRectangle (panelArea.toFloat().reduced (0.5f), 8.0f, 1.0f);
    g.setColour (slate900); g.setFont (sans (15.0f, true));
    g.drawText ("SpinDrum", panelArea.getX() + 16, panelArea.getY() + 10, 90, 22, Justification::centredLeft);
    g.setColour (muted); g.setFont (sans (11.0f));
    g.drawText ("quick help", panelArea.getX() + 104, panelArea.getY() + 10, 100, 22, Justification::centredLeft);
    g.setFont (mono (9.0f));
    g.drawText ("Esc to close", panelArea.getRight() - 116, panelArea.getY() + 10, 100, 22, Justification::centredRight);
    g.setColour (slate200);
    g.fillRect (panelArea.getX(), panelArea.getY() + 40, panelArea.getWidth(), 1);
    g.fillRect (panelArea.getX(), panelArea.getBottom() - 48, panelArea.getWidth(), 1);
}

void HelpOverlay::resized()
{
    panelArea = getLocalBounds().reduced (16).withSizeKeepingCentre (std::min (680, getWidth() - 32), std::min (760, (int) (getHeight() * 0.88)));
    body.setBounds (panelArea.getX() + 12, panelArea.getY() + 44, panelArea.getWidth() - 24, panelArea.getHeight() - 96);
    closeBtn.setBounds (panelArea.getRight() - 16 - 70, panelArea.getBottom() - 38, 70, 28);
}

} // namespace spindrum
