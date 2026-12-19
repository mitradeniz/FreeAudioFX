#pragma once

// The acid box (plain C++17): the acid channel's track seen the way the
// classic bassline boxes write it. Every step is a note, a tie (the note
// before it goes on, without starting again) or a rest; a note has its
// pitch, an octave up or down, an accent and a slide. And a generator that
// writes acid lines in a scale.

#include "Pattern.h"

#include <cstdint>

namespace oap::groovebox
{
/** What a step of the box is. */
enum class Gate { note, tie, rest };

/** How long a note of the box sounds: half a step, as the classic boxes play (ticks of 1/24 step). */
constexpr int acidGateTicks = 12;

/** The note the box writes around: its middle octave starts here (UP: an octave above, DOWN: below). */
constexpr int acidBaseNote = 36;   // C1 (C3 = 60): A1, the classic acid line's home, sits in it

/** A step as the box sees it: a trig is a note; a step the note before it still covers is a tie; else a rest. */
Gate gateOf (const Track&, int step) noexcept;

/** Makes a step a note (with `note`, if it was not one), a tie or a rest. The note before it is made longer
    or shorter to match; a tie needs a note or a tie on the step before (otherwise nothing changes and it
    returns false). */
bool setGate (Track&, int step, Gate, int note) noexcept;

/** How an acid line is written: how many steps play (the rest tie or rest), how many slide and are
    accented, how often a note jumps an octave, over how many steps. */
struct AcidLineSettings
{
    float density = 0.75f;   // 0 .. 1
    float slides = 0.25f;
    float accents = 0.3f;
    float octaves = 0.25f;
    int steps = 16;
};

/** Writes an acid line into a track: notes of the scale on `root` (0 = C) around acidBaseNote, the root most
    often. The same seed writes the same line. */
void acidLine (Track&, int root, int scale, const AcidLineSettings&, std::uint32_t seed) noexcept;

} // namespace oap::groovebox
