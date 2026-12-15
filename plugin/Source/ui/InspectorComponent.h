// SpinDrum — right panel in cards: SPIN, GENERAL, SAMPLING, SETTINGS & SESSIONS (docs/DESIGN.md §5).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../Model.h"
#include "../ixi/look/IxiUiKit.h"
#include "../ixi/session/SessionRow.h"

namespace spindrum
{

/** The shared look + a two-value slider (pitch range). */
class SpinDrumLookAndFeel : public ixi::ui::IxiLookAndFeel
{
public:
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
};

/** Sample region with the waveform, Start / End handles and a draggable band (from Lauki). */
class RegionEditor : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setData (const SampleItem* item, float start, float end);
    std::function<void (float, float)> onChange;    // while dragging
    std::function<void()> onDragEnd;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { if (onDragEnd) onDragEnd(); mode = None; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    enum Mode { None, Start, End, Band };
    Mode modeAt (float x) const;
    std::array<float, NUM_PEAKS> peaks {};
    bool hasPeaks = false;
    float ts = 0, te = 1, startTs = 0, startTe = 1;
    Mode mode = None;
    juce::Image cache;
    juce::String cacheKey;
    int sampleId = 0;
};

/** SAMPLING card meter: the chosen source (one bar if mono) with the Start at level (from Lauki). */
class RecMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void update (float peakL, float peakR, bool stereo, float thresholdDb, double dtSec);
    void paint (juce::Graphics&) override;
private:
    struct Ch { float disp = -90, hold = -90; double holdUntil = 0; };
    Ch chans[2];
    bool stereo = true;
    float threshold = -61;
    juce::String lastKey;
    float xOf (float db) const;
};

class InspectorContent : public juce::Component, private Model::Listener
{
public:
    InspectorContent (Model&, juce::AudioProcessorValueTreeState&, bool isPlugin);
    ~InspectorContent() override;
    void tick();                       // ~15 Hz
    void syncFromModel();
    void syncParams();
    int idealHeight() const { return contentHeight; }
    std::function<void()> onToggleGuides, onLoadSamples, onSaveSession, onImportSession;
    void setGuidesText (bool visible) { guidesBtn.setButtonText (visible ? "Hide Guides (G)" : "Show Guides (G)"); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // for the tests
    ixi::SessionRow sessionRow { "SpinDrum" };
    ixi::ui::StyledButton createBtn { "Create", ixi::ui::StyledButton::dark(), 11.0f };

private:
    void spinsChanged() override { syncFromModel(); }
    void selectionChanged() override { syncFromModel(); }
    void libraryChanged() override { rebuildSampleList(); syncFromModel(); }
    void settingsChanged() override { syncFromModel(); syncParams(); }
    void sessionsChanged() override { rebuildSessions(); }
    void recorderChanged() override { syncRecorder(); }

    void rebuildSampleList();
    void rebuildSessions();
    void syncRecorder();
    void setParam (const char* id, float v) { model.setParam (id, v); }

    Model& model;
    juce::AudioProcessorValueTreeState& apvts;
    const bool plugin;
    bool updating = false;

    using Btn = ixi::ui::StyledButton;
    using Txt = ixi::ui::TextItem;
    struct ToggleRow
    {
        Txt name { ixi::ui::sans (11.0f), ixi::ui::slate700 };
        ixi::ui::SegmentedToggle seg;
        explicit ToggleRow (juce::Colour c) : seg ("OFF", "ON", c) {}
    };

    // SPIN
    ixi::ui::Heading spinHead { "Spin" };
    ixi::ui::Badge spinBadge;
    Btn deleteSpinBtn { "Delete", Btn::danger(), 11.0f };
    Txt shapeLbl, turnLbl, turnVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight },
        volLbl, volVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    std::array<std::unique_ptr<Btn>, MAX_SQUARES> shapeBtns;
    juce::ComboBox turnBox;
    juce::Slider volSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    ToggleRow muteRow { juce::Colour (0xffbe123c) };
    Txt holdLbl { ixi::ui::sans (11.0f), ixi::ui::slate700 };
    bool holdShown = false;
    Btn holdBtn { "Hold", Btn::normal(), 11.0f };   // momentary: holds the selected spins while pressed
    Btn restartBtn { "Restart (Q)", Btn::normal(), 11.0f }, stopSoundsBtn { "Stop sounds (S)", Btn::normal(), 11.0f };
    Txt sampleLbl, regionLbl, inLbl { ixi::ui::mono (9.0f), ixi::ui::muted },
        durLbl { ixi::ui::mono (9.0f), ixi::ui::muted, juce::Justification::centred },
        outLbl { ixi::ui::mono (9.0f), ixi::ui::muted, juce::Justification::centredRight };
    juce::ComboBox sampleBox;
    Btn loadBtn { "Load Sample(s)", Btn::dark(), 11.0f }, fullBtn { "Full", Btn::normal(), 10.0f };
    ixi::ui::ConfirmButton deleteSampleBtn { "delete", Btn::danger(), 10.0f }, deleteAllBtn { "delete all", Btn::danger(), 10.0f };
    RegionEditor region;

    // GENERAL
    ixi::ui::Heading generalHead { "General" };
    ixi::ui::Badge clockBadge;
    Txt tempoLbl, tempoVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    juce::Slider tempoSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    ToggleRow syncRow { juce::Colour (0xff2563eb) };
    Btn pauseBtn { "Pause all (Space)", Btn::normal(), 11.0f }, stopAllBtn { "Stop all sounds", Btn::normal(), 11.0f };
    Txt pitchLbl, pitchVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight }, pitchScale;
    juce::Slider pitchRange { juce::Slider::TwoValueHorizontal, juce::Slider::NoTextBox };
    Txt gridLbl;
    juce::ComboBox gridBox, scaleBox;
    ToggleRow pitchRow { juce::Colour (0xff059669) }, panRow { juce::Colour (0xff059669) };
    Txt bgLbl, bgHex { ixi::ui::mono (9.0f), ixi::ui::slate400 };
    Btn bgBtn { {}, Btn::normal(), 10.0f }, guidesBtn { "Hide Guides (G)", Btn::normal(), 11.0f };

    // SAMPLING
    ixi::ui::Heading samplingHead { "Sampling" };
    ixi::ui::Badge recBadge;
    RecMeter recMeter;
    Txt recSourceLbl, recStartLbl, recStartVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    juce::ComboBox recSourceBox;
    juce::Slider recThreshold { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    Btn recBtn { {}, Btn::danger(), 12.0f };
    double lastRecTick = 0;
    bool recBlink = false;

    // SETTINGS & SESSIONS
    ixi::ui::Heading settingsHead { "Settings & Sessions" };

    std::vector<juce::Rectangle<int>> cards;
    std::vector<std::pair<int, int>> separators;   // card index, y
    int contentHeight = 900;
    juce::String lastSpinKey;
};

class InspectorComponent : public juce::Component
{
public:
    InspectorComponent (Model& m, juce::AudioProcessorValueTreeState& a, bool isPlugin) : content (m, a, isPlugin)
    {
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);
    }
    void paint (juce::Graphics& g) override { g.fillAll (ixi::ui::panel); }
    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        content.setSize (getWidth() - (getHeight() < content.idealHeight() ? 8 : 0), content.idealHeight());
    }
    InspectorContent content;
private:
    juce::Viewport viewport;
};

} // namespace spindrum
