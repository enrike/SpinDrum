// SpinDrum — the field. SPDX-License-Identifier: GPL-3.0-or-later
#include "FieldComponent.h"
#include "../ixi/look/IxiUiKit.h"

namespace spindrum
{
using namespace juce;
using namespace ixi::ui;

static constexpr double FLASH_MS = 100.0;     // hit flash (original)
static constexpr float REF_W = 900.0f, REF_H = 640.0f;   // field size where spins have the original's sizes

// The numeral in a blocky 3 x 5 pixel font (the original used a pixel font)
static const char* const DIGITS[10] = {
    "111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001",
    "111100111001111", "111100111101111", "111001001001001", "111101111101111", "111101111001111" };

static void addNumeral (Path& p, int n, Point<float> c, float px)
{
    const String text (n);
    const float w = (float) text.length() * 3 * px + (float) (text.length() - 1) * px;
    float x0 = c.x - w * 0.5f;
    const float y0 = c.y - 2.5f * px;
    for (auto ch : text)
    {
        const char* bits = DIGITS[ch - '0'];
        for (int r = 0; r < 5; ++r)
            for (int col = 0; col < 3; ++col)
                if (bits[r * 3 + col] == '1') p.addRectangle (x0 + col * px, y0 + r * px, px, px);
        x0 += 4 * px;
    }
}

FieldComponent::FieldComponent (Model& m) : model (m)
{
    model.addListener (this);
    setOpaque (true);
    setRepaintsOnMouseActivity (false);
    startTimerHz (15);
}

FieldComponent::~FieldComponent() { model.removeListener (this); }

// ---------------------------------------------------------------- geometry
float FieldComponent::scale() const
{
    return jlimit (0.7f, 1.6f, std::min ((float) getWidth() / REF_W, (float) getHeight() / REF_H));
}

float FieldComponent::sizeOf (const Spin& s) const
{
    // the original: 52 px (silent) to 112 px (loudest); here linear in dB from -60 to +6
    const float t = jlimit (0.0f, 1.0f, (s.gainDb - MIN_DB) / (MAX_DB - MIN_DB));
    return (52.0f + 60.0f * t) * scale();
}

Point<float> FieldComponent::centreOf (const Spin& s) const
{
    return { s.x * (float) getWidth(), (1.0f - s.y) * (float) getHeight() };
}

Point<float> FieldComponent::toNorm (Point<float> px) const
{
    return { px.x / std::max (1.0f, (float) getWidth()), 1.0f - px.y / std::max (1.0f, (float) getHeight()) };
}

int FieldComponent::spinAt (Point<float> px) const
{
    // the ring and what it encloses grab the spin (the original's hit polygon)
    // the selected spins are drawn on top, so they are found first
    for (const bool selected : { true, false })
        for (auto it = model.spins.rbegin(); it != model.spins.rend(); ++it)
            if ((model.selected.count (it->id) > 0) == selected && centreOf (*it).getDistanceFrom (px) <= sizeOf (*it) * 0.45f)
                return it->id;
    return -1;
}

// ---------------------------------------------------------------- timer
void FieldComponent::timerCallback()
{
    const double now = Time::getMillisecondCounterHiRes();
    for (auto& s : model.spins)
    {
        const auto i = (size_t) s.slot;
        const uint32_t h = model.hitCountOf (s);
        if (h != lastHits[i]) { lastHits[i] = h; flashUntil[i] = now + FLASH_MS; }
    }
    // a drag whose mouse-up was lost (focus change...) must not stay on; a few ticks of grace, so that a mouse-up
    // still in the queue (the right-click that opens the menu) arrives first
    if (drag != Drag::None && ! ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
    {
        if (++buttonsUpTicks >= 3) endDrag();
    }
    else buttonsUpTicks = 0;
    if (drag == Drag::Sound) updateSoundAll (ModifierKeys::getCurrentModifiers().isShiftDown());   // pressed or released with the mouse still
    repaint();
}

// ---------------------------------------------------------------- painting
int FieldComponent::pitchStepCents() const
{
    const auto p = model.engineParams();
    const float pxPerSt = (float) getHeight() / std::max (1.0f, (float) (p.pitchMax - p.pitchMin));
    return pxPerSt / 10.0f >= 2.0f ? 10 : 50;
}

void FieldComponent::paintGuides (Graphics& g)
{
    const auto p = model.engineParams();
    // one layer, drawn again only when something of it changes: the colour, the user's image, the guides
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto& im = model.fieldImage;
    auto show = [&] { g.drawImageTransformed (guides, AffineTransform::scale (1.0f / scale)); };
    const String key = String (scale) + "|" + im.id + String ((int) im.image.isValid()) + ":" + String (im.amount, 3) + String ((int) im.crop) + "|"
                     + String (getWidth()) + "x" + String (getHeight()) + "|" + model.background.toString() + "|"
                     + String ((int) model.guidesVisible) + String ((int) p.pitchOn) + String ((int) p.panOn) + "|"
                     + String (p.pitchMin) + ":" + String (p.pitchMax) + ":" + String ((int) p.pitchGrid) + ":" + String (p.scale);
    if (guides.isValid() && key == guidesKey) { show(); return; }
    guidesKey = key;
    guides = Image (Image::RGB, std::max (1, roundToInt ((float) getWidth() * scale)), std::max (1, roundToInt ((float) getHeight() * scale)), false);
    Graphics gg (guides);
    gg.fillAll (model.background);
    gg.addTransform (AffineTransform::scale (scale));
    ixi::BackImage::draw (gg, getLocalBounds().toFloat(), im.image, im.amount, im.crop, scaledImage);
    if (! im.image.isValid()) scaledImage = {};   // removed: do not keep its memory
    if (! model.guidesVisible) { show(); return; }

    const float W = (float) getWidth(), H = (float) getHeight();
    const bool dark = model.isFieldDark();
    const Colour ink = dark ? Colours::white : Colours::black;
    auto yOf = [&] (double st) { return (float) (H * (1.0 - (st - p.pitchMin) / (p.pitchMax - p.pitchMin))); };
    gg.setFont (mono (9.0f));

    if (p.pitchOn)
    {
        const double lo = p.pitchMin, hi = p.pitchMax;
        auto line = [&] (double st, float alpha)
        {
            gg.setColour (ink.withAlpha (alpha));
            gg.fillRect (0.0f, std::round (yOf (st)), W, 1.0f);
        };
        const float semitonePx = H / (float) (hi - lo);
        // the numbered references: octaves, or closer steps when the range is narrow, so some are always on screen
        const double labelMargin = 16.0 / semitonePx;   // px at the top and bottom where a label does not fit
        const int labelStep = pitchLabelStepCents (lo, hi, labelMargin);
        if (p.pitchGrid == PitchGrid::Cents)
        {
            // the marks dragged spins stick to, on the left (as Lauki): semitones, half semitones, cents
            const int tick = pitchStepCents();
            for (int k = (int) std::ceil (lo * 100.0 / tick) * tick; k <= (int) std::floor (hi * 100.0); k += tick)
            {
                const bool semi = k % 100 == 0, half = k % 50 == 0;
                const float tw = semi ? 11.0f : half ? 7.0f : 4.0f, th = semi ? 1.5f : 1.0f;
                gg.setColour (ink.withAlpha (semi ? 0.35f : 0.22f));
                gg.fillRect (0.0f, std::round (yOf (k / 100.0)) - th / 2, tw, th);
            }
        }
        if (p.pitchGrid == PitchGrid::Harmonic)
        {
            const int count = harmonicCount (lo, hi);
            for (int h = 1; h <= count; ++h)
            {
                const bool octave = (h & (h - 1)) == 0;
                const double st = harmonicSemitones (lo, h);
                line (st, octave ? 0.16f : 0.08f);
                if (octave || semitonePx * 12.0f * (float) (std::log2 (h + 1.0) - std::log2 ((double) h)) > 11.0f)
                {
                    gg.setColour (ink.withAlpha (0.45f));   // on the right: the semitones are on the left
                    const float y = yOf (st), right = y > H - 16 ? 20.0f : 4.0f;   // h1 at the bottom: beside the R
                    gg.drawText ("h" + String (h), Rectangle<float> (W - 40 - right, y - 12, 40, 11), Justification::bottomRight);
                }
            }
        }
        else
        {
            auto note = [&] (double st, bool octave)
            {
                if (octave || semitonePx >= 4.0f) line (st, octave ? (std::abs (st) < 0.5 ? 0.22f : 0.15f) : 0.06f);
            };
            if (p.pitchGrid == PitchGrid::Scale) forEachScaleNote (p.scale, lo, hi, note);   // may lie between semitones (Pelog)
            else for (int st = (int) std::ceil (lo); st <= (int) std::floor (hi); ++st) note (st, st % 12 == 0);
        }
        const bool freeLines = p.pitchGrid == PitchGrid::Off || p.pitchGrid == PitchGrid::Cents;
        for (int k = (int) std::ceil ((lo + labelMargin) * 100.0 / labelStep - 1e-6) * labelStep;
             k <= (int) std::floor ((hi - labelMargin) * 100.0 + 1e-6); k += labelStep)
        {
            const double st = k / 100.0;
            const float y = yOf (st);
            // Scale / Harmonic keep full lines for their own notes: there a reference is only a tick
            if (! freeLines)       { gg.setColour (ink.withAlpha (0.35f)); gg.fillRect (0.0f, std::round (y), 11.0f, 1.0f); }
            else if (k % 1200 != 0) line (st, 0.07f);
            gg.setColour (ink.withAlpha (0.45f));
            gg.drawText ((k > 0 ? "+" : "") + String (st, k % 100 == 0 ? 0 : 1) + " st",
                         Rectangle<float> (4, y - 12, 60, 11), Justification::bottomLeft);
        }
    }
    else
    {
        gg.setColour (ink.withAlpha (0.45f));
        gg.drawText ("Pitch off (X)", Rectangle<float> (4, 4, 120, 12), Justification::topLeft);
    }
    // pan: the centre (dotted), L / R
    gg.setColour (ink.withAlpha (p.panOn ? 0.16f : 0.08f));
    for (float y = 0; y < H; y += 6) gg.fillRect (std::round (W * 0.5f), y, 1.0f, 3.0f);
    gg.setColour (ink.withAlpha (0.45f));
    if (p.panOn)
    {
        gg.drawText ("L", Rectangle<float> (4, H - 14, 20, 11), Justification::bottomLeft);
        gg.drawText ("R", Rectangle<float> (W - 24, H - 14, 20, 11), Justification::bottomRight);
    }
    else gg.drawText ("Pan off (P)", Rectangle<float> (W - 104, H - 14, 100, 11), Justification::bottomRight);
    show();
}

void FieldComponent::paintSpin (Graphics& g, const Spin& s, double now)
{
    const auto c = centreOf (s);
    const float S = sizeOf (s);
    const int n = jlimit (1, MAX_SQUARES, s.squares);
    // squares of ~14 px on a ring of ~29 px at the original's 90 px; smaller when many would touch
    const float ringR = S * 0.32f, px = std::max (1.5f, S * 0.034f);
    const float sq = n < 2 ? S * 0.155f : std::min (S * 0.155f, 2.0f * ringR * std::sin (MathConstants<float>::pi / (float) n) * 0.68f);
    const float angle = model.phaseOf (s) * MathConstants<float>::twoPi;   // clockwise from 12 o'clock
    const bool flash = now < flashUntil[(size_t) s.slot];
    const bool dark = model.isFieldDark();
    const float alpha = s.mute ? 0.3f : 1.0f;     // muted: 30 % (original)

    // the 12 o'clock mark above it, where its hits happen
    g.setColour ((dark ? Colours::white : Colours::black).withAlpha (0.28f * (s.mute ? 0.5f : 1.0f)));
    const float top = c.y - ringR - sq * 0.85f;
    g.fillRect (c.x - 0.75f, top - 7.0f * scale(), 1.5f, 5.0f * scale());
    if (model.restartPending (s))
    {
        g.setColour (Colour (0xffd97706));
        g.fillEllipse (c.x - 3.0f, top - 13.0f * scale() - 3.0f, 6.0f, 6.0f);
    }

    Path squares;
    for (int k = 0; k < n; ++k)
    {
        Path one;
        one.addRectangle (-sq * 0.5f, -sq * 0.5f, sq, sq);
        const float a = angle + (float) k * MathConstants<float>::twoPi / (float) n;
        one.applyTransform (AffineTransform::rotation (a).translated (c.x + ringR * std::sin (a), c.y - ringR * std::cos (a)));
        squares.addPath (one);
    }
    g.setColour ((flash ? shapeColour (n) : Colours::white).withMultipliedAlpha (alpha));
    g.fillPath (squares);
    g.setColour (Colours::black.withMultipliedAlpha (alpha));
    g.strokePath (squares, PathStrokeType (1.0f));

    Path numeral;
    addNumeral (numeral, n, c, px);   // upright: only the squares turn (owner, 2026-12-21)
    g.setColour (Colours::black.withMultipliedAlpha (alpha));
    g.fillPath (numeral);

    if (model.selected.count (s.id))
    {
        // selection mark (ixi-juce-guide §3): apart from the spin, 3 px outside its squares, blue + white inner line
        const float r = ringR + sq * 0.7071f + 3.0f;
        g.setColour (Colour (0xff2563eb));
        g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 1.0f);
        g.setColour (Colours::white);
        g.drawEllipse (c.x - r + 1.0f, c.y - r + 1.0f, 2 * r - 2.0f, 2 * r - 2.0f, 1.0f);
    }
}

void FieldComponent::paint (Graphics& g)
{
    paintGuides (g);
    const double now = Time::getMillisecondCounterHiRes();
    for (auto& s : model.spins) if (! model.selected.count (s.id)) paintSpin (g, s, now);
    for (auto& s : model.spins) if (model.selected.count (s.id)) paintSpin (g, s, now);   // selected on top
    if (drag == Drag::Sound && moved) paintSoundDrag (g);
    if (fileDropId >= 0) paintTargets (g, model.dropTargets (fileDropId));
    if (drag == Drag::Box && ! box.isEmpty())
    {
        Path rect, dashed;
        rect.addRectangle (box);
        const float dashes[] = { 4.0f, 3.0f };
        PathStrokeType (1.0f).createDashedStroke (dashed, rect, dashes, 2);
        g.setColour (blue.withAlpha (0.07f));
        g.fillRect (box);
        g.setColour (blue);
        g.fillPath (dashed);
    }
    if (model.spins.empty())
    {
        g.setColour ((model.isFieldDark() ? Colours::white : slate700).withAlpha (0.7f));
        g.setFont (sans (13.0f));
        String hint = u8 ("Hold a number key (1\xe2\x80\xa6" "9, 0 = 10) and click here to create a spin, or press Create in the panel.");
        if (model.library.empty()) hint << "\nLoad a sample first: Load Sample(s) in the panel, or drop audio files on the window.";
        g.drawFittedText (hint, getLocalBounds().reduced (40), Justification::centred, 3);
    }
}

void FieldComponent::paintTargets (Graphics& g, const std::vector<int>& ids)
{
    // the spins that will get a sound (right-button drag, audio files dropped): ringed in blue (guide §3)
    for (int id : ids)
        if (const auto* t = model.getSpin (id))
        {
            const float r = sizeOf (*t) * 0.5f + 4.0f;
            const auto c = centreOf (*t);
            g.setColour (blue.withAlpha (0.12f));
            g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
            g.setColour (blue);
            g.drawEllipse (c.x - r, c.y - r, 2 * r, 2 * r, 2.0f);
        }
}

void FieldComponent::paintSoundDrag (Graphics& g)
{
    // the right-button drag: a dotted line from the spin to the pointer, the spins that will get the sound ringed
    const Spin* src = model.getSpin (grabbedId);
    if (src == nullptr) return;
    paintTargets (g, model.soundTargets (grabbedId, soundTarget));
    const auto from = centreOf (*src);
    const float r0 = sizeOf (*src) * 0.5f;
    const float d = from.getDistanceFrom (soundPointer);
    if (d <= r0) return;
    const auto start = from + (soundPointer - from) * (r0 / d);   // from the ring, not over the numeral
    Path line, dotted;
    line.startNewSubPath (start);
    line.lineTo (soundPointer);
    const float dashes[] = { 2.0f, 3.0f };
    PathStrokeType (1.5f).createDashedStroke (dotted, line, dashes, 2);
    g.setColour (blue);
    g.fillPath (dotted);
    g.fillEllipse (start.x - 2.5f, start.y - 2.5f, 5.0f, 5.0f);
    // what the release will do, next to the pointer
    const auto font = sans (11.0f);
    const float w = textWidth (font, soundLabel()) + 14.0f, h = 20.0f;
    const float x = soundPointer.x + 16.0f + w <= (float) getWidth() ? soundPointer.x + 16.0f : soundPointer.x - 10.0f - w;
    const Rectangle<float> pill (x, jlimit (0.0f, jmax (0.0f, (float) getHeight() - h), soundPointer.y + 14.0f), w, h);
    g.setColour (slate900.withAlpha (0.9f));
    g.fillRoundedRectangle (pill, 5.0f);
    g.setColour (Colours::white);
    g.setFont (font);
    g.drawText (soundLabel(), pill, Justification::centred);
}

void FieldComponent::updateSoundAll (bool shift)
{
    const Spin* src = model.getSpin (grabbedId);
    soundAll = shift || (src != nullptr && ! Model::hasSound (*src));
}

// ---------------------------------------------------------------- context menu (guide §3, as Shell's)
void FieldComponent::showSpinMenu (int id)
{
    const Spin* sp = model.getSpin (id);
    if (sp == nullptr) return;
    const int nsel = (int) model.selected.size();
    PopupMenu m, sound, copyTo, copyAllTo, squares, turn;
    m.setLookAndFeel (&getLookAndFeel());   // the app's colours: a menu takes the default ones by itself
    m.addSectionHeader (nsel > 1 ? String (nsel) + " spins"
                                 : "Spin " + String (model.spinNumber (id)) + " (" + String (sp->squares)
                                       + (sp->squares == 1 ? " square)" : " squares)"));
    // the sound (the same items, words and order in every ixi app, guide §3)
    m.addItem (1, sp->mute ? "unmute" : "mute");
    m.addItem (10, "reverse sound", true, sp->reverse);
    m.addItem (4, String::fromUTF8 ("import sound\xe2\x80\xa6"));
    for (size_t i = 0; i < model.library.size(); ++i)
        sound.addItem (100 + (int) i, model.library[i]->name, true, model.library[i]->id == sp->sampleId);
    m.addSubMenu ("sound", sound, ! model.library.empty());
    // the spins have numbers, so this one fits here (guide §3); dragging with the right button does the same
    for (auto& o : model.spins)
        if (o.id != id)
        {
            copyTo.addItem (400 + o.slot, "spin " + String (model.spinNumber (o.id)));
            copyAllTo.addItem (500 + o.slot, "spin " + String (model.spinNumber (o.id)));
        }
    m.addSubMenu ("copy sound to", copyTo, model.spins.size() > 1 && Model::hasSound (*sp));
    m.addSubMenu ("copy all to", copyAllTo, model.spins.size() > 1);
    m.addSeparator();
    // this app's own: playing and the spin's settings
    m.addItem (2, "restart");
    m.addItem (3, "stop sounds");
    for (int k = 1; k <= MAX_SQUARES; ++k) squares.addItem (200 + k, String (k), true, k == sp->squares);
    m.addSubMenu ("squares", squares);
    for (int i = 0; i < (int) std::size (TURN_CHOICES); ++i)
        turn.addItem (300 + i, formatBeats (TURN_CHOICES[i]), true, std::abs (TURN_CHOICES[i] - sp->beats) < 1e-4f);
    m.addSubMenu ("turn", turn);
    m.addItem (5, "full region", sp->regionStart > 0.0f || sp->regionEnd < 1.0f);
    m.addItem (9, nsel > 1 ? "clone spins" : "clone spin", (int) model.spins.size() < MAX_SPINS);
    m.addColouredItem (6, nsel > 1 ? "delete spins" : "delete spin", rose);
    m.addSeparator();
    // the whole field
    m.addItem (7, model.isPlaying() ? "stop" : "play");
    SafePointer<FieldComponent> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, id] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& md = safe->model;
        switch (r)
        {
            case 1: md.toggleMuteSelected(); break;
            case 2: md.restartSelected(); break;
            case 3: md.stopSoundsSelected(); break;
            case 4: if (safe->onImportSound) safe->onImportSound(); break;
            case 5: md.setRegion (0.0f, 1.0f); md.notifyToast (u8 ("Region reset to the whole sample (0% \xe2\x80\x93 100%).")); break;
            case 6: md.deleteSelected(); break;
            case 7: md.togglePlay(); break;
            case 9: safe->cloneSelected(); break;
            case 10: md.toggleReverseSelected(); break;
            default:
                if (r >= 100 && r < 100 + (int) md.library.size()) md.setSampleForSelection (md.library[(size_t) (r - 100)]->id);
                else if (r > 200 && r <= 200 + MAX_SQUARES) md.setSquares (r - 200);
                else if (r >= 300 && r < 300 + (int) std::size (TURN_CHOICES)) md.setTurn (TURN_CHOICES[r - 300]);
                else if (r >= 400 && r < 400 + MAX_SPINS)
                    for (auto& o : md.spins)
                        if (o.slot == r - 400) { md.copySound (id, o.id, false); break; }
                if (r >= 500 && r < 500 + MAX_SPINS)
                    for (auto& o : md.spins)
                        if (o.slot == r - 500) { md.copyAll (id, o.id, false); break; }
                break;
        }
    });
}

