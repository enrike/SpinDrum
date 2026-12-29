// SpinDrum — model (message thread): the spins, the sample library, the selection, sessions and the bridge to
// the engine. Lives in the AudioProcessor, so it survives closing the editor (docs/DESIGN.md §4).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>

#include <map>
#include <optional>
#include <set>

#include "dsp/SpinEngine.h"
#include "SampleRecorder.h"
#include "ixi/session/SessionStore.h"
#include "ixi/look/BackImage.h"

namespace spindrum
{

// ---------------------------------------------------------------- parameters (automatable, APVTS)
struct ParamDef
{
    const char* id;
    const char* name;
    float min, max, def, step;
    const char* unit;
    enum Kind { Float, Int, Bool, Choice } kind;
};

inline constexpr ParamDef PARAMS[] = {
    { "masterVolume", "Master Volume",   -60.0f, 6.0f,   0.0f,   0.1f, "dB",  ParamDef::Float },
    { "tempo",        "Tempo",           20.0f,  300.0f, 120.0f, 0.1f, "BPM", ParamDef::Float },
    { "sync",         "Sync to Host",    0.0f,   1.0f,   1.0f,   1.0f, "",    ParamDef::Bool },
    { "pitchMin",     "Pitch Range Min", -36.0f, 36.0f,  -12.0f, 1.0f, "st",  ParamDef::Int },
    { "pitchMax",     "Pitch Range Max", -36.0f, 36.0f,  12.0f,  1.0f, "st",  ParamDef::Int },
    { "pitchGrid",    "Pitch Grid",      0.0f,   (float) (kNumPitchGrids - 1), 0.0f, 1.0f, "", ParamDef::Choice },
    { "scale",        "Scale",           0.0f,   (float) (kNumScales - 1), (float) kDefaultScale, 1.0f, "", ParamDef::Choice },
    { "pitchOn",      "Pitch",           0.0f,   1.0f,   1.0f,   1.0f, "",    ParamDef::Bool },
    { "panOn",        "Pan",             0.0f,   1.0f,   1.0f,   1.0f, "",    ParamDef::Bool },
    { "limiter",      "Limiter",         0.0f,   1.0f,   1.0f,   1.0f, "",    ParamDef::Bool },
};

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
juce::StringArray choiceNames (const char* paramId);

// ---------------------------------------------------------------- constants
constexpr int NUM_PEAKS = 120;
constexpr int MAX_SAMPLE_MINUTES = 10;                        // longer files are refused (a damaged header can claim hours)
constexpr double MAX_SAMPLE_SECONDS = MAX_SAMPLE_MINUTES * 60.0;
constexpr int LOAD_CHUNK_FRAMES = 1 << 20;                    // files are read in chunks of 1M frames
constexpr float MIN_REGION = 0.01f;                  // smallest region (1 % of the sample)
constexpr float DEFAULT_SPIN_DB = -6.0f;
constexpr float DEFAULT_TURN_BEATS = 4.0f;
constexpr int DEFAULT_SQUARES = 4;
inline constexpr float TURN_CHOICES[] = { 0.25f, 0.5f, 1, 1.5f, 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32, 48, 64 };
inline const juce::Colour DEFAULT_BACKGROUND { 0xffdde1e7 };

/** Flash colour of each shape (1..10), from the original (7 made different from 5, which it repeated). */
juce::Colour shapeColour (int squares);

juce::String formatDb (float db);
juce::String formatPitch (double st);
juce::String formatPan (float pan);
juce::String formatBeats (float beats);

struct SampleRef { juce::String name, path; };

struct Spin
{
    int id = 0;
    int slot = -1;                  // engine slot
    float x = 0.5f, y = 0.5f;       // 0..1: left -> right (pan), bottom -> top (pitch)
    int squares = DEFAULT_SQUARES;
    int sampleId = 0;               // 0 = none
    std::optional<SampleRef> pending;   // sample of a session not loaded yet
    float regionStart = 0, regionEnd = 1;
    float gainDb = DEFAULT_SPIN_DB;
    float beats = DEFAULT_TURN_BEATS;
    bool mute = false;
    bool reverse = false;           // the sound plays backwards (its region from the end)
};

struct SampleItem
{
    int id = 0;
    juce::String name, path;
    double duration = 0;
    std::unique_ptr<SampleData> data;
    std::array<float, NUM_PEAKS> peaks {};
    int engineSlot = -1;
};

class Model : private juce::Timer
{
public:
    Model (SpinEngine& engine, juce::AudioProcessorValueTreeState& apvts);
    ~Model() override;

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void spinsChanged() {}          // added, removed, moved, any value
        virtual void selectionChanged() {}
        virtual void libraryChanged() {}
        virtual void settingsChanged() {}
        virtual void sessionsChanged() {}
        virtual void recorderChanged() {}
        virtual void toast (const juce::String&, bool /*isError*/) {}
    };
    void addListener (Listener* l) { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }

