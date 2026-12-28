// SpinDrum — model. SPDX-License-Identifier: GPL-3.0-or-later
#include "Model.h"
#include "BinaryData.h"

#include <cmath>

namespace spindrum
{

using namespace juce;

static constexpr auto relaxed = std::memory_order_relaxed;
static const char* SESSION_APP_ID = "SpinDrum";
static constexpr int SESSION_VERSION = 1;

// ================================================================ parameters
AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& d : PARAMS)
    {
        const ParameterID pid { d.id, 1 };
        switch (d.kind)
        {
            case ParamDef::Float:
            {
                const bool isDb = String (d.unit) == "dB";
                layout.add (std::make_unique<AudioParameterFloat> (pid, d.name, NormalisableRange<float> (d.min, d.max, d.step), d.def,
                    AudioParameterFloatAttributes().withLabel (d.unit)
                        .withStringFromValueFunction ([isDb] (float v, int) { return isDb && v <= -60.0f ? String ("-inf") : String (v, 1); })));
                break;
            }
            case ParamDef::Int:
                layout.add (std::make_unique<AudioParameterInt> (pid, d.name, (int) d.min, (int) d.max, (int) d.def,
                                                                 AudioParameterIntAttributes().withLabel (d.unit)));
                break;
            case ParamDef::Bool:
                layout.add (std::make_unique<AudioParameterBool> (pid, d.name, d.def > 0.5f));
                break;
            case ParamDef::Choice:
                layout.add (std::make_unique<AudioParameterChoice> (pid, d.name, choiceNames (d.id), (int) d.def));
                break;
        }
    }
    return layout;
}

StringArray choiceNames (const char* paramId)
{
    StringArray names;
    if (String (paramId) == "pitchGrid") for (auto* n : kPitchGridNames) names.add (n);
    if (String (paramId) == "scale")     for (const auto& sc : kScales) names.add (sc.name);
    return names;
}

// ================================================================ formats
Colour shapeColour (int squares)
{
    // gBlinkColors of the original, shapes 1..10 (7 repeated 5 there: given its own colour here)
    static const uint32 cols[] = { 0xff000064, 0xff640000, 0xff006400, 0xffff6400, 0xff0064ff,
                                   0xff64ff00, 0xff9600c8, 0xff64ff0a, 0xff0aff32, 0xffff9632 };
    return Colour (cols[jlimit (1, 10, squares) - 1]);
}

String formatDb (float db)
{
    if (db <= MIN_DB) return String::fromUTF8 ("-\xe2\x88\x9e dB");
    const int tenths = roundToInt (db * 10.0f);   // rounded first: 1e-17 is 0.0, not +0.0 (arm64, guide §10)
    return (tenths > 0 ? "+" : "") + String (tenths / 10.0, 1) + " dB";
}

String formatPitch (double st)
{
    const int cents = (int) std::lround (st * 100.0);
    return (cents > 0 ? "+" : "") + String (cents / 100.0, 2) + " st (" + (cents > 0 ? "+" : "") + String (cents) + " ct)";
}

String formatPan (float pan)
{
    if (std::abs (pan) < 0.02f) return "C";
    const int pct = (int) std::lround (std::abs (pan) * 100.0f);
    return (pan < 0 ? "L " : "R ") + String (pct) + "%";
}

String formatBeats (float b)
{
    if (std::abs (b - 0.25f) < 1e-4f) return String::fromUTF8 ("\xc2\xbc beat");
    if (std::abs (b - 0.5f) < 1e-4f) return String::fromUTF8 ("\xc2\xbd beat");
    if (std::abs (b - 1.5f) < 1e-4f) return String::fromUTF8 ("1\xc2\xbd beats");
    const bool whole = std::abs (b - std::round (b)) < 1e-4f;
    return (whole ? String ((int) std::round (b)) : String (b, 2)) + (std::abs (b - 1.0f) < 1e-4f ? " beat" : " beats");
}

static String colourToHex (Colour c) { return "#" + c.toDisplayString (false).toLowerCase(); }
static Colour hexToColour (const String& s, Colour fallback)
{
    auto t = s.trim().toLowerCase();
    if (t.startsWithChar ('#')) t = t.substring (1);
    if (t.length() != 6 || ! t.containsOnly ("0123456789abcdef")) return fallback;
    return Colour::fromString ("ff" + t);
}

static double num (const var& v, double lo, double hi, double fallback)
{
    if (! (v.isDouble() || v.isInt() || v.isInt64() || v.isBool())) return fallback;
    const double n = (double) v;
    return std::isfinite (n) ? jlimit (lo, hi, n) : fallback;
}

static float clampBeats (double b) { return (float) jlimit (MIN_BEATS, MAX_BEATS, std::isfinite (b) ? b : 4.0); }

// ================================================================ Model
Model::Model (SpinEngine& e, AudioProcessorValueTreeState& a) : engine (e), apvts (a)
{
    formats.registerBasicFormats();
    for (int s = MAX_SAMPLES - 1; s >= 0; --s) freeSampleSlots.push_back (s);
    // The first start: a sound for the first spins. A saved state comes after this and has its own library (fromValueTree)
    if (auto* item = addBuiltInSound()) current.sampleId = item->id;
    store.snapshot = [this] { return toSessionJson(); };
    store.apply = [this] (const var& data, const File& f) { return applySessionJson (data, f); };
    store.looksValid = [] (const var& v) { return v["spins"].isArray(); };
    // the presets (guide §5): their file names are the ids in saved states, never rename them
    store.addPreset ("1 Calm.json",    BinaryData::_1_Calm_json,    BinaryData::_1_Calm_jsonSize);
    store.addPreset ("2 Rhythm.json",  BinaryData::_2_Rhythm_json,  BinaryData::_2_Rhythm_jsonSize);
    store.addPreset ("3 Melody.json",  BinaryData::_3_Melody_json,  BinaryData::_3_Melody_jsonSize);
    store.addPreset ("4 Extreme.json", BinaryData::_4_Extreme_json, BinaryData::_4_Extreme_jsonSize);
    startTimerHz (15);
}

Model::~Model()
{
    stopTimer();
    recorder.stop();
    loader.removeAllJobs (true, 5000);
}

Spin* Model::getSpin (int id)
{
    for (auto& s : spins) if (s.id == id) return &s;
    return nullptr;
}

const Spin* Model::getSpin (int id) const
{
    for (auto& s : spins) if (s.id == id) return &s;
    return nullptr;
}

SampleItem* Model::getSample (int id)
{
    if (id <= 0) return nullptr;
    for (auto& s : library) if (s->id == id) return s.get();
    return nullptr;
}

const SampleItem* Model::getSample (int id) const
{
    if (id <= 0) return nullptr;
    for (auto& s : library) if (s->id == id) return s.get();
    return nullptr;
}

std::vector<Spin*> Model::selectedSpins()
{
    std::vector<Spin*> out;
    for (auto& s : spins) if (selected.count (s.id)) out.push_back (&s);
    return out;
}

std::vector<Spin*> Model::cardSpins()
{
    if (! selected.empty()) return selectedSpins();
    std::vector<Spin*> out;
    for (auto& s : spins) out.push_back (&s);
    return out;
}

bool Model::cardIsAll() const
{
    return ! spins.empty() && (selected.empty() || (spins.size() > 1 && selected.size() == spins.size()));
}

float Model::cardGainDb()
{
    float top = MIN_DB;
    const auto card = cardSpins();
    for (auto* s : card) top = std::max (top, s->gainDb);
    return card.empty() ? current.gainDb : top;
}

int Model::spinNumber (int id) const
{
    const auto* s = getSpin (id);
    return s != nullptr ? s->slot + 1 : 0;
}

// ---------------------------------------------------------------- parameters
float Model::param (const char* id) const
{
    const float v = apvts.getRawParameterValue (id)->load();
    if (std::isfinite (v)) return v;
    const auto* p = apvts.getParameter (id);          // not a number, from a host: the default, as in the engine
    return p->convertFrom0to1 (p->getDefaultValue());
}

