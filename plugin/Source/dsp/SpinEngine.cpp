// SpinDrum — sound engine (see SpinEngine.h). SPDX-License-Identifier: GPL-3.0-or-later
#include "SpinEngine.h"

#include <algorithm>
#include <cmath>

namespace spindrum
{

namespace
{
constexpr double HALF_PI = 1.57079632679489661923;
constexpr auto relaxed = std::memory_order_relaxed;

inline float clamp1 (float x) noexcept { return x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x); }

// 4-point cubic Hermite interpolation, indices clamped to the sample (same as Lauki)
inline float hermite (const float* s, int len, double pos) noexcept
{
    const double fl = std::floor (pos);
    const int i = (int) fl;
    const float f = (float) (pos - fl);
    const int last = len - 1;
    auto at = [s, last] (int k) noexcept { return s[k < 0 ? 0 : (k > last ? last : k)]; };
    const float x0 = at (i - 1), x1 = at (i), x2 = at (i + 1), x3 = at (i + 2);
    const float c1 = 0.5f * (x2 - x0);
    const float c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
    const float c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
    return ((c3 * f + c2) * f + c1) * f + x1;
}

// Pan law of Web Audio's StereoPannerNode, as Lauki: L = m0·inL + m1·inR, R = m2·inL + m3·inR
inline void panMatrix (float x, bool stereo, float* m) noexcept
{
    x = clamp1 (x);
    if (! stereo)
    {
        const double th = (x + 1.0) * 0.5 * HALF_PI;
        m[0] = (float) std::cos (th); m[1] = 0; m[2] = 0; m[3] = (float) std::sin (th);
    }
    else if (x <= 0)
    {
        const double th = (x + 1.0) * HALF_PI;
        m[0] = 1; m[1] = (float) std::cos (th); m[2] = 0; m[3] = (float) std::sin (th);
    }
    else
    {
        const double th = x * HALF_PI;
        m[0] = (float) std::cos (th); m[1] = 0; m[2] = (float) std::sin (th); m[3] = 1;
    }
}

// exact comparison on purpose (a value changed at all), without -Wfloat-equal
inline bool differs (double a, double b) noexcept { return a < b || a > b; }

inline int64_t floorToInt64 (double v) noexcept { return (int64_t) std::floor (v); }

// Index of the square at turn position u. The tiny epsilon absorbs rounding in host song positions
// (ppq built by adding block lengths), so a square that falls exactly on a beat sounds on that sample.
constexpr double SQUARE_EPS = 1.0e-9;
inline int64_t squareIndex (int N, double u) noexcept { return floorToInt64 ((double) N * u + SQUARE_EPS); }
inline double beatIndex (double beat) noexcept { return std::floor (beat + SQUARE_EPS); }
} // namespace

float dbToGain (float db) noexcept { return db <= MIN_DB ? 0.0f : std::pow (10.0f, db / 20.0f); }

// ------------------------------------------------------------------ SPSC queue
bool CommandQueue::push (const Command& c) noexcept
{
    const auto h = head.load (relaxed);
    if (h - tail.load (std::memory_order_acquire) >= SIZE) return false;
    buf[h % SIZE] = c;
    head.store (h + 1, std::memory_order_release);
    return true;
}

bool CommandQueue::pop (Command& c) noexcept
{
    const auto t = tail.load (relaxed);
    if (t == head.load (std::memory_order_acquire)) return false;
    c = buf[t % SIZE];
    tail.store (t + 1, std::memory_order_release);
    return true;
}

// ------------------------------------------------------------------ engine
SpinEngine::SpinEngine()
{
    for (int s = 0; s < MAX_SPINS; ++s)
    {
        spins.used[(size_t) s].store (0, relaxed);
        spins.squares[(size_t) s].store (4, relaxed);
        spins.sample[(size_t) s].store (-1, relaxed);
        spins.x[(size_t) s].store (0.5f, relaxed);
        spins.y[(size_t) s].store (0.5f, relaxed);
        spins.regionStart[(size_t) s].store (0.0f, relaxed);
        spins.regionEnd[(size_t) s].store (1.0f, relaxed);
        spins.gainDb[(size_t) s].store (-6.0f, relaxed);
        spins.beats[(size_t) s].store (4.0f, relaxed);
        spins.mute[(size_t) s].store (0, relaxed);
        spins.hold[(size_t) s].store (0, relaxed);
        spins.reverse[(size_t) s].store (0, relaxed);
        status.phase[(size_t) s].store (0.0f, relaxed);
    }
    for (auto& p : samples) p.store (nullptr, relaxed);
    prepare (44100.0);
}

