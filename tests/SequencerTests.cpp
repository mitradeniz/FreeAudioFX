// Tests for Rhythmic Acid's sequencer and patterns: steps on the exact sample
// at any block size, swing, micro timing, retrigs, probability, track lengths
// and speeds, pattern changes on the bar, stops and jumps, slides, parameter
// locks reaching only their note, Euclidean rhythms, and saving banks.

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"
#include "groovebox/Pattern.h"
#include "groovebox/Sequencer.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

using testing::check;
using testing::section;
using namespace oap::groovebox;

namespace
{
constexpr double fs = 48000.0;
constexpr int stepSamples = 6000; // 120 BPM at 48 kHz

std::unique_ptr<Bank> emptyBank()
{
    auto bank = std::make_unique<Bank>();
    for (auto& p : bank->patterns)
        p.clear();
    return bank;
}

Step& trig (Bank& bank, int pattern, int channel, int step, int note = 60)
{
    auto& s = bank.patterns[(size_t) pattern].tracks[(size_t) channel].steps[(size_t) step];
    s.setFlag (Step::trigFlag, true);
    s.note = (std::uint8_t) note;
    return s;
}

/** Runs a sequencer like the engine does and keeps every event at its absolute sample. */
struct SeqRig
{
    explicit SeqRig (double sampleRate = fs) : rate (sampleRate) { seq.prepare (rate); }

    double rate;
    Sequencer seq;
    std::unique_ptr<Bank> bank = emptyBank();
    int requested = 0;
    bool running = true, arrange = false;
    ClipRequests clips {};
    std::uint32_t arrangeJump = 0;
    double bpm = 120.0, offsetBeats = 0.0;
    std::int64_t now = 0;
    std::vector<SeqEvent> events;   // sampleOffset holds the absolute sample

    void run (std::int64_t samples, const std::function<int()>& blockSize)
    {
        std::vector<SeqEvent> block (maxEventsPerBlock);
        while (samples > 0)
        {
            const int n = (int) std::min<std::int64_t> (blockSize(), samples);
            const double beat = offsetBeats + (double) now / rate * bpm / 60.0;
            const int count = seq.process (*bank, requested, running, beat, bpm, n, block.data(), (int) block.size(), false, &clips, arrange, arrangeJump);
            for (int i = 0; i < count; ++i)
            {
                auto e = block[(size_t) i];
                e.sampleOffset += (int) now;
                events.push_back (e);
            }
            now += n;
            samples -= n;
        }
    }

    void run (std::int64_t samples, int blockSize = 256) { run (samples, [blockSize] { return blockSize; }); }

    std::vector<int> onsets (int channel = -1) const
    {
        std::vector<int> v;
        for (const auto& e : events)
            if (e.on && (channel < 0 || e.channel == channel))
                v.push_back (e.sampleOffset);
        return v;
    }

    /** The notes a channel started, with where. */
    std::vector<std::pair<int, int>> notes (int channel) const
    {
        std::vector<std::pair<int, int>> v;
        for (const auto& e : events)
            if (e.on && e.channel == channel)
                v.push_back ({ e.sampleOffset, e.note });
        return v;
    }
};

bool sameEvents (const std::vector<SeqEvent>& a, const std::vector<SeqEvent>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].sampleOffset != b[i].sampleOffset || a[i].channel != b[i].channel || a[i].on != b[i].on || a[i].note != b[i].note)
            return false;
    return true;
}

