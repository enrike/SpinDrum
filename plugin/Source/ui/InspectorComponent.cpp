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
    // a click on the background, a label or a button: or JUCE gives the focus to the first menu (Turn), and it takes the arrows
    setMouseClickGrabsKeyboardFocus (false);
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
    // follows the badge (guide §3): the selected spins at once; all of them, with none selected, only after "Sure?"
    deleteSpinBtn.asks = [this] { return model.selected.empty(); };
    deleteSpinBtn.minGapMs = 600;
    deleteSpinBtn.onConfirm = [this] { model.deleteCard(); };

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
    volSlider.onDefault = [this] { model.resetGainDb(); };
    volSlider.setTooltip ("Volume (-60 to +6 dB; double-click: -6 dB). With several spins it shows the loudest and moves them all, keeping the mix. A / W: +1 / -1 dB");
    volSlider.onValueChange = [this]
    {
        volVal.setText (formatDb ((float) volSlider.getValue()));
        if (! updating) model.setGainDb ((float) volSlider.getValue());
    };
    add ({ &volLbl, &volSlider, &volVal });

    initRow (muteRow, "Mute (Z)", "Muted spins keep turning without sound (their sounding hits fade out). Also in the spin's right-click menu");
    muteRow.seg.onChange = [this] (bool on) { if (! updating) model.setMute (on); };
    initRow (reverseRow, "Reverse", "The sound plays backwards, from the end of its region to its start. Also in the spin's right-click menu");
    reverseRow.seg.onChange = [this] (bool on) { if (! updating) model.setReverse (on); };
    holdLbl.setText ("Hold (E)");
    holdLbl.setTooltip ("Hold the spins of this card while the button (or E) is down");
    holdBtn.setTooltip ("Press and hold: the selected spins (all, with none selected) stop turning until you let go, and then go on behind where "
                        "they were (as a hand on a record). E does the same while the key is down");
    holdBtn.onStateChange = [this] { model.setKeyHold (holdBtn.isDown()); };
    add ({ &holdLbl, &holdBtn });

    restartBtn.setTooltip ("Restart the selected spins (all, with none selected) from their first square on the next beat (Q): spins restarted together play together");
    restartBtn.onClick = [this] { model.restartSelected(); };
    stopSoundsBtn.setTooltip ("Fade out the hits of the selected spins (all, with none selected) that are sounding now (S)");
    stopSoundsBtn.onClick = [this] { model.stopSoundsSelected(); };
    add ({ &restartBtn, &stopSoundsBtn });

    sampleLbl.setText ("Sample");
    sampleBox.setTextWhenNoChoicesAvailable (u8 ("\xe2\x80\x94 Choose or import audio \xe2\x80\x94"));
    sampleBox.setTextWhenNothingSelected (u8 ("\xe2\x80\x94 Choose or import audio \xe2\x80\x94"));
    sampleBox.setTooltip ("The sound of the selected spins, or of all of them with none selected (and of new spins)");
    sampleBox.onChange = [this]
    {
        if (updating) return;
        const int i = sampleBox.getSelectedItemIndex();
        if (i >= 0 && i < (int) model.library.size()) model.setSampleForSelection (model.library[(size_t) i]->id);
    };
    loadBtn.setTooltip ("Load audio files into the library (or drop them on the window): the first goes to the selected spins; with none selected, only to the next ones you create");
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

    region.editor.onChange = [this] (float s, float e) { model.setRegion (s, e); };
    region.editor.onReset = [this] { model.notifyToast (u8 ("Region reset to the whole sample (0% \xe2\x80\x93 100%).")); };
    add ({ &region });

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

    imageLbl.setText ("Image");
    imageBtn.onClick = [this] { if (onLoadImage) onLoadImage(); };
    imageXBtn.setTooltip ("Remove the image");
    imageXBtn.onClick = [this] { model.removeFieldImage(); };
    amountLbl.setText ("Amount");
    imageAmount.setRange (0, 100, 0);              // pixel by pixel (guide §3); the text is rounded
    imageAmount.setDoubleClickReturnValue (true, ixi::BackImage::kDefaultAmount * 100.0);
    imageAmount.setTooltip ("How much of the image is seen over the background colour (double-click: 35 %)");
    imageAmount.onValueChange = [this] { if (! updating) model.setImageAmount ((float) imageAmount.getValue() / 100.0f); };
    fitLbl.setText ("Fit");
    fitLbl.setTooltip ("Stretch: the whole image, each spin stays on the same point of it when the window changes size. "
                         "Crop: fills the field and keeps the proportions");
    imageFit.onChange = [this] (bool crop) { if (! updating) model.setImageCrop (crop); };
    add ({ &imageLbl, &imageBtn, &imageXBtn, &amountLbl, &imageAmount, &amountVal, &fitLbl, &imageFit });

    // ---------------- SAMPLING (from Lauki)
    add ({ &samplingHead, &recBadge, &recMeter });
    recMeter.setTooltip ("Level of the chosen source (the amber mark is the Start at level)");
    recSourceLbl.setText ("Source");
    for (int i = 0; i < kNumRecSources; ++i) recSourceBox.addItem (kRecSourceNames[i], i + 1);
    recSourceBox.setTooltip ("What to record: an input of the sound card (in a plugin, of the host), SpinDrum's output or both");
    recSourceBox.onChange = [this] { if (! updating) model.setRecSource ((RecSource) recSourceBox.getSelectedItemIndex()); };
    recGainLbl.setText ("Gain");
    recGain.setRange (kRecGainMin, kRecGainMax, 0.1);
    recGain.setTooltip ("Gain of the chosen source, before the meter and Start at (-24 to +24 dB, one per source; double-click: "
                        "its default). With the SpinDrum output, +6 dB makes the recording play as loud as what was sampled");
    recGain.onValueChange = [this] { if (! updating) model.setRecGainDb ((float) recGain.getValue()); };
    recStartLbl.setText ("Start at");
    recThreshold.setRange (kRecThresholdOff, 0.0, 0.0);
    recThreshold.setTooltip ("Wait until the sound reaches this level (all the way left = start at once)");
    recThreshold.onValueChange = [this] { if (! updating) model.setRecThresholdDb ((float) recThreshold.getValue()); };
    recBtn.setTooltip ("Start / stop sampling (R): saved to Music/SpinDrum/recordings and added to the library");
    recBtn.onClick = [this] { model.toggleRecorder(); };
    add ({ &recSourceLbl, &recSourceBox, &recGainLbl, &recGain, &recGainVal, &recStartLbl, &recThreshold, &recStartVal, &recBtn });

    // ---------------- SESSIONS (ixi template) and SETTINGS
    add ({ &sessionsHead, &sessionsBadge, &sessionRow, &settingsHead, &settingsBadge, &resetBtn });
    samplingHead.onToggle = [this] { model.toggleCard (Model::FoldSampling); };
    sessionsHead.onToggle = [this] { model.toggleCard (Model::FoldSessions); };
    settingsHead.onToggle = [this] { model.toggleCard (Model::FoldSettings); };
    samplingHead.alsoOn (recMeter);
    samplingHead.alsoOn (recBadge);
    sessionsHead.alsoOn (sessionsBadge);
    settingsHead.alsoOn (settingsBadge);
    resetBtn.setTooltip ("Back to the default settings (keeps the spins, the samples and the session list)");
    resetBtn.onConfirm = [this] { model.resetToDefault(); };
    sessionRow.onSelect = [this] (int i) { const auto msg = model.selectSession (i); model.notifyToast (msg, model.store.messageIsError); };
    sessionRow.onRemove = [this] (int i) { model.notifyToast (model.store.remove (i)); rebuildSessions(); };
    sessionRow.onSave = [this] { if (onSaveSession) onSaveSession(); };
    sessionRow.onImport = [this] { if (onImportSession) onImportSession(); };
    sessionRow.onNew = [this] { model.newSession(); };

    model.addListener (this);
    rebuildSampleList();
    rebuildSessions();
    syncRecorder();
    setSize (300, 900);
    syncFromModel();
    syncParams();
    syncFolds();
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
    syncFoldBadges();
}