void Model::setParam (const char* id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

Params Model::engineParams() const
{
    Params p;
    p.pitchMin = param ("pitchMin");
    p.pitchMax = std::max (param ("pitchMax"), p.pitchMin + 1.0f);
    p.pitchGrid = pitchGridFromIndex ((int) std::lround (param ("pitchGrid")));
    p.scale = clampScale ((int) std::lround (param ("scale")));
    p.pitchOn = param ("pitchOn") >= 0.5f;
    p.panOn = param ("panOn") >= 0.5f;
    return p;
}

double Model::pitchOf (const Spin& s) const { return SpinEngine::pitchFor (s.y, engineParams()); }

float Model::snapY (float y, int centsStep) const
{
    const auto p = engineParams();
    if (! p.pitchOn || p.pitchGrid == PitchGrid::Off) return y;
    const double lo = p.pitchMin, hi = p.pitchMax, st = lo + y * (hi - lo);
    double snapped = st;
    if (p.pitchGrid == PitchGrid::Cents)                                        // the cent marks (as Lauki)
        snapped = std::round (st * 100.0 / centsStep) * centsStep / 100.0;
    else snapped = quantisePitch (p.pitchGrid, p.scale, st, lo, hi);
    return (float) jlimit (0.0, 1.0, (snapped - lo) / (hi - lo));
}

// ---------------------------------------------------------------- engine bridge
void Model::sendCmd (Command::Type t, int slot, double value, int flag)
{
    Command c;
    c.type = t; c.slot = slot; c.value = value; c.flag = flag;
    engine.pushCommand (c);
}

void Model::spinChanged (Spin& s)
{
    if (s.slot < 0) return;
    auto& t = engine.spins;
    const auto i = (size_t) s.slot;
    const auto* item = getSample (s.sampleId);
    t.squares[i].store (jlimit (1, MAX_SQUARES, s.squares), relaxed);
    t.sample[i].store (item != nullptr ? item->engineSlot : -1, relaxed);
    t.x[i].store (s.x, relaxed);
    t.y[i].store (s.y, relaxed);
    t.regionStart[i].store (s.regionStart, relaxed);
    t.regionEnd[i].store (s.regionEnd, relaxed);
    t.gainDb[i].store (s.gainDb, relaxed);
    t.beats[i].store (s.beats, relaxed);
    t.mute[i].store (s.mute ? 1 : 0, relaxed);
    t.reverse[i].store (s.reverse ? 1 : 0, relaxed);
    t.hold[i].store ((keyHold && (selected.empty() || selected.count (s.id) > 0)) ? 1 : 0, relaxed);
    t.used[i].store (1, std::memory_order_release);
}

void Model::pushAll()
{
    for (auto& s : spins) spinChanged (s);
}

float Model::phaseOf (const Spin& s) const
{
    return s.slot >= 0 ? engine.status.phase[(size_t) s.slot].load (relaxed) : 0.0f;
}

uint32_t Model::hitCountOf (const Spin& s) const
{
    return s.slot >= 0 ? engine.status.hitCount[(size_t) s.slot].load (relaxed) : 0;
}

bool Model::restartPending (const Spin& s) const
{
    return s.slot >= 0 && engine.status.restartPending[(size_t) s.slot].load (relaxed) != 0;
}

void Model::takePeaks (float& l, float& r)
{
    l = engine.status.peakL.exchange (0.0f, relaxed);
    r = engine.status.peakR.exchange (0.0f, relaxed);
}

void Model::timerCallback()
{
    if (recorder.reachedLimit() && isRecorderActive())
    {
        stopRecorder();
        notifyToast ("Recording stopped at the " + String ((int) kRecMaxSeconds) + " s limit.");
    }
    // free retired samples once no voice uses them (and at least a few blocks went by)
    if (! graveyard.empty())
    {
        const auto frames = engine.status.frames.load (std::memory_order_acquire);
        if (frames > graveyardFrames + 4096 && engine.status.retiredRefs.load (std::memory_order_acquire) == 0)
            graveyard.clear();
    }
}

// ---------------------------------------------------------------- actions
int Model::createSpin (int squares, float x, float y)
{
    if ((int) spins.size() >= MAX_SPINS)
    {
        notifyToast ("Maximum of " + String (MAX_SPINS) + " spins reached.");
        return -1;
    }
    std::array<bool, MAX_SPINS> used {};
    for (auto& s : spins) used[(size_t) s.slot] = true;
    int slot = 0;
    while (used[(size_t) slot]) ++slot;

    Spin s = current;                            // the panel's sound, region, volume, turn, mute
    s.id = nextSpinId++;
    s.slot = slot;
    s.squares = jlimit (1, MAX_SQUARES, squares);
    s.x = jlimit (0.0f, 1.0f, x);
    s.y = jlimit (0.0f, 1.0f, y);
    if (getSample (s.sampleId) == nullptr) { s.sampleId = 0; s.pending.reset(); }
    spins.push_back (s);
    current.squares = s.squares;
    selected = { s.id };
    primaryId = s.id;
    spinChanged (spins.back());
    sendCmd (Command::Create, slot, 0.0, Command::PlayNow);    // it sounds at once, as the original
    notifySpins();
    notifySelection();
    if (library.empty()) notifyToast ("No samples yet: load one (Load Sample(s) or drop files) and the spin plays it.");
    return s.id;
}

void Model::createSpinFromPanel()
{
    // at the centre; if a spin is already there, a bit further along a spiral
    float x = 0.5f, y = 0.5f;
    for (int k = 0; k < 40; ++k)
    {
        bool taken = false;
        for (auto& s : spins) taken |= std::hypot (s.x - x, s.y - y) < 0.06f;
        if (! taken) break;
        const double a = k * 2.4, r = 0.07 + 0.012 * k;
        x = (float) jlimit (0.08, 0.92, 0.5 + r * std::cos (a));
        y = (float) jlimit (0.08, 0.92, 0.5 + r * std::sin (a) * 1.3);
    }
    createSpin (current.squares, x, y);
}

void Model::removeSpins (std::set<int> ids)
{
    // `ids` is a copy: callers pass `selected`, which is changed below (erasing from the set being walked crashed)
    for (auto& s : spins)
        if (ids.count (s.id))
        {
            engine.spins.used[(size_t) s.slot].store (0, std::memory_order_release);
            sendCmd (Command::Remove, s.slot);
        }
    spins.erase (std::remove_if (spins.begin(), spins.end(), [&ids] (const Spin& s) { return ids.count (s.id) > 0; }), spins.end());
    for (int id : ids) selected.erase (id);
    if (getSpin (primaryId) == nullptr) primaryId = selected.empty() ? -1 : *selected.rbegin();
}

void Model::deleteSelected()
{
    if (selected.empty()) { notifyToast ("No spins selected to delete."); return; }
    deleteCard();
}

void Model::deleteCard()
{
    std::set<int> ids;
    for (auto* s : cardSpins()) ids.insert (s->id);
    if (ids.empty()) return;
    const int n = (int) ids.size();
    removeSpins (ids);
    notifySpins();
    notifySelection();
    notifyToast (n == 1 ? String ("Deleted 1 spin.") : "Deleted " + String (n) + " spins.");
}

void Model::syncCurrentFromPrimary()
{
    if (const auto* p = getSpin (primaryId))
    {
        current.squares = p->squares;
        current.sampleId = p->sampleId;
        current.regionStart = p->regionStart;
        current.regionEnd = p->regionEnd;
        current.gainDb = p->gainDb;
        current.beats = p->beats;
        current.mute = p->mute;
        current.reverse = p->reverse;
    }
}

void Model::selectOnly (int id)
{
    if (getSpin (id) == nullptr) return;
    const bool same = selected.size() == 1 && selected.count (id) && primaryId == id;
    selected = { id };
    primaryId = id;
    syncCurrentFromPrimary();     // its sound becomes the current one, as the original
    if (keyHold) pushAll();
    if (! same) notifySelection();
}

void Model::toggleSelected (int id)
{
    if (getSpin (id) == nullptr) return;
    if (selected.count (id))
    {
        selected.erase (id);
        if (primaryId == id) primaryId = selected.empty() ? -1 : *selected.rbegin();
    }
    else
    {
        selected.insert (id);
        primaryId = id;
    }
    syncCurrentFromPrimary();
    if (keyHold) pushAll();
    notifySelection();
}

void Model::setPrimary (int id)
{
    if (getSpin (id) == nullptr || ! selected.count (id) || primaryId == id) return;
    primaryId = id;
    syncCurrentFromPrimary();
    notifySelection();
}

void Model::setSelection (std::set<int> ids)
{
    std::set<int> valid;
    for (int id : ids) if (getSpin (id) != nullptr) valid.insert (id);
    if (valid == selected) return;
    selected = std::move (valid);
    if (! selected.count (primaryId)) primaryId = selected.empty() ? -1 : *selected.rbegin();
    syncCurrentFromPrimary();
    if (keyHold) pushAll();
    notifySelection();
}

void Model::selectAll()
{
    std::set<int> all;
    for (auto& s : spins) all.insert (s.id);
    setSelection (all);
}

void Model::clearSelection() { setSelection ({}); }

void Model::bringToFront (int id)
{
    auto it = std::find_if (spins.begin(), spins.end(), [id] (const Spin& s) { return s.id == id; });
    if (it == spins.end() || std::next (it) == spins.end()) return;
    std::rotate (it, std::next (it), spins.end());
    notifySpins();
}

void Model::moveSpins (const std::vector<std::pair<int, Point<float>>>& positions)
{
    for (auto& [id, pt] : positions)
        if (auto* s = getSpin (id))
        {
            s->x = jlimit (0.0f, 1.0f, pt.x);
            s->y = jlimit (0.0f, 1.0f, pt.y);
            spinChanged (*s);
        }
    notifySpins();
}

void Model::nudgeSelected (float dx, float dy)
{
    std::vector<std::pair<int, Point<float>>> pos;
    for (auto* s : selectedSpins()) pos.push_back ({ s->id, { s->x + dx, s->y + dy } });
    if (! pos.empty()) moveSpins (pos);
}

void Model::applyToSelected (const std::function<void (Spin&)>& fn)
{
    for (auto* s : selectedSpins()) { fn (*s); spinChanged (*s); }
    notifySpins();
}

void Model::applyToCard (const std::function<void (Spin&)>& fn)
{
    for (auto* s : cardSpins()) { fn (*s); spinChanged (*s); }
    notifySpins();
}

void Model::setSquares (int n, bool allIfNoneSelected)
{
    n = jlimit (1, MAX_SQUARES, n);
    current.squares = n;
    if (selected.empty() && ! allIfNoneSelected) { notifySpins(); return; }   // a number key: only the next spins
    applyToCard ([n] (Spin& s) { s.squares = n; });
}

void Model::setTurn (float beats)
{
    const float b = clampBeats (beats);
    current.beats = b;
    applyToCard ([b] (Spin& s) { s.beats = b; });
}

void Model::setGainDb (float db)
{
    const float v = jlimit (MIN_DB, MAX_DB, db);
    current.gainDb = v;
    const auto card = cardSpins();
    bool known = gainMix.applied.size() == card.size();
    for (auto* s : card)
    {
        const auto it = gainMix.applied.find (s->id);
        known = known && it != gainMix.applied.end() && std::abs (it->second - s->gainDb) < 1.0e-4f;
    }
    if (! known)
    {
        const float top = cardGainDb();
        gainMix = {};
        for (auto* s : card) gainMix.offset[s->id] = s->gainDb - top;
    }
    for (auto* s : card)
    {
        s->gainDb = jlimit (MIN_DB, MAX_DB, v + gainMix.offset[s->id]);
        gainMix.applied[s->id] = s->gainDb;
        spinChanged (*s);
    }
    notifySpins();
}

void Model::resetGainDb()
{
    current.gainDb = DEFAULT_SPIN_DB;
    gainMix = {};
    applyToCard ([] (Spin& s) { s.gainDb = DEFAULT_SPIN_DB; });
}

void Model::nudgeGainDb (float d)
{
    if (cardSpins().empty()) return;
    setGainDb (std::round ((cardGainDb() + d) * 10.0f) / 10.0f);
    notifySelection();
}

void Model::setRegion (float a, float b)
{
    a = jlimit (0.0f, 1.0f - MIN_REGION, a);
    b = jlimit (a + MIN_REGION, 1.0f, b);
    current.regionStart = a; current.regionEnd = b;
    applyToSelected ([a, b] (Spin& s) { s.regionStart = a; s.regionEnd = b; });
}

void Model::setMute (bool on)
{
    current.mute = on;
    applyToCard ([on] (Spin& s) { s.mute = on; });
}

void Model::toggleMuteSelected()
{
    const auto card = cardSpins();
    if (card.empty()) return;
    // all muted -> unmute; else mute all (as one switch)
    bool allMuted = true;
    for (auto* s : card) allMuted &= s->mute;
    setMute (! allMuted);
    notifySelection();
}

void Model::setReverse (bool on)
{
    current.reverse = on;
    applyToCard ([on] (Spin& s) { s.reverse = on; });
}

void Model::toggleReverseSelected()
{
    const auto card = cardSpins();
    if (card.empty()) return;
    bool allReversed = true;
    for (auto* s : card) allReversed &= s->reverse;
    setReverse (! allReversed);
    notifySelection();
}

void Model::setKeyHold (bool on)
{
    if (keyHold == on) return;
    keyHold = on;
    pushAll();
    notifySpins();
}

void Model::restartSelected()
{
    for (auto* s : cardSpins()) sendCmd (Command::Restart, s->slot);
}

void Model::stopSoundsSelected()
{
    for (auto* s : cardSpins()) sendCmd (Command::StopSounds, s->slot);
}

void Model::togglePlay()
{
    paused = ! paused.load();
    notifySettings();
}

void Model::setSampleForSelection (int sampleId)
{
    if (getSample (sampleId) == nullptr) return;
    current.sampleId = sampleId;
    applyToCard ([sampleId] (Spin& s) { s.sampleId = sampleId; s.pending.reset(); });
    notifySelection();
}

std::vector<int> Model::soundTargets (int fromId, int toId, bool toSelection) const
{
    std::vector<int> ids;
    if (toId == fromId || getSpin (fromId) == nullptr || getSpin (toId) == nullptr) return ids;
    if (toSelection && selected.count (toId))
    {
        for (auto& s : spins) if (selected.count (s.id) && s.id != fromId) ids.push_back (s.id);
    }
    else ids.push_back (toId);
    return ids;
}

int Model::copySpin (int fromId, int toId, bool toSelection, bool all)
{
    const Spin* found = getSpin (fromId);
    const auto ids = soundTargets (fromId, toId, toSelection);
    if (found == nullptr || ids.empty()) return 0;
    const Spin src = *found;
    const String number (spinNumber (fromId));
    const bool sound = hasSound (src);
    if (! sound && ! all) { notifyToast ("Spin " + number + " has no sound to copy."); return 0; }
    for (int id : ids)
        if (auto* s = getSpin (id))
        {
            if (sound)
            {
                s->sampleId = src.sampleId; s->pending = src.pending;
                s->regionStart = src.regionStart; s->regionEnd = src.regionEnd;
                s->reverse = src.reverse;
            }
            if (all) { s->squares = src.squares; s->beats = src.beats; s->gainDb = src.gainDb; }
            spinChanged (*s);
        }
    notifySpins();
    notifySelection();
    const auto* item = getSample (src.sampleId);
    const String name = item != nullptr ? item->name : src.pending ? src.pending->name : String();
    notifyToast ((all ? "Spin " + number : "Sound of spin " + number + " (" + name + ")") + " copied to "
                 + (ids.size() == 1 ? "spin " + String (spinNumber (ids[0])) : String ((int) ids.size()) + " spins") + ".");
    return (int) ids.size();
}

int Model::cloneSelected (float dxNorm)
{
    std::vector<Spin> sources;
    for (auto& s : spins) if (selected.count (s.id)) sources.push_back (s);
    if (sources.empty()) return 0;
    std::set<int> made;
    bool full = false;
    for (auto& src : sources)
    {
        if ((int) spins.size() >= MAX_SPINS) { full = true; break; }
        std::array<bool, MAX_SPINS> used {};
        for (auto& s : spins) used[(size_t) s.slot] = true;
        int slot = 0;
        while (used[(size_t) slot]) ++slot;
        Spin c = src;                                  // sound, region, squares, volume, turn, mute, pitch
        c.id = nextSpinId++;
        c.slot = slot;
        c.x = src.x + dxNorm <= 1.0f ? src.x + dxNorm : jmax (0.0f, src.x - dxNorm);
        spins.push_back (c);
        spinChanged (spins.back());
        sendCmd (Command::Create, slot, 0.0, Command::PlayNow);   // it sounds at once, as a new spin
        made.insert (c.id);
    }
    const String maximum = "Maximum of " + String (MAX_SPINS) + " spins reached.";
    if (made.empty()) { notifyToast (maximum); return 0; }
    selected = made;
    primaryId = *made.rbegin();
    notifySpins();
    notifySelection();
    notifyToast ((made.size() == 1 && sources.size() == 1 ? "Cloned spin " + String (spinNumber (sources[0].id)) + "."
                                                          : "Cloned " + String ((int) made.size()) + " spins.")
                 + (full ? " " + maximum : String()));
    return (int) made.size();
}

// ---------------------------------------------------------------- library
static bool isAudioFile (const File& f) { return f.hasFileExtension ("wav;mp3;ogg;flac;aiff;aif;m4a;aac;opus;webm"); }

std::vector<int> Model::dropTargets (int id) const
{
    std::vector<int> ids;
    if (getSpin (id) == nullptr) return ids;
    if (selected.count (id)) { for (auto& s : spins) if (selected.count (s.id)) ids.push_back (s.id); }
    else ids.push_back (id);
    return ids;
}

void Model::importAudioFiles (const Array<File>& in, std::vector<int> toSpins)
{
    Array<File> files;
    for (auto& f : in) if (f.existsAsFile() && isAudioFile (f)) files.add (f);
    if (files.isEmpty()) { notifyToast ("No valid audio files found.", true); return; }
    struct NaturalSort { static int compareElements (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName()); } };
    NaturalSort sorter;
    files.sort (sorter);
    loadFilesAsync (files, LoadKind::User, {}, std::move (toSpins));
}