void SpinEngine::prepare (double sampleRate) noexcept
{
    sr = sampleRate > 0 ? sampleRate : 44100.0;
    attStep = (float) (1.0 / std::max (1.0, ATTACK_S * sr));
    endFadeN = std::max (1.0, END_FADE_S * sr);
    kMaster = (float) (1.0 - std::exp (-1.0 / (TAU_MASTER * sr)));
    reset();
}

void SpinEngine::reset() noexcept
{
    vOn.fill (0);
    vRel.fill (0);
    vData.fill (nullptr);
    status.voices.store (0, relaxed);
    status.retiredRefs.store (0, relaxed);
}

double SpinEngine::pitchFor (float y, const Params& p) noexcept
{
    if (! p.pitchOn) return 0.0;                                   // pitch off: the sample as it is (fixes §6.2)
    const double lo = p.pitchMin, hi = std::max ((double) p.pitchMax, lo + 1.0);
    const double st = lo + (double) std::clamp (y, 0.0f, 1.0f) * (hi - lo);
    return quantisePitch (p.pitchGrid, p.scale, st, lo, hi);
}

double SpinEngine::beatsOf (int slot) const noexcept
{
    const double b = spins.beats[(size_t) slot].load (relaxed);
    return std::isfinite (b) ? std::clamp (b, MIN_BEATS, MAX_BEATS) : 4.0;
}

int SpinEngine::squaresOf (int slot) const noexcept
{
    return std::clamp ((int) spins.squares[(size_t) slot].load (relaxed), 1, MAX_SQUARES);
}

void SpinEngine::handle (const Command& c, double beatNow) noexcept
{
    if (c.slot < 0 || c.slot >= MAX_SPINS) return;
    auto& s = st[(size_t) c.slot];
    switch (c.type)
    {
        case Command::Create:
        case Command::SetPhase:
        {
            const double B = beatsOf (c.slot);
            const int N = squaresOf (c.slot);
            const double ph = std::isfinite (c.value) ? c.value - std::floor (c.value) : 0.0;
            if (c.type == Command::Create)
            {
                s = SpinState {};
                s.active = true;
                s.created = true;
                s.zeroHit = (c.flag & Command::PlayNow) != 0;
                s.muted = spins.mute[(size_t) c.slot].load (relaxed) != 0;
                s.hasSavedOffset = (c.flag & Command::HasOffset) != 0 && std::isfinite (c.value2);
                s.savedOffset = s.hasSavedOffset ? c.value2 : 0.0;
            }
            else s.hasSavedOffset = false;
            s.u = ph;
            s.offset = beatNow / B - ph;
            s.count = squareIndex (N, ph);
            s.lastBeats = B;
            s.lastN = N;
            if (s.hasSavedOffset && lastSynced) useSavedOffset (s, beatNow, B, N);
            break;
        }
        case Command::Remove:
            releaseSpin (c.slot, STOP_S);
            s = SpinState {};
            status.restartPending[(size_t) c.slot].store (0, relaxed);
            break;
        case Command::Restart:       s.restart = s.active; s.hasSavedOffset = false; break;
        case Command::CancelRestart: s.restart = false; break;
        case Command::StopSounds:    releaseSpin (c.slot, STOP_S); break;
    }
}

void SpinEngine::useSavedOffset (SpinState& s, double beat, double B, int N) noexcept
{
    s.hasSavedOffset = false;
    s.offset = s.savedOffset;
    s.u = beat / B - s.offset;
    s.count = squareIndex (N, s.u);
}

void SpinEngine::releaseVoice (int v, double seconds) noexcept
{
    const auto i = (size_t) v;
    if (! vOn[i]) return;
    const float step = (float) (1.0 / std::max (1.0, seconds * sr));
    if (vRel[i]) { vRelStep[i] = std::max (vRelStep[i], step); return; }   // already fading: never slower
    vRel[i] = 1;
    vRelGain[i] = 1.0f;
    vRelStep[i] = step;
}

void SpinEngine::releaseSpin (int slot, double seconds) noexcept
{
    for (int v = 0; v < VOICE_SLOTS; ++v)
        if (vOn[(size_t) v] && vSlot[(size_t) v] == slot) releaseVoice (v, seconds);
}

