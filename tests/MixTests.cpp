// Tests for Rhythmic Acid's mix: the delay echoes on the beat (and ping-pongs),
// the reverb has a tail and then rests exactly, channels on their own outputs
// stay dry, the kick ducks other channels, solo, the input channel and its
// sends, the tight lows, the compressor and the limiter, and all of it the same
// at any block size.

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"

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

/** The engine with no pattern playing, notes at absolute sample positions, and every output recorded. */
struct MixRig
{
    Engine engine;
    Settings settings;
    std::vector<Note> notes;                         // sampleOffset = absolute position
    std::function<float (std::int64_t)> input;       // the sidechain
    std::vector<float> left, right, ownLeft, ownRight;
    int ownChannel = -1;                             // the channel whose own output is connected
    std::int64_t now = 0;

    MixRig()
    {
        engine.prepare (fs);
        for (auto& ch : settings.channels)   // start dry: each test turns on what it checks
        {
            ch.params[(size_t) paramDelaySend] = ch.params[(size_t) paramReverbSend] = 0.0f;
            ch.params[(size_t) paramDuck] = 0.0f;
        }
    }

    void run (int samples, const std::function<int()>& blockSize)
    {
        while (samples > 0)
        {
            const int n = std::min (samples, blockSize());
            std::vector<float> l ((size_t) n), r ((size_t) n), ol ((size_t) n), orr ((size_t) n), sl ((size_t) n), sr ((size_t) n);
            Outputs out;
            out.mainLeft = l.data();
            out.mainRight = r.data();
            if (ownChannel >= 0)
            {
                out.left[(size_t) ownChannel] = ol.data();
                out.right[(size_t) ownChannel] = orr.data();
            }
            std::vector<Note> block;
            for (const auto& note : notes)
                if (note.sampleOffset >= now && note.sampleOffset < now + n)
                    block.push_back ({ (int) (note.sampleOffset - now), note.number, note.velocity, note.on });
            for (int i = 0; i < n && input; ++i)
                sl[(size_t) i] = sr[(size_t) i] = input (now + i);
            const float* side[2] = { sl.data(), sr.data() };
            engine.process (settings, Timing {}, nullptr, 0, block.data(), (int) block.size(), out, n,
                            input ? side : nullptr, input ? 2 : 0);
            left.insert (left.end(), l.begin(), l.end());
            right.insert (right.end(), r.begin(), r.end());
            ownLeft.insert (ownLeft.end(), ol.begin(), ol.end());
            ownRight.insert (ownRight.end(), orr.begin(), orr.end());
            now += n;
            samples -= n;
        }
    }

    void run (int samples, int block = 512) { run (samples, [block] { return block; }); }
};

Note on (std::int64_t at, int number, float velocity = 0.8f) { return { (int) at, number, velocity, true }; }
Note off (std::int64_t at, int number) { return { (int) at, number, 0.0f, false }; }

double peakIn (const std::vector<float>& v, size_t from, size_t to)
{
    double p = 0.0;
    for (size_t i = from; i < to && i < v.size(); ++i)
        p = std::max (p, (double) std::abs (v[i]));
    return p;
}

double rmsIn (const std::vector<float>& v, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to; ++i)
        sum += (double) v[i] * v[i];
    return std::sqrt (sum / (double) std::max<size_t> (1, to - from));
}

/** The first sample from `from` louder than `threshold`. */
size_t onset (const std::vector<float>& v, size_t from, double threshold)
{
    for (size_t i = from; i < v.size(); ++i)
        if (std::abs (v[i]) > threshold)
            return i;
    return v.size();
}

