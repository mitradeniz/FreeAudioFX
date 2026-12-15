// Tests for Rhythmic Acid's sampler: slices play exactly the right part of the
// sample, pitch, reverse, Start, Decay, Lo-Fi and the time-stretch do what they
// say, other sample rates play at the right speed, a new note chokes the last,
// and the recorder starts on the bar, keeps the asked length and resamples the
// groovebox's own output.

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"
#include "groovebox/Machines.h"
#include "groovebox/Sampler.h"

#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using testing::check;
using testing::section;
using namespace oap::groovebox;

namespace
{
constexpr double fs = 48000.0;
constexpr float level = 0.8f * 0.5f;   // velocity 0.8 at the sampler's own level

/** A sample whose every value is different, so where it plays from can be checked exactly. */
SampleData rampSample (int length, double rate = fs)
{
    SampleData s;
    s.sampleRate = rate;
    for (int i = 0; i < length; ++i)
    {
        s.left.push_back ((float) i / (float) length - 0.5f);
        s.right.push_back (0.5f - (float) i / (float) length);
    }
    return s;
}

SampleData sineSample (double hz, double seconds, double rate = fs)
{
    SampleData s;
    s.sampleRate = rate;
    for (int i = 0; i < (int) (seconds * rate); ++i)
        s.left.push_back ((float) std::sin (6.283185307179586 * hz * i / rate) * 0.8f);
    s.right = s.left;
    return s;
}

struct Played
{
    std::vector<float> left, right;
};

Played play (const SampleData& sample, SamplerSettings settings, std::vector<std::pair<int, int>> notes, int samples,
             MachineControls controls = {}, int block = 32)
{
    auto m = makeMachine (Role::sampler);
    m->prepare (fs);
    m->setSample (&sample, settings);
    controls.color = controls.color == 0.5f ? 0.0f : controls.color;   // Start at the slice's start unless asked
    controls.shape = controls.shape == 0.5f ? 0.0f : controls.shape;   // and clean
    Played out;
    out.left.assign ((size_t) samples, 0.0f);
    out.right.assign ((size_t) samples, 0.0f);
    for (int pos = 0; pos < samples; pos += block)
    {
        for (const auto& [at, number] : notes)
            if (at >= pos && at < pos + block)
            {
                NoteStart n;
                n.note = number;
                n.velocity = 0.8f;
                m->noteOn (n, controls);
            }
        m->render (out.left.data() + pos, out.right.data() + pos, std::min (block, samples - pos), controls);
    }
    return out;
}

int lastSound (const std::vector<float>& v)
{
    for (int i = (int) v.size() - 1; i >= 0; --i)
        if (v[(size_t) i] != 0.0f)
            return i;
    return -1;
}

double maxError (const std::vector<float>& got, int from, int to, const std::function<float (int)>& expected)
{
    double worst = 0.0;
    for (int i = from; i < to; ++i)
        worst = std::max (worst, (double) std::abs (got[(size_t) i] - expected (i)));
    return worst;
}

double zeroCrossingHz (const std::vector<float>& v, int from, int to)
{
    int crossings = 0;
    for (int i = from + 1; i < to; ++i)
        if ((v[(size_t) i - 1] < 0.0f) != (v[(size_t) i] < 0.0f))
            ++crossings;
    return crossings * 0.5 * fs / (to - from);
}

/** The pitch by autocorrelation (for sounds made of overlapping grains, whose joins add zero crossings). */
double autocorrelationHz (const std::vector<float>& v, int from, int to, int minLag, int maxLag)
{
    std::vector<double> r ((size_t) maxLag + 2, 0.0);
    for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
        for (int i = from; i < to; ++i)
            r[(size_t) lag] += (double) v[(size_t) i] * v[(size_t) (i + lag)];
    int best = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag)
        if (r[(size_t) lag] > r[(size_t) best])
            best = lag;
    const double a = r[(size_t) best - 1], b = r[(size_t) best], c = r[(size_t) best + 1];
    const double shift = 0.5 * (a - c) / (a - 2.0 * b + c);
    return fs / (best + shift);
}

