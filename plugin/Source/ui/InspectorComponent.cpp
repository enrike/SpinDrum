// SpinDrum — right panel. SPDX-License-Identifier: GPL-3.0-or-later
#include "InspectorComponent.h"

namespace spindrum
{
using namespace juce;
using namespace ixi::ui;

// ---------------------------------------------------------------- look: two-value slider
void SpinDrumLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                                            Slider::SliderStyle style, Slider& s)
{
    if (style != Slider::TwoValueHorizontal)
    {
        IxiLookAndFeel::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s);
        return;
    }
    const float cy = (float) y + (float) h * 0.5f;
    auto track = Rectangle<float> ((float) x, cy - 2.0f, (float) w, 4.0f);
    g.setColour (slate200);
    g.fillRoundedRectangle (track, 2.0f);
    g.setColour (fg);
    g.fillRect (Rectangle<float> (minPos, cy - 2.0f, maxPos - minPos, 4.0f));
    const float r = 6.5f;
    for (float p : { minPos, maxPos })
    {
        g.setColour (s.isMouseOverOrDragging() ? slate700 : fg);
        g.fillEllipse (p - r, cy - r, r * 2, r * 2);
        g.setColour (Colours::white);
        g.drawEllipse (p - r + 0.5f, cy - r + 0.5f, r * 2 - 1, r * 2 - 1, 1.0f);
    }
}

// ---------------------------------------------------------------- RegionEditor (from Lauki)
void RegionEditor::setData (const SampleItem* item, float s, float e)
{
    const int id = item != nullptr ? item->id : 0;
    if (id != sampleId) { sampleId = id; cache = {}; }
    hasPeaks = item != nullptr;
    if (item != nullptr) peaks = item->peaks;
    if (! exactlyEqual (s, ts) || ! exactlyEqual (e, te) || cache.isNull()) { ts = s; te = e; repaint(); }
}

RegionEditor::Mode RegionEditor::modeAt (float x) const
{
    const float w = (float) getWidth();
    const float xs = ts * w, xe = te * w;
    if (std::abs (x - xs) <= 7 && x <= xe - 2) return Start;
    if (std::abs (x - xe) <= 7) return End;
    if (std::abs (x - xs) <= 7) return Start;
    if (x > xs && x < xe) return Band;
    return x < xs ? Start : End;
}

void RegionEditor::paint (Graphics& g)
{
    const int w = getWidth(), h = getHeight();
    const String key = String (sampleId) + ":" + String (w) + "x" + String (h);
    if (cache.isNull() || cacheKey != key)
    {
        cacheKey = key;
        const float sc = (float) Component::getApproximateScaleFactorForComponent (this);
        cache = Image (Image::ARGB, std::max (1, roundToInt (w * sc)), std::max (1, roundToInt (h * sc)), true);
        Graphics cg (cache);
        cg.addTransform (AffineTransform::scale (sc));
        cg.fillAll (slate100);
        if (! hasPeaks)
        {
            cg.setColour (slate300);
            cg.drawHorizontalLine (h / 2, 0.0f, (float) w);
        }
        else
        {
            ColourGradient grad (Colour (0xff7c3aed), 0, 0, Colour (0xfff97316), (float) w, 0, false);
            grad.addColour (0.5, Colour (0xffec4899));
            cg.setGradientFill (grad);
            const float bw = (float) w / NUM_PEAKS, cy = h * 0.5f;
            for (int i = 0; i < NUM_PEAKS; ++i)
            {
                const float amp = std::max (0.06f, peaks[(size_t) i]) * (h * 0.82f);
                cg.fillRect (i * bw, cy - amp / 2, std::max (1.0f, bw - 0.5f), amp);
            }
        }
    }
    g.drawImage (cache, getLocalBounds().toFloat());
    const float xs = ts * w, xe = te * w;
    g.setColour (slate900.withAlpha (0.35f));
    g.fillRect (0.0f, 0.0f, xs, (float) h);
    g.fillRect (xe, 0.0f, w - xe, (float) h);
    g.setColour (blue500.withAlpha (mode == Band ? 0.16f : 0.1f));
    g.fillRect (xs, 0.0f, xe - xs, (float) h);
    for (float x : { xs, xe })
    {
        auto r = Rectangle<float> (10.0f, (float) h).withCentre ({ jlimit (5.0f, w - 5.0f, x), h * 0.5f });
        g.setColour (slate900); g.fillRect (r);
        g.setColour (Colours::white); g.drawRect (r, 1.0f);
    }
    g.setColour (slate300);
    g.drawRect (getLocalBounds(), 1);
}

void RegionEditor::mouseMove (const MouseEvent& e)
{
    setMouseCursor (modeAt (e.position.x) == Band ? MouseCursor::DraggingHandCursor : MouseCursor::LeftRightResizeCursor);
}

void RegionEditor::mouseDown (const MouseEvent& e)
{
    mode = modeAt (e.position.x);
    startTs = ts; startTe = te;
    if (mode != Band) mouseDrag (e);
}