int SpinEngine::allocVoice() noexcept
{
    // more than MAX_VOICES at full level: the oldest one fades out (the original dropped the new hit)
    int full = 0, oldest = -1;
    for (int v = 0; v < VOICE_SLOTS; ++v)
        if (vOn[(size_t) v] && ! vRel[(size_t) v])
        {
            ++full;
            if (oldest < 0 || vAge[(size_t) v] < vAge[(size_t) oldest]) oldest = v;
        }
    if (full >= MAX_VOICES && oldest >= 0) releaseVoice (oldest, STEAL_S);

    for (int v = 0; v < VOICE_SLOTS; ++v)
        if (! vOn[(size_t) v]) return v;
    // every slot busy (only fading voices left over): reuse the oldest fading one
    int victim = 0;
    for (int v = 1; v < VOICE_SLOTS; ++v)
        if (vAge[(size_t) v] < vAge[(size_t) victim]) victim = v;
    return victim;
}

void SpinEngine::hit (int slot, int square, const Params& p, int64_t frame) noexcept
{
    status.hitCount[(size_t) slot].fetch_add (1, relaxed);
    {
        const uint32_t h = status.hitHead.load (relaxed);
        status.hits[h % Status::RING] = { slot, square, frame };
        status.hitHead.store (h + 1, std::memory_order_release);
    }

    const int sid = spins.sample[(size_t) slot].load (relaxed);
    if (sid < 0 || sid >= MAX_SAMPLES) return;
    const SampleData* d = samples[(size_t) sid].load (std::memory_order_acquire);
    if (d == nullptr || d->retired.load (relaxed) || d->len < 2) return;
    const float gain = dbToGain (spins.gainDb[(size_t) slot].load (relaxed));
    if (gain <= 0.0f) return;

    double a = std::clamp ((double) spins.regionStart[(size_t) slot].load (relaxed), 0.0, 1.0) * (d->len - 1);
    double b = std::clamp ((double) spins.regionEnd[(size_t) slot].load (relaxed), 0.0, 1.0) * (d->len - 1);
    if (b < a) std::swap (a, b);
    if (b - a < 2.0) return;

    const double semis = pitchFor (spins.y[(size_t) slot].load (relaxed), p);
    const float pan = p.panOn ? clamp1 (spins.x[(size_t) slot].load (relaxed) * 2.0f - 1.0f) : 0.0f;

    const int v = allocVoice();
    const auto i = (size_t) v;
    vOn[i] = 1; vRel[i] = 0;
    vSlot[i] = slot;
    vData[i] = d;
    vStereo[i] = d->stereo ? 1 : 0;
    // reversed: from the end of the region to its start, at a negative rate (the same fades and length)
    const bool rev = spins.reverse[(size_t) slot].load (relaxed) != 0;
    vPos[i] = rev ? b : a;
    vEnd[i] = rev ? a : b;
    vRate[i] = (rev ? -1.0 : 1.0) * std::exp2 (semis / 12.0) * d->sr / sr;
    vGain[i] = gain;
    vAtt[i] = 0.0f;
    vRelGain[i] = 1.0f; vRelStep[i] = 0.0f;
    vAge[i] = ++ageCounter;
    panMatrix (pan, d->stereo, &vM[i * 4]);
}

void SpinEngine::renderVoices (float* outL, float* outR, int n) noexcept
{
    for (int v = 0; v < VOICE_SLOTS; ++v)
    {
        const auto i = (size_t) v;
        if (! vOn[i]) continue;
        const SampleData* d = vData[i];
        const float* s0 = d->c0.data();
        const float* s1 = d->stereo ? d->c1.data() : s0;
        const int len = d->len;
        const float* m = &vM[i * 4];
        double pos = vPos[i];
        const double end = vEnd[i], rate = vRate[i];
        float att = vAtt[i], rel = vRelGain[i];
        const float relStep = vRelStep[i];
        const bool releasing = vRel[i] != 0;
        const float g = vGain[i];
        int k = 0;
        for (; k < n; ++k)
        {
            if (rate > 0.0 ? pos >= end : pos <= end) { vOn[i] = 0; break; }
            if (releasing)
            {
                rel -= relStep;
                if (rel <= 0.0f) { vOn[i] = 0; break; }
            }
            if (att < 1.0f) att = std::min (1.0f, att + attStep);
            const double left = (end - pos) / rate;                    // output samples to the end of the region
            const float endEnv = left < endFadeN ? (float) (left / endFadeN) : 1.0f;
            const float env = g * att * endEnv * (releasing ? rel : 1.0f);
            const float a = hermite (s0, len, pos);
            const float b = d->stereo ? hermite (s1, len, pos) : a;
            outL[k] += env * (m[0] * a + m[1] * b);
            outR[k] += env * (m[2] * a + m[3] * b);
            pos += rate;
        }
        vPos[i] = pos; vAtt[i] = att; vRelGain[i] = rel;
        if (! vOn[i]) { vRel[i] = 0; vData[i] = nullptr; }
    }
}

