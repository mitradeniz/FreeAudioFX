// Tests for Rhythmic Acid's machines and channel strips: every machine sounds,
// stays finite and falls exactly silent; pitch, slides and accents on the acid
// line; kick pitch drop, open and closed hats, the pad's voices and chorus;
// the kick's and the bass's models (rumble, hard, boom; sub, grit, reese);
// the filter types, drive and the tempo-locked LFOs; and how much CPU a full
// groove takes.

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"
#include "groovebox/Machines.h"
#include "groovebox/SynthDsp.h"

#include <chrono>
#include <functional>
#include <cmath>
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

struct Rendered
{
    std::vector<float> left, right;
};

/** Plays notes on one machine directly. */
Rendered play (Role role, const std::vector<std::pair<int, NoteStart>>& ons, const std::vector<std::pair<int, NoteStart>>& offs,
               int samples, MachineControls controls = {})
{
    static const auto sample = makeDefaultSample (fs);
    auto m = makeMachine (role);
    m->prepare (fs);
    m->setSample (sample.get(), {});
    Rendered out;
    out.left.assign ((size_t) samples, 0.0f);
    out.right.assign ((size_t) samples, 0.0f);
    for (int pos = 0; pos < samples; pos += 32)
    {
        for (const auto& on : ons)
            if (on.first >= pos && on.first < pos + 32) m->noteOn (on.second, controls);
        for (const auto& off : offs)
            if (off.first >= pos && off.first < pos + 32) m->noteOff (off.second.id, off.second.note);
        const int n = std::min (32, samples - pos);
        m->render (out.left.data() + pos, out.right.data() + pos, n, controls);
        if (! m->isStereo())
            std::copy (out.left.begin() + pos, out.left.begin() + pos + n, out.right.begin() + pos);
    }
    return out;
}

NoteStart note (int number, float velocity = 0.8f, std::uint32_t id = 1, bool accent = false, bool legato = false)
{
    NoteStart n;
    n.note = number;
    n.velocity = velocity;
    n.id = id;
    n.accent = accent;
    n.legato = legato;
    return n;
}

double peak (const std::vector<float>& v, size_t from = 0, size_t to = SIZE_MAX)
{
    double p = 0.0;
    for (size_t i = from; i < std::min (to, v.size()); ++i)
        p = std::max (p, (double) std::abs (v[i]));
    return p;
}

double rms (const std::vector<float>& v, size_t from, size_t to)
{
    double s = 0.0;
    to = std::min (to, v.size());
    for (size_t i = from; i < to; ++i)
        s += (double) v[i] * v[i];
    return to > from ? std::sqrt (s / (double) (to - from)) : 0.0;
}

bool finite (const std::vector<float>& v)
{
    for (float x : v)
        if (! std::isfinite (x)) return false;
    return true;
}

double frequency (const std::vector<float>& v, size_t from, size_t to)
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

