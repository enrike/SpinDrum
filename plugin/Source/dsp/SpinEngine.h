// SpinDrum — sound engine. SPDX-License-Identifier: GPL-3.0-or-later
//
// Up to 10 spins turn clockwise; a spin with N squares plays its sample each time one of them passes
// 12 o'clock, i.e. when its phase (turns, 0..1) crosses k/N (docs/ORIGINAL.md §3.1, docs/DESIGN.md §2-3).
// Everything that sounds runs here, on the audio thread: hits are sample-accurate and the spins keep
// turning with the editor closed and when a host renders offline.
//
// Does not depend on JUCE: it is tested with a plain executable (plugin/tests/engine_tests.cpp).
//
// Time. A beat clock runs at the tempo: the host's position (ppq) while Sync is on and the host is playing,
// otherwise an internal clock that goes on from where the host left it. Each spin's unwrapped position in
// turns is   u = beat / beatsPerTurn - offset.   The offset only changes when the spin is created, restarted
// (Q: on the next beat), held (Hold, E, pause), or when its turn length changes (kept continuous). So with
// Sync, playing a song from the same place always gives the same hits, also when rendering offline. A jump of
// the host position (start, seek, loop) moves the spins to their place for that position without playing
// the hits in between.
//
// Threads:
//  - audio thread: prepare(), process(), reset(). Never allocates, locks or frees memory.
//  - message thread: writes the spin table and the sample table (atomics), sends commands through an
//    SPSC queue, and reads the published Status (atomics, SPSC ring of hits).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "../ixi/snippets/PitchGrid.h"

namespace spindrum
{
// the pitch grid and its scales are the guide's (the same file in every ixi app)
using ixi::PitchGrid;
using ixi::kNumPitchGrids;
using ixi::kPitchGridIds;
using ixi::kPitchGridNames;
using ixi::kScales;
using ixi::kNumScales;
using ixi::kDefaultScale;
using ixi::pitchGridFromIndex;
using ixi::clampScale;
using ixi::forEachScaleNote;
using ixi::harmonicSemitones;
using ixi::harmonicCount;
using ixi::pitchLabelStepCents;
using ixi::quantisePitch;


constexpr int MAX_SPINS = 10;        // as the original (decision 2)
constexpr int MAX_SQUARES = 10;      // shapes 1..10
constexpr int MAX_SAMPLES = 512;     // sample library slots
constexpr int MAX_VOICES = 32;       // voices that may sound at full level; more steal the oldest
constexpr int VOICE_SLOTS = 48;      // room for the stolen voices while they fade out

constexpr double ATTACK_S = 0.002;   // fade-in of every hit
constexpr double END_FADE_S = 0.002; // fade at the end of the region
constexpr double STEAL_S = 0.005;    // a stolen voice fades out in 5 ms
constexpr double MUTE_S = 0.020;     // muting a spin fades its sounding hits out in 20 ms
constexpr double STOP_S = 0.030;     // stop / delete: 30 ms fade-out (ixi-juce-guide §6)
constexpr double TAU_MASTER = 0.015; // master volume smoothing

constexpr float MIN_DB = -60.0f, MAX_DB = 6.0f;   // volumes in dB, as the other apps; MIN_DB = silence
constexpr double MIN_BEATS = 0.25, MAX_BEATS = 64.0;
constexpr double MIN_BPM = 20.0, MAX_BPM = 300.0;

float dbToGain (float db) noexcept;

/** Immutable sample. The model creates it and frees it on the message thread once no voice uses it. */
struct SampleData
{
    std::vector<float> c0, c1;   // empty c1 = mono
    int len = 0;
    double sr = 44100.0;
    bool stereo = false;
    std::atomic<bool> retired { false };   // set when deleted; freed when status.retiredRefs is 0
};

/** Spin table: written by the message thread, read by the audio thread. */
struct SpinTable
{
    std::array<std::atomic<uint8_t>, MAX_SPINS> used {};
    std::array<std::atomic<int32_t>, MAX_SPINS> squares {};    // N, 1..10
    std::array<std::atomic<int32_t>, MAX_SPINS> sample {};     // index in the sample table, -1 = none
    std::array<std::atomic<float>, MAX_SPINS> x {}, y {};      // 0..1: left -> right (pan), bottom -> top (pitch)
    std::array<std::atomic<float>, MAX_SPINS> regionStart {}, regionEnd {};   // 0..1 of the sample
    std::array<std::atomic<float>, MAX_SPINS> gainDb {};
    std::array<std::atomic<float>, MAX_SPINS> beats {};        // length of a turn in beats
    std::array<std::atomic<uint8_t>, MAX_SPINS> mute {}, hold {};
    std::array<std::atomic<uint8_t>, MAX_SPINS> reverse {};    // the region plays from its end to its start
};

struct Params
{
    float masterDb = 0.0f;
    float pitchMin = -12.0f, pitchMax = 12.0f;
    PitchGrid pitchGrid = PitchGrid::Off;
    int scale = kDefaultScale;
    bool pitchOn = true, panOn = true;
    double bpm = 120.0;
    bool sync = true;              // follow the host position while it plays
    bool paused = false;           // stopped (Play / Stop, Space): every spin held, and what sounds fades out
    bool hostPlaying = false;      // host transport (plugins); false in the Standalone
    bool hostHasPosition = false;  // hostPpq is valid
    double hostPpq = 0.0;          // host position at the start of the block, in beats
};

struct Command
{
    enum Type : int32_t { Create, Remove, Restart, CancelRestart, StopSounds, SetPhase };
    Type type = Create;
    int32_t slot = -1;
    double value = 0.0;            // Create / SetPhase: phase 0..1
    int32_t flag = 0;              // Create: PlayNow, HasOffset
    double value2 = 0.0;           // Create with HasOffset: the saved offset (turns), see SpinState::savedOffset
    enum Flags : int32_t { PlayNow = 1, HasOffset = 2 };
};

/** Lock-free single-producer single-consumer queue (message thread -> audio thread). */
class CommandQueue
{
public:
    bool push (const Command& c) noexcept;
    bool pop (Command& c) noexcept;
private:
    static constexpr uint32_t SIZE = 1024;
    std::array<Command, SIZE> buf {};
    std::atomic<uint32_t> head { 0 }, tail { 0 };
};

struct HitEvent { int32_t slot; int32_t square; int64_t frame; };

/** Published by the audio thread at the end of every block. */
struct Status
{
    std::array<std::atomic<float>, MAX_SPINS> phase {};          // 0..1, turns (clockwise from 12 o'clock)
    std::array<std::atomic<uint32_t>, MAX_SPINS> hitCount {};    // +1 on every hit (UI flash)
    std::array<std::atomic<uint8_t>, MAX_SPINS> restartPending {};
    std::array<std::atomic<double>, MAX_SPINS> offset {};         // u = beat / B - offset (saved in the state)
    std::atomic<int32_t> voices { 0 };                           // voices sounding (top bar meter)
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };           // max since the last read (what goes out, see meter)
    std::atomic<int32_t> retiredRefs { 0 };                      // voices still using retired samples
    std::atomic<double> beat { 0.0 };                            // beat clock at the end of the block
    std::atomic<double> bpm { 120.0 };                           // tempo in use (host's or own)
    std::atomic<uint8_t> synced { 0 };                           // following the host position now
    std::atomic<int64_t> frames { 0 };                           // frames processed since prepare()
    // every hit, for the tests and the UI (SPSC ring; the oldest are overwritten if nobody reads)
    static constexpr uint32_t RING = 256;
    std::array<HitEvent, RING> hits {};
    std::atomic<uint32_t> hitHead { 0 };
};