void RegionEditor::mouseDrag (const MouseEvent& e)
{
    const float w = (float) std::max (1, getWidth());
    float s = ts, en = te;
    if (mode == Start) s = jlimit (0.0f, en - MIN_REGION, e.position.x / w);
    else if (mode == End) en = jlimit (s + MIN_REGION, 1.0f, e.position.x / w);
    else if (mode == Band)
    {
        const float span = startTe - startTs, d = (float) e.getDistanceFromDragStartX() / w;
        s = startTs + d; en = startTe + d;
        if (s < 0) { s = 0; en = span; }
        if (en > 1) { en = 1; s = 1 - span; }
    }
    else return;
    if (! exactlyEqual (s, ts) || ! exactlyEqual (en, te)) { ts = s; te = en; repaint(); if (onChange) onChange (ts, te); }
}

void RegionEditor::mouseDoubleClick (const MouseEvent&)
{
    ts = 0; te = 1; repaint();
    if (onChange) onChange (0, 1);
}

// ---------------------------------------------------------------- RecMeter (from Lauki)
static constexpr float RM_MIN = -60, RM_MAX = 6, RM_FLOOR = -90, RM_FALL = 22;

float RecMeter::xOf (float db) const
{
    return 1.0f + (jlimit (RM_MIN, RM_MAX, db) - RM_MIN) / (RM_MAX - RM_MIN) * ((float) getWidth() - 2.0f);
}

void RecMeter::update (float pl, float pr, bool st, float thr, double dt)
{
    const double now = Time::getMillisecondCounterHiRes();
    const float lv[2] = { pl > 0 ? 20.0f * std::log10 (pl) : RM_FLOOR, pr > 0 ? 20.0f * std::log10 (pr) : RM_FLOOR };
    for (int i = 0; i < 2; ++i)
    {
        auto& c = chans[i];
        const float v = std::max (RM_FLOOR, lv[i]);
        c.disp = v > c.disp ? v : std::max (RM_FLOOR, c.disp - RM_FALL * (float) dt);
        if (v >= c.hold) { c.hold = v; c.holdUntil = now + 1500; }
        else if (now > c.holdUntil) c.hold = std::max (c.disp, c.hold - RM_FALL * (float) dt);
    }
    stereo = st; threshold = thr;
    String key;
    key << (int) st << roundToInt (xOf (thr)) << "|";
    for (auto& c : chans) key << roundToInt (xOf (c.disp)) << ":" << roundToInt (xOf (c.hold)) << "|";
    if (key != lastKey) { lastKey = key; repaint(); }
}

void RecMeter::paint (Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setColour (Colour (0xff171b22));
    g.fillRoundedRectangle (0, 0, w, h, 2.0f);
    ColourGradient grad (Colour (0xff15803d), xOf (RM_MIN), 0, Colour (0xffb91c1c), xOf (RM_MAX), 0, false);
    const std::pair<float, uint32> stops[] = { { -18.f, 0xff22c55e }, { -9.f, 0xffa3e635 }, { -6.f, 0xfffacc15 }, { -3.f, 0xfffb923c }, { 0.f, 0xffef4444 } };
    for (auto& [db, col] : stops) grad.addColour ((xOf (db) - xOf (RM_MIN)) / (xOf (RM_MAX) - xOf (RM_MIN)), Colour (col));
    const int rows = stereo ? 2 : 1;
    const float gap = 2, bh = (h - 2 - gap * (float) (rows - 1)) / (float) rows;
    for (int i = 0; i < rows; ++i)
    {
        const auto& c = chans[i];
        const float y = 1 + (float) i * (bh + gap);
        if (c.disp > RM_MIN) { g.setGradientFill (grad); g.fillRect (1.0f, y, xOf (c.disp) - 1.0f, bh); }
        if (c.hold > RM_MIN)
        {
            g.setColour (c.hold > 0 ? Colour (0xffef4444) : Colours::white.withAlpha (0.8f));
            g.fillRect (xOf (c.hold) - 1.0f, y, 2.0f, bh);
        }
    }
    g.setColour (Colours::white.withAlpha (0.25f));
    g.fillRect (xOf (0), 1.0f, 1.0f, h - 2);
    if (threshold > kRecThresholdOff + 0.5f)
    {
        g.setColour (Colour (0xfffbbf24));
        g.fillRect (xOf (threshold) - 1.0f, 0.0f, 2.0f, h);
    }
}

// ---------------------------------------------------------------- InspectorContent
static String turnSeconds (float beats, double bpm)
{
    return String (beats * 60.0 / std::max (1.0, bpm), 2) + " s";
}