/** The whole of it, in float, with its peaks; no name or path. nullptr: unreadable, or asked to stop. Throws bad_alloc. Any thread. */
static std::unique_ptr<SampleItem> decodeSample (AudioFormatReader& reader, const std::function<bool()>& stop)
{
    const int len = (int) reader.lengthInSamples;
    const int nch = std::min (2, (int) reader.numChannels);
    auto d = std::make_unique<SampleData>();
    d->len = len; d->sr = reader.sampleRate; d->stereo = nch > 1;
    d->c0.resize ((size_t) len);
    if (nch > 1) d->c1.resize ((size_t) len);
    for (int pos = 0; pos < len; pos += LOAD_CHUNK_FRAMES)   // in chunks, so a close does not wait
    {
        if (stop()) return nullptr;
        float* dest[2] = { d->c0.data() + pos, nch > 1 ? d->c1.data() + pos : nullptr };
        if (! reader.read (dest, nch, (int64) pos, std::min (LOAD_CHUNK_FRAMES, len - pos))) return nullptr;
    }
    auto item = std::make_unique<SampleItem>();
    item->duration = len / reader.sampleRate;
    const int block = std::max (1, len / NUM_PEAKS);
    for (int i = 0; i < NUM_PEAKS; ++i)
    {
        float mx = 0;
        for (int j = i * block, e = std::min (len, j + block); j < e; ++j)
        {
            mx = std::max (mx, std::abs (d->c0[(size_t) j]));
            if (nch > 1) mx = std::max (mx, std::abs (d->c1[(size_t) j]));
        }
        item->peaks[(size_t) i] = mx;
    }
    item->data = std::move (d);
    return item;
}