//==============================================================================
void testSlices()
{
    section ("Sampler: slices, pitch, reverse, Start and Decay");

    int start = 0, count = 0, total = 0;
    bool contiguous = true;
    for (int i = 0; i < 7; ++i)
    {
        sliceBounds (100003, 7, i, start, count);
        contiguous = contiguous && start == total;
        total += count;
    }
    check (contiguous && total == 100003, "seven slices of an odd length cover it end to end");

    const auto ramp = rampSample (48000);
    SamplerSettings four;
    four.slices = 4;

    // Note 61 plays the second slice, sample for sample (after the 0.5 ms fade in).
    const auto second = play (ramp, four, { { 0, 61 } }, 20000);
    sliceBounds (48000, 4, 1, start, count);
    check (maxError (second.left, 100, count - 200, [&] (int i) { return level * ramp.left[(size_t) (start + i)]; }) < 1.0e-6
               && maxError (second.right, 100, count - 200, [&] (int i) { return level * ramp.right[(size_t) (start + i)]; }) < 1.0e-6,
           "note 61 plays slice 2 exactly, both sides");
    check (lastSound (second.left) < count && lastSound (second.left) > count - 10, "and stops at the slice's end");

    // Notes wrap round the slices, below 60 too.
    const auto wrapped = play (ramp, four, { { 0, 59 } }, 20000);
    sliceBounds (48000, 4, 3, start, count);
    check (std::abs (wrapped.left[1000] - level * ramp.left[(size_t) (start + 1000)]) < 1.0e-6, "note 59 plays the last of four slices");

    // Reverse plays the slice from its end.
    SamplerSettings backwards = four;
    backwards.reverse = true;
    const auto rev = play (ramp, backwards, { { 0, 60 } }, 20000);
    sliceBounds (48000, 4, 0, start, count);
    check (maxError (rev.left, 100, count - 200, [&] (int i) { return level * ramp.left[(size_t) (start + count - 1 - i)]; }) < 1.0e-6,
           "reverse plays the slice backwards");

    // Start moves into the slice; Decay shortens or lengthens the play.
    MachineControls later;
    later.color = 0.5f + 1.0e-7f;   // (0.5 itself means "leave it" in play())
    const auto fromMiddle = play (ramp, four, { { 0, 60 } }, 20000, later);
    const int offset = (int) (0.95f * later.color * (float) count);
    check (std::abs (fromMiddle.left[1000] - level * ramp.left[(size_t) (offset + 1000)]) < 1.0e-6
               && lastSound (fromMiddle.left) < count - offset,
           "Start at the middle plays the second half of the slice");

    MachineControls shorter;
    shorter.decayScale = 0.5f;
    check (std::abs (lastSound (play (ramp, four, { { 0, 60 } }, 20000, shorter).left) - count / 2) < 10, "Decay x0.5 plays half the slice");

    MachineControls longer;
    longer.decayScale = 2.0f;
    check (std::abs (lastSound (play (ramp, four, { { 0, 60 } }, 30000, longer).left) - 2 * count) < 10,
           "Decay x2 plays on into the next slice");

    // One slice: the note is the pitch.
    const auto sine = sineSample (440.0, 1.0);
    const auto octave = play (sine, {}, { { 0, 72 } }, 24000);
    const double hz = zeroCrossingHz (octave.left, 1000, 23000);
    check (std::abs (hz - 880.0) < 3.0 && lastSound (octave.left) < 24000, "one slice: note 72 plays an octave up (" + std::to_string (hz) + " Hz) and twice as fast");

    MachineControls tuned;
    tuned.pitch = -12.0f;
    const auto down = play (sine, {}, { { 0, 60 } }, 96000, tuned);
    check (std::abs (zeroCrossingHz (down.left, 1000, 90000) - 220.0) < 2.0 && std::abs (lastSound (down.left) - 96000) < 50,
           "Tune -12 plays an octave down, twice as long");

    // A sample at another rate plays at its own speed.
    const auto slow = sineSample (440.0, 0.5, 24000.0);
    const auto converted = play (slow, {}, { { 0, 60 } }, 30000);
    check (std::abs (zeroCrossingHz (converted.left, 1000, 23000) - 440.0) < 3.0 && std::abs (lastSound (converted.left) - 24000) < 50,
           "a 24 kHz sample plays at its pitch and length at 48 kHz");
}

