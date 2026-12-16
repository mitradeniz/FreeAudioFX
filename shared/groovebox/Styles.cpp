#include "Styles.h"

#include "Live.h"

#include <algorithm>

namespace oap::groovebox
{
namespace
{
enum Style { techno, acidStyle, rave, scifiStyle, deepHouse, minimal, trance, breakbeat, drumAndBass, ambient };

constexpr const char* names[numStyles] = { "TECHNO", "ACID", "RAVE", "SCI-FI", "DEEP HOUSE", "MINIMAL", "TRANCE", "BREAKBEAT",
                                           "DRUM & BASS", "AMBIENT" };
constexpr double tempos[numStyles] = { 130.0, 128.0, 138.0, 124.0, 122.0, 126.0, 138.0, 132.0, 174.0, 90.0 };
// Minor, Phrygian, Minor, Phrygian Dominant, Dorian, Minor, Minor, Minor Pentatonic, Minor, Lydian
constexpr int scales[numStyles] = { 2, 4, 2, 11, 3, 2, 2, 8, 2, 5 };

constexpr float off = -60.0f;

/** A small, repeatable random source. */
struct Rng
{
    std::uint32_t s;
    std::uint32_t next() noexcept { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int below (int n) noexcept   { return n <= 1 ? 0 : (int) (next() % (std::uint32_t) n); }
    bool chance (float p) noexcept { return (float) (next() & 0xffff) < p * 65536.0f; }
};

/** The `degree`-th note of a scale counted from the root at or above `base` (negative: below it). */
int scaleNote (int root, int scale, int base, int degree) noexcept
{
    int n = base + ((root - base) % 12 + 12) % 12;
    for (int d = 0; d < degree;)
        if (inScale (++n, root, scale))
            ++d;
    for (int d = 0; d > degree;)
        if (inScale (--n, root, scale))
            --d;
    return std::clamp (n, 0, 127);
}

void hit (Track& t, int step, int note, int velocity = 100, bool accent = false, int length = 12) noexcept
{
    if (step < 0 || step >= maxSteps)
        return;
    auto& s = t.steps[(size_t) step];
    s = Step {};
    s.setFlag (Step::trigFlag, true);
    s.setFlag (Step::accentFlag, accent);
    s.note = (std::uint8_t) std::clamp (note, 0, 127);
    s.velocity = (std::uint8_t) std::clamp (velocity, 1, 127);
    s.length = (std::uint8_t) std::clamp (length, 1, 255);
}

/** The channels' instruments while a starter pattern is written (set by styleStarter, on its own thread). */
thread_local const Roles* starterRoles = nullptr;

Role instrumentOf (int c) noexcept
{
    return starterRoles != nullptr ? (*starterRoles)[(size_t) c] : roleOf (c);
}

/** The note a channel's instrument plays when it has no other. */
int noteFor (int c) noexcept
{
    return defaultNote (instrumentOf (c));
}

/** Calls `f (track, channel)` for every channel playing a machine (in order, so the second acid line differs). */
template <typename F>
void each (Pattern& p, Role role, F&& f)
{
    for (int c = 0; c < maxChannels; ++c)
        if (instrumentOf (c) == role)
            f (p.tracks[(size_t) c], c);
}

//==============================================================================
/** Sets sound parameters in real units. */
struct Sound
{
    std::array<float, numParams>& p;

