// Tests for listening to an outside instrument and funny mode: pitch, note
// starts, key and tempo from the sidechain input; the own clock locking to
// that tempo; and the reactions (hits on the perc, the acid line's echo, key
// follow, space).

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"
#include "groovebox/Listen.h"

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
constexpr double kPi = 3.141592653589793;

/** A plucked note with a few harmonics, starting at `start` (seconds). */
float pluck (double t, double start, double hz, double decay = 3.0)
{
    if (t < start)
        return 0.0f;
    const double u = t - start;
    return (float) (0.3 * std::exp (-decay * u) * (std::sin (2 * kPi * hz * u) + 0.5 * std::sin (4 * kPi * hz * u) + 0.25 * std::sin (6 * kPi * hz * u)));
}

double hzOf (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

/** A click every beat at `bpm`, the first at `offset` seconds. */
std::function<float (std::int64_t)> clicks (double bpm, double offset)
{
    return [bpm, offset] (std::int64_t i)
    {
        const double t = (double) i / fs - offset;
        if (t < 0.0)
            return 0.0f;
        const double u = std::fmod (t, 60.0 / bpm);
        return u < 0.04 ? (float) (0.5 * std::exp (-u * 160.0) * std::sin (2 * kPi * 1000.0 * u)) : 0.0f;
    };
}

void analyse (InputAnalyzer& a, TempoTracker* t, const std::function<float (std::int64_t)>& input, std::int64_t from, int samples,
              std::vector<std::int64_t>* onsets = nullptr)
{
    std::vector<float> block (480);
    for (std::int64_t pos = from; pos < from + samples; pos += 480)
    {
        for (int i = 0; i < 480; ++i)
            block[(size_t) i] = input (pos + i);
        a.process (block.data(), 480);
        for (int k = 0; onsets != nullptr && k < a.getNumOnsets(); ++k)
            onsets->push_back (pos + a.getOnset (k));
        for (int h = 0; t != nullptr && h < a.getNumHops(); ++h)
            t->add (a.getHopStrength (h));
    }
}

void testListening()
{
    section ("Funny: listening");

    bool pitches = true;
    std::string heard;
    for (const int note : { 40, 45, 55, 69, 76 })
    {
        InputAnalyzer a;
        a.prepare (fs);
        analyse (a, nullptr, [note] (std::int64_t i) { return pluck ((double) i / fs, 0.0, hzOf (note)); }, 0, 24000);
        pitches = pitches && a.getNote() == note && a.getPitchConfidence() > 0.9f;
        heard += std::to_string (a.getNote()) + " ";
    }
    check (pitches, "plucked E2, A2, G3, A4, E5 are heard as those notes (" + heard + ")");

    // Note starts: every half second, where they start; a held note starts once.
    InputAnalyzer a;
    a.prepare (fs);
    std::vector<std::int64_t> found;
    analyse (a, nullptr, [] (std::int64_t i)
             {
                 const double t = (double) i / fs;
                 return pluck (t, std::floor (t * 2.0) / 2.0 + 0.1, 196.0, 6.0);
             }, 0, 96000, &found);
    bool placed = found.size() == 4;
    for (size_t k = 0; placed && k < found.size(); ++k)
        placed = std::abs ((double) found[k] - (0.1 + 0.5 * (double) k) * fs) < 0.003 * fs;
    check (placed, "a note every half second: " + std::to_string (found.size()) + " note starts, each within 3 ms");

    InputAnalyzer held;
    held.prepare (fs);
    found.clear();
    analyse (held, nullptr, [] (std::int64_t i) { return (float) (0.3 * std::sin (2 * kPi * 220.0 * (double) i / fs)); }, 0, 96000, &found);
    check (found.size() == 1 && held.isPlaying() && held.getLevel() > 0.5f, "a held note starts once, and is heard as playing");

    // Keys from a melody.
    const auto melody = [] (std::vector<int> notes)
    {
        InputAnalyzer k;
        k.prepare (fs);
        for (int rep = 0; rep < 4; ++rep)
            for (size_t i = 0; i < notes.size(); ++i)
                analyse (k, nullptr, [&notes, i] (std::int64_t s) { return pluck ((double) s / fs, 0.0, hzOf (notes[i])); }, 0, 24000);
        return std::make_pair (k.getKeyRoot() + (k.isKeyMinor() ? 100 : 0), k.getKeyConfidence());
    };
    const auto aMinor = melody ({ 57, 60, 64, 57, 62, 57, 67, 64, 57, 60, 69, 64 });
    const auto cMajor = melody ({ 60, 64, 67, 60, 65, 67, 60, 62, 64, 60, 72, 67 });
    check (aMinor.first == 109 && aMinor.second > 0.5f && cMajor.first == 0 && cMajor.second > 0.5f, "an A minor line is heard in A minor, a C major one in C major");

    // Tempo from clicks.
    std::string tempos;
    bool right = true;
    for (const double bpm : { 95.0, 128.0, 174.0 })
    {
        InputAnalyzer c;
        TempoTracker t;
        c.prepare (fs);
        t.prepare (fs);
        analyse (c, &t, clicks (bpm, 0.13), 0, (int) fs * 10);
        right = right && std::abs (t.getBpm() - bpm) < 1.0 && t.getConfidence() > 0.3f;
        tempos += std::to_string ((int) std::lround (t.getBpm())) + " ";
    }
    check (right, "clicks at 95, 128 and 174 BPM are heard at that tempo (" + tempos + ")");
}

/** The engine with a sidechain input and a host or own clock, collecting triggers. */
struct FunnyRig
{
    Engine engine;
    Settings settings;
    std::unique_ptr<Bank> bank = makeDefaultBank();
    int pattern = 0;
    bool hostPlaying = true;
    double bpm = 120.0;
    std::function<float (std::int64_t)> input;
    std::vector<Trigger> triggers;
    std::vector<float> acid;
    std::int64_t now = 0;

    FunnyRig()
    {
        engine.prepare (fs);
        for (auto& p : bank->patterns)
            p.clear();
        settings.funny.on = true;
        settings.channels[4].ownOutput = true;
    }

    void run (int samples)
    {
        std::vector<float> l (480), r (480), al (480), ar (480), side (480);
        while (samples > 0)
        {
            const int n = std::min (480, samples);
            Outputs out;
            out.mainLeft = l.data();
            out.mainRight = r.data();
            out.left[4] = al.data();
            out.right[4] = ar.data();
            for (int i = 0; i < n; ++i)
                side[(size_t) i] = input ? input (now + i) : 0.0f;
            const float* sc[1] = { side.data() };
            Timing t;
            t.hostPlaying = hostPlaying;
            t.bpm = bpm;
            t.hostBeat = (double) now / fs * bpm / 60.0;
            engine.process (settings, t, bank.get(), pattern, nullptr, 0, out, n, sc, 1);
            for (int i = 0; i < engine.getNumTriggers(); ++i)
            {
                auto tr = engine.getTrigger (i);
                tr.sampleOffset += (int) now;
                triggers.push_back (tr);
            }
            acid.insert (acid.end(), al.begin(), al.begin() + n);
            now += n;
            samples -= n;
        }
    }

    std::vector<Trigger> on (int channel) const
    {
        std::vector<Trigger> result;
        for (const auto& t : triggers)
            if (t.channel == channel)
                result.push_back (t);
        return result;
    }
};

/** A strummed chord with a few harmonics on each string, starting at `start` seconds. */
float strum (double t, double start, std::vector<int> notes, double level = 0.12)
{
    double x = 0.0;
    for (size_t k = 0; k < notes.size(); ++k)
    {
        const double u = t - start - 0.01 * (double) k;
        if (u < 0.0)
            continue;
        for (int h = 1; h <= 6; ++h)
            x += level / h * std::exp (-1.2 * u) * std::sin (2 * kPi * hzOf (notes[k]) * h * u + h);
    }
    return (float) x;
}

void testChords()
{
    section ("Funny: chords");

    // Strummed chords, at two sample rates.
    std::string heard;
    bool right = true;
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (const double rate : { 48000.0, 44100.0 })
    {
        ChordListener chords;
        InputAnalyzer a;
        chords.prepare (rate);
        a.prepare (rate);
        const std::vector<std::pair<std::vector<int>, int>> progression = {
            { { 48, 52, 55, 60 }, 0 },          // C
            { { 45, 52, 57, 60, 64 }, 109 },    // A minor
            { { 41, 48, 53, 57, 60 }, 5 },      // F
            { { 43, 47, 50, 55, 59, 67 }, 7 },  // G
            { { 40, 47, 52, 55, 59, 64 }, 104 } // E minor
        };
        std::vector<float> block (480);
        for (const auto& [notes, expected] : progression)
        {
            for (int b = 0; b < (int) (rate / 480); ++b)
            {
                for (int i = 0; i < 480; ++i)
                    block[(size_t) i] = strum ((double) (b * 480 + i) / rate, 0.0, notes);
                a.process (block.data(), 480);
                chords.process (block.data(), 480, a.isPlaying(), a.isKeyMinor());
            }
            const int got = chords.getRoot() + (chords.isMinor() ? 100 : 0);
            right = right && got == expected && chords.getConfidence() > 0.5f;
            heard += std::string (chords.getRoot() >= 0 ? names[chords.getRoot()] : "-") + (chords.isMinor() ? "m " : " ");
        }
    }
    check (right, "strummed C, Am, F, G, Em are heard as those chords, at 48 and 44.1 kHz (" + heard + ")");

    // The bass and the pad follow: an A bass and an E pad, under D major then G minor.
    FunnyRig rig;
    rig.settings.scaleRoot = 9;
    rig.settings.funny.followChords = true;
    for (int s = 0; s < 16; s += 4)
    {
        auto& bass = rig.bank->patterns[0].tracks[5].steps[(size_t) s];
        bass.setFlag (Step::trigFlag, true);
        bass.note = 45;
        auto& pad = rig.bank->patterns[0].tracks[6].steps[(size_t) s];
        pad.setFlag (Step::trigFlag, true);
        pad.note = 64;
    }
    rig.input = [] (std::int64_t i)
    {
        const double t = (double) i / fs;
        return t < 4.0 ? strum (t, std::floor (t), { 50, 54, 57, 62 }) : strum (t, std::floor (t), { 43, 50, 55, 58, 62 });
    };
    rig.run ((int) fs * 8);
    const auto notesIn = [&rig] (int channel, double from, double to)
    {
        std::vector<int> v;
        for (const auto& t : rig.on (channel))
            if (t.sampleOffset >= from * fs && t.sampleOffset < to * fs)
                v.push_back (t.note);
        return v;
    };
    const auto first = notesIn (5, 0.0, 0.4), underD = notesIn (5, 2.0, 4.0), underG = notesIn (5, 6.0, 8.0);
    const auto padD = notesIn (6, 2.0, 4.0), padG = notesIn (6, 6.0, 8.0);
    check (first == std::vector<int> { 45 } && underD == std::vector<int> (4, 50) && underG == std::vector<int> (4, 43),
           "the bass plays the chord's root, on the beats after it is heard (A, then D under D major, G under G minor)");
    check (padD == std::vector<int> (4, 69) && padG == std::vector<int> (4, 62),
           "the pad moves with it into the chord (E becomes A over D major, D over G minor)");
    const auto l = rig.engine.getListening();
    check (l.chordRoot == 7 && l.chordMinor && l.chordFollowed == 19, "the panel can show the chord heard and followed");
}

void testBuild()
{
    section ("Funny: building the song");

    // Every channel once per bar; the player goes from steady, to loud and busy, to soft.
    FunnyRig rig;
    rig.settings.funny.build = true;
    rig.pattern = numPatterns - 1;
    fillChannelTestPattern (rig.bank->patterns[(size_t) rig.pattern]);
    for (int c = 8; c < activeChannels; ++c)   // (the rave, sci-fi and space play on bar lines of their own)
        rig.bank->patterns[(size_t) rig.pattern].tracks[(size_t) c].steps[(size_t) (2 * (c - 8) + 1)].note = 60;
    rig.input = [] (std::int64_t i)
    {
        const double t = (double) i / fs;   // a bar is 2 s
        if (t < 8.0)
            return pluck (t, std::floor (t * 2.0) / 2.0, 220.0, 6.0) * 0.4f;                       // steady: every beat
        if (t < 16.0)
            return pluck (t, std::floor (t * 4.0) / 4.0, 330.0, 8.0) * 1.6f;                       // loud, every eighth
        return pluck (t, std::floor (t * 2.0) / 2.0, 220.0, 6.0) * 0.12f;                          // soft: every beat, quietly
    };
    std::vector<Listening> bars;
    for (int b = 0; b < 14; ++b)
    {
        rig.run ((int) fs * 2);
        bars.push_back (rig.engine.getListening());
    }
    const auto playsIn = [&rig] (int channel, int bar)
    {
        for (const auto& t : rig.on (channel))
            if (t.sampleOffset >= bar * 2 * (int) fs && t.sampleOffset < (bar + 1) * 2 * (int) fs)
                return true;
        return false;
    };
    bool rose = false;
    int peakBar = -1, calmBar = -1;
    for (int b = 0; b < (int) bars.size(); ++b)
    {
        rose = rose || bars[(size_t) b].rising;
        if (peakBar < 0 && bars[(size_t) b].tier == 2)
            peakBar = b;
        if (peakBar >= 0 && calmBar < 0 && bars[(size_t) b].tier == 0)
            calmBar = b;
    }
    check (bars[3].tier == 1 && playsIn (0, 3) && ! playsIn (8, 3), "steady playing: the groove (the kick plays, the rave waits)");
    check (rose && peakBar >= 4 && peakBar <= 7 && playsIn (8, peakBar + 1), "playing harder: a bar of build-up, then the peak (the rave comes in)");
    check (calmBar > peakBar && calmBar <= 13 && ! playsIn (0, 13) && playsIn (2, 13), "playing softly: it calms down (the kick rests, the hats go on)");
}

void testReactions()
{
    section ("Funny: reactions and the tempo lock");

    // Hits: a note start plays the perc on the next sixteenth (6000 samples at 120 BPM).
    {
        FunnyRig rig;
        rig.settings.funny.hits = 1.0f;
        rig.input = [] (std::int64_t i) { return pluck ((double) i / fs, 0.3, 196.0, 8.0); };   // at sample 14400
        rig.run (48000);
        const auto perc = rig.on (3);
        check (perc.size() == 1 && perc[0].sampleOffset == 18000 && ! perc[0].fromSequencer, "hits: a note at 0.3 s plays the perc on the next sixteenth");
    }

    // Echo: three notes, then silence: the acid line answers on the next bar, an octave up into its range.
    {
        FunnyRig rig;
        rig.settings.funny.echo = true;
        rig.input = [] (std::int64_t i)
        {
            const double t = (double) i / fs;
            return pluck (t, 0.0, hzOf (40), 8.0) + pluck (t, 0.5, hzOf (43), 8.0) + pluck (t, 1.0, hzOf (45), 8.0);
        };
        rig.run ((int) fs * 6);
        const auto acid = rig.on (4);
        const bool answered = acid.size() == 3 && acid[0].sampleOffset == 192000 && acid[1].sampleOffset == 216000 && acid[2].sampleOffset == 240000
                              && acid[0].note == 52 && acid[1].note == 55 && acid[2].note == 57;
        check (answered, "echo: E2 G2 A2 answered on the next bar as E3 G3 A3, on the beats they were played ("
                             + std::to_string (acid.size()) + " notes)");
    }

    // Key follow: the A-minor pattern moves to the key it hears from the next bar, keeping its mode: to E minor
    // for an E minor line, nowhere for a C major one (A minor is its relative minor), to B minor for D major.
    {
        const auto follow = [] (std::vector<int> line)
        {
            FunnyRig rig;
            rig.settings.scaleRoot = 9;
            rig.settings.scale = 2;   // the pattern is in A minor
            rig.settings.funny.followKey = true;
            fillDemoPattern (rig.bank->patterns[0]);
            rig.input = [line] (std::int64_t i)
            {
                const double t = (double) i / fs;
                const int k = (int) std::floor (t * 2.0);
                return pluck (t, k * 0.5, hzOf (line[(size_t) (k % (int) line.size())]));
            };
            rig.run ((int) fs * 8);
            FunnyRig plain;
            fillDemoPattern (plain.bank->patterns[0]);
            plain.run ((int) fs * 8);
            const auto moved = rig.on (4), original = plain.on (4);
            const int t = rig.engine.getListening().transpose;
            bool lastBars = moved.size() == original.size() && ! moved.empty();
            for (size_t k = 0; lastBars && k < moved.size(); ++k)
                if (moved[k].sampleOffset >= (int) fs * 6)
                    lastBars = moved[k].note == original[k].note + t;
            return std::make_pair (t, lastBars);
        };
        const auto eMinor = follow ({ 52, 55, 59, 52, 57, 55, 54, 52, 59, 64, 55, 52 });
        const auto cMajor = follow ({ 60, 64, 67, 60, 65, 67, 60, 62, 64, 60, 72, 67 });
        const auto dMajor = follow ({ 62, 66, 69, 62, 67, 69, 62, 64, 66, 62, 74, 69 });
        check (eMinor.first == -5 && eMinor.second, "key follow: heard in E minor, the A minor acid line moves down to E minor");
        check (cMajor.first == 0 && cMajor.second && dMajor.first == 2 && dMajor.second,
               "and heard in a major key it moves to that key's relative minor (C major: stays in A minor; D major: B minor)");
    }

    // In key: a note outside the heard key's scale moves into it (a Phrygian B flat, heard in A minor, plays A).
    {
        FunnyRig rig;
        rig.settings.scaleRoot = 9;
        rig.settings.scale = 4;   // A Phrygian
        rig.settings.funny.followKey = true;
        for (int s = 0; s < 16; s += 4)
        {
            auto& st = rig.bank->patterns[0].tracks[4].steps[(size_t) s];
            st.setFlag (Step::trigFlag, true);
            st.note = 58;
        }
        const std::vector<int> line { 57, 60, 64, 57, 62, 57, 67, 64, 57, 60, 69, 64 };
        rig.input = [line] (std::int64_t i)
        {
            const double t = (double) i / fs;
            const int k = (int) std::floor (t * 2.0);
            return pluck (t, k * 0.5, hzOf (line[(size_t) (k % (int) line.size())]));
        };
        rig.run ((int) fs * 6);
        const auto acid = rig.on (4);
        check (! acid.empty() && acid.front().note == 58 && acid.back().note == 57, "in key: once it hears A minor, the Phrygian B flat moves into it (to A)");
    }

    // Space: while you play, the acid line steps back.
    {
        const auto acidLevel = [] (float space)
        {
            FunnyRig rig;
            rig.settings.funny.space = space;
            fillDemoPattern (rig.bank->patterns[0]);
            rig.input = [] (std::int64_t i) { return (float) (0.3 * std::sin (2 * kPi * 220.0 * (double) i / fs)); };
            rig.run ((int) fs * 4);
            double sum = 0.0;
            for (size_t i = 48000; i < rig.acid.size(); ++i)
                sum += (double) rig.acid[i] * rig.acid[i];
            return std::sqrt (sum / (double) (rig.acid.size() - 48000));
        };
        const double open = acidLevel (0.0f), spaced = acidLevel (1.0f);
        check (spaced < 0.35 * open && spaced > 0.0, "space: while you play, the acid line is " + std::to_string (spaced / open) + " as loud");
    }

    // The tempo lock: the own clock follows clicks at 128 BPM, and the kick lands on them.
    {
        FunnyRig rig;
        rig.hostPlaying = false;
        rig.settings.ownClock = true;
        rig.settings.ownTempo = 120.0;
        rig.settings.tempoLock = true;
        rig.pattern = numPatterns - 1;
        fillChannelTestPattern (rig.bank->patterns[(size_t) rig.pattern]);
        rig.input = clicks (128.0, 0.21);
        rig.run ((int) fs * 20);
        double worst = 0.0;
        int late = 0;
        const double period = 60.0 / 128.0 * fs;
        for (const auto& kick : rig.on (0))
            if (kick.sampleOffset > (int) fs * 14)
            {
                const double sinceFirst = (double) kick.sampleOffset - 0.21 * fs;
                const double error = sinceFirst - std::round (sinceFirst / period) * period;
                worst = std::max (worst, std::abs (error));
                ++late;
            }
        check (std::abs (rig.engine.getClockBpm() - 128.0) < 1.0 && late >= 2 && worst < 0.01 * fs,
               "tempo lock: the own clock runs at " + std::to_string (rig.engine.getClockBpm()) + " BPM, its kicks within "
                   + std::to_string (worst / fs * 1000.0) + " ms of the clicks");
    }
}
} // namespace

void runFunnyTests()
{
    testListening();
    testChords();
    testBuild();
    testReactions();
}