//==============================================================================
void testSends()
{
    section ("Mix: delay and reverb sends");

    // A closed hat into a quarter-note digital delay at 120 BPM: the echo comes half a second later.
    {
        MixRig rig;
        rig.settings.channels[2].params[(size_t) paramDelaySend] = 1.0f;
        rig.settings.mix.delayType = 0;
        rig.settings.mix.delayTime = 1;          // 1/4
        rig.settings.mix.delayFeedback = 0.0f;
        rig.settings.mix.delayTone = 1.0f;
        rig.notes = { on (1000, 42) };
        rig.run (40000);
        const double hit = peakIn (rig.left, 0, 20000);
        const size_t first = onset (rig.left, 0, 0.3 * hit), echo = onset (rig.left, 20000, 0.3 * hit);
        check (hit > 0.05 && echo >= first && std::abs ((double) (echo - first) - 24000.0) <= 3.0,
               "a quarter-note delay at 120 BPM repeats " + std::to_string ((long) (echo - first)) + " samples later");
    }

    // Ping-pong: the first repeat on the left only, the second on the right.
    {
        MixRig rig;
        rig.settings.channels[2].params[(size_t) paramDelaySend] = 1.0f;
        rig.settings.mix.delayType = 2;
        rig.settings.mix.delayTime = 1;
        rig.settings.mix.delayFeedback = 0.6f;
        rig.notes = { on (1000, 42) };
        rig.run (80000);
        const double firstLeft = peakIn (rig.left, 24000, 30000), firstRight = peakIn (rig.right, 24000, 30000);
        const double secondLeft = peakIn (rig.left, 48000, 54000), secondRight = peakIn (rig.right, 48000, 54000);
        check (firstLeft > 0.02 && firstRight < 0.1 * firstLeft && secondRight > 0.01 && secondLeft < 0.1 * secondRight,
               "ping-pong: left, then right");
    }

    // The reverb has a tail; with a short decay it then rests and adds exactly nothing.
    {
        const auto snare = [] (float send, int seconds)
        {
            MixRig rig;
            rig.settings.channels[1].params[(size_t) paramReverbSend] = send;
            rig.settings.mix.reverbType = 0;   // room
            rig.settings.mix.reverbDecay = 0.2f;
            rig.notes = { on (0, 38), on ((std::int64_t) fs * seconds, 38) };
            rig.run ((int) fs * seconds + 48000);
            return rig.left;
        };
        const auto wet = snare (1.0f, 12), dry = snare (0.0f, 12);
        bool silent = true;
        for (size_t i = (size_t) fs * 11; i < (size_t) fs * 12; ++i)
            silent = silent && wet[i] == 0.0f;
        const double tail = rmsIn (wet, 9600, 19200), none = rmsIn (dry, 9600, 19200);
        check (tail > 2.0 * none && silent, "the reverb has a tail, then rests: exactly silent");

        const size_t again = (size_t) fs * 12;
        const double second = rmsIn (wet, again + 9600, again + 19200);
        check (std::abs (second - tail) < 0.2 * tail, "and wakes again on the next note");
    }

    // A channel on its own output stays dry: nothing reaches the sends.
    {
        MixRig rig;
        rig.ownChannel = 1;
        rig.settings.channels[1].ownOutput = true;
        rig.settings.channels[1].params[(size_t) paramReverbSend] = 1.0f;
        rig.settings.channels[1].params[(size_t) paramDelaySend] = 1.0f;
        rig.notes = { on (0, 38) };
        rig.run (48000);
        check (peakIn (rig.ownLeft, 0, 48000) > 0.05 && peakIn (rig.left, 0, 48000) == 0.0, "a channel on its own output is dry, and the main mix silent");
    }

    // Shimmer and tape work too.
    {
        MixRig rig;
        rig.settings.channels[1].params[(size_t) paramReverbSend] = 1.0f;
        rig.settings.channels[1].params[(size_t) paramDelaySend] = 1.0f;
        rig.settings.mix.reverbType = 4;
        rig.settings.mix.delayType = 3;
        rig.notes = { on (0, 38) };
        rig.run (96000);
        bool finite = true;
        for (float x : rig.left)
            finite = finite && std::isfinite (x);
        check (finite && rmsIn (rig.left, 48000, 96000) > 1.0e-4 && peakIn (rig.left, 0, 96000) < 1.0, "shimmer reverb and tape delay sound, and stay in range");
    }
}

