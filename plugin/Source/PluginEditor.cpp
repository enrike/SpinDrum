// SpinDrum — editor. SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginEditor.h"
#include "ui/HeldKeys.h"

using namespace juce;
using namespace spindrum;

// for isKeyReallyDown: X keysyms on Linux (JUCE's codes for these keys are its own there)
#if JUCE_LINUX || JUCE_BSD
static constexpr int escapeSym = 0xff1b, f11Sym = 0xffc8;
#else
static const int escapeSym = KeyPress::escapeKey, f11Sym = KeyPress::F11Key;
#endif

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
    topBar.onFullScreen = [this] { setFull (true); };
    exitFullBtn.setTooltip ("Back to the top bar and the panel (Esc, V or F11)");
    exitFullBtn.onClick = [this] { setFull (false); };
    addChildComponent (exitFullBtn);
    field.heldNumber = [this] { return heldDigit(); };
    field.onCreatedWithKey = [this] { digitCreated = true; };
    field.onImportSound = [this] { chooseSamples(); };
    auto& c = inspector.content;
    c.onToggleGuides = [this] { toggleGuides(); };
    c.onLoadSamples = [this] { chooseSamples(); };
    c.onLoadImage = [this] { chooseImage(); };
    c.onSaveSession = [this] { saveSession(); };
    c.onImportSession = [this] { importSession(); };
    proc.model.addListener (this);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (820, 560, 4000, 3000);
    // tall enough for the whole right panel without a scroll bar, never bigger than the screen
    int w = 1280, h = 990;
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        w = jmin (w, (int) d->userBounds.getWidth() - 40);
        h = jmin (h, (int) d->userBounds.getHeight() - 60);
    }
    setSize (jmax (820, w), jmax (560, h));
    ixi::ui::wheelOnlyScrolls (*this);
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
    g.drawText (draggingImage ? "Drop the image: the background of the field" : "Drop audio files, .json sessions or an image", getLocalBounds(), Justification::centred);
}

void SpinDrumEditor::resized()
{
    auto r = getLocalBounds();
    if (! full) topBar.setBounds (r.removeFromTop (44));
    if (inspectorVisible && ! full)
    {
        const int w = jlimit (300, 350, (int) (getWidth() * 0.25));
        inspector.setBounds (r.removeFromRight (w));
        r.removeFromRight (1);
    }
    field.setBounds (r);
    help.setBounds (getLocalBounds());
    exitFullBtn.setBounds (getWidth() - 132 - 12, 12, 132, 26);
    if (toastView.isVisible()) toastView.placeIn (field.getBounds());
}

void SpinDrumEditor::toggleInspector()
{
    inspectorVisible = ! inspectorVisible;
    inspector.setVisible (inspectorVisible);
    topBar.setInspectorVisible (inspectorVisible);
    resized();
}

void SpinDrumEditor::setFull (bool on)
{
    if (full == on) return;
    full = on;
    topBar.setVisible (! full);
    inspector.setVisible (inspectorVisible && ! full);
    exitFullBtn.setVisible (false);
    ixi::setWindowFullScreen (*this, proc.wrapperType, full);   // the real one; in a plugin the window is the host's
    if (proc.wrapperType == AudioProcessor::wrapperType_Standalone)
        if (auto* window = findParentComponentOfClass<DocumentWindow>())
        {
            for (auto* c : window->getChildren())   // the title bar's Options button
                if (auto* options = dynamic_cast<TextButton*> (c)) options->setVisible (! full);
            window->resized();                      // with / without the title bar, also when the size is the same
        }
    resized();
    grabKeyboardFocus();
    if (full) toast (String::fromUTF8 ("Full screen \xc2\xb7 Esc or V: back"));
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
    // full screen: the way out shows while the pointer is near the top and nothing is being dragged
    const auto mouse = getMouseXYRelative();
    const bool nearTop = full && ! help.isVisible() && ! field.isDragging() && getLocalBounds().contains (mouse) && mouse.y < 60;
    if (exitFullBtn.isVisible() != nearTop) { exitFullBtn.setVisible (nearTop); if (nearTop) exitFullBtn.toFront (false); }
    checkHeldKeys();
    // an Esc that something else took (it closed a menu): its auto-repeat must not come here as a new press
    if (escDown || ! isKeyReallyDown (escapeSym)) escTicks = 0;
    else if (++escTicks >= 2) escDown = true;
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
    if (fullKey != 0 && ! isKeyReallyDown (fullKey)) fullKey = 0;
    auto& model = proc.model;
    if (digitDown > 0 && ! isKeyReallyDown (digitDown == 10 ? '0' : '0' + digitDown))
    {
        // a number pressed and released without creating a spin: the shape of the selection (and of new spins)
        const int n = digitDown;
        digitDown = 0;
        if (! digitCreated) model.setSquares (n, false);
        digitCreated = false;
    }
    if (eDown && ! isKeyReallyDown ('e')) { eDown = false; model.setKeyHold (false); }
    if (spaceDown && ! isKeyReallyDown (' ')) spaceDown = false;
    if (rDown && ! isKeyReallyDown ('r')) rDown = false;
    if (escDown && ! isKeyReallyDown (escapeSym)) escDown = false;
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
        // guide §3 "Esc never stops the sound": each press does one thing, the first that applies
        if (escDown) return true;                // held down: it does not go on to the next one
        escDown = true;
        if (field.cancelDrag()) return true;
        if (Desktop::getInstance().getMainMouseSource().isDragging()) return true;   // a slider or Hold in use: the spins it acts on stay
        if (help.isVisible()) { help.setVisible (false); return true; }
        const bool inTextBox = dynamic_cast<TextEditor*> (Component::getCurrentlyFocusedComponent()) != nullptr;
        grabKeyboardFocus();   // out of a menu or a text box; with no focus at all the keys would not get here (guide §10)
        if (inTextBox) return true;
        if (full) { setFull (false); return true; }
        model.clearSelection();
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

    if (ch == 'v' || k.isKeyCode (KeyPress::F11Key))
    {
        const int sym = ch == 'v' ? 'v' : f11Sym;
        if (fullKey != sym) { fullKey = sym; setFull (! full); }   // auto-repeat does not toggle again
        return true;
    }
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
        if (! spaceDown) { spaceDown = true; model.togglePlay(); topBar.updatePlay(); }   // auto-repeat does not toggle again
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
        case 'r': if (! rDown) { rDown = true; model.toggleRecorder(); } return true;   // auto-repeat does not start and stop again
        default: break;
    }
    return false;
}

