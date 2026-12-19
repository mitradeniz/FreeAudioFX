// Tests for the acid box: notes, ties and rests on the acid channel's track,
// the acid line generator, transposing a channel's pattern on the next bar
// (also from keys), and the chain of patterns.

#include "TestFramework.h"
#include "TestSuites.h"

#include "groovebox/AcidBox.h"
#include "groovebox/GrooveboxEngine.h"
#include "groovebox/Live.h"

#include <memory>
#include <string>
#include <vector>

using testing::check;
using testing::section;
using namespace oap::groovebox;

namespace
{
constexpr double fs = 48000.0;
constexpr int acidChannel = 4;

void testGates()
{
    section ("Acid box: notes, ties and rests");

    Track t;
    t.clear();
    t.length = 16;
    check (gateOf (t, 0) == Gate::rest && ! setGate (t, 0, Gate::tie, 48), "an empty track rests; the first step cannot be a tie");

    setGate (t, 0, Gate::note, 48);
    check (gateOf (t, 0) == Gate::note && t.steps[0].note == 48 && t.steps[0].length == acidGateTicks && gateOf (t, 1) == Gate::rest,
           "a note sounds for half a step");
    check (setGate (t, 1, Gate::tie, 0) && setGate (t, 2, Gate::tie, 0) && gateOf (t, 1) == Gate::tie && gateOf (t, 2) == Gate::tie
               && t.steps[0].length == 2 * 24 + acidGateTicks && gateOf (t, 3) == Gate::rest,
           "ties hold the note on through their steps");
    setGate (t, 2, Gate::rest, 0);
    check (gateOf (t, 1) == Gate::tie && gateOf (t, 2) == Gate::rest && t.steps[0].length == 24 + acidGateTicks, "a rest ends it before its step");
    setGate (t, 2, Gate::tie, 0);
    setGate (t, 1, Gate::note, 55);
    check (gateOf (t, 0) == Gate::note && t.steps[0].length == acidGateTicks && gateOf (t, 1) == Gate::note && t.steps[1].note == 55
               && gateOf (t, 2) == Gate::tie,
           "a note in the middle of a tie starts there and keeps the ties after it");
    setGate (t, 1, Gate::tie, 0);
    check (gateOf (t, 1) == Gate::tie && gateOf (t, 2) == Gate::tie && t.steps[0].length == 2 * 24 + acidGateTicks,
           "a note made a tie passes its own ties to the note before");
    check (! setGate (t, 5, Gate::tie, 0) && gateOf (t, 5) == Gate::rest, "a tie after a rest is refused");
}

void testAcidLine()
{
    section ("Acid box: the acid line generator");

    bool inKey = true, starts = true, sameSeed = true, otherSeed = false, slides = false, accents = false, ties = false, jumps = false;
    for (std::uint32_t seed = 1; seed <= 40; ++seed)
    {
        Track a, b, c;
        AcidLineSettings settings;
        acidLine (a, 9, 2, settings, seed);   // A minor
        acidLine (b, 9, 2, settings, seed);
        acidLine (c, 9, 2, settings, seed + 1000);
        starts = starts && a.length == 16 && gateOf (a, 0) == Gate::note;
        for (int i = 0; i < 16; ++i)
        {
            const auto& s = a.steps[(size_t) i];
            sameSeed = sameSeed && s == b.steps[(size_t) i];
            otherSeed = otherSeed || s != c.steps[(size_t) i];
            if (s.hasTrig())
            {
                inKey = inKey && inScale (s.note, 9, 2);
                slides = slides || s.hasSlide();
                accents = accents || s.hasAccent();
                jumps = jumps || s.note > 45 + 12 || s.note < 45;   // (A minor's home is A1, 45)
            }
            ties = ties || gateOf (a, i) == Gate::tie;
        }
    }
    check (starts && inKey, "lines start on a note and stay in the scale");
    check (sameSeed && otherSeed, "the same seed writes the same line, another seed another one");
    check (slides && accents && ties && jumps, "with slides, accents, ties and octave jumps");

    Track sparse, busy;
    AcidLineSettings few, many;
    few.density = 0.1f;
    many.density = 1.0f;
    acidLine (sparse, 0, 1, few, 7u);
    acidLine (busy, 0, 1, many, 7u);
    int sparseNotes = 0, busyNotes = 0;
    for (int i = 0; i < 16; ++i)
    {
        sparseNotes += sparse.steps[(size_t) i].hasTrig() ? 1 : 0;
        busyNotes += busy.steps[(size_t) i].hasTrig() ? 1 : 0;
    }
    check (busyNotes == 16 && sparseNotes < 9, "DENSITY: how many steps play");
}

/** Runs an engine on a pattern and keeps the acid channel's note-ons (sample, note). */
struct BoxRig
{
    Engine engine;
    Settings settings;
    std::unique_ptr<Bank> bank = std::make_unique<Bank>();
    std::vector<Note> notes;
    std::vector<std::pair<std::int64_t, int>> acid;   // when, which note
    std::int64_t now = 0;
    bool playing = true;

