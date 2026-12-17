// Tests for the groovebox engine (Rhythmic Acid): the clock against the host's
// transport and on its own, the channel test pattern landing on exact samples
// whatever the block size, routing to the channels' own outputs and
// back to the main mix, MIDI notes through the default key zones, mute, pan,
// the sidechain level, and silence.

#include "TestFramework.h"
#include "TestSuites.h"

// These tests compare samples for exact equality on purpose.
#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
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
/** Drives the engine like a host: a transport that may run, blocks of any size,
    and everything recorded per output. */
struct Rig
{
    explicit Rig (double sampleRate = 48000.0) : fs (sampleRate)
    {
        engine.prepare (fs);
        for (int c = 8; c < activeChannels; ++c)   // these tests are about the first eight; the others are checked on their own
            settings.channels[(size_t) c].mute = true;
        sample = makeDefaultSample (fs);
        settings.sample = sample.get();
        for (auto& v : left) v.clear();
        for (auto& v : right) v.clear();
    }

    Engine engine;
    Settings settings;
    std::unique_ptr<SampleData> sample;
    std::unique_ptr<Bank> bank = makeDefaultBank();
    int pattern = numPatterns - 1;   // the channel test pattern
    double fs, bpm = 120.0;
    bool playing = true;
    double startBeat = 0.0;
    std::int64_t now = 0;
    std::vector<bool> outputAvailable = std::vector<bool> (maxChannels, true);
    std::vector<Note> pendingNotes;   // absolute sample positions in sampleOffset
    std::vector<Trigger> triggers;    // absolute sample positions
    std::vector<float> mainLeft, mainRight;
    std::array<std::vector<float>, maxChannels> left, right;
    std::function<float (std::int64_t)> sidechain;

    void run (std::int64_t samples, const std::function<int()>& blockSize)
    {
        while (samples > 0)
        {
            const int n = (int) std::min<std::int64_t> (blockSize(), samples);
            std::vector<float> ml ((size_t) n), mr ((size_t) n), sc ((size_t) n);
            std::array<std::vector<float>, maxChannels> cl, cr;
            Outputs out;
            out.mainLeft = ml.data();
            out.mainRight = mr.data();
            for (int c = 0; c < maxChannels; ++c)
            {
                cl[(size_t) c].assign ((size_t) n, 0.0f);
                cr[(size_t) c].assign ((size_t) n, 0.0f);
                if (outputAvailable[(size_t) c])
                {
                    out.left[(size_t) c] = cl[(size_t) c].data();
                    out.right[(size_t) c] = cr[(size_t) c].data();
                }
            }

            std::vector<Note> notes;
            for (const auto& note : pendingNotes)
                if (note.sampleOffset >= now && note.sampleOffset < now + n)
                    notes.push_back ({ (int) (note.sampleOffset - now), note.number, note.velocity, note.on });

            Timing timing;
            timing.hostPlaying = playing;
            timing.bpm = bpm;
            timing.hostBeat = startBeat + (double) now / fs * bpm / 60.0;

            const float* sidechainChannels[1] = { sc.data() };
            if (sidechain)
                for (int i = 0; i < n; ++i)
                    sc[(size_t) i] = sidechain (now + i);

            engine.process (settings, timing, bank.get(), pattern, notes.data(), (int) notes.size(), out, n,
                            sidechain ? sidechainChannels : nullptr, sidechain ? 1 : 0);

            for (int i = 0; i < engine.getNumTriggers(); ++i)
            {
                auto t = engine.getTrigger (i);
                t.sampleOffset += (int) now;
                triggers.push_back (t);
            }

            mainLeft.insert (mainLeft.end(), ml.begin(), ml.end());
            mainRight.insert (mainRight.end(), mr.begin(), mr.end());
            for (int c = 0; c < maxChannels; ++c)
            {
                left[(size_t) c].insert (left[(size_t) c].end(), cl[(size_t) c].begin(), cl[(size_t) c].end());
                right[(size_t) c].insert (right[(size_t) c].end(), cr[(size_t) c].begin(), cr[(size_t) c].end());
            }

            now += n;
            samples -= n;
        }
    }

    void run (std::int64_t samples, int blockSize = 256)
    {
        run (samples, [blockSize] { return blockSize; });
    }
};