/** Energy at one frequency (Goertzel). */
double energyAt (const std::vector<float>& v, size_t from, size_t to, double hz)
{
    const double w = 2.0 * 3.141592653589793 * hz / fs, k = 2.0 * std::cos (w);
    double s1 = 0.0, s2 = 0.0;
    for (size_t i = from; i < to; ++i)
    {
        const double s0 = v[i] + k * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return (s1 * s1 + s2 * s2 - k * s1 * s2) / (double) ((to - from) * (to - from));
}

/** Brightness: share of the signal's energy in its first difference. */
double brightness (const std::vector<float>& v, size_t from, size_t to)
{
    double diff = 0.0, all = 0.0;
    for (size_t i = from + 1; i < to; ++i)
    {
        diff += (double) (v[i] - v[i - 1]) * (v[i] - v[i - 1]);
        all += (double) v[i] * v[i];
    }
    return all > 0.0 ? diff / all : 0.0;
}

//==============================================================================
void testEveryMachine()
{
    section ("Machines: every machine sounds and falls silent");

    const std::pair<Role, int> machines[] = { { Role::kick, 36 }, { Role::snare, 38 }, { Role::hats, 42 }, { Role::perc, 45 },
                                              { Role::acid, 45 }, { Role::bass, 45 }, { Role::pad, 57 }, { Role::sampler, 69 },
                                              { Role::rave, 60 }, { Role::scifi, 48 }, { Role::space, 57 } };
    for (const auto& [role, number] : machines)
    {
        auto m = makeMachine (role);
        m->prepare (fs);
        MachineControls c;
        c.cutoff = 2000.0f;
        c.resonance = 0.5f;
        c.envMod = 0.5f;
        const auto r = play (role, { { 0, note (number) } }, { { 4800, note (number) } }, (int) fs * 6, c);
        const double p = peak (r.left);
        const bool silentAtEnd = peak (r.left, r.left.size() - 4800) == 0.0 && peak (r.right, r.right.size() - 4800) == 0.0;
        check (p > 0.05 && p < 1.6 && finite (r.left) && silentAtEnd,
               std::string (channelName ((int) role)) + ": peak " + std::to_string (p) + ", then exactly silent");
    }

    // Wild settings: nothing explodes.
    std::mt19937 rng (11);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    bool allFinite = true;
    double loudest = 0.0;
    for (int trial = 0; trial < 40; ++trial)
    {
        const auto role = (Role) (trial % 11);
        MachineControls c;
        c.model = trial % numModels;
        c.pitch = (u (rng) - 0.5f) * 48.0f;
        c.decayScale = decayScale (u (rng));
        c.attack = attackSeconds (u (rng));
        c.color = u (rng); c.shape = u (rng); c.accent = u (rng);
        c.glide = glideSeconds (u (rng));
        c.cutoff = cutoffHz (u (rng));
        c.resonance = u (rng);
        c.envMod = u (rng);
        std::vector<std::pair<int, NoteStart>> ons, offs;
        for (int k = 0; k < 8; ++k)
        {
            const int n = 24 + (int) (u (rng) * 80.0f);
            ons.push_back ({ k * 3000, note (n, 1.0f, (std::uint32_t) k + 1, k % 2 == 0, k % 3 == 1) });
            offs.push_back ({ k * 3000 + 2500, note (n, 0.0f, (std::uint32_t) k + 1) });
        }
        const auto r = play (role, ons, offs, (int) fs, c);
        allFinite = allFinite && finite (r.left) && finite (r.right);
        loudest = std::max (loudest, peak (r.left));
    }
    check (allFinite && loudest < 4.0, "random settings and notes on every machine: finite, loudest " + std::to_string (loudest));
}

void testAcid()
{
    section ("Machines: the acid line");

    MachineControls open;
    open.cutoff = 3000.0f;
    open.resonance = 0.3f;
    const auto a = play (Role::acid, { { 0, note (57) } }, {}, 24000, open);
    const double hz = frequency (a.left, 4800, 20000);
    check (std::abs (hz - 220.0) < 2.0, "A2 plays at 220 Hz (" + std::to_string (hz) + ")");

    // A slide glides to the next note and does not start the filter envelope again.
    MachineControls c;
    c.cutoff = 400.0f;
    c.resonance = 0.6f;
    c.envMod = 0.8f;
    c.glide = 0.06f;
    const auto slid = play (Role::acid, { { 0, note (45, 0.8f, 1) }, { 24000, note (57, 0.8f, 2, false, true) } }, { { 30000, note (45, 0.0f, 1) } }, 48000, c);
    const auto fresh = play (Role::acid, { { 0, note (45, 0.8f, 1) }, { 24000, note (57, 0.8f, 2) } }, { { 23000, note (45, 0.0f, 1) } }, 48000, c);
    const double during = frequency (slid.left, 24300, 26200), after = frequency (slid.left, 34000, 46000);
    check (during > 115.0 && during < 205.0 && std::abs (after - 220.0) < 3.0,
           "a slide glides from 110 Hz to 220 Hz (" + std::to_string (during) + " Hz on the way)");
    check (brightness (slid.left, 24100, 25100) < 0.7 * brightness (fresh.left, 24100, 25100),
           "and keeps the filter where it was, instead of opening it again");

    const auto plain = play (Role::acid, { { 0, note (45) } }, {}, 12000, c);
    MachineControls accented = c;
    accented.accent = 1.0f;
    const auto hit = play (Role::acid, { { 0, note (45, 0.8f, 1, true) } }, {}, 12000, accented);
    check (peak (hit.left) > 1.25 * peak (plain.left), "an accent is louder");
    check (brightness (hit.left, 0, 2400) > brightness (plain.left, 0, 2400), "and brighter");

    MachineControls dark = c, bright = c;
    dark.cutoff = 200.0f;
    bright.cutoff = 4000.0f;
    dark.envMod = bright.envMod = 0.0f;
    const auto d = play (Role::acid, { { 0, note (45) } }, {}, 12000, dark);
    const auto b = play (Role::acid, { { 0, note (45) } }, {}, 12000, bright);
    check (brightness (b.left, 2000, 10000) > 3.0 * brightness (d.left, 2000, 10000), "the cutoff darkens and brightens it");

    MachineControls squelch = dark;
    squelch.resonance = 0.95f;
    const auto s = play (Role::acid, { { 0, note (45) } }, {}, 12000, squelch);
    check (finite (s.left) && peak (s.left) < 2.0, "full resonance stays tame (" + std::to_string (peak (s.left)) + ")");
}

void testDrumsAndPad()
{
    section ("Machines: drums, bass and pad");

    const auto kick = play (Role::kick, { { 0, note (36) } }, {}, 24000);
    const double early = frequency (kick.left, 0, 600), late = frequency (kick.left, 6000, 12000);
    check (early > 1.5 * late && late > 35.0 && late < 70.0, "the kick drops from " + std::to_string (early) + " Hz to " + std::to_string (late) + " Hz");

    MachineControls closed, opened;
    closed.shape = 0.0f;
    opened.shape = 1.0f;
    const auto c = play (Role::hats, { { 0, note (42) } }, {}, 48000, closed);
    const auto o = play (Role::hats, { { 0, note (42) } }, {}, 48000, opened);
    check (rms (o.left, 9600, 14400) > 10.0 * rms (c.left, 9600, 14400), "open hats ring on, closed ones do not");
    check (brightness (c.left, 0, 2000) > 1.0, "hats are bright");

    MachineControls reese;
    reese.shape = 1.0f;
    reese.color = 0.0f;
    const auto bass = play (Role::bass, { { 0, note (45) } }, { { 24000, note (45) } }, 48000, reese);
    const auto held = rms (bass.left, 12000, 24000), released = rms (bass.left, 36000, 48000);
    check (held > 0.05 && released == 0.0, "the bass holds while the note does and stops after it");
    MachineControls withSub;
    withSub.color = 1.0f;
    MachineControls noSub;
    noSub.color = 0.0f;
    const auto sub = play (Role::bass, { { 0, note (45) } }, {}, 24000, withSub);
    const auto nosub = play (Role::bass, { { 0, note (45) } }, {}, 24000, noSub);
    check (brightness (sub.left, 6000, 18000) < brightness (nosub.left, 6000, 18000), "the sub adds low end");

    std::vector<std::pair<int, NoteStart>> chord;
    for (int k = 0; k < 4; ++k)
        chord.push_back ({ 0, note (57 + 3 * k + (k > 1 ? 1 : 0), 0.8f, (std::uint32_t) k + 1) });
    const auto pad = play (Role::pad, chord, {}, 48000);
    double difference = 0.0;
    for (size_t i = 24000; i < 48000; ++i)
        difference = std::max (difference, (double) std::abs (pad.left[i] - pad.right[i]));
    check (rms (pad.left, 24000, 48000) > 0.05 && difference > 0.01, "a four-note pad chord in stereo (chorus)");

    MachineControls slow;
    slow.attack = 0.5f;
    const auto swell = play (Role::pad, { { 0, note (57) } }, {}, 48000, slow);
    check (rms (swell.left, 0, 2400) < 0.3 * rms (swell.left, 24000, 28800), "the attack swells the pad in");
}

//==============================================================================
/** Runs the whole engine on a pattern. */
std::vector<float> renderEngine (const Settings& settings, const Bank& bank, int pattern, int samples, int block)
{
    Engine engine;
    engine.prepare (fs);
    std::vector<float> l ((size_t) samples), r ((size_t) samples);
    Timing timing;
    timing.hostPlaying = true;
    for (int pos = 0; pos < samples; pos += block)
    {
        const int n = std::min (block, samples - pos);
        Outputs out;
        out.mainLeft = l.data() + pos;
        out.mainRight = r.data() + pos;
        timing.hostBeat = pos / fs * 2.0;
        engine.process (settings, timing, &bank, pattern, nullptr, 0, out, n);
    }
    return l;
}

void testRave()
{
    section ("Machines: rave");

    const auto model = [] (int index, float shape = 0.0f)
    {
        MachineControls c;
        c.model = index;
        c.shape = shape;
        return c;
    };

    // Every model sounds; the sustaining ones stop soon after the key, the stab decays by itself.
    bool sounds = true, stops = true;
    for (int m = 0; m < numModels; ++m)
    {
        const auto r = play (Role::rave, { { 0, note (60) } }, { { 24000, note (60) } }, 96000, model (m));
        sounds = sounds && peak (r.left, 0, 24000) > 0.05;
        stops = stops && peak (r.left, 24000 + 24000) == 0.0;
    }
    const auto stab = play (Role::rave, { { 0, note (60) } }, {}, 96000, model (1));
    check (sounds && stops && peak (stab.left, 72000) == 0.0, "hoover, stab, piano and organ sound, and fall silent");

    // Chord memory: Shape at "minor 7" plays C, Eb, G, Bb; not E.
    const auto chord = play (Role::rave, { { 0, note (60) } }, {}, 12000, model (3, 0.55f));
    const auto at = [&chord] (int n) { return energyAt (chord.left, 1000, 9000, synth::noteHz ((float) n)); };
    check (at (63) > 20.0 * at (64) && at (70) > 20.0 * at (69) && at (67) > 20.0 * at (66), "chord memory: a minor 7 chord from one key (organ)");

    // The hoover dives into its note.
    const auto hoover = play (Role::rave, { { 0, note (48) } }, {}, 24000, model (0, 1.0f));
    const auto early = energyAt (hoover.left, 0, 1200, synth::noteHz (48.0f + 9.0f)), late = energyAt (hoover.left, 12000, 14400, synth::noteHz (48.0f + 9.0f));
    const auto settled = energyAt (hoover.left, 12000, 14400, synth::noteHz (48.0f));
    check (early > 4.0 * late && settled > 4.0 * late, "the hoover starts high and dives onto its note");

    // The piano decays even while held; the organ does not.
    const auto piano = play (Role::rave, { { 0, note (60) } }, {}, 96000, model (2));
    const auto organ = play (Role::rave, { { 0, note (60) } }, {}, 96000, model (3));
    check (rms (piano.left, 72000, 96000) < 0.3 * rms (piano.left, 2400, 12000) && rms (organ.left, 72000, 96000) > 0.8 * rms (organ.left, 2400, 12000),
           "the piano decays while held, the organ holds");
}

void testLowEnd()
{
    section ("Machines: kick and bass models");

    check (hasModels (Role::kick) && hasModels (Role::bass) && std::string (modelName (Role::kick, 1)) == "Rumble"
               && std::string (modelName (Role::bass, 1)) == "Sub",
           "the kick and the bass have four models each");

    const auto kickWith = [] (int model, float color = 0.0f)
    {
        MachineControls c;
        c.model = model;
        c.color = color;
        c.shape = 0.5f;
        return c;
    };
    const int beat = 22500;   // 128 BPM

    // Every kick model sounds and falls exactly silent.
    bool kicksEnd = true;
    for (int m = 0; m < numModels; ++m)
    {
        const auto r = play (Role::kick, { { 0, note (36) } }, {}, 5 * 48000, kickWith (m, 0.35f));
        kicksEnd = kicksEnd && peak (r.left, 0, 4800) > 0.2 && peak (r.left, 4 * 48000) == 0.0 && finite (r.left);
    }
    check (kicksEnd, "classic, rumble, hard and boom sound and fall exactly silent");

    // Rumble: a low roar after the kick (only lows), ducked under the next kick.
    const auto classic = play (Role::kick, { { 0, note (36) }, { beat, note (36) } }, {}, 2 * beat, kickWith (0));
    const auto rumble = play (Role::kick, { { 0, note (36) }, { beat, note (36) } }, {}, 2 * beat, kickWith (1));
    std::vector<float> tail ((size_t) (2 * beat));
    for (size_t i = 0; i < tail.size(); ++i)
        tail[i] = rumble.left[i] - classic.left[i];
    check (rms (tail, 7200, 19200) > 3.0 * rms (classic.left, 7200, 19200) && brightness (tail, 4800, 19200) < 0.002,
           "rumble: a dark low roar rises after the kick");
    check (rms (tail, (size_t) beat + 240, (size_t) beat + 1680) < 0.25 * rms (tail, (size_t) beat - 4800, (size_t) beat),
           "rumble: the roar ducks under the next kick");

    // Hard: driven, so brighter and fuller than the classic kick, and no louder at its peak.
    const auto hard = play (Role::kick, { { 0, note (36) } }, {}, beat, kickWith (2));
    check (brightness (hard.left, 480, 9600) > 2.0 * brightness (classic.left, 480, 9600) && rms (hard.left, 2400, 9600) > 1.5 * rms (classic.left, 2400, 9600)
               && peak (hard.left) <= 1.05 * peak (classic.left),
           "hard: the kick and its rumble driven into distortion");

    // Boom: long and low, settling near its base pitch; a new boom takes over without a click.
    const auto boom = play (Role::kick, { { 0, note (36) } }, {}, 48000, kickWith (3));
    const double settledHz = frequency (boom.left, 14400, 33600);
    const auto twice = play (Role::kick, { { 0, note (36) }, { 9000, note (36) } }, {}, 24000, kickWith (3));
    double jump = 0.0;
    for (size_t i = 8990; i < 9100; ++i)
        jump = std::max (jump, (double) std::abs (twice.left[i] - twice.left[i - 1]));
    check (rms (boom.left, 28800, 38400) > 0.1 * rms (boom.left, 960, 4800) && std::abs (settledHz - 46.0) < 4.0 && jump < 0.03,
           "boom: a long low boom near 46 Hz; a new one takes over without a click");

    // Bass models.
    const auto bassWith = [] (int model, float color, float shape = 0.0f)
    {
        MachineControls c;
        c.model = model;
        c.color = color;
        c.shape = shape;
        return c;
    };
    const auto deep = play (Role::bass, { { 0, note (45) } }, { { 24000, note (45) } }, 48000, bassWith (1, 1.0f));
    const auto onNote = play (Role::bass, { { 0, note (45) } }, { { 24000, note (45) } }, 48000, bassWith (1, 0.0f));
    const auto saw = play (Role::bass, { { 0, note (45) } }, { { 24000, note (45) } }, 48000, bassWith (0, 0.4f));
    const double subHz = frequency (deep.left, 4800, 21600), noteHz = frequency (onNote.left, 4800, 21600);
    const auto lowNote = play (Role::bass, { { 0, note (33) } }, { { 24000, note (33) } }, 48000, bassWith (1, 1.0f));
    check (std::abs (subHz - 55.0) < 1.0 && std::abs (noteHz - 110.0) < 1.5 && brightness (deep.left, 4800, 21600) < 0.01 * brightness (saw.left, 4800, 21600)
               && std::abs (frequency (lowNote.left, 4800, 21600) - 55.0) < 1.0,
           "sub: a pure sine an octave below the note (Sub), or on it; never below 34 Hz (A1 stays at 55 Hz)");
    check (peak (deep.left, 0, 24) < 0.1 * peak (deep.left, 2400, 21600) && peak (deep.left, 36000) == 0.0,
           "sub: starts without a click and stops after the key");

    const auto grit = play (Role::bass, { { 0, note (45) } }, { { 24000, note (45) } }, 48000, bassWith (2, 0.0f, 0.3f));
    const auto gritSub = play (Role::bass, { { 0, note (45) } }, { { 24000, note (45) } }, 48000, bassWith (2, 1.0f, 0.3f));
    check (brightness (grit.left, 480, 4800) > brightness (saw.left, 480, 4800) && energyAt (gritSub.left, 480, 9600, 55.0) > 10.0 * energyAt (grit.left, 480, 9600, 55.0),
           "grit: driven brighter than the saw, with a clean sub under it (Sub)");

    const auto reese = play (Role::bass, { { 0, note (45) } }, { { 24000, note (45) } }, 48000, bassWith (3, 0.0f, 0.5f));
    check (peak (reese.left, 0, 24000) > 0.1 && peak (reese.left, 40000) == 0.0 && finite (reese.left) && finite (grit.left),
           "reese: sounds and falls silent");
}

void testSciFi()
{
    section ("Machines: sci-fi");

    const auto model = [] (int index, float color = 0.5f, float shape = 0.0f)
    {
        MachineControls c;
        c.model = index;
        c.color = color;
        c.shape = shape;
        return c;
    };

    bool sounds = true, stops = true;
    for (int m = 0; m < numModels; ++m)
    {
        const auto r = play (Role::scifi, { { 0, note (57) } }, { { 24000, note (57) } }, 48000 * 5, model (m));
        sounds = sounds && peak (r.left, 0, 24000) > 0.05;
        stops = stops && peak (r.left, 48000 * 4) == 0.0;
    }
    check (sounds && stops, "ring, S&H, laser and metal sound, and fall silent");

    // Ring modulation: the sum and difference of the note and the second oscillator, not the note itself.
    const auto ring = play (Role::scifi, { { 0, note (57) } }, {}, 12000, model (0, 2.0f / 3.37f));   // ratio 2.5
    const auto at = [&ring] (double hz) { return energyAt (ring.left, 1000, 9000, hz); };
    check (at (330.0) > 20.0 * at (220.0) && at (770.0) > 20.0 * at (220.0),
           "ring: A3 against a second oscillator at 2.5 times its pitch gives 330 and 770 Hz, not 220");

    // S&H: the pitch holds for an eighth note (12000 samples at 120 BPM), then jumps.
    const auto sh = play (Role::scifi, { { 0, note (57) } }, {}, 48000, model (1, 1.0f, 0.5f));
    std::vector<double> steps;
    for (int k = 0; k < 4; ++k)
        steps.push_back (frequency (sh.left, (size_t) (k * 12000 + 1000), (size_t) (k * 12000 + 11000)));
    const bool held = std::abs (frequency (sh.left, 1000, 5000) - frequency (sh.left, 6000, 11000)) < 0.03 * steps[0];
    const bool jumps = std::abs (steps[1] - steps[0]) > 0.03 * steps[0] || std::abs (steps[2] - steps[1]) > 0.03 * steps[1];
    check (held && jumps, "S&H: the pitch holds for an eighth note, then jumps");

    // Laser: from high down to the note.
    const auto laser = play (Role::scifi, { { 0, note (57) } }, {}, 24000, model (2, 0.0f, 0.5f));
    check (frequency (laser.left, 0, 1200) > 3.0 * frequency (laser.left, 12000, 20000), "laser: it falls from far above");

    // Metal: inharmonic partials.
    const auto metal = play (Role::scifi, { { 0, note (57) } }, {}, 24000, model (3, 0.0f, 0.5f));
    check (energyAt (metal.left, 1000, 9000, 220.0 * (1.0 + 1.4142)) > 10.0 * energyAt (metal.left, 1000, 9000, 220.0 * 2.0),
           "metal: partials at odd, inharmonic ratios");
}

void testSpace()
{
    section ("Machines: space");

    const auto model = [] (int index, float color = 0.5f, float shape = 0.5f)
    {
        MachineControls c;
        c.model = index;
        c.color = color;
        c.shape = shape;
        return c;
    };

    bool sounds = true, stops = true;
    for (int m = 0; m < 3; ++m)
    {
        const auto r = play (Role::space, { { 0, note (57) } }, { { 24000, note (57) } }, 48000 * 3, model (m));
        sounds = sounds && peak (r.left, 0, 24000) > 0.03;
        stops = stops && peak (r.left, 48000 * 2) == 0.0;
    }
    check (sounds && stops, "brass, strings and choir sound, and fall silent");

    const auto strings = play (Role::space, { { 0, note (57) } }, {}, 24000, model (1));
    check (rms (strings.left, 0, 960) < 0.2 * rms (strings.left, 14400, 24000), "strings swell in slowly");

    const auto brass = play (Role::space, { { 0, note (57) } }, {}, 48000, model (0));
    check (brightness (brass.left, 4800, 9600) > 1.5 * brightness (brass.left, 960, 2400), "brass: the filter swells open after the note starts");

    // The vocoder needs the sidechain: silent without it, and it takes on its spectrum.
    const auto vocode = [] (std::function<float (int)> input)
    {
        auto m = makeMachine (Role::space);
        m->prepare (fs);
        MachineControls c;
        c.model = 3;
        c.shape = 0.0f;
        std::vector<float> l (24000), r (24000), side (32);
        for (int pos = 0; pos < 24000; pos += 32)
        {
            if (pos == 0)
                for (int k : { 45, 52, 57 })
                    m->noteOn (note (k, 0.8f, (std::uint32_t) k), c);
            for (int i = 0; i < 32; ++i)
                side[(size_t) i] = input ? input (pos + i) : 0.0f;
            c.sidechain = input ? side.data() : nullptr;
            m->render (l.data() + pos, r.data() + pos, 32, c);
        }
        return l;
    };
    const auto silent = vocode ({});
    const auto low = vocode ([] (int i) { return 0.5f * (float) std::sin (2.0 * 3.141592653589793 * 220.0 * i / fs); });
    const auto high = vocode ([] (int i) { return 0.5f * (float) std::sin (2.0 * 3.141592653589793 * 2600.0 * i / fs); });
    check (peak (silent) == 0.0 && rms (low, 4800, 24000) > 0.005 && rms (high, 4800, 24000) > 0.001
               && energyAt (low, 4800, 24000, 220.0) > 10.0 * energyAt (high, 4800, 24000, 220.0),
           "the vocoder: silent without the sidechain, and its bands follow the sidechain's");
}

void testStrips()
{
    section ("Machines: filter, drive and LFOs on the channel strip");

    auto bank = makeDefaultBank();
    auto& bass = bank->patterns[2].tracks[5];
    bass.steps[0].setFlag (Step::trigFlag, true);
    bass.steps[0].note = 33;
    bass.steps[0].length = 255;

    Settings lowpass;
    lowpass.channels[5].params[paramCutoff] = cutoffNormalised (20000.0f);
    lowpass.channels[5].params[paramEnvMod] = 0.0f;
    Settings highpass = lowpass;
    highpass.channels[5].params[paramFilterType] = choiceNormalised (paramFilterType, filterHp);
    highpass.channels[5].params[paramCutoff] = cutoffNormalised (2000.0f);
    const auto open = renderEngine (lowpass, *bank, 2, 24000, 512);
    const auto thin = renderEngine (highpass, *bank, 2, 24000, 512);
    check (rms (thin, 4800, 24000) < 0.25 * rms (open, 4800, 24000), "a high-pass at 2 kHz takes the body out of a low bass");

    Settings dark = lowpass;
    dark.channels[5].params[paramCutoff] = cutoffNormalised (150.0f);   // nearly a sine
    Settings driven = dark;
    driven.channels[5].params[paramDrive] = 1.0f;
    const auto soft = renderEngine (dark, *bank, 2, 24000, 512);
    const auto hot = renderEngine (driven, *bank, 2, 24000, 512);
    check (brightness (hot, 4800, 24000) > 1.5 * brightness (soft, 4800, 24000), "drive adds harmonics");

    Settings wobble = lowpass;
    wobble.channels[5].params[paramCutoff] = cutoffNormalised (400.0f);
    wobble.channels[5].params[paramLfo1Depth] = 1.0f;
    wobble.channels[5].params[paramLfo1Rate] = choiceNormalised (paramLfo1Rate, 5);   // a quarter note
    wobble.channels[5].params[paramLfo1Target] = choiceNormalised (paramLfo1Target, lfoCutoff);
    const auto w = renderEngine (wobble, *bank, 2, 48000, 512);
    // At 120 BPM a quarter note is 24000 samples: brightest near 6000, darkest near 18000.
    check (brightness (w, 4000, 8000) > 3.0 * brightness (w, 16000, 20000), "a quarter-note LFO sweeps the cutoff in time with the beat");
    const auto w2 = renderEngine (wobble, *bank, 2, 48000, 97);
    double worst = 0.0;
    for (size_t i = 0; i < w.size(); ++i)
        worst = std::max (worst, (double) std::abs (w[i] - w2[i]));
    check (worst < 1.0e-4, "and does the same at another block size");

    Settings stepped = lowpass;
    stepped.channels[5].params[paramLfo2Depth] = 1.0f;
    stepped.channels[5].params[paramLfo2Rate] = choiceNormalised (paramLfo2Rate, 3);  // an eighth
    stepped.channels[5].params[paramLfo2Target] = choiceNormalised (paramLfo2Target, lfoPitch);
    const auto sh = renderEngine (stepped, *bank, 2, 48000, 512);
    const double f1 = frequency (sh, 1000, 11000), f2 = frequency (sh, 13000, 23000);
    check (std::abs (f1 - f2) > 1.0, "the random LFO steps the pitch every eighth (" + std::to_string (f1) + " / " + std::to_string (f2) + " Hz)");
}

constexpr double kPiTest = 3.14159265358979323846;

/** How much of a sound lies between lowHz and highHz, in dB of the whole (Hann window, a DFT bin by bin).
    Below a tone's fundamental only what folded back from above Nyquist can be there: that is the alias. */
double bandDb (const std::vector<float>& x, size_t from, size_t to, double lowHz, double highHz)
{
    const size_t n = to - from;
    std::vector<double> w (n);
    double total = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        w[i] = (0.5 - 0.5 * std::cos (2.0 * kPiTest * (double) i / (double) n)) * x[from + i];
        total += w[i] * w[i];
    }
    double band = 0.0;
    for (size_t k = (size_t) std::ceil (lowHz * n / fs); (double) k <= highHz * n / fs; ++k)
    {
        double re = 0.0, im = 0.0;
        const double step = 2.0 * kPiTest * (double) k / (double) n;
        for (size_t i = 0; i < n; ++i)
        {
            re += w[i] * std::cos (step * (double) i);
            im -= w[i] * std::sin (step * (double) i);
        }
        band += 2.0 * (re * re + im * im) / (double) n;   // (Parseval: both halves of the spectrum)
    }
    return 10.0 * std::log10 (std::max (1.0e-30, band) / std::max (1.0e-30, total));
}