InspectorContent::InspectorContent (Model& m, AudioProcessorValueTreeState& a, bool isPlugin) : model (m), apvts (a), plugin (isPlugin)
{
    auto add = [this] (std::initializer_list<Component*> cs) { for (auto* c : cs) addAndMakeVisible (c); };
    auto initRow = [&] (ToggleRow& r, const String& name, const String& tip)
    {
        r.name.setText (name);
        r.name.setTooltip (tip);
        add ({ &r.name, &r.seg });
    };

    // ---------------- SPIN
    add ({ &spinHead, &spinBadge, &createBtn, &deleteSpinBtn });
    createBtn.setTooltip ("New spin at the centre of the field with the shape, sound, region, volume and turn shown here (or hold a number key and click on the field)");
    createBtn.onClick = [this] { model.createSpinFromPanel(); };
    deleteSpinBtn.setTooltip ("Delete the selected spins (Del)");
    deleteSpinBtn.onClick = [this] { model.deleteSelected(); };

    shapeLbl.setText ("Shape");
    shapeLbl.setTooltip ("Squares on the ring = hits per turn (keys 1 to 9, 0 = 10, with spins selected)");
    add ({ &shapeLbl });
    for (int i = 0; i < MAX_SQUARES; ++i)
    {
        shapeBtns[(size_t) i] = std::make_unique<Btn> (String (i + 1), Btn::normal(), 10.0f, true);
        shapeBtns[(size_t) i]->setTooltip (String (i + 1) + (i == 0 ? " hit" : " hits") + " per turn (key " + String ((i + 1) % 10) + ")");
        shapeBtns[(size_t) i]->onClick = [this, i] { model.setSquares (i + 1); };
        add ({ shapeBtns[(size_t) i].get() });
    }

    turnLbl.setText ("Turn");
    turnLbl.setTooltip ("Length of one turn in beats: N squares give N hits every turn");
    for (int i = 0; i < (int) std::size (TURN_CHOICES); ++i) turnBox.addItem (formatBeats (TURN_CHOICES[i]), i + 1);
    turnBox.setTooltip ("Length of one turn in beats (at the tempo of the GENERAL card or the host's)");
    turnBox.onChange = [this]
    {
        const int i = turnBox.getSelectedItemIndex();
        if (! updating && i >= 0) model.setTurn (TURN_CHOICES[i]);
    };
    add ({ &turnLbl, &turnBox, &turnVal });

    volLbl.setText ("Volume");
    volLbl.setTooltip ("Volume of the spin (its size on the field). A / W: +1 / -1 dB");
    volSlider.setRange (MIN_DB, MAX_DB, 0.1);
    volSlider.setDoubleClickReturnValue (true, DEFAULT_SPIN_DB);
    volSlider.setTooltip ("Volume of the selected spins (-60 to +6 dB; double-click: -6 dB). A / W: +1 / -1 dB");
    volSlider.onValueChange = [this]
    {
        volVal.setText (formatDb ((float) volSlider.getValue()));
        if (! updating) model.setGainDb ((float) volSlider.getValue());
    };
    add ({ &volLbl, &volSlider, &volVal });

    initRow (muteRow, "Mute (Z)", "Muted spins keep turning without sound (their sounding hits fade out). Right-click a spin: mute");
    muteRow.seg.onChange = [this] (bool on) { if (! updating) model.setMute (on); };
    holdLbl.setText ("Hold (E)");
    holdLbl.setTooltip ("Hold the selected spins while the button (or E) is down");
    holdBtn.setTooltip ("Press and hold: the selected spins stop turning until you let go, and then go on behind where "
                        "they were (as a hand on a record). E does the same while the key is down");
    holdBtn.onStateChange = [this] { model.setKeyHold (holdBtn.isDown()); };
    add ({ &holdLbl, &holdBtn });

    restartBtn.setTooltip ("Restart the selected spins from their first square on the next beat (Q): spins restarted together play together");
    restartBtn.onClick = [this] { model.restartSelected(); };
    stopSoundsBtn.setTooltip ("Fade out the hits of the selected spins that are sounding now (S)");
    stopSoundsBtn.onClick = [this] { model.stopSoundsSelected(); };
    add ({ &restartBtn, &stopSoundsBtn });

    sampleLbl.setText ("Sample");
    sampleBox.setTextWhenNoChoicesAvailable (u8 ("\xe2\x80\x94 Choose or import audio \xe2\x80\x94"));
    sampleBox.setTextWhenNothingSelected (u8 ("\xe2\x80\x94 Choose or import audio \xe2\x80\x94"));
    sampleBox.setTooltip ("The sound of the selected spins (and of new spins)");
    sampleBox.onChange = [this]
    {
        if (updating) return;
        const int i = sampleBox.getSelectedItemIndex();
        if (i >= 0 && i < (int) model.library.size()) model.setSampleForSelection (model.library[(size_t) i]->id);
    };
    loadBtn.setTooltip ("Load audio files into the library (or drop them on the window): the first goes to the selected spins");
    loadBtn.onClick = [this] { if (onLoadSamples) onLoadSamples(); };
    deleteSampleBtn.setTooltip ("Remove the sample shown in the menu from the library (the file stays): the spins that play it go silent");
    deleteSampleBtn.onConfirm = [this]
    {
        const int i = sampleBox.getSelectedItemIndex();
        if (i >= 0 && i < (int) model.library.size()) model.deleteSample (model.library[(size_t) i]->id);
    };
    deleteAllBtn.setTooltip ("Empty the library (the files stay)");
    deleteAllBtn.onConfirm = [this] { model.deleteAllSamples(); };
    add ({ &sampleLbl, &sampleBox, &loadBtn, &deleteSampleBtn, &deleteAllBtn });

    regionLbl.setText ("Region (Start / End)");
    region.setTooltip ("The part of the sample each hit plays: drag the handles or the band; double-click = the whole sample");
    region.onChange = [this] (float s, float e) { model.setRegion (s, e); };
    fullBtn.setTooltip ("The whole sample");
    fullBtn.onClick = [this] { model.setRegion (0, 1); };
    add ({ &regionLbl, &fullBtn, &region, &inLbl, &durLbl, &outLbl });

    // ---------------- GENERAL
    add ({ &generalHead, &clockBadge });
    tempoLbl.setText ("Tempo");
    tempoSlider.setRange (MIN_BPM, MAX_BPM, 0.1);
    tempoSlider.setDoubleClickReturnValue (true, 120.0);
    tempoSlider.setTooltip (plugin ? "Tempo when the host gives none (in a DAW the host's tempo is used)" : "Tempo in BPM (double-click: 120)");
    tempoSlider.onValueChange = [this] { if (! updating) setParam ("tempo", (float) tempoSlider.getValue()); syncParams(); };
    add ({ &tempoLbl, &tempoSlider, &tempoVal });
    initRow (syncRow, "Sync to host", "On: while the host plays, every spin is placed by the song position, so the hits fall on the beats "
                                      "and a song plays the same every time. Off: the spins turn freely at the tempo");
    syncRow.seg.onChange = [this] (bool on) { if (! updating) setParam ("sync", on ? 1.0f : 0.0f); syncParams(); };
    pauseBtn.setTooltip ("Hold or resume every spin (Space)");
    pauseBtn.onClick = [this] { model.togglePause(); };
    stopAllBtn.setTooltip ("Fade out every sound (Esc); the spins go on turning");
    stopAllBtn.onClick = [this] { model.stopAll(); };
    add ({ &pauseBtn, &stopAllBtn });

    pitchLbl.setText ("Pitch Range");
    pitchLbl.setTooltip ("Pitch at the bottom and top of the field, in semitones (0 = the sample as it is)");
    pitchScale.setFont (mono (9.0f));
    pitchScale.setColour (muted);
    pitchRange.setRange (-36, 36, 1);
    pitchRange.setTooltip ("Bottom = minimum, top = maximum (-36 to +36 st). Double-click: reset to +/-12 st");
    pitchRange.onValueChange = [this]
    {
        if (updating) return;
        int lo = (int) pitchRange.getMinValue(), hi = (int) pitchRange.getMaxValue();
        if (hi <= lo) { if (pitchRange.getThumbBeingDragged() == 1) lo = hi - 1; else hi = lo + 1; }
        setParam ("pitchMin", (float) lo);
        setParam ("pitchMax", (float) hi);
        syncParams();
    };
    pitchRange.addMouseListener (this, false);
    add ({ &pitchLbl, &pitchVal, &pitchRange, &pitchScale });

    gridLbl.setText ("Grid");
    for (int i = 0; i < kNumPitchGrids; ++i) gridBox.addItem (kPitchGridNames[i], i + 1);
    gridBox.setTooltip ("What a dragged spin sticks to (pitch only). Scale and Harmonic also keep every spin's pitch on the grid");
    gridBox.onChange = [this]
    {
        const int g = gridBox.getSelectedItemIndex();
        if (updating || g < 0) return;
        setParam ("pitchGrid", (float) g);
        static const char* msg[] = { "Pitch grid off: spins move freely.",
                                     "Spins snap to the cent marks.",
                                     "Every spin plays in the scale (root = each sample's own pitch).",
                                     "Every spin plays on the harmonic series of the lowest pitch of the range." };
        model.notifyToast (msg[g]);
        syncParams();
    };
    for (int i = 0; i < kNumScales; ++i) scaleBox.addItem (kScales[i].name, i + 1);
    scaleBox.setTooltip ("Scale of the Scale grid. Its root is each sample's own pitch (0 st)");
    scaleBox.onChange = [this]
    {
        const int sc = scaleBox.getSelectedItemIndex();
        if (updating || sc < 0) return;
        setParam ("scale", (float) sc);
        syncParams();
    };
    add ({ &gridLbl, &gridBox, &scaleBox });
    initRow (pitchRow, "Pitch (X)", "On: the height of a spin sets its pitch. Off: every sample plays as it is");
    pitchRow.seg.onChange = [this] (bool on) { if (! updating) setParam ("pitchOn", on ? 1.0f : 0.0f); syncParams(); };
    initRow (panRow, "Pan (P)", "On: left / right on the field = stereo pan. Off: every spin in the centre");
    panRow.seg.onChange = [this] (bool on) { if (! updating) setParam ("panOn", on ? 1.0f : 0.0f); syncParams(); };

    bgLbl.setText ("Background");
    bgBtn.onClick = [this]
    {
        auto cs = std::make_unique<ColourSelector> (ColourSelector::showColourspace | ColourSelector::showSliders);
        cs->setCurrentColour (model.background, dontSendNotification);
        cs->setSize (240, 260);
        struct L : ChangeListener
        {
            Model& m;
            explicit L (Model& x) : m (x) {}
            void changeListenerCallback (ChangeBroadcaster* b) override
            {
                m.background = static_cast<ColourSelector*> (b)->getCurrentColour().withAlpha (1.0f);
                m.notifySettings();
            }
        };
        static std::unique_ptr<L> listener;
        listener = std::make_unique<L> (model);
        cs->addChangeListener (listener.get());
        CallOutBox::launchAsynchronously (std::move (cs), bgBtn.getScreenBounds(), nullptr);
    };
    guidesBtn.setTooltip ("Show or hide the pitch lines, the pan centre and their labels (G)");
    guidesBtn.onClick = [this] { if (onToggleGuides) onToggleGuides(); };
    add ({ &bgLbl, &bgBtn, &guidesBtn });

    // ---------------- SAMPLING (from Lauki)
    add ({ &samplingHead, &recBadge, &recMeter });
    recMeter.setTooltip ("Level of the chosen source (the amber mark is the Start at level)");
    recSourceLbl.setText ("Source");
    for (int i = 0; i < kNumRecSources; ++i) recSourceBox.addItem (kRecSourceNames[i], i + 1);
    recSourceBox.setTooltip ("What to record: an input of the sound card (in a plugin, of the host), SpinDrum's output or both");
    recSourceBox.onChange = [this] { if (! updating) model.setRecSource ((RecSource) recSourceBox.getSelectedItemIndex()); };
    recStartLbl.setText ("Start at");
    recThreshold.setRange (kRecThresholdOff, 0.0, 1.0);
    recThreshold.setTooltip ("Wait until the sound reaches this level (all the way left = start at once)");
    recThreshold.onValueChange = [this] { if (! updating) model.setRecThresholdDb ((float) recThreshold.getValue()); };
    recBtn.setTooltip ("Start / stop sampling (R): saved to Music/SpinDrum/recordings and added to the library");
    recBtn.onClick = [this] { model.toggleRecorder(); };
    add ({ &recSourceLbl, &recSourceBox, &recStartLbl, &recThreshold, &recStartVal, &recBtn });

    // ---------------- SETTINGS & SESSIONS (ixi template)
    add ({ &settingsHead, &sessionRow });
    sessionRow.onSelect = [this] (int i) { model.notifyToast (model.selectSession (i)); };
    sessionRow.onRemove = [this] (int i) { model.notifyToast (model.store.remove (i)); rebuildSessions(); };
    sessionRow.onSave = [this] { if (onSaveSession) onSaveSession(); };
    sessionRow.onImport = [this] { if (onImportSession) onImportSession(); };
    sessionRow.onNew = [this] { model.newSession(); };
    sessionRow.onReset = [this] { model.resetToDefault(); };

    model.addListener (this);
    rebuildSampleList();
    rebuildSessions();
    syncRecorder();
    setSize (300, 900);
    syncFromModel();
    syncParams();
}