void FieldComponent::cloneSelected()
{
    // next to the spin (as Lauki's Clone pad): the widest selected spin plus 8 px to the right
    float w = 0.0f;
    for (auto* s : model.selectedSpins()) w = std::max (w, sizeOf (*s));
    model.cloneSelected ((w + 8.0f) / std::max (1.0f, (float) getWidth()));
}

// ---------------------------------------------------------------- mouse
bool FieldComponent::cancelDrag()
{
    if (drag == Drag::None) return false;
    if (drag == Drag::Spins && moved) model.moveSpins (dragFrom);
    if (drag == Drag::Box) model.setSelection (boxFrom);
    endDrag();
    return true;
}

void FieldComponent::endDrag()
{
    drag = Drag::None;
    soundTarget = -1;
    buttonsUpTicks = 0;
    box = {};
    dragFrom.clear();
    grabbedId = -1;
    startTimerHz (15);
    setMouseCursor (MouseCursor::NormalCursor);
    repaint();
}

void FieldComponent::mouseDown (const MouseEvent& e)
{
    if (drag != Drag::None) endDrag();
    const auto pos = e.position;
    const int id = spinAt (pos);
    const auto mods = e.mods;

    if (mods.isPopupMenu())
    {
        // right button (Ctrl-click on a Mac), guide §3: a click opens the spin's menu at mouse up, a drag takes its
        // sound to another spin. Nothing is selected yet: the drag may go to the selection.
        if (id < 0) return;
        drag = Drag::Sound;
        moved = false;
        grabbedId = id;
        dragStart = soundPointer = pos;
        soundTarget = -1;
        updateSoundAll (mods.isShiftDown());
        startTimerHz (60);
        return;
    }

    const int number = heldNumber ? heldNumber() : 0;
    if (number > 0 && id < 0)
    {
        const auto n = toNorm (pos);
        if (model.createSpin (number, n.x, model.snapY (n.y, pitchStepCents())) >= 0 && onCreatedWithKey) onCreatedWithKey();
        return;
    }

    if (id >= 0)
    {
        if (mods.isShiftDown() || mods.isCommandDown() || mods.isCtrlDown())
        {
            model.toggleSelected (id);
            if (! model.selected.count (id)) return;
        }
        else if (! model.selected.count (id)) model.selectOnly (id);
        else model.setPrimary (id);          // part of the selection: the group can be dragged
        clickedInGroup = model.selected.size() > 1 && ! (mods.isShiftDown() || mods.isCommandDown() || mods.isCtrlDown());
        model.bringToFront (id);
        drag = Drag::Spins;
        moved = false;
        grabbedId = id;
        dragStart = pos;
        dragFrom.clear();
        for (auto* s : model.selectedSpins()) dragFrom.push_back ({ s->id, { s->x, s->y } });
        setMouseCursor (MouseCursor::DraggingHandCursor);
        startTimerHz (60);
        return;
    }

    boxAdds = mods.isShiftDown() || mods.isCommandDown() || mods.isCtrlDown();
    boxBase = boxAdds ? model.selected : std::set<int> {};
    boxFrom = model.selected;
    if (! boxAdds) model.clearSelection();
    drag = Drag::Box;
    dragStart = pos;
    box = {};
    startTimerHz (60);
}