    // ---- data ----
    std::vector<Spin> spins;                 // drawing order: the last one is on top
    std::set<int> selected;
    int primaryId = -1;                      // the spin the panel shows (last clicked)
    Spin current;                            // the panel's values: new spins take them (as the original)
    std::vector<std::unique_ptr<SampleItem>> library;
    juce::Colour background = DEFAULT_BACKGROUND;
    bool guidesVisible = true;
    /** A picture of the user's behind the field (guide §3): a score, a map, a photo. Only seen, it never touches the sound. */
    struct FieldImage
    {
        juce::String name, path;             // linked, like the samples; the path stays when the file is not there
        juce::String data;                   // sessions saved before the link: their copy (data URL), no path
        juce::String id;                     // which picture it is (link and date of the file, or hash of the copy); empty = no image
        float amount = ixi::BackImage::kDefaultAmount;
        bool crop = false;                   // false = stretch
        juce::Image image;                   // invalid while it is read, or not found
        float brightness = 1.0f, cover = 1.0f;
    };
    FieldImage fieldImage;
    bool hasFieldImage() const { return fieldImage.id.isNotEmpty(); }
    bool isLoadingImage() const { return imageJobs > 0; }
    void loadFieldImage (const juce::File&);
    void removeFieldImage();
    void setImageAmount (float amount)       { fieldImage.amount = juce::jlimit (0.0f, 1.0f, amount); notifySettings(); }
    void setImageCrop (bool crop)            { fieldImage.crop = crop; notifySettings(); }
    /** The field reads as dark (colour and image together): white ink on it. */
    bool isFieldDark() const;
    std::atomic<bool> paused { false };      // Stop: every spin held, silence (read by the audio thread)
    std::atomic<bool> hostSync { false };    // the processor sees a host position (plugins)

    Spin* getSpin (int id);
    const Spin* getSpin (int id) const;
    SampleItem* getSample (int id);
    const SampleItem* getSample (int id) const;
    std::vector<Spin*> selectedSpins();
    /** What the SPIN card and its keys act on (guide §3): the selected spins, or all of them when none is selected. */
    std::vector<Spin*> cardSpins();
    bool cardIsAll() const;                  // every spin: none selected, or all of them (more than one)
    float cardGainDb();                      // the loudest of them (the panel's volume when there are no spins)
    Spin* primary() { return getSpin (primaryId); }
    int spinNumber (int id) const;           // 1-based position in creation order (for messages)

    // ---- parameters ----
    float param (const char* id) const;
    void setParam (const char* id, float value);   // with a gesture, as a user edit
    Params engineParams() const;                   // the pitch/pan part, for SpinEngine::pitchFor
    double pitchOf (const Spin& s) const;          // semitones it plays (grid applied)
    float snapY (float y, int centsStep = 10) const;   // where a dragged spin sticks for the pitch grid (Cents: step)

