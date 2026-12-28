// SpinDrum — test host (from the ixi template): loads the built VST3 and LV2 binaries and exercises them like a
// DAW would: configuration changes, parameters, a state with a spin and a sample by path, the host's transport
// (Sync), the editor in a real window.
// Usage: spindrum_host_tests <path/SpinDrum.vst3> <path/SpinDrum.lv2>
// SPDX-License-Identifier: GPL-3.0-or-later
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cctype>
#include <optional>
#include <string>

using namespace juce;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "  [ok]   " : "  [FAIL] ") << what.toStdString() << std::endl;
    if (! ok) ++failures;
}

static File makeTone (const File& dir)
{
    auto f = dir.getChildFile ("host_tone.wav");
    f.deleteFile();
    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
    WavAudioFormat wav;
    auto w = wav.createWriterFor (os, AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (1).withBitsPerSample (16));
    AudioBuffer<float> b (1, 22050);
    for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.5f * std::sin (0.0627f * (float) i));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

// Minimal state with one spin playing the WAV (same format as the plugin's getStateInformation): one square,
// a turn of 16 beats, placed in the song so that its hits fall on beats 0, 16, 32...
static MemoryBlock makeState (const File& wavFile, int squares = 1, double turnBeats = 16.0)
{
    auto session = std::make_unique<DynamicObject>();
    session->setProperty ("app", "SpinDrum");
    session->setProperty ("version", 1);
    auto smp = std::make_unique<DynamicObject>();
    smp->setProperty ("path", wavFile.getFullPathName());
    smp->setProperty ("name", wavFile.getFileName());
    Array<var> samples; samples.add (var (smp.release()));
    session->setProperty ("samples", samples);
    auto spin = std::make_unique<DynamicObject>();
    spin->setProperty ("x", 0.5); spin->setProperty ("y", 0.5);
    spin->setProperty ("squares", squares);
    spin->setProperty ("sample", 0);
    spin->setProperty ("volumeDb", 0.0);
    spin->setProperty ("turnBeats", turnBeats);
    spin->setProperty ("phase", 0.0);
    spin->setProperty ("offset", 0.0);
    Array<var> spins; spins.add (var (spin.release()));
    session->setProperty ("spins", spins);
    ValueTree root ("SPINDRUMSTATE");
    ValueTree model ("MODEL");
    model.setProperty ("session", JSON::toString (var (session.release())), nullptr);
    root.appendChild (model, nullptr);
    MemoryBlock mb;
    AudioProcessor::copyXmlToBinary (*root.createXml(), mb);
    return mb;
}

// A host transport: playing at 120 BPM from a position given in beats
struct TestPlayHead : AudioPlayHead
{
    double ppq = 0, bpm = 120;
    bool playing = true;
    std::optional<int64_t> frame;   // the song position in samples, when a test follows it (tempo changes)
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        // what an LV2 host sends (JUCE's LV2 wrapper passes the frame, not the beat); 48 kHz in these tests
        p.setTimeInSamples (frame ? *frame : (int64_t) std::llround (ppq * 60.0 / bpm * 48000.0));
        p.setIsPlaying (playing);
        return p;
    }
};

// The host wraps the plugin blob (copyXmlToBinary: "VC2!"...) in JUCE base64 ("size.data"),
// inside XML (VST3) or Turtle (LV2). Replaces that blob with another one, keeping whatever follows it.
static String replaceBlobInText (const String& juceText, const MemoryBlock& newBlob)
{
    // std::string: juce::String is UTF-8, so operator[] and length() walk from the start (O(n²) on big states)
    const std::string text = juceText.toStdString();
    const size_t p = text.find ("VMjLg");                 // "VC2!" in JUCE base64
    if (p == std::string::npos || p == 0 || text[p - 1] != '.') return {};
    size_t a = p - 1;
    while (a > 0 && std::isdigit ((unsigned char) text[a - 1])) --a;
    const size_t b = text.find_first_not_of (".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+", p);
    const size_t end = b == std::string::npos ? text.size() : b;
    MemoryBlock old;
    if (! old.fromBase64Encoding (String (text.substr (a, end - a)))) return {};
    const auto* d = static_cast<const uint8*> (old.getData());
    const size_t oldLen = 8 + (size_t) ByteOrder::littleEndianInt (d + 4);
    MemoryBlock repl (newBlob);
    if (old.getSize() > oldLen) repl.append (d + oldLen, old.getSize() - oldLen);   // the wrapper's private data
    return String (text.substr (0, a)) + repl.toBase64Encoding() + String (text.substr (end));
}