//==============================================================================
void testSteps()
{
    section ("Sequencer: steps, locks and Euclidean rhythms");

    Step s;
    check (s.setLock (paramLevel, 0.25f) && s.setLock (paramPan, 1.0f) && s.setLock (paramTune, 0.0f) && s.setLock (paramDecay, 0.6f),
           "a step takes four parameter locks");
    check (s.findLock (paramPan) != nullptr && std::abs (s.findLock (paramLevel)->normalised() - 0.25f) < 1.0e-4f, "and finds them");
    check (s.setLock (paramLevel, 0.5f) && std::abs (s.findLock (paramLevel)->normalised() - 0.5f) < 1.0e-4f, "setting one again changes it");
    check (! s.setLock (numParams, 0.5f), "an unknown parameter is refused");
    s.clearLock (paramPan);
    check (s.findLock (paramPan) == nullptr && s.hasLocks(), "a lock can be removed");

    Track t;
    euclid (t, 3, 8, 0, 48);
    std::vector<int> hits;
    for (int i = 0; i < t.length; ++i)
        if (t.steps[(size_t) i].hasTrig()) hits.push_back (i);
    check (t.length == 8 && hits == std::vector<int> ({ 0, 3, 6 }) && t.steps[3].note == 48, "Euclid 3 in 8: x..x..x.");

    euclid (t, 3, 8, 1, 48);
    hits.clear();
    for (int i = 0; i < t.length; ++i)
        if (t.steps[(size_t) i].hasTrig()) hits.push_back (i);
    check (hits == std::vector<int> ({ 1, 4, 7 }), "rotated by one: .x..x..x");

    euclid (t, 5, 16, 0, 48);
    int count = 0, longest = 0, gap = 0;
    for (int i = 0; i < 32; ++i)
    {
        if (t.steps[(size_t) (i % 16)].hasTrig()) { ++count; gap = 0; }
        else longest = std::max (longest, ++gap);
    }
    check (count == 10 && longest <= 3, "Euclid 5 in 16: five hits, spread evenly");

    euclid (t, 20, 4, 0, 48);
    check (t.length == 4 && t.steps[0].hasTrig() && t.steps[3].hasTrig(), "more pulses than steps fill every step");
}

void testSaving()
{
    section ("Sequencer: saving banks");

    auto bank = makeDefaultBank();
    auto& p = bank->patterns[3];
    p.swing = 61;
    p.changeLength = 32;
    p.tracks[2].length = 37;
    p.tracks[2].speed = 2;
    auto& s = p.tracks[2].steps[36];
    s.setFlag (Step::trigFlag, true);
    s.setFlag (Step::slideFlag, true);
    s.note = 51; s.velocity = 7; s.probability = 33; s.length = 200; s.micro = -9; s.retrigs = 5; s.retrigRate = 3;
    s.setLock (paramTune, 0.123f);
    s.setLock (paramDecay, 0.9f);

    const auto data = serialise (*bank);
    auto restored = emptyBank();
    check (deserialise (data.data(), data.size(), *restored), "a bank reads back");

    bool same = true;
    for (int pi = 0; pi < numPatterns; ++pi)
    {
        const auto& a = bank->patterns[(size_t) pi];
        const auto& b = restored->patterns[(size_t) pi];
        same = same && a.swing == b.swing && a.changeLength == b.changeLength;
        for (int c = 0; c < maxChannels; ++c)
        {
            same = same && a.tracks[(size_t) c].length == b.tracks[(size_t) c].length && a.tracks[(size_t) c].speed == b.tracks[(size_t) c].speed;
            for (int i = 0; i < maxSteps; ++i)
                same = same && a.tracks[(size_t) c].steps[(size_t) i] == b.tracks[(size_t) c].steps[(size_t) i];
        }
    }
    check (same, "every pattern, track and step comes back exactly (" + std::to_string (data.size()) + " bytes)");

    const std::uint8_t junk[] = { 'n', 'o', 'p', 'e', 1, 2, 3, 4, 5 };
    auto untouched = makeDefaultBank();
    check (! deserialise (junk, sizeof (junk), *untouched) && untouched->patterns[0].tracks[0].steps[0].hasTrig(), "data that is not a bank is refused");
    check (! deserialise (data.data(), data.size() / 2, *untouched) && untouched->patterns[3].swing == 50, "a cut-off bank is refused and changes nothing");
}