InspectorContent::~InspectorContent() { model.removeListener (this); }

void InspectorContent::rebuildSampleList()
{
    const ScopedValueSetter<bool> svs (updating, true);
    sampleBox.clear (dontSendNotification);
    for (size_t i = 0; i < model.library.size(); ++i) sampleBox.addItem (model.library[i]->name, (int) i + 1);
    deleteAllBtn.setEnabled (! model.library.empty());
}

void InspectorContent::rebuildSessions()
{
    const ScopedLock sl (model.store.lock);
    sessionRow.setSessions (model.store.displayNames(), model.store.selectedIndex());
}

void InspectorContent::syncFromModel()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const auto& c = model.current;
    const int nsel = (int) model.selected.size();
    const Spin* p = model.primary();
    if (nsel == 0) spinBadge.set ("NEW SPINS", Badge::Tone::neutral);
    else if (nsel == 1 && p != nullptr) spinBadge.set ("SPIN " + String (model.spinNumber (p->id)), Badge::Tone::info);
    else spinBadge.set (String (nsel) + " SELECTED", Badge::Tone::info);
    spinBadge.setTooltip (nsel == 0 ? "Nothing selected: these values are for the next spins you create"
                                    : "Changes here apply to every selected spin (and to the next ones you create)");
    deleteSpinBtn.setEnabled (nsel > 0);
    restartBtn.setEnabled (nsel > 0);
    stopSoundsBtn.setEnabled (nsel > 0);
    holdBtn.setEnabled (nsel > 0);
    createBtn.setEnabled ((int) model.spins.size() < MAX_SPINS);
    createBtn.setButtonText ("Create (" + String (c.squares) + ")");

    for (int i = 0; i < MAX_SQUARES; ++i) shapeBtns[(size_t) i]->setStyle (i + 1 == c.squares ? Btn::dark() : Btn::normal());
    int turnIdx = -1;
    for (int i = 0; i < (int) std::size (TURN_CHOICES); ++i) if (std::abs (TURN_CHOICES[i] - c.beats) < 1e-4f) turnIdx = i;
    if (turnIdx >= 0) turnBox.setSelectedItemIndex (turnIdx, dontSendNotification);
    else turnBox.setText (formatBeats (c.beats), dontSendNotification);
    turnVal.setText (turnSeconds (c.beats, model.currentBpm()));
    volSlider.setValue (c.gainDb, dontSendNotification);
    volVal.setText (formatDb (c.gainDb));
    muteRow.seg.setState (c.mute);

    int sampleIdx = -1;
    for (size_t i = 0; i < model.library.size(); ++i) if (model.library[i]->id == c.sampleId) sampleIdx = (int) i;
    if (sampleIdx >= 0) sampleBox.setSelectedItemIndex (sampleIdx, dontSendNotification);
    else sampleBox.setSelectedId (0, dontSendNotification);
    if (sampleIdx < 0 && c.pending) sampleBox.setText (c.pending->name + " (missing)", dontSendNotification);
    deleteSampleBtn.setEnabled (sampleIdx >= 0);
    deleteAllBtn.setEnabled (! model.library.empty());
    const auto* item = model.getSample (c.sampleId);
    region.setData (item, c.regionStart, c.regionEnd);
    const double dur = item != nullptr ? item->duration : 0.0;
    inLbl.setText (item != nullptr ? String (c.regionStart * dur, 3) + " s" : String ("--"));
    outLbl.setText (item != nullptr ? String (c.regionEnd * dur, 3) + " s" : String ("--"));
    durLbl.setText (item != nullptr ? String ((c.regionEnd - c.regionStart) * dur, 3) + " s of " + String (dur, 2) : String());

    bgBtn.setStyle ({ model.background, model.background.brighter (0.1f), line, slate700 });
    bgBtn.setTooltip ("Field colour #" + model.background.toDisplayString (false).toLowerCase() + ". Click to change it");
    setGuidesText (model.guidesVisible);
    pauseBtn.setStyle (model.paused.load() ? Btn::active() : Btn::normal());
    pauseBtn.setButtonText (model.paused.load() ? "Resume all (Space)" : "Pause all (Space)");
}

