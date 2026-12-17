#pragma once

// Rhythmic Acid's styles (plain C++17): techno, acid, rave, sci-fi, deep house
// and more. A style is a sound for every channel (by the machine it plays), a
// mix, a scale for its lines, and a starter pattern: drums and lines written
// the way that style goes.

#include "Channels.h"
#include "Mix.h"
#include "Pattern.h"

#include <array>
#include <cstdint>

namespace oap::groovebox
{
constexpr int numStyles = 14;

/** "TECHNO", "ACID", "RAVE", "SCI-FI", "DEEP HOUSE", "MINIMAL", "TRANCE", "BREAKBEAT", "DRUM & BASS", "AMBIENT",
    "DARK TECHNO", "INDUSTRIAL", "CYBER NOIR", "FRENCH ELECTRO". */
const char* styleName (int style) noexcept;

/** The tempo the style usually runs at (a suggestion: the style does not set the tempo). */
double styleTempo (int style) noexcept;

/** The scale the style's lines are written in (see scaleName()). */
int styleScale (int style) noexcept;

/** An instrument's sound in a style: every sound parameter (normalised), from the instrument's defaults.
    (The channel version is for the instrument the channel starts with.) */
void styleSound (int style, Role, std::array<float, numParams>& params) noexcept;
void styleSound (int style, int channel, std::array<float, numParams>& params) noexcept;

/** The style's mix (the input channel's settings are left as they are). */
void styleMix (int style, MixSettings&) noexcept;

/** The style's starter pattern on a root (0 = C ... 9 = A): every channel's track, by the instrument it
    plays (two acid channels get two lines), the swing and the change length. Different seeds give
    different lines, the same seed the same ones. */
void styleStarter (int style, Pattern&, int root, std::uint32_t seed, const Roles& = defaultRoles()) noexcept;

/** How the sampler suits the style: slices (1: the whole sample) and the bars it is fitted to (0: off). */
void styleSampler (int style, int& slices, int& stretchBars) noexcept;

} // namespace oap::groovebox