void testCharacter()
{
    section ("Sampler: choke, Lo-Fi, stretch, attack");

    const auto ramp = rampSample (48000);
    SamplerSettings four;
    four.slices = 4;

    // A new note chokes the last within 3 ms.
    const auto choke = play (ramp, four, { { 0, 60 }, { 4000, 62 } }, 20000);
    int start = 0, count = 0;
    sliceBounds (48000, 4, 2, start, count);
    check (std::abs (choke.left[4000 + 200] - level * ramp.left[(size_t) (start + 200)]) < 1.0e-6,
           "a new note chokes the last one in 3 ms");

    // Lo-Fi holds samples and keeps few bits.
    const auto tone = sineSample (440.0, 1.0);
    MachineControls crushed;
    crushed.shape = 1.0f;
    const auto lofi = play (tone, {}, { { 0, 60 } }, 8000, crushed);
    bool held = true, quantised = true;
    int changes = 0;
    for (int i = 1000; i < 6000; ++i)
    {
        const float x = lofi.left[(size_t) i];
        if (i % 24 != 0)
            held = held && x == lofi.left[(size_t) i - 1];
        else
            changes += x != lofi.left[(size_t) i - 1] ? 1 : 0;
        quantised = quantised && std::abs (x * 16.0f - std::round (x * 16.0f)) < 1.0e-4f;
    }
    check (held && quantised && changes > 150, "Lo-Fi at full: 2 kHz and 4 bits");

    // Stretch: a 2 s sample fills one bar at 60 BPM (4 s) at the same pitch.
    const auto sine = sineSample (440.0, 2.0);
    SamplerSettings stretch;
    stretch.stretchBars = 1;
    MachineControls slowClock;
    slowClock.samplesPerBeat = fs;   // 60 BPM
    const auto stretched = play (sine, stretch, { { 0, 60 } }, 220000, slowClock);
    const double hz = autocorrelationHz (stretched.left, 10000, 180000, 80, 140);
    check (std::abs (lastSound (stretched.left) - 192000) < 200 && std::abs (hz - 440.0) < 4.0,
           "stretched to one bar at 60 BPM: twice as long, still " + std::to_string (hz) + " Hz");

    double steady = 0.0, lowest = 1.0;
    for (int i = 20000; i < 180000; i += 37)
    {
        double windowPeak = 0.0;
        for (int k = 0; k < 120; ++k)
            windowPeak = std::max (windowPeak, (double) std::abs (stretched.left[(size_t) (i + k)]));
        steady = std::max (steady, windowPeak);
        lowest = std::min (lowest, windowPeak);
    }
    check (lowest > 0.5 * steady, "and its level stays even through the grains");

    // Attack fades in.
    MachineControls soft;
    soft.attack = 0.1f;
    const auto swell = play (sine, {}, { { 0, 60 } }, 9600, soft);
    double early = 0.0, late = 0.0;
    for (int i = 0; i < 480; ++i) early = std::max (early, (double) std::abs (swell.left[(size_t) i]));
    for (int i = 6000; i < 9600; ++i) late = std::max (late, (double) std::abs (swell.left[(size_t) i]));
    check (early < 0.15 * late, "Attack fades the slice in");

    // How the blocks are cut changes nothing, even stretched and crushed.
    MachineControls both = slowClock;
    both.shape = 0.6f;
    const auto a = play (sine, stretch, { { 0, 60 }, { 50016, 64 } }, 100000, both, 32);
    const auto b = play (sine, stretch, { { 0, 60 }, { 50016, 64 } }, 100000, both, 1);
    check (a.left == b.left && a.right == b.right, "the same sound in blocks of 32 and of 1");
}

//==============================================================================
/** Runs the engine with only the main output; the sidechain gives `input(sample index)`. */
struct EngineRig
{
    Engine engine;
    Settings settings;
    double bpm = 120.0, startBeat = 0.0;
    bool playing = true;
    std::int64_t now = 0;
    std::function<float (std::int64_t)> input;
    std::vector<float> mainLeft;

    EngineRig() { engine.prepare (fs); }

    void run (int samples, int block)
    {
        std::vector<float> l ((size_t) block), r ((size_t) block), sc ((size_t) block);
        while (samples > 0)
        {
            const int n = std::min (block, samples);
            Outputs out;
            out.mainLeft = l.data();
            out.mainRight = r.data();
            for (int i = 0; i < n; ++i)
                sc[(size_t) i] = input ? input (now + i) : 0.0f;
            const float* side[1] = { sc.data() };
            Timing t;
            t.hostPlaying = playing;
            t.bpm = bpm;
            t.hostBeat = startBeat + (double) now / fs * bpm / 60.0;
            engine.process (settings, t, nullptr, 0, nullptr, 0, out, n, side, 1);
            mainLeft.insert (mainLeft.end(), l.begin(), l.begin() + n);
            now += n;
            samples -= n;
        }
    }
};