void InspectorContent::syncParams()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const float tempo = model.param ("tempo");
    tempoSlider.setValue (tempo, dontSendNotification);
    const double bpm = model.currentBpm();
    const bool hostTempo = plugin && std::abs (bpm - tempo) > 0.05;
    tempoVal.setText (String (hostTempo ? bpm : tempo, 1) + (hostTempo ? " host" : " BPM"));
    tempoSlider.setEnabled (! hostTempo);
    const bool sync = model.param ("sync") >= 0.5f;
    syncRow.seg.setState (sync);
    syncRow.seg.setEnabled (plugin);
    syncRow.name.setColour (plugin ? slate700 : slate400);
    if (! plugin) clockBadge.set ("FREE", Badge::Tone::neutral);
    else if (model.isSynced()) clockBadge.set ("FOLLOWING HOST", Badge::Tone::ok);
    else clockBadge.set (sync ? "FREE (HOST STOPPED)" : "FREE", Badge::Tone::neutral);
    clockBadge.setTooltip (plugin ? "Where the spins take their time from now" : "The standalone always runs on its own tempo");

    const int lo = (int) std::lround (model.param ("pitchMin")), hi = (int) std::lround (model.param ("pitchMax"));
    pitchRange.setMinAndMaxValues (lo, std::max (hi, lo + 1), dontSendNotification);
    pitchVal.setText ((lo > 0 ? "+" : "") + String (lo) + " to " + (hi > 0 ? "+" : "") + String (hi) + " st");
    const int g = (int) std::lround (model.param ("pitchGrid"));
    gridBox.setSelectedItemIndex (g, dontSendNotification);
    scaleBox.setSelectedItemIndex ((int) std::lround (model.param ("scale")), dontSendNotification);
    scaleBox.setEnabled (g == (int) PitchGrid::Scale);
    pitchRow.seg.setState (model.param ("pitchOn") >= 0.5f);
    panRow.seg.setState (model.param ("panOn") >= 0.5f);
    turnVal.setText (turnSeconds (model.current.beats, bpm));
}

