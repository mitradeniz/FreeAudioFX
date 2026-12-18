// Tests for playing Rhythmic Acid live: scales and scale lock, the sync
// quantizer learning a player's timing (with swing), live recording into the
// playing pattern (step, micro timing, length), and notes sent to a channel.

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"
#include "groovebox/Live.h"

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using testing::check;
using testing::section;
using namespace oap::groovebox;

namespace
{
constexpr double fs = 48000.0;

void testScales()
{
    section ("Live: scales");

    check (inScale (60, 0, 1) && ! inScale (61, 0, 1) && inScale (69, 9, 8) && inScale (72, 9, 8) && ! inScale (71, 9, 8),
           "C major has C and not C#; A minor pentatonic has A and C, not B");
    check (snapToScale (61, 0, 1) == 60 && snapToScale (66, 0, 1) == 65 && snapToScale (70, 0, 1) == 69 && snapToScale (64, 0, 1) == 64,
           "notes snap to the nearest note of the scale, down on a tie");
    check (snapToScale (61, 0, 0) == 61, "chromatic changes nothing");
    bool everyScaleHasItsRoot = true;
    for (int s = 0; s < numScales; ++s)
        for (int root = 0; root < 12; ++root)
            everyScaleHasItsRoot = everyScaleHasItsRoot && inScale (48 + root, root, s) && inScale (snapToScale (50 + root, root, s), root, s);
    check (everyScaleHasItsRoot, "every scale on every root holds its root, and what it snaps to");
}

void testQuantizer()
{
    section ("Live: the sync quantizer");

    // A player who is always 0.3 steps late: after a few notes, notes land on their steps with no micro timing.
    SyncQuantizer late;
    SyncQuantizer::Result r;
    for (int n = 0; n < 12; ++n)
        r = late.place (n * 2 + 0.3, 0.0, 0.0f);
    check (std::abs (late.getOffset() - 0.3) < 0.01 && r.step == 22 && r.micro == 0, "always late by 0.3 steps: learned, and taken off");

    // Its loose notes keep their feel (strength 0) or are pulled onto the grid (strength 1).
    auto loose = late.place (30.3 + 0.25, 0.0, 0.0f);
    auto tight = late.place (32.3 + 0.25, 0.0, 1.0f);
    check (loose.step == 30 && loose.micro == 6 && tight.step == 32 && tight.micro == 0, "the rest stays as micro timing as far as Quantize leaves it");

    // A note half way between steps belongs to neither for learning, and early notes go to the next step.
    SyncQuantizer fresh;
    auto early = fresh.place (7.8, 0.0, 1.0f);
    check (early.step == 8 && early.micro == 0, "a note just before a step goes on that step");

    // Swing: odd steps sit later, and a note on the swung place is exact.
    SyncQuantizer swung;
    auto off = swung.place (5.25, 0.25, 0.0f);
    check (off.step == 5 && off.micro == 0, "with swing, the swung place of an odd step is on the grid");
}

/** Plays live notes into a running engine and collects what it records. */
struct LiveRig
{
    Engine engine;
    Settings settings;
    std::unique_ptr<Bank> bank = makeDefaultBank();
    std::vector<RecordedStep> recorded;
    std::vector<float> bassLeft;
    std::int64_t now = 0;

    LiveRig() { engine.prepare (fs); settings.record = true; for (auto& p : bank->patterns) p.clear(); }

