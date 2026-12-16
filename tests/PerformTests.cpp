// Tests for performing with Rhythmic Acid: trig conditions and fills, the
// song, scenes and the crossfader, the performance effects (stutter, tape
// stop, DJ filter, build-up) and the random generators; saving all of it.

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"
#include "groovebox/Live.h"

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

struct PerformRig
{
    Engine engine;
    Settings settings;
    std::unique_ptr<Bank> bank = makeDefaultBank();
    int pattern = 0;
    std::vector<Trigger> triggers;
    std::vector<float> left, acid;
    std::int64_t now = 0;

    PerformRig()
    {
        engine.prepare (fs);
        for (auto& p : bank->patterns)
            p.clear();
        for (auto& ch : settings.channels)
            ch.params[(size_t) paramDelaySend] = ch.params[(size_t) paramReverbSend] = ch.params[(size_t) paramDuck] = 0.0f;
        settings.mix.limiter = false;
    }

    void run (int samples, const std::function<void (std::int64_t)>& before = {})
    {
        std::vector<float> l (480), r (480), al (480), ar (480);
        while (samples > 0)
        {
            const int n = std::min (480, samples);
            if (before)
                before (now);
            Outputs out;
            out.mainLeft = l.data();
            out.mainRight = r.data();
            out.left[4] = al.data();
            out.right[4] = ar.data();
            Timing t;
            t.hostPlaying = true;
            t.bpm = 120.0;
            t.hostBeat = (double) now / fs * 2.0;
            engine.process (settings, t, bank.get(), pattern, nullptr, 0, out, n);
            for (int i = 0; i < engine.getNumTriggers(); ++i)
            {
                auto tr = engine.getTrigger (i);
                tr.sampleOffset += (int) now;
                triggers.push_back (tr);
            }
            left.insert (left.end(), l.begin(), l.begin() + n);
            acid.insert (acid.end(), al.begin(), al.begin() + n);
            now += n;
            samples -= n;
        }
    }

    std::vector<int> times (int channel) const
    {
        std::vector<int> result;
        for (const auto& t : triggers)
            if (t.channel == channel)
                result.push_back (t.sampleOffset);
        return result;
    }
};

void trig (Track& t, int step, int note, int condition = 0)
{
    auto& s = t.steps[(size_t) step];
    s = Step {};
    s.setFlag (Step::trigFlag, true);
    s.note = (std::uint8_t) note;
    s.condition = (std::uint8_t) condition;
}

void testConditionsAndSong()
{
    section ("Perform: trig conditions, fills, the song");

    check (conditionPasses (5, 0, false) && ! conditionPasses (5, 1, false) && conditionPasses (11, 1, false) && conditionPasses (11, 5, false)
               && ! conditionPasses (11, 2, false) && conditionPasses (1, 3, true) && ! conditionPasses (1, 3, false)
               && conditionPasses (3, 0, false) && ! conditionPasses (3, 1, false) && std::string (conditionName (11)) == "2:4",
           "1:2, 2:4, fill and first pass on the right loops");

    // A 4-step kick track: step 1 on 1:2, step 3 only in fills.
    PerformRig rig;
    auto& kick = rig.bank->patterns[0].tracks[0];
    kick.length = 4;
    trig (kick, 0, 36, 5);
    trig (kick, 2, 36, 1);
    rig.run (6000 * 16, [&rig] (std::int64_t now) { rig.settings.fill = now >= 6000 * 12; });
    check (rig.times (0) == std::vector<int> ({ 0, 48000, 84000 }), "1:2 plays every other loop; the fill trig only while FILL is held");

    // The song: A01 once, A02 twice, then again from the start.
    PerformRig song;
    trig (song.bank->patterns[0].tracks[0], 0, 36);
    trig (song.bank->patterns[1].tracks[1], 0, 38);
    song.bank->song[0] = { 0, 1 };
    song.bank->song[1] = { 1, 2 };
    song.bank->songLength = 2;
    song.settings.songMode = true;
    song.run (96000 * 4);
    check (song.times (0) == std::vector<int> ({ 0, 288000 }) && song.times (1) == std::vector<int> ({ 96000, 192000 }),
           "song mode: A01 for a bar, A02 for two, then A01 again, each from its bar line");
    check (song.bank->songBeats() == 12.0 && song.bank->songEntryAt (5.0) == 1 && song.bank->songEntryAt (13.0) == 0, "the song's length and its entries");
}