void testQuality()
{
    section ("Machines: ECO, HIGH and ULTRA quality");

    // The half-band filter: flat below, deaf above.
    {
        synth::HalfBand up, down;
        double inPower = 0.0, outPower = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            const float x = (float) std::sin (2.0 * kPiTest * 0.2 * i);   // 0.4 of the lower rate's Nyquist
            float a, b;
            up.up (x, a, b);
            const float y = down.down (a, b);
            if (i >= 1000)
            {
                inPower += x * x;
                outPower += y * y;
            }
        }
        synth::HalfBand alias;
        double folded = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            // 0.7 of the higher rate's Nyquist: above the lower rate's, so only an alias could come out.
            const float y = alias.down ((float) std::sin (kPiTest * 0.7 * (2 * i)), (float) std::sin (kPiTest * 0.7 * (2 * i + 1)));
            if (i >= 1000)
                folded += y * y;
        }
        const double gainDb = 10.0 * std::log10 (outPower / inPower), aliasDb = 10.0 * std::log10 (folded / 23500.0 + 1.0e-20);
        check (std::abs (gainDb) < 0.05 && aliasDb < -90.0,
               "the half-band filter passes 0.4 of Nyquist unchanged and keeps out what would fold back ("
                   + std::to_string (gainDb) + " dB, alias " + std::to_string (aliasDb) + " dB)");
    }

    // The acid line, driven hard on a high note: ULTRA folds back far less than ECO; HIGH is in between.
    {
        MachineControls c;
        c.cutoff = 20000.0f;
        c.resonance = 0.0f;
        c.envMod = 0.0f;
        c.shape = 1.0f;   // the most drive
        c.color = 0.0f;   // a saw
        double eco = 0.0, high = 0.0, ultra = 0.0;
        for (int q : { qualityEco, qualityHigh, qualityUltra })
        {
            c.quality = q;
            const auto r = play (Role::acid, { { 0, note (88, 1.0f) } }, {}, 24000, c);   // E6
            const double db = bandDb (r.left, 4000, 20000, 100.0, 1100.0);   // (E6 is at 1319 Hz)
            (q == qualityEco ? eco : q == qualityHigh ? high : ultra) = db;
        }
        std::printf ("  acid line, aliases below the note: ECO %.1f dB, HIGH %.1f dB, ULTRA %.1f dB\n", eco, high, ultra);
        check (ultra < eco - 10.0 && ultra < high - 6.0, "the acid line: ULTRA folds back much less than ECO and HIGH (ECO "
                   + std::to_string (eco) + ", HIGH " + std::to_string (high) + ", ULTRA " + std::to_string (ultra) + " dB)");
    }

    // The grit bass and the hard kick.
    {
        MachineControls c;
        c.model = 2;   // grit
        c.color = 0.0f;
        double lo = 0.0, hi = 0.0;
        for (int q : { qualityHigh, qualityUltra })
        {
            c.quality = q;
            const auto r = play (Role::bass, { { 0, note (72, 1.0f) } }, {}, 24000, c);   // C5: high, for the test
            (q == qualityHigh ? lo : hi) = bandDb (r.left, 4000, 20000, 60.0, 440.0);   // (C5 is at 523 Hz)
        }
        std::printf ("  grit bass: HIGH %.1f dB, ULTRA %.1f dB\n", lo, hi);
        check (hi < lo - 6.0, "the grit bass: ULTRA folds back less (HIGH " + std::to_string (lo) + ", ULTRA " + std::to_string (hi) + " dB)");

        MachineControls k;
        k.model = 2;   // hard
        k.quality = qualityHigh;
        const auto high = play (Role::kick, { { 0, note (36, 1.0f) } }, {}, 24000, k);
        k.quality = qualityUltra;
        const auto ultra = play (Role::kick, { { 0, note (36, 1.0f) } }, {}, 24000, k);
        check (finite (ultra.left) && rms (ultra.left, 0, 12000) > 0.5 * rms (high.left, 0, 12000) && rms (ultra.left, 0, 12000) < 2.0 * rms (high.left, 0, 12000),
               "the hard kick in ULTRA: as loud, still finite");
    }

    // The channel's DRIVE through the engine, and HIGH is exactly the sound it always was.
    {
        auto bank = makeDefaultBank();
        auto& bass = bank->patterns[2].tracks[5];
        bass.steps[0].setFlag (Step::trigFlag, true);
        bass.steps[0].note = 57;
        bass.steps[0].length = 255;
        Settings driven;
        driven.channels[5].params[paramCutoff] = cutoffNormalised (20000.0f);
        driven.channels[5].params[paramEnvMod] = 0.0f;
        driven.channels[5].params[paramDrive] = 1.0f;
        driven.channels[5].params[paramColor] = 0.0f;   // (no sub an octave down: below the note only aliases)
        Settings ultra = driven;
        ultra.quality = qualityUltra;
        const auto a = renderEngine (driven, *bank, 2, 24000, 512);
        const auto b = renderEngine (ultra, *bank, 2, 24000, 512);
        const double plain = bandDb (a, 4000, 20000, 30.0, 190.0), over = bandDb (b, 4000, 20000, 30.0, 190.0);   // (A3: 220 Hz)
        std::printf ("  channel drive: HIGH %.1f dB, ULTRA %.1f dB\n", plain, over);
        check (finite (b) && over < plain - 3.0, "DRIVE in ULTRA folds back less (HIGH " + std::to_string (plain) + ", ULTRA " + std::to_string (over) + " dB)");
        Settings eco = driven;
        eco.quality = qualityEco;
        const auto e = renderEngine (eco, *bank, 2, 24000, 512);
        double worst = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
            worst = std::max (worst, (double) std::abs (a[i] - e[i]));
        check (worst < 1.0e-9, "a bass channel sounds the same in ECO and HIGH (only the acid filter changes)");
    }
}

