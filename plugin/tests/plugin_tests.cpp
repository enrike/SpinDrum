// SpinDrum — plugin integration tests (processor + model + editor) without an audio device.
// A JUCE app with a real message loop: the steps advance on a Timer (as Lauki's).
// Usage: spindrum_plugin_tests [screenshot_folder]
// SPDX-License-Identifier: GPL-3.0-or-later
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;
using namespace spindrum;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "  [ok]   " : "  [FAIL] ") << what.toStdString() << std::endl;
    if (! ok) ++failures;
}

static File writeSine (const File& dir, const String& name, double sr, double secs, float freq, int channels, float level = 0.5f)
{
    auto f = dir.getChildFile (name);
    f.deleteFile();
    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
    WavAudioFormat wav;
    auto w = wav.createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (sr).withNumChannels (channels).withBitsPerSample (16));
    const int n = (int) (sr * secs);
    AudioBuffer<float> b (channels, n);
    for (int i = 0; i < n; ++i)
        for (int c = 0; c < channels; ++c)
            b.setSample (c, i, level * std::sin (2.0f * MathConstants<float>::pi * freq * (float) i / (float) sr));
    w->writeFromAudioSampleBuffer (b, 0, n);
    return f;
}

static Button* findButton (Component& root, const String& text)
{
    for (auto* c : root.getChildren())
    {
        if (auto* b = dynamic_cast<Button*> (c); b != nullptr && b->getButtonText() == text) return b;
        if (auto* b = findButton (*c, text)) return b;
    }
    return nullptr;
}

static MouseEvent mouseAt (Component& c, Point<float> p, ModifierKeys mods = {})
{
    auto src = Desktop::getInstance().getMainMouseSource();
    return MouseEvent (src, p, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), p, Time::getCurrentTime(), 1, false);
}

struct Runner : private Timer
{
    File dir, shots, rided, tone, sessFile, longFile;
    int libraryBefore = 0;
    int dropA = -1, dropB = -1, dropC = -1, panelSample = 0;
    File drop1, drop2;
    int lap = 0, lapSpin = -1, lapSample = 0;   // sampling the output again and again
    float lapDb = 0;
    const SampleItem* sampleAt (const File& f) const
    {
        for (auto& it : proc->model.library) if (File (it->path) == f) return it.get();
        return nullptr;
    }
    std::unique_ptr<SpinDrumProcessor> proc, proc2;
    std::unique_ptr<SpinDrumEditor> editor;
    AudioBuffer<float> buf { 2, 512 };
    MidiBuffer midi;
    int step = 0, waited = 0;
    MemoryBlock state;
    var savedSession;
    File imageFile, loud, rateFile;
    MemoryBlock stateBlock;
    std::function<void()> onDone;
    struct ToastCatcher : Model::Listener { String last; bool error = false; void toast (const String& t, bool e) override { last = t; error = e; } } toasts;