double peakOf (const std::vector<float>& v, size_t from = 0, size_t to = SIZE_MAX)
{
    double peak = 0.0;
    for (size_t i = from; i < std::min (to, v.size()); ++i)
        peak = std::max (peak, (double) std::abs (v[i]));
    return peak;
}

bool allFinite (const Rig& rig)
{
    for (float x : rig.mainLeft)
        if (! std::isfinite (x))
            return false;
    return true;
}

/** Frequency from the zero crossings of a stretch of signal. */
double frequencyOf (const std::vector<float>& v, size_t from, size_t to, double fs)
{
    int crossings = 0;
    size_t first = 0, last = 0;
    for (size_t i = from + 1; i < to; ++i)
        if (v[i - 1] <= 0.0f && v[i] > 0.0f)
        {
            if (crossings == 0) first = i;
            last = i;
            ++crossings;
        }
    return crossings > 1 ? (crossings - 1) * fs / (double) (last - first) : 0.0;
}

//==============================================================================
void testZones()
{
    section ("Groovebox: channels and default key zones");

    check (roleOf (0) == Role::kick && roleOf (4) == Role::acid && roleOf (7) == Role::sampler && roleOf (8) == Role::rave
               && roleOf (10) == Role::space && roleOf (11) == Role::reserved,
           "eleven channels have roles, the twelfth is kept for later");
    check (std::string (channelName (5)) == "BASS" && std::string (channelName (9)) == "SCI-FI" && std::string (channelName (11)) == "CH 12", "channel names");
    check (noteTarget (36, 0.8f).channel == 0 && noteTarget (38, 0.8f).channel == 1
               && noteTarget (42, 0.8f).channel == 2 && noteTarget (45, 0.8f).channel == 3,
           "C1, D1, F#1 and A1 play the drums");
    check (noteTarget (37, 0.8f).channel == -1 && noteTarget (20, 0.8f).channel == -1 && noteTarget (100, 0.8f).channel == -1,
           "free keys do nothing");
    check (noteTarget (50, 0.8f).channel == 5 && noteTarget (64, 0.5f).channel == 4 && noteTarget (90, 0.8f).channel == 7,
           "C2-B2 bass, C3-B4 acid, C5-C6 sampler");
    check (noteTarget (64, 0.5f).layer == -1 && noteTarget (64, 100.0f / 127.0f).layer == 6, "hard hits on the acid zone add the pad");
}

void testChannelPatternTiming()
{
    section ("Groovebox: the channel test pattern against the host's clock");

    Rig rig;
    rig.run (48000 * 2 + 1); // one bar at 120 BPM, and the first sample of the next

    // 120 BPM at 48 kHz: a step is 6000 samples; channel c plays on step 2c.
    bool exact = rig.triggers.size() == 9;
    for (size_t i = 0; i < std::min<size_t> (8, rig.triggers.size()); ++i)
        exact = exact && rig.triggers[i].channel == (int) i && rig.triggers[i].sampleOffset == (int) i * 12000
                && rig.triggers[i].fromSequencer && rig.triggers[i].note == defaultNote ((int) i);
    check (exact, "every channel plays once per bar, on its own step, on the exact sample");
    check (rig.triggers.size() == 9 && rig.triggers[8].channel == 0 && rig.triggers[8].sampleOffset == 96000,
           "and the next bar starts on time");

    bool countsMatch = true;
    for (int c = 0; c < 8; ++c)
        countsMatch = countsMatch && rig.engine.getTriggerCount (c) == (c == 0 ? 2u : 1u);
    check (countsMatch, "the trigger counters (the editor's lights) count them");

    check (peakOf (rig.mainLeft) > 0.1 && peakOf (rig.mainRight) > 0.1 && allFinite (rig), "all of it plays on the main mix");
    bool ownSilent = true;
    for (int c = 0; c < maxChannels; ++c)
        ownSilent = ownSilent && peakOf (rig.left[(size_t) c]) == 0.0;
    check (ownSilent, "and the channels' own outputs stay silent");

    // The rave, sci-fi and space channels play on the second, fourth and sixth steps.
    {
        Rig all;
        for (int c = 8; c < activeChannels; ++c)
            all.settings.channels[(size_t) c].mute = false;
        all.run (48000);
        std::vector<int> late;
        for (const auto& t : all.triggers)
            if (t.channel >= 8)
                late.push_back (t.channel * 100000 + t.sampleOffset);
        check (late == std::vector<int> ({ 800000 + 6000, 900000 + 18000, 1000000 + 30000 }), "the rave, sci-fi and space channels play on steps 2, 4 and 6");
    }

    // The same at very different block sizes: identical to the sample.
    for (const int block : { 1, 64, 1000, 4096 })
    {
        Rig other;
        other.run (48000 * 2 + 1, block);
        check (other.mainLeft == rig.mainLeft && other.triggers.size() == rig.triggers.size(),
               "identical output with blocks of " + std::to_string (block) + " samples");
    }

    Rig random;
    std::mt19937 rng (7);
    random.run (48000 * 2 + 1, [&rng] { return std::uniform_int_distribution<int> (1, 3000) (rng); });
    check (random.mainLeft == rig.mainLeft, "and with blocks of random sizes");

    // An odd tempo and sample rate: steps never doubled or lost.
    Rig odd (44100.0);
    odd.bpm = 133.7;
    odd.run (44100 * 30, [&rng] { return std::uniform_int_distribution<int> (16, 2048) (rng); });
    const double stepSamples = 44100.0 * 60.0 / 133.7 / 4.0;
    bool spaced = ! odd.triggers.empty();
    for (size_t i = 0; i < odd.triggers.size(); ++i)
    {
        const double expected = (double) (2 * (std::int64_t) i) * stepSamples;
        spaced = spaced && std::abs (odd.triggers[i].sampleOffset - expected) <= 1.0;
    }
    const auto expectedCount = (size_t) std::ceil ((double) (44100 * 30) / (2.0 * stepSamples));
    check (spaced && odd.triggers.size() == expectedCount,
           "133.7 BPM at 44.1 kHz for 30 s: " + std::to_string (odd.triggers.size()) + " steps, none early, late, lost or doubled");
}

