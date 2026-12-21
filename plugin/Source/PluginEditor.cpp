// SpinDrum — editor. SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginEditor.h"
#include "ui/HeldKeys.h"

using namespace juce;
using namespace spindrum;

SpinDrumEditor::SpinDrumEditor (SpinDrumProcessor& p)
    : AudioProcessorEditor (p), proc (p), topBar (p), field (p.model),
      inspector (p.model, p.apvts, p.wrapperType != AudioProcessor::wrapperType_Standalone)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (topBar);
    addAndMakeVisible (field);
    addAndMakeVisible (inspector);
    addChildComponent (help);
    addChildComponent (toastView);
    toastView.relayout = [this] { toastView.placeIn (field.getBounds()); };

    topBar.onHelp = [this] { help.setVisible (! help.isVisible()); if (help.isVisible()) help.toFront (false); };
    topBar.onToggleInspector = [this] { toggleInspector(); };
    field.heldNumber = [this] { return heldDigit(); };
    field.onCreatedWithKey = [this] { digitCreated = true; };
    field.onImportSound = [this] { chooseSamples(); };
    auto& c = inspector.content;
    c.onToggleGuides = [this] { toggleGuides(); };
    c.onLoadSamples = [this] { chooseSamples(); };
    c.onSaveSession = [this] { saveSession(); };
    c.onImportSession = [this] { importSession(); };
    proc.model.addListener (this);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (820, 560, 4000, 3000);
    // tall enough for the whole right panel without a scroll bar, never bigger than the screen
    int w = 1280, h = 960;
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        w = jmin (w, (int) d->userBounds.getWidth() - 40);
        h = jmin (h, (int) d->userBounds.getHeight() - 60);
    }
    setSize (jmax (820, w), jmax (560, h));
    startTimerHz (15);
}

SpinDrumEditor::~SpinDrumEditor()
{
    proc.model.removeListener (this);
    proc.model.setKeyHold (false);
    setLookAndFeel (nullptr);
}

void SpinDrumEditor::paint (Graphics& g) { g.fillAll (ixi::ui::panel); }

void SpinDrumEditor::paintOverChildren (Graphics& g)
{
    if (! dragging) return;
    if (const int over = field.fileDropSpin(); over >= 0)
    {
        // over a spin: the field shows which spins get the sound; a label says it, the field stays visible
        const int n = (int) proc.model.dropTargets (over).size();
        const auto* sp = proc.model.getSpin (over);
        const String text = n > 1 ? "Drop here: the " + String (n) + " selected spins get this sound"
                                  : "Drop here: spin " + String (proc.model.spinNumber (over)) + " (" + String (sp->squares)
                                        + (sp->squares == 1 ? " square)" : " squares)") + " gets this sound";
        g.setFont (ixi::ui::sans (13.0f));
        const int w = (int) ixi::ui::textWidth (ixi::ui::sans (13.0f), text) + 28;
        const auto fb = field.getBounds();
        const Rectangle<float> pill ((float) (fb.getCentreX() - w / 2), (float) fb.getY() + 12.0f, (float) w, 28.0f);
        g.setColour (ixi::ui::slate900.withAlpha (0.9f));
        g.fillRoundedRectangle (pill, 6.0f);
        g.setColour (Colours::white);
        g.drawText (text, pill, Justification::centred);
        return;
    }
    g.fillAll (Colour (0xe6e5e7eb));
    g.setColour (ixi::ui::slate900);
    g.setFont (ixi::ui::sans (18.0f));
    g.drawText ("Drop audio files or .json sessions", getLocalBounds(), Justification::centred);
}

void SpinDrumEditor::resized()
{
    auto r = getLocalBounds();
    topBar.setBounds (r.removeFromTop (44));
    if (inspectorVisible)
    {
        const int w = jlimit (300, 350, (int) (getWidth() * 0.25));
        inspector.setBounds (r.removeFromRight (w));
        r.removeFromRight (1);
    }
    field.setBounds (r);
    help.setBounds (getLocalBounds());
    if (toastView.isVisible()) toastView.placeIn (field.getBounds());
}

void SpinDrumEditor::toggleInspector()
{
    inspectorVisible = ! inspectorVisible;
    inspector.setVisible (inspectorVisible);
    topBar.setInspectorVisible (inspectorVisible);
    resized();
}

void SpinDrumEditor::toggleGuides()
{
    proc.model.guidesVisible = ! proc.model.guidesVisible;
    proc.model.notifySettings();
}