void testDuckingAndSolo()
{
    section ("Mix: ducking, solo, input channel, compressor, limiter");

    // A held bass note; kicks on their own output. Without ducking the main mix is the bass alone.
    const auto bassWithKicks = [] (float duck)
    {
        MixRig rig;
        rig.ownChannel = 0;
        rig.settings.channels[0].ownOutput = true;
        rig.settings.channels[5].params[(size_t) paramDuck] = duck;
        rig.notes = { on (0, 52), on (24000, 36), on (48000, 36) };
        rig.run (72000);
        return rig.left;
    };
    const auto plain = [] ()
    {
        MixRig rig;
        rig.notes = { on (0, 52) };
        rig.run (72000);
        return rig.left;
    }();
    const auto undisturbed = bassWithKicks (0.0f);
    const auto ducked = bassWithKicks (0.8f);
    check (undisturbed == plain, "Duck at 0: the kick changes nothing");
    const double before = rmsIn (ducked, 20000, 24000), during = rmsIn (ducked, 24600, 25600), later = rmsIn (ducked, 44000, 48000);
    check (during < 0.35 * before && later > 0.85 * before,
           "Duck at 80 %: the bass dips right after each kick (" + std::to_string (during / before) + ") and comes back");

    // Solo: only the soloed channel plays (the same as muting all the others).
    {
        MixRig solo, muted;
        solo.settings.channels[1].solo = true;
        for (int c = 0; c < activeChannels; ++c)
            muted.settings.channels[(size_t) c].mute = c != 1;
        for (auto* rig : { &solo, &muted })
        {
            rig->notes = { on (0, 36), on (0, 38), on (0, 42), on (0, 57) };
            rig->run (24000);
        }
        check (solo.left == muted.left && peakIn (solo.left, 0, 24000) > 0.05, "solo plays only that channel");
    }

    // The input channel: at unity in the middle it is the input; panned left it leaves the right.
    {
        MixRig rig;
        rig.settings.mix.inputLevel = 1.0f;
        rig.input = [] (std::int64_t i) { return 0.5f * (float) std::sin ((double) i * 0.01); };
        rig.run (24000);
        double worst = 0.0;
        for (size_t i = 9600; i < 24000; ++i)
            worst = std::max (worst, (double) std::abs (rig.left[i] - rig.input ((std::int64_t) i)));
        check (worst < 1.0e-5, "the input channel plays the sidechain into the main mix");

        MixRig panned;
        panned.settings.mix.inputLevel = 1.0f;
        panned.settings.mix.inputPan = -1.0f;
        panned.input = rig.input;
        panned.run (24000);
        check (peakIn (panned.right, 4800, 24000) < 1.0e-6 && peakIn (panned.left, 4800, 24000) > 0.6, "panned left, it leaves the right side");

        MixRig sendOnly;
        sendOnly.settings.mix.inputReverb = 1.0f;
        sendOnly.input = [] (std::int64_t i) { return i < 4800 ? 0.5f * (float) std::sin ((double) i * 0.05) : 0.0f; };
        sendOnly.run (48000);
        check (rmsIn (sendOnly.left, 9600, 30000) > 1.0e-4, "its reverb send works with its level at zero (sent before the level)");

        MixRig unused;
        unused.input = rig.input;
        unused.run (24000);
        check (peakIn (unused.left, 0, 24000) == 0.0, "and with no level or send, the input is not heard");
    }

    // The limiter keeps a loud mix under its ceiling; without it, it goes over.
    {
        const auto loud = [] (bool limit)
        {
            MixRig rig;
            rig.settings.master = 4.0f;
            rig.settings.mix.limiter = limit;
            rig.notes = { on (0, 36, 1.0f), on (0, 38, 1.0f), on (0, 57, 1.0f), on (0, 48, 1.0f) };
            rig.run (24000);
            return std::max (peakIn (rig.left, 0, 24000), peakIn (rig.right, 0, 24000));
        };
        const double limited = loud (true), open = loud (false);
        check (limited <= Limiter::defaultCeiling + 1.0e-6 && open > 1.0, "the limiter holds " + std::to_string (open) + " under -0.2 dBFS");
    }

    // The compressor evens the mix out: loud hits come down against quiet ones.
    {
        const auto balance = [] (float amount)
        {
            MixRig rig;
            rig.settings.mix.compressor = amount;
            rig.settings.mix.limiter = false;
            rig.notes = { on (0, 57, 1.0f), on (24000, 57, 0.25f) };   // the pad: loud, then quiet
            rig.run (48000);
            return rmsIn (rig.left, 4800, 19200) / rmsIn (rig.left, 28800, 43200);
        };
        const double open = balance (0.0f), squeezed = balance (1.0f);
        check (squeezed < 0.7 * open, "the compressor brings loud and quiet closer (" + std::to_string (open) + " -> " + std::to_string (squeezed) + ")");
    }
}

