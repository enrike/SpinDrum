// SpinDrum — engine tests (no JUCE). Usage: spindrum_engine_tests <sampleRate>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dsp/SpinEngine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace spindrum;

namespace
{
int failures = 0, checks = 0;
double SR = 44100.0;

void check (bool ok, const std::string& what)
{
    ++checks;
    if (! ok) { ++failures; std::printf ("FAIL: %s\n", what.c_str()); }
}

bool near (double a, double b, double tol) { return std::abs (a - b) <= tol; }

std::unique_ptr<SampleData> makeSample (int len, double sr, std::function<float (int)> f, bool stereo = false)
{
    auto d = std::make_unique<SampleData>();
    d->len = len; d->sr = sr; d->stereo = stereo;
    d->c0.resize ((size_t) len);
    for (int i = 0; i < len; ++i) d->c0[(size_t) i] = f (i);
    if (stereo) d->c1 = d->c0;
    return d;
}

/** Engine + a sample + helpers to run it and collect the hits and the output. */
struct Rig
{
    std::unique_ptr<SpinEngine> e = std::make_unique<SpinEngine>();
    std::unique_ptr<SampleData> dc;     // constant 0.5 (level checks)
    Params p;
    std::vector<HitEvent> hits;
    std::vector<float> L, R;
    uint32_t readHead = 0;

    explicit Rig (int sampleLen = 2000)
    {
        e->prepare (SR);
        dc = makeSample (sampleLen, SR, [] (int) { return 0.5f; });
        e->samples[0].store (dc.get());
        p.pitchOn = false;          // plain sample unless a test asks for pitch
        p.panOn = false;
    }

    void spin (int slot, int squares, double beats, bool playNow = true, double phase = 0.0)
    {
        e->spins.squares[(size_t) slot] = squares;
        e->spins.beats[(size_t) slot] = (float) beats;
        e->spins.sample[(size_t) slot] = 0;
        e->spins.gainDb[(size_t) slot] = 0.0f;
        e->spins.used[(size_t) slot] = 1;
        e->pushCommand ({ Command::Create, slot, phase, playNow ? 1 : 0 });
    }

    void run (int frames, int block = 256)
    {
        std::vector<float> l ((size_t) block), r ((size_t) block);
        for (int done = 0; done < frames;)
        {
            const int n = std::min (block, frames - done);
            if (p.hostPlaying) p.hostPpq = beatAt (L.size());
            e->process (l.data(), r.data(), n, p);
            L.insert (L.end(), l.begin(), l.begin() + n);
            R.insert (R.end(), r.begin(), r.begin() + n);
            done += n;
            drain();
        }
    }

    double hostStart = 0.0;     // host ppq at output frame 0 (host tests)
    double beatAt (size_t frame) const { return hostStart + (double) frame * p.bpm / 60.0 / SR; }

    void drain()
    {
        const uint32_t h = e->status.hitHead.load();
        for (; readHead != h; ++readHead) hits.push_back (e->status.hits[readHead % Status::RING]);
    }

    std::vector<int64_t> framesOf (int slot) const
    {
        std::vector<int64_t> f;
        for (auto& h : hits) if (h.slot == slot) f.push_back (h.frame);
        return f;
    }