void testTiming()
{
    section ("Sequencer: timing");

    SeqRig rig;
    for (int i = 0; i < 16; ++i)
        trig (*rig.bank, 0, 0, i);
    rig.run (96000);
    bool exact = rig.onsets().size() == 16;
    for (int i = 0; i < 16 && exact; ++i)
        exact = rig.onsets()[(size_t) i] == i * stepSamples;
    check (exact, "every sixteenth on its exact sample");

    std::vector<int> offs;
    for (const auto& e : rig.events)
        if (! e.on) offs.push_back (e.sampleOffset);
    check (offs.size() == 16 && offs[0] == 3000 && offs[15] == 15 * stepSamples + 3000, "and ends after its length (half a step by default)");

    bool idsMatch = true;
    for (const auto& on : rig.events)
        if (on.on)
            idsMatch = idsMatch && std::count_if (rig.events.begin(), rig.events.end(), [&on] (const SeqEvent& e) { return ! e.on && e.id == on.id; }) == 1;
    check (idsMatch, "every note-off carries its note-on's id");

    // A busy pattern at many block sizes: the same events.
    SeqRig reference;
    fillDemoPattern (reference.bank->patterns[0]);
    reference.run (48000 * 8, 512);
    std::mt19937 rng (3);
    for (const int block : { 1, 77, 4096, -1 })
    {
        SeqRig other;
        fillDemoPattern (other.bank->patterns[0]);
        if (block > 0)
            other.run (48000 * 8, block);
        else
            other.run (48000 * 8, [&rng] { return std::uniform_int_distribution<int> (1, 2000) (rng); });
        check (sameEvents (other.events, reference.events),
               "the demo groove at " + (block > 0 ? std::to_string (block) + "-sample blocks" : std::string ("random block sizes")) + ": identical events");
    }

    // 44.1 kHz at 120 BPM: every other step falls on half a sample.
    SeqRig cd (44100.0);
    for (int i = 0; i < 16; ++i)
        trig (*cd.bank, 0, 0, i);
    cd.run (44100 * 4, 441);
    SeqRig cdRandom (44100.0);
    for (int i = 0; i < 16; ++i)
        trig (*cdRandom.bank, 0, 0, i);
    cdRandom.run (44100 * 4, [&rng] { return std::uniform_int_distribution<int> (1, 999) (rng); });
    check (cd.onsets().size() == 32 && cd.onsets()[1] == 5513 && sameEvents (cd.events, cdRandom.events),
           "at 44.1 kHz, steps on half samples land on one sample, whatever the block size");
}

void testFeel()
{
    section ("Sequencer: swing, micro timing, retrigs, probability");

    for (const auto& c : { std::pair<int, int> { 50, 0 }, std::pair<int, int> { 62, 1440 }, std::pair<int, int> { 75, 3000 } })
    {
        SeqRig rig;
        trig (*rig.bank, 0, 0, 0);
        trig (*rig.bank, 0, 0, 1);
        trig (*rig.bank, 0, 0, 2);
        rig.bank->patterns[0].swing = (std::uint8_t) c.first;
        rig.run (24000);
        const auto on = rig.onsets();
        check (on.size() == 3 && on[0] == 0 && on[1] == stepSamples + c.second && on[2] == 2 * stepSamples,
               "swing " + std::to_string (c.first) + "%: the odd step " + std::to_string (c.second) + " samples late, the even ones on time");
    }

    {
        SeqRig rig;
        trig (*rig.bank, 0, 0, 4).micro = -6;
        trig (*rig.bank, 0, 1, 8).micro = 12;
        trig (*rig.bank, 0, 2, 0).micro = -6;
        rig.run (96000 * 2 + 1, 333);
        check (rig.onsets (0).size() == 2 && rig.onsets (0)[0] == 4 * stepSamples - 1500, "micro timing early by a quarter step");
        check (rig.onsets (1).size() == 2 && rig.onsets (1)[0] == 8 * stepSamples + 3000, "and late by half a step");
        const auto first = rig.onsets (2);
        check (first.size() == 3 && first[0] == 0 && first[1] == 96000 - 1500 && first[2] == 192000 - 1500,
               "an early first step waits for the start, then plays early on every repeat (across blocks)");
    }

    {
        SeqRig rig;
        auto& s = trig (*rig.bank, 0, 0, 0);
        s.retrigs = 3;
        s.retrigRate = 2; // quarter steps
        rig.run (stepSamples * 2);
        check (rig.onsets() == std::vector<int> ({ 0, 1500, 3000, 4500 }), "three retrigs a quarter step apart");
    }

    {
        SeqRig a, b, never, always;
        for (auto* r : { &a, &b, &never, &always })
            for (int i = 0; i < 16; ++i)
                trig (*r->bank, 0, 0, i).probability = r == &never ? 0 : (r == &always ? 100 : 50);
        for (auto* r : { &a, &b, &never, &always })
            r->run (96000 * 64, 1000);
        const auto played = (double) a.onsets().size() / (16.0 * 64.0);
        check (played > 0.43 && played < 0.57, "50% probability plays about half the time (" + std::to_string (played) + ")");
        check (a.onsets() == b.onsets(), "and the same steps every time it is played");
        check (never.onsets().empty() && always.onsets().size() == 16u * 64u, "0% never plays, 100% always does");
    }
}