// ---------------------------------------------------------------- the sound inside the app (ixi guide §4, as in Lauki)
static const char* const BUILT_IN_NAME = "plasma";       // written in the sessions: do not change it after a release
static const char* const BUILT_IN_PREFIX = "builtin:";

bool Model::isBuiltIn (const String& path) { return path == String (BUILT_IN_PREFIX) + BUILT_IN_NAME; }

/** The name kept in the sessions: the file's, or the sound's own when it is inside the app. */
static String fileNameOf (const SampleItem& s) { return Model::isBuiltIn (s.path) ? s.name : File (s.path).getFileName(); }

SampleItem* Model::addBuiltInSound()
{
    for (auto& it : library) if (isBuiltIn (it->path)) return it.get();
    if (freeSampleSlots.empty()) return nullptr;
    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (std::make_unique<MemoryInputStream> (BinaryData::plasma_flac, (size_t) BinaryData::plasma_flacSize, false)));
    if (reader == nullptr) return nullptr;
    std::unique_ptr<SampleItem> item;
    try { item = decodeSample (*reader, [] { return false; }); } catch (const std::bad_alloc&) {}
    if (item == nullptr) return nullptr;
    item->name = BUILT_IN_NAME;
    item->path = String (BUILT_IN_PREFIX) + BUILT_IN_NAME;
    item->id = nextSampleId++;
    item->engineSlot = freeSampleSlots.back();
    freeSampleSlots.pop_back();
    engine.samples[(size_t) item->engineSlot].store (item->data.get(), std::memory_order_release);
    library.push_back (std::move (item));
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    return library.back().get();
}

void Model::loadFilesAsync (Array<File> files, LoadKind kind, String activePath, std::vector<int> toSpins)
{
    WeakReference<Model> weak (this);
    auto* fmt = &formats;
    ++loadingJobs;
    loader.addJob ([weak, files, kind, fmt, activePath, toSpins]
    {
        auto items = std::make_shared<std::vector<std::unique_ptr<SampleItem>>>();
        auto problems = std::make_shared<StringArray>();
        auto* job = ThreadPoolJob::getCurrentThreadPoolJob();
        auto stopping = [job] { return job != nullptr && job->shouldExit(); };   // the model is being destroyed
        for (auto& f : files)
        {
            if (stopping()) return;
            std::unique_ptr<AudioFormatReader> reader (fmt->createReaderFor (f));
            if (reader == nullptr || reader->lengthInSamples < 2 || reader->sampleRate <= 0) continue;
            // a damaged header can claim hours, and the whole file is decoded to float: refuse long files
            if ((double) reader->lengthInSamples > MAX_SAMPLE_SECONDS * reader->sampleRate)
            {
                problems->add (f.getFileName() + " is longer than " + String (MAX_SAMPLE_MINUTES) + " minutes");
                continue;
            }
            std::unique_ptr<SampleItem> item;
            try { item = decodeSample (*reader, stopping); }
            catch (const std::bad_alloc&)   // an exception here would end the app (or the host)
            {
                problems->add (f.getFileName() + ": not enough memory");
                continue;
            }
            if (item == nullptr) continue;
            item->name = f.getFileNameWithoutExtension();
            item->path = f.getFullPathName();
            items->push_back (std::move (item));
        }
        MessageManager::callAsync ([weak, items, problems, kind, activePath, toSpins]
        {
            if (auto* m = weak.get()) m->onFilesLoaded (std::move (*items), kind, activePath, *problems, toSpins);
        });
    });
}