void InspectorContent::syncFolds()
{
    if (shownOpen == model.cardOpen && shownImage == model.hasFieldImage()) return;
    shownOpen = model.cardOpen;
    shownImage = model.hasFieldImage();
    resized();
    if (onHeightChanged) onHeightChanged();
}

void InspectorContent::syncImage()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const auto& im = model.fieldImage;
    String t = shownImage ? im.name : String ("Load Image");
    for (int n = im.name.length() - 1; shownImage && n > 0 && textWidth (sans (11.0f), t) > (float) imageBtn.getWidth() - 14.0f; --n)
        t = im.name.substring (0, n).trimEnd() + u8 (IXI_ELLIPSIS);
    imageBtn.setButtonText (t);
    imageBtn.setTooltip (shownImage ? im.name + ". Click to choose another image"
                                    : String ("A picture of yours behind the field (PNG or JPG): a score, a graphic score, a map, a photo to play over. "
                                              "You can also drop it on the window"));
    imageAmount.setValue (im.amount * 100.0f, dontSendNotification);
    amountVal.setText (String (roundToInt (im.amount * 100.0f)) + " %");
    imageFit.setState (im.crop);
}

/** What SESSIONS and SETTINGS tell with their card closed. */
void InspectorContent::syncFoldBadges()
{
    auto show = [this] (Badge& b, const ixi::ui::FoldHead& head, bool closed, const String& full, const String& tip)
    {
        b.setVisible (closed && full.isNotEmpty());
        if (! b.isVisible()) return;
        const int right = head.getRight() - 10, room = right - (head.getX() + head.getTextEnd()) - 8;
        String t = full;
        for (int n = full.length() - 1; n > 0 && textWidth (mono (9.0f), t) + 15 > (float) room; --n)
            t = full.substring (0, n).trimEnd() + u8 (IXI_ELLIPSIS);
        b.set (t, Badge::Tone::neutral);
        b.setTooltip (tip);
        b.setBounds (right - b.getIdealWidth(), head.getY() + ixi::ui::FoldHead::kPad - 1, b.getIdealWidth(), 16);
    };
    {
        const ScopedLock sl (model.store.lock);
        const auto names = model.store.displayNames();
        const int i = model.store.selectedIndex();
        const String name = names.isEmpty() ? String ("No sessions") : i < 0 ? String ("None selected") : names[i];
        show (sessionsBadge, sessionsHead, ! shownOpen[Model::FoldSessions], name, "The selected session: " + name);
    }
    const auto grid = pitchGridFromIndex ((int) std::lround (model.param ("pitchGrid")));
    show (settingsBadge, settingsHead, ! shownOpen[Model::FoldSettings],
          grid == PitchGrid::Off ? String() : grid == PitchGrid::Scale ? String (kScales[clampScale ((int) std::lround (model.param ("scale")))].name)
                                                                       : String (kPitchGridNames[(int) grid]),
          "The pitch grid");
}