void testRecorder()
{
    section ("Sampler: recording and resampling");

    // From the input, one bar, starting on the next bar.
    {
        EngineRig rig;
        rig.startBeat = 3.5;   // half a beat before bar 2
        rig.input = [] (std::int64_t i) { return (float) (i % 1000) / 1000.0f; };
        auto& rec = rig.engine.getRecorder();
        rec.arm (Recorder::Source::input, 1, fs);
        rig.run (5000, 512);
        const bool waiting = rec.getState() == Recorder::State::armed;
        rig.run (150000, 512);
        SampleData took;
        const bool done = rec.getState() == Recorder::State::done && rec.takeResult (took);
        bool exact = took.length() == 96000;
        for (int i = 0; exact && i < took.length(); ++i)
            exact = took.left[(size_t) i] == (float) ((12000 + i) % 1000) / 1000.0f && took.right[(size_t) i] == took.left[(size_t) i];
        check (waiting && done && exact, "one bar from the input: waits for the bar, then exactly 96000 samples from it");
        check (rec.getState() == Recorder::State::idle, "and the recorder is free again");
    }

    // Without a clock it starts at once; stop() ends a free recording.
    {
        EngineRig rig;
        rig.playing = false;
        rig.input = [] (std::int64_t i) { return (float) (i % 7) * 0.1f; };
        auto& rec = rig.engine.getRecorder();
        rec.arm (Recorder::Source::input, 0, fs);
        rig.run (10000, 333);
        rec.stop();
        rig.run (1000, 333);
        SampleData took;
        check (rec.takeResult (took) && took.length() == 10000 && took.left[5] == 0.5f,
               "no clock: starts at once, stop() ends it at the block (" + std::to_string (took.length()) + " samples)");
    }

    // Resampling records what the engine plays.
    {
        EngineRig rig;
        rig.playing = false;
        rig.settings.ownClock = true;
        auto sample = sineSample (220.0, 1.0);
        rig.settings.sample = &sample;
        auto bank = makeDefaultBank();
        auto& rec = rig.engine.getRecorder();
        rec.arm (Recorder::Source::output, 1, fs);
        std::vector<float> l (480), r (480);
        std::vector<float> heard;
        for (int b = 0; b < 250; ++b)
        {
            Outputs out;
            out.mainLeft = l.data();
            out.mainRight = r.data();
            Timing t;
            rig.engine.process (rig.settings, t, bank.get(), numPatterns - 1, nullptr, 0, out, 480);
            heard.insert (heard.end(), l.begin(), l.end());
        }
        SampleData took;
        const bool got = rec.takeResult (took);
        check (got && took.length() == 96000 && std::equal (took.left.begin(), took.left.end(), heard.begin()),
               "resampling: the main mix, from the own clock's first bar, sample for sample");
    }

    // Cancel before it starts.
    {
        Recorder rec;
        rec.arm (Recorder::Source::input, 1, fs);
        rec.cancel();
        SampleData took;
        check (rec.getState() == Recorder::State::idle && ! rec.takeResult (took), "cancelled while armed: back to idle, nothing taken");
    }
}

void testEngineSample()
{
    section ("Sampler: in the engine");

    const auto def = makeDefaultSample (fs);
    float peak = 0.0f;
    bool finite = true;
    for (float x : def->left)
    {
        peak = std::max (peak, std::abs (x));
        finite = finite && std::isfinite (x);
    }
    check (def->length() == 96000 && finite && std::abs (peak - 0.79f) < 1.0e-4f && def->left == def->right,
           "the default break: one bar at 120 BPM, -2 dBFS");

    // A live note on C5 plays the first slice; a new sample stops what plays.
    EngineRig rig;
    rig.playing = false;
    auto first = sineSample (440.0, 1.0);
    rig.settings.sample = &first;
    Note on;
    on.number = 84;
    std::vector<float> l (4800), r (4800);
    Outputs out;
    out.mainLeft = l.data();
    out.mainRight = r.data();
    Timing t;
    rig.engine.process (rig.settings, t, nullptr, 0, &on, 1, out, 4800);
    double loud = 0.0;
    for (float x : l) loud = std::max (loud, (double) std::abs (x));

    auto second = sineSample (440.0, 1.0);
    rig.settings.sample = &second;
    first.left.assign (first.left.size(), 1.0e9f);   // anything still reading the old one would show
    rig.engine.process (rig.settings, t, nullptr, 0, nullptr, 0, out, 4800);
    double after = 0.0;
    for (float x : l) after = std::max (after, (double) std::abs (x));
    check (loud > 0.05 && after < 0.5, "C5 plays the sampler; a new sample stops the old one before reading it again");
}

} // namespace

void runSamplerTests()
{
    testSlices();
    testCharacter();
    testRecorder();
    testEngineSample();
}