    void run (int samples, std::vector<Note> notes = {}, bool playing = true)
    {
        while (samples > 0)
        {
            const int n = std::min (samples, 480);
            std::vector<float> l ((size_t) n), r ((size_t) n), bl ((size_t) n), br ((size_t) n);
            Outputs out;
            out.mainLeft = l.data();
            out.mainRight = r.data();
            out.left[5] = bl.data();
            out.right[5] = br.data();
            std::vector<Note> block;
            for (const auto& note : notes)
                if (note.sampleOffset >= now && note.sampleOffset < now + n)
                {
                    auto copy = note;
                    copy.sampleOffset -= (int) now;
                    block.push_back (copy);
                }
            Timing t;
            t.hostPlaying = playing;
            t.bpm = 120.0;
            t.hostBeat = (double) now / fs * 2.0;
            engine.process (settings, t, bank.get(), 0, block.data(), (int) block.size(), out, n);
            bassLeft.insert (bassLeft.end(), bl.begin(), bl.end());
            RecordedStep s;
            while (engine.takeRecordedStep (s))
                recorded.push_back (s);
            now += n;
            samples -= n;
        }
    }
};

Note key (std::int64_t at, int number, bool on = true, int channel = -1) { return { (int) at, number, on ? 0.8f : 0.0f, on, channel }; }

void testRecording()
{
    section ("Live: recording");

    // At 120 BPM a step is 6000 samples. A note 600 samples after step 4 starts, held for 9000 samples.
    {
        LiveRig rig;
        rig.settings.quantize = 0.0f;
        rig.run (48000, { key (24600, 64), key (33600, 64, false) });
        const bool two = rig.recorded.size() == 2;
        const auto& on = rig.recorded[0];
        const auto& len = rig.recorded[two ? 1 : 0];
        check (two && on.kind == RecordedStep::started && on.channel == 4 && on.step == 4 && on.note == 64 && on.micro == 2 && on.velocity == 102,
               "a played note is recorded on the acid track, step 5, 2 ticks late, at its velocity");
        check (two && len.kind == RecordedStep::held && len.step == 4 && len.lengthTicks == 36, "and its length when the key comes up (1.5 steps)");
    }

    // Nothing is recorded with the clock stopped or recording off.
    {
        LiveRig stopped;
        stopped.run (12000, { key (600, 64), key (900, 64, false) }, false);
        LiveRig off;
        off.settings.record = false;
        off.run (12000, { key (600, 64), key (900, 64, false) });
        check (stopped.recorded.empty() && off.recorded.empty(), "nothing is recorded while the clock stops, or with recording off");
    }

    // Notes past the track's end wrap round; the learned offset is reported.
    {
        LiveRig rig;
        rig.bank->patterns[0].tracks[5].length = 8;
        rig.run (60000, { key (48000 + 300, 50), key (54000 + 300, 50, false) });
        check (! rig.recorded.empty() && rig.recorded[0].channel == 5 && rig.recorded[0].step == 0 && rig.recorded[0].micro == 0,
               "step 9 of an 8-step bass track is its step 1; quantized fully by default");
        check (rig.engine.getLearnedHits() == 1 && std::abs (rig.engine.getLearnedOffset() - 0.05) < 1.0e-6, "the quantizer reports what it learned");
    }

    // A note played with ACCENT is recorded as an accented step (the acid line's play surface).
    {
        LiveRig rig;
        auto accented = key (24600, 64, true, 4);
        accented.accent = true;
        rig.run (48000, { key (12600, 62, true, 4), key (15000, 62, false, 4), accented, key (27000, 64, false, 4) });
        bool plain = false, marked = false;
        for (const auto& r : rig.recorded)
            if (r.kind == RecordedStep::started)
                (r.note == 62 ? plain : marked) = r.note == 62 ? ! r.accent : r.accent;
        check (plain && marked, "an accented note is recorded with its accent, a plain one without");
    }
}

void testTimingHelp()
{
    section ("Live: the timing help");

    const auto onset = [] (const std::vector<float>& v)
    {
        for (int i = 0; i < (int) v.size(); ++i)
            if (std::abs (v[(size_t) i]) > 1.0e-6f)
                return i;
        return -1;
    };
    struct Played
    {
        std::vector<float> bass;
        TimingReport report;
        std::vector<RecordedStep> recorded;
    };
    const auto play = [] (std::vector<Note> notes, float window)
    {
        LiveRig rig;
        rig.settings.quantize = 0.0f;
        rig.settings.channels[5].ownOutput = true;
        rig.settings.timingWindow = window;
        rig.run (36000, notes);
        return Played { rig.bassLeft, rig.engine.getTimingReport(), rig.recorded };
    };

    // At 120 BPM a step is 6000 samples. A bass note 1200 samples (25 ms) before step 5; one 200 samples
    // before step 6 (in the same block of 480 samples as its step).
    const auto first = play ({ key (22800, 50), key (25800, 50, false) }, 0.03f);
    const auto second = play ({ key (29800, 50), key (31000, 50, false) }, 0.03f);
    check (std::abs (onset (play ({ key (22800, 50), key (25800, 50, false) }, 0.0f).bass) - 22800) <= 1
               && std::abs (onset (first.bass) - 24000) <= 1,
           "a note 25 ms early waits for its step (in a later block)");
    check (std::abs (onset (second.bass) - 30000) <= 1, "and one 4 ms early, within the same block");
    check (first.report.notes == 1 && first.report.helped == 1 && std::abs (first.report.lastMs + 25.0f) < 0.01f
               && std::abs (second.report.lastMs + 200.0f / 48.0f) < 0.01f,
           "the timing readout: how early each note was, in ms");
    check (! first.recorded.empty() && first.recorded[0].step == 4 && first.recorded[0].micro < 0,
           "it is recorded as played (early), the quantizer learns from that");

    // Too early for the window, or late: played at once.
    const auto early = play ({ key (21000, 50), key (21300, 50, false) }, 0.03f);
    const auto late = play ({ key (24300, 50), key (24600, 50, false) }, 0.03f);
    check (std::abs (onset (early.bass) - 21000) <= 1 && std::abs (onset (late.bass) - 24300) <= 1
               && early.report.helped == 0 && late.report.helped == 0 && std::abs (late.report.lastMs - 6.25f) < 0.01f,
           "a note 62 ms early, or one that is late, plays at once");
}

void testScaleLockAndChannels()
{
    section ("Live: scale lock and notes sent to a channel");

    // C# with C major's scale lock plays exactly what C plays.
    const auto bass = [] (int number, bool locked)
    {
        LiveRig rig;
        rig.settings.record = false;
        rig.settings.scaleLock = locked;
        rig.settings.channels[5].ownOutput = true;
        rig.run (24000, { key (0, number), key (12000, number, false) }, false);
        return rig.bassLeft;
    };
    const auto natural = bass (48, false), snapped = bass (49, true), sharp = bass (49, false);
    check (snapped == natural && sharp != natural, "scale lock (C major): C# plays C, and its key-up ends it");

    // A note sent to a channel plays there at its own pitch, whatever its zone.
    LiveRig direct;
    direct.settings.record = false;
    direct.settings.channels[5].ownOutput = true;
    direct.run (12000, { key (0, 72, true, 5) }, false);
    double peak = 0.0;
    for (float x : direct.bassLeft)
        peak = std::max (peak, (double) std::abs (x));
    check (peak > 0.02, "C4 sent to the bass plays the bass");
}
} // namespace

void runLiveTests()
{
    testScales();
    testQuantizer();
    testRecording();
    testTimingHelp();
    testScaleLockAndChannels();
}