void Model::onFilesLoaded (std::vector<std::unique_ptr<SampleItem>> items, LoadKind kind, const String& activePath,
                           const StringArray& problems, const std::vector<int>& toSpins)
{
    loadingJobs = std::max (0, loadingJobs - 1);
    const bool cut = kind == LoadKind::Recording && std::exchange (recordingCut, false);
    const String notLoaded = problems.isEmpty() ? String() : String::fromUTF8 (" \xc2\xb7 not loaded: ") + problems.joinIntoString (", ");
    if (items.empty())
    {
        if (! problems.isEmpty()) notifyToast ("Not loaded: " + problems.joinIntoString (", ") + ".", true);
        else if (kind != LoadKind::Restore) notifyToast ("Could not decode any audio file.", true);
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
        return;
    }
    std::vector<SampleItem*> added;
    int full = 0;
    for (auto& it : items)
    {
        // the same file again: replace the old copy (it may have changed on disk, e.g. a recording)
        for (auto& old : library)
            if (old->path == it->path)
            {
                it->id = old->id;
                it->engineSlot = old->engineSlot;
                engine.samples[(size_t) it->engineSlot].store (it->data.get(), std::memory_order_release);
                std::swap (old, it);
                retire (std::move (it));
                added.push_back (old.get());
                break;
            }
        if (it == nullptr) continue;
        if (freeSampleSlots.empty()) { ++full; continue; }
        it->id = nextSampleId++;
        it->engineSlot = freeSampleSlots.back();
        freeSampleSlots.pop_back();
        engine.samples[(size_t) it->engineSlot].store (it->data.get(), std::memory_order_release);
        added.push_back (it.get());
        library.push_back (std::move (it));
    }
    const int relinked = relinkPending();
    if (kind == LoadKind::Restore)
    {
        if (! problems.isEmpty()) notifyToast ("Not loaded: " + problems.joinIntoString (", ") + ".", true);
        if (current.sampleId == 0 || getSample (current.sampleId) == nullptr)
        {
            for (auto& s : library) if (s->path == activePath) current.sampleId = s->id;
            if (getSample (current.sampleId) == nullptr && ! library.empty()) current.sampleId = library.front()->id;
        }
        soundForSilentSpins();
        pushAll();
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
        notifySpins();
        notifySelection();
        return;
    }
    if (added.empty()) { notifyToast ("The library is full (" + String (MAX_SAMPLES) + " samples).", true); return; }

    auto* first = added.front();
    const int n = (int) added.size();
    String msg = kind == LoadKind::Recording ? "Recorded \"" + first->name + "\" (" + String (first->duration, 2) + " s)"
                                             : n == 1 ? "Loaded \"" + first->name + "\" (" + String (first->duration, 2) + " s)"
                                                      : "Loaded " + String (n) + " samples";
    // dropped on a spin: the first one goes to that spin (or its selection) only, the panel keeps its sound
    std::vector<Spin*> dropped;
    for (int id : toSpins) if (auto* s = getSpin (id)) dropped.push_back (s);
    if (! toSpins.empty())
    {
        for (auto* s : dropped) { s->sampleId = first->id; s->pending.reset(); spinChanged (*s); }
        // the panel shows the primary spin's sound: it changes only when that spin got the new one
        for (auto* s : dropped) if (s->id == primaryId && selected.count (s->id)) current.sampleId = first->id;
        notifySpins();
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
        notifySelection();
        msg << String::fromUTF8 (" \xc2\xb7 ")
            << (dropped.empty() ? String ("its spin is gone")
                                : dropped.size() == 1 ? "on spin " + String (spinNumber (dropped[0]->id))
                                                      : "on " + String ((int) dropped.size()) + " spins");
    }
    else
    {
        // the first one loaded becomes the current sound and goes to the selected spins (as picking it in the menu)
        current.sampleId = first->id;
        applyToSelected ([first] (Spin& s) { s.sampleId = first->id; s.pending.reset(); });
        const int woken = soundForSilentSpins();
        pushAll();
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
        notifySelection();
        const int sel = (int) selected.size();
        if (sel > 0) msg << String::fromUTF8 (" \xc2\xb7 ") << (sel == 1 ? String ("on the selected spin") : "on " + String (sel) + " selected spins");
        else if (woken > 0) msg << String::fromUTF8 (" \xc2\xb7 ") << (woken == 1 ? String ("the spin plays it") : "the " + String (woken) + " spins play it");
        else msg << String::fromUTF8 (" \xc2\xb7 new spins take it");
    }
    if (relinked > 0) msg << String::fromUTF8 (" \xc2\xb7 ") << relinked << " spin" << (relinked == 1 ? "" : "s") << " linked";
    if (full > 0) msg << String::fromUTF8 (" \xc2\xb7 library full, ") << full << " not loaded";
    if (cut) msg << String::fromUTF8 (" \xc2\xb7 ") << "it stopped because the sample rate changed";
    notifyToast (msg + notLoaded + ".", cut || full > 0 || notLoaded.isNotEmpty());
}

SampleItem* Model::findSample (const SampleRef& ref)
{
    for (auto& s : library) if (ref.path.isNotEmpty() && s->path == ref.path) return s.get();
    const String fileName = ref.name;
    for (auto& s : library)
        if (fileName.isNotEmpty() && (fileNameOf (*s).equalsIgnoreCase (fileName) || s->name.equalsIgnoreCase (fileName)))
            return s.get();
    return nullptr;
}

int Model::soundForSilentSpins()
{
    if (! lastSessionSilent || getSample (current.sampleId) == nullptr) return 0;
    lastSessionSilent = false;
    int count = 0;
    for (auto& s : spins)
        if (s.sampleId == 0 && ! s.pending) { s.sampleId = current.sampleId; spinChanged (s); ++count; }
    return count;
}

int Model::relinkPending()
{
    int count = 0;
    for (auto& s : spins)
    {
        if (! s.pending) continue;
        if (auto* item = findSample (*s.pending)) { s.sampleId = item->id; s.pending.reset(); spinChanged (s); ++count; }
    }
    if (current.pending)
        if (auto* item = findSample (*current.pending)) { current.sampleId = item->id; current.pending.reset(); }
    return count;
}

void Model::retire (std::unique_ptr<SampleItem> item)
{
    if (item == nullptr) return;
    item->data->retired.store (true, std::memory_order_release);
    graveyard.push_back (std::move (item));
    graveyardFrames = engine.status.frames.load (std::memory_order_acquire);
}

void Model::deleteSample (int sampleId)
{
    const auto* item = getSample (sampleId);
    if (item == nullptr) return;
    const String name = item->name;
    const int users = removeSample (sampleId);
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    notifySpins();
    notifySelection();
    notifyToast ("Deleted \"" + name + "\" from the library"
                 + (users > 0 ? String::fromUTF8 (" \xc2\xb7 ") + String (users) + " spin" + (users == 1 ? "" : "s") + " now silent" : String()) + ".");
}

/** Out of the library, telling nobody. Returns how many spins had it. */
int Model::removeSample (int sampleId)
{
    auto it = std::find_if (library.begin(), library.end(), [sampleId] (auto& s) { return s->id == sampleId; });
    if (it == library.end()) return 0;
    int users = 0;
    for (auto& s : spins) if (s.sampleId == sampleId) { s.sampleId = 0; ++users; spinChanged (s); }
    engine.samples[(size_t) (*it)->engineSlot].store (nullptr, std::memory_order_release);
    freeSampleSlots.push_back ((*it)->engineSlot);
    retire (std::move (*it));
    library.erase (it);
    if (current.sampleId == sampleId) current.sampleId = library.empty() ? 0 : library.front()->id;
    return users;
}

void Model::deleteAllSamples()
{
    const int count = (int) library.size();
    if (count == 0) return;
    for (auto& s : spins) { s.sampleId = 0; spinChanged (s); }
    for (auto& it : library)
    {
        engine.samples[(size_t) it->engineSlot].store (nullptr, std::memory_order_release);
        freeSampleSlots.push_back (it->engineSlot);
        retire (std::move (it));
    }
    library.clear();
    current.sampleId = 0;
    listeners.call ([] (Listener& l) { l.libraryChanged(); });
    notifySpins();
    notifySelection();
    notifyToast ("Deleted " + String (count) + " sample" + (count == 1 ? "" : "s") + " from the library.");
}

// ---------------------------------------------------------------- SAMPLING card
File Model::recordingsFolder() const
{
    if (recordingsDir != File()) return recordingsDir;
    return File::getSpecialLocation (File::userMusicDirectory).getChildFile ("SpinDrum").getChildFile ("recordings");
}

File Model::nextRecordingFile() const
{
    int highest = 0;
    for (const auto& f : recordingsFolder().findChildFiles (File::findFiles, false, "rec-*.wav"))
        highest = std::max (highest, f.getFileNameWithoutExtension().fromFirstOccurrenceOf ("rec-", false, false).getIntValue());
    return recordingsFolder().getChildFile ("rec-" + String (highest + 1).paddedLeft ('0', 3) + ".wav").getNonexistentSibling();
}

void Model::setRecSource (RecSource s)
{
    if (isRecorderActive()) return;
    recorder.source = jlimit (0, kNumRecSources - 1, (int) s);
    notifyRecorder();
}

void Model::setRecThresholdDb (float db)
{
    recorder.thresholdDb = jlimit (kRecThresholdOff, 0.0f, db);
    notifyRecorder();
}

void Model::setRecGainDb (float db)
{
    recorder.gainDb[(int) recSource()] = jlimit (kRecGainMin, kRecGainMax, db);
    notifyRecorder();
}