// ---------------------------------------------------------------- files
Array<File> SpinDrumEditor::imagesIn (const StringArray& paths)
{
    Array<File> images;
    for (auto& p : paths) if (File (p).hasFileExtension (ixi::BackImage::kExtensions) && ! File (p).isDirectory()) images.add (File (p));
    return images;
}

bool SpinDrumEditor::isInterestedInFileDrag (const StringArray& files)
{
    if (! imagesIn (files).isEmpty()) return true;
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
    const int over = draggingImage ? -1 : spinAtEditorPoint (x, y);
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
        if (f.hasFileExtension (ixi::BackImage::kExtensions) && ! f.isDirectory()) continue;
        if (f.isDirectory()) files.addArray (f.findChildFiles (File::findFiles, false));
        else files.add (f);
    }
    if (! files.isEmpty()) openFiles (files, onSpin);
    // after a session dropped with it, which brings its own image or none
    if (const auto images = imagesIn (paths); ! images.isEmpty()) proc.model.loadFieldImage (images.getFirst());
}

/** After the dialog or a drop: opens the first session added and says both things. */
void SpinDrumEditor::sessionsImported (int index, const String& msg)
{
    auto& m = proc.model;
    String text = msg;
    bool isError = m.store.messageIsError;   // of the import; selecting sets it again
    if (index >= 0)
    {
        text = m.selectSession (index) + " " + msg;
        isError = isError || m.store.messageIsError;
    }
    m.notifySessions();
    m.notifyToast (text, isError);
}

void SpinDrumEditor::openFiles (const Array<File>& files, int onSpin)
{
    auto& model = proc.model;
    Array<File> audio, sessions;
    for (auto& f : files) (f.hasFileExtension ("json") ? sessions : audio).add (f);
    if (! sessions.isEmpty())
    {
        int index = -1;
        const auto msg = model.store.importFiles (sessions, index);
        sessionsImported (index, msg);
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

void SpinDrumEditor::chooseImage()
{
    chooser = std::make_unique<FileChooser> ("Load Image", File::getSpecialLocation (File::userPicturesDirectory), ixi::BackImage::kPatterns);
    SafePointer<SpinDrumEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe] (const FileChooser& fc)
    {
        if (safe != nullptr && fc.getResult() != File()) safe->proc.model.loadFieldImage (fc.getResult());
    });
}

void SpinDrumEditor::saveSession()
{
    SafePointer<SpinDrumEditor> safe (this);
    // Linux: in a folder that is not there (no Documents yet), JUCE gives the dialog no name at all
    if (! lastSessionDir.isDirectory()) lastSessionDir = File::getSpecialLocation (File::userHomeDirectory);
    proc.model.store.saveWithDialog (chooser, lastSessionDir, proc.model.currentSampleName(), [safe] (const String& msg)
    {
        if (safe == nullptr) return;
        safe->proc.model.notifySessions();
        safe->proc.model.notifyToast (msg, safe->proc.model.store.messageIsError);
    });
}

void SpinDrumEditor::importSession()
{
    SafePointer<SpinDrumEditor> safe (this);
    proc.model.store.importWithDialog (chooser, lastSessionDir, [safe] (int index, const String& msg)
    {
        if (safe == nullptr) return;
        safe->sessionsImported (index, msg);
    });
}