void InspectorContent::syncFromModel()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const auto& c = model.current;
    const int nsel = (int) model.selected.size();
    const Spin* p = model.primary();
    // the card acts on the selected spins, or on all of them when none is selected (guide §3); with no spins it
    // prepares the first one
    const auto card = model.cardSpins();
    const bool noneSelected = nsel == 0 && ! card.empty();
    const bool all = model.cardIsAll();
    if (card.empty()) spinBadge.set ("NEW SPINS", Badge::Tone::neutral);
    else if (all) spinBadge.set ("ALL SPINS", Badge::Tone::all);
    else if (nsel == 1 && p != nullptr) spinBadge.set ("SPIN " + String (model.spinNumber (p->id)), Badge::Tone::info);
    else spinBadge.set (String (nsel) + " SPINS", Badge::Tone::info);
    spinBadge.setTooltip (card.empty() ? "No spins yet: these values are for the first ones you create"
                          : noneSelected ? "Nothing selected: changes here apply to every spin (and to the next ones you create)"
                                         : "Changes here apply to every selected spin (and to the next ones you create)");
    if (const int bw = spinBadge.getIdealWidth(); spinBadge.getWidth() != bw && ! cards.empty())
        spinBadge.setBounds (spinBadge.getRight() - bw, spinBadge.getY(), bw, spinBadge.getHeight());
    // the value every spin of the card has; false = they differ. With no spins, the panel's own
    const auto same = [&card] (auto get) { for (auto* s : card) if (get (*s) != get (*card.front())) return false; return true; };
    const Spin& shown = noneSelected ? *card.front() : c;
    const bool sameSquares = same ([] (const Spin& s) { return s.squares; });
    const bool sameTurn = same ([] (const Spin& s) { return roundToInt (s.beats * 10000.0f); });
    const bool sameMute = same ([] (const Spin& s) { return s.mute; });
    const bool sameReverse = same ([] (const Spin& s) { return s.reverse; });
    const bool sameSample = same ([] (const Spin& s) { return s.sampleId; });
    const bool sameRegion = same ([] (const Spin& s) { return std::make_pair (s.regionStart, s.regionEnd); });
    deleteSpinBtn.setEnabled (! card.empty());
    if (! noneSelected && deleteSpinBtn.isArmed()) deleteSpinBtn.disarm();
    deleteSpinBtn.setTooltip (noneSelected ? "Delete ALL the spins (it asks first). Del only deletes selected spins"
                                           : "Delete the selected spins (Del)");
    restartBtn.setEnabled (! card.empty());
    stopSoundsBtn.setEnabled (! card.empty());
    holdBtn.setEnabled (! card.empty());
    createBtn.setEnabled ((int) model.spins.size() < MAX_SPINS);
    createBtn.setButtonText ("Create (" + String (c.squares) + ")");

    for (int i = 0; i < MAX_SQUARES; ++i) shapeBtns[(size_t) i]->setStyle (sameSquares && i + 1 == shown.squares ? Btn::dark() : Btn::normal());
    int turnIdx = -1;
    for (int i = 0; i < (int) std::size (TURN_CHOICES); ++i) if (sameTurn && std::abs (TURN_CHOICES[i] - shown.beats) < 1e-4f) turnIdx = i;
    if (turnIdx >= 0) turnBox.setSelectedItemIndex (turnIdx, dontSendNotification);
    else
    {
        turnBox.setSelectedId (0, dontSendNotification);
        turnBox.setText (sameTurn ? formatBeats (shown.beats) : String(), dontSendNotification);
    }
    shownBeats = sameTurn ? shown.beats : 0.0f;
    turnVal.setText (shownBeats > 0 ? turnSeconds (shownBeats, model.currentBpm()) : String());
    const float gain = model.cardGainDb();        // several spins: the loudest
    volSlider.setValue (gain, dontSendNotification);
    volVal.setText (formatDb (gain));
    if (sameMute) muteRow.seg.setState (shown.mute); else muteRow.seg.setMixed();
    if (sameReverse) reverseRow.seg.setState (shown.reverse); else reverseRow.seg.setMixed();

    int sampleIdx = -1;
    for (size_t i = 0; i < model.library.size(); ++i) if (sameSample && model.library[i]->id == shown.sampleId) sampleIdx = (int) i;
    if (sampleIdx >= 0) sampleBox.setSelectedItemIndex (sampleIdx, dontSendNotification);
    else sampleBox.setSelectedId (0, dontSendNotification);
    if (sampleIdx < 0 && sameSample && shown.pending) sampleBox.setText (shown.pending->name + " (missing)", dontSendNotification);
    deleteSampleBtn.setEnabled (sampleIdx >= 0);
    deleteAllBtn.setEnabled (! model.library.empty());
    // Region: one spin's own waveform (the last selected); off with none selected
    const auto* item = noneSelected && ! sameSample ? nullptr : model.getSample (shown.sampleId);
    if (item != shownPeaksItem)   // copy the peaks only on a change (a reloaded file is a new item with the same id)
    {
        shownPeaksItem = item;
        peaksScratch.clear();
        if (item != nullptr) peaksScratch.assign (item->peaks.begin(), item->peaks.end());
        region.editor.setPeaks (++peaksKey, peaksScratch);
    }
    region.setInterceptsMouseClicks (! noneSelected, ! noneSelected);
    region.setAlpha (noneSelected ? 0.4f : 1.0f);
    const bool whole = noneSelected && ! sameRegion;
    region.setValues (whole ? 0.0f : shown.regionStart, whole ? 1.0f : shown.regionEnd, item != nullptr ? item->duration : 0.0);

    bgBtn.setStyle ({ model.background, model.background.brighter (0.1f), line, slate700 });
    bgBtn.setTooltip ("Field colour #" + model.background.toDisplayString (false).toLowerCase() + ". Click to change it");
    setGuidesText (model.guidesVisible);
    syncImage();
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
    if (const int bw = clockBadge.getIdealWidth(); clockBadge.getWidth() != bw && ! cards.empty())
        clockBadge.setBounds (clockBadge.getRight() - bw, clockBadge.getY(), bw, clockBadge.getHeight());

    const int lo = (int) std::lround (model.param ("pitchMin")), hi = (int) std::lround (model.param ("pitchMax"));
    pitchRange.setMinAndMaxValues (lo, std::max (hi, lo + 1), dontSendNotification);
    pitchVal.setText ((lo > 0 ? "+" : "") + String (lo) + " to " + (hi > 0 ? "+" : "") + String (hi) + " st");
    const int g = (int) std::lround (model.param ("pitchGrid"));
    gridBox.setSelectedItemIndex (g, dontSendNotification);
    scaleBox.setSelectedItemIndex ((int) std::lround (model.param ("scale")), dontSendNotification);
    scaleBox.setEnabled (g == (int) PitchGrid::Scale);
    pitchRow.seg.setState (model.param ("pitchOn") >= 0.5f);
    panRow.seg.setState (model.param ("panOn") >= 0.5f);
    turnVal.setText (shownBeats > 0 ? turnSeconds (shownBeats, bpm) : String());
    syncFoldBadges();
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
    recGain.setDoubleClickReturnValue (true, kRecGainDefaults[(int) model.recSource()]);
    recGain.setValue (model.recGainDb(), dontSendNotification);
    recGainVal.setText (formatDb (model.recGainDb()));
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
    constexpr int cardGap = 6, cardPad = 8, btnH = 24, btnGap = 5, rowH = 24, sliderGap = 1;   // guide §3, "Side panel measures"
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
        y += 22 + btnGap;
    }
    labelled (turnLbl, turnBox, &turnVal, 44, 52, 22);
    y += btnGap;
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
    y += 2;
    row (reverseRow);
    sep();
    region.setBounds (ix, y, iw, ixi::ui::RegionSection::kHeight);
    y += ixi::ui::RegionSection::kHeight + cardPad;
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

    // the title line of a card that folds; false = closed, only the line is left
    auto fold = [&] (ixi::ui::FoldHead& h, Model::FoldCard c, std::initializer_list<Component*> body)
    {
        const bool open = shownOpen[(size_t) c];
        top = y;
        h.setOpen (open);
        h.setBounds (x0, y, cw, open ? ixi::ui::FoldHead::kHeight : ixi::ui::FoldHead::kClosed);
        for (auto* b : body) b->setVisible (open);
        y += h.getHeight();
        return open;
    };
    auto endCard = [&] { cards.push_back ({ x0, top, cw, y - top }); y += cardGap; };

    // ---- SAMPLING
    const bool sampling = fold (samplingHead, Model::FoldSampling, { &recSourceLbl, &recSourceBox, &recGainLbl, &recGain, &recGainVal,
                                                                     &recStartLbl, &recThreshold, &recStartVal, &recBtn });
    {
        const int ty = top + cardPad;   // the meter and the state stay with the card closed
        const int bw = recBadge.getIdealWidth();
        recBadge.setBounds (ix + iw - bw, ty - 1, bw, 16);
        const int slotW = (int) std::ceil (textWidth (mono (9.0f), u8 ("\xe2\x97\x8f REC 0:00.0"))) + 14;
        const int mx = x0 + samplingHead.getTextEnd() + 8;
        recMeter.setBounds (mx, ty + 2, ix + iw - slotW - 8 - mx, 10);
    }
    if (sampling)
    {
        labelled (recSourceLbl, recSourceBox, nullptr, 52, 0, 22);
        y += btnGap;
        labelled (recGainLbl, recGain, &recGainVal, 52, 56, 20);
        y += sliderGap;   // two sliders in a row
        labelled (recStartLbl, recThreshold, &recStartVal, 52, 56, 20);
        y += btnGap;
        recBtn.setBounds (ix, y, iw, 26);
        y += 26 + cardPad;
    }
    endCard();

    // ---- SESSIONS
    if (fold (sessionsHead, Model::FoldSessions, { &sessionRow }))
    {
        sessionRow.setBounds (ix, y, iw, ixi::SessionRow::idealHeight);
        y += ixi::SessionRow::idealHeight + cardPad;
    }
    endCard();

    // ---- SETTINGS
    if (fold (settingsHead, Model::FoldSettings, { &pitchLbl, &pitchVal, &pitchRange, &pitchScale, &gridLbl, &gridBox, &scaleBox,
                                                   &bgLbl, &bgBtn, &guidesBtn, &imageLbl, &imageBtn, &resetBtn }))
    {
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
            y += btnH + btnGap;
        }
        {
            auto r = Rectangle<int> (ix, y, iw, btnH);
            imageLbl.setBounds (r.removeFromLeft (52));
            r.removeFromLeft (6);
            if (shownImage) { imageXBtn.setBounds (r.removeFromRight (22)); r.removeFromRight (6); }
            imageBtn.setBounds (r);
            y += btnH;
        }
        if (shownImage)
        {
            y += btnGap;
            labelled (amountLbl, imageAmount, &amountVal, 52, 56, 20);
            y += btnGap;
            fitLbl.setBounds (ix, y, 52, 20);
            imageFit.setBounds (ix + iw - 120, y, 120, 20);
            y += 20;
        }
        sep();
        resetBtn.setBounds (ix + iw - 104, y, 104, 20);
        y += 20 + cardPad;
    }
    endCard();
    for (auto* c : std::initializer_list<Component*> { &imageXBtn, &amountLbl, &imageAmount, &amountVal, &fitLbl, &imageFit })
        c->setVisible (shownImage && shownOpen[(size_t) Model::FoldSettings]);
    contentHeight = y;
    syncImage();
    syncFoldBadges();
    repaint();
}

} // namespace spindrum