void testTransport()
{
    section ("Groovebox: transport stops, loops and the own clock");

    Rig stopped;
    stopped.playing = false;
    stopped.run (48000 * 3);
    check (stopped.triggers.empty() && peakOf (stopped.mainLeft) == 0.0, "the host stopped: nothing plays");
    check (! stopped.engine.isClockRunning(), "and the clock reports it");

    // The host loops the first beat: step 0 must play on every pass.
    Rig looped;
    int passes = 0;
    for (int i = 0; i < 4; ++i)
    {
        looped.startBeat = -(double) looped.now / 48000.0 * 2.0; // back to beat 0
        looped.run (24000);                                      // one beat
        passes += (int) std::count_if (looped.triggers.begin(), looped.triggers.end(), [] (const Trigger& t) { return t.channel == 0; });
        looped.triggers.clear();
    }
    check (passes == 4, "a host loop back to the start plays the first step again on every pass");

    // A position that lands a hair before or after a step boundary (host rounding).
    {
        Rig jitter;
        jitter.run (12000 - 1);       // up to just before the snare's step
        jitter.startBeat = 1.0e-12;  // the next block starts a tiny bit late
        jitter.run (1);
        jitter.startBeat = -2.0e-12; // and the one after a tiny bit early
        jitter.run (24000);
        const auto snares = std::count_if (jitter.triggers.begin(), jitter.triggers.end(), [] (const Trigger& t) { return t.channel == 1; });
        check (jitter.triggers.size() == 3 && snares == 1, "rounding in the host's position neither doubles nor loses a step");
    }

    // Own clock (the standalone app, or a stopped host).
    Rig own;
    own.playing = false;
    own.settings.ownClock = true;
    own.settings.ownTempo = 150.0;
    own.run (48000 * 2);
    const double step = 48000.0 * 60.0 / 150.0 / 4.0;
    bool ownSpaced = own.triggers.size() >= 4;
    for (size_t i = 0; i < own.triggers.size(); ++i)
        ownSpaced = ownSpaced && std::abs (own.triggers[i].sampleOffset - 2.0 * step * (double) i) <= 1.0;
    check (ownSpaced && own.engine.isOwnClockRunning(), "the own clock runs at its own tempo, starting from the first step");

    own.settings.ownClock = false;
    own.triggers.clear();
    own.run (48000);
    own.settings.ownClock = true;
    own.run (100);
    check (! own.triggers.empty() && own.triggers.front().channel == 0, "stopped and started again, it starts from the top");

    own.playing = true;
    own.triggers.clear();
    own.run (48000);
    check (! own.engine.isOwnClockRunning() && own.engine.isClockRunning(), "the host's transport takes over when it runs");

    Rig off;
    off.pattern = 1; // an empty pattern
    off.run (48000 * 2);
    check (off.triggers.empty() && peakOf (off.mainLeft) == 0.0, "an empty pattern: the clock runs silently");
}

