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
#include "ixi/standalone/FullScreen.h"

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
    void fileDragEnter (const juce::StringArray& f, int x, int y) override { dragging = true; draggingImage = ! imagesIn (f).isEmpty(); fileDragMove (f, x, y); repaint(); }
    static juce::Array<juce::File> imagesIn (const juce::StringArray& paths);   // for the background: only files, not the ones in a folder
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    int spinAtEditorPoint (int x, int y) const;   // the spin under a point of the editor, -1 = none

    // for the tests
    spindrum::FieldComponent& getField() { return field; }
    spindrum::InspectorComponent& getInspector() { return inspector; }
    spindrum::HelpOverlay& getHelp() { return help; }
    ixi::Toast& getToast() { return toastView; }
    bool isFull() const { return full; }
    spindrum::TopBar& getTopBar() { return topBar; }
    /** Sessions and audio; `onSpin` >= 0: the audio was dropped on that spin (it, or its selection, gets the first). */
    void openFiles (const juce::Array<juce::File>& files, int onSpin = -1);
    void sessionsImported (int index, const juce::String& msg);

private:
    void timerCallback() override;
    void toast (const juce::String& s, bool isError = false) override { toastView.show (s, isError); toastView.toFront (false); }
    void toggleInspector();
    void setFull (bool on);            // only the field (guide §3 "Full screen"); not saved anywhere
    void toggleGuides();
    void chooseSamples();
    void chooseImage();
    void saveSession();
    void importSession();
    void checkHeldKeys();
    int heldDigit() const;

    SpinDrumProcessor& proc;
    ixi::ui::IxiLookAndFeel lnf;
    spindrum::TopBar topBar;
    spindrum::FieldComponent field;
    spindrum::InspectorComponent inspector;
    spindrum::HelpOverlay help;
    ixi::Toast toastView;
    ixi::MaximiseButton maximise;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastSessionDir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);

    ixi::ui::StyledButton exitFullBtn { "Exit Full Screen", ixi::ui::StyledButton::dark(), 12.0f };
    bool full = false;
    int fullKey = 0;                   // the key that entered or left full screen, until it is released (auto-repeat)

    bool inspectorVisible = true, dragging = false, draggingImage = false, focusedOnce = false;
    int digitDown = 0;                 // number key held (1..10), 0 = none
    bool digitCreated = false;         // a spin was created while it was held: its release changes nothing
    bool eDown = false, spaceDown = false, rDown = false;
    bool escDown = false;              // Esc held: one press does one thing
    int escTicks = 0;                  // timer ticks with an Esc down that did not come here

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpinDrumEditor)
};