void testTracks()
{
    section ("Sequencer: track lengths, speeds and pattern changes");

    {
        SeqRig rig;
        trig (*rig.bank, 0, 0, 0);
        rig.bank->patterns[0].tracks[0].length = 3;
        trig (*rig.bank, 0, 1, 0);
        rig.bank->patterns[0].tracks[1].length = 4;
        rig.run (stepSamples * 12);
        check (rig.onsets (0) == std::vector<int> ({ 0, 18000, 36000, 54000 }) && rig.onsets (1) == std::vector<int> ({ 0, 24000, 48000 }),
               "tracks of 3 and 4 steps run against each other");
    }

    {
        SeqRig fast, slow;
        for (auto* r : { &fast, &slow })
            for (int i = 0; i < 4; ++i)
                trig (*r->bank, 0, 0, i);
        fast.bank->patterns[0].tracks[0].speed = 6; // 2x
        slow.bank->patterns[0].tracks[0].speed = 2; // 1/2x
        fast.run (12001);
        slow.run (48001);
        check (fast.onsets() == std::vector<int> ({ 0, 3000, 6000, 9000 }) && slow.onsets() == std::vector<int> ({ 0, 12000, 24000, 36000 }),
               "a track at 2x plays twice as fast, one at 1/2x half as fast");
    }

    {
        SeqRig rig;
        trig (*rig.bank, 0, 0, 0);
        trig (*rig.bank, 1, 1, 0);
        rig.run (36000);              // 1.5 beats into the bar
        rig.requested = 1;
        rig.run (1000);
        const bool queued = rig.seq.getQueuedPattern() == 1 && rig.seq.getPlayingPattern() == 0;
        rig.run (96000 * 2 - 37000);
        check (queued, "a new pattern waits for the end of the bar");
        check (rig.onsets (0) == std::vector<int> ({ 0 }) && rig.onsets (1) == std::vector<int> ({ 96000 }),
               "and starts exactly on the next bar");
        check (rig.seq.getPlayingPattern() == 1 && rig.seq.getQueuedPattern() == -1, "(then it is the playing one)");

        SeqRig longer;
        trig (*longer.bank, 0, 0, 0);
        trig (*longer.bank, 1, 1, 0);
        longer.bank->patterns[0].changeLength = 32;
        longer.run (10000);
        longer.requested = 1;
        longer.run (48000 * 5);
        check (longer.onsets (1).size() == 1 && longer.onsets (1)[0] == 192000, "with a change length of two bars it waits two bars");
    }

    {
        SeqRig rig;
        trig (*rig.bank, 0, 0, 0).length = 240; // ten steps long
        rig.run (stepSamples * 2);
        rig.running = false;
        rig.run (256);
        const bool ended = ! rig.events.empty() && ! rig.events.back().on && rig.events.back().sampleOffset == stepSamples * 2;
        rig.requested = 2;
        rig.run (256);
        check (ended, "stopping the clock ends the notes still sounding");
        check (rig.seq.getPlayingPattern() == 2 && rig.seq.getTrackStep (0) == -1, "with the clock stopped a new pattern is taken straight away");
    }

    {
        SeqRig rig;
        trig (*rig.bank, 0, 0, 0).length = 240;
        rig.run (stepSamples * 2);
        rig.offsetBeats = -0.5; // the host jumps back a little
        const auto before = rig.events.size();
        rig.run (256);
        const bool endedAtJump = rig.events.size() > before && ! rig.events[before].on && rig.events[before].sampleOffset == stepSamples * 2;
        check (endedAtJump, "a jump on the timeline ends the notes still sounding");
    }
}