std::vector<std::pair<int, Point<float>>> FieldComponent::draggedPositions (Point<float> delta) const
{
    const float dx = delta.x / std::max (1.0f, (float) getWidth());
    const float dy = -delta.y / std::max (1.0f, (float) getHeight());
    // every dragged spin sticks to the pitch grid on its own (as Lauki's pads): only the vertical axis
    std::vector<std::pair<int, Point<float>>> pos;
    for (auto& [id, from] : dragFrom)
        pos.push_back ({ id, { from.x + dx, model.snapY (jlimit (0.0f, 1.0f, from.y + dy), pitchStepCents()) } });
    return pos;
}

void FieldComponent::mouseDrag (const MouseEvent& e)
{
    if (! e.mods.isAnyMouseButtonDown() && ! ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) { endDrag(); return; }
    if (drag == Drag::Spins)
    {
        if (! moved && e.position.getDistanceFrom (dragStart) < 2.0f) return;
        moved = true;
        model.moveSpins (draggedPositions (e.position - dragStart));
    }
    else if (drag == Drag::Sound)
    {
        if (! moved && e.position.getDistanceFrom (dragStart) < SOUND_DRAG_PX) return;
        if (! moved) setMouseCursor (MouseCursor::CopyingCursor);
        moved = true;
        soundPointer = e.position;
        updateSoundAll (e.mods.isShiftDown());
        const int t = spinAt (e.position);
        soundTarget = t == grabbedId ? -1 : t;
        repaint();
    }
    else if (drag == Drag::Box)
    {
        box = Rectangle<float> (dragStart, e.position);
        std::set<int> ids = boxBase;
        for (auto& s : model.spins)
        {
            const float b = sizeOf (s) * 0.5f;
            if (box.intersects (Rectangle<float> (centreOf (s).x - b, centreOf (s).y - b, 2 * b, 2 * b))) ids.insert (s.id);
        }
        model.setSelection (ids);
        repaint();
    }
}

