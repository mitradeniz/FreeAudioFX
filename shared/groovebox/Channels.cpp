#include "Channels.h"

#include <algorithm>
#include <cmath>

namespace oap::groovebox
{
namespace
{
constexpr float minDb = -60.0f, maxDb = 6.0f, centreDb = -12.0f;

// The level control puts -12 dB in the middle of its travel.
float levelSkew() noexcept
{
    static const float skew = std::log (0.5f) / std::log ((centreDb - minDb) / (maxDb - minDb));
    return skew;
}
} // namespace

Role roleOf (int channel) noexcept
{
    static constexpr Role roles[] = { Role::kick, Role::snare, Role::hats, Role::perc, Role::acid, Role::bass,
                                      Role::pad, Role::sampler, Role::rave, Role::scifi, Role::space };
    return channel >= 0 && channel < activeChannels ? roles[channel] : Role::reserved;
}

Roles defaultRoles() noexcept
{
    Roles roles {};
    for (int c = 0; c < maxChannels; ++c)
        roles[(std::size_t) c] = roleOf (c);
    return roles;
}

bool hasModels (Role role) noexcept
{
    return role == Role::kick || role == Role::bass || role == Role::rave || role == Role::scifi || role == Role::space;
}

const char* instrumentName (Role role) noexcept
{
    static constexpr const char* names[numRoles] = { "KICK", "SNARE", "HATS", "PERC", "ACID", "BASS",
                                                     "PAD", "SAMPLER", "RAVE", "SCI-FI", "SPACE", "EMPTY" };
    return names[std::clamp ((int) role, 0, numRoles - 1)];
}

int defaultNote (Role role) noexcept
{
    static constexpr int notes[numRoles] = { 36, 38, 42, 45, 57, 45, 64, 69, 60, 48, 57, 60 };
    return notes[std::clamp ((int) role, 0, numRoles - 1)];
}

bool isPitched (Role role) noexcept
{
    return role == Role::acid || role == Role::bass || role == Role::pad || role == Role::sampler
        || role == Role::rave || role == Role::scifi || role == Role::space;
}

const char* channelName (int channel) noexcept
{
    static constexpr const char* names[maxChannels] = { "KICK", "SNARE", "HATS", "PERC", "ACID", "BASS",
                                                        "PAD", "SAMPLER", "RAVE", "SCI-FI", "SPACE", "CH 12" };
    return channel >= 0 && channel < maxChannels ? names[channel] : "";
}

int defaultNote (int channel) noexcept
{
    return channel >= 0 && channel < maxChannels ? defaultNote (roleOf (channel)) : 60;
}

//==============================================================================
namespace
{
constexpr double lfoLengths[] = { 0.125, 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0 };
constexpr const char* lfoNames[] = { "1/32", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" };
constexpr const char* targetNames[] = { "Pitch", "Cutoff", "Level", "Pan", "Color" };
constexpr const char* filterNames[] = { "LP 24", "LP 12", "BP", "HP" };
constexpr const char* insertNames[] = { "Off", "Chorus", "Phaser", "Distortion", "Bitcrusher", "Freeze" };
constexpr int numLfoLengths = (int) (sizeof (lfoLengths) / sizeof (lfoLengths[0]));
} // namespace

int choiceCount (int param) noexcept
{
    switch (param)
    {
        case paramFilterType: return numFilterTypes;
        case paramLfo1Rate:
        case paramLfo2Rate:   return numLfoLengths;
        case paramLfo1Target:
        case paramLfo2Target: return numLfoTargets;
        case paramModel:      return numModels;
        case paramInsert:     return numInsertTypes;
        default:              return 0;
    }
}

const char* choiceName (int param, int index) noexcept
{
    const int count = choiceCount (param);
    if (count == 0)
        return "";
    index = std::clamp (index, 0, count - 1);
    switch (param)
    {
        case paramFilterType: return filterNames[index];
        case paramLfo1Rate:
        case paramLfo2Rate:   return lfoNames[index];
        case paramModel:      return modelName (-1, index);
        case paramInsert:     return insertNames[index];
        default:              return targetNames[index];
    }
}

int choiceIndex (int param, float normalised) noexcept
{
    const int count = choiceCount (param);
    return count > 1 ? (int) std::lround (std::clamp (normalised, 0.0f, 1.0f) * (float) (count - 1)) : 0;
}

float choiceNormalised (int param, int index) noexcept
{
    const int count = choiceCount (param);
    return count > 1 ? (float) std::clamp (index, 0, count - 1) / (float) (count - 1) : 0.0f;
}

const char* modelName (int channel, int index) noexcept
{
    return modelName (roleOf (channel), index);
}

const char* modelName (Role role, int index) noexcept
{
    static constexpr const char* kick[numModels] = { "Classic", "Rumble", "Hard", "Boom" };
    static constexpr const char* bass[numModels] = { "Saw", "Sub", "Grit", "Reese" };
    static constexpr const char* rave[numModels] = { "Hoover", "Stab", "Piano", "Organ" };
    static constexpr const char* scifi[numModels] = { "Ring", "S&H", "Laser", "Metal" };
    static constexpr const char* space[numModels] = { "Brass", "Strings", "Choir", "Vocoder" };
    static constexpr const char* generic[numModels] = { "Model 1", "Model 2", "Model 3", "Model 4" };
    index = std::clamp (index, 0, numModels - 1);
    switch (role)
    {
        case Role::kick:  return kick[index];
        case Role::bass:  return bass[index];
        case Role::rave:  return rave[index];
        case Role::scifi: return scifi[index];
        case Role::space: return space[index];
        case Role::snare: case Role::hats: case Role::perc: case Role::acid:
        case Role::pad: case Role::sampler: case Role::reserved:
        default:          return generic[index];
    }
}

const char* paramName (int param) noexcept
{
    static constexpr const char* names[numParams] = { "Level", "Pan", "Tune", "Decay", "Cutoff", "Resonance", "Filter",
                                                      "Env Mod", "Drive", "Attack", "Color", "Shape", "Accent", "Glide",
                                                      "LFO 1 Rate", "LFO 1 Depth", "LFO 1 To", "LFO 2 Rate", "LFO 2 Depth", "LFO 2 To",
                                                      "Delay", "Reverb", "Duck", "Model", "Insert", "Insert Mix" };
    return param >= 0 && param < numParams ? names[param] : "";
}

const char* paramName (int param, int channel) noexcept
{
    return paramName (param, roleOf (channel));
}

const char* paramName (int param, Role role) noexcept
{
    if (param == paramColor || param == paramShape)
    {
        const bool color = param == paramColor;
        switch (role)
        {
            case Role::kick:  return color ? "Click" : "Punch";
            case Role::snare: return color ? "Noise" : "Snap";
            case Role::hats:  return color ? "Tone" : "Open";
            case Role::perc:  return color ? "Ratio" : "FM";
            case Role::acid:  return color ? "Wave" : "Growl";
            case Role::bass:  return color ? "Sub" : "Detune";
            case Role::pad:   return color ? "Pulse" : "Spread";
            case Role::sampler: return color ? "Start" : "Lo-Fi";
            case Role::rave:    return color ? "Bright" : "Chord";
            case Role::scifi:   return color ? "Ratio" : "Motion";
            case Role::space:   return color ? "Bright" : "Ensemble";
            case Role::reserved:
            default:          break;
        }
    }
    return paramName (param);
}

float defaultValue (int param) noexcept
{
    switch (param)
    {
        case paramLevel:      return levelNormalised (0.0f);
        case paramCutoff:     return 1.0f;
        case paramResonance:  return 0.1f;
        case paramFilterType: return choiceNormalised (paramFilterType, filterLp24);
        case paramEnvMod:
        case paramDrive:
        case paramAttack:
        case paramLfo1Depth:
        case paramLfo2Depth:
        case paramDelaySend:
        case paramReverbSend:
        case paramDuck:
        case paramModel:
        case paramInsert:     return 0.0f;
        case paramInsertMix:  return 0.5f;
        case paramGlide:      return glideNormalised (0.05f);
        case paramLfo1Rate:
        case paramLfo2Rate:   return choiceNormalised (paramLfo1Rate, 7);  // 1 bar
        case paramLfo1Target:
        case paramLfo2Target: return choiceNormalised (paramLfo1Target, lfoCutoff);
        default:              return 0.5f; // pan centre, no tuning, the sound's own decay, colour, shape, accent
    }
}

float defaultValue (int param, int channel) noexcept
{
    return defaultValue (param, roleOf (channel));
}

float defaultValue (int param, Role role) noexcept
{
    switch (role)
    {
        case Role::kick:
            if (param == paramColor) return 0.35f;
            if (param == paramDrive) return 0.15f;
            break;
        case Role::hats:
            if (param == paramShape) return 0.2f;
            break;
        case Role::acid:
            if (param == paramCutoff)    return cutoffNormalised (300.0f);
            if (param == paramResonance) return 0.72f;
            if (param == paramEnvMod)    return 0.6f;
            if (param == paramDrive)     return 0.25f;
            if (param == paramColor)     return 0.0f; // saw
            if (param == paramShape)     return 0.2f;
            if (param == paramDelaySend) return 0.25f;
            if (param == paramReverbSend) return 0.1f;
            break;
        case Role::bass:
            if (param == paramCutoff)    return cutoffNormalised (600.0f);
            if (param == paramResonance) return 0.2f;
            if (param == paramEnvMod)    return 0.3f;
            if (param == paramColor)     return 0.4f;
            if (param == paramShape)     return 0.0f;
            if (param == paramDuck)      return 0.4f;
            break;
        case Role::pad:
            if (param == paramCutoff)    return cutoffNormalised (2500.0f);
            if (param == paramEnvMod)    return 0.15f;
            if (param == paramAttack)    return attackNormalised (0.3f);
            if (param == paramLevel)     return levelNormalised (-4.0f);
            if (param == paramReverbSend) return 0.35f;
            if (param == paramDuck)      return 0.5f;
            break;
        case Role::sampler:
            if (param == paramColor || param == paramShape) return 0.0f; // from the start, clean
            break;
        case Role::rave:
            if (param == paramCutoff)     return cutoffNormalised (7000.0f);
            if (param == paramEnvMod)     return 0.25f;
            if (param == paramLevel)      return levelNormalised (-4.0f);
            if (param == paramReverbSend) return 0.2f;
            if (param == paramDelaySend)  return 0.1f;
            break;
        case Role::scifi:
            if (param == paramLevel)      return levelNormalised (-6.0f);
            if (param == paramDelaySend)  return 0.25f;
            if (param == paramReverbSend) return 0.15f;
            break;
        case Role::space:
            if (param == paramCutoff)     return cutoffNormalised (5000.0f);
            if (param == paramAttack)     return attackNormalised (0.25f);
            if (param == paramLevel)      return levelNormalised (-5.0f);
            if (param == paramReverbSend) return 0.4f;
            if (param == paramDuck)       return 0.3f;
            break;
        case Role::snare:
            if (param == paramReverbSend) return 0.12f;
            break;
        case Role::perc:
            if (param == paramDelaySend) return 0.15f;
            break;
        case Role::reserved:
        default:
            break;
    }
    return defaultValue (param);
}

float levelDb (float normalised) noexcept
{
    const float n = std::clamp (normalised, 0.0f, 1.0f);
    return minDb + (maxDb - minDb) * std::pow (n, 1.0f / levelSkew());
}

float levelNormalised (float db) noexcept
{
    const float x = (std::clamp (db, minDb, maxDb) - minDb) / (maxDb - minDb);
    return std::pow (x, levelSkew());
}

float levelGain (float normalised) noexcept
{
    const float db = levelDb (normalised);
    return db <= minDb + 0.05f ? 0.0f : std::pow (10.0f, db / 20.0f);
}

float panPosition (float normalised) noexcept     { return std::clamp (normalised, 0.0f, 1.0f) * 2.0f - 1.0f; }
float tuneSemitones (float normalised) noexcept   { return (std::clamp (normalised, 0.0f, 1.0f) - 0.5f) * 48.0f; }
float tuneNormalised (float semitones) noexcept   { return std::clamp (semitones / 48.0f + 0.5f, 0.0f, 1.0f); }
float decayScale (float normalised) noexcept      { return std::exp2 ((std::clamp (normalised, 0.0f, 1.0f) - 0.5f) * 4.0f); }
float decayNormalised (float scale) noexcept      { return std::clamp (std::log2 (std::max (scale, 1.0e-6f)) / 4.0f + 0.5f, 0.0f, 1.0f); }
float cutoffHz (float normalised) noexcept        { return 20.0f * std::pow (1000.0f, std::clamp (normalised, 0.0f, 1.0f)); }
float cutoffNormalised (float hz) noexcept        { return std::clamp (std::log (std::max (hz, 1.0f) / 20.0f) / std::log (1000.0f), 0.0f, 1.0f); }

// Attack: 0 at the bottom, then 1 ms .. 2 s on a curve.
float attackSeconds (float normalised) noexcept
{
    const float n = std::clamp (normalised, 0.0f, 1.0f);
    return n <= 0.0f ? 0.0f : 2.0f * n * n * n;
}
float attackNormalised (float seconds) noexcept   { return std::clamp (std::cbrt (std::max (seconds, 0.0f) / 2.0f), 0.0f, 1.0f); }
float glideSeconds (float normalised) noexcept    { return 0.005f * std::pow (100.0f, std::clamp (normalised, 0.0f, 1.0f)); }
float glideNormalised (float seconds) noexcept    { return std::clamp (std::log (std::max (seconds, 0.005f) / 0.005f) / std::log (100.0f), 0.0f, 1.0f); }
double lfoBeats (float normalised) noexcept       { return lfoLengths[choiceIndex (paramLfo1Rate, normalised)]; }

} // namespace oap::groovebox
