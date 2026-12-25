// SpinDrum — right panel in cards: SPIN, GENERAL, SAMPLING, SETTINGS & SESSIONS (docs/DESIGN.md §5, guide §3).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../Model.h"
#include "../ixi/look/IxiUiKit.h"
#include "../ixi/session/SessionRow.h"
#include "../ixi/ui/RegionEditor.h"

namespace spindrum
{

/** The shared look + a two-value slider (pitch range). */
class SpinDrumLookAndFeel : public ixi::ui::IxiLookAndFeel
{
public:
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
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
    std::function<void()> onHeightChanged;   // a card was opened or closed
    std::function<void()> onToggleGuides, onLoadSamples, onLoadImage, onSaveSession, onImportSession;
    void setGuidesText (bool visible) { guidesBtn.setButtonText (visible ? "Hide Guides (G)" : "Show Guides (G)"); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // for the tests
    ixi::SessionRow sessionRow { "SpinDrum" };
    ixi::ui::StyledButton createBtn { "Create", ixi::ui::StyledButton::dark(), 11.0f };
    ixi::ui::RegionSection region;   // guide template (Lauki's Region)
    ixi::ui::FoldHead samplingHead { "Sampling" }, sessionsHead { "Sessions" }, settingsHead { "Settings" };
    ixi::ui::Badge recBadge, sessionsBadge, settingsBadge;   // the last two only show with their card closed
    ixi::ui::TextItem imageLbl, amountLbl, amountVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight }, fitLbl;
    ixi::ui::StyledButton imageBtn { "Load Image", ixi::ui::StyledButton::normal(), 11.0f },
                          imageXBtn { ixi::ui::u8 (IXI_TIMES), ixi::ui::StyledButton::danger(), 12.0f };
    juce::Slider imageAmount { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    ixi::ui::SegmentedToggle imageFit { "Stretch", "Crop", ixi::ui::slate700 };
    ixi::ui::ConfirmButton resetBtn { "reset to default", ixi::ui::StyledButton::danger(), 10.0f };

private:
    void spinsChanged() override { syncFromModel(); }
    void selectionChanged() override { syncFromModel(); }
    void libraryChanged() override { rebuildSampleList(); syncFromModel(); }
    void settingsChanged() override { syncFromModel(); syncParams(); syncFolds(); }
    void sessionsChanged() override { rebuildSessions(); }
    void recorderChanged() override { syncRecorder(); }

    void rebuildSampleList();
    void rebuildSessions();
    void syncRecorder();
    void syncFolds();
    void syncFoldBadges();
    void syncImage();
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

public:   // the cards' controls: the tests read them
    // SPIN
    ixi::ui::Heading spinHead { "Spin" };
    ixi::ui::Badge spinBadge;
    ixi::ui::ConfirmButton deleteSpinBtn { "Delete", Btn::danger(), 11.0f };
    Txt shapeLbl, turnLbl, turnVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight },
        volLbl, volVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    std::array<std::unique_ptr<Btn>, MAX_SQUARES> shapeBtns;
    juce::ComboBox turnBox;
    struct VolumeSlider : juce::Slider   // double-click: every spin of the card to the default, not a move of the mix
    {
        VolumeSlider() : Slider (LinearHorizontal, NoTextBox) {}
        std::function<void()> onDefault;
        void mouseDoubleClick (const juce::MouseEvent&) override { if (isEnabled() && onDefault) onDefault(); }
    };
    VolumeSlider volSlider;
    float shownBeats = 0;   // the card's turn, 0 = its spins differ
    ToggleRow muteRow { juce::Colour (0xffbe123c) };
    ToggleRow reverseRow { juce::Colour (0xff7c3aed) };   // violet, as Lauki's REV
    Txt holdLbl { ixi::ui::sans (11.0f), ixi::ui::slate700 };
    bool holdShown = false;
    Btn holdBtn { "Hold", Btn::normal(), 11.0f };   // momentary: holds the selected spins while pressed
    Btn restartBtn { "Restart (Q)", Btn::normal(), 11.0f }, stopSoundsBtn { "Stop sounds (S)", Btn::normal(), 11.0f };
    Txt sampleLbl;
    juce::ComboBox sampleBox;
    Btn loadBtn { "Load Sample(s)", Btn::dark(), 11.0f };
    ixi::ui::ConfirmButton deleteSampleBtn { "delete", Btn::danger(), 10.0f }, deleteAllBtn { "delete all", Btn::danger(), 10.0f };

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
    Txt bgLbl;
    Btn bgBtn { {}, Btn::normal(), 10.0f }, guidesBtn { "Hide Guides (G)", Btn::normal(), 11.0f };

    // SAMPLING
    RecMeter recMeter;
    Txt recSourceLbl, recGainLbl, recGainVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    Txt recStartLbl, recStartVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    juce::ComboBox recSourceBox;
    juce::Slider recGain { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Slider recThreshold { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    Btn recBtn { {}, Btn::danger(), 12.0f };

private:
    double lastRecTick = 0;
    bool recBlink = false;

    std::array<bool, Model::kNumFoldCards> shownOpen { true, true, true };
    bool shownImage = false;

    std::vector<juce::Rectangle<int>> cards;
    std::vector<std::pair<int, int>> separators;   // card index, y
    int contentHeight = 900;
    juce::String lastSpinKey;
    const SampleItem* shownPeaksItem = nullptr;
    int peaksKey = 0;
    std::vector<float> peaksScratch;
};

class InspectorComponent : public juce::Component
{
public:
    InspectorComponent (Model& m, juce::AudioProcessorValueTreeState& a, bool isPlugin) : content (m, a, isPlugin)
    {
        setMouseClickGrabsKeyboardFocus (false);   // as the content: also under it
        viewport.setMouseClickGrabsKeyboardFocus (false);
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);
        content.onHeightChanged = [this] { resized(); };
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