void Model::toggleRecorder()
{
    if (isRecorderActive()) stopRecorder(); else startRecorder();
}

void Model::startRecorder()
{
    const auto src = recSource();
    if (src != RecSource::Output && recorder.numInputs() == 0)
    {
        const String msg ("No audio input: enable one in Options > Audio/MIDI Settings (in a plugin, give SpinDrum an input in the host)");
        if (src != RecSource::InputPlusOutput) { notifyToast (msg + ", or record the SpinDrum output.", true); return; }
        notifyToast (msg + ": recording the SpinDrum output only.");
    }
    String error;
    if (! recorder.start (nextRecordingFile(), error)) { notifyToast ("Cannot record: " + error, true); return; }
    notifyRecorder();
}

void Model::stopRecorder()
{
    const bool wasWaiting = recorder.getState() == SampleRecorder::State::Waiting;
    const File f = recorder.stop();
    notifyRecorder();
    if (f.existsAsFile()) loadFilesAsync ({ f }, LoadKind::Recording);
    else if (wasWaiting) notifyToast ("Nothing recorded: the signal never reached the Start at level.");
}

bool Model::stopRecorderIfRateChanged()
{
    if (! recorder.rateChanged()) return false;
    const File f = recorder.stop();
    notifyRecorder();
    notifyToast ("Sampling stopped: the sample rate changed.", true);
    if (f.existsAsFile()) { recordingCut = true; loadFilesAsync ({ f }, LoadKind::Recording); }   // it says so again when it is in the library
    return true;
}

// ---------------------------------------------------------------- sessions
String Model::currentSampleName() const
{
    if (const auto* s = getSample (current.sampleId)) return fileNameOf (*s);
    return library.empty() ? String() : fileNameOf (*library.front());
}

// ---------------------------------------------------------------- the image behind the field (guide §3)
bool Model::isFieldDark() const
{
    const float mix = fieldImage.image.isValid() ? fieldImage.amount * fieldImage.cover : 0.0f;
    return background.getPerceivedBrightness() * (1.0f - mix) + fieldImage.brightness * mix < 0.5f;
}

/** Decoding and scaling are slow: on the loader's thread. Only the last request counts. */
void Model::readImage (std::function<ixi::BackImage::Picture()> read, std::function<void (ixi::BackImage::Picture)> done)
{
    WeakReference<Model> weak (this);
    const int request = ++imageRequest;
    ++imageJobs;
    loader.addJob ([weak, request, read, done]
    {
        auto packed = read();
        MessageManager::callAsync ([weak, request, done, packed]
        {
            auto* m = weak.get();
            if (m == nullptr) return;
            --m->imageJobs;
            if (request == m->imageRequest) done (packed);
        });
    });
}

/** Changes when the file does, so that a corrected score is read again. */
static String linkId (const File& f) { return f.getFullPathName() + "|" + String (f.getLastModificationTime().toMilliseconds()); }

/** The same for the copy inside an older session. */
static String copyId (const String& data) { return "i" + String::toHexString (data.hashCode64()); }

void Model::setImage (const ixi::BackImage::Picture& p)
{
    fieldImage.image = p.image;
    fieldImage.brightness = p.brightness;
    fieldImage.cover = p.cover;
    notifySettings();
}

void Model::loadFieldImage (const File& file)
{
    readImage ([file] { return ixi::BackImage::load (file); },
               [this, file] (ixi::BackImage::Picture p)
               {
                   if (! p.ok()) { notifyToast ("Could not read \"" + file.getFileName() + "\" as an image (PNG or JPG).", true); return; }
                   fieldImage.name = file.getFileName();
                   fieldImage.path = file.getFullPathName();
                   fieldImage.data = {};
                   fieldImage.id = linkId (file);
                   setImage (p);
                   notifyToast ("Background image: \"" + file.getFileName() + "\". Amount and Fit are in SETTINGS.");
               });
}

void Model::removeFieldImage()
{
    ++imageRequest;   // one still being read does not come back
    fieldImage = {};
    notifySettings();
}

var Model::imageToJson() const
{
    auto* o = new DynamicObject();
    var v (o);
    if (fieldImage.data.isEmpty()) o->setProperty ("path", fieldImage.path);
    o->setProperty ("name", fieldImage.name);
    o->setProperty ("amount", std::round (fieldImage.amount * 10000.0) / 10000.0);
    o->setProperty ("fit", fieldImage.crop ? "crop" : "stretch");
    if (fieldImage.data.isNotEmpty()) o->setProperty ("data", fieldImage.data);
    return v;
}

void Model::imageFromJson (const var& v, const File& sessionFile)
{
    ++imageRequest;
    missingImage = {};
    String name;
    const File file = ixi::SessionStore::resolveFile (v, sessionFile, name);
    const String path = v["path"].toString(), data = path.isEmpty() ? v["data"].toString() : String();
    if (! v.isObject() || (name.isEmpty() && data.isEmpty())) { fieldImage = {}; return; }

    const bool found = data.isNotEmpty() || file != File();
    const String id = data.isNotEmpty() ? copyId (data) : found ? linkId (file) : "missing|" + path + "|" + name;
    if (fieldImage.id != id) fieldImage.image = {};
    fieldImage.id = id;
    fieldImage.name = name;
    fieldImage.path = data.isEmpty() && found ? file.getFullPathName() : path;
    fieldImage.data = data;
    fieldImage.amount = (float) num (v["amount"], 0, 1, ixi::BackImage::kDefaultAmount);
    fieldImage.crop = v["fit"].toString() == "crop";
    if (! found) { missingImage = name; return; }        // the plain colour; the link stays
    if (fieldImage.image.isValid()) return;
    readImage ([data, file] { return data.isNotEmpty() ? ixi::BackImage::unpack (data) : ixi::BackImage::load (file); },
               [this, name] (ixi::BackImage::Picture p)
               {
                   if (p.ok()) setImage (p);
                   else notifyToast ("Could not read the background image \"" + name + "\".", true);
               });
}

var Model::toSessionJson() const
{
    auto r4 = [] (double v) { return std::round (v * 10000.0) / 10000.0; };
    auto root = std::make_unique<DynamicObject>();
    root->setProperty ("app", SESSION_APP_ID);
    root->setProperty ("version", SESSION_VERSION);
    root->setProperty ("savedAt", Time::getCurrentTime().toISO8601 (true));

    auto settings = std::make_unique<DynamicObject>();
    settings->setProperty ("masterVolumeDb", std::round (param ("masterVolume") * 10.0f) / 10.0f);
    settings->setProperty ("tempo", std::round (param ("tempo") * 10.0f) / 10.0f);
    settings->setProperty ("sync", param ("sync") >= 0.5f);
    settings->setProperty ("pitchMin", (int) std::lround (param ("pitchMin")));
    settings->setProperty ("pitchMax", (int) std::lround (param ("pitchMax")));
    settings->setProperty ("pitchGrid", kPitchGridIds[(int) pitchGridFromIndex ((int) std::lround (param ("pitchGrid")))]);
    settings->setProperty ("scale", kScales[clampScale ((int) std::lround (param ("scale")))].id);
    settings->setProperty ("pitchOn", param ("pitchOn") >= 0.5f);
    settings->setProperty ("panOn", param ("panOn") >= 0.5f);
    settings->setProperty ("limiter", param ("limiter") >= 0.5f);
    settings->setProperty ("background", colourToHex (background));
    settings->setProperty ("guides", guidesVisible);
    if (hasFieldImage()) settings->setProperty ("image", imageToJson());
    root->setProperty ("settings", var (settings.release()));

    // samples: the whole library (also unused ones) + those of spins waiting for theirs
    Array<var> samples;
    StringArray paths;
    auto addPath = [&] (const String& path, const String& name)
    {
        if (path.isEmpty() || paths.contains (path)) return;
        paths.add (path);
        auto o = std::make_unique<DynamicObject>();
        o->setProperty ("path", path);
        o->setProperty ("name", name);
        samples.add (var (o.release()));
    };
    for (auto& s : library) addPath (s->path, fileNameOf (*s));
    for (auto& s : spins) if (s.pending) addPath (s.pending->path, s.pending->name);
    auto indexOf = [&] (const Spin& s) -> int
    {
        if (const auto* item = getSample (s.sampleId)) return paths.indexOf (item->path);
        if (s.pending) return paths.indexOf (s.pending->path);
        return -1;
    };
    root->setProperty ("samples", samples);
    root->setProperty ("activeSample", std::max (0, indexOf (current)));

    auto spinObj = [&] (const Spin& s, bool withPlace)
    {
        auto o = std::make_unique<DynamicObject>();
        if (withPlace)
        {
            o->setProperty ("x", r4 (s.x));
            o->setProperty ("y", r4 (s.y));
        }
        o->setProperty ("squares", s.squares);
        o->setProperty ("sample", indexOf (s));
        o->setProperty ("regionStart", r4 (s.regionStart));
        o->setProperty ("regionEnd", r4 (s.regionEnd));
        o->setProperty ("volumeDb", std::round (s.gainDb * 10.0f) / 10.0f);
        o->setProperty ("turnBeats", r4 (s.beats));
        o->setProperty ("mute", s.mute);
        o->setProperty ("reverse", s.reverse);
        if (withPlace)
        {
            o->setProperty ("phase", r4 (phaseOf (s)));
            o->setProperty ("offset", s.slot >= 0 ? engine.status.offset[(size_t) s.slot].load (relaxed) : 0.0);
        }
        return var (o.release());
    };
    root->setProperty ("current", spinObj (current, false));
    Array<var> arr, sel;
    for (size_t i = 0; i < spins.size(); ++i)
    {
        arr.add (spinObj (spins[i], true));
        if (selected.count (spins[i].id)) sel.add ((int) i);
    }
    root->setProperty ("spins", arr);
    root->setProperty ("selected", sel);
    return var (root.release());
}