    void level (float db) noexcept         { p[(size_t) paramLevel] = levelNormalised (db); }
    void tune (float semitones) noexcept   { p[(size_t) paramTune] = tuneNormalised (semitones); }
    void decay (float scale) noexcept      { p[(size_t) paramDecay] = decayNormalised (scale); }
    void cutoff (float hz) noexcept        { p[(size_t) paramCutoff] = cutoffNormalised (hz); }
    void attack (float seconds) noexcept   { p[(size_t) paramAttack] = attackNormalised (seconds); }
    void glide (float seconds) noexcept    { p[(size_t) paramGlide] = glideNormalised (seconds); }
    void model (int i) noexcept            { p[(size_t) paramModel] = choiceNormalised (paramModel, i); }
    void filter (int type) noexcept        { p[(size_t) paramFilterType] = choiceNormalised (paramFilterType, type); }
    void insert (int type, float mix) noexcept
    {
        p[(size_t) paramInsert] = choiceNormalised (paramInsert, type);
        p[(size_t) paramInsertMix] = mix;
    }
    void lfo1 (float rate, float depth, int target) noexcept
    {
        p[(size_t) paramLfo1Rate] = rate;
        p[(size_t) paramLfo1Depth] = depth;
        p[(size_t) paramLfo1Target] = choiceNormalised (paramLfo1Target, target);
    }
    void set (int param, float normalised) noexcept { p[(size_t) param] = normalised; }
};

// Chords for the rave machine's Shape: minor, minor 7th, major 7th, sus.
constexpr float chordMinor = 0.42f, chordMinor7 = 0.58f, chordMajor7 = 0.75f, chordSus = 0.92f;

void soundOf (int style, Role role, Sound& s) noexcept
{
    switch (style)
    {
        case techno:
            switch (role)
            {
                case Role::kick:    s.tune (-2.0f); s.decay (1.3f); s.set (paramColor, 0.45f); s.set (paramShape, 0.6f); s.set (paramDrive, 0.35f); break;
                case Role::snare:   s.level (-6.0f); s.set (paramColor, 0.75f); s.set (paramShape, 0.6f); s.decay (0.8f); s.set (paramReverbSend, 0.15f); break;
                case Role::hats:    s.level (-3.0f); s.set (paramColor, 0.7f); s.set (paramShape, 0.3f); s.decay (0.7f); break;
                case Role::perc:    s.level (-7.0f); s.set (paramColor, 0.6f); s.set (paramShape, 0.5f); s.decay (0.6f); s.set (paramDelaySend, 0.2f); break;
                case Role::acid:    s.level (-9.0f); s.cutoff (500.0f); s.set (paramResonance, 0.5f); s.set (paramEnvMod, 0.4f); break;
                case Role::bass:    s.level (-2.0f); s.cutoff (300.0f); s.decay (0.6f); s.set (paramColor, 0.6f); s.set (paramShape, 0.1f); s.set (paramDuck, 0.6f); break;
                case Role::pad:     s.level (-11.0f); s.cutoff (1500.0f); s.attack (0.5f); s.set (paramReverbSend, 0.5f); s.set (paramDuck, 0.6f); break;
                case Role::scifi:   s.level (-14.0f); s.model (3); s.set (paramDelaySend, 0.3f); break;
                case Role::sampler:
                case Role::rave:
                case Role::space:   s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case acidStyle:
            switch (role)
            {
                case Role::kick:    s.set (paramColor, 0.5f); s.set (paramShape, 0.5f); s.set (paramDrive, 0.2f); break;
                case Role::snare:   s.level (-6.0f); s.set (paramColor, 0.7f); s.set (paramShape, 0.7f); break;
                case Role::hats:    s.level (-4.0f); s.set (paramColor, 0.8f); s.set (paramShape, 0.2f); break;
                case Role::perc:    s.level (-9.0f); break;
                case Role::acid:    s.cutoff (350.0f); s.set (paramResonance, 0.8f); s.set (paramEnvMod, 0.7f); s.set (paramAccent, 0.8f);
                                    s.set (paramDrive, 0.45f); s.decay (0.8f); s.glide (0.06f); s.set (paramDelaySend, 0.3f); break;
                case Role::scifi:   s.level (-16.0f); s.model (0); s.set (paramDelaySend, 0.35f); break;
                case Role::bass:
                case Role::pad:
                case Role::sampler:
                case Role::rave:
                case Role::space:   s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case rave:
            switch (role)
            {
                case Role::kick:    s.set (paramColor, 0.6f); s.set (paramDrive, 0.5f); s.decay (1.1f); break;
                case Role::snare:   s.level (-4.0f); s.set (paramColor, 0.8f); s.set (paramReverbSend, 0.25f); break;
                case Role::hats:    s.level (-4.0f); s.set (paramShape, 0.4f); break;
                case Role::perc:    s.level (off); break;
                case Role::rave:    s.level (-2.0f); s.model (1); s.set (paramShape, chordMinor); s.cutoff (6000.0f); s.set (paramReverbSend, 0.3f);
                                    s.set (paramDelaySend, 0.2f); break;
                case Role::bass:    s.level (-3.0f); s.cutoff (800.0f); s.set (paramColor, 0.5f); s.set (paramShape, 0.6f); s.set (paramDuck, 0.5f); break;
                case Role::scifi:   s.level (-12.0f); s.model (2); s.set (paramDelaySend, 0.3f); break;
                case Role::pad:     s.level (-12.0f); s.set (paramReverbSend, 0.5f); break;
                case Role::acid:
                case Role::sampler:
                case Role::space:   s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case scifiStyle:
            switch (role)
            {
                case Role::kick:    s.tune (-4.0f); s.decay (1.5f); s.set (paramDrive, 0.25f); break;
                case Role::snare:   s.level (-6.0f); s.set (paramColor, 0.5f); s.set (paramShape, 0.3f); s.set (paramReverbSend, 0.3f); break;
                case Role::hats:    s.level (-6.0f); s.set (paramColor, 0.9f); s.set (paramShape, 0.1f); s.lfo1 (0.5f, 0.6f, lfoPan); break;
                case Role::perc:    s.level (-6.0f); s.set (paramColor, 0.9f); s.set (paramShape, 0.8f); s.set (paramDelaySend, 0.4f); break;
                case Role::scifi:   s.level (-2.0f); s.model (0); s.set (paramShape, 0.6f); s.set (paramDelaySend, 0.4f); s.set (paramReverbSend, 0.3f);
                                    s.lfo1 (0.6f, 0.5f, lfoColor); break;
                case Role::space:   s.level (-8.0f); s.model (2); s.attack (1.0f); s.set (paramReverbSend, 0.6f); break;
                case Role::acid:    s.level (-10.0f); s.cutoff (800.0f); s.set (paramResonance, 0.6f); s.set (paramDelaySend, 0.4f); break;
                case Role::bass:    s.level (-4.0f); s.set (paramColor, 0.7f); break;
                case Role::pad:
                case Role::sampler:
                case Role::rave:    s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case deepHouse:
            switch (role)
            {
                case Role::kick:    s.tune (-1.0f); s.decay (0.9f); s.set (paramColor, 0.25f); s.set (paramShape, 0.4f); s.set (paramDrive, 0.05f); break;
                case Role::snare:   s.level (-5.0f); s.set (paramColor, 0.6f); s.set (paramShape, 0.7f); s.set (paramReverbSend, 0.25f); break;
                case Role::hats:    s.level (-6.0f); s.set (paramColor, 0.6f); s.set (paramShape, 0.35f); break;
                case Role::perc:    s.level (-8.0f); s.set (paramColor, 0.3f); s.set (paramShape, 0.2f); s.set (paramDelaySend, 0.2f); break;
                case Role::rave:    s.level (-5.0f); s.model (2); s.set (paramShape, chordMinor7); s.cutoff (4500.0f); s.decay (0.7f);
                                    s.set (paramReverbSend, 0.3f); s.set (paramDelaySend, 0.2f); s.set (paramDuck, 0.4f); break;
                case Role::bass:    s.level (-2.0f); s.cutoff (400.0f); s.set (paramColor, 0.6f); s.set (paramShape, 0.0f); s.set (paramDuck, 0.5f); break;
                case Role::pad:     s.level (-10.0f); s.cutoff (1800.0f); s.set (paramReverbSend, 0.45f); s.set (paramDuck, 0.5f); break;
                case Role::acid:
                case Role::sampler:
                case Role::scifi:
                case Role::space:   s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case minimal:
            switch (role)
            {
                case Role::kick:    s.decay (0.6f); s.set (paramColor, 0.3f); s.set (paramShape, 0.4f); break;
                case Role::snare:   s.level (-9.0f); s.set (paramColor, 0.3f); s.set (paramShape, 0.9f); s.decay (0.4f); break;
                case Role::hats:    s.level (-8.0f); s.set (paramColor, 0.9f); s.set (paramShape, 0.0f); s.decay (0.4f); break;
                case Role::perc:    s.level (-6.0f); s.set (paramColor, 0.7f); s.set (paramShape, 0.3f); s.decay (0.4f); s.set (paramDelaySend, 0.35f); break;
                case Role::bass:    s.level (-4.0f); s.cutoff (250.0f); s.decay (0.5f); s.set (paramColor, 0.8f); s.set (paramDuck, 0.3f); break;
                case Role::scifi:   s.level (-16.0f); s.model (1); s.set (paramDelaySend, 0.4f); break;
                case Role::acid:
                case Role::pad:
                case Role::sampler:
                case Role::rave:
                case Role::space:   s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case trance:
            switch (role)
            {
                case Role::kick:    s.set (paramColor, 0.5f); s.set (paramShape, 0.7f); s.set (paramDrive, 0.3f); break;
                case Role::snare:   s.level (-6.0f); s.set (paramReverbSend, 0.3f); break;
                case Role::hats:    s.level (-5.0f); s.set (paramShape, 0.45f); break;
                case Role::bass:    s.level (-3.0f); s.cutoff (700.0f); s.decay (0.5f); s.set (paramShape, 0.3f); s.set (paramDuck, 0.7f); break;
                case Role::acid:    s.level (-6.0f); s.cutoff (2500.0f); s.set (paramResonance, 0.25f); s.set (paramEnvMod, 0.3f); s.decay (0.5f);
                                    s.set (paramDelaySend, 0.4f); s.set (paramReverbSend, 0.3f); break;   // a plucked arpeggio
                case Role::space:   s.level (-6.0f); s.model (1); s.attack (0.4f); s.set (paramShape, 0.8f); s.set (paramReverbSend, 0.5f);
                                    s.set (paramDuck, 0.6f); break;
                case Role::rave:    s.level (-8.0f); s.model (0); s.set (paramReverbSend, 0.4f); break;
                case Role::perc:
                case Role::pad:
                case Role::sampler:
                case Role::scifi:   s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case breakbeat:
            switch (role)
            {
                case Role::sampler: s.level (0.0f); s.set (paramReverbSend, 0.1f); break;
                case Role::kick:    s.level (-6.0f); s.decay (0.8f); break;
                case Role::snare:   s.level (-8.0f); break;
                case Role::hats:    s.level (-8.0f); break;
                case Role::bass:    s.level (-3.0f); s.cutoff (500.0f); s.lfo1 (0.35f, 0.5f, lfoCutoff); s.set (paramShape, 0.4f); break;
                case Role::rave:    s.level (-6.0f); s.model (1); s.set (paramShape, chordMinor); s.set (paramReverbSend, 0.3f); break;
                case Role::perc:
                case Role::acid:
                case Role::pad:
                case Role::scifi:
                case Role::space:   s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case drumAndBass:
            switch (role)
            {
                case Role::sampler: s.level (-1.0f); break;
                case Role::kick:    s.level (-3.0f); s.decay (0.7f); s.set (paramColor, 0.6f); break;
                case Role::snare:   s.level (-3.0f); s.set (paramColor, 0.7f); s.set (paramShape, 0.8f); s.set (paramReverbSend, 0.2f); break;
                case Role::hats:    s.level (-8.0f); break;
                case Role::bass:    s.level (-2.0f); s.cutoff (450.0f); s.set (paramColor, 0.5f); s.set (paramShape, 0.75f); s.set (paramDrive, 0.3f);
                                    s.lfo1 (0.4f, 0.3f, lfoCutoff); break;   // a reese
                case Role::pad:     s.level (-12.0f); s.attack (0.8f); s.set (paramReverbSend, 0.6f); break;
                case Role::perc:
                case Role::acid:
                case Role::rave:
                case Role::scifi:
                case Role::space:   s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case ambient:
        default:
            switch (role)
            {
                case Role::space:   s.level (0.0f); s.model (1); s.attack (1.5f); s.set (paramShape, 0.9f); s.set (paramReverbSend, 0.7f); break;
                case Role::pad:     s.level (-3.0f); s.attack (1.2f); s.decay (2.5f); s.set (paramReverbSend, 0.7f); s.set (paramDelaySend, 0.3f); break;
                case Role::scifi:   s.level (-12.0f); s.model (0); s.set (paramShape, 0.8f); s.set (paramReverbSend, 0.6f); s.set (paramDelaySend, 0.5f); break;
                case Role::perc:    s.level (-12.0f); s.set (paramColor, 0.5f); s.set (paramReverbSend, 0.6f); s.set (paramDelaySend, 0.4f); break;
                case Role::hats:    s.level (-16.0f); s.set (paramReverbSend, 0.4f); break;
                case Role::bass:    s.level (-8.0f); s.attack (0.4f); s.set (paramColor, 0.8f); break;
                case Role::kick:
                case Role::snare:
                case Role::acid:
                case Role::sampler:
                case Role::rave:    s.level (off); break;
                case Role::reserved:
                default:            break;
            }
            break;
    }
}

//==============================================================================
// Starter patterns

void fourOnTheFloor (Pattern& p, int length = 16)
{
    each (p, Role::kick, [length] (Track& t, int c) { for (int i = 0; i < length; i += 4) hit (t, i, noteFor (c), 112, i % 16 == 0); });
}

void clapOnTwoAndFour (Pattern& p, int length = 16)
{
    each (p, Role::snare, [length] (Track& t, int c) { for (int i = 4; i < length; i += 8) hit (t, i, noteFor (c), 105); });
}

void offbeatHats (Pattern& p, int length, bool sixteenths, Rng& rng)
{
    each (p, Role::hats, [length, sixteenths, &rng] (Track& t, int c)
    {
        for (int i = 0; i < length; ++i)
        {
            if (i % 4 == 2)
            {
                hit (t, i, noteFor (c), 105, true);
                if (i % 8 == 6)
                    t.steps[(size_t) i].setLock (paramShape, 0.75f);   // an open one on every other off-beat
            }
            else if (sixteenths && i % 2 == 1)
                hit (t, i, noteFor (c), 50 + rng.below (25));
        }
    });
}

/** A line along a rhythm: degrees of the scale picked around the root, octave jumps and slides now and then. */
void lineOn (Track& t, const int* steps, int count, int root, int scale, int base, Rng& rng, bool slides, int length = 12)
{
    static constexpr int degrees[] = { 0, 0, 0, 2, 4, 6, -1, 3 };
    for (int k = 0; k < count; ++k)
    {
        const int degree = degrees[rng.below (8)];
        const int note = scaleNote (root, scale, base, degree) + (rng.chance (0.18f) ? 12 : 0);
        hit (t, steps[k], note, 90 + rng.below (30), rng.chance (0.3f), length);
        if (slides && rng.chance (0.25f))
            t.steps[(size_t) steps[k]].setFlag (Step::slideFlag, true);
    }
}

void starterOf (int style, Pattern& p, int root, Rng& rng)
{
    const int scale = scales[style];
    for (auto& t : p.tracks)
        t.clear();
    p.swing = 50;
    p.changeLength = 16;

    switch (style)
    {
        case techno:
        {
            fourOnTheFloor (p);
            clapOnTwoAndFour (p);
            offbeatHats (p, 16, true, rng);
            each (p, Role::perc, [&rng] (Track& t, int c) { euclid (t, 5, 16, 2 + rng.below (3), noteFor (c)); });
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                for (int i = 0; i < 16; ++i)   // the rolling bass between the kicks
                    if (i % 4 != 0)
                        hit (t, i, scaleNote (root, scale, 33, 0), i % 4 == 2 ? 110 : 80, false, 10);
            });
            each (p, Role::scifi, [root, scale] (Track& t, int) { hit (t, 15, scaleNote (root, scale, 57, 4), 90); t.steps[15].condition = 7; });
            each (p, Role::pad, [root, scale] (Track& t, int)
            {
                t.length = 32;
                hit (t, 0, scaleNote (root, scale, 57, 0), 70, false, 255);
            });
            each (p, Role::acid, [root, scale, &rng] (Track& t, int)
            {
                const int steps[] = { 2, 7, 10, 14 };
                lineOn (t, steps, 4, root, scale, 45, rng, false);
            });
            break;
        }

        case acidStyle:
        {
            fourOnTheFloor (p);
            clapOnTwoAndFour (p);
            offbeatHats (p, 16, false, rng);
            each (p, Role::perc, [&rng] (Track& t, int c) { euclid (t, 3, 16, rng.below (4), noteFor (c)); });
            each (p, Role::acid, [root, scale, &rng] (Track& t, int c) { randomLine (t, root, scale, 45, false, rng.next() + (std::uint32_t) c); });
            each (p, Role::scifi, [root, scale] (Track& t, int) { hit (t, 11, scaleNote (root, scale, 69, 0), 80); t.steps[11].condition = 9; });
            break;
        }

        case rave:
        {
            p.changeLength = 32;
            fourOnTheFloor (p, 32);
            clapOnTwoAndFour (p, 32);
            offbeatHats (p, 32, true, rng);
            for (auto role : { Role::kick, Role::snare, Role::hats })
                each (p, role, [] (Track& t, int) { t.length = 32; });
            each (p, Role::rave, [root, scale] (Track& t, int)
            {
                t.length = 32;
                const int pattern[] = { 0, 3, 6, 10, 14, 16, 19, 22, 26, 30 };
                for (int k = 0; k < 10; ++k)
                    hit (t, pattern[k], scaleNote (root, scale, 60, pattern[k] < 16 ? 0 : 5), 110, k % 3 == 0, 6);
            });
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                t.length = 32;
                for (int i = 2; i < 32; i += 4)
                    hit (t, i, scaleNote (root, scale, 33, i < 16 ? 0 : 5), 105, false, 10);
            });
            each (p, Role::scifi, [root, scale] (Track& t, int) { t.length = 32; hit (t, 31, scaleNote (root, scale, 72, 0), 100); t.steps[31].condition = 9; });
            each (p, Role::pad, [root, scale] (Track& t, int) { t.length = 32; hit (t, 0, scaleNote (root, scale, 57, 2), 70, false, 255); });
            break;
        }

        case scifiStyle:
        {
            each (p, Role::kick, [] (Track& t, int c) { hit (t, 0, noteFor (c), 115, true); hit (t, 10, noteFor (c), 100); });
            each (p, Role::snare, [] (Track& t, int c) { hit (t, 8, noteFor (c), 105); });
            each (p, Role::hats, [&rng] (Track& t, int c) { euclid (t, 7, 16, rng.below (3), noteFor (c)); });
            each (p, Role::perc, [&rng] (Track& t, int c) { euclid (t, 3, 8, rng.below (3), noteFor (c)); t.speed = 5; });
            each (p, Role::scifi, [root, scale, &rng] (Track& t, int)
            {
                const int steps[] = { 0, 3, 6, 11, 13 };
                lineOn (t, steps, 5, root, scale, 57, rng, false, 6);
                t.steps[13].condition = 5;
            });
            each (p, Role::space, [root, scale] (Track& t, int) { t.length = 32; hit (t, 0, scaleNote (root, scale, 57, 0), 80, false, 255); });
            each (p, Role::bass, [root, scale] (Track& t, int) { hit (t, 0, scaleNote (root, scale, 33, 0), 110, false, 24); hit (t, 10, scaleNote (root, scale, 33, 0), 90); });
            each (p, Role::acid, [root, scale, &rng] (Track& t, int)
            {
                const int steps[] = { 4, 9, 14 };
                lineOn (t, steps, 3, root, scale, 57, rng, true);
            });
            break;
        }

        case deepHouse:
        {
            p.swing = 56;
            p.changeLength = 32;
            fourOnTheFloor (p, 32);
            clapOnTwoAndFour (p, 32);
            offbeatHats (p, 32, true, rng);
            for (auto role : { Role::kick, Role::snare, Role::hats })
                each (p, role, [] (Track& t, int) { t.length = 32; });
            each (p, Role::perc, [&rng] (Track& t, int c)
            {
                const int congas[] = { 3, 7, 10, 13 };
                for (int s : congas)
                    hit (t, s, noteFor (c) + (rng.chance (0.5f) ? 5 : 0), 80 + rng.below (25));
            });
            each (p, Role::rave, [root, scale] (Track& t, int)
            {
                // Minor-seventh stabs on the off-beats, moving to the fourth in the second bar.
                t.length = 32;
                const int stabs[] = { 3, 6, 14, 19, 22, 30 };
                for (int k = 0; k < 6; ++k)
                    hit (t, stabs[k], scaleNote (root, scale, 57, stabs[k] < 16 ? 0 : 3), 95, false, 8);
            });
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                t.length = 32;
                const int steps[] = { 0, 3, 7, 10, 16, 19, 23, 26 };
                const int degrees[] = { 0, 0, 4, 0, 3, 3, 2, 3 };
                for (int k = 0; k < 8; ++k)
                    hit (t, steps[k], scaleNote (root, scale, 33, degrees[k]), k % 2 == 0 ? 110 : 90, false, 10);
            });
            each (p, Role::pad, [root, scale] (Track& t, int) { t.length = 32; hit (t, 0, scaleNote (root, scale, 57, 4), 60, false, 255); });
            break;
        }

        case minimal:
        {
            fourOnTheFloor (p);
            each (p, Role::snare, [] (Track& t, int c) { hit (t, 12, noteFor (c), 80); t.steps[12].condition = 5; });
            each (p, Role::hats, [&rng] (Track& t, int c) { euclid (t, 9, 16, rng.below (4), noteFor (c)); });
            each (p, Role::perc, [&rng] (Track& t, int c) { euclid (t, 4, 13, rng.below (6), noteFor (c)); });   // a 13-step loop drifts
            each (p, Role::bass, [root, scale] (Track& t, int) { hit (t, 3, scaleNote (root, scale, 33, 0), 100, false, 8); hit (t, 11, scaleNote (root, scale, 33, 0), 80, false, 6); });
            each (p, Role::scifi, [root, scale] (Track& t, int) { hit (t, 7, scaleNote (root, scale, 69, 2), 70); t.steps[7].condition = 6; });
            break;
        }

        case trance:
        {
            fourOnTheFloor (p);
            clapOnTwoAndFour (p);
            offbeatHats (p, 16, true, rng);
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                for (int i = 0; i < 16; ++i)
                    if (i % 4 != 0)
                        hit (t, i, scaleNote (root, scale, 33, 0) + (i % 4 == 3 ? 12 : 0), 100, false, 8);
            });
            each (p, Role::acid, [root, scale] (Track& t, int)
            {
                // An arpeggio of the chord's tones, up and down.
                static constexpr int degrees[] = { 0, 2, 4, 7, 4, 2 };
                for (int i = 0; i < 16; ++i)
                    hit (t, i, scaleNote (root, scale, 57, degrees[i % 6]), i % 4 == 0 ? 110 : 85, i % 4 == 0, 8);
            });
            each (p, Role::space, [root, scale] (Track& t, int) { t.length = 32; hit (t, 0, scaleNote (root, scale, 57, 0), 80, false, 255); hit (t, 16, scaleNote (root, scale, 57, 5), 80, false, 255); });
            each (p, Role::rave, [root, scale] (Track& t, int) { t.length = 64; hit (t, 60, scaleNote (root, scale, 69, 0), 100, true, 48); });
            break;
        }

        case breakbeat:
        case drumAndBass:
        {
            const bool dnb = style == drumAndBass;
            // The break, cut into 16 slices: the sampler plays them in a classic chopped order.
            each (p, Role::sampler, [dnb, &rng] (Track& t, int)
            {
                static constexpr int order[16] = { 0, 1, 2, 3, 4, 5, 2, 3, 8, 9, 10, 11, 12, 13, 10, 15 };
                for (int i = 0; i < 16; ++i)
                    if (! (dnb && i % 8 == 7 && rng.chance (0.5f)))
                        hit (t, i, 60 + order[i], 100, i % 4 == 0, 12);
            });
            each (p, Role::kick, [dnb] (Track& t, int c) { hit (t, 0, noteFor (c), 115); hit (t, dnb ? 10 : 7, noteFor (c), 100); });
            each (p, Role::snare, [] (Track& t, int c) { hit (t, 4, noteFor (c), 110); hit (t, 12, noteFor (c), 110); });
            each (p, Role::hats, [&rng] (Track& t, int c) { for (int i = 2; i < 16; i += 4) hit (t, i, noteFor (c), 70 + rng.below (30)); });
            each (p, Role::bass, [root, scale, dnb] (Track& t, int)
            {
                t.length = 32;
                if (dnb)
                {
                    hit (t, 0, scaleNote (root, scale, 33, 0), 110, false, 255);
                    hit (t, 16, scaleNote (root, scale, 33, -2), 110, false, 200);
                    hit (t, 26, scaleNote (root, scale, 33, -1), 100, false, 120);
                }
                else
                {
                    const int steps[] = { 0, 3, 6, 10, 16, 19, 22, 28 };
                    for (int k = 0; k < 8; ++k)
                        hit (t, steps[k], scaleNote (root, scale, 33, k == 3 || k == 7 ? 2 : 0), 100, k == 0, 10);
                }
            });
            each (p, Role::rave, [root, scale] (Track& t, int) { t.length = 32; hit (t, 6, scaleNote (root, scale, 60, 0), 100, false, 6); hit (t, 22, scaleNote (root, scale, 60, 3), 100, false, 6); });
            each (p, Role::pad, [root, scale] (Track& t, int) { t.length = 64; hit (t, 0, scaleNote (root, scale, 57, 0), 60, false, 255); hit (t, 32, scaleNote (root, scale, 57, 5), 60, false, 255); });
            break;
        }

        case ambient:
        default:
        {
            p.changeLength = 64;
            each (p, Role::space, [root, scale] (Track& t, int)
            {
                t.length = 64;
                const int degrees[] = { 0, 3, 5, 2 };
                for (int k = 0; k < 4; ++k)
                    hit (t, k * 16, scaleNote (root, scale, 57, degrees[k]), 75, false, 255);
            });
            each (p, Role::pad, [root, scale] (Track& t, int) { t.length = 64; hit (t, 8, scaleNote (root, scale, 69, 4), 55, false, 255); hit (t, 40, scaleNote (root, scale, 69, 6), 55, false, 255); });
            each (p, Role::scifi, [root, scale, &rng] (Track& t, int)
            {
                t.length = 24;
                const int steps[] = { 5, 13, 20 };
                lineOn (t, steps, 3, root, scale, 69, rng, false, 24);
            });
            each (p, Role::perc, [&rng] (Track& t, int c) { euclid (t, 3, 11, rng.below (5), noteFor (c)); t.speed = 2; });
            each (p, Role::hats, [] (Track& t, int c) { for (int i = 2; i < 16; i += 4) hit (t, i, noteFor (c), 50); });
            each (p, Role::bass, [root, scale] (Track& t, int) { t.length = 64; hit (t, 0, scaleNote (root, scale, 33, 0), 80, false, 255); hit (t, 32, scaleNote (root, scale, 33, 3), 80, false, 255); });
            break;
        }
    }
}
} // namespace

//==============================================================================
const char* styleName (int style) noexcept   { return names[std::clamp (style, 0, numStyles - 1)]; }
double styleTempo (int style) noexcept       { return tempos[std::clamp (style, 0, numStyles - 1)]; }
int styleScale (int style) noexcept          { return scales[std::clamp (style, 0, numStyles - 1)]; }

void styleSound (int style, Role role, std::array<float, numParams>& params) noexcept
{
    for (int k = 0; k < numParams; ++k)
        params[(size_t) k] = defaultValue (k, role);
    Sound s { params };
    soundOf (std::clamp (style, 0, numStyles - 1), role, s);
}

void styleSound (int style, int channel, std::array<float, numParams>& params) noexcept
{
    styleSound (style, roleOf (channel), params);
}

void styleMix (int style, MixSettings& m) noexcept
{
    const MixSettings d;
    m.delayType = d.delayType; m.delayTime = d.delayTime; m.delayFeedback = d.delayFeedback; m.delayTone = d.delayTone;
    m.reverbType = d.reverbType; m.reverbDecay = d.reverbDecay; m.reverbTone = d.reverbTone;
    m.duckRelease = d.duckRelease; m.compressor = d.compressor; m.limiter = true;

    switch (std::clamp (style, 0, numStyles - 1))
    {
        case techno:      m.delayType = 2; m.delayTime = 4; m.delayFeedback = 0.45f; m.reverbType = 1; m.reverbDecay = 0.6f; m.compressor = 0.35f; break;
        case acidStyle:   m.delayType = 1; m.delayTime = 4; m.delayFeedback = 0.5f; m.reverbType = 0; m.reverbDecay = 0.4f; m.compressor = 0.3f; break;
        case rave:        m.delayType = 2; m.delayTime = 3; m.delayFeedback = 0.4f; m.reverbType = 1; m.reverbDecay = 0.7f; m.compressor = 0.45f; break;
        case scifiStyle:  m.delayType = 3; m.delayTime = 4; m.delayFeedback = 0.6f; m.reverbType = 4; m.reverbDecay = 0.75f; m.compressor = 0.2f; break;
        case deepHouse:   m.delayType = 1; m.delayTime = 4; m.delayFeedback = 0.35f; m.delayTone = 0.45f; m.reverbType = 2; m.reverbDecay = 0.55f;
                          m.compressor = 0.3f; m.duckRelease = 0.25f; break;
        case minimal:     m.delayType = 0; m.delayTime = 5; m.delayFeedback = 0.35f; m.reverbType = 0; m.reverbDecay = 0.35f; m.compressor = 0.25f; break;
        case trance:      m.delayType = 2; m.delayTime = 4; m.delayFeedback = 0.5f; m.reverbType = 1; m.reverbDecay = 0.8f; m.compressor = 0.4f;
                          m.duckRelease = 0.3f; break;
        case breakbeat:   m.delayType = 3; m.delayTime = 3; m.delayFeedback = 0.35f; m.reverbType = 3; m.reverbDecay = 0.45f; m.compressor = 0.4f; break;
        case drumAndBass: m.delayType = 2; m.delayTime = 4; m.delayFeedback = 0.3f; m.reverbType = 2; m.reverbDecay = 0.5f; m.compressor = 0.45f; break;
        case ambient:
        default:          m.delayType = 3; m.delayTime = 1; m.delayFeedback = 0.65f; m.delayTone = 0.4f; m.reverbType = 4; m.reverbDecay = 0.9f; break;
    }
}

void styleStarter (int style, Pattern& p, int root, std::uint32_t seed, const Roles& roles) noexcept
{
    starterRoles = &roles;
    Rng rng { seed * 2654435761u + 0x9e3779b9u + (std::uint32_t) style * 977u };
    if (rng.s == 0)
        rng.s = 1;
    starterOf (std::clamp (style, 0, numStyles - 1), p, ((root % 12) + 12) % 12, rng);
    starterRoles = nullptr;
}

void styleSampler (int style, int& slices, int& stretchBars) noexcept
{
    const bool breaks = style == breakbeat || style == drumAndBass;
    slices = breaks ? 16 : 16;
    stretchBars = breaks ? 1 : 0;
}

} // namespace oap::groovebox