    double rms (size_t from, size_t to) const
    {
        double s = 0;
        for (size_t i = from; i < to && i < L.size(); ++i) s += (double) L[i] * L[i] + (double) R[i] * R[i];
        return std::sqrt (s / std::max<double> (1, (double) (to - from)));
    }
    float peak (size_t from, size_t to) const
    {
        float m = 0;
        for (size_t i = from; i < to && i < L.size(); ++i) m = std::max ({ m, std::abs (L[i]), std::abs (R[i]) });
        return m;
    }
};

double framesPerBeat (double bpm = 120.0) { return SR * 60.0 / bpm; }

// ---------------------------------------------------------------- tests

void testHitTiming()
{
    // 4 squares, a turn of 4 beats at 120 BPM: one hit per beat, the first at once
    Rig r;
    r.spin (0, 4, 4.0);
    r.run ((int) (framesPerBeat() * 8.5));
    auto f = r.framesOf (0);
    check (f.size() == 9, "hit timing: 9 hits in 8.5 beats (got " + std::to_string (f.size()) + ")");
    for (size_t k = 0; k < f.size(); ++k)
        check (near ((double) f[k], k * framesPerBeat(), 1.0),
               "hit timing: hit " + std::to_string (k) + " at frame " + std::to_string (f[k]));
    // squares in order 0,1,2,3,0...
    int sq = 0; bool order = true;
    for (auto& h : r.hits) { order &= h.square == sq % 4; ++sq; }
    check (order, "hit timing: squares pass 12 o'clock in order");
}

void testSquaresPerTurn()
{
    for (int n = 1; n <= MAX_SQUARES; ++n)
    {
        Rig r;
        r.spin (0, n, 2.0, false);             // no hit at creation: exactly N hits per turn
        r.run ((int) (framesPerBeat() * 2.0 * 3) + 10);   // three turns
        check ((int) r.framesOf (0).size() == 3 * n,
               "N per turn: " + std::to_string (n) + " squares -> " + std::to_string (r.framesOf (0).size()) + " hits in 3 turns");
    }
}

void testBlockSizeIndependence()
{
    std::vector<int64_t> ref;
    for (int block : { 1, 7, 64, 333, 512, 4096 })
    {
        Rig r;
        r.spin (0, 7, 3.0);
        r.spin (1, 3, 1.5);
        r.run ((int) (framesPerBeat() * 6), block);
        std::vector<int64_t> f;
        for (auto& h : r.hits) f.push_back (h.frame * 16 + h.slot);
        std::sort (f.begin(), f.end());
        if (ref.empty()) ref = f;
        check (f == ref, "block size " + std::to_string (block) + " gives the same hits");
    }
}

void testTurnLengthAndTempo()
{
    // 1 square, 2-beat turn, 90 BPM -> one hit every 2 beats at 90 BPM
    Rig r;
    r.p.bpm = 90.0;
    r.spin (0, 1, 2.0);
    r.run ((int) (framesPerBeat (90) * 6.5));
    auto f = r.framesOf (0);
    check (f.size() == 4, "tempo: 4 hits in 6.5 beats");
    if (f.size() >= 2) check (near ((double) (f[1] - f[0]), 2 * framesPerBeat (90), 1.0), "tempo: 2 beats between hits at 90 BPM");

    // changing the turn length keeps the angle: half a turn done at 4 beats, then 1-beat turns
    Rig q;
    q.spin (0, 1, 4.0);
    q.run ((int) (framesPerBeat() * 2));          // u = 0.5
    q.e->spins.beats[0] = 1.0f;
    q.run ((int) (framesPerBeat() * 1.0));        // 0.5 turn left at 1 beat/turn -> hit 0.5 beat later
    auto g = q.framesOf (0);
    check (g.size() == 2, "turn change: second hit after the change (" + std::to_string (g.size()) + ")");
    if (g.size() == 2) check (near ((double) g[1], framesPerBeat() * 2.5, 2.0), "turn change: angle kept, hit at 2.5 beats");

    // tempo change while running: no extra hits
    Rig t;
    t.spin (0, 4, 4.0, false);
    t.run ((int) (framesPerBeat() * 2) + 5);       // 2 hits (beats 1, 2)
    t.p.bpm = 240.0;
    t.run ((int) (framesPerBeat (240) * 2) + 5);   // 2 more
    check (t.framesOf (0).size() == 4, "tempo change: hits follow the new tempo (" + std::to_string (t.framesOf (0).size()) + ")");
}

void testHostSync()
{
    // host playing from beat 10.25: a spin of 1 square, 1 beat per turn, created at phase 0 at the start
    Rig r;
    r.p.sync = true; r.p.hostPlaying = true; r.p.hostHasPosition = true;
    r.hostStart = 10.25;
    r.spin (0, 4, 2.0, false);
    r.run ((int) (framesPerBeat() * 2.1));
    auto f = r.framesOf (0);
    // phase 0 at beat 10.25, quarter turns every 0.5 beat -> hits at 10.75, 11.25, 11.75, 12.25
    check (f.size() == 4, "sync: 4 hits in 2.1 beats (" + std::to_string (f.size()) + ")");
    for (size_t k = 0; k < f.size(); ++k)
        check (near ((double) f[k], (0.5 + 0.5 * k) * framesPerBeat(), 1.0), "sync: hit " + std::to_string (k) + " on the host grid");
    check (r.e->status.synced.load() == 1, "sync: status says synced");

    // jump: the host moves from beat ~12.35 to 40.0 -> no hits for the beats in between, the spin is where
    // its position says (u = beat/B - offset) and goes on from there
    const size_t before = r.hits.size();
    const double beatBefore = r.e->status.beat.load();
    r.hostStart = 40.0 - (double) r.L.size() * r.p.bpm / 60.0 / SR;
    r.run (64);
    check (r.hits.size() == before, "jump: no hits for the skipped beats");
    // expected phase at 40.0: u = 40/2 - offset, offset = 10.25/2 -> u = 14.875 -> frac 0.875
    check (near (r.e->status.phase[0].load(), std::fmod (40.0 / 2 - 10.25 / 2 + 64.0 / framesPerBeat() / 2, 1.0), 1e-3),
           "jump: phase follows the host position");
    (void) beatBefore;
    r.run ((int) (framesPerBeat() * 0.3));
    check (r.hits.size() == before + 1, "jump: plays again after the jump");

    // the same song position always gives the same hits (offline render twice)
    std::vector<int64_t> a, b;
    for (auto* out : { &a, &b })
    {
        Rig s;
        s.p.sync = true; s.p.hostPlaying = true; s.p.hostHasPosition = true;
        s.spin (0, 3, 1.5, false, 0.2);
        s.hostStart = 3.0;
        s.run ((int) (framesPerBeat() * 4), out == &a ? 128 : 1000);
        *out = s.framesOf (0);
    }
    bool same = a.size() == b.size() && ! a.empty();
    for (size_t k = 0; same && k < a.size(); ++k) same = std::abs (a[k] - b[k]) <= 1;   // host ppq rounding
    check (same, "sync: repeatable");

    // the host starts playing on a hit (play from the start of the song, a loop that starts on a beat): that
    // hit sounds on the first sample, as it would if the song had been playing before it. The spins exist
    // before the host plays (a project loaded with the transport stopped).
    auto stoppedThenPlay = [] (Rig& z, double start, int squares, double beats, double phase)
    {
        z.p.sync = true; z.p.hostHasPosition = true; z.p.hostPlaying = false;
        z.spin (0, squares, beats, false, phase);
        z.run (64);                                          // stopped: free clock, no hit
        z.p.hostPlaying = true;
        z.hostStart = start - 64.0 * z.p.bpm / 60.0 / SR;   // the host's ppq is 'start' at frame 64
    };
    for (double start : { 0.0, 3.0 })
    {
        Rig z;
        stoppedThenPlay (z, start, 4, 4.0, 0.0);
        z.run ((int) (framesPerBeat() * 1.5));
        auto h = z.framesOf (0);
        const std::string at = "beat " + std::to_string ((int) start);
        check (h.size() == 2 && h[0] == 64 && near ((double) h[1], 64 + framesPerBeat(), 1.0),
               "play from " + at + ": the hit on that beat sounds at once (" + std::to_string (h.size()) + " hits)");
        // a loop: the host jumps back to the beat where it started -> that hit sounds again
        const size_t before = z.hits.size();
        const auto loopFrame = (int64_t) z.L.size();
        z.hostStart = start - (double) z.L.size() * z.p.bpm / 60.0 / SR;
        z.run (64);
        check (z.hits.size() == before + 1 && z.hits.back().frame == loopFrame, "loop back to " + at + ": its hit sounds again");
    }
    {
        // starting between two squares plays nothing until the next square
        Rig z;
        stoppedThenPlay (z, 2.0, 4, 4.0, 0.0);
        z.hostStart += 0.4;                                  // ppq 2.4: 0.6 beat before the square at beat 3
        z.run ((int) (framesPerBeat() * 1.0));
        auto h = z.framesOf (0);
        check (h.size() == 1 && near ((double) h[0], 64 + 0.6 * framesPerBeat(), 1.0), "play between squares: next square only");
        // a muted spin stays silent when the host starts on its square
        Rig m;
        stoppedThenPlay (m, 0.0, 4, 4.0, 0.0);
        m.e->spins.mute[0] = 1;
        m.run (256);
        check (m.framesOf (0).empty(), "play from a square: muted spin silent");
    }

    // host stops: the internal clock goes on from where the host left it (no jump, no lost hit)
    Rig c;
    c.p.sync = true; c.p.hostPlaying = true; c.p.hostHasPosition = true;
    c.spin (0, 4, 4.0, false);
    c.run ((int) (framesPerBeat() * 1.5));
    c.p.hostPlaying = false;
    c.run ((int) (framesPerBeat() * 2.0));
    auto g = c.framesOf (0);
    check (g.size() == 3, "host stop: clock goes on (" + std::to_string (g.size()) + " hits)");
    for (size_t k = 0; k < g.size(); ++k)
        check (near ((double) g[k], (k + 1) * framesPerBeat(), 1.0), "host stop: hit " + std::to_string (k) + " on time");
    check (c.e->status.synced.load() == 0, "host stop: not synced");
}

void testRestartOnNextBeat()
{
    Rig r;
    r.spin (0, 3, 4.0, false);
    r.run ((int) (framesPerBeat() * 2.7));                 // u = 0.675: hits at 1.333 and 2.667 beats
    const size_t before = r.hits.size();
    r.e->pushCommand ({ Command::Restart, 0, 0.0, 0 });
    r.run (16);
    check (r.e->status.restartPending[0].load() == 1, "restart: pending until the beat");
    r.run ((int) (framesPerBeat() * 0.4));                 // passes beat 3 (the natural square would be at 4)
    check (r.hits.size() == before + 1, "restart: one hit");
    if (r.hits.size() == before + 1)
    {
        check (r.hits.back().square == 0, "restart: square 0");
        check (near ((double) r.hits.back().frame, 3 * framesPerBeat(), 1.0), "restart: on the next beat");
    }
    check (r.e->status.restartPending[0].load() == 0, "restart: no longer pending");
    // and from there it turns as a new spin: next hit 4/3 beats later
    r.run ((int) (framesPerBeat() * 1.5));
    auto f = r.framesOf (0);
    check (near ((double) f.back(), (3 + 4.0 / 3) * framesPerBeat(), 1.0), "restart: turns from the beat");

    // cancel
    Rig c;
    c.spin (0, 1, 8.0, false);
    c.run (1000);
    c.e->pushCommand ({ Command::Restart, 0, 0.0, 0 });
    c.e->pushCommand ({ Command::CancelRestart, 0, 0.0, 0 });
    c.run ((int) framesPerBeat() * 2);
    check (c.hits.empty(), "restart: cancelled");

    // host sync: restart on the host's beat
    Rig h;
    h.p.sync = true; h.p.hostPlaying = true; h.p.hostHasPosition = true;
    h.hostStart = 7.6;
    h.spin (0, 2, 4.0, false);
    h.run (100);
    h.e->pushCommand ({ Command::Restart, 0, 0.0, 0 });
    h.run ((int) (framesPerBeat() * 0.6));
    auto g = h.framesOf (0);
    check (g.size() == 1 && near ((double) g[0], 0.4 * framesPerBeat(), 1.0), "restart: on the host's beat 8");
}

void testHoldAndPause()
{
    Rig r;
    r.spin (0, 4, 4.0, false);
    r.run ((int) (framesPerBeat() * 0.5));
    const float ph = r.e->status.phase[0].load();
    r.e->spins.hold[0] = 1;
    r.run ((int) (framesPerBeat() * 3));
    check (r.hits.empty(), "hold: no hits while held");
    check (near (r.e->status.phase[0].load(), ph, 1e-5), "hold: phase frozen");
    r.e->spins.hold[0] = 0;
    r.run ((int) (framesPerBeat() * 0.5) + 2);
    auto f = r.framesOf (0);
    check (f.size() == 1 && near ((double) f[0], 4.0 * framesPerBeat(), 2.0), "hold: goes on from the same angle");

    // a new spin created while held plays when released (zero hit waits)
    Rig z;
    z.p.paused = true;
    z.spin (0, 2, 4.0, true);
    z.run (2000);
    check (z.hits.empty(), "pause: new spin waits");
    z.p.paused = false;
    z.run (10);
    check (z.hits.size() == 1, "pause: plays when resumed");

    // pause stops every spin
    Rig p;
    p.spin (0, 4, 1.0, false);
    p.spin (1, 3, 1.0, false);
    p.p.paused = true;
    p.run ((int) framesPerBeat() * 3);
    check (p.hits.empty(), "pause: every spin stops");

    // Stop also fades out what sounds (30 ms, no click); Play goes on from the same angle
    Rig q ((int) (SR * 2));
    q.spin (0, 4, 4.0);
    q.run ((int) (framesPerBeat() * 0.5));
    const size_t stop = q.L.size();
    const float angle = q.e->status.phase[0].load();
    check (std::abs (q.L.back()) > 0.1f, "stop: sounding before it");
    q.p.paused = true;
    q.run ((int) (framesPerBeat() * 3));
    float step = 0;
    for (size_t i = stop; i < q.L.size(); ++i) step = std::max (step, std::abs (q.L[i] - q.L[i - 1]));
    check (step < 0.01f, "stop: fades without a click");
    check (q.peak (stop + (size_t) (SR * 0.031), q.L.size()) == 0.0f && q.hits.size() == 1, "stop: silence after 30 ms, no hits");
    check (near (q.e->status.phase[0].load(), angle, 1e-5), "stop: the angle stays");
    q.p.paused = false;
    q.run ((int) (framesPerBeat() * 0.5) + 2);
    check (q.hits.size() == 2 && near ((double) q.hits[1].frame, 4.0 * framesPerBeat(), 2.0), "play: goes on from the same angle");
}

void testOverlapAndStealing()
{
    // a long sample (2 s) hit every 0.25 beat: the hits overlap
    Rig r ((int) (SR * 2));
    r.spin (0, 4, 1.0);
    r.run ((int) (framesPerBeat() * 1.1));
    check (r.e->status.voices.load() == 5, "overlap: 5 voices sound at once (" + std::to_string (r.e->status.voices.load()) + ")");

    // ten spins of ten squares, fast: never more than MAX_VOICES at full level, never NaN
    Rig s ((int) (SR * 4));
    for (int k = 0; k < MAX_SPINS; ++k) s.spin (k, 10, 0.5 + 0.1 * k);
    int maxVoices = 0;
    bool finite = true;
    for (int b = 0; b < 200; ++b)
    {
        s.run (256);
        maxVoices = std::max (maxVoices, (int) s.e->status.voices.load());
    }
    for (float v : s.L) finite &= std::isfinite (v);
    check (maxVoices == MAX_VOICES, "stealing: at most " + std::to_string (MAX_VOICES) + " voices (" + std::to_string (maxVoices) + ")");
    check (finite, "stealing: output finite");

    // a stolen voice fades out (no click): the output never jumps by more than a few voices' level
    float maxStep = 0;
    for (size_t i = 1; i < s.L.size(); ++i) maxStep = std::max (maxStep, std::abs (s.L[i] - s.L[i - 1]));
    check (maxStep < 0.5f * 8, "stealing: no big jumps");
}

void testRegionPitchAndEnd()
{
    // ramp sample: value = position / len
    const int len = 10000;
    Rig r;
    auto ramp = makeSample (len, SR, [len] (int i) { return (float) i / len; });
    r.e->samples[1].store (ramp.get());
    r.spin (0, 1, 64.0);                                   // one hit only
    r.e->spins.sample[0] = 1;
    r.e->spins.regionStart[0] = 0.5f;
    r.e->spins.regionEnd[0] = 0.8f;
    r.p.panOn = true;                                       // x 0.5: centre, mono -> cos(pi/4) each side
    r.run (len);
    const double g = std::cos (3.14159265358979 / 4);
    // after the 2 ms attack, the output is the ramp from 0.5
    const size_t a = (size_t) (SR * 0.003);
    check (near (r.L[a] / g, 0.5 + (double) a / len, 2e-3), "region: starts at 50%");
    // sounds (0.8-0.5)*len frames
    const size_t dur = (size_t) (0.3 * (len - 1));
    check (r.peak (dur + 2, len) == 0.0f, "region: ends at 80%");
    check (r.peak (dur - 200, dur - 100) > 0.5f, "region: sounds until near the end");
    // end fade: no jump at the end
    check (std::abs (r.L[dur - 1]) < 0.05f, "region: fades at the end");

    // reverse: the same region from 80% down to 50%, the same length and fades
    Rig rv;
    rv.e->samples[1].store (ramp.get());
    rv.spin (0, 1, 64.0);
    rv.e->spins.sample[0] = 1;
    rv.e->spins.regionStart[0] = 0.5f;
    rv.e->spins.regionEnd[0] = 0.8f;
    rv.e->spins.reverse[0] = 1;
    rv.p.panOn = true;
    rv.run (len);
    check (near (rv.L[a] / g, 0.8 * (len - 1) / len - (double) a / len, 2e-3), "reverse: starts at 80% and goes down");
    check (rv.L[a + 100] < rv.L[a], "reverse: plays backwards");
    check (rv.peak (dur + 2, len) == 0.0f, "reverse: ends after the region's length");
    check (rv.peak (dur - 200, dur - 100) > 0.3f, "reverse: sounds until near the end (near 50%)");
    check (std::abs (rv.L[dur - 1]) < 0.05f, "reverse: fades at the end");

    // pitch: +12 st (top of a -12..+12 range) -> half the length
    Rig p;
    p.p.pitchOn = true; p.p.pitchMin = -12; p.p.pitchMax = 12;
    p.spin (0, 1, 64.0);
    p.e->spins.y[0] = 1.0f;
    p.run (3000);
    size_t last = 0;
    for (size_t i = 0; i < p.L.size(); ++i) if (p.L[i] != 0.0f) last = i;
    check (near ((double) last, 1000.0, 3.0), "pitch +12: half the length (" + std::to_string (last) + ")");
    check (near (SpinEngine::pitchFor (0.0f, p.p), -12.0, 1e-9), "pitchFor: bottom = min");
    check (near (SpinEngine::pitchFor (0.75f, p.p), 6.0, 1e-9), "pitchFor: 3/4 = +6");
    p.p.pitchGrid = PitchGrid::Scale;      // minor pentatonic: 0 3 5 7 10
    check (near (SpinEngine::pitchFor (0.5f + 1.2f / 24, p.p), 0.0, 1e-9), "pitchFor: Scale grid snaps 1.2 to 0");
    // a scale's notes may lie between semitones: Pelog, 670 cents
    for (int i = 0; i < kNumScales; ++i) if (std::string (kScales[i].id) == "pelog") p.p.scale = i;
    check (near (SpinEngine::pitchFor (0.5f + 6.4f / 24, p.p), 6.7, 1e-9), "pitchFor: Pelog has a note at +6.7");
    {
        Rig q;
        q.p = p.p;
        q.spin (0, 1, 64.0);
        q.e->spins.y[0] = 0.5f + 6.4f / 24;
        q.run (3000);
        size_t end = 0;
        for (size_t i = 0; i < q.L.size(); ++i) if (q.L[i] != 0.0f) end = i;
        check (near ((double) end, 2000.0 / std::exp2 (6.7 / 12.0), 3.0), "Pelog: it sounds at +6.7 st (" + std::to_string (end) + ")");
    }
    p.p.scale = kDefaultScale;
    p.p.pitchGrid = PitchGrid::Off;
    p.p.pitchOn = false;
    check (SpinEngine::pitchFor (1.0f, p.p) == 0.0, "pitch off: 0 semitones");

    // sample rate conversion: a 22050 Hz sample lasts its real time
    Rig s;
    auto low = makeSample (2205, 22050.0, [] (int) { return 0.5f; });
    s.e->samples[2].store (low.get());
    s.spin (0, 1, 64.0);
    s.e->spins.sample[0] = 2;
    s.run ((int) (SR * 0.2));
    size_t end = 0;
    for (size_t i = 0; i < s.L.size(); ++i) if (s.L[i] != 0.0f) end = i;
    check (near ((double) end, SR * 0.1, SR * 0.001), "sample rate: 0.1 s sample lasts 0.1 s");
}

void testPanLaw()
{
    struct Case { float x; double l, r; };
    const double h = std::cos (3.14159265358979 / 4);
    for (auto c : { Case { 0.0f, 1.0, 0.0 }, Case { 1.0f, 0.0, 1.0 }, Case { 0.5f, h, h } })
    {
        Rig r;
        r.p.panOn = true;
        r.spin (0, 1, 64.0);
        r.e->spins.x[0] = c.x;
        r.run (500);
        check (near (r.L[300], 0.5 * c.l, 1e-4) && near (r.R[300], 0.5 * c.r, 1e-4),
               "pan x=" + std::to_string (c.x) + ": L " + std::to_string (r.L[300]) + " R " + std::to_string (r.R[300]));
    }
    // stereo sample at the centre: untouched
    Rig s;
    auto st = makeSample (2000, SR, [] (int) { return 0.5f; }, true);
    s.e->samples[3].store (st.get());
    s.p.panOn = true;
    s.spin (0, 1, 64.0);
    s.e->spins.sample[0] = 3;
    s.run (500);
    check (near (s.L[300], 0.5, 1e-4) && near (s.R[300], 0.5, 1e-4), "pan: stereo centre untouched");
    // pan off: centre whatever x
    Rig o;
    o.p.panOn = false;
    o.spin (0, 1, 64.0);
    o.e->spins.x[0] = 0.0f;
    o.run (500);
    check (near (o.L[300], o.R[300], 1e-6), "pan off: centre");
}

void testGainMuteStop()
{
    // gain in dB
    Rig r;
    r.spin (0, 1, 64.0);
    r.e->spins.gainDb[0] = -6.0f;
    r.run (500);
    check (near (r.L[300] / r.R[300], 1.0, 1e-4), "gain: pan off is centred");
    check (near (r.L[300], 0.5 * std::pow (10.0, -6.0 / 20) * std::cos (3.14159265358979 / 4), 1e-4), "gain: -6 dB");
    check (dbToGain (MIN_DB) == 0.0f, "gain: -60 dB is silence");

    // mute: sounding hits fade in 20 ms, no more hits (and no hit events)
    Rig m ((int) SR);
    m.spin (0, 4, 1.0);
    m.run (1000);
    m.e->spins.mute[0] = 1;
    m.run ((int) (SR * 0.021));
    const size_t mutedAt = m.L.size();
    m.run ((int) framesPerBeat() * 2);
    check (m.peak (mutedAt, m.L.size()) == 0.0f, "mute: silent after 20 ms");
    check (m.hits.size() == 1, "mute: no hits while muted");
    // the fade is gradual
    float maxStep = 0;
    for (size_t i = 1000; i < mutedAt; ++i) maxStep = std::max (maxStep, std::abs (m.L[i] - m.L[i - 1]));
    check (maxStep < 0.01f, "mute: fades without a click");
    m.e->spins.mute[0] = 0;
    m.run ((int) framesPerBeat());
    check (m.hits.size() == 5, "unmute: hits again (" + std::to_string (m.hits.size()) + ")");

    // stop sounds: 30 ms, the spin keeps turning
    Rig s ((int) SR);
    s.spin (0, 1, 2.0);
    s.run (1000);
    s.e->pushCommand ({ Command::StopSounds, 0, 0.0, 0 });
    s.run ((int) (SR * 0.031));
    const size_t stopAt = s.L.size();
    s.run (2000);
    check (s.peak (stopAt, s.L.size()) == 0.0f, "stop sounds: silent after 30 ms");
    check (s.peak (stopAt - (size_t) (SR * 0.015), stopAt - (size_t) (SR * 0.014)) > 0.0f, "stop sounds: fades, not cut");
    s.run ((int) (framesPerBeat() * 2));
    check (s.hits.size() == 2, "stop sounds: the spin goes on");

    // remove: fades and no more hits
    Rig d ((int) SR);
    d.spin (0, 4, 1.0);
    d.run (1000);
    d.e->pushCommand ({ Command::Remove, 0, 0.0, 0 });
    d.e->spins.used[0] = 0;
    d.run ((int) framesPerBeat() * 2);
    check (d.hits.size() == 1 && d.peak (1000 + (size_t) (SR * 0.031), d.L.size()) == 0.0f, "remove: silent, no hits");

    // master volume is smoothed (no click) and reaches its value
    Rig v ((int) SR);
    v.spin (0, 1, 64.0);
    v.run (2000);
    v.p.masterDb = -20.0f;
    v.run (10000);
    check (near (v.L.back() / (0.5 * std::cos (3.14159265358979 / 4)), 0.1, 1e-3), "master: -20 dB");
    float step = 0;
    for (size_t i = 2001; i < v.L.size(); ++i) step = std::max (step, std::abs (v.L[i] - v.L[i - 1]));
    check (step < 0.01f, "master: smoothed");
}

void testRetiredSamples()
{
    Rig r ((int) SR);
    r.spin (0, 1, 64.0);
    r.run (500);
    r.dc->retired = true;
    r.run (10);
    check (r.e->status.retiredRefs.load() == 1, "retired: still referenced while it sounds");
    r.e->pushCommand ({ Command::StopSounds, 0, 0.0, 0 });
    r.run ((int) (SR * 0.04));
    check (r.e->status.retiredRefs.load() == 0, "retired: free once silent");
    // a retired sample is never started
    r.e->pushCommand ({ Command::SetPhase, 0, 0.999, 0 });
    r.run (3000);
    check (r.e->status.voices.load() == 0, "retired: not played");
}

void testSetPhaseAndCreatePhase()
{
    Rig r;
    r.spin (0, 2, 4.0, false, 0.25);    // next square at 0.5 -> in 1 beat
    r.run ((int) (framesPerBeat() * 1.2));
    auto f = r.framesOf (0);
    check (f.size() == 1 && near ((double) f[0], framesPerBeat(), 1.0), "create at phase 0.25");
    r.e->pushCommand ({ Command::SetPhase, 0, 0.9, 0 });
    r.run (100);
    check (near (r.e->status.phase[0].load(), 0.9 + 100 / framesPerBeat() / 4, 1e-4), "set phase");
}

void testSavedOffset()
{
    // A spin placed in a song (synced) is saved with its offset; a project restored later, with the host
    // stopped, plays the same hits once the host plays that part of the song again.
    auto setup = [] (Rig& r) { r.p.sync = true; r.p.hostHasPosition = true; };
    Rig a;
    setup (a);
    a.p.hostPlaying = true;
    a.hostStart = 5.3;
    a.spin (0, 3, 2.0, false);
    a.run ((int) (framesPerBeat() * 0.5));
    const double offset = a.e->status.offset[0].load();
    check (near (offset, 5.3 / 2.0, 1e-9), "offset: published");
    // song from beat 8: expected hits where floor(3 (beat/2 - offset)) steps
    Rig b;
    setup (b);
    b.p.hostPlaying = false;
    b.e->spins.squares[0] = 3; b.e->spins.beats[0] = 2.0f; b.e->spins.sample[0] = 0; b.e->spins.used[0] = 1;
    Command c { Command::Create, 0, 0.77, Command::HasOffset, offset };
    b.e->pushCommand (c);
    b.run (3000);                                  // stopped: free running from phase 0.77
    b.hits.clear();
    b.p.hostPlaying = true;
    b.hostStart = 8.0 - (double) b.L.size() * b.p.bpm / 60.0 / SR;
    const size_t start = b.L.size();
    b.run ((int) (framesPerBeat() * 2));
    std::vector<double> want;
    for (int k = 0; k < 100; ++k)
    {
        const double beat = (k / 3.0 + offset) * 2.0;   // u = k/3
        if (beat > 8.0 && beat < 10.0) want.push_back ((beat - 8.0) * framesPerBeat());
    }
    bool ok = b.hits.size() == want.size();
    for (size_t k = 0; ok && k < want.size(); ++k) ok = near ((double) (b.hits[k].frame - (int64_t) start), want[k], 1.0);
    check (ok, "offset: restored spin plays the song's hits (" + std::to_string (b.hits.size()) + " of " + std::to_string (want.size()) + ")");
}

void testChangeSquares()
{
    // changing N does not play the squares "already passed"
    Rig r;
    r.spin (0, 1, 4.0, false);
    r.run ((int) (framesPerBeat() * 3.1));     // u = 0.775
    r.e->spins.squares[0] = 10;                // squares at 0.8, 0.9 ahead
    r.run ((int) (framesPerBeat() * 0.9) + 2);  // up to u = 1.0
    check (r.hits.size() == 3, "change N: only the squares ahead (" + std::to_string (r.hits.size()) + ")");
}

void testPitchLabels()
{
    // any Pitch Range on any field height: at least 3 numbered references inside, never on top of each other
    bool some = true, apart = true;
    for (int height : { 500, 900, 2900 })
        for (int lo = -36; lo < 36; ++lo)
            for (int hi = lo + 1; hi <= 36; ++hi)
            {
                const double stPx = (double) height / (hi - lo), margin = 16.0 / stPx;
                const int step = pitchLabelStepCents (lo, hi, margin);
                const int n = (int) std::floor ((hi - margin) * 100.0 / step + 1e-6)
                            - (int) std::ceil ((lo + margin) * 100.0 / step - 1e-6) + 1;
                some = some && n >= 3;
                apart = apart && step / 100.0 * stPx >= 14.0;
            }
    check (some, "pitch labels: at least 3 inside every range");
    check (apart, "pitch labels: never closer than 14 px");
    check (pitchLabelStepCents (-36, 36) == 1200 && pitchLabelStepCents (-12, 12, 0.5) == 600
           && pitchLabelStepCents (1, 8, 0.2) == 100 && pitchLabelStepCents (4, 5, 0.03) == 10, "pitch labels: the step follows the range");
}
} // namespace

int main (int argc, char** argv)
{
    if (argc > 1) SR = std::atof (argv[1]);
    if (SR < 8000) SR = 44100;
    std::printf ("SpinDrum engine tests at %.0f Hz\n", SR);
    testHitTiming();
    testSquaresPerTurn();
    testBlockSizeIndependence();
    testTurnLengthAndTempo();
    testHostSync();
    testRestartOnNextBeat();
    testHoldAndPause();
    testOverlapAndStealing();
    testRegionPitchAndEnd();
    testPanLaw();
    testGainMuteStop();
    testRetiredSamples();
    testSetPhaseAndCreatePhase();
    testChangeSquares();
    testSavedOffset();
    testPitchLabels();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
