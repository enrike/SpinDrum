// SpinDrum — top bar (template from Lauki): title, version, ixi logo (the site link), hints, master box (voices, L/R meters,
// Vol), Rec WAV, Help, Hide Panel, Full Screen. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../ixi/look/IxiUiKit.h"

class SpinDrumProcessor;

namespace spindrum
{

class VuMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void update (float peakL, float peakR, double dtSec);   // linear peaks since the last read
    void resetMax();
    float maxDb (int ch) const { return chans[ch].max; }
    void paint (juce::Graphics&) override;
private:
    struct Ch { float disp = -90, hold = -90, max = -1000; double holdUntil = 0; };
    Ch chans[2];
    juce::String lastKey;
    float xOf (float db) const;
};

class TopBar : public juce::Component
{
public:
    explicit TopBar (SpinDrumProcessor&);
    ~TopBar() override;
    void tick();                       // ~15 Hz from the editor
    void setInspectorVisible (bool on);
    void updatePlay();                 // text, style and icon, only when the play state changes
    std::function<void()> onHelp, onToggleInspector, onFullScreen;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void toggleRecording();
    void updatePeakButtons();

    SpinDrumProcessor& proc;
    ixi::ui::LogoLink logo;           // the ixi logo is the link to the site (guide §3)
    ixi::ui::Badge voicesBadge;
    VuMeter vu;
    ixi::ui::StyledButton playBtn { "Stop", ixi::ui::StyledButton::stop() };
    bool shownPlaying = true;
    ixi::ui::StyledButton peakL { {}, ixi::ui::StyledButton::normal(), 10.0f, true },
                          peakR { {}, ixi::ui::StyledButton::normal(), 10.0f, true },
                          recBtn { "Rec WAV", ixi::ui::StyledButton::normal(), 12.0f },
                          helpBtn { "Help", ixi::ui::StyledButton::normal(), 12.0f },
                          panelBtn { {}, ixi::ui::StyledButton::normal(), 12.0f },
                          fullBtn { {}, ixi::ui::StyledButton::normal(), 12.0f };
    ixi::ui::TextItem volLabel { ixi::ui::sans (10.0f), ixi::ui::slate700 },
                      volValue { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    juce::Slider masterVol { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volAttach;
    juce::File lastRecFile;
    double lastTick = 0;
    bool recBlink = false, wasRecording = false;
    juce::Rectangle<int> masterBox, hintsArea;
    juce::String shownL, shownR;
};

} // namespace spindrum