    // ---- actions ----
    int createSpin (int squares, float x, float y); // id, or -1 (10 spins)
    void createSpinFromPanel();                     // Create button: at the centre (moved if taken)
    void deleteSelected();
    void deleteCard();                       // the Delete button: the selected spins, or all of them (it asks first)
    void selectOnly (int id);
    void toggleSelected (int id);
    void setPrimary (int id);                      // the panel shows it; the selection stays
    void setSelection (std::set<int> ids);
    void selectAll();
    void clearSelection();
    void bringToFront (int id);
    void moveSpins (const std::vector<std::pair<int, juce::Point<float>>>& positions);   // id -> new x, y
    void nudgeSelected (float dx, float dy);       // normalised
    // the card's: they act on cardSpins() and stay for the next spins
    void setSquares (int squares, bool allIfNoneSelected = true);
    void setTurn (float beats);
    void setGainDb (float db);                     // one spin: absolute; several: the loudest gets it, the mix stays
    void resetGainDb();                            // double-click: all of them to the default
    void nudgeGainDb (float deltaDb);              // A / W
    void setRegion (float start, float end);
    void setMute (bool on);
    void toggleMuteSelected();
    void setReverse (bool on);
    void toggleReverseSelected();
    void setKeyHold (bool on);                     // E or the Hold button held: holds the selected spins
    bool isKeyHold() const { return keyHold; }
    void restartSelected();                        // Q: on the next beat
    void stopSoundsSelected();                     // S
    void setSampleForSelection (int sampleId);     // the Sample menu
    /** The spins that get `fromId`'s sound when it is dropped on `toId` (guide §3, the right-button drag): every
        selected spin but `fromId` when `toId` is selected (and `toSelection`), else `toId` alone; none on itself. */
    std::vector<int> soundTargets (int fromId, int toId, bool toSelection = true) const;
    /** Copies `fromId`'s sound (sample, region, reverse) to soundTargets(); toasts what it did. Returns how many got it. */
    int copySound (int fromId, int toId, bool toSelection = true) { return copySpin (fromId, toId, toSelection, false); }
    /** Copies the sound and every setting (squares, turn, volume). The others keep their place, angle, number, mute and selection,
        and their own sound when `fromId` has none. */
    int copyAll (int fromId, int toId, bool toSelection = true) { return copySpin (fromId, toId, toSelection, true); }
    static bool hasSound (const Spin& s) { return s.sampleId != 0 || s.pending.has_value(); }
    /** Clones the selected spins (as Lauki's Clone pad): each copy `dxNorm` to the right (left at the edge), same
        pitch, sounding at once like a new spin; the copies get selected. Returns how many were made. */
    int cloneSelected (float dxNorm);
    bool isPlaying() const { return ! paused.load(); }
    void togglePlay();                             // Play / Stop (Space): Stop holds every spin and fades out what sounds
    void spinChanged (Spin& s);                    // writes the engine table
    void pushAll();                                // every spin to the engine

    // ---- engine read-back (UI) ----
    float phaseOf (const Spin& s) const;           // 0..1 turns, clockwise from 12 o'clock
    uint32_t hitCountOf (const Spin& s) const;
    bool restartPending (const Spin& s) const;
    void takePeaks (float& l, float& r);
    int voices() const { return engine.status.voices.load (std::memory_order_relaxed); }
    std::function<float()> takeLimiterDb;          // how much the limiter has turned down since the last call, 0 or less (set by the processor; only the panel asks)
    double currentBpm() const { return engine.status.bpm.load (std::memory_order_relaxed); }   // the host's or ours
    bool isSynced() const { return engine.status.synced.load (std::memory_order_relaxed) != 0; }

    // ---- library ----
    /** Loads audio files into the library; the first one goes to `toSpins` (audio dropped on a spin, guide §3) or,
        when that is empty, to the selected spins and the panel. */
    void importAudioFiles (const juce::Array<juce::File>& files, std::vector<int> toSpins = {});
    /** The spins that get the sound of audio dropped on spin `id`: the selection when `id` is part of it, else `id`. */
    std::vector<int> dropTargets (int id) const;
    void deleteSample (int sampleId);
    void deleteAllSamples();
    static bool isBuiltIn (const juce::String& path);   // the sound inside the app: "builtin:plasma"
    bool isLoading() const { return loadingJobs > 0; }

    // ---- SAMPLING card (SampleRecorder.h) ----
    SampleRecorder recorder;
    RecSource recSource() const { return (RecSource) recorder.source.load(); }
    void setRecSource (RecSource s);
    // the panel's cards that fold (guide §3): in the plugin state, not in the session files
    enum FoldCard { FoldSampling, FoldSessions, FoldSettings, kNumFoldCards };
    static constexpr const char* kFoldIds[kNumFoldCards] = { "openSampling", "openSessions", "openSettings" };
    static constexpr bool kFoldDefaults[kNumFoldCards] = { false, false, true };
    std::array<bool, kNumFoldCards> cardOpen { false, false, true };
    void toggleCard (FoldCard c)             { cardOpen[(size_t) c] = ! cardOpen[(size_t) c]; notifySettings(); }

    float recThresholdDb() const { return recorder.thresholdDb.load(); }
    void setRecThresholdDb (float db);
    float recGainDb() const { return recorder.gainDb[(int) recSource()].load(); }   // of the chosen source
    void setRecGainDb (float db);
    bool isRecorderActive() const { return recorder.getState() != SampleRecorder::State::Idle; }
    void toggleRecorder();
    void startRecorder();
    void stopRecorder();
    bool stopRecorderIfRateChanged();              // saves what there was until then; the owner of the audio calls it (message thread)
    juce::File recordingsDir;                      // empty = Music/SpinDrum/recordings (tests use another)
    juce::File recordingsFolder() const;
    juce::File nextRecordingFile() const;

