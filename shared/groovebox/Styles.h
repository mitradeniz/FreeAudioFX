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
constexpr int numStyles = 17;

/** "TECHNO", "ACID", "RAVE", "SCI-FI", "DEEP HOUSE", "MINIMAL", "TRANCE", "BREAKBEAT", "DRUM & BASS", "AMBIENT",
    "DARK TECHNO", "INDUSTRIAL", "CYBER NOIR", "FRENCH ELECTRO", "HARD TECHNO", "BRUTALIST", "NOIR RAVE"
    (numbers are saved with projects: only append). */
const char* styleName (int style) noexcept;

/** The order of the STYLE menu: the dark, hard and fast ones first, then the hard classics; the rest
    (styleIsOther) go into its OTHER STYLES menu at the bottom. */
constexpr int styleMenuOrder[numStyles] = { 10, 14, 15, 11, 16, 13, 12, 0, 1, 2, 8, 3, 4, 5, 6, 7, 9 };
constexpr int numDarkStyles = 7;   // (the first ones of styleMenuOrder)
bool styleIsOther (int style) noexcept;

/** The tempo the style runs at; choosing a style sets the own clock to it (a DAW keeps its own). */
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