void SpinDrumEditor::timerCallback()
{
    topBar.tick();
    inspector.content.tick();
    maximise.remember (*this);
    checkHeldKeys();
    if (! focusedOnce && isShowing())   // once: the keys work without clicking first
    {
        focusedOnce = true;
        grabKeyboardFocus();
    }
}

// ---------------------------------------------------------------- keys
static int digitOf (juce_wchar ch) { return ch >= '1' && ch <= '9' ? (int) (ch - '0') : ch == '0' ? 10 : 0; }

int SpinDrumEditor::heldDigit() const
{
    // the key we saw go down, if it is still down (asked to the X server on Linux)
    if (digitDown > 0 && isKeyReallyDown (digitDown == 10 ? '0' : '0' + digitDown)) return digitDown;
    return 0;
}

void SpinDrumEditor::checkHeldKeys()
{
    auto& model = proc.model;
    if (digitDown > 0 && ! isKeyReallyDown (digitDown == 10 ? '0' : '0' + digitDown))
    {
        // a number pressed and released without creating a spin: the shape of the selection (and of new spins)
        const int n = digitDown;
        digitDown = 0;
        if (! digitCreated) model.setSquares (n);
        digitCreated = false;
    }
    if (eDown && ! isKeyReallyDown ('e')) { eDown = false; model.setKeyHold (false); }
    if (spaceDown && ! isKeyReallyDown (' ')) spaceDown = false;
}

bool SpinDrumEditor::keyStateChanged (bool)
{
    checkHeldKeys();
    return false;
}

bool SpinDrumEditor::keyPressed (const KeyPress& k)
{
    auto& model = proc.model;
    const auto mods = k.getModifiers();
    if (k == KeyPress::escapeKey)
    {
        if (field.cancelSoundDrag()) return true;
        if (help.isVisible()) { help.setVisible (false); return true; }
        unfocusAllComponents();
        model.stopAll();
        return true;
    }
    if (dynamic_cast<TextEditor*> (Component::getCurrentlyFocusedComponent()) != nullptr && ! help.isVisible()) return false;
    const juce_wchar ch = CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (help.isVisible())
    {
        if (ch == 'h' || ch == '?') { help.setVisible (false); return true; }
        return false;
    }
    if ((mods.isCommandDown() || mods.isCtrlDown()) && CharacterFunctions::toUpperCase ((juce_wchar) k.getKeyCode()) == 'A') { model.selectAll(); return true; }
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()) return false;

    if (const int d = digitOf (k.getTextCharacter()); d > 0)
    {
        if (digitDown != d) { digitDown = d; digitCreated = false; }   // auto-repeat keeps the same press
        return true;
    }
    const int fieldPx = std::max (1, std::min (field.getWidth(), field.getHeight()));
    const float step = (mods.isShiftDown() ? 5.0f : 1.0f);
    if (k.isKeyCode (KeyPress::leftKey))  { model.nudgeSelected (-step / (float) field.getWidth(), 0); return true; }
    if (k.isKeyCode (KeyPress::rightKey)) { model.nudgeSelected (step / (float) field.getWidth(), 0); return true; }
    if (k.isKeyCode (KeyPress::upKey))    { model.nudgeSelected (0, step / (float) field.getHeight()); return true; }
    if (k.isKeyCode (KeyPress::downKey))  { model.nudgeSelected (0, -step / (float) field.getHeight()); return true; }
    ignoreUnused (fieldPx);
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { model.deleteSelected(); return true; }
    if (k.getKeyCode() == KeyPress::spaceKey)
    {
        if (! spaceDown) { spaceDown = true; model.togglePause(); }   // auto-repeat does not toggle again
        return true;
    }
    switch (ch)
    {
        case 'h': case '?': help.setVisible (true); help.toFront (false); return true;
        case 'a': model.nudgeGainDb (1.0f); return true;      // bigger = louder (as the original)
        case 'w': model.nudgeGainDb (-1.0f); return true;
        case 'e': if (! eDown) { eDown = true; model.setKeyHold (true); } return true;
        case 'q': model.restartSelected(); return true;
        case 'z': model.toggleMuteSelected(); return true;
        case 's': model.stopSoundsSelected(); return true;
        case 'p':
            model.setParam ("panOn", model.param ("panOn") >= 0.5f ? 0.0f : 1.0f);
            model.notifyToast (model.param ("panOn") >= 0.5f ? "Pan on." : "Pan off: every spin in the centre.");
            inspector.content.syncParams();
            return true;
        case 'x':
            model.setParam ("pitchOn", model.param ("pitchOn") >= 0.5f ? 0.0f : 1.0f);
            model.notifyToast (model.param ("pitchOn") >= 0.5f ? "Pitch on." : "Pitch off: every sample plays as it is.");
            inspector.content.syncParams();
            return true;
        case 'g': toggleGuides(); return true;
        case 'r': model.toggleRecorder(); return true;
        default: break;
    }
    return false;
}