void testInserts()
{
    section ("Mix: insert effects");

    const auto acid = [] (int type, float mix, int block = 512)
    {
        MixRig rig;
        rig.settings.ownClock = true;   // (the music plays)
        rig.settings.channels[4].params[(size_t) paramInsert] = choiceNormalised (paramInsert, type);
        rig.settings.channels[4].params[(size_t) paramInsertMix] = mix;
        rig.notes = { on (0, 64, 0.6f), off (9000, 64), on (12000, 67, 0.6f), off (21000, 67), on (24000, 60, 0.6f), off (33000, 60) };   // (soft: no pad)
        rig.run (48000 * 2, [block] { return block; });
        return rig.left;
    };
    const auto plain = acid (insertOff, 0.5f);
    check (acid (insertChorus, 0.0f) == plain, "an insert at 0 % changes nothing");
    bool all = true;
    for (int t = insertChorus; t < numInsertTypes; ++t)
        all = all && acid (t, 1.0f) != plain;
    check (all, "chorus, phaser, distortion, bitcrusher and freeze each change the sound");

    // Freeze holds the sound after the notes have gone.
    const auto frozen = acid (insertFreeze, 1.0f);
    double held = 0.0;
    for (size_t i = 72000; i < 96000; ++i)
        held = std::max (held, (double) std::abs (frozen[i]));
    double dry = 0.0;
    for (size_t i = 72000; i < 96000; ++i)
        dry = std::max (dry, (double) std::abs (plain[i]));
    check (held > 10.0 * dry && held > 0.001, "freeze holds the acid line's sound after it has stopped, while the clock runs");

    // When the music stops (no clock, no key held), freeze lets go: nothing is left hanging.
    {
        MixRig rig;
        rig.settings.ownClock = true;
        rig.settings.channels[4].params[(size_t) paramInsert] = choiceNormalised (paramInsert, insertFreeze);
        rig.settings.channels[4].params[(size_t) paramInsertMix] = 1.0f;
        rig.notes = { on (0, 64, 0.6f), off (9000, 64) };
        rig.run (96000);
        const double before = peakIn (rig.left, 72000, 96000);
        rig.settings.ownClock = false;
        rig.run (48000 * 2);
        check (before > 0.001 && peakIn (rig.left, 96000 + 24000, 96000 * 2) < 1.0e-5, "and fades out at once when the music stops");
    }
    check (acid (insertPhaser, 0.7f, 1) == acid (insertPhaser, 0.7f, 512), "inserts render the same at any block size");
}

void testMixBlockSizes()
{
    section ("Mix: the same at any block size");

    const auto render = [] (const std::function<int()>& block)
    {
        MixRig rig;
        for (int c = 0; c < activeChannels; ++c)
        {
            rig.settings.channels[(size_t) c].params[(size_t) paramDelaySend] = 0.3f;
            rig.settings.channels[(size_t) c].params[(size_t) paramReverbSend] = 0.3f;
            rig.settings.channels[(size_t) c].params[(size_t) paramDuck] = c == 0 ? 0.0f : 0.6f;
        }
        rig.settings.mix.compressor = 0.5f;
        rig.settings.mix.tightLow = true;
        rig.settings.mix.inputLevel = 0.5f;
        rig.settings.mix.inputReverb = 0.2f;
        rig.settings.mix.inputDuck = 0.5f;
        rig.input = [] (std::int64_t i) { return 0.2f * (float) std::sin ((double) i * 0.003); };
        for (int b = 0; b < 4; ++b)
            for (int note : { 36, 38, 42, 45, 57, 64 })
                rig.notes.push_back (on (b * 12000 + note * 37, note));
        rig.run (96000, block);
        return rig.left;
    };
    const auto reference = render ([] { return 512; });
    std::mt19937 rng (5);
    check (render ([] { return 1; }) == reference && render ([] { return 777; }) == reference
               && render ([&rng] { return std::uniform_int_distribution<int> (1, 2000) (rng); }) == reference,
           "sends, ducking, input, tight lows, compressor: identical with blocks of 1, 777 and random sizes");
}