void Model::applySettingsJson (const var& g, const File& sessionFile, bool image)
{
    setParam ("masterVolume", (float) num (g["masterVolumeDb"], MIN_DB, MAX_DB, 0));
    setParam ("tempo", (float) num (g["tempo"], MIN_BPM, MAX_BPM, 120));
    setParam ("sync", g["sync"].isVoid() || (bool) g["sync"] ? 1.0f : 0.0f);
    int lo = (int) std::lround (num (g["pitchMin"], -36, 36, -12)), hi = (int) std::lround (num (g["pitchMax"], -36, 36, 12));
    if (lo >= hi) { lo = -12; hi = 12; }
    setParam ("pitchMin", (float) lo);
    setParam ("pitchMax", (float) hi);
    int grid = 0;
    for (int i = 0; i < kNumPitchGrids; ++i) if (g["pitchGrid"].toString() == kPitchGridIds[i]) grid = i;
    setParam ("pitchGrid", (float) grid);
    int scale = kDefaultScale;
    for (int i = 0; i < kNumScales; ++i) if (g["scale"].toString() == kScales[i].id) scale = i;
    setParam ("scale", (float) scale);
    setParam ("pitchOn", g["pitchOn"].isVoid() || (bool) g["pitchOn"] ? 1.0f : 0.0f);
    setParam ("panOn", g["panOn"].isVoid() || (bool) g["panOn"] ? 1.0f : 0.0f);
    setParam ("limiter", g["limiter"].isVoid() || (bool) g["limiter"] ? 1.0f : 0.0f);   // older sessions: on
    background = hexToColour (g["background"].toString(), DEFAULT_BACKGROUND);
    guidesVisible = g["guides"].isVoid() || (bool) g["guides"];
    if (image) imageFromJson (g["image"], sessionFile);
}

std::vector<Model::SpinRecord> Model::parseSpins (const var& arrVar, const var& samplesVar, const File& sessionFile,
                                                  Array<File>& toLoad, StringArray& missing)
{
    // sample index -> a library item, or a file to load, or missing
    std::vector<SampleRef> refs;
    if (const auto* sa = samplesVar.getArray())
        for (const auto& s : *sa)
        {
            SampleRef ref { s["name"].toString(), s["path"].toString() };
            if (ref.name.isEmpty()) ref.name = ref.path.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false);
            if (isBuiltIn (ref.path) && addBuiltInSound() != nullptr) { refs.push_back (ref); continue; }
            File f;
            if (File::isAbsolutePath (ref.path) && File (ref.path).existsAsFile()) f = File (ref.path);
            else if (sessionFile != File() && ref.name.isNotEmpty() && sessionFile.getSiblingFile (ref.name).existsAsFile())
                f = sessionFile.getSiblingFile (ref.name);   // moved together with the session file
            if (f != File()) ref.path = f.getFullPathName();
            bool loaded = false;
            for (auto& it : library) loaded |= it->path == ref.path;
            if (! loaded)
            {
                if (f != File()) { if (! toLoad.contains (f)) toLoad.add (f); }
                else if (ref.name.isNotEmpty()) missing.addIfNotAlreadyThere (ref.name);
            }
            refs.push_back (ref);
        }

    auto readSpin = [&] (const var& v, Spin& s)
    {
        s.squares = (int) num (v["squares"], 1, MAX_SQUARES, DEFAULT_SQUARES);
        s.regionStart = (float) num (v["regionStart"], 0, 1 - MIN_REGION, 0);
        s.regionEnd = (float) num (v["regionEnd"], s.regionStart + MIN_REGION, 1, 1);
        s.gainDb = (float) num (v["volumeDb"], MIN_DB, MAX_DB, DEFAULT_SPIN_DB);
        s.beats = clampBeats (num (v["turnBeats"], MIN_BEATS, MAX_BEATS, DEFAULT_TURN_BEATS));
        s.mute = (bool) v["mute"];
        s.reverse = (bool) v["reverse"];               // absent in older sessions: forwards
        s.sampleId = 0;
        s.pending.reset();
        const int idx = (int) num (v["sample"], -1, 1e6, -1);
        if (idx >= 0 && idx < (int) refs.size())
        {
            if (auto* item = findSample (refs[(size_t) idx])) s.sampleId = item->id;
            else s.pending = refs[(size_t) idx];
        }
    };

    std::vector<SpinRecord> out;
    if (const auto* arr = arrVar.getArray())
        for (const auto& v : *arr)
        {
            if ((int) out.size() >= MAX_SPINS) break;
            SpinRecord r;
            readSpin (v, r.spin);
            r.spin.x = (float) num (v["x"], 0, 1, 0.5);
            r.spin.y = (float) num (v["y"], 0, 1, 0.5);
            r.phase = num (v["phase"], 0, 1, 0);
            out.push_back (r);
        }
    return out;
}

void Model::restoreSpins (const std::vector<SpinRecord>& records, bool)
{
    // replaces every spin; the old ones fade out (Remove), the new ones turn from their saved phase
    std::set<int> all;
    for (auto& s : spins) all.insert (s.id);
    removeSpins (all);
    selected.clear();
    primaryId = -1;
    int slot = 0;
    for (const auto& r : records)
    {
        Spin s = r.spin;
        s.id = nextSpinId++;
        s.slot = slot++;
        spins.push_back (s);
        spinChanged (spins.back());
        sendCmd (Command::Create, s.slot, r.phase, 0);
    }
}