    BoxRig()
    {
        engine.prepare (fs);
        for (int c = 0; c < maxChannels; ++c)
            settings.channels[(size_t) c].mute = c != acidChannel;
    }

    void run (std::int64_t samples)
    {
        std::vector<float> l (480), r (480);
        while (samples > 0)
        {
            const int n = (int) std::min<std::int64_t> (480, samples);
            Outputs out;
            out.mainLeft = l.data();
            out.mainRight = r.data();
            std::vector<Note> block;
            for (auto note : notes)
                if (note.sampleOffset >= now && note.sampleOffset < now + n)
                {
                    note.sampleOffset -= (int) now;
                    block.push_back (note);
                }
            Timing t;
            t.hostPlaying = playing;
            t.bpm = 120.0;
            t.hostBeat = (double) now / fs * 2.0;
            engine.process (settings, t, bank.get(), 0, block.data(), (int) block.size(), out, n);
            for (int i = 0; i < engine.getNumTriggers(); ++i)
            {
                const auto x = engine.getTrigger (i);
                if (x.channel == acidChannel)
                    acid.push_back ({ now + x.sampleOffset, x.note });
            }
            now += n;
            samples -= n;
        }
    }
};

constexpr std::int64_t bar = 96000;   // four beats at 120 BPM

void testTranspose()
{
    section ("Acid box: transpose and the chain");

    // A note on every beat; transposed +3 in the middle of bar 1, it moves on bar 2.
    {
        BoxRig rig;
        for (int i = 0; i < 16; i += 4)
            setGate (rig.bank->patterns[0].tracks[acidChannel], i, Gate::note, 48);
        rig.run (bar + bar / 2);
        rig.engine.setTranspose (acidChannel, 3);
        rig.run (3 * bar - rig.now);
        bool before = true, after = true;
        for (const auto& [when, note] : rig.acid)
        {
            if (when < 2 * bar)
                before = before && note == 48;
            else
                after = after && note == 51;
        }
        check (before && after && rig.engine.getTransposeNow (acidChannel) == 3 && rig.engine.getTranspose (acidChannel) == 3,
               "a transpose waits for the next bar line, then the whole line moves");
    }

    // KEY TRANSPOSE: a key moves the line (C3 = as written) and plays nothing itself.
    {
        BoxRig rig;
        setGate (rig.bank->patterns[0].tracks[acidChannel], 0, Gate::note, 48);
        rig.settings.channels[acidChannel].keysTranspose = true;
        Note key;
        key.number = 55;   // G2: five down
        key.channel = acidChannel;
        key.sampleOffset = 1000;
        Note up = key;
        up.on = false;
        up.sampleOffset = 2000;
        rig.notes = { key, up };
        rig.run (2 * bar + 100);
        const bool keyQuiet = ! rig.acid.empty() && rig.acid.front().second == 48;   // (bar 1's note as written, no key note)
        check (keyQuiet && rig.acid.size() == 3 && rig.acid.back().second == 43 && rig.engine.getTranspose (acidChannel) == -5,
               "KEY TRANSPOSE: a key moves the line from the next bar and is not heard itself");
    }

    // The chain: A01, A02, A01, A03 in turn, one bar each, on the acid channel only.
    {
        BoxRig rig;
        for (int p = 0; p < 3; ++p)
            setGate (rig.bank->patterns[(size_t) p].tracks[acidChannel], 0, Gate::note, 48 + p);
        rig.settings.chainChannel = acidChannel;
        rig.settings.chainLength = 4;
        rig.settings.chain = { 0, 1, 0, 2, 0, 0, 0, 0 };
        rig.run (5 * bar + 100);
        std::vector<int> heard;
        for (const auto& hit : rig.acid)
            heard.push_back (hit.second);
        check (heard == std::vector<int> { 48, 49, 48, 50, 48, 49 }, "the chain plays its patterns in turn, a bar each, round again");

        rig.settings.clips[acidChannel] = { clipStop, 1 };   // RUN/STOP: stopped
        rig.run (8 * bar - rig.now);
        const auto stoppedAt = rig.acid.size();
        rig.settings.clips[acidChannel] = { clipFollow, 2 };
        rig.run (10 * bar + 100 - rig.now);
        check (stoppedAt <= 7 && rig.acid.size() > stoppedAt, "STOP silences the chained channel from the next change, RUN brings it back");
    }
}
} // namespace

void runAcidBoxTests()
{
    testGates();
    testAcidLine();
    testTranspose();
}
