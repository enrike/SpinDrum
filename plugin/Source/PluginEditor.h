// SpinDrum — editor: top bar, field, right panel, help, toasts, keys and files.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "PluginProcessor.h"
#include "ui/TopBar.h"
#include "ui/FieldComponent.h"
#include "ui/InspectorComponent.h"
#include "ui/HelpOverlay.h"
#include "ixi/ui/Toast.h"
#include "ixi/standalone/MaximiseButton.h"

class SpinDrumEditor : public juce::AudioProcessorEditor,
                       public juce::FileDragAndDropTarget,
                       private spindrum::Model::Listener,
                       private juce::Timer
{
public:
    explicit SpinDrumEditor (SpinDrumProcessor&);
    ~SpinDrumEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override { maximise.attach (*this, proc.wrapperType); }
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragging = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    // for the tests
    spindrum::FieldComponent& getField() { return field; }
    spindrum::InspectorComponent& getInspector() { return inspector; }
    spindrum::HelpOverlay& getHelp() { return help; }
    ixi::Toast& getToast() { return toastView; }
    void openFiles (const juce::Array<juce::File>& files);

private:
    void timerCallback() override;
    void toast (const juce::String& s) override { toastView.show (s); toastView.toFront (false); }
    void toggleInspector();
    void toggleGuides();
    void chooseSamples();
    void saveSession();
    void importSession();
    void checkHeldKeys();
    int heldDigit() const;

    SpinDrumProcessor& proc;
    spindrum::SpinDrumLookAndFeel lnf;
    spindrum::TopBar topBar;
    spindrum::FieldComponent field;
    spindrum::InspectorComponent inspector;
    spindrum::HelpOverlay help;
    ixi::Toast toastView;
    ixi::MaximiseButton maximise;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastSessionDir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);

    bool inspectorVisible = true, dragging = false, focusedOnce = false;
    int digitDown = 0;                 // number key held (1..10), 0 = none
    bool digitCreated = false;         // a spin was created while it was held: its release changes nothing
    bool eDown = false, spaceDown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpinDrumEditor)
};
