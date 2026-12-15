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
    static constexpr Role roles[] = { Role::kick, Role::snare, Role::hats, Role::perc,
                                      Role::acid, Role::bass, Role::pad, Role::sampler };
    return channel >= 0 && channel < activeChannels ? roles[channel] : Role::reserved;
}

bool isPitched (Role role) noexcept
{
    return role == Role::acid || role == Role::bass || role == Role::pad || role == Role::sampler;
}

const char* channelName (int channel) noexcept
{
    static constexpr const char* names[maxChannels] = { "KICK", "SNARE", "HATS", "PERC", "ACID", "BASS",
                                                        "PAD", "SAMPLER", "CH 9", "CH 10", "CH 11", "CH 12" };
    return channel >= 0 && channel < maxChannels ? names[channel] : "";
}

int defaultNote (int channel) noexcept
{
    static constexpr int notes[maxChannels] = { 36, 38, 42, 45, 57, 45, 64, 69, 60, 60, 60, 60 };
    return channel >= 0 && channel < maxChannels ? notes[channel] : 60;
}

//==============================================================================
const char* paramName (int param) noexcept
{
    switch (param)
    {
        case paramLevel: return "Level";
        case paramPan:   return "Pan";
        case paramTune:  return "Tune";
        case paramDecay: return "Decay";
        default:         return "";
    }
}

float defaultValue (int param) noexcept
{
    switch (param)
    {
        case paramLevel: return levelNormalised (0.0f);
        default:         return 0.5f; // pan centre, no tuning, the sound's own decay
    }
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

} // namespace oap::groovebox