void testSlideAndLocks()
{
    section ("Sequencer: slides and parameter locks");

    {
        SeqRig rig;
        trig (*rig.bank, 0, 4, 0, 45).setFlag (Step::slideFlag, true);
        trig (*rig.bank, 0, 4, 3, 57);
        rig.run (stepSamples * 4);
        int firstOff = -1, secondOn = -1;
        for (const auto& e : rig.events)
        {
            if (! e.on && e.note == 45 && firstOff < 0) firstOff = e.sampleOffset;
            if (e.on && e.note == 57 && secondOn < 0) secondOn = e.sampleOffset;
        }
        check (secondOn == 3 * stepSamples && firstOff > secondOn, "a slide holds its note until the next one has started");
    }

    {
        SeqRig rig;
        trig (*rig.bank, 0, 0, 0).setLock (paramDecay, 0.9f);
        trig (*rig.bank, 0, 0, 1);
        rig.run (stepSamples * 2);
        const auto& first = rig.events[0];
        bool secondClean = false;
        for (const auto& e : rig.events)
            if (e.on && e.sampleOffset == stepSamples)
                secondClean = std::none_of (e.locks.begin(), e.locks.end(), [] (const Lock& l) { return l.active(); });
        check (first.locks[0].param == paramDecay && std::abs (first.locks[0].normalised() - 0.9f) < 1.0e-4f && secondClean,
               "a note carries its step's locks, the next one does not");
    }

    // In the engine: a lock reaches only its own note.
    {
        Engine engine;
        engine.prepare (fs);
        auto bank = emptyBank();
        trig (*bank, 0, 4, 0, 57).setLock (paramLevel, 0.0f); // silent
        trig (*bank, 0, 4, 4, 57);
        Settings settings;
        Timing timing;
        timing.hostPlaying = true;
        std::vector<float> l (48000), r (48000);
        for (int pos = 0; pos < 48000; pos += 500)
        {
            Outputs out;
            out.mainLeft = l.data() + pos;
            out.mainRight = r.data() + pos;
            timing.hostBeat = pos / fs * 2.0;
            engine.process (settings, timing, bank.get(), 0, nullptr, 0, out, 500);
        }
        float before = 0.0f, after = 0.0f;
        for (int i = 0; i < 24000; ++i) before = std::max (before, std::abs (l[(size_t) i]));
        for (int i = 24000; i < 30000; ++i) after = std::max (after, std::abs (l[(size_t) i]));
        check (before == 0.0f && after > 0.05f, "in the engine a locked level silences only that note");
    }

    // In the engine: the end of an earlier note does not cut a newer one on the same pitch.
    {
        const auto render = [] (int firstLength)
        {
            Engine engine;
            engine.prepare (fs);
            auto bank = emptyBank();
            trig (*bank, 0, 4, 0, 57).length = (std::uint8_t) firstLength;
            trig (*bank, 0, 4, 1, 57).length = 96;   // four steps
            Settings settings;
            Timing timing;
            timing.hostPlaying = true;
            std::vector<float> l (24000), r (24000);
            for (int pos = 0; pos < 24000; pos += 600)
            {
                Outputs out;
                out.mainLeft = l.data() + pos;
                out.mainRight = r.data() + pos;
                timing.hostBeat = pos / fs * 2.0;
                engine.process (settings, timing, bank.get(), 0, nullptr, 0, out, 600);
            }
            return l;
        };
        const auto overlapping = render (48);   // ends at 12000, after the second note started at 6000
        const auto separate = render (12);      // ends at 3000
        const auto rmsOf = [] (const std::vector<float>& v, int from, int to)
        {
            double sum = 0.0;
            for (int i = from; i < to; ++i)
                sum += (double) v[(size_t) i] * v[(size_t) i];
            return std::sqrt (sum / (to - from));
        };
        const double kept = rmsOf (overlapping, 13000, 15000), reference = rmsOf (separate, 13000, 15000);
        check (reference > 0.01 && kept > 0.8 * reference, "an earlier note ending does not cut the newer note on the same pitch");
    }
}