/** A host can send a value that is not a number. In the volume's glide it would stay for ever, so it takes the default instead. */
static Params withNumbers (Params p) noexcept
{
    const Params d;
    auto fix = [] (float& v, float def) { if (! std::isfinite (v)) v = def; };
    fix (p.masterDb, d.masterDb);
    fix (p.pitchMin, d.pitchMin);
    fix (p.pitchMax, d.pitchMax);
    return p;
}

void SpinEngine::process (float* outL, float* outR, int n, const Params& given) noexcept
{
    const Params p = withNumbers (given);
    for (int k = 0; k < n; ++k) { outL[k] = 0.0f; outR[k] = 0.0f; }
    if (n <= 0) return;

    const double bpm = std::isfinite (p.bpm) ? std::clamp (p.bpm, MIN_BPM, MAX_BPM) : 120.0;
    const double bps = bpm / 60.0 / sr;                            // beats per sample
    const bool synced = p.sync && p.hostPlaying && p.hostHasPosition && std::isfinite (p.hostPpq);

    // The internal clock counts frames from an anchor (re-anchored when the tempo changes or the host stops),
    // so the beats of the frames do not depend on the block size.
    double beat0;
    bool jump = ! primed;
    if (synced)
    {
        beat0 = p.hostPpq;
        if (! lastSynced || std::abs (beat0 - (lastBeat + bps)) > 0.05) jump = true;   // start, seek, loop
    }
    else
    {
        if (! primed) { freeAnchorBeat = 0.0; freeAnchorFrame = frameCounter; freeBps = bps; }
        else if (lastSynced || differs (bps, freeBps))                      // go on from where the clock was
        {
            freeAnchorBeat = lastBeat + (lastSynced ? lastBps : freeBps);
            freeAnchorFrame = frameCounter;
            freeBps = bps;
        }
        beat0 = freeAnchorBeat + (double) (frameCounter - freeAnchorFrame) * bps;
    }

    Command c;
    while (queue.pop (c)) handle (c, beat0);
    // stopped: what sounds fades out. Here, not with a command, so that no hit of the block before escapes it
    if (p.paused) for (int v = 0; v < VOICE_SLOTS; ++v) releaseVoice (v, STOP_S);

    // Hits sound from the sample where they happen: voices started in this block are rendered from there.
    // The block is cut at every hit so that a voice never starts early.
    int done = 0;
    double prevBeat = lastBeat;
    for (int k = 0; k < n; ++k)
    {
        const double beat = synced ? beat0 + k * bps
                                   : freeAnchorBeat + (double) (frameCounter + k - freeAnchorFrame) * bps;
        const bool firstOfJump = jump && k == 0;
        const bool crossedBeat = ! firstOfJump && beatIndex (beat) > beatIndex (prevBeat);
        bool any = false;

        for (int slot = 0; slot < MAX_SPINS; ++slot)
        {
            auto& s = st[(size_t) slot];
            if (! s.active) continue;
            if (spins.used[(size_t) slot].load (relaxed) == 0) { s.active = false; continue; }

            const bool held = p.paused || spins.hold[(size_t) slot].load (relaxed) != 0;
            const bool muted = spins.mute[(size_t) slot].load (relaxed) != 0;
            if (muted && ! s.muted) releaseSpin (slot, MUTE_S);
            s.muted = muted;

            const double B = beatsOf (slot);
            const int N = squaresOf (slot);
            if (differs (B, s.lastBeats)) { s.offset = beat / B - s.u; s.lastBeats = B; s.hasSavedOffset = false; }   // keeps the angle
            if (N != s.lastN) { s.lastN = N; s.count = squareIndex (N, s.u); } // next square ahead

            if (s.restart && crossedBeat)                                                // Q: on the next beat
            {
                const double b0 = beatIndex (beat);
                s.restart = false;
                s.offset = b0 / B;
                s.u = (beat - b0) / B;
                s.count = squareIndex (N, s.u);
                s.zeroHit = true;
            }

            if (held || firstOfJump)
            {
                if (held) { s.offset = beat / B - s.u; s.hasSavedOffset = false; }   // frozen
                else
                {
                    if (s.hasSavedOffset && synced) useSavedOffset (s, beat, B, N); // its place in the song
                    else { s.u = beat / B - s.offset; s.count = squareIndex (N, s.u); }   // to its place
                    // The host starts (or loops, or seeks) right on a square: that hit sounds now, as it would
                    // have if the song had been playing before (play from bar 1, a loop starting on a beat).
                    // Anywhere else the spin is placed silently. A spin created in this block follows its own
                    // phase and play-now flag instead.
                    const double stepSquares = (double) N * bps / B;      // squares passed in one sample
                    if (synced && ! s.created && ! s.zeroHit && ! muted && (double) N * s.u - (double) s.count < stepSquares)
                    {
                        if (k > done) { renderVoices (outL + done, outR + done, k - done); done = k; }
                        hit (slot, (int) (((s.count % N) + N) % N), p, frameCounter + k);
                        any = true;
                    }
                }
            }
            else
            {
                const double u = beat / B - s.offset;
                const int64_t cnt = squareIndex (N, u);
                if (cnt > s.count)
                {
                    if (k > done) { renderVoices (outL + done, outR + done, k - done); done = k; }
                    if (! muted) { hit (slot, (int) (((cnt % N) + N) % N), p, frameCounter + k); any = true; }
                }
                s.u = u;
                s.count = cnt;
            }
            s.created = false;
            if (s.zeroHit && ! held)
            {
                s.zeroHit = false;
                if (! muted)
                {
                    if (k > done) { renderVoices (outL + done, outR + done, k - done); done = k; }
                    hit (slot, (int) (((s.count % N) + N) % N), p, frameCounter + k);
                    any = true;
                }
            }
        }
        (void) any;
        prevBeat = beat;
    }
    if (done < n) renderVoices (outL + done, outR + done, n - done);

    lastBeat = synced ? beat0 + (n - 1) * bps
                      : freeAnchorBeat + (double) (frameCounter + n - 1 - freeAnchorFrame) * bps;
    lastBps = bps;
    lastSynced = synced;
    primed = true;
    frameCounter += n;

    // master volume (smoothed)
    const float target = dbToGain (std::clamp (p.masterDb, MIN_DB, MAX_DB));
    if (mGainSettled && ! (target < mGain || target > mGain))   // settled: one plain gain for the block
        for (int k = 0; k < n; ++k) { outL[k] *= target; outR[k] *= target; }
    else
    {
        for (int k = 0; k < n; ++k) { mGain += kMaster * (target - mGain); outL[k] *= mGain; outR[k] *= mGain; }
        // the one-pole stalls short of the target in float (the step drops below the last bit): snap the last
        // 0.01 % (an inaudible step), so it really settles
        mGainSettled = std::abs (target - mGain) <= 1.0e-4f * std::max (target, 1.0e-3f);
        if (mGainSettled) mGain = target;
    }

    int voices = 0, retired = 0;
    for (int v = 0; v < VOICE_SLOTS; ++v)
    {
        if (! vOn[(size_t) v]) continue;
        if (! vRel[(size_t) v]) ++voices;
        if (vData[(size_t) v] != nullptr && vData[(size_t) v]->retired.load (relaxed)) ++retired;
    }
    status.voices.store (voices, relaxed);
    status.retiredRefs.store (retired, std::memory_order_release);
    for (int slot = 0; slot < MAX_SPINS; ++slot)
    {
        const auto& s = st[(size_t) slot];
        status.phase[(size_t) slot].store (s.active ? (float) (s.u - std::floor (s.u)) : 0.0f, relaxed);
        status.restartPending[(size_t) slot].store (s.restart ? 1 : 0, relaxed);
        status.offset[(size_t) slot].store (s.hasSavedOffset ? s.savedOffset : s.offset, relaxed);
    }
    status.beat.store (lastBeat, relaxed);
    status.bpm.store (bpm, relaxed);
    status.synced.store (synced ? 1 : 0, relaxed);
    status.frames.store (frameCounter, std::memory_order_release);
}

void SpinEngine::meter (const float* L, const float* R, int n) noexcept
{
    float pkL = 0, pkR = 0;
    for (int k = 0; k < n; ++k) { pkL = std::max (pkL, std::abs (L[k])); if (R != nullptr) pkR = std::max (pkR, std::abs (R[k])); }
    if (R == nullptr) pkR = pkL;
    if (pkL > status.peakL.load (relaxed)) status.peakL.store (pkL, relaxed);
    if (pkR > status.peakR.load (relaxed)) status.peakR.store (pkR, relaxed);
}

} // namespace spindrum