void testRouting()
{
    section ("Groovebox: outputs");

    Rig rig;
    rig.settings.channels[1].ownOutput = true; // snare to its own output
    rig.settings.channels[4].ownOutput = true; // acid to its own output
    rig.outputAvailable[4] = false;            // ... but the host has that one off
    rig.run (48000 * 2);

    const size_t snareFrom = 12000, snareTo = 24000;
    check (peakOf (rig.left[1], snareFrom, snareTo) > 0.05 && peakOf (rig.right[1], snareFrom, snareTo) > 0.05,
           "a channel set to its own output plays there");
    check (peakOf (rig.mainLeft, snareFrom + 64, snareTo) < 0.1 * peakOf (rig.left[1], snareFrom, snareTo),
           "and not on the main mix (what is left there is the kick fading)");
    check (peakOf (rig.mainLeft, 48000, 60000) > 0.05, "a channel set to its own output that the host has off falls back to the main mix");
    check (peakOf (rig.left[0]) == 0.0 && peakOf (rig.left[4]) == 0.0, "other own outputs stay silent");

    // Mute and pan
    Rig muted;
    muted.settings.channels[0].mute = true;
    muted.run (12000);
    check (peakOf (muted.mainLeft) == 0.0 && muted.triggers.empty() && muted.engine.getTriggerCount (0) == 0,
           "a muted channel is silent and reports no triggers");

    Rig panned;
    panned.settings.channels[0].params[paramPan] = 0.0f;
    panned.run (12000);
    check (peakOf (panned.mainLeft) > 0.3 && peakOf (panned.mainRight) < 1.0e-6, "pan hard left");

    Rig quiet;
    quiet.settings.channels[0].params[paramLevel] = levelNormalised (20.0f * std::log10 (0.5f));
    quiet.run (12000);
    Rig loud;
    loud.run (12000);
    check (std::abs (peakOf (quiet.mainLeft) / peakOf (loud.mainLeft) - 0.5) < 1.0e-4, "channel level");

    Rig master;
    master.settings.master = 0.25f;
    master.run (12000);
    check (std::abs (peakOf (master.mainLeft) / peakOf (loud.mainLeft) - 0.25) < 1.0e-4, "master level");

    // Meters: a channel's peak after its fader, taken once.
    const float kickMeter = loud.engine.takeChannelPeak (0);
    check (std::abs (kickMeter - peakOf (loud.mainLeft)) < 0.02f * kickMeter && loud.engine.takeChannelPeak (0) == 0.0f
               && loud.engine.takeChannelPeak (5) == 0.0f && muted.engine.takeChannelPeak (0) == 0.0f,
           "a channel's meter reads its peak after the fader (once; silent and muted channels read nothing)");
    const float quietMeter = quiet.engine.takeChannelPeak (0);
    check (std::abs (quietMeter / kickMeter - 0.5f) < 0.01f, "and follows the fader");
}

