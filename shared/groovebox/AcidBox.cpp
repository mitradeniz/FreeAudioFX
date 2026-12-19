#include "AcidBox.h"

#include "Live.h"

#include <algorithm>
#include <array>

namespace oap::groovebox
{
namespace
{
constexpr int ticksPerStep = 24;

/** The note (a trig before `step`) whose length still covers `step`, or -1. */
int coveringNote (const Track& t, int step) noexcept
{
    for (int j = step - 1; j >= 0 && step - j <= 11; --j)
        if (t.steps[(size_t) j].hasTrig())
            return (step - j) * ticksPerStep < (int) t.steps[(size_t) j].length ? j : -1;
    return -1;
}

/** The last step a note on `step` covers (itself, or the last of its ties). */
int lastCovered (const Track& t, int step) noexcept
{
    const int length = std::max (1, (int) t.steps[(size_t) step].length);
    return std::min (maxSteps - 1, step + (length - 1) / ticksPerStep);
}

/** A note on `from` that sounds through `to` (its ties) and ends half way through it. */
void holdThrough (Track& t, int from, int to) noexcept
{
    t.steps[(size_t) from].length = (std::uint8_t) std::clamp ((to - from) * ticksPerStep + acidGateTicks, 1, 255);
}

struct Random
{
    std::uint32_t state;
    explicit Random (std::uint32_t seed) : state (seed != 0 ? seed : 0x2545f491u) {}
    std::uint32_t next() noexcept { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    float unit() noexcept { return (float) (next() & 0xffffff) / 16777216.0f; }
    int below (int n) noexcept { return n > 0 ? (int) (next() % (std::uint32_t) n) : 0; }
};
} // namespace

Gate gateOf (const Track& t, int step) noexcept
{
    if (step < 0 || step >= maxSteps)
        return Gate::rest;
    if (t.steps[(size_t) step].hasTrig())
        return Gate::note;
    return coveringNote (t, step) >= 0 ? Gate::tie : Gate::rest;
}

bool setGate (Track& t, int step, Gate gate, int note) noexcept
{
    if (step < 0 || step >= maxSteps)
        return false;
    const Gate now = gateOf (t, step);
    if (now == gate)
        return true;
    auto& s = t.steps[(size_t) step];

    switch (gate)
    {
        case Gate::note:
        {
            // The note before stops before this step; this one starts (and keeps the ties that followed).
            int to = step;
            if (const int j = coveringNote (t, step); j >= 0)
            {
                to = lastCovered (t, j);
                holdThrough (t, j, step - 1);
            }
            s = Step {};
            s.setFlag (Step::trigFlag, true);
            s.note = (std::uint8_t) std::clamp (note, 0, 127);
            s.velocity = 100;
            holdThrough (t, step, std::min (to, step + 10));
            return true;
        }
        case Gate::tie:
        {
            if (step == 0 || gateOf (t, step - 1) == Gate::rest)
                return false;
            int j = step - 1;
            while (j > 0 && ! t.steps[(size_t) j].hasTrig())
                --j;
            if (! t.steps[(size_t) j].hasTrig() || step - j > 10)
                return false;   // (a note holds for ten steps at most)
            // The note before goes on through this step (and through this note's own ties, if it was one).
            const int to = now == Gate::note ? lastCovered (t, step) : step;
            s = Step {};
            holdThrough (t, j, std::min (to, j + 10));
            return true;
        }
        case Gate::rest:
        default:
        {
            if (now == Gate::note)
            {
                s = Step {};   // (its ties go with it)
            }
            else if (const int j = coveringNote (t, step); j >= 0)
            {
                holdThrough (t, j, step - 1);   // the note before stops before this step (and its later ties too)
            }
            return true;
        }
    }
}

void acidLine (Track& t, int root, int scale, const AcidLineSettings& settings, std::uint32_t seed) noexcept
{
    Random rng (seed);
    const int steps = std::clamp (settings.steps, 1, maxSteps);

    // The scale's notes from the root up an octave; the root comes most often.
    const int home = acidBaseNote + ((root - acidBaseNote) % 12 + 12) % 12;
    std::array<int, 13> notes {};
    int count = 0;
    for (int n = home; n <= home + 12; ++n)
        if (inScale (n, root, scale))
            notes[(size_t) count++] = n;
    if (count == 0)
        notes[(size_t) count++] = home;

    for (auto& s : t.steps)
        s = Step {};
    t.length = (std::uint8_t) steps;

    for (int i = 0; i < steps; ++i)
    {
        const bool strong = i % 4 == 0;
        const float chance = std::clamp (settings.density + (strong ? 0.15f : 0.0f), 0.0f, 1.0f);
        if (i == 0 || rng.unit() < chance)
        {
            int note = rng.unit() < 0.4f ? home : notes[(size_t) rng.below (count)];
            const float jump = rng.unit();
            if (jump < settings.octaves * 0.6f)
                note += 12;
            else if (jump < settings.octaves * 0.9f && note - 12 >= 24)
                note -= 12;
            setGate (t, i, Gate::note, note);
            auto& s = t.steps[(size_t) i];
            s.velocity = (std::uint8_t) (90 + rng.below (30));
            s.setFlag (Step::accentFlag, rng.unit() < settings.accents);
            s.setFlag (Step::slideFlag, i + 1 < steps && rng.unit() < settings.slides);
        }
        else if (gateOf (t, i - 1) != Gate::rest && rng.unit() < 0.4f)
        {
            setGate (t, i, Gate::tie, 0);
        }
    }
}

} // namespace oap::groovebox