bool Model::applySessionJson (const var& data, const File& sessionFile)
{
    if (! data.isObject()) return false;
    if (data["app"].isString() && ! data["app"].toString().equalsIgnoreCase (SESSION_APP_ID)) return false;
    if (! data["spins"].isArray()) return false;
    // without the `samples` key (a preset; saved sessions always write it) the user's sounds and background image stay
    const bool keepSounds = ! data.hasProperty ("samples");
    missingImage = {};
    if (restoringState)
    {
        // the parameters come from the APVTS part of the plugin state
        const var& g = data["settings"];
        background = hexToColour (g["background"].toString(), DEFAULT_BACKGROUND);
        guidesVisible = g["guides"].isVoid() || (bool) g["guides"];
        imageFromJson (g["image"], sessionFile);
    }
    else applySettingsJson (data["settings"], sessionFile, ! keepSounds || data["settings"].hasProperty ("image"));

    Array<File> toLoad;
    StringArray missing;
    const var spinsVar = data["spins"], samplesVar = data["samples"];
    auto records = parseSpins (spinsVar, samplesVar, sessionFile, toLoad, missing);
    // the panel's current values
    {
        std::vector<SpinRecord> cur = parseSpins (Array<var> { data["current"] }, samplesVar, sessionFile, toLoad, missing);
        if (! cur.empty())
        {
            auto c = cur.front().spin;
            c.id = 0; c.slot = -1; c.x = c.y = 0.5f;
            if (keepSounds) { c.sampleId = current.sampleId; c.pending = current.pending; }
            current = c;
        }
    }
    if (keepSounds)
    {
        // spin 1 keeps the sound of the spin 1 there was, and so on; the ones without any take the current sound
        if (getSample (current.sampleId) == nullptr && ! library.empty()) current.sampleId = library.front()->id;
        for (size_t i = 0; i < records.size(); ++i)
        {
            auto& r = records[i].spin;
            for (const auto& old : spins)
                if (old.slot == (int) i) { r.sampleId = getSample (old.sampleId) != nullptr ? old.sampleId : 0; r.pending = old.pending; }
            if (r.sampleId == 0 && ! r.pending) r.sampleId = current.sampleId;
        }
    }
    lastSessionSilent = keepSounds && library.empty();
    restoreSpins (records, false);
    if (const auto* sel = data["selected"].getArray())
        for (const auto& v : *sel)
        {
            const int i = (int) num (v, -1, MAX_SPINS, -1);
            if (i >= 0 && i < (int) spins.size()) { selected.insert (spins[(size_t) i].id); primaryId = spins[(size_t) i].id; }
        }
    String activePath;
    if (const auto* sa = samplesVar.getArray())
    {
        const int a = (int) num (data["activeSample"], 0, sa->size(), 0);
        if (a < sa->size()) activePath = (*sa)[a]["path"].toString();
    }
    if (! toLoad.isEmpty()) loadFilesAsync (toLoad, LoadKind::Restore, activePath);
    notifySpins();
    notifySelection();
    notifySettings();
    String note;
    if (! toLoad.isEmpty()) note << "loading " << toLoad.size() << " sample" << (toLoad.size() == 1 ? "" : "s");
    if (! missing.isEmpty()) note << (note.isEmpty() ? "" : String::fromUTF8 (" \xc2\xb7 ")) << "missing: " << missing.joinIntoString (", ")
                                  << " (load them and the spins link automatically)";
    if (missingImage.isNotEmpty())
    {
        note << (note.isEmpty() ? "" : String::fromUTF8 (" \xc2\xb7 ")) << "background image not found: " << missingImage;
        if (restoringState) notifyToast ("Background image not found: \"" + missingImage + "\".", true);
    }
    lastSessionNote = note;
    lastSessionMisses = ! missing.isEmpty() || missingImage.isNotEmpty();
    return true;
}

String Model::selectSession (int index)
{
    lastSessionNote = {};
    lastSessionSilent = lastSessionMisses = false;
    bool preset = false;
    {
        const ScopedLock sl (store.lock);
        if (index >= 0 && index < (int) store.sessions.size()) preset = std::next (store.sessions.begin(), index)->second.preset;
    }
    String msg = store.select (index);
    if (lastSessionMisses) store.messageIsError = true;   // told by the note below
    if (preset && msg.startsWith ("Session ")) msg = "Preset " + msg.fromFirstOccurrenceOf (" ", false, false);
    if (lastSessionSilent) msg << (loadingJobs > 0 ? "" : " Load a sample to hear it.");
    if (lastSessionNote.isNotEmpty()) msg = msg.upToLastOccurrenceOf (".", false, false) + String::fromUTF8 (" \xc2\xb7 ") + lastSessionNote + ".";
    notifySessions();
    return msg;
}

void Model::newSession()
{
    std::set<int> all;
    for (auto& s : spins) all.insert (s.id);
    removeSpins (all);
    selected.clear();
    primaryId = -1;
    lastSessionSilent = false;
    const int keepSample = current.sampleId;
    current = Spin {};
    current.sampleId = keepSample;
    for (const auto& d : PARAMS) if (auto* p = apvts.getParameter (d.id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    background = DEFAULT_BACKGROUND;
    removeFieldImage();
    guidesVisible = true;
    paused = false;
    {
        const ScopedLock sl (store.lock);
        store.selected = {};
    }
    notifySpins();
    notifySelection();
    notifySettings();
    notifySessions();
    notifyToast ("New session: no spins, default settings (samples kept).");
}

void Model::resetToDefault()
{
    for (const auto& d : PARAMS) if (auto* p = apvts.getParameter (d.id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    background = DEFAULT_BACKGROUND;
    removeFieldImage();
    guidesVisible = true;
    notifySettings();
    notifySpins();
    notifyToast ("Reset to default: every setting (spins, samples and sessions kept).");
}

// ---------------------------------------------------------------- plugin state
ValueTree Model::toValueTree() const
{
    ValueTree v ("MODEL");
    v.setProperty ("recSource", kRecSourceIds[(int) recSource()], nullptr);
    v.setProperty ("recThreshold", recThresholdDb(), nullptr);
    for (int i = 0; i < kNumRecSources; ++i)
        v.setProperty (String ("recGain_") + kRecSourceIds[i], recorder.gainDb[i].load(), nullptr);
    v.setProperty ("session", JSON::toString (toSessionJson(), true), nullptr);
    for (int i = 0; i < kNumFoldCards; ++i) v.setProperty (kFoldIds[i], cardOpen[(size_t) i], nullptr);
    store.toState (v);
    return v;
}

void Model::fromValueTree (const ValueTree& v)
{
    if (! v.hasType ("MODEL")) return;
    if (! isRecorderActive())
    {
        const String id = v.getProperty ("recSource", kRecSourceIds[(int) RecSource::Input12]).toString();
        for (int i = 0; i < kNumRecSources; ++i) if (id == kRecSourceIds[i]) recorder.source = i;
    }
    recorder.thresholdDb = jlimit (kRecThresholdOff, 0.0f, (float) (double) v.getProperty ("recThreshold", kRecThresholdOff));
    for (int i = 0; i < kNumRecSources; ++i)
        recorder.gainDb[i] = jlimit (kRecGainMin, kRecGainMax,
                                     (float) (double) v.getProperty (String ("recGain_") + kRecSourceIds[i], kRecGainDefaults[i]));
    for (int i = 0; i < kNumFoldCards; ++i) cardOpen[(size_t) i] = (bool) v.getProperty (kFoldIds[i], kFoldDefaults[i]);
    notifySettings();
    notifyRecorder();
    store.fromState (v);
    const var data = JSON::parse (v.getProperty ("session").toString());
    // a trial build of 24 Dec 2026 kept the copies of the images apart, by id
    auto giveCopy = [&v] (const var& session)
    {
        const var image = session["settings"]["image"];
        const auto copy = v.getChildWithProperty ("id", image["id"]);
        if (auto* o = image.getDynamicObject(); o != nullptr && copy.hasType ("IMAGE")) o->setProperty ("data", copy["data"]);
    };
    if (v.getChildWithName ("IMAGE").isValid())
    {
        giveCopy (data);
        const ScopedLock sl (store.lock);
        for (auto& [key, e] : store.sessions) giveCopy (e.data);
    }
    notifySessions();
    if (data.isObject() && data["spins"].isArray())
    {
        // the sound inside the app is only for the first start: a state without it (deleted, or older) does not get it
        bool hasBuiltIn = false;
        if (const auto* sa = data["samples"].getArray()) for (const auto& e : *sa) hasBuiltIn |= isBuiltIn (e["path"].toString());
        if (! hasBuiltIn)
            for (auto& it : library)
                if (isBuiltIn (it->path)) { removeSample (it->id); listeners.call ([] (Listener& l) { l.libraryChanged(); }); break; }
        restoringState = true;
        applySessionJson (data, {});
        restoringState = false;
        // a DAW project: each spin keeps its place in the song (used once the host position is followed)
        if (const auto* arr = data["spins"].getArray())
            for (size_t i = 0; i < spins.size() && (int) i < arr->size(); ++i)
            {
                const var& sv = (*arr)[(int) i];
                if (! (sv["offset"].isDouble() || sv["offset"].isInt())) continue;
                Command c;
                c.type = Command::Create; c.slot = spins[i].slot;
                c.value = num (sv["phase"], 0, 1, 0);
                c.flag = Command::HasOffset;
                c.value2 = (double) sv["offset"];
                engine.pushCommand (c);
            }
    }
}

} // namespace spindrum