void testNotes()
{
    section ("Groovebox: MIDI notes");

    Rig rig;
    rig.playing = false;
    rig.pendingNotes = { { 1000, 69, 0.6f, true },    // A3 on the acid zone (440 Hz), softly: no pad layer
                         { 30000, 36, 0.9f, true },   // C1: kick
                         { 60000, 50, 0.8f, true },   // D2: bass
                         { 90000, 37, 0.8f, true } }; // a free key
    rig.run (110000, 333);

    check (rig.triggers.size() == 3, "three notes play, the free key does not");
    check (rig.triggers.size() == 3 && rig.triggers[0].channel == 4 && rig.triggers[0].sampleOffset == 1000
               && rig.triggers[1].channel == 0 && rig.triggers[1].sampleOffset == 30000
               && rig.triggers[2].channel == 5 && ! rig.triggers[0].fromSequencer,
           "on the right channel, on the right sample");
    check (peakOf (rig.mainLeft, 0, 1000) == 0.0 && peakOf (rig.mainLeft, 1000, 1010) > 0.0, "the sound starts exactly at the note");

    const double hz = frequencyOf (rig.mainLeft, 2000, 12000, 48000.0);
    check (std::abs (hz - 440.0) < 2.0, "A3 plays at 440 Hz (" + std::to_string (hz) + ")");

    Rig layered;
    layered.playing = false;
    layered.pendingNotes = { { 0, 64, 1.0f, true } };
    layered.run (1000);
    check (layered.triggers.size() == 2 && layered.triggers[1].channel == 6, "a hard hit on the acid zone plays the pad too");

    // Its key-up ends the pad as well (a note-off has no velocity to say it was a hard hit).
    Rig hard;
    hard.playing = false;
    hard.settings.channels[6].ownOutput = true;
    hard.pendingNotes = { { 0, 64, 1.0f, true }, { 4800, 64, 0.0f, false } };
    hard.run (48000 * 3);
    check (peakOf (hard.left[6], 0, 4800) > 0.01 && peakOf (hard.left[6], 48000 * 2) < 1.0e-4,
           "and the key-up ends the pad's note too, so nothing hangs on");

    // Note-off shortens a pitched note
    Rig held, released;
    for (auto* r : { &held, &released })
    {
        r->playing = false;
        r->pendingNotes = { { 0, 50, 0.8f, true } };
    }
    released.pendingNotes.push_back ({ 2400, 50, 0.0f, false });
    held.run (24000);
    released.run (24000);
    check (peakOf (released.mainLeft, 12000) < 0.01 * peakOf (held.mainLeft, 12000), "a note-off releases a pitched channel");

    // Notes and steps in the same block keep their order.
    Rig both;
    both.pendingNotes = { { 3000, 36, 0.8f, true } };
    both.run (12001, 12001);
    check (both.triggers.size() == 3 && both.triggers[0].sampleOffset == 0 && both.triggers[1].sampleOffset == 3000
               && both.triggers[2].sampleOffset == 12000,
           "steps and notes in one block play in time order");
}

void testSidechainAndSilence()
{
    section ("Groovebox: sidechain and silence");

    Rig rig;
    rig.playing = false;
    rig.sidechain = [] (std::int64_t i) { return 0.5f * (float) std::sin (0.05 * (double) i); };
    rig.run (4800);
    const float peak = rig.engine.takeSidechainPeak();
    check (std::abs (peak - 0.5f) < 0.01f, "the sidechain level is measured");
    check (rig.engine.takeSidechainPeak() == 0.0f, "and reset when it is read");
    check (peakOf (rig.mainLeft) == 0.0, "the sidechain never reaches the outputs");

    // The sidechain may share its buffer with the outputs, as in a plugin.
    Engine engine;
    engine.prepare (48000.0);
    std::vector<float> shared (512, 0.25f), other (512, 0.0f);
    Outputs out;
    out.mainLeft = shared.data();
    out.mainRight = other.data();
    const float* sc[1] = { shared.data() };
    Settings s;
    engine.process (s, Timing {}, nullptr, 0, nullptr, 0, out, 512, sc, 1);
    check (engine.takeSidechainPeak() == 0.25f && peakOf (shared) == 0.0, "a sidechain that shares the output buffer is read before it is cleared");

    Rig tail;
    for (auto& ch : tail.settings.channels)   // the engine's own sounds (the sends' tails are tested with the mix)
        ch.params[(size_t) paramDelaySend] = ch.params[(size_t) paramReverbSend] = 0.0f;
    tail.run (48000 * 2);
    tail.playing = false;
    tail.run (48000 * 4);
    const auto& l = tail.mainLeft;
    bool exactSilence = true;
    for (size_t i = l.size() - 48000; i < l.size(); ++i)
        exactSilence = exactSilence && l[i] == 0.0f;
    check (exactSilence, "after the last sound has faded the output is exactly silent");
}