void FieldComponent::mouseUp (const MouseEvent& e)
{
    if (drag == Drag::Sound)
    {
        const int from = grabbedId;
        const bool all = soundAll;       // what the label says
        const bool click = ! moved && e.position.getDistanceFrom (dragStart) < SOUND_DRAG_PX;
        endDrag();
        if (click)
        {
            // the menu acts on the selection when the spin is part of it
            if (! model.selected.count (from)) model.selectOnly (from);
            showSpinMenu (from);
        }
        else if (all) model.copyAll (from, spinAt (e.position));   // on itself or on the field: nothing
        else model.copySound (from, spinAt (e.position));
        return;
    }
    // a click (no drag) on a spin of a group selects only it, as the original
    const int id = grabbedId;
    const bool selectIt = drag == Drag::Spins && ! moved && clickedInGroup;
    clickedInGroup = false;
    if (drag != Drag::None) endDrag();
    if (selectIt) model.selectOnly (id);
}

void FieldComponent::mouseMove (const MouseEvent& e)
{
    if (drag != Drag::None) return;
    hoverId = spinAt (e.position);
    setMouseCursor (hoverId >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
}

String FieldComponent::getTooltip()
{
    if (drag != Drag::None) return {};
    const auto* s = model.getSpin (hoverId);
    if (s == nullptr) return {};
    const auto* item = model.getSample (s->sampleId);
    const String sound = item != nullptr ? item->name : s->pending ? s->pending->name + " (missing)" : String ("no sample");
    const auto p = model.engineParams();
    const double secs = s->beats * 60.0 / std::max (1.0, model.currentBpm());
    String t;
    t << "Spin " << model.spinNumber (s->id) << ": " << s->squares << (s->squares == 1 ? " hit" : " hits") << " per turn"
      << (s->mute ? " (muted)" : "") << "\n"
      << "sound: " << sound << (s->reverse ? " (reversed)" : "") << "\n"
      << "volume: " << formatDb (s->gainDb) << "\n"
      << "pitch: " << (p.pitchOn ? formatPitch (model.pitchOf (*s)) : String ("off")) << "\n"
      << "pan: " << (p.panOn ? formatPan (s->x * 2.0f - 1.0f) : String ("off")) << "\n"
      << "turn: " << formatBeats (s->beats) << " (" << String (secs, 2) << " s at " << String (model.currentBpm(), 1) << " BPM)";
    return t;
}

} // namespace spindrum