void InspectorContent::mouseDoubleClick (const MouseEvent& e)
{
    if (e.eventComponent == &pitchRange)
    {
        setParam ("pitchMin", -12.0f);
        setParam ("pitchMax", 12.0f);
        syncParams();
    }
}

void InspectorContent::syncRecorder()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const bool active = model.isRecorderActive();
    recSourceBox.setSelectedItemIndex ((int) model.recSource(), dontSendNotification);
    recSourceBox.setEnabled (! active);
    const float thr = model.recThresholdDb();
    recThreshold.setValue (thr, dontSendNotification);
    recStartVal.setText (thr <= kRecThresholdOff + 0.5f ? String ("off") : String (roundToInt (thr)) + " dB");
    lastRecTick = 0;
    tick();
}

void InspectorContent::tick()
{
    const double now = Time::getMillisecondCounterHiRes();
    float l = 0, r = 0;
    model.recorder.takePeaks (l, r);
    recMeter.update (l, r, model.recorder.sourceIsStereo (model.recSource()), model.recThresholdDb(), 1.0 / 15.0);
    if (now - lastRecTick >= 250)
    {
        lastRecTick = now;
        const auto st = model.recorder.getState();
        const double secs = model.recorder.recordedSeconds();
        const String t = String ((int) secs / 60) + ":" + String (std::fmod (secs, 60.0), 1).paddedLeft ('0', 4);
        recBlink = ! recBlink;
        if (st == SampleRecorder::State::Recording)
        {
            recBadge.set (u8 ("\xe2\x97\x8f REC ") + t, Badge::Tone::bad);
            recBtn.setStyle (Btn::rec());
            recBtn.setButtonText (u8 (recBlink ? "\xe2\x96\xa0 " : "   ") + "Stop (R)");
        }
        else if (st == SampleRecorder::State::Waiting)
        {
            recBadge.set ("WAITING", Badge::Tone::warn);
            recBtn.setStyle (Btn::active());
            recBtn.setButtonText (u8 ("Waiting\xe2\x80\xa6 (R to cancel)"));
        }
        else
        {
            recBadge.set ("READY", Badge::Tone::neutral);
            recBtn.setStyle (Btn::danger());
            recBtn.setButtonText (u8 ("\xe2\x97\x8f Sample (R)"));
        }
        const int bw = recBadge.getIdealWidth();
        if (recBadge.getWidth() != bw && ! cards.empty())
            recBadge.setBounds (recBadge.getRight() - bw, recBadge.getY(), bw, recBadge.getHeight());
        // the tempo can come from the host: keep the labels that depend on it fresh
        syncParams();
    }
    // held by the button or by E: the button shows it
    const bool held = model.isKeyHold() && ! model.selectedSpins().empty();
    if (held != holdShown) { holdShown = held; holdBtn.setStyle (held ? Btn::active() : Btn::normal()); }
}