void testScenes()
{
    section ("Perform: scenes and the crossfader");

    const auto acidLevel = [] (float x, bool sameCutoff)
    {
        PerformRig rig;
        trig (rig.bank->patterns[0].tracks[4], 0, 57);
        rig.settings.channels[4].ownOutput = true;
        auto& a = rig.bank->scenes[0];
        auto& b = rig.bank->scenes[1];
        a.stored = b.stored = true;
        for (int c = 0; c < maxChannels; ++c)
            for (int p = 0; p < numParams; ++p)
                a.values[(size_t) c][(size_t) p] = b.values[(size_t) c][(size_t) p] = Lock::encode (rig.settings.channels[(size_t) c].params[(size_t) p]);
        a.values[4][paramLevel] = 0;   // silent in A
        if (! sameCutoff)
            b.values[4][paramCutoff] = Lock::encode (0.9f);
        rig.settings.crossfader = x;
        rig.run (24000);
        double sum = 0.0;
        for (float v : rig.acid)
            sum += (double) v * v;
        return std::sqrt (sum / (double) rig.acid.size());
    };
    check (acidLevel (0.0f, true) == 0.0 && acidLevel (1.0f, true) > 0.01 && acidLevel (0.5f, true) < acidLevel (1.0f, true),
           "the crossfader moves the acid line's level from scene A (silent) to scene B");
    check (acidLevel (1.0f, false) != acidLevel (1.0f, true), "and every other setting that differs between the scenes");
}

void testPerformFx()
{
    section ("Perform: stutter, repeat, tape stop, DJ filter, build-up");

    const auto groove = [] (const std::function<void (PerformRig&, std::int64_t)>& change)
    {
        PerformRig rig;
        fillDemoPattern (rig.bank->patterns[0]);
        rig.run (96000 * 2, [&rig, &change] (std::int64_t now) { if (change) change (rig, now); });
        return rig.left;
    };

    const auto plain = groove ({});
    const auto off = groove ([] (PerformRig& r, std::int64_t) { r.settings.perform.stutter = false; r.settings.perform.filter = 0.0f; });
    check (off == plain, "with everything off, the effects change nothing");

    // Stutter from beat 4: the sixteenth (6000 samples at 120 BPM) repeats.
    const auto stutter = groove ([] (PerformRig& r, std::int64_t now) { r.settings.perform.stutter = now >= 96000; });
    bool repeats = true;
    for (int i = 96000 + 6000 + 200; i < 96000 + 6000 * 6; ++i)
        repeats = repeats && stutter[(size_t) i] == stutter[(size_t) i + 6000];
    bool first = true;
    for (int i = 96000; i < 96000 + 6000; ++i)
        first = first && stutter[(size_t) i] == plain[(size_t) i];
    bool changed = false;
    for (int i = 96000 + 6000; i < 96000 + 24000; ++i)
        changed = changed || stutter[(size_t) i] != plain[(size_t) i];
    check (first && repeats && changed, "stutter: the sixteenth after pressing plays, then repeats exactly");

    // Tape stop from beat 4: silent within a beat (24000 samples).
    const auto stopped = groove ([] (PerformRig& r, std::int64_t now) { r.settings.perform.tapeStop = now >= 96000; });
    double tail = 0.0, before = 0.0;
    for (int i = 96000 + 24000; i < 96000 + 48000; ++i)
        tail = std::max (tail, (double) std::abs (stopped[(size_t) i]));
    for (int i = 48000; i < 96000; ++i)
        before = std::max (before, (double) std::abs (stopped[(size_t) i]));
    check (tail == 0.0 && before > 0.05, "tape stop: the groove slows to silence within a beat");

    // The DJ filter: a low-pass at -1 takes most of the hats away.
    const auto bright = [] (const std::vector<float>& v)
    {
        double sum = 0.0;
        for (size_t i = 1; i < v.size(); ++i)
            sum += (double) (v[i] - v[i - 1]) * (v[i] - v[i - 1]);
        return sum;
    };
    const auto dark = groove ([] (PerformRig& r, std::int64_t) { r.settings.perform.filter = -1.0f; });
    const auto thin = groove ([] (PerformRig& r, std::int64_t) { r.settings.perform.filter = 1.0f; });
    check (bright (dark) < 0.05 * bright (plain) && thin != plain, "the DJ filter: low-pass to the left, high-pass to the right");

    // Repeat, held from beat 6 (bar 2, beat 2) for a bar: the bar before plays again, in time.
    const auto bar = groove ([] (PerformRig& r, std::int64_t now) { r.settings.perform.repeat = now >= 144000 ? 3 : 0; });
    bool inTime = true, untouched = true;
    for (int i = 144000 + 200; i < 192000; ++i)
        inTime = inTime && bar[(size_t) i] == plain[(size_t) i - 96000];
    for (int i = 0; i < 144000; ++i)
        untouched = untouched && bar[(size_t) i] == plain[(size_t) i];
    check (inTime && untouched, "repeat (1 bar): the bar before plays again from where the clock is, in time");

    // Repeat a beat, held from beat 5.5 to beat 7: the beat before repeats, then the groove comes back.
    const auto beat = groove ([] (PerformRig& r, std::int64_t now) { r.settings.perform.repeat = now >= 132000 && now < 168000 ? 1 : 0; });
    bool beatAgain = true, back = true;
    for (int i = 132000 + 200; i < 144000; ++i)
        beatAgain = beatAgain && beat[(size_t) i] == plain[(size_t) i - 24000];
    for (int i = 144000 + 200; i < 168000; ++i)
        beatAgain = beatAgain && beat[(size_t) i] == plain[(size_t) i - 48000];
    for (int i = 168000 + 200; i < 192000; ++i)
        back = back && beat[(size_t) i] == plain[(size_t) i];
    check (beatAgain && back, "repeat (1 beat): the beat before loops while held, the groove carries on when let go");

    // Build-up: noise rises even over silence.
    PerformRig quiet;
    quiet.settings.perform.buildUp = 1.0f;
    quiet.run (24000);
    double noise = 0.0;
    for (size_t i = 12000; i < quiet.left.size(); ++i)
        noise = std::max (noise, (double) std::abs (quiet.left[i]));
    check (noise > 0.01 && noise < 0.2, "build-up: a riser of noise");
}

