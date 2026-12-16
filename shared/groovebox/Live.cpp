#include "Live.h"

#include <algorithm>
#include <cmath>

namespace oap::groovebox
{
namespace
{
constexpr const char* scaleNames[numScales] = { "Chromatic", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian",
                                                "Harmonic Minor", "Minor Pentatonic", "Major Pentatonic", "Blues", "Phrygian Dominant" };
constexpr const char* roots[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

/** The scales as bit masks of the twelve semitones above the root. */
constexpr std::uint16_t masks[numScales] = {
    0xfff,                                                   // chromatic
    1 | 1 << 2 | 1 << 4 | 1 << 5 | 1 << 7 | 1 << 9 | 1 << 11,  // major
    1 | 1 << 2 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 8 | 1 << 10,  // natural minor
    1 | 1 << 2 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 9 | 1 << 10,  // dorian
    1 | 1 << 1 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 8 | 1 << 10,  // phrygian
    1 | 1 << 2 | 1 << 4 | 1 << 6 | 1 << 7 | 1 << 9 | 1 << 11,  // lydian
    1 | 1 << 2 | 1 << 4 | 1 << 5 | 1 << 7 | 1 << 9 | 1 << 10,  // mixolydian
    1 | 1 << 2 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 8 | 1 << 11,  // harmonic minor
    1 | 1 << 3 | 1 << 5 | 1 << 7 | 1 << 10,                    // minor pentatonic
    1 | 1 << 2 | 1 << 4 | 1 << 7 | 1 << 9,                     // major pentatonic
    1 | 1 << 3 | 1 << 5 | 1 << 6 | 1 << 7 | 1 << 10,           // blues
    1 | 1 << 1 | 1 << 4 | 1 << 5 | 1 << 7 | 1 << 8 | 1 << 10,  // phrygian dominant
};

int positiveModulo (std::int64_t a, int b) noexcept { return (int) (((a % b) + b) % b); }
} // namespace

const char* scaleName (int scale) noexcept { return scaleNames[std::clamp (scale, 0, numScales - 1)]; }

bool isMinorScale (int scale) noexcept
{
    const auto mask = masks[std::clamp (scale, 0, numScales - 1)];
    return ((mask >> 3) & 1) != 0 && ((mask >> 4) & 1) == 0;
}

int snapToChord (int note, int root, bool minor) noexcept
{
    const auto isTone = [root, minor] (int n)
    {
        const int i = positiveModulo (n - root, 12);
        return i == 0 || i == 7 || i == (minor ? 3 : 4);
    };
    for (int distance = 0; distance < 12; ++distance)
    {
        if (isTone (note - distance))
            return std::clamp (note - distance, 0, 127);
        if (isTone (note + distance))
            return std::clamp (note + distance, 0, 127);
    }
    return note;
}
const char* rootName (int root) noexcept   { return roots[positiveModulo (root, 12)]; }

bool inScale (int note, int root, int scale) noexcept
{
    return (masks[std::clamp (scale, 0, numScales - 1)] >> positiveModulo (note - root, 12)) & 1;
}

int snapToScale (int note, int root, int scale) noexcept
{
    for (int distance = 0; distance < 12; ++distance)
    {
        if (inScale (note - distance, root, scale))   // below first: a tie goes down
            return note - distance;
        if (inScale (note + distance, root, scale))
            return note + distance;
    }
    return note;
}

//==============================================================================
SyncQuantizer::Result SyncQuantizer::place (double position, double swingDelay, float strength) noexcept
{
    const auto grid = [swingDelay] (std::int64_t n) { return (double) n + (positiveModulo (n, 2) == 1 ? swingDelay : 0.0); };

    const double corrected = position - offset;
    const auto base = (std::int64_t) std::floor (corrected);
    std::int64_t best = base;
    for (auto n = base - 1; n <= base + 1; ++n)
        if (std::abs (corrected - grid (n)) < std::abs (corrected - grid (best)))
            best = n;

    // Learn from notes that clearly meant this step (faster at first).
    const double error = position - grid (best);
    if (std::abs (corrected - grid (best)) < 0.35)
    {
        const double rate = hits < 8 ? 1.0 / (hits + 1) : 0.15;
        offset = std::clamp (offset + (error - offset) * rate, -0.45, 0.45);
        ++hits;
    }

    Result r;
    r.step = best;
    r.micro = (int) std::clamp (std::lround ((1.0 - std::clamp (strength, 0.0f, 1.0f)) * (corrected - grid (best)) * 24.0), -12L, 12L);
    return r;
}

} // namespace oap::groovebox