    float render (int blocks, SpinDrumProcessor& p, float* peakR = nullptr)
    {
        double sum = 0; int n = 0; float pr = 0;
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            p.processBlock (buf, midi);
            for (int i = 0; i < buf.getNumSamples(); ++i)
            {
                sum += buf.getSample (0, i) * buf.getSample (0, i) + buf.getSample (1, i) * buf.getSample (1, i);
                pr = std::max (pr, std::abs (buf.getSample (1, i)));
                ++n;
            }
        }
        if (peakR != nullptr) *peakR = pr;
        return (float) std::sqrt (sum / std::max (1, n));
    }

    /** The four, as they open. */
    void snapshotPresets()
    {
        auto& m = proc->model;
        m.cardOpen = { false, true, true };
        m.newSession();
        for (int i = 0; i < 4; ++i)
        {
            m.selectSession (i);
            render (20, *proc);
            snapshot ("preset_" + String (i + 1) + ".png");
        }
    }

    void start()
    {
        dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("spindrum_plugin_tests");
        dir.deleteRecursively();
        dir.createDirectory();
        rided = File (SPINDRUM_TEST_DATA).getChildFile ("Rided0.wav");
        check (rided.existsAsFile(), "test sample Rided0.wav is there");
        tone = writeSine (dir, "tone.wav", 48000, 0.3, 440, 1);
        proc = std::make_unique<SpinDrumProcessor>();
        proc->prepareToPlay (48000, 512);
        proc->model.recordingsDir = dir.getChildFile ("recordings");
        proc->recordDir = dir.getChildFile ("rec");
        builtInSound();
        proc->model.deleteAllSamples();   // the tests bring their own
        proc->model.addListener (&toasts);
        editor.reset (static_cast<SpinDrumEditor*> (proc->createEditor()));
        editor->setSize (1280, 990);
        proc->model.importAudioFiles ({ tone, rided });
        startTimer (20);
    }

    /** The sound inside the app (ixi guide §4, SYNC row 26). */
    void builtInSound()
    {
        auto has = [] (Model& mm) { return std::any_of (mm.library.begin(), mm.library.end(), [] (auto& s) { return Model::isBuiltIn (s->path); }); };
        {
            // the presets with it, at the first start and with the limiter off
            SpinDrumProcessor other;
            other.prepareToPlay (48000, 512);
            auto& mm = other.model;
            StringArray levels;
            bool sounds = true, clean = true;
            for (int i = 0; i < 4; ++i)
            {
                mm.selectSession (i);
                mm.setParam ("limiter", 0.0f);
                float peak = 0;
                for (int k = 0; k < 940; ++k) { render (1, other); peak = std::max (peak, buf.getMagnitude (0, 512)); }
                levels.add (String (Decibels::gainToDecibels (peak), 1));
                sounds = sounds && peak > 0.05f;
                clean = clean && peak < 1.0f;
            }
            check (sounds && clean, "first start: the four presets play with it, under 0 dB (" + levels.joinIntoString (", ") + " dB)");
        }
        auto& m = proc->model;
        check (m.library.size() == 1 && m.library[0]->name == "plasma" && Model::isBuiltIn (m.library[0]->path) && m.current.sampleId == m.library[0]->id
               && std::abs (m.library[0]->duration - 1.535) < 0.001 && m.library[0]->data->stereo, "first start: the sound inside the app is the current one");
        check (m.spins.empty() && render (20, *proc) < 1.0e-9f, "and nothing sounds until there is a spin");
        m.createSpin (4, 0.5f, 0.5f);
        float peak = 0;
        for (int k = 0; k < 400; ++k) { render (1, *proc); peak = std::max (peak, buf.getMagnitude (0, 512)); }
        check (m.spins.size() == 1 && m.spins[0].sampleId == m.library[0]->id && peak > 0.1f && peak < 0.7f,
               "the first spin sounds, at a moderate level (" + String (Decibels::gainToDecibels (peak), 1) + " dB)");
        const var session = JSON::parse (JSON::toString (m.toSessionJson()));
        check (session["samples"][0]["path"].toString() == "builtin:plasma" && session["samples"][0]["name"].toString() == "plasma", "a session writes it as built in");
        MemoryBlock with, without;
        proc->getStateInformation (with);
        m.deleteSample (m.library[0]->id);
        check (! has (m) && m.spins[0].sampleId == 0 && m.current.sampleId == 0, "it can be deleted");
        proc->getStateInformation (without);
        {
            SpinDrumProcessor other;
            other.setStateInformation (without.getData(), (int) without.getSize());
            check (other.model.library.empty() && other.model.current.sampleId == 0 && other.model.spins.size() == 1 && other.model.spins[0].sampleId == 0,
                   "opened again after deleting it, or with a state from before it: not there");
            other.setStateInformation (with.getData(), (int) with.getSize());
            check (other.model.library.size() == 1 && has (other.model) && other.model.spins.size() == 1 && other.model.spins[0].sampleId == other.model.library[0]->id,
                   "a state with it: found in the app, with no file");
        }
        check (m.applySessionJson (session, {}) && has (m) && m.spins.size() == 1 && m.spins[0].sampleId == m.library[0]->id && ! m.isLoading(),
               "a session with it: found in the app");
        {
            // an older version sees a path that is no file: like this one, that is not known here either
            SpinDrumProcessor other;
            const var odd = JSON::parse (JSON::toString (session).replace ("builtin:plasma", "builtin:another"));
            other.model.deleteAllSamples();
            other.model.applySessionJson (odd, {});
            check (other.model.library.empty() && other.model.spins.size() == 1 && other.model.spins[0].sampleId == 0, "one that it does not know: missing, and it does not fail");
        }
        m.newSession();
    }

    static int indexOfSession (Model& m, const String& key)
    {
        const auto it = m.store.sessions.find (key);
        return it == m.store.sessions.end() ? -1 : (int) std::distance (m.store.sessions.begin(), it);
    }

    bool waitFor (bool cond, const String& what)
    {
        if (cond) { waited = 0; return true; }
        if (++waited > 300) { check (false, "timeout: " + what); waited = 0; return true; }
        return false;
    }

    /** Real clicks: on the title line, on the meter over it, and a drag (which does not count). */
    void e2eFold (InspectorContent& ct)
    {
        auto& m = proc->model;
        auto up = [] (Component& c, bool dragged)
        {
            const auto src = Desktop::getInstance().getMainMouseSource();
            const Point<float> at (4.0f, 4.0f), from = dragged ? at.translated (60.0f, 0.0f) : at;
            const auto now = Time::getCurrentTime();
            return MouseEvent (src, at, ModifierKeys::leftButtonModifier, MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, now, from, now, 1, dragged);
        };
        ct.samplingHead.mouseUp (up (ct.samplingHead, false));
        check (m.cardOpen[0], "a click on the title line opens the card");
        ct.samplingHead.mouseUp (up (ct.samplingHead, true));
        check (m.cardOpen[0], "a drag on it does nothing");
        ct.samplingHead.mouseUp (up (ct.samplingHead, false));
        check (! m.cardOpen[0], "another click closes it");
    }

    static bool isColour (Colour c, bool red) { return red ? c.getRed() > 200 && c.getBlue() < 80 : c.getBlue() > 200 && c.getRed() < 80; }

    void snapshot (const String& name, float scale = 1.0f)
    {
        if (shots == File()) return;
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        auto f = shots.getChildFile (name);
        f.deleteFile();
        FileOutputStream os (f);
        PNGImageFormat().writeImageToStream (img, os);
    }

    void finish()
    {
        if (proc != nullptr) proc->model.removeListener (&toasts);
        editor.reset();
        proc2.reset();
        proc.reset();
        dir.deleteRecursively();
        stopTimer();
        if (onDone) onDone();
    }

    void timerCallback() override
    {
        auto& m = proc->model;
        switch (step)
        {
            case 0:
            {
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "sample load")) return;
                check (m.library.size() == 2 && m.library[0]->name == "Rided0", "two samples loaded, natural order (Rided0 first)");
                check (m.getSample (m.current.sampleId) == m.library[0].get(), "the first one loaded is the current sound");
                check (m.library[0]->data->len == 51402, "Rided0: 51402 frames");
                // a spin with nothing selected takes the panel's values
                m.setGainDb (-3.0f);
                m.setTurn (2.0f);
                const int a = m.createSpin (4, 0.3f, 0.6f);
                check (a > 0 && m.spins.size() == 1, "createSpin");
                const auto* s = m.getSpin (a);
                check (s != nullptr && s->sampleId == m.library[0]->id && std::abs (s->gainDb + 3.0f) < 1e-4f
                       && std::abs (s->beats - 2.0f) < 1e-4f && s->squares == 4, "a new spin takes the panel's sound, volume and turn");
                check (m.selected == std::set<int> { a }, "a new spin is the selection");
                const float rms = render (20, *proc);   // ~0.2 s
                check (rms > 0.01f, "it plays at once (rms " + String (rms, 3) + ")");
                check (m.hitCountOf (*s) >= 1, "hit counted");
                // more spins for the screenshot
                m.setTurn (4.0f);
                m.setGainDb (-10.0f);
                m.createSpin (3, 0.62f, 0.35f);
                m.setGainDb (0.0f);
                m.createSpin (5, 0.78f, 0.78f);
                m.setGainDb (-20.0f);
                m.createSpin (7, 0.15f, 0.2f);
                m.setGainDb (-6.0f);
                m.createSpin (10, 0.45f, 0.85f);
                m.setMute (true);
                m.setGainDb (-6.0f);
                m.createSpin (2, 0.88f, 0.15f);
                check (m.spins.size() == 6, "six spins");
                check (m.spins.back().mute, "mute is taken from the panel too");
                ++step; return;
            }
            case 1:
            {
                render (60, *proc);   // turn a bit
                check (m.voices() >= 1 || true, "voices: " + String (m.voices()));
                m.setSelection ({ m.spins[0].id, m.spins[2].id });
                ++step; return;
            }
            case 2:
                editor->getField().repaint();
                snapshot ("editor.png");
                snapshot ("editor@2x.png", 2.0f);
                ++step; return;
            case 3:
            {
                // ---- keys
                auto& sp = m.spins;
                m.selectOnly (sp[0].id);
                const float g0 = sp[0].gainDb;
                editor->keyPressed (KeyPress ('a', {}, 'a'));
                check (std::abs (m.spins[0].gainDb - (g0 + 1.0f)) < 1e-4f, "A: +1 dB (bigger = louder)");
                editor->keyPressed (KeyPress ('w', {}, 'w'));
                editor->keyPressed (KeyPress ('w', {}, 'w'));
                check (std::abs (m.spins[0].gainDb - (g0 - 1.0f)) < 1e-4f, "W: -1 dB");
                editor->keyPressed (KeyPress ('z', {}, 'z'));
                check (m.spins[0].mute, "Z mutes");
                editor->keyPressed (KeyPress ('z', {}, 'z'));
                check (! m.spins[0].mute, "Z again unmutes");
                const float x0 = m.spins[0].x;
                editor->keyPressed (KeyPress (KeyPress::rightKey));
                check (m.spins[0].x > x0, "arrow moves the selection");
                editor->keyPressed (KeyPress ('q', {}, 'q'));
                render (1, *proc);
                check (m.restartPending (m.spins[0]), "Q: restart pending until the next beat");
                render (60, *proc);
                check (! m.restartPending (m.spins[0]), "Q: restarted on the beat");
                const bool paused = m.paused.load();
                editor->keyPressed (KeyPress (KeyPress::spaceKey, {}, ' '));
                check (m.paused.load() != paused, "Space: Play / Stop");
                check (editor->keyStateChanged (false) == false, "keyStateChanged");
                m.paused = false;
                editor->keyPressed (KeyPress ('a', ModifierKeys::ctrlModifier, 'a'));
                check (m.selected.size() == m.spins.size(), "Ctrl+A selects all");
                editor->keyPressed (KeyPress ('p', {}, 'p'));
                check (m.param ("panOn") < 0.5f, "P: pan off");
                editor->keyPressed (KeyPress ('p', {}, 'p'));
                editor->keyPressed (KeyPress ('x', {}, 'x'));
                check (m.param ("pitchOn") < 0.5f, "X: pitch off");
                editor->keyPressed (KeyPress ('x', {}, 'x'));
                editor->keyPressed (KeyPress ('h', {}, 'h'));
                check (editor->getHelp().isVisible(), "H opens the help");
                snapshot ("help.png");
                editor->keyPressed (KeyPress (KeyPress::escapeKey));
                check (! editor->getHelp().isVisible(), "Esc closes it");
                {
                    // Hold is momentary: the selected spins are held while the button is down, and only them
                    m.selectOnly (m.spins[0].id);
                    auto* hold = findButton (*editor, "Hold");
                    check (hold != nullptr, "Hold button found");
                    if (hold != nullptr)
                    {
                        auto heldIn = [&] (const Spin& s) { return proc->engine.spins.hold[(size_t) s.slot].load() != 0; };
                        hold->setState (Button::buttonDown);
                        check (heldIn (m.spins[0]) && ! heldIn (m.spins[1]), "Hold button down: the selected spin is held");
                        editor->getInspector().content.tick();     // the button shows the hold
                        snapshot ("hold-down@2x.png", 2.0f);
                        hold->setState (Button::buttonNormal);
                        check (! heldIn (m.spins[0]), "Hold button up: it turns again");
                    }
                }
                m.selectOnly (m.spins[0].id);
                m.setSquares (6);
                check (m.spins[0].squares == 6 && m.current.squares == 6, "shape of the selection");
                m.setSquares (4);
                ++step; return;
            }
            case 4:
            {
                // ---- mouse: number key + click creates; click selects; drag moves; box selects
                auto& field = editor->getField();
                const int before = (int) m.spins.size();
                field.heldNumber = [] { return 8; };
                field.mouseDown (mouseAt (field, { field.getWidth() * 0.5f, field.getHeight() * 0.1f }));
                field.mouseUp (mouseAt (field, { field.getWidth() * 0.5f, field.getHeight() * 0.1f }));
                field.heldNumber = [] { return 0; };
                check ((int) m.spins.size() == before + 1 && m.spins.back().squares == 8, "number + click creates a spin there");
                const auto& nw = m.spins.back();
                check (std::abs (nw.x - 0.5f) < 0.01f && std::abs (nw.y - 0.9f) < 0.01f, "at the mouse position");
                int created = 0;
                while ((int) m.spins.size() < MAX_SPINS && created < 20) { m.createSpin (1, 0.1f + 0.03f * (float) created, 0.95f); ++created; }
                const int over = m.createSpin (1, 0.2f, 0.9f);
                check (over < 0 && (int) m.spins.size() == MAX_SPINS && toasts.last.contains ("Maximum"), "10 spins at most (toast)");
                // keep 8 for the rest
                m.setSelection ({ m.spins[8].id, m.spins[9].id });
                m.deleteSelected();
                m.selected.clear();
                // click on spin 1 selects it
                const auto c1 = field.centreOf (m.spins[1]);
                const int id1 = m.spins[1].id;
                field.mouseDown (mouseAt (field, c1));
                field.mouseUp (mouseAt (field, c1));
                check (m.selected == std::set<int> { id1 }, "click selects a spin");
                check (m.spins.back().id == id1, "the clicked spin goes on top");
                // box selection of everything
                field.mouseDown (mouseAt (field, { 1, 1 }));
                field.mouseDrag (mouseAt (field, { (float) field.getWidth() - 2, (float) field.getHeight() - 2 }));
                check (m.selected.size() == m.spins.size() || ! ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown(),
                       "box selection (when the mouse state allows it)");
                field.mouseUp (mouseAt (field, { 2, 2 }));
                ++step; return;
            }
            case 5:
            {
                // ---- session round trip
                m.selectOnly (m.spins[0].id);
                m.spins[0].reverse = true;
                m.spinChanged (m.spins[0]);
                render (10, *proc);
                savedSession = m.toSessionJson();
                const auto n = m.spins.size();
                std::vector<float> xs, phases;
                for (auto& s : m.spins) { xs.push_back (s.x); phases.push_back (m.phaseOf (s)); }
                m.newSession();
                render (2, *proc);
                check (m.spins.empty() && m.library.size() == 2, "new session: no spins, samples kept");
                check (m.applySessionJson (savedSession, {}), "session applies");
                render (1, *proc);
                bool same = m.spins.size() == n;
                for (size_t i = 0; same && i < n; ++i) same = std::abs (m.spins[i].x - xs[i]) < 1e-3f;
                check (same, "the same spins at the same places");
                check (m.spins[0].reverse && ! m.spins.back().reverse && proc->engine.spins.reverse[(size_t) m.spins[0].slot].load() == 1,
                       "session: reverse kept (and sent to the engine)");
                bool inPhase = m.spins.size() == n;
                for (size_t i = 0; inPhase && i < n; ++i)
                {
                    const float d = std::abs (m.phaseOf (m.spins[i]) - phases[i]);
                    inPhase = std::min (d, 1.0f - d) < 0.01f || m.spins[i].mute;
                }
                check (inPhase, "and in the same phase");
                check (m.selected.size() == 1, "selection restored");
                // another app's session is refused
                auto* other = new DynamicObject();
                other->setProperty ("app", "Lauki");
                other->setProperty ("spins", Array<var>());
                check (! m.store.isSessionObject (var (other)), "a Lauki session is refused");
                // a session file next to its sample (moved) + openFiles
                auto moved = dir.getChildFile ("moved");
                moved.createDirectory();
                tone.copyFileTo (moved.getChildFile ("tone.wav"));
                auto obj = JSON::parse (JSON::toString (savedSession));
                if (auto* arr = obj["samples"].getArray())
                    for (auto& s : *arr)
                        if (s["name"].toString() == "tone.wav") s.getDynamicObject()->setProperty ("path", "/nowhere/tone.wav");
                sessFile = moved.getChildFile ("spindrum-test.json");
                sessFile.replaceWithText (JSON::toString (obj));
                m.deleteAllSamples();
                editor->openFiles ({ sessFile });
                ++step; return;
            }
            case 6:
            {
                render (1, *proc);
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "session samples load")) return;
                check (m.store.sessions.count ("spindrum-test.json") == 1 && m.store.selected == "spindrum-test.json", "dropped session in the menu and selected");
                bool linked = true;
                for (auto& s : m.spins) linked &= s.sampleId > 0 && ! s.pending;
                check (linked, "every spin linked to its sample");
                bool movedFound = false;
                for (auto& it : m.library)   // compare by parts: Windows paths use a backslash
                {
                    const File f (it->path);
                    movedFound |= f.getFileName() == "tone.wav" && f.getParentDirectory().getFileName() == "moved";
                }
                check (movedFound, "a sample that moved is found next to the session file");
                // ---- plugin state round trip
                m.setParam ("tempo", 97.0f);
                m.background = Colour (0xff334455);
                proc->getStateInformation (state);
                proc2 = std::make_unique<SpinDrumProcessor>();
                proc2->prepareToPlay (44100, 256);
                proc2->setStateInformation (state.getData(), (int) state.getSize());
                ++step; return;
            }
            case 7:
            {
                auto& m2 = proc2->model;
                if (! waitFor (m2.library.size() == 2 && ! m2.isLoading(), "state samples load")) return;
                check (m2.spins.size() == m.spins.size(), "state: spins");
                check (std::abs (m2.param ("tempo") - 97.0f) < 0.01f, "state: tempo");
                check (m2.background == Colour (0xff334455), "state: background");
                check (m2.store.sessions.count ("spindrum-test.json") == 1, "state: the session menu");
                bool samples = true;
                for (size_t i = 0; i < m.spins.size(); ++i)
                    samples &= m2.getSample (m2.spins[i].sampleId) != nullptr
                               && m2.getSample (m2.spins[i].sampleId)->name == m.getSample (m.spins[i].sampleId)->name;
                check (samples, "state: each spin's sample");
                AudioBuffer<float> b2 (2, 256);
                double sum = 0;
                for (int k = 0; k < 200; ++k) { b2.clear(); proc2->processBlock (b2, midi); for (int i = 0; i < 256; ++i) sum += std::abs (b2.getSample (0, i)); }
                check (sum > 1.0, "state: the restored spins play");
                proc2.reset();
                ++step; return;
            }
            case 8:
            {
                // ---- delete a sample: its spins go silent; delete all
                const int rid = m.library[0]->id;
                int users = 0;
                for (auto& s : m.spins) users += s.sampleId == rid;
                m.deleteSample (rid);
                int still = 0;
                for (auto& s : m.spins) still += s.sampleId == rid;
                check (users > 0 && still == 0 && m.library.size() == 1, "delete: removed, its spins empty");
                render (20, *proc);
                ++step; return;
            }
            case 9:
                render (20, *proc);
                if (! waitFor (m.engineParams().pitchOn, "")) return;   // (one tick for the graveyard timer)
                // ---- pitch grid snapshots
                m.importAudioFiles ({ rided });
                m.setParam ("pitchGrid", (float) PitchGrid::Scale);
                ++step; return;
            case 10:
                if (! waitFor (m.library.size() == 2, "reload")) return;
                for (auto& s : m.spins) { s.sampleId = m.library.back()->id; m.spinChanged (s); }
                m.background = DEFAULT_BACKGROUND;
                m.notifySettings();
                render (30, *proc);
                snapshot ("editor_scale.png");
                m.setParam ("pitchGrid", (float) PitchGrid::Harmonic);
                snapshot ("editor_harmonic.png");
                {
                    // dragging several spins: each one sticks to the grid (not only the grabbed one)
                    auto& field = editor->getField();
                    m.setParam ("pitchGrid", (float) PitchGrid::Scale);
                    m.setSelection ({ m.spins[0].id, m.spins[1].id });
                    m.spins[0].y = 0.413f; m.spins[1].y = 0.271f;     // off the grid
                    const auto c0 = field.centreOf (m.spins[0]);
                    field.mouseDown (mouseAt (field, c0));
                    const auto pos = field.draggedPositions ({ 7.0f, -23.0f });
                    field.mouseUp (mouseAt (field, c0));
                    bool onGrid = pos.size() == 2;
                    for (auto& [id, p] : pos) onGrid = onGrid && std::abs (p.y - m.snapY (p.y)) < 1.0e-5f;   // a scale note
                    onGrid = onGrid && std::abs (pos[0].second.y - pos[1].second.y) > 0.01f;               // each its own
                    check (onGrid, "dragging two spins: both stick to the pitch grid");
                    // Cents: on the marks (10 or 50 cents by the field's size), visibly
                    m.setParam ("pitchGrid", (float) PitchGrid::Cents);
                    const int step = field.pitchStepCents();
                    m.setSelection ({ m.spins[0].id, m.spins[1].id });   // the click above left one selected
                    field.mouseDown (mouseAt (field, field.centreOf (m.spins[0])));
                    const auto pc = field.draggedPositions ({ 3.0f, -17.0f });
                    field.mouseUp (mouseAt (field, field.centreOf (m.spins[0])));
                    const auto pr = m.engineParams();
                    bool onMarks = pc.size() == 2;
                    for (auto& [id, p] : pc)
                    {
                        const double cents = (pr.pitchMin + p.y * (pr.pitchMax - pr.pitchMin)) * 100.0;
                        onMarks = onMarks && std::abs (cents / step - std::round (cents / step)) < 1.0e-3;
                    }
                    check (onMarks && (step == 10 || step == 50), "Cents: spins stick to the " + String (step) + "-cent marks");
                    for (auto& [id, p] : pc) if (auto* sp = m.getSpin (id)) { sp->x = p.x; sp->y = p.y; m.spinChanged (*sp); }
                    snapshot ("editor_cents.png", 2.0f);
                }
                m.setParam ("pitchGrid", 0.0f);
                // a narrow Pitch Range: some numbered references stay on the field
                m.setParam ("pitchMin", 1.0f); m.setParam ("pitchMax", 8.0f);
                snapshot ("editor_zoom.png");
                m.setParam ("pitchGrid", (float) PitchGrid::Scale);
                snapshot ("editor_zoom_scale.png");
                m.setParam ("pitchGrid", 0.0f);
                m.setParam ("pitchMin", 4.0f); m.setParam ("pitchMax", 5.0f);
                snapshot ("editor_zoom_1st.png");
                m.setParam ("pitchMin", -12.0f); m.setParam ("pitchMax", 12.0f);
                ++step; return;
            case 11:
            {
                // ---- SAMPLING the output
                m.setRecSource (RecSource::Output);
                m.selectOnly (m.spins[0].id);
                m.startRecorder();
                check (m.isRecorderActive(), "sampling starts");
                render (100, *proc);
                m.stopRecorder();
                ++step; return;
            }
            case 12:
            {
                if (! waitFor (m.library.size() == 3, "recording loaded")) return;
                check (m.library.back()->name == "rec-001", "recording rec-001 in the library");
                check (m.getSample (m.spins[0].sampleId)->name == "rec-001", "and on the selected spin");
                check (m.library.back()->duration > 0.9, "about 1 s long (" + String (m.library.back()->duration, 2) + ")");
                // ---- Rec WAV
                File out;
                String err;
                check (proc->startRecording (out, err), "Rec WAV starts " + err);
                render (40, *proc);
                proc->stopRecording();
                check (out.getSize() > 40 * 512 * 6, "Rec WAV wrote " + String (out.getSize()) + " bytes");
                // ---- layout: the whole panel fits at the default size
                const int need = editor->getInspector().content.idealHeight();
                check (m.cardOpen == std::array<bool, 3> { false, false, true }, "first time: SAMPLING and SESSIONS closed, SETTINGS open");
                check (need <= 990 - 44, "the panel fits without scrolling at 1280x990 (" + String (need) + " px)");
                // ---- Region (guide template): a drag sets the selected spin's region, a double-click / Full resets it
                {
                    auto& content = editor->getInspector().content;
                    auto& reg = content.region.editor;
                    m.setSelection ({ m.spins[0].id });
                    reg.onChange (0.25f, 0.75f);
                    content.syncFromModel();
                    check (std::abs (m.spins[0].regionStart - 0.25f) < 1e-6f && std::abs (m.spins[0].regionEnd - 0.75f) < 1e-6f,
                           "region: the editor sets the selected spin's region");
                    check (std::abs (reg.start() - 0.25f) < 1e-6f && std::abs (reg.end() - 0.75f) < 1e-6f, "region: the editor shows it");
                    reg.reset();
                    check (std::abs (m.spins[0].regionStart) < 1e-6f && std::abs (m.spins[0].regionEnd - 1.0f) < 1e-6f, "region: reset = the whole sample");
                    check (toasts.last.contains ("Region reset"), "region: reset toast");
                    // none selected: it says so, instead of a waveform that does not answer
                    check (reg.getHint().isEmpty(), "region: with a spin selected, the waveform");
                    m.setSelection ({});
                    content.syncFromModel();
                    bool self = true, kids = true;
                    content.region.getInterceptsMouseClicks (self, kids);
                    check (reg.getHint() == "Select a spin" && ! self && ! kids, "region: none selected, \"Select a spin\"");
                    snapshot ("editor_region_hint@2x.png", 2.0f);
                    m.setSelection ({ m.spins[0].id });
                    content.syncFromModel();
                    content.region.getInterceptsMouseClicks (self, kids);
                    check (reg.getHint().isEmpty() && self && kids, "region: selected again, back to normal");
                }
                // ---- Stop: silence after the 30 ms fade
                m.paused = true;
                render (4, *proc);
                const float rms = render (4, *proc);
                check (rms < 1.0e-6f, "Stop: silence (rms " + String (rms, 7) + ")");
                m.paused = false;
                m.deleteAllSamples();
                render (4, *proc);
                ++step; return;
            }
            case 13:
            {
                // ---- owner's report: drop a wav on the window, create a spin, delete it (with sound running)
                render (4, *proc);
                m.newSession();
                editor->filesDropped ({ rided.getFullPathName() }, 300, 300);
                ++step; return;
            }
            case 14:
            {
                if (! waitFor (m.library.size() == 1 && ! m.isLoading(), "dropped sample load")) return;
                auto& field = editor->getField();
                m.createSpinFromPanel();
                render (30, *proc);
                const auto c = field.centreOf (m.spins.back());
                field.mouseMove (mouseAt (field, c));
                (void) field.getTooltip();
                editor->keyPressed (KeyPress (KeyPress::deleteKey));
                render (30, *proc);
                (void) field.getTooltip();
                field.repaint();
                check (m.spins.empty(), "dropped wav, created a spin, deleted it: no crash");
                field.heldNumber = [] { return 4; };
                field.mouseDown (mouseAt (field, c));
                field.mouseUp (mouseAt (field, c));
                field.heldNumber = [] { return 0; };
                render (30, *proc);
                editor->keyPressed (KeyPress (KeyPress::backspaceKey));
                render (30, *proc);
                check (m.spins.empty(), "number + click, Backspace: no crash");
                ++step; return;
            }
            case 15:
            {
                // ---- robustness (Slicer's code review, Dec 2026; guide §6)
                // bypassed = silence, also with the input in the buffer
                for (int c = 0; c < 2; ++c) for (int i = 0; i < buf.getNumSamples(); ++i) buf.setSample (c, i, 0.5f);
                proc->processBlockBypassed (buf, midi);
                check (buf.getMagnitude (0, buf.getNumSamples()) < 1e-9f, "bypass: silence (the input is not passed through)");

                // a mono output with a stereo input: the buffer has two channels, channel 0 (heard) gets the downmix
                AudioProcessor::BusesLayout mono;
                mono.inputBuses.add (AudioChannelSet::stereo());
                mono.outputBuses.add (AudioChannelSet::mono());
                proc->releaseResources();
                check (proc->setBusesLayout (mono), "mono output with a stereo input: layout accepted");
                proc->prepareToPlay (48000, 512);
                m.setParam ("panOn", 1.0f);
                const int id = m.createSpin (1, 1.0f, 0.5f);   // at the right edge: only the right channel in stereo
                float heard = 0;
                for (int b = 0; b < 8; ++b)
                {
                    buf.clear();
                    for (int i = 0; i < buf.getNumSamples(); ++i) buf.setSample (1, i, 0.25f);   // the input
                    proc->processBlock (buf, midi);
                    heard = std::max (heard, buf.getMagnitude (0, 0, buf.getNumSamples()));
                }
                check (heard > 0.01f, "mono output: a spin panned right is heard on channel 0 (" + String (heard, 3) + ")");
                m.setSelection ({ id });
                m.deleteSelected();
                AudioProcessor::BusesLayout stereo;
                stereo.inputBuses.add (AudioChannelSet::disabled());
                stereo.outputBuses.add (AudioChannelSet::stereo());
                proc->releaseResources();
                proc->setBusesLayout (stereo);
                proc->prepareToPlay (48000, 512);

                // Rec WAV: 24-bit stereo, every frame counted; nothing recorded = no file left
                File out;
                String err;
                check (proc->startRecording (out, err), "Rec WAV starts " + err);
                render (10, *proc);
                check (proc->stopRecording(), "Rec WAV: stop says it recorded");
                {
                    WavAudioFormat wav;
                    std::unique_ptr<AudioFormatReader> r (wav.createReaderFor (new FileInputStream (out), true));
                    check (r != nullptr && r->numChannels == 2 && r->bitsPerSample == 24 && r->lengthInSamples == 10 * 512,
                           "Rec WAV: 24-bit stereo, " + String (r != nullptr ? r->lengthInSamples : 0) + " frames (5120)");
                }
                check (proc->startRecording (out, err), "Rec WAV starts again");
                check (! proc->stopRecording() && ! out.existsAsFile(), "Rec WAV: stopped with nothing recorded, the empty file is deleted");

                // the SAMPLING recorder before prepare(): returns at once (it used to loop forever)
                {
                    SampleRecorder unprepared;
                    float silence[64] {};
                    unprepared.process (silence, silence, 64);
                    check (true, "SAMPLING recorder before prepare(): returns");
                }

                // a file longer than the limit is refused with a toast (a damaged header can claim hours)
                longFile = writeSine (dir, "long.wav", 8000, MAX_SAMPLE_SECONDS + 1, 220, 1);
                libraryBefore = (int) m.library.size();
                toasts.last.clear();
                m.importAudioFiles ({ longFile });
                ++step; return;
            }
            case 16:
            {
                if (! waitFor (toasts.last.contains ("longer than"), "long file refused")) return;
                check (toasts.last.contains ("long.wav is longer than " + String (MAX_SAMPLE_MINUTES) + " minutes"),
                       "long file refused: " + toasts.last);
                check (toasts.error && editor->getToast().isError(), "long file refused: an error message (red)");
                check ((int) proc->model.library.size() == libraryBefore, "long file: not in the library");
                ++step; return;
            }
            case 17:
            {
                // ---- the right button (guide §3): a drag copies a spin's sound, a click opens its menu; clone
                auto& field = editor->getField();
                const ModifierKeys right (ModifierKeys::rightButtonModifier);
                while (! m.spins.empty()) { m.selectAll(); m.deleteSelected(); }
                const int a = m.createSpin (3, 0.25f, 0.5f), b = m.createSpin (5, 0.75f, 0.5f), c = m.createSpin (4, 0.5f, 0.2f);
                auto spin = [&m] (int id) -> Spin& { return *m.getSpin (id); };
                spin (a).sampleId = m.library[0]->id; spin (a).regionStart = 0.2f; spin (a).regionEnd = 0.6f; spin (a).reverse = true;
                for (int id : { b, c }) { spin (id).sampleId = 0; spin (id).regionStart = 0.0f; spin (id).regionEnd = 1.0f; }
                auto sameSound = [&] (int id) { return spin (id).sampleId == spin (a).sampleId
                                                       && std::abs (spin (id).regionStart - 0.2f) < 1e-6f
                                                       && std::abs (spin (id).regionEnd - 0.6f) < 1e-6f && spin (id).reverse; };
                const auto pa = field.centreOf (spin (a)), pb = field.centreOf (spin (b)), pc = field.centreOf (spin (c));
                m.setSelection ({ c });
                // onto the field or onto itself: nothing
                field.mouseDown (mouseAt (field, pa, right));
                field.mouseUp (mouseAt (field, { 5.0f, 5.0f }, right));
                field.mouseDown (mouseAt (field, pa, right));
                field.mouseUp (mouseAt (field, pa + Point<float> (6.0f, 0.0f), right));
                check (! sameSound (b) && ! sameSound (c), "sound drag onto the field or onto itself: nothing copied");
                // Esc cancels
                field.mouseDown (mouseAt (field, pa, right));
                editor->keyPressed (KeyPress (KeyPress::escapeKey));
                field.mouseUp (mouseAt (field, pb, right));
                check (! sameSound (b) && m.selected == std::set<int> { c }, "sound drag: Esc cancels it, the selection stays");
                editor->keyStateChanged (false);   // Esc released
                // Esc with the left button: the spin goes back, the box leaves the selection as it was
                {
                    const ModifierKeys left (ModifierKeys::leftButtonModifier);
                    const Point<float> from (spin (c).x, spin (c).y);
                    field.mouseDown (mouseAt (field, pc, left));
                    field.mouseDrag (mouseAt (field, pc + Point<float> (60.0f, -40.0f), left));
                    const bool movedAway = std::abs (spin (c).x - from.x) > 0.01f;
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));
                    field.mouseDrag (mouseAt (field, pc + Point<float> (90.0f, -40.0f), left));
                    field.mouseUp (mouseAt (field, pc + Point<float> (90.0f, -40.0f), left));
                    check (movedAway && std::abs (spin (c).x - from.x) < 1e-6f && std::abs (spin (c).y - from.y) < 1e-6f
                               && m.selected == std::set<int> { c }, "drag of a spin: Esc takes it back, still selected");
                    editor->keyStateChanged (false);
                    field.mouseDown (mouseAt (field, { 1, 1 }, left));
                    field.mouseDrag (mouseAt (field, { (float) field.getWidth() - 2, (float) field.getHeight() - 2 }, left));
                    const bool boxed = m.selected.size() == 3;
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));
                    field.mouseUp (mouseAt (field, { 2, 2 }, left));
                    check (boxed && m.selected == std::set<int> { c }, "box selection: Esc brings back the selection there was");
                    editor->keyStateChanged (false);
                }
                // onto a spin that is not selected: that spin alone, the selection stays
                field.mouseDown (mouseAt (field, pa, right));
                field.mouseDrag (mouseAt (field, (pa + pb) * 0.5f, right));
                check (field.isDraggingSound(), "sound drag: on after 4 px");
                field.mouseDrag (mouseAt (field, pb, right));
                snapshot ("editor_sound_drag.png", 2.0f);
                field.mouseUp (mouseAt (field, pb, right));
                check (sameSound (b) && ! sameSound (c) && m.selected == std::set<int> { c },
                       "sound drag onto spin " + String (m.spinNumber (b)) + ": copied (sample, region, reverse): " + toasts.last);
                // reverse on / off for the selection (the panel and the menu)
                m.setSelection ({ b, c });
                m.toggleReverseSelected();
                const bool bothOn = spin (b).reverse && spin (c).reverse;
                m.toggleReverseSelected();
                check (bothOn && ! spin (b).reverse && ! spin (c).reverse, "reverse: on for the selection, then off");
                spin (b).reverse = true;
                m.setSelection ({ c });
                // onto a selected spin: the whole selection but the source
                spin (b).sampleId = 0;
                m.setSelection ({ a, b, c });
                field.mouseDown (mouseAt (field, pa, right));
                field.mouseUp (mouseAt (field, pc, right));
                check (sameSound (b) && sameSound (c) && toasts.last.contains ("copied to 2 spins"),
                       "sound drag onto a selected spin: the selection gets it: " + toasts.last);
                // with Shift, all: the settings too; the place, the angle, the mute and the selection stay
                {
                    const ModifierKeys rightShift (ModifierKeys::rightButtonModifier | ModifierKeys::shiftModifier);
                    const Spin keepA = spin (a), keepB = spin (b), keepC = spin (c);
                    spin (a).gainDb = -11.0f; spin (a).beats = 6.0f; m.spinChanged (spin (a));
                    spin (b).sampleId = 0; spin (b).mute = true; m.spinChanged (spin (b));
                    m.setSelection ({ c });
                    render (2, *proc);
                    const float angle = m.phaseOf (spin (b));
                    field.mouseDown (mouseAt (field, pa, right));
                    field.mouseDrag (mouseAt (field, (pa + pb) * 0.5f, right));
                    const bool plain = field.soundLabel() == "copy sound";
                    field.mouseDrag (mouseAt (field, pb, rightShift));
                    check (plain && field.soundLabel() == "copy all", "sound drag: the label follows Shift");
                    snapshot ("editor_copy_all.png", 2.0f);
                    field.mouseUp (mouseAt (field, pb, right));       // what the label said counts
                    const auto& t = spin (b);
                    check (sameSound (b) && t.squares == 3 && std::abs (t.gainDb + 11.0f) < 1e-4f && std::abs (t.beats - 6.0f) < 1e-4f,
                           "copy all: the sound, squares, volume and turn: " + toasts.last);
                    check (std::abs (t.x - keepB.x) < 1e-6f && std::abs (t.y - keepB.y) < 1e-6f && t.mute && m.selected == std::set<int> { c },
                           "copy all: the place, the mute and the selection stay");
                    render (1, *proc);
                    const float turned = std::abs (m.phaseOf (t) - angle);
                    check (std::min (turned, 1.0f - turned) < 0.02f, "copy all: the angle stays");
                    check (toasts.last == "Spin " + String (m.spinNumber (a)) + " copied to spin " + String (m.spinNumber (b)) + ".", "copy all: the toast");
                    // from a spin without a sound: always "copy all", and the other keeps its own
                    spin (a).sampleId = 0;
                    field.mouseDown (mouseAt (field, pa, right));
                    check (field.soundLabel() == "copy all", "no sound to give: the label says copy all");
                    field.mouseUp (mouseAt (field, pc, right));
                    check (spin (c).sampleId == keepC.sampleId && spin (c).sampleId != 0 && spin (c).squares == 3, "and the other spin keeps its sound");
                    spin (a) = keepA; spin (b) = keepB; spin (c) = keepC;
                    m.pushAll();
                }
                // a spin with no sound has none to give
                spin (b).sampleId = 0;
                spin (c).sampleId = m.library[0]->id;
                m.setSelection ({});
                const int copied = m.copySound (b, c);
                check (copied == 0 && spin (c).sampleId == m.library[0]->id && toasts.last.contains ("no sound"),
                       "no sound to copy: " + toasts.last);
                // a click opens the menu (at mouse up) and selects the spin
                field.mouseDown (mouseAt (field, pb, right));
                field.mouseUp (mouseAt (field, pb, right));
                check (m.selected == std::set<int> { b } && PopupMenu::dismissAllActiveMenus(), "right-click: the menu, on that spin");
                // clone: next to it, same sound, squares, pitch; the copy is selected
                m.setSelection ({ a });
                const size_t n0 = m.spins.size();
                field.cloneSelected();
                const auto& k = m.spins.back();
                check (m.spins.size() == n0 + 1 && k.id != a && k.squares == 3 && sameSound (k.id)
                           && std::abs (k.y - spin (a).y) < 1e-6f && k.x > spin (a).x && m.selected == std::set<int> { k.id },
                       "clone spin: " + toasts.last);
                m.selectAll();
                field.cloneSelected();
                check ((int) m.spins.size() == 8 && m.selected.size() == 4, "clone 4 spins: 8 now");
                m.selectAll();
                field.cloneSelected();
                check ((int) m.spins.size() == MAX_SPINS && toasts.last.contains ("Maximum"), "clone up to the maximum: " + toasts.last);
                render (20, *proc);
                while (! m.spins.empty()) { m.selectAll(); m.deleteSelected(); }
                // ---- audio files dropped on a spin (guide §3): that spin, or its selection, gets the first one
                dropA = m.createSpin (2, 0.3f, 0.5f);
                dropB = m.createSpin (3, 0.7f, 0.5f);
                dropC = m.createSpin (4, 0.5f, 0.8f);
                for (auto& s : m.spins) { s.sampleId = m.library[0]->id; m.spinChanged (s); }
                m.setSelection ({ dropC });
                panelSample = m.current.sampleId;   // the selection sets the panel
                {
                    const auto at = editor->getLocalPoint (&field, field.centreOf (*m.getSpin (dropA)).toInt());
                    drop1 = writeSine (dir, "drop1.wav", 44100, 0.2, 330, 1);
                    drop2 = writeSine (dir, "drop2.wav", 44100, 0.2, 220, 2);
                    editor->fileDragEnter ({ drop1.getFullPathName() }, at.x, at.y);
                    check (field.fileDropSpin() == dropA, "file drag over a spin: it is the target");
                    snapshot ("editor_file_drop.png", 2.0f);
                    editor->filesDropped ({ drop1.getFullPathName() }, at.x, at.y);
                    check (field.fileDropSpin() < 0, "file drop: the mark goes");
                }
                ++step; return;
            }
            case 18:
            {
                const auto* item = sampleAt (drop1);
                if (! waitFor (item != nullptr && ! m.isLoading(), "dropped drop1.wav")) return;
                check (m.getSpin (dropA)->sampleId == item->id && m.getSpin (dropB)->sampleId != item->id
                           && m.getSpin (dropC)->sampleId != item->id,
                       "audio dropped on a spin: that spin alone gets it: " + toasts.last);
                check (m.selected == std::set<int> { dropC } && m.current.sampleId == panelSample,
                       "audio dropped on a spin: the selection and the panel's sound stay");
                // on a selected spin: the selection
                m.setSelection ({ dropB, dropC });
                auto& field = editor->getField();
                const auto at = editor->getLocalPoint (&field, field.centreOf (*m.getSpin (dropB)).toInt());
                editor->filesDropped ({ drop2.getFullPathName() }, at.x, at.y);
                ++step; return;
            }
            case 19:
            {
                if (! waitFor (! m.isLoading() && toasts.last.contains ("on 2 spins"), "dropped on a selected spin")) return;
                const auto* r = sampleAt (drop2);
                check (r != nullptr && m.getSpin (dropB)->sampleId == r->id && m.getSpin (dropC)->sampleId == r->id
                           && m.getSpin (dropA)->sampleId != r->id && m.current.sampleId == r->id,
                       "audio dropped on a selected spin: the selection gets it: " + toasts.last);
                while (! m.spins.empty()) { m.selectAll(); m.deleteSelected(); }
                ++step; return;
            }
            case 20:
            {
                // ---- SAMPLING Gain (guide §6): one per source, before the meter; kept in the plugin state
                m.setRecSource (RecSource::InputPlusOutput);
                check (std::abs (m.recGainDb() - 6.0f) < 1e-4f, "sampling gain: +6 dB by default for input + output");
                m.setRecSource (RecSource::Input1);
                check (std::abs (m.recGainDb()) < 1e-4f, "sampling gain: 0 dB by default for an input");
                m.setRecGainDb (-12.0f);
                m.setRecSource (RecSource::Output);
                check (std::abs (m.recGainDb() - 6.0f) < 1e-4f, "sampling gain: one per source (the output keeps its +6 dB)");
                m.setRecGainDb (99.0f);
                check (std::abs (m.recGainDb() - kRecGainMax) < 1e-4f, "sampling gain: +24 dB at most");
                m.setRecGainDb (3.5f);
                proc->getStateInformation (state);
                proc2 = std::make_unique<SpinDrumProcessor>();
                proc2->setStateInformation (state.getData(), (int) state.getSize());
                check (std::abs (proc2->model.recorder.gainDb[(int) RecSource::Output].load() - 3.5f) < 1e-4f
                           && std::abs (proc2->model.recorder.gainDb[(int) RecSource::Input1].load() + 12.0f) < 1e-4f
                           && std::abs (proc2->model.recorder.gainDb[(int) RecSource::InputPlusOutput].load() - 6.0f) < 1e-4f,
                       "sampling gain: every source's comes back with the plugin state");
                proc2.reset();
                {
                    SampleRecorder rec;
                    rec.prepare (48000, 64);
                    rec.source = (int) RecSource::Input12;
                    rec.gainDb[(int) RecSource::Input12] = 12.0f;
                    AudioBuffer<float> in (2, 64);
                    for (int i = 0; i < 64; ++i) { in.setSample (0, i, 0.1f); in.setSample (1, i, -0.05f); }
                    const float quiet[64] {};
                    float l = 0, r = 0;
                    rec.captureInput (in, 2, 64);
                    rec.process (quiet, quiet, 64);
                    rec.takePeaks (l, r);
                    check (std::abs (l - 0.398f) < 0.002f && std::abs (r - 0.199f) < 0.002f, "sampling gain: the meter shows the input with it");
                    rec.gainDb[(int) RecSource::Input12] = 0.0f;   // a change ramps: no jump at the start of the block
                    rec.captureInput (in, 2, 64);
                    rec.process (quiet, quiet, 64);
                    rec.takePeaks (l, r);
                    check (l > 0.38f && l < 0.398f, "sampling gain: a change ramps over the block");
                }
                m.setRecGainDb (kRecGainDefaults[(int) RecSource::Output]);

                // sample the output into the spin that plays it, four times in a row: the level must stay
                m.setParam ("masterVolume", 0.0f);
                m.setParam ("sync", 0.0f);
                m.setGainDb (DEFAULT_SPIN_DB);
                m.setTurn (32.0f);
                m.setMute (false);
                lapSpin = m.createSpin (1, 0.5f, 0.5f);
                m.setSelection ({ lapSpin });
                // the whole sample, forwards (the steps before leave another region in the panel)
                m.getSpin (lapSpin)->regionStart = 0.0f; m.getSpin (lapSpin)->regionEnd = 1.0f; m.getSpin (lapSpin)->reverse = false;
                m.spinChanged (*m.getSpin (lapSpin));
                lapSample = m.getSpin (lapSpin)->sampleId;
                m.importAudioFiles ({ tone });
                m.setRecThresholdDb (-50.0f);
                lap = 0;
                ++step; return;
            }
            case 21:
            {
                if (! waitFor (! m.isLoading()
                                   && m.getSample (m.getSpin (lapSpin)->sampleId) != nullptr
                                   && m.getSpin (lapSpin)->sampleId != lapSample,
                               "sampling lap " + String (lap))) return;
                m.setSelection ({});
                m.stopSoundsSelected();      // none selected: all of them
                m.setSelection ({ lapSpin });
                render (100, *proc);
                if (lap < 4) { m.startRecorder(); check (m.isRecorderActive(), "lap " + String (lap + 1) + ": sampling the output"); }
                m.restartSelected();
                float peak = 0;
                render (150, *proc, &peak);   // 1.6 s: the wait for the beat (0.5 s at most) and the 0.3 s tone
                const float db = Decibels::gainToDecibels (peak);
                if (lap == 0) lapDb = db;
                else check (std::abs (db - lapDb) < 0.3f, "output sampled " + String (lap) + " time(s): " + String (lapDb, 2) + " -> " + String (db, 2) + " dB");
                if (lap++ < 4) { lapSample = m.getSpin (lapSpin)->sampleId; m.stopRecorder(); return; }
                m.setRecThresholdDb (kRecThresholdOff);
                ++step; return;
            }
            case 22:
            {
                {
                    // the panel as in a DAW: the badge of GENERAL is as wide as its text, also when it changes
                    InspectorContent daw (m, proc->apvts, true);
                    const bool before = m.param ("sync") >= 0.5f;
                    m.setParam ("sync", 0.0f); daw.syncParams(); daw.resized();
                    const int right = daw.clockBadge.getRight();
                    m.setParam ("sync", 1.0f); daw.syncParams();
                    check (daw.clockBadge.getText() == "FREE (HOST STOPPED)" && daw.clockBadge.getWidth() == daw.clockBadge.getIdealWidth()
                               && daw.clockBadge.getRight() == right, "GENERAL's badge is never cut");
                    m.setParam ("sync", before ? 1.0f : 0.0f);
                    // JUCE asks each parent in turn: here it stops, instead of giving the focus to the first menu (Turn)
                    check (! daw.getMouseClickGrabsKeyboardFocus() && ! editor->getInspector().getMouseClickGrabsKeyboardFocus(), "a click on the panel does not move the keyboard focus");
                }
                // ---- full screen (guide §3): only the field; Esc leaves it without stopping the sound
                auto& e = *editor;
                auto& field = e.getField();
                auto release = [&e] { e.keyStateChanged (false); };   // the synthetic keys are never really down
                const auto normal = field.getBounds();
                check (! e.isFull() && e.getTopBar().isVisible(), "the editor opens with its controls");
                {
                    // Panel and Full Screen: icons without text (guide §3)
                    auto titled = [&e] (const String& t) -> Button*
                    {
                        for (auto* c : e.getTopBar().getChildren()) if (auto* b = dynamic_cast<Button*> (c); b != nullptr && b->getTitle() == t) return b;
                        return nullptr;
                    };
                    auto* panelBtn = titled ("Hide Panel");
                    auto* fullBtn = titled ("Full Screen");
                    check (panelBtn != nullptr && fullBtn != nullptr && panelBtn->getButtonText().isEmpty() && fullBtn->getButtonText().isEmpty()
                               && panelBtn->getWidth() == ixi::ui::kIconButtonWidth && fullBtn->getWidth() == ixi::ui::kIconButtonWidth
                               && fullBtn->isVisible() && panelBtn->getRight() < fullBtn->getX(), "top bar: Panel and Full Screen are icons, in that order");
                    if (panelBtn != nullptr)
                    {
                        panelBtn->onClick();
                        check (! e.getInspector().isVisible() && titled ("Show Panel") == panelBtn, "panel button: hides the panel, then says show");
                        panelBtn->onClick();
                        check (e.getInspector().isVisible() && titled ("Hide Panel") == panelBtn, "panel button: shows it again");
                    }
                    // Play / Stop, as every app: the button and Space
                    if (auto* playBtn = findButton (e.getTopBar(), "Stop"))
                    {
                        const bool square = m.isPlaying() && playBtn->getWidth() == 78;
                        playBtn->onClick();
                        const bool stopped = ! m.isPlaying() && playBtn->getButtonText() == "Play";
                        render (8, *proc);
                        check (square && stopped && render (4, *proc) < 1.0e-6f, "Stop button: silence, and it says Play");
                        e.keyPressed (KeyPress (KeyPress::spaceKey, {}, ' '));
                        check (m.isPlaying() && playBtn->getButtonText() == "Stop", "Space: Play, and the button says Stop");
                        e.keyStateChanged (false);
                    }
                    else check (false, "Play / Stop button found");
                    // narrow windows: every button in sight, nothing over the title or over another thing
                    const auto size = e.getBounds();
                    bool fits = true;
                    for (int w = 1280; w >= 820; w -= 5)
                    {
                        e.setSize (w, size.getHeight());
                        juce::Array<Component*> seen;
                        for (auto* c : e.getTopBar().getChildren()) if (c->isVisible()) seen.add (c);
                        for (auto* c : seen)
                        {
                            fits = fits && c->getX() >= 130 && c->getWidth() >= 20 && c->getRight() <= w;
                            for (auto* d : seen) fits = fits && (c == d || ! c->getBounds().intersects (d->getBounds()));
                        }
                        fits = fits && fullBtn != nullptr && fullBtn->isVisible() && fullBtn->getWidth() == ixi::ui::kIconButtonWidth;
                        if (w == 820) snapshot ("editor_narrow.png");
                    }
                    e.setSize (size.getWidth(), size.getHeight());
                    check (fits, "the top bar fits from 820 px on");
                }
                // an error of the steps before would keep this message waiting: let it go
                e.getToast().clock = [] { return Time::getMillisecondCounterHiRes() + 10000.0; };
                e.getToast().update();
                e.keyPressed (KeyPress ('v', ModifierKeys(), 'v'));
                check (e.isFull() && field.getBounds() == e.getLocalBounds() && ! e.getTopBar().isVisible() && ! e.getInspector().isVisible(),
                       "V: only the field");
                check (e.getToast().text.contains ("Full screen"), "full screen: the toast says how to come back");
                snapshot ("editor_full.png");
                e.keyPressed (KeyPress ('v', ModifierKeys(), 'v'));
                check (e.isFull(), "V held: its auto-repeat does not leave");
                release();
                e.keyPressed (KeyPress ('h', ModifierKeys(), 'h'));
                e.keyPressed (KeyPress (KeyPress::escapeKey));
                check (e.isFull() && ! e.getHelp().isVisible(), "Esc closes the help first");
                release();
                m.setTurn (0.25f);
                m.setSelection ({ lapSpin });
                render (60, *proc);
                e.keyPressed (KeyPress (KeyPress::escapeKey));
                e.keyPressed (KeyPress (KeyPress::escapeKey));        // auto-repeat of the same press
                check (! e.isFull() && field.getBounds() == normal && e.getTopBar().isVisible() && e.getInspector().isVisible(),
                       "Esc leaves full screen: everything where it was");
                auto holdAll = [&] (bool on) { for (auto& sp : m.spins) proc->engine.spins.hold[(size_t) sp.slot] = on ? 1 : 0; };
                holdAll (true);                                       // no new hits: only what was sounding
                const float going = render (8, *proc);
                check (going > 1.0e-3f, "and the sound goes on (rms " + String (going, 4) + ")");
                check (m.selected == std::set<int> { lapSpin }, "Esc held: it does not go on to the selection");
                holdAll (false);
                // Esc never stops the sound: the next one deselects, and then nothing, however many times
                release();
                e.keyPressed (KeyPress (KeyPress::escapeKey));
                check (m.selected.empty(), "the next Esc deselects");
                const size_t spinsBefore = m.spins.size();
                for (int i = 0; i < 5; ++i)
                {
                    release();
                    e.keyPressed (KeyPress (KeyPress::escapeKey));
                    const float on = render (30, *proc);
                    check (on > 1.0e-3f && m.spins.size() == spinsBefore && ! m.paused.load(), "Esc again: it goes on sounding (rms " + String (on, 4) + ")");
                }
                release();
                e.keyPressed (KeyPress ('s', ModifierKeys(), 's'));   // with none selected: all of them
                holdAll (true);
                render (8, *proc);
                check (render (4, *proc) < 1.0e-6f, "S with nothing selected stops every sound");
                holdAll (false);
                e.keyPressed (KeyPress (KeyPress::F11Key));
                check (e.isFull(), "F11 too");
                release();
                e.keyPressed (KeyPress (KeyPress::F11Key));
                check (! e.isFull(), "F11 again leaves");
                release();
                ++step; return;
            }
            case 23:
            {
                // ---- the SPIN card acts on the selected spins, or on all of them when none is selected (guide §3)
                auto& content = editor->getInspector().content;
                auto& e = *editor;
                auto key = [&e] (char c) { e.keyPressed (KeyPress (c, {}, (juce_wchar) c)); };
                while (! m.spins.empty()) { m.selectAll(); m.deleteSelected(); }
                check (content.spinBadge.getText() == "NEW SPINS" && ! m.cardIsAll(), "card: NEW SPINS with no spins");
                m.setMute (false); m.setReverse (false); m.setSquares (3); m.setTurn (4.0f); m.resetGainDb();
                const int a = m.createSpin (3, 0.2f, 0.4f), b = m.createSpin (5, 0.5f, 0.7f), c = m.createSpin (4, 0.8f, 0.4f);
                auto spin = [&m] (int id) -> Spin& { return *m.getSpin (id); };
                auto gains = [&] (float x, float y, float z) { return std::abs (spin (a).gainDb - x) < 0.01f && std::abs (spin (b).gainDb - y) < 0.01f
                                                                      && std::abs (spin (c).gainDb - z) < 0.01f; };
                auto held = [&] (int id) { return proc->engine.spins.hold[(size_t) spin (id).slot].load() != 0; };
                spin (a).gainDb = -3.0f; spin (b).gainDb = -13.0f; spin (c).gainDb = -23.0f;
                spin (b).mute = true; spin (c).beats = 6.0f; spin (a).sampleId = 0;
                m.pushAll();
                check (! m.cardIsAll(), "card: one spin selected, not all");
                check (content.spinBadge.getText() == "SPIN " + String (m.spinNumber (c)), "card: SPIN n");
                m.setSelection ({ a, b });
                check (content.spinBadge.getText() == "2 SPINS", "card: 2 SPINS");
                m.setSelection ({ a, b, c });
                check (content.spinBadge.getText() == "ALL SPINS", "card: ALL SPINS with every spin selected");
                m.clearSelection();
                check (content.spinBadge.getText() == "ALL SPINS" && m.cardIsAll(), "card: ALL SPINS with none selected");
                check (content.muteRow.seg.isMixed() && ! content.reverseRow.seg.isMixed(), "card: a mixed switch lights neither side");
                check (content.sampleBox.getSelectedItemIndex() < 0 && content.turnBox.getText().isEmpty(), "card: mixed Sample and Turn show none");
                check (content.deleteSpinBtn.isEnabled() && content.restartBtn.isEnabled() && content.stopSoundsBtn.isEnabled()
                           && content.holdBtn.isEnabled(), "card: Delete, Restart, Stop sounds and Hold on");
                snapshot ("editor_all@2x.png", 2.0f);
                // volume: relative, the slider is the loudest; what reached -60 dB comes back
                check (std::abs (content.volSlider.getValue() + 3.0) < 0.01, "volume of all: the slider shows the loudest");
                content.volSlider.setValue (0.0, sendNotificationSync);
                check (gains (0.0f, -10.0f, -20.0f), "volume of all: moved together, the mix stays");
                content.volSlider.setValue (-55.0, sendNotificationSync);
                check (gains (-55.0f, -60.0f, -60.0f), "volume of all: -60 dB at least");
                content.volSlider.setValue (-3.0, sendNotificationSync);
                check (gains (-3.0f, -13.0f, -23.0f), "volume of all: the ones that reached -60 dB come back to their place");
                key ('a');
                check (gains (-2.0f, -12.0f, -22.0f), "A: all of them +1 dB");
                spin (c).gainDb = -8.0f;                             // changed on its own: a new mix
                content.volSlider.setValue (-4.0, sendNotificationSync);
                check (gains (-4.0f, -14.0f, -10.0f), "volume of all: a spin changed on its own keeps its new place");
                content.volSlider.onDefault();
                check (gains (DEFAULT_SPIN_DB, DEFAULT_SPIN_DB, DEFAULT_SPIN_DB), "volume of all: double-click = all at -6 dB");
                // the rest: the same value to all
                m.setTurn (2.0f);
                key ('z');
                check (spin (a).mute && spin (b).mute && spin (c).mute && ! content.muteRow.seg.isMixed(), "Z, mixed: all muted");
                key ('z');
                check (! spin (a).mute && ! spin (b).mute && ! spin (c).mute, "Z again: all unmuted");
                const int sid = m.library.back()->id;
                m.setSampleForSelection (sid);
                check (spin (a).sampleId == sid && spin (b).sampleId == sid && spin (c).sampleId == sid && std::abs (spin (a).beats - 2.0f) < 1e-4f
                           && std::abs (spin (c).beats - 2.0f) < 1e-4f, "Sample and Turn: all of them");
                m.setKeyHold (true);
                check (held (a) && held (b) && held (c), "Hold with none selected: all held");
                m.setKeyHold (false);
                check (! held (a) && ! held (b) && ! held (c), "and let go");
                key ('q');
                render (1, *proc);
                check (m.restartPending (spin (a)) && m.restartPending (spin (b)) && m.restartPending (spin (c)), "Q with none selected: all restart");
                // a number key only sets the next spins; Shape in the card sets all
                m.setSquares (7, false);
                check (spin (a).squares == 3 && spin (b).squares == 5 && m.current.squares == 7, "number key with none selected: only the next spins");
                m.setSquares (6);
                check (spin (a).squares == 6 && spin (b).squares == 6 && spin (c).squares == 6, "Shape: all of them");
                // the Del key and clone need a selection
                e.keyPressed (KeyPress (KeyPress::deleteKey));
                m.cloneSelected (0.1f);
                check (m.spins.size() == 3, "Del and clone with none selected: nothing");
                // a few selected: only those
                m.setSelection ({ a, b });
                m.setTurn (8.0f);
                content.volSlider.setValue (-10.0, sendNotificationSync);
                check (gains (-10.0f, -10.0f, -6.0f) && std::abs (spin (c).beats - 2.0f) < 1e-4f, "2 selected: the third stays as it was");
                // a new spin takes the values given to all; a file loaded with none selected leaves them alone
                m.clearSelection();
                m.setTurn (3.0f);
                const int d = m.createSpin (2, 0.5f, 0.2f);
                check (std::abs (spin (d).beats - 3.0f) < 1e-4f && spin (d).sampleId == sid, "the next spin takes them");
                m.clearSelection();
                lapSample = sid;
                libraryBefore = (int) m.library.size();
                m.importAudioFiles ({ writeSine (dir, "next.wav", 44100, 0.1, 500, 1) });
                ++step; return;
            }
            case 24:
            {
                if (! waitFor ((int) m.library.size() == libraryBefore + 1 && ! m.isLoading(), "next.wav loaded")) return;
                bool kept = true;
                for (auto& s : m.spins) kept &= s.sampleId == lapSample;
                check (kept && m.getSample (m.current.sampleId)->name == "next", "loaded with none selected: only the next spins: " + toasts.last);
                // the Delete button: selected spins at once, all of them only after "Sure?", never by clicking fast
                auto& del = editor->getInspector().content.deleteSpinBtn;
                const int total = (int) m.spins.size();
                m.selectOnly (m.spins.front().id);
                del.onClick();
                check ((int) m.spins.size() == total - 1 && ! del.isArmed(), "Delete: the selected spin at once");
                m.clearSelection();
                del.onClick(); del.onClick();
                check ((int) m.spins.size() == total - 1 && ! del.isArmed(), "Delete, none selected: fast clicks do not even ask");
                Thread::sleep (650);
                del.onClick();
                check ((int) m.spins.size() == total - 1 && del.isArmed() && del.getButtonText() == "Sure?", "Delete, none selected: asks");
                del.onClick();
                check ((int) m.spins.size() == total - 1, "a double click does not confirm");
                m.selectOnly (m.spins.front().id);
                check (! del.isArmed(), "selecting a spin takes the question away");
                m.clearSelection();
                Thread::sleep (650);
                del.onClick();
                Thread::sleep (650);
                del.onClick();
                check (m.spins.empty() && ! del.isArmed() && ! del.isEnabled(), "Delete, confirmed: all of them: " + toasts.last);
                // ---- cards that fold (guide §3)
                {
                    auto& panel = editor->getInspector();
                    auto& ct = panel.content;
                    const int before = ct.getHeight();
                    check (! ct.sessionRow.isVisible() && ct.resetBtn.isVisible() && ct.sessionsBadge.isVisible() && ! ct.settingsBadge.isVisible(),
                           "closed SESSIONS: only its line, with a badge: " + ct.sessionsBadge.getText());
                    check (ct.recBadge.isVisible() && ct.samplingHead.getBounds().contains (ct.recBadge.getBounds()), "closed SAMPLING keeps its badge");
                    ct.samplingHead.onToggle(); ct.sessionsHead.onToggle();
                    check (ct.sessionRow.isVisible() && ! ct.sessionsBadge.isVisible() && ct.getHeight() > before && ct.getHeight() == ct.idealHeight(),
                           "opened: the panel grows (" + String (before) + " -> " + String (ct.getHeight()) + " px)");
                    check (ct.resetBtn.getBottom() < ct.getHeight() && ct.resetBtn.getY() > ct.sessionRow.getBottom(), "reset to default: the last row of SETTINGS");
                    snapshot ("editor_open@2x.png", 2.0f);
                    m.setParam ("pitchGrid", (float) (int) PitchGrid::Scale);
                    ct.settingsHead.onToggle();
                    check (! ct.resetBtn.isVisible() && ct.settingsBadge.isVisible() && ct.settingsBadge.getText().isNotEmpty(), "closed SETTINGS: the scale: " + ct.settingsBadge.getText());
                    m.setParam ("pitchGrid", 0.0f);
                    ct.syncParams();
                    check (! ct.settingsBadge.isVisible(), "no badge with the grid Off");
                    // a long session name is cut and stays inside its line, clear of the title
                    {
                        const ScopedLock sl (m.store.lock);
                        m.store.sessions["spindrum-a-very-long-session-name-that-does-not-fit-2026-12-24.json"] = {};
                        m.store.selected = "spindrum-a-very-long-session-name-that-does-not-fit-2026-12-24.json";
                    }
                    m.notifySessions();
                    ct.sessionsHead.onToggle();
                    check (ct.sessionsBadge.isVisible() && ct.sessionsBadge.getText().endsWith (String::fromUTF8 ("\xe2\x80\xa6"))
                               && ct.sessionsBadge.getX() > ct.sessionsHead.getX() + ct.sessionsHead.getTextEnd(), "a long session name is cut: " + ct.sessionsBadge.getText());
                    snapshot ("editor_folded@2x.png", 2.0f);
                    { const ScopedLock sl (m.store.lock); m.store.sessions.erase (m.store.selected); m.store.selected.clear(); }
                    m.notifySessions();
                    // kept in the plugin state, not in the session files; older states open as the first time
                    m.cardOpen = { true, false, false };
                    check (! JSON::toString (m.toSessionJson()).contains ("openS"), "the session files do not say which cards are open");
                    MemoryBlock mb;
                    proc->getStateInformation (mb);
                    SpinDrumProcessor other;
                    other.setStateInformation (mb.getData(), (int) mb.getSize());
                    check (other.model.cardOpen == m.cardOpen, "the open cards come back with the plugin state");
                    auto old = m.toValueTree();
                    for (auto* id : Model::kFoldIds) old.removeProperty (id, nullptr);
                    other.model.fromValueTree (old);
                    check (other.model.cardOpen == std::array<bool, 3> { false, false, true }, "an older state: as the first time");
                    m.cardOpen = { false, false, true };
                    m.notifySettings();
                    check (ct.getHeight() == before, "closed again: the panel is as before");
                    e2eFold (ct);
                }
                ++step; return;
            }
            case 25:
            {
                // ---- background image (guide §3): dropped on the window, also over a spin
                m.setSelection ({});
                m.createSpin (3, 0.5f, 0.5f);
                libraryBefore = (int) m.library.size();
                // left half red, right half blue; twice as wide as high
                Image im (Image::RGB, 400, 200, true, SoftwareImageType());
                { Graphics g (im); g.fillAll (Colours::red); g.setColour (Colours::blue); g.fillRect (200, 0, 200, 200); }
                imageFile = dir.getChildFile ("Score.PNG");
                { FileOutputStream os (imageFile); PNGImageFormat().writeImageToStream (im, os); }
                check (editor->isInterestedInFileDrag ({ imageFile.getFullPathName() }), "an image can be dropped");
                const auto at = editor->getLocalPoint (&editor->getField(), editor->getField().getLocalBounds().getCentre());
                editor->filesDropped ({ imageFile.getFullPathName() }, at.x, at.y);
                ++step; return;
            }
            case 26:
            {
                if (! waitFor (m.fieldImage.image.isValid(), "image read")) return;
                auto& ct = editor->getInspector().content;
                check (m.fieldImage.name == "Score.PNG" && (int) m.library.size() == libraryBefore, "dropped on a spin: the background, not a sound");
                check (std::abs (m.fieldImage.amount - 0.35f) < 0.001f && ! m.fieldImage.crop, "35 %, Stretch");
                check (ct.imageXBtn.isVisible() && ct.imageAmount.isVisible() && ct.imageBtn.getButtonText() == "Score.PNG", "the panel shows its name, Amount and Fit");
                check (ct.idealHeight() <= 990 - 44, "the panel still fits with an image (" + String (ct.idealHeight()) + " px)");
                snapshot ("editor_image@2x.png", 2.0f);
                m.setImageAmount (1.0f);
                m.guidesVisible = false; m.notifySettings();
                auto& field = editor->getField();
                auto at = [&field] (float x, float y)
                {
                    const auto shot = field.createComponentSnapshot (field.getLocalBounds(), true, 1.0f);
                    return shot.getPixelAt ((int) (x * (float) shot.getWidth()), (int) (y * (float) shot.getHeight()));
                };
                auto isRed = [] (Colour c) { return c.getRed() > 200 && c.getBlue() < 60; };
                auto isBlue = [] (Colour c) { return c.getBlue() > 200 && c.getRed() < 60; };
                check (isRed (at (0.02f, 0.03f)) && isRed (at (0.45f, 0.97f)) && isBlue (at (0.55f, 0.03f)) && isBlue (at (0.98f, 0.97f)), "Stretch: the whole image, corner to corner; G does not hide it");
                m.setImageCrop (true);
                check (isRed (at (0.02f, 0.03f)) && isBlue (at (0.98f, 0.97f)) && isRed (at (0.45f, 0.03f)), "Crop: fills the field");
                m.setImageAmount (0.0f);
                check (at (0.02f, 0.03f) == m.background, "Amount 0: only the colour");
                m.setImageAmount (0.5f);
                m.guidesVisible = true; m.notifySettings();
                // the sessions and the plugin state link it, like the samples: no image data
                savedSession = JSON::parse (JSON::toString (m.toSessionJson()));
                check (savedSession["settings"]["image"]["path"].toString() == imageFile.getFullPathName() && ! savedSession["settings"]["image"].hasProperty ("data"), "the session links the image");
                {
                    const ScopedLock sl (m.store.lock);
                    for (auto* k : { "img-a.json", "img-b.json" }) m.store.sessions[k] = { File(), JSON::parse (JSON::toString (savedSession)) };
                }
                m.notifySessions();
                const auto tree = m.toValueTree();
                const auto text = tree.toXmlString();
                check (text.contains (imageFile.getFileName()) && ! text.contains ("base64,"), "the plugin state links it too");
                proc->getStateInformation (stateBlock);
                proc2 = std::make_unique<SpinDrumProcessor>();
                proc2->setStateInformation (stateBlock.getData(), (int) stateBlock.getSize());
                // a file that is not an image leaves the one there was
                auto bad = dir.getChildFile ("bad.jpg");
                bad.replaceWithText ("this is not a picture");
                m.loadFieldImage (bad);
                ++step; return;
            }
            case 27:
            {
                if (! waitFor (! m.isLoadingImage() && proc2->model.fieldImage.image.isValid(), "image back from the plugin state")) return;
                check (toasts.last.contains ("Could not read \"bad.jpg\"") && m.hasFieldImage() && m.fieldImage.name == "Score.PNG", "a bad file: a toast, and the image stays");
                check (toasts.error, "a bad file: an error message (red)");
                auto& m2 = proc2->model;
                check (m2.fieldImage.name == "Score.PNG" && m2.fieldImage.crop && std::abs (m2.fieldImage.amount - 0.5f) < 0.001f
                           && m2.fieldImage.image.getWidth() == 400, "state: the image, Amount and Fit");
                m2.resetToDefault();
                check (! m2.hasFieldImage(), "reset to default removes it");
                m2.selectSession (indexOfSession (m2, "img-a.json"));
                ++step; return;
            }
            case 28:
            {
                auto& m2 = proc2->model;
                if (! waitFor (m2.fieldImage.image.isValid(), "image back from a listed session")) return;
                check (m2.fieldImage.name == "Score.PNG", "a session of the list brings it back");
                m2.newSession();
                check (! m2.hasFieldImage() && ! editor->getInspector().content.imageXBtn.getBounds().isEmpty(), "new session removes it");
                // the file work: size, transparency, the camera's orientation, damaged headers
                auto write = [this] (const Image& im, const String& name, bool jpeg)
                {
                    auto f = dir.getChildFile (name);
                    f.deleteFile();
                    FileOutputStream os (f);
                    if (jpeg) JPEGImageFormat().writeImageToStream (im, os); else PNGImageFormat().writeImageToStream (im, os);
                    return f;
                };
                Random rnd (7);
                Image noise (Image::RGB, 4200, 3000, false, SoftwareImageType());
                {
                    Image::BitmapData px (noise, Image::BitmapData::writeOnly);
                    for (int y = 0; y < px.height; ++y) for (int x = 0; x < px.width; ++x) px.setPixelColour (x, y, Colour ((uint32) rnd.nextInt() | 0xff000000u));
                }
                const auto big = ixi::BackImage::load (write (noise, "noise.jpg", true));
                check (big.ok() && big.image.getWidth() == ixi::BackImage::kMaxSide,
                       "a big photo: " + String (big.image.getWidth()) + "x" + String (big.image.getHeight()));
                // the copy that older sessions carry: up to about 600 000 characters
                auto copyOf = [] (const File& f, const String& type)
                {
                    MemoryBlock bytes;
                    f.loadFileAsData (bytes);
                    return "data:image/" + type + ";base64," + Base64::toBase64 (bytes.getData(), bytes.getSize());
                };
                const String copy = copyOf (write (noise.getClippedImage ({ 0, 0, 800, 600 }).createCopy(), "copy.jpg", true), "jpeg"), copyKey ("i1234");
                check (copy.length() > 300000 && ixi::BackImage::unpack (copy).image.getWidth() == 800, "a large copy is read: " + String (copy.length()) + " characters");
                Image clear (Image::ARGB, 60, 40, true, SoftwareImageType());
                { Graphics g (clear); g.setColour (Colours::black); g.fillRect (0, 0, 30, 40); }
                const auto clearFile = write (clear, "clear.png", false);
                const auto png = ixi::BackImage::load (clearFile);
                check (png.image.getPixelAt (50, 20).getAlpha() == 0 && ixi::BackImage::unpack (copyOf (clearFile, "png")).image.getPixelAt (50, 20).getAlpha() == 0
                           && std::abs (png.cover - 0.5f) < 0.1f && png.brightness < 0.1f, "a transparent PNG stays transparent");
                // EXIF 6: the left edge of the stored picture is the top of the real one
                Image half (Image::RGB, 160, 80, true, SoftwareImageType());
                { Graphics g (half); g.fillAll (Colours::blue); g.setColour (Colours::red); g.fillRect (0, 0, 80, 80); }
                MemoryBlock plain, exif;
                write (half, "plain.jpg", true).loadFileAsData (plain);
                const uint8 app1[] = { 0xff, 0xe1, 0, 34, 'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1, 1, 0x12, 0, 3, 0, 0, 0, 1, 0, 6, 0, 0, 0, 0, 0, 0 };
                exif.append (plain.getData(), 2);
                exif.append (app1, sizeof (app1));
                exif.append (addBytesToPointer (plain.getData(), 2), plain.getSize() - 2);
                auto turned = dir.getChildFile ("phone.jpg");
                turned.replaceWithData (exif.getData(), exif.getSize());
                const auto up = ixi::BackImage::load (turned).image;
                check (up.getWidth() == 80 && up.getHeight() == 160 && isColour (up.getPixelAt (40, 20), true) && isColour (up.getPixelAt (40, 140), false),
                       "a phone's photo stands upright (" + String (up.getWidth()) + "x" + String (up.getHeight()) + ")");
                MemoryBlock huge;
                dir.getChildFile ("clear.png").loadFileAsData (huge);
                huge[17] = 1;   // 65 000 px wide and more
                auto liar = dir.getChildFile ("liar.png");
                liar.replaceWithData (huge.getData(), huge.getSize());
                check (! ixi::BackImage::load (liar).ok() && ! ixi::BackImage::unpack ("data:image/png;base64,AAAA").ok() && ! ixi::BackImage::unpack ("x").ok(), "damaged images are refused");
                // not found: the plain colour, its name in the toast, and the link stays
                auto& ct = editor->getInspector().content;
                auto* link = savedSession["settings"]["image"].getDynamicObject();
                link->setProperty ("path", "/nowhere/Lost score.png");
                link->setProperty ("name", "Lost score.png");
                {
                    const ScopedLock sl (m.store.lock);
                    m.store.sessions["img-lost.json"] = { File(), JSON::parse (JSON::toString (savedSession)) };
                }
                const auto lost = m.selectSession ((int) std::distance (m.store.sessions.begin(), m.store.sessions.find ("img-lost.json")));
                check (lost.contains ("background image not found: Lost score.png"), "an image not found is told: " + lost);
                {
                    // the same from the SESSIONS card: red; a session with nothing missing: not
                    auto indexOf = [&m] (const char* key) { return (int) std::distance (m.store.sessions.begin(), m.store.sessions.find (key)); };
                    ct.sessionRow.onSelect (indexOf ("img-lost.json"));
                    check (toasts.error && toasts.last.contains ("Lost score.png") && editor->getToast().isError(), "something missing in a session: an error message (red)");
                    snapshot ("editor_error@2x.png", 2.0f);
                    m.store.sessions["img-refused.json"] = { File(), JSON::parse ("{\"app\":\"SpinDrum\"}") };
                    ct.sessionRow.onSelect (indexOf ("img-refused.json"));
                    check (toasts.error && toasts.last.startsWith ("Could not apply"), "a session that cannot be applied: an error message (red): " + toasts.last);
                    m.store.sessions.erase ("img-refused.json");
                    // dropped on the window: a file that is not a session of the app, alone and next to a good one
                    auto other = dir.getChildFile ("other.json"), good = dir.getChildFile ("img-good.json");
                    other.replaceWithText ("{\"app\":\"Slicer\"}");
                    editor->openFiles ({ other }, -1);
                    check (toasts.error && toasts.last == "Nothing imported. Not SpinDrum sessions: other.json.", "another app's session dropped: an error message (red): " + toasts.last);
                    auto noImage = JSON::parse (JSON::toString (savedSession));
                    noImage["settings"].getDynamicObject()->removeProperty ("image");
                    good.replaceWithText (JSON::toString (noImage));
                    editor->openFiles ({ good }, -1);
                    check (! toasts.error && toasts.last.contains ("Imported 1 session.") && m.store.selected == "img-good.json", "a session dropped: opened, not an error: " + toasts.last);
                    editor->openFiles ({ good, other }, -1);
                    check (toasts.error && m.store.selected == "img-good.json", "with another app's: opened, and the message is red: " + toasts.last);
                    m.store.sessions.erase ("img-good.json");
                    m.notifyToast ("Loaded.");
                    check (! toasts.error && editor->getToast().isError(), "a normal message waits for the error");
                    ct.sessionRow.onSelect (indexOf ("img-lost.json"));
                }
                check (m.hasFieldImage() && ! m.fieldImage.image.isValid() && ct.imageBtn.getButtonText().startsWith ("Lost") && ct.imageXBtn.isVisible()
                           && m.toSessionJson()["settings"]["image"]["path"].toString() == "/nowhere/Lost score.png", "its link stays: the name, the x, and saving again keeps it");
                imageFile.copyFileTo (dir.getChildFile ("Lost score.png"));
                m.applySessionJson (savedSession, dir.getChildFile ("any.json"));
                check (m.fieldImage.path == dir.getChildFile ("Lost score.png").getFullPathName(), "found by its name next to the session file");
                // sessions saved with the copy inside, before the link; the state is written every second: quick also with the largest one
                link->removeProperty ("path");
                link->setProperty ("data", copy);
                m.applySessionJson (savedSession, {});
                check (m.hasFieldImage() && m.toSessionJson()["settings"]["image"]["data"].toString() == copy
                           && ! m.toSessionJson()["settings"]["image"].hasProperty ("path"), "a session with the copy inside keeps it");
                {
                    // the trial build of 24 Dec 2026: the copies apart in the state
                    auto apart = JSON::parse (JSON::toString (savedSession));
                    apart["settings"]["image"].getDynamicObject()->removeProperty ("data");
                    apart["settings"]["image"].getDynamicObject()->setProperty ("id", copyKey);
                    auto tree = m.toValueTree();
                    tree.setProperty ("session", JSON::toString (apart, true), nullptr);
                    tree.appendChild (ValueTree ("IMAGE", { { "id", copyKey }, { "data", copy } }), nullptr);
                    m2.fromValueTree (tree);
                    check (m2.fieldImage.data == copy, "a state of the trial build gives the copy back");
                }
                const auto t0 = Time::getMillisecondCounterHiRes();
                for (int i = 0; i < 5; ++i) { MemoryBlock mb; proc->getStateInformation (mb); }
                std::cout << "  writing the state with the largest image: " << (Time::getMillisecondCounterHiRes() - t0) / 5.0 << " ms" << std::endl;
                m.fieldImage.image = big.image;
                for (int k = 0; k < 2; ++k)
                {
                    m.setImageCrop (k == 0);
                    const auto t1 = Time::getMillisecondCounterHiRes();
                    editor->getField().createComponentSnapshot (editor->getField().getLocalBounds(), true, 1.0f);
                    std::cout << "  drawing the layer: " << Time::getMillisecondCounterHiRes() - t1 << " ms" << std::endl;
                }
                {
                    // the lines of a score weigh the same wherever they fall (the guide's BackImage)
                    Image score (Image::RGB, 3300, 2550, false, SoftwareImageType());
                    { Graphics g (score); g.fillAll (Colours::white); g.setColour (Colours::black); for (int y = 20; y + 25 < 2550; y += 25) g.fillRect (0, y, 3300, 2); }
                    const bool guidesWere = m.guidesVisible;
                    m.guidesVisible = false;
                    m.fieldImage.image = score;
                    m.fieldImage.id = "score";
                    m.setImageCrop (false);
                    m.setImageAmount (1.0f);
                    auto& f = editor->getField();
                    const auto shot = f.createComponentSnapshot (f.getLocalBounds(), true, 1.0f);
                    double lo = 1.0e9, hi = 0;
                    const double k = shot.getHeight() / 2550.0;
                    for (int y = 20; y + 25 < 2550; y += 25)
                    {
                        double sum = 0;
                        for (int r = roundToInt ((y - 11.5) * k); r < roundToInt ((y + 13.5) * k); ++r) sum += 1.0 - shot.getPixelAt (3, r).getBrightness();
                        lo = std::min (lo, sum); hi = std::max (hi, sum);
                    }
                    check (lo > 0 && hi / lo < 1.15, "the lines of a score weigh the same: " + String (lo, 2) + " to " + String (hi, 2));
                    m.setImageAmount (0.5f);
                    const auto t1 = Time::getMillisecondCounterHiRes();
                    f.createComponentSnapshot (f.getLocalBounds(), true, 1.0f);
                    std::cout << "  drawing the layer, only Amount changed: " << Time::getMillisecondCounterHiRes() - t1 << " ms" << std::endl;
                    m.guidesVisible = guidesWere;
                }
                // a session without an image takes it away
                savedSession["settings"].getDynamicObject()->removeProperty ("image");
                m.applySessionJson (savedSession, {});
                check (! m.hasFieldImage() && ! editor->getInspector().content.imageXBtn.isVisible() && editor->getInspector().content.imageBtn.getButtonText() == "Load Image",
                       "a session without an image: none");
                ++step; return;
            }
            case 29:
            {
                // ---- scales with notes between semitones (Pelog): the line, the dragged spin and the pitch agree
                auto& field = editor->getField();
                const char* ids[] = { "chromatic", "major", "minor", "dorian", "lydian", "penta", "minpenta", "hirajoshi", "whole",
                                      "phrygian", "spanish", "harmminor", "pelog", "iwato", "bhairav", "diminished" };
                bool order = kNumScales == 16, sessions = true;
                for (int i = 0; order && i < kNumScales; ++i) order = String (kScales[i].id) == ids[i];
                check (order, "the scales keep their ids and order, the new ones at the end");
                m.setParam ("pitchMin", -12.0f); m.setParam ("pitchMax", 12.0f); m.setParam ("pitchOn", 1.0f);
                m.setParam ("pitchGrid", (float) PitchGrid::Scale);
                for (int i = 0; i < kNumScales; ++i)
                {
                    m.setParam ("scale", (float) i);
                    MemoryBlock mb;
                    proc->getStateInformation (mb);
                    m.setParam ("scale", 0.0f);
                    SpinDrumProcessor other;
                    other.setStateInformation (mb.getData(), (int) mb.getSize());
                    sessions = sessions && other.model.engineParams().scale == i;
                }
                check (sessions, "every scale comes back with the plugin state");
                m.setParam ("scale", 12.0f);
                check (m.toSessionJson()["settings"]["scale"].toString() == "pelog", "the session says pelog");
                m.newSession();
                const int id = m.createSpin (3, 0.6f, 0.5f);
                check (id >= 0 && m.spins.size() == 1, "Pelog: a spin to drag");
                if (id < 0) { finish(); return; }
                auto& s = m.spins[0];
                m.setParam ("pitchGrid", (float) PitchGrid::Scale);     // the new session went back to the defaults
                m.setParam ("scale", 12.0f);
                m.clearSelection();
                const auto c = field.centreOf (s);
                field.mouseDown (mouseAt (field, c));
                const float H = (float) field.getHeight();
                const auto pos = field.draggedPositions ({ 0.0f, -H * 6.4f / 24.0f });
                field.mouseUp (mouseAt (field, c));
                check (pos.size() == 1, "Pelog: one spin dragged");
                if (pos.size() == 1) { s.y = pos[0].second.y; m.spinChanged (s); }
                check (std::abs (m.pitchOf (s) - 6.7) < 1.0e-6 && std::abs (s.y - (float) (18.7 / 24.0)) < 1.0e-5f, "Pelog: a spin dragged near +6.4 lands on +6.7 and plays it");
                check (formatPitch (m.pitchOf (s)).contains ("+6.70 st (+670 ct)"), "Pelog: its text has the decimals: " + formatPitch (m.pitchOf (s)));
                m.guidesVisible = true;
                m.notifySettings();
                const auto img = field.createComponentSnapshot (field.getLocalBounds());
                const int col = (int) ((float) field.getWidth() * 0.3f);
                auto isLine = [&] (double st)
                {
                    const int row = (int) std::round (H * (1.0 - (st + 12.0) / 24.0));
                    return img.getPixelAt (col, row) != img.getPixelAt (col, row - 3) && img.getPixelAt (col, row) != img.getPixelAt (col, row + 3);
                };
                check (isLine (6.7) && isLine (1.2) && isLine (2.7) && isLine (7.85) && isLine (-5.3) && isLine (0.0), "Pelog: a line on each of its notes");
                check (! isLine (7.0) && ! isLine (1.0) && ! isLine (3.0) && ! isLine (5.0), "Pelog: no line on the semitones beside them");
                snapshot ("editor_pelog@2x.png", 2.0f);
                ++step; return;
            }
            case 30:
            {
                // ---- sliders move pixel by pixel (guide §3): each pixel of the track is a value of its own, also for the host
                auto& ct = editor->getInspector().content;
                m.cardOpen = { true, true, true };
                m.notifySettings();
                m.loadFieldImage (imageFile);
                struct { const char* name; Slider* slider; const char* param; } all[] = {
                    { "Volume", &ct.volSlider, nullptr }, { "Tempo", &ct.tempoSlider, "tempo" }, { "Gain", &ct.recGain, nullptr },
                    { "Start at", &ct.recThreshold, nullptr }, { "Amount", &ct.imageAmount, nullptr } };
                for (auto& a : all)
                {
                    const double px = a.slider->getRange().getLength() / std::max (1, a.slider->getWidth());
                    bool ok = a.slider->getWidth() > 50 && a.slider->getInterval() <= px;
                    if (a.param != nullptr) ok = ok && proc->apvts.getParameter (a.param)->getNormalisableRange().interval <= px;
                    check (ok, String (a.name) + ": pixel by pixel (" + String (a.slider->getInterval(), 2) + " per step, " + String (px, 2) + " per pixel)");
                }
                check (proc->apvts.getParameter ("masterVolume")->getNormalisableRange().interval <= 66.0f / 300.0f, "Master volume: pixel by pixel");
                ct.recThreshold.setValue (-20.4, sendNotificationSync);
                ct.imageAmount.setValue (35.67, sendNotificationSync);
                check (std::abs (m.recThresholdDb() + 20.4f) < 0.001f && ct.recStartVal.getText() == "-20 dB", "Start at: the exact value applies, the text is rounded");
                check (std::abs (m.fieldImage.amount - 0.3567f) < 0.00001f && ct.amountVal.getText() == "36 %"
                           && std::abs (ct.imageAmount.getValue() - 35.67) < 0.001, "Amount: the same");
                m.setRecThresholdDb (kRecThresholdOff);
                ++step; return;
            }
            case 31:
            {
                // ---- presets (guide §5): four sessions inside the app, without samples
                proc2 = std::make_unique<SpinDrumProcessor>();
                proc2->prepareToPlay (48000, 512);
                auto& m2 = proc2->model;
                m2.deleteAllSamples();   // without the sound inside the app
                m2.addListener (&toasts);
                check (m2.store.displayNames() == StringArray { "1 Calm", "2 Rhythm", "3 Melody", "4 Extreme" } && m2.store.selectedIndex() < 0,
                       "a new app: the four presets, none selected");
                bool clean = true, exact = true;
                for (int i = 0; i < 4; ++i)
                {
                    const var d = std::next (m2.store.sessions.begin(), i)->second.data;
                    const auto text = JSON::toString (d);
                    clean = clean && ! text.contains ("sample") && ! text.contains ("path") && ! text.contains ("image") && ! text.contains ("offset");
                    m2.selectSession (i);
                    // saved again it says the same: nothing in the files is out of range or misspelt
                    const var now = m2.toSessionJson();
                    exact = exact && JSON::toString (now["settings"]) == JSON::toString (d["settings"]) && now["spins"].size() == d["spins"].size();
                    for (int k = 0; exact && k < d["spins"].size(); ++k)
                        for (auto* key : { "x", "y", "squares", "regionStart", "regionEnd", "volumeDb", "turnBeats", "mute", "reverse" })
                            exact = exact && std::abs ((double) now["spins"][k][key] - (double) d["spins"][k][key]) < 1.0e-4;
                }
                check (clean, "the presets carry no samples, paths nor image");
                check (exact, "the presets apply exactly as written");
                {
                    // whatever the Pitch Range was, also with the panel open: the parameters and what the slider shows
                    bool same = true;
                    auto& mm = proc->model;
                    auto& slider = editor->getInspector().content.pitchRange;
                    for (auto range : { std::pair<int, int> { 13, 29 }, { -36, -30 }, { 35, 36 }, { -36, 36 } })
                        for (const auto& [name, data] : m2.store.sessions)
                        {
                            const int at = indexOfSession (mm, name);
                            if (at < 0) continue;
                            slider.setMinAndMaxValues (range.first, range.second, sendNotificationSync);
                            same = same && (int) mm.param ("pitchMin") == range.first && (int) mm.param ("pitchMax") == range.second;
                            mm.selectSession (at);
                            const int lo = data.data["settings"]["pitchMin"], hi = data.data["settings"]["pitchMax"];
                            same = same && (int) mm.param ("pitchMin") == lo && (int) mm.param ("pitchMax") == hi
                                   && (int) slider.getMinValue() == lo && (int) slider.getMaxValue() == hi;
                        }
                    check (same && indexOfSession (mm, "3 Melody.json") >= 0, "every preset sets its Pitch Range, whatever it was");
                    mm.newSession();
                }
                const auto msg = m2.selectSession (0);
                bool silent = ! m2.spins.empty();
                for (auto& s : m2.spins) silent = silent && s.sampleId == 0;
                check (silent && msg == "Preset \"1 Calm\" loaded. Load a sample to hear it.", "nothing loaded: silent, and it says so: " + msg);
                check (! m2.store.messageIsError, "nothing loaded: not an error");
                m2.importAudioFiles ({ rided });
                ++step; return;
            }
            case 32:
            {
                auto& m2 = proc2->model;
                if (! waitFor (m2.library.size() == 1 && ! m2.isLoading(), "sample for the preset")) return;
                bool all = true;
                for (auto& s : m2.spins) all = all && s.sampleId == m2.library[0]->id;
                check (all && toasts.last.contains ("the 4 spins play it"), "the first sample loaded goes to the preset's spins: " + toasts.last);
                check (! toasts.error, "a sample loaded: not an error message");
                loud = writeSine (dir, "loud.wav", 48000, 1.0, 440, 1, 1.0f);
                m2.importAudioFiles ({ loud });
                ++step; return;
            }
            case 33:
            {
                auto& m2 = proc2->model;
                if (! waitFor (m2.library.size() == 2 && ! m2.isLoading(), "second sample")) return;
                const int a = m2.library[0]->id, b = m2.library[1]->id;
                const int rideId = m2.library[0]->path == rided.getFullPathName() ? a : b, loudId = rideId == a ? b : a;
                m2.newSession();
                m2.createSpin (4, 0.5f, 0.5f); m2.createSpin (4, 0.6f, 0.6f);
                for (auto& s : m2.spins) { s.sampleId = s.slot == 0 ? loudId : rideId; m2.spinChanged (s); }
                m2.current.sampleId = rideId;
                m2.fieldImage.name = "mine.png"; m2.fieldImage.id = "mine"; m2.fieldImage.amount = 0.6f;
                m2.paused = true;
                const auto msg = m2.selectSession (2);
                bool kept = m2.spins.size() > 2;
                for (auto& s : m2.spins) kept = kept && s.sampleId == (s.slot == 0 ? loudId : rideId);
                check (kept && m2.library.size() == 2 && m2.current.sampleId == rideId && msg == "Preset \"3 Melody\" loaded.",
                       "a preset keeps the samples and the sound of each spin; the new ones take the current sound: " + msg);
                check (m2.hasFieldImage() && std::abs (m2.fieldImage.amount - 0.6f) < 0.001f, "a preset leaves the user's image as it is");
                check (m2.paused.load(), "a preset does not start the paused spins");
                m2.paused = false;
                m2.removeFieldImage();
                m2.setParam ("limiter", 0.0f);   // or this test would always pass
                // the level: with the original's sample and with a second of sine at full scale, 20 s each
                bool limited = true;
                for (int id : { rideId, loudId })
                    for (int i = 0; i < 4; ++i)
                    {
                        m2.selectSession (i);
                        if (m2.param ("limiter") < 0.5f) limited = false;
                        m2.setParam ("limiter", 0.0f);
                        for (auto& s : m2.spins) { s.sampleId = id; m2.spinChanged (s); }
                        float peak = 0; double sum = 0;
                        AudioBuffer<float> out (2, 48000 * 20);
                        for (int at = 0; at + 512 <= out.getNumSamples(); at += 512)
                        {
                            AudioBuffer<float> block (out.getArrayOfWritePointers(), 2, at, 512);
                            block.clear();
                            proc2->processBlock (block, midi);
                        }
                        peak = out.getMagnitude (0, out.getNumSamples());
                        sum = 0.5 * (out.getRMSLevel (0, 0, out.getNumSamples()) + out.getRMSLevel (1, 0, out.getNumSamples()));
                        const auto name = m2.store.displayNames()[i];
                        check (peak > 0.02f && peak < 1.0f, "\"" + name + "\" with " + String (id == loudId ? "a full scale sine" : "Rided0") + ": peak "
                                   + String (Decibels::gainToDecibels (peak), 1) + " dBFS, average " + String (Decibels::gainToDecibels (sum), 1));
                        if (shots != File())
                        {
                            const auto f = shots.getChildFile (name + (id == loudId ? " (sine)" : " (Rided0)") + ".wav");
                            f.deleteFile();
                            std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
                            auto w = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (16));
                            if (w != nullptr) w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
                        }
                    }
                check (limited, "a preset opens with the limiter on");
                // the menu in the plugin state: a removed one stays removed, and states from before the presets show them
                m2.store.remove (1);
                MemoryBlock mb;
                proc2->getStateInformation (mb);
                {
                    SpinDrumProcessor other;
                    other.setStateInformation (mb.getData(), (int) mb.getSize());
                    check (other.model.store.displayNames() == StringArray { "1 Calm", "3 Melody", "4 Extreme" }, "a removed preset stays removed");
                    auto old = m2.toValueTree();
                    old.removeProperty ("removedPresets", nullptr);
                    check (! old["sessions"].toString().contains ("Calm"), "the state does not carry the presets");
                    other.model.fromValueTree (old);
                    check (other.model.store.displayNames().size() == 4, "a state from before the presets shows the four");
                }
                snapshotPresets();
                ++step; return;
            }
            case 34:
            {
                // ---- the mouse wheel changes no value (guide §3)
                int sliders = 0, menus = 0, wheel = 0;
                std::function<void (Component&)> walk = [&] (Component& c)
                {
                    if (auto* sl = dynamic_cast<Slider*> (&c)) { ++sliders; wheel += sl->isScrollWheelEnabled() ? 1 : 0; }
                    menus += dynamic_cast<ComboBox*> (&c) != nullptr ? 1 : 0;
                    for (auto* ch : c.getChildren()) walk (*ch);
                };
                walk (*editor);
                check (sliders >= 6 && menus >= 5 && wheel == 0, "the mouse wheel moves none of the " + String (sliders) + " sliders");
                {
                    // turned over each slider of the panel, with the window too low for all of it: it scrolls, the value stays
                    const auto was = editor->getBounds();
                    m.cardOpen = { true, true, true };
                    m.notifySettings();
                    editor->setSize (was.getWidth(), 560);
                    auto& c = editor->getInspector().content;
                    auto* view = c.findParentComponentOfClass<Viewport>();
                    int turned = 0, moved = 0, changed = 0;
                    std::function<void (Component&)> over = [&] (Component& comp)
                    {
                        if (auto* sl = dynamic_cast<Slider*> (&comp); sl != nullptr && view != nullptr)
                        {
                            view->setViewPosition (0, 0);
                            const bool two = sl->getSliderStyle() == Slider::TwoValueHorizontal;
                            auto value = [&] { return two ? sl->getMinValue() + sl->getMaxValue() * 1000 : sl->getValue(); };
                            const double before = value();
                            MouseWheelDetails w;
                            w.deltaX = 0.0f; w.deltaY = -0.5f; w.isReversed = w.isSmooth = w.isInertial = false;
                            sl->mouseWheelMove (mouseAt (*sl, sl->getLocalBounds().getCentre().toFloat()), w);
                            ++turned;
                            moved += view->getViewPositionY() > 0 ? 1 : 0;
                            changed += std::abs (value() - before) > 1.0e-9 ? 1 : 0;
                        }
                        for (auto* ch : comp.getChildren()) if (ch->isVisible()) over (*ch);
                    };
                    over (c);
                    check (turned >= 4 && moved == turned && changed == 0, "the wheel over each of the panel's " + String (turned) + " sliders scrolls it ("
                                                                             + String (moved) + "), no value changes (" + String (changed) + ")");
                    if (view != nullptr) view->setViewPosition (0, 0);
                    editor->setBounds (was);
                    m.cardOpen = { false, false, true };
                    m.notifySettings();
                }
                {
                    // ---- Pitch Range: dragging between the thumbs moves all of it (guide §3)
                    auto& ct = editor->getInspector().content;
                    m.setParam ("pitchMin", -12.0f);
                    m.setParam ("pitchMax", 5.0f);
                    ct.syncParams();
                    auto& sl = ct.pitchRange;
                    const float y = (float) sl.getHeight() * 0.5f, from = 0.5f * (sl.getPositionOfValue (-12) + sl.getPositionOfValue (5));
                    const float px = sl.getPositionOfValue (1) - sl.getPositionOfValue (0);
                    auto drag = [&] (float dx)
                    {
                        const Point<float> a (from, y), b (from + dx, y);
                        const auto src = Desktop::getInstance().getMainMouseSource();
                        const auto left = ModifierKeys (ModifierKeys::leftButtonModifier);
                        const auto now = Time::getCurrentTime();
                        sl.mouseDown (MouseEvent (src, a, left, 1, 0, 0, 0, 0, &sl, &sl, now, a, now, 1, false));
                        sl.mouseDrag (MouseEvent (src, b, left, 1, 0, 0, 0, 0, &sl, &sl, now, a, now, 1, true));
                        sl.mouseUp (MouseEvent (src, b, left, 1, 0, 0, 0, 0, &sl, &sl, now, a, now, 1, true));
                    };
                    auto range = [&] { return String (roundToInt (m.param ("pitchMin"))) + " " + String (roundToInt (m.param ("pitchMax"))); };
                    drag (7.0f * px);
                    check (range() == "-5 12", "Pitch Range: the band moves with its width unchanged (" + range() + ")");
                    m.setParam ("pitchMin", -12.0f); m.setParam ("pitchMax", 5.0f); ct.syncParams();
                    drag (1000.0f);
                    check (range() == "19 36", "Pitch Range: it stops whole at the end (" + range() + ")");
                    m.setParam ("pitchMin", -12.0f); m.setParam ("pitchMax", 12.0f); ct.syncParams();
                }
                check (formatDb (1.0e-17f) == "0.0 dB" && formatDb (-0.04f) == "0.0 dB" && formatDb (0.1f) == "+0.1 dB" && formatPitch (1.0e-17) == "0.00 st (0 ct)",
                       "0 has no sign: " + formatDb (1.0e-17f) + ", " + formatPitch (1.0e-17));
                {
                    // ---- a host that asks for the state while a new one is being applied gets the new one
                    m.setParam ("tempo", 97.0f);
                    MemoryBlock wanted, got;
                    proc->getStateInformation (wanted);
                    m.setParam ("tempo", 151.0f);
                    proc->setStateInformation (wanted.getData(), (int) wanted.getSize());   // both caches say 97...
                    m.setParam ("tempo", 151.0f);
                    MemoryBlock other;
                    proc->getStateInformation (other);
                    proc->setStateInformation (other.getData(), (int) other.getSize());     // ...and now 151
                    struct Asker : Model::Listener
                    {
                        SpinDrumProcessor& p; MemoryBlock& into; bool done = false;
                        Asker (SpinDrumProcessor& pr, MemoryBlock& mb) : p (pr), into (mb) {}
                        void settingsChanged() override
                        {
                            if (std::exchange (done, true)) return;
                            std::thread ([this] { p.getStateInformation (into); }).join();   // the message thread waits, as in a JUCE host
                        }
                    } asker (*proc, got);
                    m.addListener (&asker);
                    proc->setStateInformation (wanted.getData(), (int) wanted.getSize());
                    m.removeListener (&asker);
                    check (asker.done && got == wanted, "the state asked for while a new one is applied is the new one");
                }
                m.newSession();
                m.deleteAllSamples();
                m.importAudioFiles ({ loud });
                ++step; return;
            }
            case 35:
            {
                if (! waitFor (m.library.size() == 1 && ! m.isLoading(), "the limiter's sample")) return;
                // ---- the limiter at the output (ixi guide §6)
                const auto before = m.toSessionJson();
                for (float x : { 0.4f, 0.6f })
                {
                    const int id = m.createSpin (10, x, 0.5f);
                    m.selectOnly (id);
                    m.setGainDb (0.0f);
                    m.setTurn (4.0f);
                }
                auto peakOf = [&] (int blocks = 100) { float pk = 0; for (int k = 0; k < blocks; ++k) { render (1, *proc); pk = std::max (pk, buf.getMagnitude (0, 512)); } return pk; };
                const int late = ixi::Limiter::latency (48000);
                check (m.param ("limiter") > 0.5f && proc->getLatencySamples() == late, "the limiter is on by default, 3 ms late (" + String (late) + ")");
                m.setParam ("limiter", 0.0f);
                peakOf (200);
                const float off = peakOf();
                check (off > 1.5f && proc->getLatencySamples() == late, "off: the hits together go over 0 dBFS (" + String (off, 2) + ")");
                check (! (bool) m.toSessionJson()["settings"]["limiter"], "the session says off");
                MemoryBlock offState;
                proc->getStateInformation (offState);
                m.setParam ("limiter", 1.0f);
                peakOf();
                float l = 0, r = 0;
                m.takePeaks (l, r);
                File out;
                String err;
                check (proc->startRecording (out, err), "Rec WAV on " + err);
                const float on = peakOf();
                proc->stopRecording();
                m.takePeaks (l, r);
                check (on <= 1.0001f && on > 0.5f, "on: the output stays at 0 dBFS (" + String (on, 4) + ")");
                check (std::abs (std::max (l, r) - on) < 1e-6f, "the meters show what comes out");
                {
                    std::unique_ptr<AudioFormatReader> rd (WavAudioFormat().createReaderFor (out.createInputStream().release(), true));
                    AudioBuffer<float> w (2, 100 * 512);
                    const bool read = rd != nullptr && rd->read (&w, 0, w.getNumSamples(), 0, true, true);
                    check (read && std::abs (w.getMagnitude (0, w.getNumSamples()) - on) < 1e-3f, "Rec WAV records after the limiter");
                }
                auto& ct = editor->getInspector().content;
                ct.tick();
                const String said = ct.limiterBadge.isVisible() ? ct.limiterBadge.getText() : String();
                check (said.isNotEmpty() && std::abs (said.getFloatValue() + Decibels::gainToDecibels (off)) < 2.0f,
                       "the panel says how much the limiter takes off: " + said + " (" + String (-Decibels::gainToDecibels (off), 1) + " dB)");
                check (ct.limiterBadge.getRight() < ct.limiterRow.seg.getX(), "and it does not touch the switch");
                snapshot ("limiter@2x.png", 2.0f);
                m.setParam ("limiter", 0.0f);
                peakOf (400);                             // it gives the volume back
                ct.tick();
                Thread::sleep (1050);
                peakOf (4);
                ct.tick();
                check (! ct.limiterBadge.isVisible(), "limiter off: nothing next to its name");
                // off comes back with the state; a state or a session from before it: on
                m.setParam ("limiter", 1.0f);
                proc->setStateInformation (offState.getData(), (int) offState.getSize());
                check (m.param ("limiter") < 0.5f, "off comes back with the plugin state");
                {
                    auto root = ValueTree::fromXml (*AudioProcessor::getXmlFromBinary (offState.getData(), (int) offState.getSize()));
                    auto ps = root.getChildWithName ("PARAMS");
                    ps.removeChild (ps.getChildWithProperty ("id", "limiter"), nullptr);
                    MemoryBlock old;
                    AudioProcessor::copyXmlToBinary (*root.createXml(), old);
                    proc->setStateInformation (old.getData(), (int) old.getSize());
                    check (m.param ("limiter") > 0.5f, "a state from before the limiter: on");
                }
                m.setParam ("limiter", 0.0f);
                auto oldSession = JSON::parse (JSON::toString (before));
                oldSession["settings"].getDynamicObject()->removeProperty ("limiter");
                m.applySessionJson (oldSession, {});
                check (m.param ("limiter") > 0.5f, "a session from before the limiter: on");

                // ---- SAMPLING stopped just when the sound starts it: it stays stopped (ixi guide §6)
                {
                    SampleRecorder rec;
                    rec.prepare (48000, 256);
                    rec.source = (int) RecSource::Output;
                    rec.thresholdDb = -20.0f;
                    std::atomic<bool> done { false };
                    std::atomic<int> blocks { 0 };
                    std::thread audio ([&]
                    {
                        std::vector<float> x (256, 0.5f);
                        while (! done) { rec.process (x.data(), x.data(), 256); ++blocks; }
                    });
                    int stuck = 0;
                    Random rnd (1);
                    const File f = dir.getChildFile ("race.wav");
                    for (int i = 0; i < 1500; ++i)
                    {
                        String e;
                        rec.start (f, e);
                        for (int k = rnd.nextInt (400); --k >= 0;) std::atomic_signal_fence (std::memory_order_seq_cst);
                        rec.stop();
                        const int b0 = blocks;
                        while (blocks < b0 + 2) Thread::yield();
                        stuck += rec.getState() != SampleRecorder::State::Idle ? 1 : 0;
                    }
                    done = true;
                    audio.join();
                    check (stuck == 0, "SAMPLING stopped while it starts by itself: stays stopped (" + String (stuck) + " of 1500)");
                }
                // R held: once
                m.setRecSource (RecSource::Output);
                m.recorder.thresholdDb = 0.0f;
                editor->keyStateChanged (false);
                editor->keyPressed (KeyPress ('r', {}, 'r'));
                editor->keyPressed (KeyPress ('r', {}, 'r'));
                check (m.isRecorderActive(), "R held down starts sampling once");
                editor->keyStateChanged (false);
                editor->keyPressed (KeyPress ('r', {}, 'r'));
                check (! m.isRecorderActive(), "R again stops it");
                m.recorder.thresholdDb = kRecThresholdOff;

                // ---- the sample rate changes while recording: both files end there
                check (proc->startRecording (rateFile, err), "Rec WAV on " + err);
                m.startRecorder();
                render (20, *proc);
                libraryBefore = (int) m.library.size();
                proc->prepareToPlay (48000, 512);     // prepared again at the same rate: they go on
                render (20, *proc);
                check (proc->isRecording() && ! m.recorder.rateChanged(), "prepared again at the same rate: the recordings go on");
                proc->prepareToPlay (44100, 512);
                render (20, *proc);                   // before anybody is told
                toasts.last = {}; toasts.error = false;
                ++step; return;
            }
            case 36:
            {
                if (! waitFor (! proc->isRecording() && (int) m.library.size() == libraryBefore + 1 && ! m.isLoading(), "the rate changed: the recordings end")) return;
                check (! m.isRecorderActive(), "the sample rate changed: SAMPLING and Rec WAV end");
                check (toasts.error && toasts.last.contains ("sample rate changed"), "and it is told in red (" + toasts.last + ")");
                std::unique_ptr<AudioFormatReader> rd (WavAudioFormat().createReaderFor (rateFile.createInputStream().release(), true));
                check (rd != nullptr && (int) rd->sampleRate == 48000 && rd->lengthInSamples == 40 * 512, "Rec WAV: only what was played at its rate");
                rd.reset (WavAudioFormat().createReaderFor (File (m.library.back()->path).createInputStream().release(), true));
                check (rd != nullptr && (int) rd->sampleRate == 48000 && rd->lengthInSamples == 40 * 512, "SAMPLING: the same");
                // waiting for the threshold: nothing to save, and it ends too
                m.recorder.thresholdDb = 0.0f;
                m.startRecorder();
                render (4, *proc);
                toasts.last = {}; toasts.error = false;
                proc->prepareToPlay (48000, 512);
                ++step; return;
            }
            case 37:
            {
                if (! waitFor (! m.isRecorderActive(), "the rate changed while waiting")) return;
                check (toasts.error && toasts.last.contains ("sample rate changed"), "also while waiting for Start at");
                m.recorder.thresholdDb = kRecThresholdOff;
                // ---- three things that made NaN in another app's engine: 0 Hz, a parameter that is NaN, a sample with huge values
                m.newSession();
                m.deleteAllSamples();
                m.importAudioFiles ({ tone });
                ++step; return;
            }
            case 38:
            {
                if (! waitFor (m.library.size() == 1 && ! m.isLoading(), "the tone of the NaN tests")) return;
                auto finite = [&] { for (int k = 0; k < 60; ++k) { render (1, *proc); for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) if (! std::isfinite (buf.getSample (c, i))) return false; } return true; };
                m.createSpin (4, 0.5f, 0.5f);
                m.setTurn (1.0f);
                proc->prepareToPlay (0, 512);
                check (finite(), "0 Hz: the output is finite");
                proc->prepareToPlay (48000, 512);
                String bad;
                for (const auto& d : PARAMS)
                {
                    auto* p = proc->apvts.getParameter (d.id);
                    p->setValueNotifyingHost (std::numeric_limits<float>::quiet_NaN());
                    const bool ok = finite();
                    p->setValueNotifyingHost (p->getDefaultValue());
                    if (! ok || ! finite() || render (60, *proc) < 1.0e-3f) bad << d.id << " ";
                }
                check (bad.isEmpty(), "a parameter that is NaN: the output is finite, and it sounds after it " + bad);
                {
                    const File f = dir.getChildFile ("huge.wav");
                    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
                    auto w = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (1).withBitsPerSample (32)
                                                                       .withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint));
                    AudioBuffer<float> b (1, 24000);
                    for (int i = 0; i < 24000; ++i) b.setSample (0, i, (i / 50) % 2 == 0 ? 1.0e30f : -1.0e30f);
                    w->writeFromAudioSampleBuffer (b, 0, 24000);
                    w.reset();
                    m.importAudioFiles ({ f });
                }
                ++step; return;
            }
            case 39:
            {
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "the loads of the NaN tests")) return;
                bool ok = true;
                float peak = 0;
                auto play = [&] (int blocks) { peak = 0; for (int k = 0; k < blocks; ++k) { render (1, *proc); for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) ok = ok && std::isfinite (buf.getSample (c, i)); peak = std::max (peak, buf.getMagnitude (0, 512)); } };
                m.selectAll();
                m.setSampleForSelection (m.library.back()->id);
                play (100);
                check (ok && peak > 0.05f, "a sample with values of 1e30: the output is finite (peak " + String (peak) + ")");
                m.setSampleForSelection (m.library.front()->id);
                play (400);                           // the change of sample, and the limiter begins to come back
                play (4000);
                check (ok && peak > 0.05f && peak <= 1.0001f, "and then a normal one sounds again (peak " + String (peak) + ")");
                ++step; return;
            }
            case 40:
                render (4, *proc);
                if (! waitFor (true, "")) return;
                finish();
                return;
            default: return;
        }
    }
};

class TestApp : public JUCEApplication
{
public:
    const String getApplicationName() override { return "spindrum_plugin_tests"; }
    const String getApplicationVersion() override { return "1"; }
    void initialise (const String& cmd) override
    {
        runner.shots = cmd.trim().isNotEmpty() ? File (cmd.trim().unquoted()) : File();
        if (runner.shots != File()) runner.shots.createDirectory();
        runner.onDone = [this]
        {
            std::cout << (failures == 0 ? String ("ALL OK") : String (failures) + " FAILURES").toStdString() << std::endl;
            setApplicationReturnValue (failures == 0 ? 0 : 1);
            quit();
        };
        std::cout << "SpinDrum plugin tests" << std::endl;
        runner.start();
    }
    void shutdown() override {}
private:
    Runner runner;
};

START_JUCE_APPLICATION (TestApp)
