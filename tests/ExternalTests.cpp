// Tests for driving outside gear from Rhythmic Acid's engine: note-offs that
// match their note-ons (for MIDI out), channels that play outside only, and
// pitch CV and gate on channel 12's output.

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"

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

struct ExtRig
{
    Engine engine;
    Settings settings;
    std::unique_ptr<Bank> bank = makeDefaultBank();
    int pattern = numPatterns - 1;
    bool playing = true;
    std::vector<Note> notes;
    std::vector<Trigger> triggers;
    std::vector<Release> releases;
    std::vector<float> acidLeft, cv, gate;
    std::int64_t now = 0;

    ExtRig() { engine.prepare (fs); }

    void run (int samples)
    {
        std::vector<float> l (480), r (480), al (480), ar (480), cl (480), cr (480);
        while (samples > 0)
        {
            const int n = std::min (480, samples);
            Outputs out;
            out.mainLeft = l.data();
            out.mainRight = r.data();
            out.left[4] = al.data();
            out.right[4] = ar.data();
            out.left[11] = cl.data();
            out.right[11] = cr.data();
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
            engine.process (settings, t, bank.get(), pattern, block.data(), (int) block.size(), out, n);
            for (int i = 0; i < engine.getNumTriggers(); ++i)
            {
                auto x = engine.getTrigger (i);
                x.sampleOffset += (int) now;
                triggers.push_back (x);
            }
            for (int i = 0; i < engine.getNumReleases(); ++i)
            {
                auto x = engine.getRelease (i);
                x.sampleOffset += (int) now;
                releases.push_back (x);
            }
            acidLeft.insert (acidLeft.end(), al.begin(), al.begin() + n);
            cv.insert (cv.end(), cl.begin(), cl.begin() + n);
            gate.insert (gate.end(), cr.begin(), cr.begin() + n);
            now += n;
            samples -= n;
        }
    }
};

void testReleases()
{
    section ("External: note-offs, outside-only channels");

    // Every step of the channel test pattern ends half a step (3000 samples) later, with its own note.
    ExtRig rig;
    rig.run (96000);
    bool matched = ! rig.triggers.empty() && rig.releases.size() == rig.triggers.size();
    for (size_t i = 0; matched && i < rig.triggers.size(); ++i)
    {
        bool found = false;
        for (const auto& r : rig.releases)
            found = found || (r.channel == rig.triggers[i].channel && r.note == rig.triggers[i].note && r.fromSequencer
                              && r.sampleOffset == rig.triggers[i].sampleOffset + 3000);
        matched = found;
    }
    check (matched, "every sequencer note is ended with its own note, at its length");

    // An outside-only channel still plays its notes (for MIDI out) but makes no sound.
    ExtRig ext;
    ext.settings.channels[4].external = true;
    ext.settings.channels[4].ownOutput = true;
    ext.run (96000);
    double loud = 0.0;
    for (float x : ext.acidLeft)
        loud = std::max (loud, (double) std::abs (x));
    int acidTriggers = 0;
    for (const auto& t : ext.triggers)
        acidTriggers += t.channel == 4 ? 1 : 0;
    check (loud == 0.0 && acidTriggers == 1, "an outside-only channel is silent, and still reports its notes");

    // Live notes are ended too.
    ExtRig live;
    live.playing = false;
    live.notes = { { 100, 64, 0.8f, true }, { 5000, 64, 0.0f, false } };
    live.run (6000);
    check (live.releases.size() == 2 && live.releases[0].sampleOffset == 5000 && live.releases[0].note == 64 && ! live.releases[0].fromSequencer
               && live.releases[1].sampleOffset == 5000 && live.releases[1].channel == 6,
           "a live note's key-up is reported (a hard hit's on the acid line and on the pad layer it played)");
}

void testCv()
{
    section ("External: pitch CV and gate");

    ExtRig rig;
    rig.playing = false;
    rig.settings.cvChannel = 4;
    rig.notes = { { 1000, 60, 0.6f, true }, { 4000, 60, 0.0f, false }, { 6000, 72, 0.6f, true }, { 9000, 72, 0.0f, false } };
    rig.run (12000);
    check (rig.cv[2000] == 0.0f && rig.gate[2000] == 1.0f && rig.gate[999] == 0.0f && rig.gate[1000] == 1.0f && rig.gate[4000] == 0.0f
               && std::abs (rig.cv[7000] - 0.1f) < 1.0e-6f && rig.gate[7000] == 1.0f && rig.gate[9500] == 0.0f && std::abs (rig.cv[9500] - 0.1f) < 1.0e-6f,
           "C3 then C4 on the acid line: 0 then 0.1 (one octave), the gate open exactly while the keys are down");

    ExtRig drum;
    drum.settings.cvChannel = 0;
    drum.run (24000);
    const int open = (int) std::count (drum.gate.begin(), drum.gate.end(), 1.0f);
    check (drum.gate[0] == 1.0f && open == 480, "a drum channel gives a 10 ms trigger");

    ExtRig off;
    off.run (24000);
    check (std::all_of (off.cv.begin(), off.cv.end(), [] (float x) { return x == 0.0f; }), "with CV off, channel 12's output stays silent");
}
} // namespace

void runExternalTests()
{
    testReleases();
    testCv();
}