    // ---- sessions (ixi::SessionStore) and plugin state ----
    ixi::SessionStore store { "SpinDrum" };
    juce::var toSessionJson() const;
    bool applySessionJson (const juce::var& data, const juce::File& sessionFile);
    juce::String selectSession (int index);        // applies a stored session; returns the toast message (an error: store.messageIsError)
    bool lastSessionMisses = false;               // a sample or the image of the last session applied was not found
    bool lastSessionSilent = false;                // it came without samples (a preset) and there is none loaded yet
    juce::String lastSessionNote;                  // "loading 2 samples · missing: a" of the last session applied
    juce::String currentSampleName() const;
    void newSession();
    void resetToDefault();
    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree& v);

    void notifySpins()     { listeners.call ([] (Listener& l) { l.spinsChanged(); }); }
    void notifySelection() { listeners.call ([] (Listener& l) { l.selectionChanged(); }); }
    void notifySettings()  { listeners.call ([] (Listener& l) { l.settingsChanged(); }); }
    void notifySessions()  { listeners.call ([] (Listener& l) { l.sessionsChanged(); }); }
    void notifyRecorder()  { listeners.call ([] (Listener& l) { l.recorderChanged(); }); }
    /** isError: something could not be done or found (red and longer, guide §3); warnings are not. */
    void notifyToast (const juce::String& s, bool isError = false) { listeners.call ([&s, isError] (Listener& l) { l.toast (s, isError); }); }

    juce::AudioFormatManager formats;

private:
    int copySpin (int fromId, int toId, bool toSelection, bool all);
    void timerCallback() override;
    void sendCmd (Command::Type t, int slot, double value = 0.0, int flag = 0);
    void removeSpins (std::set<int> ids);   // by value: it may be given `selected`
    void syncCurrentFromPrimary();
    void applyToSelected (const std::function<void (Spin&)>& fn);
    void applyToCard (const std::function<void (Spin&)>& fn);
    // the volume of several spins moved together: how far each one is from the loudest, while nobody else changes them
    // (spins that reached -60 dB come back to their place)
    struct GainMix { std::map<int, float> offset, applied; } gainMix;
    enum class LoadKind { Restore, User, Recording };
    void loadFilesAsync (juce::Array<juce::File> files, LoadKind kind, juce::String activePath = {}, std::vector<int> toSpins = {});
    void onFilesLoaded (std::vector<std::unique_ptr<SampleItem>> items, LoadKind kind, const juce::String& activePath,
                        const juce::StringArray& problems = {}, const std::vector<int>& toSpins = {});
    SampleItem* findSample (const SampleRef& ref);
    int relinkPending();
    SampleItem* addBuiltInSound();                 // the one there is, or a new one; nullptr: no room
    int removeSample (int sampleId);
    int soundForSilentSpins();                     // after a preset with nothing loaded: its spins take the current sound
    void retire (std::unique_ptr<SampleItem> item);
    struct SpinRecord { Spin spin; double phase = 0; };
    void restoreSpins (const std::vector<SpinRecord>& records, bool playNow);
    std::vector<SpinRecord> parseSpins (const juce::var& arr, const juce::var& samples, const juce::File& sessionFile,
                                        juce::Array<juce::File>& toLoad, juce::StringArray& missing);
    void applySettingsJson (const juce::var& settings, const juce::File& sessionFile, bool image);

    SpinEngine& engine;
    juce::AudioProcessorValueTreeState& apvts;
    juce::ListenerList<Listener> listeners;

    int nextSpinId = 1, nextSampleId = 1;
    std::vector<int> freeSampleSlots;
    bool keyHold = false, restoringState = false;
    int loadingJobs = 0;
    bool recordingCut = false;                     // the recording being loaded ended because the sample rate changed

    int imageJobs = 0, imageRequest = 0;
    void setImage (const ixi::BackImage::Picture&);
    juce::var imageToJson() const;
    void imageFromJson (const juce::var&, const juce::File& sessionFile);
    juce::String missingImage;                    // the last session's image was not found: its name
    void readImage (std::function<ixi::BackImage::Picture()> read, std::function<void (ixi::BackImage::Picture)> done);

    // retired samples: freed once no voice uses them (status.retiredRefs == 0 after a few blocks)
    std::vector<std::unique_ptr<SampleItem>> graveyard;
    int64_t graveyardFrames = 0;

    juce::ThreadPool loader { juce::ThreadPoolOptions {}.withNumberOfThreads (1).withThreadName ("SpinDrum loader") };

    JUCE_DECLARE_WEAK_REFERENCEABLE (Model)
    JUCE_DECLARE_NON_COPYABLE (Model)
};

} // namespace spindrum
