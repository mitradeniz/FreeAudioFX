#pragma once

// The channels of Rhythmic Acid and their sound parameters (plain C++17).
//
// Sound parameters are kept normalised (0..1) everywhere: in host parameters,
// in parameter locks stored in patterns, and in the engine. The conversions to
// real units live here, so that the plugin's parameters and the engine always
// agree. Parameter numbers are stored in patterns: never renumber them, only
// append.

#include <cstdint>

namespace oap::groovebox
{
constexpr int maxChannels = 12;    // channels the layout is fixed for
constexpr int activeChannels = 8;  // channels v1 uses
constexpr int stepsPerBar = 16;

/** What a channel is for. Channels 9-12 are reserved for later machines. */
enum class Role { kick, snare, hats, perc, acid, bass, pad, sampler, reserved };

Role roleOf (int channel) noexcept;
bool isPitched (Role) noexcept;

/** Short upper-case name of a channel: "KICK" ... "SAMPLER", then "CH 9" ... "CH 12". */
const char* channelName (int channel) noexcept;

/** The note a channel plays when it has no other (also its MIDI out note in tests). */
int defaultNote (int channel) noexcept;

//==============================================================================
/** A channel's sound parameters, which parameter locks can also change. */
enum Param : std::uint8_t
{
    paramLevel = 0,   // -60 dB (off) .. +6 dB
    paramPan = 1,     // left .. right
    paramTune = 2,    // -24 .. +24 semitones
    paramDecay = 3,   // x0.25 .. x4 of the sound's decay
    numParams
};

const char* paramName (int param) noexcept;

/** Normalised value a parameter starts at. */
float defaultValue (int param) noexcept;

float levelDb (float normalised) noexcept;         // -60 means off
float levelNormalised (float db) noexcept;
float levelGain (float normalised) noexcept;
float panPosition (float normalised) noexcept;     // -1 .. +1
float tuneSemitones (float normalised) noexcept;   // -24 .. +24
float tuneNormalised (float semitones) noexcept;
float decayScale (float normalised) noexcept;      // 0.25 .. 4
float decayNormalised (float scale) noexcept;

} // namespace oap::groovebox
