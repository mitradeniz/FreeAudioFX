#pragma once

// The channels of Rhythmic Acid and their sound parameters (plain C++17).
//
// Sound parameters are kept normalised (0..1) everywhere: in host parameters,
// in parameter locks stored in patterns, and in the engine. The conversions to
// real units live here, so that the plugin's parameters and the engine always
// agree. Parameter numbers are stored in patterns: never renumber them, only
// append.

#include <array>
#include <cstdint>

namespace oap::groovebox
{
constexpr int maxChannels = 12;    // channels the layout is fixed for
constexpr int activeChannels = 11; // channels that start with an instrument (the twelfth starts empty)
constexpr int stepsPerBar = 16;

/** The instrument (machine) a channel plays. Any channel can play any of them, and several channels the
    same one; `reserved` is an empty channel. Stored by number in projects: only append. */
enum class Role { kick, snare, hats, perc, acid, bass, pad, sampler, rave, scifi, space, reserved };
constexpr int numRoles = 12; // the eleven instruments, then "empty"

/** The instrument a channel starts with: KICK ... SPACE, the twelfth empty. */
Role roleOf (int channel) noexcept;

/** Every channel's instrument. */
using Roles = std::array<Role, maxChannels>;
Roles defaultRoles() noexcept;   // what the channels start with (roleOf)
bool isPitched (Role) noexcept;
bool hasModels (Role) noexcept; // kick, bass, rave, sci-fi and space have four models each

/** "KICK" ... "SPACE", then "EMPTY". */
const char* instrumentName (Role) noexcept;

/** Short upper-case name a channel starts with: "KICK" ... "SPACE", "CH 12". */
const char* channelName (int channel) noexcept;

/** The note an instrument (or a channel's first one) plays when it has no other. */
int defaultNote (Role) noexcept;
int defaultNote (int channel) noexcept;

//==============================================================================
/** A channel's sound parameters, which parameter locks can also change. */
enum Param : std::uint8_t
{
    paramLevel = 0,       // -60 dB (off) .. +6 dB
    paramPan = 1,         // left .. right
    paramTune = 2,        // -24 .. +24 semitones
    paramDecay = 3,       // x0.25 .. x4 of the sound's decay
    paramCutoff = 4,      // 20 Hz .. 20 kHz
    paramResonance = 5,   // 0 .. 1
    paramFilterType = 6,  // low-pass 24 dB, low-pass 12 dB, band-pass, high-pass
    paramEnvMod = 7,      // how far the filter envelope opens the filter
    paramDrive = 8,       // 0 .. 1
    paramAttack = 9,      // 0 .. 2 s
    paramColor = 10,      // the machine's first timbre control (see paramName)
    paramShape = 11,      // the machine's second timbre control
    paramAccent = 12,     // how much an accent adds
    paramGlide = 13,      // slide time, 5 .. 500 ms
    paramLfo1Rate = 14,   // 1/32 note .. 16 bars, locked to the tempo
    paramLfo1Depth = 15,
    paramLfo1Target = 16, // pitch, cutoff, level, pan, color
    paramLfo2Rate = 17,   // LFO 2 is a random step (sample & hold)
    paramLfo2Depth = 18,
    paramLfo2Target = 19,
    paramDelaySend = 20,  // how much goes to the delay (channels on the main mix only)
    paramReverbSend = 21, // how much goes to the reverb
    paramDuck = 22,       // how far the kick pushes the channel down (sidechain ducking)
    paramModel = 23,      // which of a machine's models plays (rave, sci-fi and space channels)
    paramInsert = 24,     // the channel's insert effect: off, chorus, phaser, distortion, bitcrusher, freeze
    paramInsertMix = 25,  // how much of it
    numParams
};

/** Parameters that take one of a few values (stored normalised: index / (count - 1)). */
int choiceCount (int param) noexcept;                 // 0 for continuous parameters
const char* choiceName (int param, int index) noexcept;
int choiceIndex (int param, float normalised) noexcept;
float choiceNormalised (int param, int index) noexcept;

/** The machines with several models have four. */
constexpr int numModels = 4;
/** "Hoover", "Stab" ... for a channel's model, or "Model 1" ... where the machine has one. */
const char* modelName (int channel, int index) noexcept;
const char* modelName (Role, int index) noexcept;

/** Generic name ("Color") or, for a channel, the machine's own ("Click" on the kick). */
const char* paramName (int param) noexcept;
const char* paramName (int param, int channel) noexcept;
const char* paramName (int param, Role) noexcept;

/** Normalised value a parameter starts at (for an instrument, or a channel's first instrument). */
float defaultValue (int param) noexcept;
float defaultValue (int param, int channel) noexcept;
float defaultValue (int param, Role) noexcept;

float levelDb (float normalised) noexcept;         // -60 means off
float levelNormalised (float db) noexcept;
float levelGain (float normalised) noexcept;
float panPosition (float normalised) noexcept;     // -1 .. +1
float tuneSemitones (float normalised) noexcept;   // -24 .. +24
float tuneNormalised (float semitones) noexcept;
float decayScale (float normalised) noexcept;      // 0.25 .. 4
float decayNormalised (float scale) noexcept;
float cutoffHz (float normalised) noexcept;        // 20 .. 20000
float cutoffNormalised (float hz) noexcept;
float attackSeconds (float normalised) noexcept;   // 0 .. 2
float attackNormalised (float seconds) noexcept;
float glideSeconds (float normalised) noexcept;    // 0.005 .. 0.5
float glideNormalised (float seconds) noexcept;
double lfoBeats (float normalised) noexcept;       // length of one LFO cycle in quarter notes

enum LfoTarget { lfoPitch, lfoCutoff, lfoLevel, lfoPan, lfoColor, numLfoTargets };
enum InsertType { insertOff, insertChorus, insertPhaser, insertDistortion, insertBitcrusher, insertFreeze, numInsertTypes };
enum FilterType { filterLp24, filterLp12, filterBp, filterHp, numFilterTypes };

} // namespace oap::groovebox