void testInstruments()
{
    section ("Groovebox: any instrument on any channel");

    check (std::string (instrumentName (Role::acid)) == "ACID" && std::string (instrumentName (Role::reserved)) == "EMPTY"
               && defaultNote (Role::kick) == 36 && defaultNote (Role::acid) == 57,
           "instruments have names and notes of their own");
    check (std::string (paramName (paramColor, Role::acid)) == "Wave" && std::string (modelName (Role::rave, 0)) == "Hoover"
               && hasModels (Role::space) && ! hasModels (Role::acid)
               && std::abs (defaultValue (paramColor, Role::kick) - defaultValue (paramColor, 0)) < 1.0e-6f,
           "names, models and defaults go by the instrument");

    // The key zones play the first channel with the zone's instrument.
    auto roles = defaultRoles();
    roles[4] = Role::reserved;
    roles[11] = Role::acid;
    roles[3] = Role::kick;
    check (noteTarget (64, 0.5f, roles).channel == 11 && noteTarget (36, 0.8f, roles).channel == 0
               && noteTarget (45, 0.8f, roles).channel == -1 && noteTarget (64, 1.0f, roles).layer == 6,
           "key zones follow the instruments (the acid moved to channel 12, no perc left)");
    roles[6] = Role::acid;
    check (noteTarget (64, 1.0f, roles).channel == 6 && noteTarget (64, 1.0f, roles).layer == -1, "a zone never plays one channel twice");

    // A second acid on channel 12, next to the first: both play their own steps.
    const auto twoAcids = [] (Rig& rig)
    {
        rig.settings.channels[11].role = Role::acid;
        for (int c = 0; c < maxChannels; ++c)
            rig.settings.channels[(size_t) c].params = [c, &rig]
            {
                std::array<float, numParams> params {};
                for (int k = 0; k < numParams; ++k)
                    params[(size_t) k] = defaultValue (k, rig.settings.channels[(size_t) c].role);
                return params;
            }();
        auto& p = rig.bank->patterns[0];
        p.clear();
        for (const auto [channel, step, note] : { std::array<int, 3> { 4, 0, 57 }, std::array<int, 3> { 11, 8, 69 } })
        {
            auto& st = p.tracks[(size_t) channel].steps[(size_t) step];
            st.setFlag (Step::trigFlag, true);
            st.note = (std::uint8_t) note;
            st.length = 48;
        }
        rig.pattern = 0;
    };

    Rig rig;
    twoAcids (rig);
    rig.settings.channels[11].ownOutput = true;
    rig.run (48000 + 24000);
    bool first = false, second = false;
    for (const auto& t : rig.triggers)
    {
        first = first || (t.channel == 4 && t.note == 57 && t.sampleOffset == 0);
        second = second || (t.channel == 11 && t.note == 69 && t.sampleOffset == 48000);
    }
    check (first && second, "two acid channels both play their steps");
    const double hz = frequencyOf (rig.left[11], 49000, 60000, 48000.0);
    check (peakOf (rig.left[11], 0, 48000) == 0.0 && peakOf (rig.left[11], 48000) > 0.05 && std::abs (hz - 440.0) < 3.0,
           "the second one is an acid of its own, on its own output (" + std::to_string (hz) + " Hz)");

    Rig cv;
    twoAcids (cv);
    cv.settings.channels[4].mute = true;
    cv.settings.channels[11].ownOutput = true;
    cv.settings.cvChannel = 0;
    cv.run (48000 + 12000);
    check (peakOf (cv.mainLeft, 48000) > 0.05, "while CV uses channel 12's output, channel 12 plays on the main mix");

    // Switching while a note sounds: the old instrument stops, and the acid zone goes quiet when no acid is left.
    Rig live;
    live.playing = false;
    live.settings.channels[4].ownOutput = true;   // (dry: the delay's echoes of the note go on, as they should)
    live.pendingNotes = { { 0, 69, 0.6f, true }, { 14400, 69, 0.6f, true } };
    live.run (4800);
    const bool sounded = peakOf (live.left[4]) > 0.05;
    live.settings.channels[4].role = Role::reserved;
    live.run (19200);
    check (sounded && peakOf (live.left[4], 4800) == 0.0 && live.triggers.size() == 1,
           "an emptied channel stops at once, and its zone plays nothing");
    live.settings.channels[4].role = Role::bass;
    live.pendingNotes = { { 24000, 50, 0.8f, true } };
    live.run (12000);
    check (live.triggers.size() == 2 && live.triggers[1].channel == 4 && peakOf (live.left[4], 24000) > 0.01,
           "a channel switched to bass plays, and leads the bass zone (it comes before the old bass)");
}
} // namespace

//==============================================================================
void runGrooveboxTests()
{
    testZones();
    testChannelPatternTiming();
    testTransport();
    testRouting();
    testNotes();
    testSidechainAndSilence();
    testInstruments();
}
