#include "Styles.h"

#include "Live.h"

#include <algorithm>

namespace oap::groovebox
{
namespace
{
enum Style { techno, acidStyle, rave, scifiStyle, deepHouse, minimal, trance, breakbeat, drumAndBass, ambient,
             darkTechno, industrial, cyberNoir, frenchElectro, hardTechno, brutalist, noirRave };
static_assert (noirRave + 1 == numStyles, "a style for every name");

constexpr const char* names[numStyles] = { "TECHNO", "ACID", "RAVE", "SCI-FI", "DEEP HOUSE", "MINIMAL", "TRANCE", "BREAKBEAT",
                                           "DRUM & BASS", "AMBIENT", "DARK TECHNO", "INDUSTRIAL", "CYBER NOIR", "FRENCH ELECTRO",
                                           "HARD TECHNO", "BRUTALIST", "NOIR RAVE" };
constexpr double tempos[numStyles] = { 134.0, 132.0, 145.0, 124.0, 122.0, 126.0, 138.0, 132.0, 174.0, 90.0,
                                       140.0, 155.0, 100.0, 132.0, 150.0, 160.0, 155.0 };
// Minor, Phrygian, Minor, Phrygian Dominant, Dorian, Minor, Minor, Minor Pentatonic, Minor, Lydian,
// Phrygian, Minor, Minor, Minor, Phrygian, Phrygian, Minor
constexpr int scales[numStyles] = { 2, 4, 2, 11, 3, 2, 2, 8, 2, 5, 4, 2, 2, 2, 4, 4, 2 };

/** The dark, hard and fast styles (their spare instruments get some dirt). */
bool isDark (int style) noexcept
{
    return style == techno || style == acidStyle || style == rave || style == drumAndBass || style == darkTechno || style == industrial
        || style == cyberNoir || style == frenchElectro || style == hardTechno || style == brutalist || style == noirRave;
}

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

/** A hit that rolls: `retrigs` more hits after it, `rate` apart (see retrigInterval()), on loops that pass `condition`. */
void roll (Track& t, int step, int note, int velocity, int retrigs, int rate, int condition = 0, bool accent = false) noexcept
{
    if (step < 0 || step >= maxSteps)
        return;
    hit (t, step, note, velocity, accent, 6);
    auto& st = t.steps[(size_t) step];
    st.retrigs = (std::uint8_t) std::clamp (retrigs, 0, maxRetrigs);
    st.retrigRate = (std::uint8_t) std::clamp (rate, 0, numRetrigRates - 1);
    st.condition = (std::uint8_t) condition;
}

// Trig conditions used below (see conditionName()) and retrig rates (see retrigInterval()).
constexpr int everyFourth = 13;                                  // "4:4": the last of every four loops
constexpr int half = 0, third = 1, quarter = 2, eighth = 4;      // of a step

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

/** An instrument the style's groove does not use: it is never switched off (playing it live must be heard),
    only set back a little, with a sound that fits the style. Its track in the starter pattern stays empty. */
void spare (int style, Role role, Sound& s) noexcept
{
    const bool dark = isDark (style);
    switch (role)
    {
        case Role::kick:
        case Role::snare:
        case Role::hats:    s.level (-8.0f); s.set (paramReverbSend, dark ? 0.15f : 0.3f); break;
        case Role::perc:    s.level (-9.0f); s.set (paramColor, dark ? 0.8f : 0.5f); s.set (paramShape, 0.6f); s.decay (0.5f); s.set (paramDelaySend, 0.25f); break;
        case Role::sampler: s.level (-6.0f); break;
        case Role::acid:    s.level (-8.0f); s.cutoff (dark ? 550.0f : 900.0f); s.set (paramResonance, 0.6f); s.set (paramEnvMod, 0.55f);
                            s.set (paramDelaySend, 0.25f);
                            if (dark) { s.set (paramDrive, 0.45f); s.insert (insertDistortion, 0.3f); }
                            break;
        case Role::bass:    s.level (-6.0f); s.set (paramDuck, 0.5f); break;
        case Role::pad:     s.level (-10.0f); s.attack (0.4f); s.cutoff (dark ? 1500.0f : 3000.0f); s.set (paramReverbSend, 0.5f); s.set (paramDuck, 0.4f); break;
        case Role::rave:    s.level (-9.0f); s.model (1); s.set (paramShape, chordMinor); s.cutoff (dark ? 2500.0f : 5000.0f); s.set (paramReverbSend, 0.3f);
                            s.set (paramDelaySend, 0.2f);
                            if (dark) s.insert (insertDistortion, 0.3f);
                            break;
        case Role::scifi:   s.level (-11.0f); s.model (dark ? 3 : 0); s.set (paramDelaySend, 0.35f); s.set (paramReverbSend, 0.25f); break;
        case Role::space:   s.level (-9.0f); s.model (1); s.attack (0.3f); s.set (paramShape, 0.7f); s.cutoff (dark ? 2500.0f : 4500.0f);
                            s.set (paramReverbSend, 0.5f); s.set (paramDuck, 0.4f); break;
        case Role::reserved:
        default:            break;
    }
}

void soundOf (int style, Role role, Sound& s) noexcept
{
    switch (style)
    {
        case techno:
            switch (role)
            {
                case Role::kick:    s.model (1); s.tune (-2.0f); s.decay (1.2f); s.set (paramColor, 0.5f); s.set (paramShape, 0.6f); s.set (paramDrive, 0.4f); break;
                case Role::snare:   s.level (-5.0f); s.set (paramColor, 0.8f); s.set (paramShape, 0.6f); s.decay (0.8f); s.set (paramReverbSend, 0.2f); break;
                case Role::hats:    s.level (-3.0f); s.set (paramColor, 0.75f); s.set (paramShape, 0.3f); s.decay (0.6f); break;
                case Role::perc:    s.level (-7.0f); s.set (paramColor, 0.7f); s.set (paramShape, 0.6f); s.decay (0.5f); s.set (paramDelaySend, 0.25f); break;
                case Role::acid:    s.level (-9.0f); s.cutoff (500.0f); s.set (paramResonance, 0.6f); s.set (paramEnvMod, 0.5f); s.set (paramDrive, 0.4f); break;
                case Role::bass:    s.level (-3.0f); s.model (1); s.cutoff (400.0f); s.decay (0.5f); s.set (paramColor, 0.6f); s.set (paramShape, 0.3f); s.set (paramDuck, 0.6f); break;
                case Role::pad:     s.level (-11.0f); s.cutoff (1500.0f); s.attack (0.5f); s.set (paramReverbSend, 0.5f); s.set (paramDuck, 0.6f); break;
                case Role::scifi:   s.level (-14.0f); s.model (3); s.set (paramDelaySend, 0.3f); break;
                case Role::sampler:
                case Role::rave:
                case Role::space:   spare (style, role, s); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case acidStyle:
            switch (role)
            {
                case Role::kick:    s.model (1); s.decay (0.9f); s.set (paramColor, 0.55f); s.set (paramShape, 0.55f); s.set (paramDrive, 0.35f); break;
                case Role::snare:   s.level (-5.0f); s.set (paramColor, 0.75f); s.set (paramShape, 0.7f); break;
                case Role::hats:    s.level (-4.0f); s.set (paramColor, 0.85f); s.set (paramShape, 0.2f); break;
                case Role::perc:    s.level (-9.0f); s.set (paramColor, 0.7f); break;
                case Role::acid:    s.cutoff (350.0f); s.set (paramResonance, 0.85f); s.set (paramEnvMod, 0.75f); s.set (paramAccent, 0.9f);
                                    s.set (paramDrive, 0.6f); s.decay (0.8f); s.glide (0.06f); s.set (paramDelaySend, 0.3f);
                                    s.insert (insertDistortion, 0.35f); break;   // a squelch that screams
                case Role::bass:    s.level (-7.0f); s.model (1); s.set (paramColor, 1.0f); s.set (paramShape, 0.2f); s.decay (0.4f); s.set (paramDuck, 0.7f); break;   // a sub under it
                case Role::scifi:   s.level (-16.0f); s.model (0); s.set (paramDelaySend, 0.35f); break;
                case Role::pad:
                case Role::sampler:
                case Role::rave:
                case Role::space:   spare (style, role, s); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case rave:
            switch (role)
            {
                case Role::kick:    s.model (2); s.set (paramColor, 0.6f); s.set (paramDrive, 0.3f); s.decay (0.9f); s.level (-1.0f); break;
                case Role::snare:   s.level (-4.0f); s.set (paramColor, 0.85f); s.set (paramShape, 0.6f); s.set (paramReverbSend, 0.25f); break;
                case Role::hats:    s.level (-4.0f); s.set (paramColor, 0.75f); s.set (paramShape, 0.4f); break;
                case Role::perc:    spare (style, role, s); break;
                case Role::rave:    s.level (-2.0f); s.model (1); s.set (paramShape, chordMinor); s.cutoff (6000.0f); s.set (paramReverbSend, 0.3f);
                                    s.set (paramDelaySend, 0.2f); s.set (paramDrive, 0.3f); break;
                case Role::bass:    s.level (-3.0f); s.model (3); s.cutoff (900.0f); s.set (paramColor, 0.6f); s.set (paramShape, 0.6f); s.set (paramDuck, 0.6f); break;
                case Role::scifi:   s.level (-12.0f); s.model (2); s.set (paramDelaySend, 0.3f); break;
                case Role::pad:     s.level (-12.0f); s.set (paramReverbSend, 0.5f); break;
                case Role::acid:
                case Role::sampler:
                case Role::space:   spare (style, role, s); break;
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
                case Role::rave:    spare (style, role, s); break;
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
                case Role::space:   spare (style, role, s); break;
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
                case Role::space:   spare (style, role, s); break;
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
                case Role::scifi:   spare (style, role, s); break;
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
                case Role::space:   spare (style, role, s); break;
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
                case Role::space:   spare (style, role, s); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case darkTechno:
            switch (role)
            {
                case Role::kick:    s.model (1); s.tune (-3.0f); s.decay (1.15f); s.set (paramColor, 0.3f); s.set (paramShape, 0.55f); s.set (paramDrive, 0.25f); break;
                case Role::snare:   s.level (-5.0f); s.set (paramColor, 0.85f); s.set (paramShape, 0.75f); s.decay (0.85f); s.set (paramReverbSend, 0.35f); break;
                case Role::hats:    s.level (-6.0f); s.set (paramColor, 0.9f); s.set (paramShape, 0.15f); s.decay (0.5f); s.set (paramDelaySend, 0.15f); break;
                case Role::perc:    s.level (-9.0f); s.set (paramColor, 0.85f); s.set (paramShape, 0.7f); s.decay (0.5f); s.set (paramDelaySend, 0.3f); break;
                case Role::bass:    s.level (-2.0f); s.model (2); s.cutoff (700.0f); s.set (paramResonance, 0.35f); s.set (paramEnvMod, 0.45f); s.decay (0.4f);
                                    s.set (paramColor, 0.7f); s.set (paramShape, 0.25f); s.set (paramDrive, 0.3f); s.insert (insertDistortion, 0.3f);
                                    s.set (paramDuck, 0.7f); break;   // a dirty rolling bass with a clean sub under it
                case Role::rave:    s.level (-9.0f); s.model (1); s.set (paramShape, chordMinor); s.cutoff (2500.0f); s.insert (insertDistortion, 0.4f);
                                    s.set (paramReverbSend, 0.35f); s.set (paramDelaySend, 0.25f); s.set (paramDuck, 0.5f); break;
                case Role::scifi:   s.level (-12.0f); s.model (3); s.set (paramReverbSend, 0.3f); s.set (paramDelaySend, 0.35f); break;   // metal
                case Role::acid:
                case Role::pad:
                case Role::sampler:
                case Role::space:   spare (style, role, s); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case industrial:
            switch (role)
            {
                case Role::kick:    s.model (2); s.tune (-3.0f); s.decay (0.95f); s.set (paramColor, 0.5f); s.set (paramShape, 0.6f); s.set (paramDrive, 0.4f);
                                    s.insert (insertBitcrusher, 0.15f); s.level (-1.0f); break;
                case Role::snare:   s.level (-5.0f); s.set (paramColor, 0.9f); s.set (paramShape, 0.6f); s.insert (insertDistortion, 0.5f); s.set (paramReverbSend, 0.4f); break;
                case Role::hats:    s.level (-5.0f); s.set (paramColor, 0.85f); s.set (paramShape, 0.25f); s.decay (0.4f); break;
                case Role::perc:    s.level (-8.0f); s.set (paramColor, 0.9f); s.set (paramShape, 0.85f); s.decay (0.4f); s.insert (insertBitcrusher, 0.4f);
                                    s.set (paramDelaySend, 0.2f); break;
                case Role::bass:    s.level (-4.0f); s.model (1); s.set (paramColor, 1.0f); s.set (paramShape, 0.35f); s.decay (0.3f); s.set (paramDuck, 0.8f); break;
                case Role::scifi:   s.level (-13.0f); s.model (1); s.insert (insertDistortion, 0.3f); s.set (paramDelaySend, 0.3f); break;   // alarms
                case Role::acid:
                case Role::pad:
                case Role::sampler:
                case Role::rave:
                case Role::space:   spare (style, role, s); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case cyberNoir:
            switch (role)
            {
                case Role::kick:    s.model (3); s.tune (-2.0f); s.decay (1.2f); s.set (paramColor, 0.2f); s.level (-2.0f); s.set (paramReverbSend, 0.1f); break;
                case Role::snare:   s.level (-4.0f); s.set (paramColor, 0.6f); s.set (paramShape, 0.5f); s.decay (1.2f); s.set (paramReverbSend, 0.55f); break;
                case Role::hats:    s.level (-10.0f); s.set (paramColor, 0.7f); s.set (paramShape, 0.2f); s.set (paramDelaySend, 0.2f); break;
                case Role::space:   s.level (-3.0f); s.model (0); s.attack (0.25f); s.set (paramShape, 0.7f); s.cutoff (3000.0f);
                                    s.set (paramReverbSend, 0.6f); s.set (paramDelaySend, 0.25f); break;   // brass that swells
                case Role::pad:     s.level (-8.0f); s.attack (1.0f); s.cutoff (1800.0f); s.set (paramReverbSend, 0.6f); break;
                case Role::bass:    s.level (-3.0f); s.model (1); s.set (paramColor, 0.85f); s.set (paramShape, 0.4f); s.decay (0.7f); s.glide (0.08f); break;
                case Role::acid:    s.level (-9.0f); s.cutoff (1800.0f); s.set (paramResonance, 0.4f); s.set (paramEnvMod, 0.5f); s.decay (0.5f);
                                    s.set (paramDelaySend, 0.45f); s.set (paramReverbSend, 0.4f); break;   // a slow arpeggio in the rain
                case Role::scifi:   s.level (-16.0f); s.model (1); s.set (paramDelaySend, 0.5f); s.set (paramReverbSend, 0.4f); break;
                case Role::perc:
                case Role::sampler:
                case Role::rave:    spare (style, role, s); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case frenchElectro:
            switch (role)
            {
                case Role::kick:    s.decay (0.75f); s.set (paramColor, 0.6f); s.set (paramShape, 0.65f); s.set (paramDrive, 0.55f); s.insert (insertDistortion, 0.2f); break;
                case Role::snare:   s.level (-2.0f); s.set (paramColor, 0.7f); s.set (paramShape, 0.6f); s.set (paramDrive, 0.4f); s.set (paramReverbSend, 0.15f); break;
                case Role::hats:    s.level (-5.0f); s.set (paramColor, 0.7f); s.set (paramShape, 0.35f); break;
                case Role::perc:    s.level (-11.0f); s.set (paramColor, 0.4f); s.set (paramShape, 0.3f); break;
                case Role::bass:    s.level (-2.0f); s.model (2); s.cutoff (450.0f); s.set (paramResonance, 0.55f); s.set (paramEnvMod, 0.75f); s.decay (0.35f);
                                    s.set (paramDrive, 0.5f); s.insert (insertDistortion, 0.45f); s.set (paramColor, 0.6f); s.set (paramShape, 0.3f);
                                    s.glide (0.04f); s.set (paramDuck, 0.85f); break;   // filthy and pumping
                case Role::rave:    s.level (-6.0f); s.model (1); s.set (paramShape, chordMinor); s.cutoff (3000.0f); s.insert (insertDistortion, 0.3f);
                                    s.set (paramDuck, 0.6f); s.set (paramReverbSend, 0.2f); break;
                case Role::acid:
                case Role::pad:
                case Role::sampler:
                case Role::scifi:
                case Role::space:   spare (style, role, s); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case hardTechno:
            switch (role)
            {
                case Role::kick:    s.model (2); s.tune (-2.0f); s.decay (0.85f); s.set (paramColor, 0.65f); s.set (paramShape, 0.6f); s.set (paramDrive, 0.35f);
                                    s.level (-1.0f); break;   // a hard kick with its rumble, short enough for 150
                case Role::snare:   s.level (-6.0f); s.set (paramColor, 0.9f); s.set (paramShape, 0.45f); s.decay (0.7f); s.insert (insertDistortion, 0.35f);
                                    s.set (paramReverbSend, 0.3f); break;
                case Role::hats:    s.level (-5.0f); s.set (paramColor, 0.85f); s.set (paramShape, 0.2f); s.decay (0.4f); break;
                case Role::perc:    s.level (-9.0f); s.set (paramColor, 0.85f); s.set (paramShape, 0.75f); s.decay (0.35f); s.insert (insertBitcrusher, 0.25f);
                                    s.set (paramDelaySend, 0.25f); break;
                case Role::bass:    s.level (-3.0f); s.model (2); s.cutoff (600.0f); s.set (paramResonance, 0.3f); s.set (paramEnvMod, 0.5f); s.decay (0.3f);
                                    s.set (paramColor, 0.7f); s.set (paramShape, 0.25f); s.set (paramDrive, 0.35f); s.set (paramDuck, 0.8f); break;
                case Role::rave:    s.level (-10.0f); s.model (1); s.set (paramShape, chordMinor); s.cutoff (2200.0f); s.insert (insertDistortion, 0.5f);
                                    s.set (paramReverbSend, 0.35f); s.set (paramDelaySend, 0.25f); s.set (paramDuck, 0.5f); break;
                case Role::scifi:   s.level (-13.0f); s.model (3); s.set (paramDelaySend, 0.3f); s.set (paramReverbSend, 0.2f); break;
                case Role::acid:
                case Role::pad:
                case Role::sampler:
                case Role::space:   spare (style, role, s); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case brutalist:
            switch (role)
            {
                case Role::kick:    s.model (2); s.tune (-4.0f); s.decay (0.75f); s.set (paramColor, 0.8f); s.set (paramShape, 0.7f); s.set (paramDrive, 0.6f);
                                    s.insert (insertBitcrusher, 0.25f); s.level (-1.0f); break;
                case Role::snare:   s.level (-4.0f); s.set (paramColor, 1.0f); s.set (paramShape, 0.35f); s.decay (0.6f); s.insert (insertDistortion, 0.65f);
                                    s.set (paramReverbSend, 0.45f); break;   // a smash in a concrete room
                case Role::hats:    s.level (-6.0f); s.set (paramColor, 0.95f); s.set (paramShape, 0.1f); s.decay (0.3f); s.insert (insertBitcrusher, 0.3f); break;
                case Role::perc:    s.level (-8.0f); s.set (paramColor, 0.95f); s.set (paramShape, 0.9f); s.decay (0.3f); s.insert (insertDistortion, 0.5f);
                                    s.set (paramDelaySend, 0.2f); break;
                case Role::bass:    s.level (-4.0f); s.model (2); s.cutoff (900.0f); s.set (paramResonance, 0.45f); s.set (paramEnvMod, 0.6f); s.decay (0.25f);
                                    s.set (paramColor, 0.5f); s.set (paramShape, 0.4f); s.set (paramDrive, 0.6f); s.insert (insertDistortion, 0.4f);
                                    s.set (paramDuck, 0.85f); break;
                case Role::scifi:   s.level (-12.0f); s.model (3); s.insert (insertBitcrusher, 0.4f); s.set (paramDelaySend, 0.25f); break;   // metal
                case Role::rave:    s.level (-11.0f); s.model (0); s.cutoff (3000.0f); s.insert (insertDistortion, 0.5f); s.set (paramReverbSend, 0.3f);
                                    s.set (paramDuck, 0.6f); break;   // a hoover that dives every four bars
                case Role::acid:
                case Role::pad:
                case Role::sampler:
                case Role::space:   spare (style, role, s); break;
                case Role::reserved:
                default:            break;
            }
            break;

        case noirRave:
            switch (role)
            {
                case Role::kick:    s.model (1); s.tune (-3.0f); s.decay (1.0f); s.set (paramColor, 0.45f); s.set (paramShape, 0.6f); s.set (paramDrive, 0.3f); break;
                case Role::snare:   s.level (-5.0f); s.set (paramColor, 0.8f); s.set (paramShape, 0.6f); s.decay (0.9f); s.set (paramReverbSend, 0.4f); break;
                case Role::hats:    s.level (-5.0f); s.set (paramColor, 0.8f); s.set (paramShape, 0.3f); s.decay (0.5f); s.set (paramDelaySend, 0.15f); break;
                case Role::perc:    s.level (-10.0f); s.set (paramColor, 0.6f); s.set (paramShape, 0.5f); s.set (paramDelaySend, 0.3f); break;
                case Role::bass:    s.level (-3.0f); s.model (3); s.cutoff (700.0f); s.decay (0.6f); s.set (paramColor, 0.6f); s.set (paramShape, 0.7f);
                                    s.set (paramDuck, 0.7f); break;   // a reese
                case Role::rave:    s.level (-5.0f); s.model (0); s.cutoff (4000.0f); s.insert (insertDistortion, 0.25f); s.set (paramReverbSend, 0.4f);
                                    s.set (paramDelaySend, 0.25f); s.set (paramDuck, 0.6f); break;   // hoovers
                case Role::scifi:   s.level (-13.0f); s.model (2); s.set (paramDelaySend, 0.35f); s.set (paramReverbSend, 0.3f); break;   // lasers
                case Role::space:   s.level (-10.0f); s.model (1); s.attack (0.4f); s.set (paramShape, 0.7f); s.cutoff (2500.0f); s.set (paramReverbSend, 0.6f);
                                    s.set (paramDuck, 0.5f); break;   // dark strings under it
                case Role::acid:
                case Role::pad:
                case Role::sampler: spare (style, role, s); break;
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
                case Role::rave:    spare (style, role, s); break;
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

/** Rolls after the last clap of every fourth loop: the snare speeds up from thirty-seconds to a blast of
    64ths; and the hats ratchet in thirty-seconds at the end of every bar. */
void rollsEveryFourth (Pattern& p, int length = 16)
{
    each (p, Role::snare, [length] (Track& t, int c)
    {
        roll (t, length - 3, noteFor (c), 100, 1, half, everyFourth);
        roll (t, length - 2, noteFor (c), 110, 3, quarter, everyFourth);
        roll (t, length - 1, noteFor (c), 120, 3, quarter, everyFourth, true);
    });
    each (p, Role::hats, [length] (Track& t, int c)
    {
        for (int i = 7; i < length; i += 8)
        {
            if (! t.steps[(size_t) i].hasTrig())
                hit (t, i, noteFor (c), 70);
            t.steps[(size_t) i].retrigs = 1;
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
            rollsEveryFourth (p);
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
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                for (int i = 2; i < 16; i += 4)   // a sub on the off-beats, under the acid
                    hit (t, i, scaleNote (root, scale, 33, 0), 100, false, 8);
            });
            rollsEveryFourth (p);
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
            // The snare runs into the next two bars: sixteenths, then a blast of 64ths.
            each (p, Role::snare, [] (Track& t, int c)
            {
                for (int i = 24; i < 28; ++i)
                    roll (t, i, noteFor (c), 80 + (i - 24) * 8, 0, half, everyFourth);
                roll (t, 29, noteFor (c), 110, 1, half, everyFourth);   // (the clap on 28 stays)
                roll (t, 30, noteFor (c), 115, 3, quarter, everyFourth);
                roll (t, 31, noteFor (c), 120, 3, quarter, everyFourth, true);
            });
            each (p, Role::hats, [] (Track& t, int c) { roll (t, 15, noteFor (c), 85, 1, half); roll (t, 31, noteFor (c), 85, 3, quarter); });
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

        case darkTechno:
        {
            fourOnTheFloor (p);
            clapOnTwoAndFour (p);
            offbeatHats (p, 16, true, rng);
            each (p, Role::perc, [&rng] (Track& t, int c) { euclid (t, 5, 16, 1 + rng.below (3), noteFor (c) + 7); });
            each (p, Role::bass, [root, scale, &rng] (Track& t, int)
            {
                // The rolling bass between the kicks, on the root, now and then the minor second above (Phrygian).
                for (int i = 0; i < 16; ++i)
                    if (i % 4 != 0)
                    {
                        const int degree = i == 7 && rng.chance (0.6f) ? 1 : i == 15 ? (rng.chance (0.5f) ? -1 : 0) : 0;
                        hit (t, i, scaleNote (root, scale, 33, degree), i % 4 == 2 ? 115 : 85 + rng.below (15), i % 4 == 2, 8);
                    }
            });
            each (p, Role::rave, [root, scale] (Track& t, int)
            {
                t.length = 64;   // a dark stab every four bars
                hit (t, 6, scaleNote (root, scale, 57, 0), 110, true, 10);
                hit (t, 38, scaleNote (root, scale, 57, 1), 110, true, 10);
            });
            each (p, Role::scifi, [root, scale] (Track& t, int)
            {
                t.length = 32;
                hit (t, 11, scaleNote (root, scale, 45, 0), 100);
                hit (t, 27, scaleNote (root, scale, 45, 4), 100);
                t.steps[27].condition = 6;
            });
            rollsEveryFourth (p);
            break;
        }

        case industrial:
        {
            fourOnTheFloor (p);
            clapOnTwoAndFour (p);
            each (p, Role::hats, [] (Track& t, int c)
            {
                for (int i = 0; i < 16; ++i)
                {
                    if (i % 4 == 2)
                        hit (t, i, noteFor (c), 115, true);
                    else if (i % 4 != 0)
                        hit (t, i, noteFor (c), 70);
                    if (i == 7 || i == 13)
                        t.steps[(size_t) i].retrigs = 1;   // thirty-seconds
                }
                t.steps[10].setLock (paramShape, 0.8f);
            });
            each (p, Role::perc, [&rng] (Track& t, int c) { euclid (t, 7, 16, rng.below (4), noteFor (c)); });
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                for (int i = 2; i < 16; i += 4)
                    hit (t, i, scaleNote (root, scale, 33, 0), 110, false, 6);
            });
            each (p, Role::scifi, [root, scale] (Track& t, int)
            {
                t.length = 32;
                hit (t, 30, scaleNote (root, scale, 69, 0), 100, false, 12);
                t.steps[30].condition = 6;
            });
            // Blasts: the clap rolls faster and faster into every fourth bar, the kick doubles up.
            each (p, Role::snare, [] (Track& t, int c)
            {
                roll (t, 13, noteFor (c), 105, 1, half, everyFourth);   // (the clap on 12 stays)
                roll (t, 14, noteFor (c), 112, 3, quarter, everyFourth);
                roll (t, 15, noteFor (c), 120, 7, eighth, everyFourth, true);
            });
            each (p, Role::kick, [] (Track& t, int c) { roll (t, 14, noteFor (c), 100, 1, half, 10); });
            break;
        }

        case cyberNoir:
        {
            p.changeLength = 32;
            // Half time: the kick on one and the and of two, a big snare on three.
            each (p, Role::kick, [] (Track& t, int c) { t.length = 32; for (int b : { 0, 6, 16, 22, 26 }) hit (t, b, noteFor (c), b % 16 == 0 ? 118 : 100, b % 16 == 0, 24); });
            each (p, Role::snare, [] (Track& t, int c) { t.length = 32; hit (t, 8, noteFor (c), 110); hit (t, 24, noteFor (c), 110); });
            each (p, Role::hats, [&rng] (Track& t, int c)
            {
                for (int i = 0; i < 16; ++i)
                    hit (t, i, noteFor (c), i % 2 == 0 ? 80 : 45 + rng.below (20));
                t.steps[14].retrigs = 1;
            });
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                // Eighths that pulse under everything; down to the sixth in the second bar.
                t.length = 32;
                for (int i = 0; i < 32; i += 2)
                    hit (t, i, scaleNote (root, scale, 33, i < 16 ? 0 : -2), i % 8 == 0 ? 110 : 90, false, 16);
            });
            each (p, Role::space, [root, scale] (Track& t, int)
            {
                t.length = 64;
                hit (t, 0, scaleNote (root, scale, 57, 0), 90, false, 255);
                hit (t, 32, scaleNote (root, scale, 57, -2), 90, false, 255);
            });
            each (p, Role::pad, [root, scale] (Track& t, int) { t.length = 64; hit (t, 0, scaleNote (root, scale, 69, 2), 60, false, 255); hit (t, 32, scaleNote (root, scale, 69, 0), 60, false, 255); });
            each (p, Role::acid, [root, scale] (Track& t, int)
            {
                static constexpr int degrees[] = { 0, 2, 4, 7, 9, 7, 4, 2 };
                t.length = 32;
                for (int i = 0; i < 32; ++i)
                    hit (t, i, scaleNote (root, scale, 57, degrees[i % 8] + (i >= 16 ? -2 : 0)), i % 4 == 0 ? 100 : 75, false, 10);
            });
            each (p, Role::scifi, [root, scale, &rng] (Track& t, int)
            {
                t.length = 48;
                const int steps[] = { 9, 29, 41 };
                lineOn (t, steps, 3, root, scale, 81, rng, false, 6);
            });
            break;
        }

        case frenchElectro:
        {
            p.changeLength = 32;
            fourOnTheFloor (p, 32);
            each (p, Role::kick, [] (Track& t, int) { t.length = 32; });
            clapOnTwoAndFour (p, 32);
            each (p, Role::snare, [] (Track& t, int) { t.length = 32; });
            each (p, Role::hats, [] (Track& t, int c)
            {
                t.length = 32;
                for (int i = 2; i < 32; i += 4)
                {
                    hit (t, i, noteFor (c), 110, true);
                    t.steps[(size_t) i].setLock (paramShape, 0.7f);   // open off-beat hats
                }
            });
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                // A riff that jumps octaves; the second bar climbs to the fourth.
                t.length = 32;
                const int steps[] = { 0, 2, 3, 6, 8, 10, 11, 14, 16, 18, 19, 22, 24, 26, 27, 30 };
                for (int k = 0; k < 16; ++k)
                {
                    const int i = steps[k];
                    const int degree = i >= 24 ? 3 : 0;
                    hit (t, i, scaleNote (root, scale, 33, degree) + (k % 4 == 2 ? 12 : 0), k % 4 == 0 ? 120 : 95, k % 4 == 0, 9);
                    if (k % 4 == 1)
                        t.steps[(size_t) i].setFlag (Step::slideFlag, true);
                }
            });
            each (p, Role::rave, [root, scale] (Track& t, int)
            {
                t.length = 32;
                for (int i : { 19, 22, 27, 30 })
                    hit (t, i, scaleNote (root, scale, 60, i < 24 ? 0 : 3), 110, false, 5);
            });
            each (p, Role::perc, [] (Track& t, int c) { hit (t, 7, noteFor (c) + 12, 80); hit (t, 13, noteFor (c) + 12, 70); });
            rollsEveryFourth (p, 32);
            break;
        }

        case hardTechno:
        {
            p.changeLength = 32;
            fourOnTheFloor (p, 32);
            clapOnTwoAndFour (p, 32);
            each (p, Role::kick, [] (Track& t, int c)
            {
                t.length = 32;
                hit (t, 31, noteFor (c), 96);   // a pickup into every other bar
            });
            each (p, Role::snare, [] (Track& t, int) { t.length = 32; });
            each (p, Role::hats, [&rng] (Track& t, int c)
            {
                t.length = 32;
                for (int i = 0; i < 32; ++i)
                {
                    if (i % 4 == 2)
                        hit (t, i, noteFor (c), 115, true);
                    else if (i % 4 != 0)
                        hit (t, i, noteFor (c), 60 + rng.below (25));
                }
                t.steps[14].setLock (paramShape, 0.75f);
                t.steps[30].setLock (paramShape, 0.75f);
            });
            each (p, Role::perc, [&rng] (Track& t, int c) { euclid (t, 7, 16, 1 + rng.below (4), noteFor (c) + 5); });
            each (p, Role::bass, [root, scale, &rng] (Track& t, int)
            {
                // Rolling sixteenths between the kicks; the minor second above now and then (Phrygian).
                t.length = 32;
                for (int i = 0; i < 32; ++i)
                    if (i % 4 != 0)
                    {
                        const int degree = (i == 7 || i == 23) && rng.chance (0.6f) ? 1 : 0;
                        hit (t, i, scaleNote (root, scale, 33, degree), i % 4 == 2 ? 118 : 80 + rng.below (20), i % 4 == 2, 6);
                    }
            });
            each (p, Role::rave, [root, scale] (Track& t, int)
            {
                t.length = 32;
                hit (t, 14, scaleNote (root, scale, 57, 0), 110, true, 8);
                hit (t, 30, scaleNote (root, scale, 57, 1), 110, true, 8);
                t.steps[30].condition = 6;   // (every other time round)
            });
            each (p, Role::scifi, [root, scale] (Track& t, int) { t.length = 32; hit (t, 27, scaleNote (root, scale, 45, 0), 100); });
            rollsEveryFourth (p, 32);
            break;
        }

        case brutalist:
        {
            p.changeLength = 32;
            fourOnTheFloor (p, 32);
            clapOnTwoAndFour (p, 32);
            each (p, Role::kick, [] (Track& t, int c)
            {
                t.length = 32;
                hit (t, 15, noteFor (c), 100);
                t.steps[15].condition = 5;   // (every other bar: 1:2)
                // A kick blast into every fourth bar.
                roll (t, 29, noteFor (c), 105, 1, half, everyFourth);
                roll (t, 30, noteFor (c), 112, 3, quarter, everyFourth);
            });
            each (p, Role::snare, [] (Track& t, int) { t.length = 32; });
            each (p, Role::hats, [] (Track& t, int c)
            {
                t.length = 32;
                for (int i = 0; i < 32; ++i)
                {
                    hit (t, i, noteFor (c), i % 4 == 2 ? 120 : i % 2 == 1 ? 85 : 55, i % 4 == 2);
                    if (i % 8 == 3)
                        t.steps[(size_t) i].retrigs = 1;   // ratchets
                }
            });
            each (p, Role::perc, [&rng] (Track& t, int c) { euclid (t, 9, 16, rng.below (5), noteFor (c)); });
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                // A gallop: the off-beat eighth hard, the sixteenth after it softer; the second bar ends on the minor second.
                t.length = 32;
                for (int i = 2; i < 32; i += 4)
                {
                    hit (t, i, scaleNote (root, scale, 33, i == 30 ? 1 : 0), 120, true, 5);
                    hit (t, i + 1, scaleNote (root, scale, 33, 0), 90, false, 4);
                }
            });
            each (p, Role::scifi, [root, scale] (Track& t, int)
            {
                t.length = 32;
                hit (t, 6, scaleNote (root, scale, 45, 0), 105);
                hit (t, 22, scaleNote (root, scale, 45, 1), 105);
                t.steps[22].condition = 6;
            });
            each (p, Role::rave, [root, scale] (Track& t, int) { t.length = 64; hit (t, 0, scaleNote (root, scale, 57, 0), 115, true, 30); });
            rollsEveryFourth (p, 32);
            break;
        }

        case noirRave:
        {
            p.changeLength = 32;
            fourOnTheFloor (p, 32);
            clapOnTwoAndFour (p, 32);
            offbeatHats (p, 32, true, rng);
            for (auto role : { Role::kick, Role::snare, Role::hats })
                each (p, role, [] (Track& t, int) { t.length = 32; });
            each (p, Role::bass, [root, scale] (Track& t, int)
            {
                // The reese on the off-beats; down two degrees in the second bar.
                t.length = 32;
                for (int i = 2; i < 32; i += 4)
                    hit (t, i, scaleNote (root, scale, 33, i < 16 ? 0 : -2), i % 8 == 2 ? 112 : 96, false, 10);
            });
            each (p, Role::rave, [root, scale] (Track& t, int)
            {
                t.length = 32;
                const int steps[] = { 0, 14, 22, 28 };
                const int degrees[] = { 0, 0, 2, -1 };
                for (int k = 0; k < 4; ++k)
                    hit (t, steps[k], scaleNote (root, scale, 57, degrees[k]), 112, k == 0, k == 0 ? 24 : 6);
            });
            each (p, Role::space, [root, scale] (Track& t, int)
            {
                t.length = 64;
                hit (t, 0, scaleNote (root, scale, 57, 0), 80, false, 255);
                hit (t, 32, scaleNote (root, scale, 57, -2), 80, false, 255);
            });
            each (p, Role::scifi, [root, scale] (Track& t, int) { t.length = 32; hit (t, 31, scaleNote (root, scale, 72, 0), 100); t.steps[31].condition = 10; });
            each (p, Role::perc, [] (Track& t, int c) { hit (t, 7, noteFor (c) + 12, 80); hit (t, 13, noteFor (c) + 7, 70); });
            rollsEveryFourth (p, 32);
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
bool styleIsOther (int style) noexcept
{
    return style == scifiStyle || style == deepHouse || style == minimal || style == trance || style == breakbeat || style == ambient;
}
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
        case techno:      m.delayType = 2; m.delayTime = 4; m.delayFeedback = 0.45f; m.reverbType = 1; m.reverbDecay = 0.6f; m.compressor = 0.4f; break;
        case acidStyle:   m.delayType = 1; m.delayTime = 4; m.delayFeedback = 0.5f; m.reverbType = 0; m.reverbDecay = 0.4f; m.compressor = 0.4f; break;
        case rave:        m.delayType = 2; m.delayTime = 3; m.delayFeedback = 0.4f; m.reverbType = 1; m.reverbDecay = 0.7f; m.compressor = 0.5f; break;
        case darkTechno:  m.delayType = 3; m.delayTime = 4; m.delayFeedback = 0.45f; m.delayTone = 0.35f; m.reverbType = 1; m.reverbDecay = 0.75f;
                          m.reverbTone = 0.3f; m.compressor = 0.45f; m.duckRelease = 0.18f; break;
        case industrial:  m.delayType = 0; m.delayTime = 6; m.delayFeedback = 0.3f; m.delayTone = 0.5f; m.reverbType = 0; m.reverbDecay = 0.5f;
                          m.reverbTone = 0.4f; m.compressor = 0.55f; m.duckRelease = 0.12f; break;
        case cyberNoir:   m.delayType = 3; m.delayTime = 4; m.delayFeedback = 0.55f; m.delayTone = 0.4f; m.reverbType = 1; m.reverbDecay = 0.9f;
                          m.reverbTone = 0.45f; m.compressor = 0.3f; m.duckRelease = 0.3f; break;
        case frenchElectro: m.delayType = 2; m.delayTime = 4; m.delayFeedback = 0.3f; m.reverbType = 0; m.reverbDecay = 0.35f; m.compressor = 0.6f;
                          m.duckRelease = 0.24f; break;
        case hardTechno:  m.delayType = 3; m.delayTime = 4; m.delayFeedback = 0.35f; m.delayTone = 0.35f; m.reverbType = 1; m.reverbDecay = 0.55f;
                          m.reverbTone = 0.3f; m.compressor = 0.6f; m.duckRelease = 0.12f; break;
        case brutalist:   m.delayType = 0; m.delayTime = 6; m.delayFeedback = 0.25f; m.delayTone = 0.45f; m.reverbType = 0; m.reverbDecay = 0.45f;
                          m.reverbTone = 0.35f; m.compressor = 0.7f; m.duckRelease = 0.1f; break;
        case noirRave:    m.delayType = 2; m.delayTime = 4; m.delayFeedback = 0.4f; m.delayTone = 0.35f; m.reverbType = 1; m.reverbDecay = 0.8f;
                          m.reverbTone = 0.3f; m.compressor = 0.5f; m.duckRelease = 0.14f; break;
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