void testRandomAndSaving()
{
    section ("Perform: random lines and rhythms, saving");

    Track line;
    randomLine (line, 9, 2, 33, false, 1234);
    bool inKey = true;
    int trigs = 0;
    for (int i = 0; i < line.length; ++i)
        if (line.steps[(size_t) i].hasTrig())
        {
            ++trigs;
            inKey = inKey && inScale (line.steps[(size_t) i].note, 9, 2);
        }
    Track again;
    randomLine (again, 9, 2, 33, false, 1234);
    bool same = true;
    for (int i = 0; i < maxSteps; ++i)
        same = same && line.steps[(size_t) i] == again.steps[(size_t) i];
    check (trigs >= 6 && inKey && same, "a random acid line: in A minor, and the same again from the same seed");

    Track kick;
    randomRhythm (kick, Role::kick, 9, 2, 99);
    check (kick.steps[0].hasTrig() && kick.steps[4].hasTrig() && kick.steps[8].hasTrig() && kick.steps[12].hasTrig(), "a random kick keeps four on the floor");

    // Conditions, scenes and the song are saved.
    auto bank = makeDefaultBank();
    bank->patterns[2].tracks[1].steps[3].condition = 11;
    bank->patterns[2].tracks[1].steps[3].setFlag (Step::trigFlag, true);
    bank->scenes[5].stored = true;
    bank->scenes[5].values[4][paramCutoff] = 777;
    bank->song[0] = { 3, 4 };
    bank->songLength = 1;
    const auto data = serialise (*bank);
    Bank back;
    const bool ok = deserialise (data.data(), data.size(), back);
    check (ok && back.patterns[2].tracks[1].steps[3].condition == 11 && back.scenes[5].stored && back.scenes[5].values[4][paramCutoff] == 777
               && ! back.scenes[0].stored && back.songLength == 1 && back.song[0].pattern == 3 && back.song[0].repeats == 4,
           "trig conditions, scenes and the song come back");

    // A bank saved before (format 1) still loads.
    Bank empty;
    for (auto& p : empty.patterns)
        p.clear();
    auto old = serialise (empty);
    old[4] = 1;
    old.resize (old.size() - 3);
    Bank loaded;
    check (deserialise (old.data(), old.size(), loaded), "a bank in the older format still loads");
}
} // namespace

void runPerformTests()
{
    testConditionsAndSong();
    testScenes();
    testPerformFx();
    testRandomAndSaving();
}