void testCpu()
{
    section ("Machines: CPU");

    auto bank = makeDefaultBank();
    Settings settings;
    for (int c = 0; c < activeChannels; ++c)
    {
        settings.channels[(size_t) c].params[paramLfo1Depth] = 0.3f;
        settings.channels[(size_t) c].params[paramCutoff] = cutoffNormalised (3000.0f);
    }
    // The demo groove plus an eight-note pad chord on every bar.
    auto& pad = bank->patterns[0].tracks[6];
    for (int k = 0; k < 8; ++k)
        pad.steps[(size_t) k].setFlag (Step::trigFlag, true), pad.steps[(size_t) k].note = (std::uint8_t) (52 + 3 * k), pad.steps[(size_t) k].length = 255;

    const int seconds = 20;
    const auto t0 = std::chrono::steady_clock::now();
    const auto out = renderEngine (settings, *bank, 0, (int) fs * seconds, 512);
    const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    const double load = 100.0 * elapsed / seconds;
    std::printf ("  demo groove, all 8 channels, 8-voice pad: %.2f %% of one core in real time\n", load);
    check (finite (out) && load < 25.0, "the whole groove stays well inside real time");

    // ULTRA: the same groove with every channel's drive up (the most oversampling there is).
    for (int c = 0; c < activeChannels; ++c)
        settings.channels[(size_t) c].params[paramDrive] = 0.5f;
    settings.quality = qualityUltra;
    const auto t1 = std::chrono::steady_clock::now();
    const auto ultra = renderEngine (settings, *bank, 0, (int) fs * seconds, 512);
    const double ultraLoad = 100.0 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t1).count() / seconds;
    std::printf ("  the same in ULTRA, every channel driven: %.2f %% of one core\n", ultraLoad);
    check (finite (ultra) && ultraLoad < 30.0, "and in ULTRA too");
}
} // namespace

//==============================================================================
void runMachineTests()
{
    testEveryMachine();
    testAcid();
    testDrumsAndPad();
    testRave();
    testLowEnd();
    testSciFi();
    testSpace();
    testStrips();
    testQuality();
    testCpu();
}