// ---------------------------------------------------------------- files
bool SpinDrumEditor::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (File (f).hasFileExtension ("json;wav;mp3;ogg;flac;aiff;aif;m4a;aac;opus;webm") || File (f).isDirectory()) return true;
    return false;
}

int SpinDrumEditor::spinAtEditorPoint (int x, int y) const
{
    if (! field.isVisible()) return -1;
    const auto p = field.getLocalPoint (this, Point<int> (x, y)).toFloat();
    return field.getLocalBounds().toFloat().contains (p) ? field.spinAt (p) : -1;
}

void SpinDrumEditor::fileDragMove (const StringArray&, int x, int y)
{
    const int over = spinAtEditorPoint (x, y);
    if (over != field.fileDropSpin()) { field.setFileDropSpin (over); repaint(); }
}

void SpinDrumEditor::fileDragExit (const StringArray&)
{
    dragging = false;
    field.setFileDropSpin (-1);
    repaint();
}

void SpinDrumEditor::filesDropped (const StringArray& paths, int x, int y)
{
    const int onSpin = spinAtEditorPoint (x, y);
    dragging = false;
    field.setFileDropSpin (-1);
    repaint();
    Array<File> files;
    for (auto& p : paths)
    {
        File f (p);
        if (f.isDirectory()) files.addArray (f.findChildFiles (File::findFiles, false));
        else files.add (f);
    }
    openFiles (files, onSpin);
}

void SpinDrumEditor::openFiles (const Array<File>& files, int onSpin)
{
    auto& model = proc.model;
    Array<File> audio;
    String firstKey;
    StringArray skipped;
    int count = 0;
    for (auto& f : files)
    {
        if (! f.hasFileExtension ("json")) { audio.add (f); continue; }
        const auto parsed = JSON::parse (f.loadFileAsString());
        if (! model.store.isSessionObject (parsed)) { skipped.add (f.getFileName()); continue; }
        {
            const ScopedLock sl (model.store.lock);
            model.store.sessions[f.getFileName()] = { f, parsed };
        }
        if (firstKey.isEmpty()) firstKey = f.getFileName();
        ++count;
    }
    if (count > 0 || ! skipped.isEmpty())
    {
        int index = -1, i = 0;
        for (auto& [key, e] : model.store.sessions) { if (key == firstKey) index = i; ++i; }
        String msg = index >= 0 ? model.selectSession (index) : String ("Nothing imported.");
        if (! skipped.isEmpty()) msg << " Not SpinDrum sessions: " << skipped.joinIntoString (", ") << ".";
        model.notifySessions();
        model.notifyToast (msg);
    }
    if (! audio.isEmpty()) model.importAudioFiles (audio, onSpin >= 0 ? model.dropTargets (onSpin) : std::vector<int> {});
}

void SpinDrumEditor::chooseSamples()
{
    chooser = std::make_unique<FileChooser> ("Load Sample(s)", File::getSpecialLocation (File::userMusicDirectory),
                                             // both cases: zenity / kdialog (Linux) match the patterns case-sensitively
                                             "*.wav;*.mp3;*.ogg;*.flac;*.aiff;*.aif;*.m4a;*.aac;"
                                             "*.WAV;*.MP3;*.OGG;*.FLAC;*.AIFF;*.AIF;*.M4A;*.AAC");
    SafePointer<SpinDrumEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [safe] (const FileChooser& fc)
                          {
                              if (safe != nullptr && ! fc.getResults().isEmpty()) safe->proc.model.importAudioFiles (fc.getResults());
                          });
}

void SpinDrumEditor::saveSession()
{
    SafePointer<SpinDrumEditor> safe (this);
    proc.model.store.saveWithDialog (chooser, lastSessionDir, proc.model.currentSampleName(), [safe] (const String& msg)
    {
        if (safe == nullptr) return;
        safe->proc.model.notifySessions();
        safe->proc.model.notifyToast (msg);
    });
}

void SpinDrumEditor::importSession()
{
    SafePointer<SpinDrumEditor> safe (this);
    proc.model.store.importWithDialog (chooser, lastSessionDir, [safe] (int index, const String& msg)
    {
        if (safe == nullptr) return;
        auto& m = safe->proc.model;
        String text = msg;
        if (index >= 0) text = m.selectSession (index) + " " + msg;
        m.notifySessions();
        m.notifyToast (text);
    });
}