void InspectorContent::paint (Graphics& g)
{
    for (auto& c : cards) paintCard (g, c);
    for (auto& [ci, y] : separators) if (ci < (int) cards.size()) paintSeparator (g, cards[(size_t) ci], y);
    g.setColour (muted);
    g.setFont (mono (9.0f));
    const auto sr = pitchScale.getBounds();
    g.drawText ("-36", sr, Justification::centredLeft);
    g.drawText ("0 st", sr, Justification::centred);
    g.drawText ("+36", sr, Justification::centredRight);
}

void InspectorContent::resized()
{
    const int W = getWidth();
    cards.clear();
    separators.clear();
    constexpr int cardGap = 6, cardPad = 8, btnH = 24, btnGap = 5, rowH = 24, regionH = 28;
    int y = cardGap;
    const int x0 = 8, cw = W - 16, ix = x0 + 10, iw = cw - 20;
    auto sep = [&] { y += 6; separators.push_back ({ (int) cards.size(), y }); y += 5; };
    auto head = [&] (Heading& h, Badge* b)
    {
        h.setBounds (ix, y, h.getIdealWidth(), 14);
        if (b != nullptr) { const int bw = b->getIdealWidth(); b->setBounds (ix + iw - bw, y - 1, bw, 16); }
        y += 14 + 6;
    };
    auto row = [&] (ToggleRow& r)
    {
        r.name.setBounds (ix, y + 2, iw - 84, 20);
        r.seg.setBounds (ix + iw - 76, y + 2, 76, 20);
        y += rowH;
    };
    auto two = [&] (Component& a, Component& b)
    {
        const int w2 = (iw - 6) / 2;
        a.setBounds (ix, y, w2, btnH);
        b.setBounds (ix + iw - w2, y, w2, btnH);
        y += btnH + btnGap;
    };
    auto labelled = [&] (Txt& lbl, Component& c, Component* value, int lw, int vw, int h)
    {
        lbl.setBounds (ix, y, lw, h);
        if (value != nullptr) value->setBounds (ix + iw - vw, y, vw, h);
        c.setBounds (ix + lw + 6, y, iw - lw - 6 - (value != nullptr ? vw + 6 : 0), h);
        y += h;
    };

    // ---- SPIN
    int top = y;
    y += cardPad;
    head (spinHead, &spinBadge);
    two (createBtn, deleteSpinBtn);
    y -= btnGap;
    sep();
    {
        shapeLbl.setBounds (ix, y, 44, 22);
        const int bx = ix + 48, bw = (iw - 48 - 9 * 3) / 10;
        for (int i = 0; i < MAX_SQUARES; ++i) shapeBtns[(size_t) i]->setBounds (bx + i * (bw + 3), y, bw, 22);
        y += 22 + 6;
    }
    labelled (turnLbl, turnBox, &turnVal, 44, 52, 22);
    y += 6;
    labelled (volLbl, volSlider, &volVal, 44, 60, 20);
    sep();
    y -= 2;
    row (muteRow);
    separators.push_back ({ (int) cards.size(), y });
    holdLbl.setBounds (ix, y + 2, iw - 84, 20);
    holdBtn.setBounds (ix + iw - 76, y + 2, 76, 20);
    y += rowH;
    y += 4;
    two (restartBtn, stopSoundsBtn);
    y -= btnGap;
    sep();
    labelled (sampleLbl, sampleBox, nullptr, 44, 0, 24);
    y += 5;
    {
        auto r = Rectangle<int> (ix, y, iw, btnH);
        const int small = (iw - 12) / 4;
        deleteAllBtn.setBounds (r.removeFromRight (small));
        r.removeFromRight (6);
        deleteSampleBtn.setBounds (r.removeFromRight (small));
        r.removeFromRight (6);
        loadBtn.setBounds (r);
        y += btnH;
    }
    sep();
    regionLbl.setBounds (ix, y, iw - 50, 18);
    fullBtn.setBounds (ix + iw - 40, y, 40, 18);
    y += 21;
    region.setBounds (ix, y, iw, regionH);
    y += regionH + 3;
    inLbl.setBounds (ix, y, iw / 3, 12);
    durLbl.setBounds (ix + iw / 6, y, iw * 2 / 3, 12);
    outLbl.setBounds (ix + iw - iw / 3, y, iw / 3, 12);
    y += 12 + cardPad;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // ---- GENERAL
    top = y;
    y += cardPad;
    head (generalHead, &clockBadge);
    labelled (tempoLbl, tempoSlider, &tempoVal, 44, 72, 20);
    y += 2;
    row (syncRow);
    y += 2;
    two (pauseBtn, stopAllBtn);
    y -= btnGap;
    sep();
    row (pitchRow);
    separators.push_back ({ (int) cards.size(), y });
    row (panRow);
    y += cardPad - 2;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // ---- SAMPLING
    top = y;
    y += cardPad;
    {
        const int bw = recBadge.getIdealWidth();
        recBadge.setBounds (ix + iw - bw, y - 1, bw, 16);
        const int titleW = samplingHead.getIdealWidth() + 8;
        samplingHead.setBounds (ix, y, titleW, 14);
        const int slotW = (int) std::ceil (textWidth (mono (9.0f), u8 ("\xe2\x97\x8f REC 0:00.0"))) + 14;
        recMeter.setBounds (ix + titleW, y + 2, iw - titleW - slotW - 8, 10);
        y += 14 + 6;
    }
    labelled (recSourceLbl, recSourceBox, nullptr, 52, 0, 22);
    y += 6;
    labelled (recStartLbl, recThreshold, &recStartVal, 52, 50, 20);
    y += 6;
    recBtn.setBounds (ix, y, iw, 26);
    y += 26 + cardPad;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // ---- SETTINGS & SESSIONS
    top = y;
    y += cardPad;
    head (settingsHead, nullptr);
    sessionRow.setBounds (ix, y, iw, ixi::SessionRow::idealHeight);
    y += ixi::SessionRow::idealHeight;
    sep();
    pitchLbl.setBounds (ix, y, iw - 100, 16);
    pitchVal.setBounds (ix + iw - 100, y, 100, 16);
    y += 16;
    pitchRange.setBounds (ix - 5, y, iw + 10, 22);
    y += 21;
    pitchScale.setBounds (ix, y, iw, 12);
    y += 12 + 4;
    {
        auto r = Rectangle<int> (ix, y, iw, 22);
        gridLbl.setBounds (r.removeFromLeft (38));
        r.removeFromLeft (6);
        gridBox.setBounds (r.removeFromLeft (92));
        r.removeFromLeft (6);
        scaleBox.setBounds (r);
        y += 22 + 2;
    }
    y -= 2;
    sep();
    {
        const int half = (iw - 6) / 2;
        bgLbl.setBounds (ix, y, 66, btnH);
        bgBtn.setBounds (ix + 68, y + 2, 26, btnH - 4);
        guidesBtn.setBounds (ix + iw - half, y, half, btnH);
        y += btnH + cardPad;
    }
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;
    contentHeight = y;
    ignoreUnused (btnGap);
    repaint();
}

} // namespace spindrum