//==============================================================================
void testClips()
{
    section ("Sequencer: clips (the session grid) and the arrangement");
    constexpr int bar = 16 * stepSamples;
    using Notes = std::vector<std::pair<int, int>>;

    // A clip on one channel: the ACID channel plays A02's track from the next change, the kick goes on with A01.
    {
        SeqRig rig;
        trig (*rig.bank, 0, 0, 0, 36);
        trig (*rig.bank, 0, 4, 0, 57);
        trig (*rig.bank, 1, 4, 2, 69);
        rig.run (bar + bar / 2);
        rig.clips[4] = { 1, 1 };
        rig.run (256);
        const int queuedClip = rig.seq.getChannelQueued (4), queuedKick = rig.seq.getChannelQueued (0);
        rig.run (4 * bar - rig.now);
        check (rig.notes (4) == Notes { { 0, 57 }, { bar, 57 }, { 2 * bar + 2 * stepSamples, 69 }, { 3 * bar + 2 * stepSamples, 69 } }
                   && rig.onsets (0) == std::vector<int> { 0, bar, 2 * bar, 3 * bar },
               "a launched clip plays on its channel from the next change; the others go on");
        check (queuedClip == 1 && queuedKick == clipNone && rig.seq.getChannelPattern (4) == 1 && rig.seq.getChannelPattern (0) == 0
                   && rig.seq.getChannelQueued (4) == clipNone,
               "the display: what each channel plays, and the clip waiting for its turn");

        rig.clips[4] = { clipStop, 2 };
        rig.run (5 * bar - rig.now);
        const auto stopped = rig.notes (4).size();
        rig.clips[4] = { clipFollow, 3 };
        rig.requested = 1;   // a scene: every channel to A02
        rig.run (7 * bar - rig.now);
        const auto n4 = rig.notes (4);
        check (stopped == 4 && rig.seq.getChannelPattern (4) == 1 && n4.back() == std::make_pair (6 * bar + 2 * stepSamples, 69)
                   && rig.onsets (0).back() == 4 * bar,
               "a stopped channel stays quiet; a scene sends every channel back to the pattern (A02 has no kick)");
    }

    // Launching the playing clip again starts it from its beginning.
    {
        SeqRig rig;
        auto& t = rig.bank->patterns[2].tracks[4];
        t.length = 32;
        trig (*rig.bank, 2, 4, 0, 60);
        trig (*rig.bank, 2, 4, 16, 62);
        rig.clips[4] = { 2, 1 };
        rig.run (bar / 2);
        rig.clips[4] = { 2, 2 };
        rig.run (3 * bar - rig.now);
        check (rig.notes (4) == Notes { { 0, 60 }, { bar, 60 }, { 2 * bar, 62 } }, "launching a playing clip again starts it over on the next change");
    }

    // The arrangement: bar by bar, a clip's track from the clip's first bar, looping after its length.
    {
        SeqRig rig;
        rig.arrange = true;
        trig (*rig.bank, 0, 0, 0, 36);
        trig (*rig.bank, 0, 4, 0, 57);
        trig (*rig.bank, 1, 4, 2, 69);
        auto& t = rig.bank->patterns[2].tracks[5];
        t.length = 32;
        trig (*rig.bank, 2, 5, 0, 40);
        trig (*rig.bank, 2, 5, 16, 43);
        auto& a = rig.bank->arrangement;
        a.length = 4;
        for (const auto& [c, b, p] : { std::array<int, 3> { 0, 0, 0 }, { 0, 1, 0 }, { 0, 3, 0 }, { 4, 1, 1 }, { 4, 2, 1 }, { 4, 3, 0 }, { 5, 1, 2 }, { 5, 2, 2 } })
            a.cells[(size_t) c][(size_t) b] = (std::int8_t) p;
        rig.run (5 * bar, 333);
        check (rig.onsets (0) == std::vector<int> { 0, bar, 3 * bar, 4 * bar }, "each channel plays its bars (and the arrangement loops)");
        check (rig.notes (4) == Notes { { bar + 2 * stepSamples, 69 }, { 2 * bar + 2 * stepSamples, 69 }, { 3 * bar, 57 } },
               "a channel changes pattern on the bar line");
        check (rig.notes (5) == Notes { { bar, 40 }, { 2 * bar, 43 } }, "a two-bar clip placed on bar 2 starts from its own beginning");
    }

    // The arrangement keeps its own place: it starts at its marker whatever bar the clock starts on, loops
    // from the marker, jumps on the next bar line, and a longer arrangement does not move where it is.
    {
        const auto arranged = [] (SeqRig& rig)
        {
            rig.arrange = true;
            for (int b = 0; b < 8; ++b)
                trig (*rig.bank, b, 0, 0, 40 + b);   // A0b's kick plays note 40 + b
            auto& a = rig.bank->arrangement;
            a.length = 4;
            for (int b = 0; b < 8; ++b)
                a.cells[0][(size_t) b] = (std::int8_t) b;
        };
        const auto notesOf = [] (const SeqRig& rig)
        {
            std::vector<int> v;
            for (const auto& [at, note] : rig.notes (0))
                v.push_back (note);
            return v;
        };

        SeqRig marked;
        arranged (marked);
        marked.bank->arrangement.start = 2;
        marked.run (5 * bar);
        check (notesOf (marked) == std::vector<int> { 42, 43, 42, 43, 42 }, "it starts at its marker, and loops from the marker to its end");

        SeqRig late;
        arranged (late);
        late.offsetBeats = 32.0;   // the DAW starts on its bar 9
        late.run (3 * bar);
        check (notesOf (late) == std::vector<int> { 40, 41, 42 } && std::abs (late.seq.getArrangePosition() - 3.0) < 0.01,
               "the DAW starting on bar 9 starts the arrangement on its bar 1 (and the position says bar 4 next)");

        SeqRig jump;
        arranged (jump);
        jump.run (bar + bar / 2);
        jump.arrangeJump = Sequencer::arrangeJump (3, 1);
        jump.run (4 * bar - jump.now);
        check (notesOf (jump) == std::vector<int> { 40, 41, 43, 40 }, "a jump lands on the next bar line, and goes on from there (round to the marker)");

        SeqRig longer;
        arranged (longer);
        longer.run (2 * bar + bar / 2);
        longer.bank->arrangement.length = 8;
        longer.run (6 * bar - longer.now);
        check (notesOf (longer) == std::vector<int> { 40, 41, 42, 43, 44, 45 }, "making it longer does not move where it plays");

        Bank loaded;
        marked.bank->arrangement.start = 3;
        const auto data = serialise (*marked.bank);
        check (deserialise (data.data(), data.size(), loaded) && loaded.arrangement.start == 3, "the marker is saved with the bank");
    }

    // Arrangement mode with nothing arranged leaves every channel to the pattern.
    {
        SeqRig rig;
        rig.arrange = true;
        trig (*rig.bank, 0, 0, 0, 36);
        rig.run (2 * bar);
        check (rig.onsets (0) == std::vector<int> { 0, bar } && rig.seq.getChannelPattern (0) == 0,
               "an empty arrangement plays the pattern instead of silence");
    }

    // Saving, and laying out the song.
    {
        auto bank = emptyBank();
        bank->arrangement.length = 3;
        bank->arrangement.cells[7][2] = 9;
        bank->arrangement.cells[0][0] = 0;
        Bank loaded;
        const auto data = serialise (*bank);
        check (deserialise (data.data(), data.size(), loaded) && loaded.arrangement == bank->arrangement, "the arrangement is saved with the bank");

        bank->song[0] = { 0, 2 };
        bank->song[1] = { 1, 1 };
        bank->songLength = 2;
        bank->patterns[1].changeLength = 32;
        bank->arrangeSong();
        const auto& a = bank->arrangement;
        check (a.length == 4 && a.at (3, 0) == 0 && a.at (3, 1) == 0 && a.at (11, 2) == 1 && a.at (11, 3) == 1 && a.at (0, 4) == -1,
               "the song laid out as an arrangement (A01 twice, then A02 for two bars)");
    }
}
} // namespace

//==============================================================================
void runSequencerTests()
{
    testSteps();
    testSaving();
    testTiming();
    testFeel();
    testTracks();
    testSlideAndLocks();
    testClips();
}