class SpinEngine
{
public:
    SpinEngine();

    // --- message thread ---
    SpinTable spins;
    std::array<std::atomic<const SampleData*>, MAX_SAMPLES> samples {};
    Status status;
    bool pushCommand (const Command& c) noexcept { return queue.push (c); }

    // --- audio thread ---
    void prepare (double sampleRate) noexcept;
    void process (float* outL, float* outR, int n, const Params& p) noexcept;
    /** The L/R meters: call it with what goes out, after the limiter. R = nullptr: mono. */
    void meter (const float* L, const float* R, int n) noexcept;
    void reset() noexcept;                       // cuts every voice (no fade)

    /** The pitch (semitones) a spin at height y (0..1) plays with these parameters. Shared with the UI. */
    static double pitchFor (float y, const Params& p) noexcept;

private:
    struct SpinState
    {
        bool active = false;
        double offset = 0.0;     // u = beat / B - offset
        double u = 0.0;          // unwrapped turns at the last processed sample
        int64_t count = 0;       // floor (N * u) at the last processed sample
        double lastBeats = 4.0;
        int lastN = 1;
        bool zeroHit = false;    // play square 0 now (new spin, restart), or when no longer held
        bool restart = false;    // restart on the next beat
        bool muted = false;
        bool created = false;    // created in this block: placed by its own phase, not by a host start
        // A spin restored from a DAW project keeps its place in the song: its saved offset is used as soon as
        // the host position is followed (at once if it already is), so the project plays the same hits.
        bool hasSavedOffset = false;
        double savedOffset = 0.0;
    };

    void handle (const Command& c, double beatNow) noexcept;
    void hit (int slot, int square, const Params& p, int64_t frame) noexcept;
    void useSavedOffset (SpinState& s, double beat, double B, int N) noexcept;
    void releaseVoice (int v, double seconds) noexcept;
    void releaseSpin (int slot, double seconds) noexcept;
    int allocVoice() noexcept;
    void renderVoices (float* outL, float* outR, int n) noexcept;
    double beatsOf (int slot) const noexcept;
    int squaresOf (int slot) const noexcept;

    CommandQueue queue;
    std::array<SpinState, MAX_SPINS> st {};

    // voices (struct of arrays)
    std::array<uint8_t, VOICE_SLOTS> vOn {}, vRel {}, vStereo {};
    std::array<int32_t, VOICE_SLOTS> vSlot {};
    std::array<const SampleData*, VOICE_SLOTS> vData {};
    std::array<double, VOICE_SLOTS> vPos {}, vEnd {}, vRate {}, vAge {};
    std::array<float, VOICE_SLOTS> vGain {}, vAtt {}, vRelGain {}, vRelStep {};
    std::array<float, VOICE_SLOTS * 4> vM {};
    double ageCounter = 0;

    double sr = 44100.0;
    float attStep = 0, kMaster = 0, mGain = 1.0f;
    bool mGainSettled = false;   // mGain has reached its target exactly
    double endFadeN = 88;
    double freeAnchorBeat = 0.0; // internal clock: beat at freeAnchorFrame, freeBps beats per frame
    int64_t freeAnchorFrame = 0;
    double freeBps = 0.0, lastBps = 0.0;
    double lastBeat = 0.0;       // beat at the last processed sample
    bool lastSynced = false, primed = false;
    int64_t frameCounter = 0;
};

} // namespace spindrum