void testTightLow()
{
    section ("Mix: tight lows");

    // Runs a stereo signal through the tight lows in blocks of `block` samples.
    const auto run = [] (const std::function<float (int, int)>& signal, int samples, int block = 512)
    {
        TightLow tight;
        tight.prepare (fs);
        std::vector<float> left ((size_t) samples), right ((size_t) samples);
        for (int i = 0; i < samples; ++i)
        {
            left[(size_t) i] = signal (0, i);
            right[(size_t) i] = signal (1, i);
        }
        for (int pos = 0; pos < samples; pos += block)
            tight.process (left.data() + pos, right.data() + pos, std::min (block, samples - pos));
        return std::make_pair (left, right);
    };
    const auto sine = [] (double hz, float level = 0.5f) { return [hz, level] (int, int i) { return level * (float) std::sin (2.0 * 3.141592653589793 * hz * i / fs); }; };
    const auto rmsOf = [] (const std::vector<float>& v, size_t from, size_t to)
    {
        double s = 0.0;
        for (size_t i = from; i < to; ++i)
            s += (double) v[i] * v[i];
        return std::sqrt (s / (double) (to - from));
    };
    const size_t settled = 24000, end = 72000;

    const auto subsonic = run (sine (14.0), (int) end);
    const auto sub = run (sine (45.0), (int) end);
    check (rmsOf (subsonic.first, settled, end) < 0.1 * 0.5 / std::sqrt (2.0)
               && rmsOf (sub.first, settled, end) > 0.95 * 0.5 / std::sqrt (2.0),
           "nothing below 28 Hz (14 Hz falls by more than 20 dB); 45 Hz passes");

    // A bass panned hard left comes out in the middle; a 1 kHz line panned left stays left.
    const auto leftOnly = [] (double hz) { return [hz] (int side, int i) { return side == 0 ? 0.5f * (float) std::sin (2.0 * 3.141592653589793 * hz * i / fs) : 0.0f; }; };
    const auto bass = run (leftOnly (50.0), (int) end), lead = run (leftOnly (1000.0), (int) end);
    std::vector<float> difference (end);
    for (size_t i = 0; i < end; ++i)
        difference[i] = bass.first[i] - bass.second[i];
    check (rmsOf (difference, settled, end) < 0.1 * rmsOf (bass.first, settled, end)
               && rmsOf (lead.second, settled, end) < 0.03 * rmsOf (lead.first, settled, end),
           "below 110 Hz the bass is mono (a bass panned left plays in the middle); above, the stereo stays");

    // Exactly nothing in, exactly nothing out; after a sound it rests exactly.
    const auto burst = run ([] (int, int i) { return i < 4800 ? 0.5f * (float) std::sin (i * 0.01) : 0.0f; }, 96000);
    bool quiet = true;
    for (size_t i = 4800 + 24000; i < 96000; ++i)
        quiet = quiet && burst.first[i] == 0.0f && burst.second[i] == 0.0f;
    const auto silence = run ([] (int, int) { return 0.0f; }, 9600);
    bool silent = true;
    for (float x : silence.first)
        silent = silent && x == 0.0f;
    check (quiet && silent, "silent in, exactly silent out; after a sound it rests within half a second");

    const auto signal = [] (int side, int i) { return (float) std::sin (i * (side == 0 ? 0.004 : 0.0047)) * (i % 30000 < 20000 ? 0.4f : 0.0f); };
    const auto reference = run (signal, 96000, 512);
    check (run (signal, 96000, 1) == reference && run (signal, 96000, 333) == reference, "the same at any block size");
}
} // namespace

void runMixTests()
{
    testSends();
    testDuckingAndSolo();
    testInserts();
    testMixBlockSizes();
    testTightLow();
}