static MemoryBlock injectState (const MemoryBlock& hosted, const MemoryBlock& newBlob)
{
    if (auto xml = AudioProcessor::getXmlFromBinary (hosted.getData(), (int) hosted.getSize()))
    {
        for (auto* e : xml->getChildIterator())
        {
            const String r = replaceBlobInText (e->getAllSubText(), newBlob);
            if (r.isEmpty()) continue;
            e->deleteAllTextElements();
            e->addTextElement (r);
            MemoryBlock out;
            AudioProcessor::copyXmlToBinary (*xml, out);
            return out;
        }
        return {};
    }
    const String r = replaceBlobInText (hosted.toString(), newBlob);
    if (r.isEmpty()) return {};
    MemoryBlock out (r.toRawUTF8(), r.getNumBytesAsUTF8());
    return out;
}

struct Runner : private Timer
{
    AudioPluginFormatManager formats;
    StringArray paths;
    int current = -1, step = 0, waited = 0;
    std::unique_ptr<AudioPluginInstance> inst;
    std::unique_ptr<DocumentWindow> window;
    File tone;
    std::function<void()> onDone;

    TestPlayHead head;
    double rate = 48000;
    static constexpr int limiterLate = 143;   // the output comes 3 ms late (ixi::Limiter::latency at 48 kHz); a DAW makes up for it
    float run (int blocks, int bs, MidiBuffer* first = nullptr, bool* finite = nullptr, std::vector<float>* out = nullptr)
    {
        AudioBuffer<float> buf (std::max (2, inst->getTotalNumOutputChannels()), bs);
        double sum = 0; int n = 0;
        for (int b = 0; b < blocks; ++b)
        {
            MidiBuffer midi;
            if (b == 0 && first != nullptr) midi = *first;
            buf.clear();
            inst->processBlock (buf, midi);
            if (out != nullptr) for (int i = 0; i < bs; ++i) out->push_back (buf.getSample (0, i));
            head.ppq += bs * head.bpm / 60.0 / rate;
            if (head.frame) *head.frame += bs;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < bs; ++i)
                {
                    const float v = buf.getSample (ch, i);
                    if (finite != nullptr && ! std::isfinite (v)) *finite = false;
                    sum += v * v; ++n;
                }
        }
        return (float) std::sqrt (sum / std::max (1, n));
    }

    void start()
    {
        addDefaultFormatsToManager (formats);
        tone = makeTone (File::getSpecialLocation (File::tempDirectory));
        next();
    }

    void next()
    {
        inst.reset();
        if (++current >= paths.size()) { stopTimer(); if (onDone) onDone(); return; }
        step = 0;
        std::cout << "== " << paths[current].toStdString() << std::endl;
        OwnedArray<PluginDescription> types;
        for (auto* f : formats.getFormats())
        {
            if (! f->fileMightContainThisPluginType (paths[current])) continue;
            f->findAllTypesForFile (types, paths[current]);
            if (! types.isEmpty()) break;
        }
        check (types.size() == 1, "the binary contains one plugin");
        if (types.isEmpty()) { next(); return; }
        const auto& d = *types[0];
        // JUCE's LV2 host only infers the plugin class when the LV2 core spec is installed (not on
        // Windows/macOS runners), so for LV2 the bundle's own declaration also counts.
        const bool instrument = d.isInstrument
            || (d.pluginFormatName == "LV2"
                && File (paths[current]).getChildFile ("dsp.ttl").loadFileAsString().contains ("InstrumentPlugin"));
        check (d.name == "SpinDrum" && instrument, "name '" + d.name + "', instrument (" + d.pluginFormatName + ")");
        String err;
        inst = formats.createPluginInstance (d, 48000, 512, err);
        if (inst != nullptr) { head = {}; head.playing = false; inst->setPlayHead (&head); }
        check (inst != nullptr, "instance created " + err);
        if (inst == nullptr) { next(); return; }
        startTimer (20);
    }

    void timerCallback() override
    {
        switch (step)
        {
            case 0:
            {
                check (inst->acceptsMidi(), "accepts MIDI");
                check (inst->getTotalNumOutputChannels() == 2, "stereo output");
                // VST3 has no CC: JUCE adds one parameter for each controller and channel (2080). They are not the app's
                std::vector<AudioProcessorParameter*> params;
                for (auto* p : inst->getParameters()) if (! p->getName (64).startsWith ("MIDI CC ")) params.push_back (p);
                check (params.size() >= 10, String ((int) params.size()) + " parameters exposed");
                bool finite = true;
                for (double sr : { 44100.0, 96000.0, 48000.0 })
                    for (int bs : { 64, 1023, 512 })
                    {
                        inst->releaseResources();   // like a DAW changing the configuration
                        inst->setRateAndBufferSizeDetails (sr, bs);
                        inst->prepareToPlay (sr, bs);
                        rate = sr;
                        run (8, bs, nullptr, &finite);
                    }
                check (finite, "silence without NaN at 44.1/96/48 kHz and blocks 64/1023/512");
                // parameters through the host
                for (auto* p : params) { p->setValueNotifyingHost (1.0f); p->setValueNotifyingHost (p->getDefaultValue()); }
                run (1, 512);   // JUCE's LV2 host sends those changes with the next block: before the state, or they overwrite it
                check (inst->getLatencySamples() == limiterLate, "latency told to the host: " + String (inst->getLatencySamples()) + " samples");
                MemoryBlock hosted;
                inst->getStateInformation (hosted);
                MemoryBlock st = injectState (hosted, makeState (tone));
                check (st.getSize() > 0, "host-wrapped state located (" + inst->getPluginDescription().pluginFormatName + ")");
                inst->setStateInformation (st.getData(), (int) st.getSize());
                ++step; return;
            }
            case 1:
            {
                // the sample loads in the background: retry until the spin sounds (host stopped: it turns freely)
                const float r = run (6, 512);
                if (r < 0.01f && ++waited < 300) return;
                waited = 0;
                check (r > 0.01f, "state with a spin and a sample by path -> it plays by itself (rms " + String (r, 3) + ")");
                MemoryBlock saved;
                inst->getStateInformation (saved);
                check (saved.getSize() > 100, "getStateInformation returns " + String ((int) saved.getSize()) + " bytes");
                inst->setStateInformation (saved.getData(), (int) saved.getSize());
                ++step; return;
            }
            case 2:
            {
                if (++waited < 10) { run (1, 512); return; }   // the restored state settles
                waited = 0;
                // Sync: playing the same part of the song twice gives the same samples (hits at beats 0, 16...)
                std::vector<float> a, b;
                head.playing = true;
                head.ppq = 10.0;  run (20, 512);            // far from a hit: earlier voices end
                head.ppq = -0.5;  run (90, 512, nullptr, nullptr, &a);
                head.ppq = 8.0;   run (60, 512);            // a jump, ~0.6 s without hits
                head.ppq = -0.5;  run (90, 512, nullptr, nullptr, &b);
                float energy = 0, diff = 0;
                for (size_t i = 0; i < a.size() && i < b.size(); ++i) { energy += a[i] * a[i]; diff = std::max (diff, std::abs (a[i] - b[i])); }
                check (energy > 1.0f && diff < 1.0e-5f, "Sync: the same song position plays the same hits (energy "
                                                       + String (energy, 1) + ", max diff " + String (diff, 7) + ")");
                // the hit lands on beat 0: 0.5 beat (0.25 s) after the start
                size_t first = 0;
                while (first < a.size() && std::abs (a[first]) < 1.0e-6f) ++first;
                const double expect = 0.5 * 60.0 / head.bpm * rate + limiterLate;
                check (std::abs ((double) first - expect) < 2.0, "the hit falls on the beat (sample " + String ((int) first) + ", expected " + String (expect, 1) + ")");
                head.playing = false;
                ++step; return;
            }
            case 3:
            {
                // A tempo change in the song (120 -> 100 BPM at beat 8): the hits stay on the beat grid. A spin
                // of 2 squares, a turn of 4 beats: hits every 2 beats (beats 0, 2, 4...).
                if (waited == 0)
                {
                    MemoryBlock hosted;
                    inst->getStateInformation (hosted);
                    MemoryBlock st = injectState (hosted, makeState (tone, 2, 4.0));
                    inst->setStateInformation (st.getData(), (int) st.getSize());
                }
                if (++waited < 10) { run (1, 512); return; }   // the new state settles (same sample: loaded)
                waited = 0;
                head.playing = true; head.bpm = 120.0;
                head.ppq = 1.0; head.frame = (int64_t) 24000;    // beat 1 = 0.5 s at 120 BPM, 48 kHz
                std::vector<float> a;
                const int bs = 480;                              // 168000 samples (7 beats) = 350 blocks
                run (350, bs, nullptr, nullptr, &a);             // beats 1..8 at 120
                head.bpm = 100.0;
                head.ppq = 8.0;                                  // exact, as a host's tempo map
                run (400, bs, nullptr, nullptr, &a);             // 6.7 beats at 100
                std::vector<int> onsets;
                for (int i = 200; i < (int) a.size(); ++i)
                {
                    if (std::abs (a[(size_t) i]) < 1.0e-4f) continue;
                    bool quiet = true;
                    for (int j = i - 200; j < i && quiet; ++j) quiet = std::abs (a[(size_t) j]) < 1.0e-6f;
                    if (quiet) onsets.push_back (i);
                    while (i < (int) a.size() && std::abs (a[(size_t) i]) > 1.0e-6f) ++i;   // skip this hit
                }
                // after the change: beats 10, 12, 14 -> 168000 + k * 57600 samples into the capture
                String got;
                int onGrid = 0, after = 0;
                for (int o : onsets)
                {
                    if (o < 168000 + 1000) continue;
                    ++after;
                    got << o << " ";
                    const double k = (o - limiterLate - 168000) / 57600.0;
                    if (std::abs (k - std::round (k)) * 57600.0 < 3.0) ++onGrid;
                }
                check (after == 3 && onGrid == 3, "tempo change 120 -> 100: the hits stay on the beat grid (" + got.trim() + ")");
                head.playing = false; head.frame.reset();
                ++step; return;
            }
            case 4:
            {
                // Editor in a real window
                auto* ed = inst->createEditorAndMakeActive();
                check (ed != nullptr, "editor created");
                if (ed != nullptr)
                {
                    window = std::make_unique<DocumentWindow> ("host", Colours::black, 0);
                    window->setContentNonOwned (ed, true);
                    window->setVisible (true);
                    check (ed->getWidth() >= 820 && ed->getHeight() >= 560, "editor size " + String (ed->getWidth()) + "x" + String (ed->getHeight()));
                }
                ++step; return;
            }
            case 5:
            {
                if (++waited < 25) { run (1, 512); return; }  // ~0.5 s with the editor open and audio
                waited = 0;
                if (window != nullptr)
                {
                    auto* ed = dynamic_cast<AudioProcessorEditor*> (window->getContentComponent());
                    window->clearContentComponent();
                    window.reset();
                    delete ed;
                }
                check (true, "editor closed");
                inst->releaseResources();
                stopTimer();
                next();
                return;
            }
            default: return;
        }
    }
};

class HostApp : public JUCEApplication
{
public:
    const String getApplicationName() override { return "spindrum_host_tests"; }
    const String getApplicationVersion() override { return "1"; }
    void initialise (const String&) override
    {
        for (auto& a : getCommandLineParameterArray())   // absolute: JUCE's LV2 host needs a full bundle path
            runner.paths.add (File::getCurrentWorkingDirectory().getChildFile (a).getFullPathName());
        runner.onDone = [this]
        {
            std::cout << (failures == 0 ? String ("ALL OK") : String (failures) + " FAILURES").toStdString() << std::endl;
            setApplicationReturnValue (failures == 0 ? 0 : 1);
            quit();
        };
        runner.start();
    }
    void shutdown() override {}
private:
    Runner runner;
};

START_JUCE_APPLICATION (HostApp)
