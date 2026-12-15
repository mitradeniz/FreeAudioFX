#include "Mix.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oap::groovebox
{
namespace
{
constexpr const char* delayTypes[numDelayTypes] = { "Digital", "Analog", "Ping-Pong", "Tape" };
constexpr const char* delayTimes[numDelayTimes] = { "1/2", "1/4", "1/4 dot", "1/8", "1/8 dot", "1/8 trip", "1/16" };
constexpr double delayBeats[numDelayTimes] = { 2.0, 1.0, 1.5, 0.5, 0.75, 1.0 / 3.0, 0.25 };
constexpr const char* reverbTypes[numReverbTypes] = { "Room", "Hall", "Plate", "Spring", "Shimmer" };

float coefficient (double seconds, double sampleRate) noexcept
{
    return (float) (1.0 - std::exp (-1.0 / std::max (1.0, seconds * sampleRate)));
}
} // namespace

const char* delayTypeName (int i) noexcept  { return delayTypes[std::clamp (i, 0, numDelayTypes - 1)]; }
const char* delayTimeName (int i) noexcept  { return delayTimes[std::clamp (i, 0, numDelayTimes - 1)]; }
double delayTimeBeats (int i) noexcept      { return delayBeats[std::clamp (i, 0, numDelayTimes - 1)]; }
const char* reverbTypeName (int i) noexcept { return reverbTypes[std::clamp (i, 0, numReverbTypes - 1)]; }

//==============================================================================
SendBus::SendBus (Kind k) : kind (k)
{
    effects[0] = fx::createEffect (kind == Kind::delay ? "delay" : "reverb");
    effects[1] = fx::createEffect (kind == Kind::delay ? "tapeecho" : "shimmer");
}

void SendBus::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto* set : { &inputs, &work })
        for (auto& b : *set)
            b.assign ((size_t) maxChunk, 0.0f);
    for (auto& e : effects)
        if (e != nullptr)
            e->prepare (sampleRate, maxChunk);
    reset();
}

void SendBus::reset() noexcept
{
    for (auto& e : effects)
        if (e != nullptr)
            e->reset();
    current = -1;
    quietSamples = 0;
    active = false;
}

void SendBus::clear (int n) noexcept
{
    for (auto& b : inputs)
        std::memset (b.data(), 0, sizeof (float) * (size_t) n);
}

void SendBus::setParameters (fx::Effect& effect, int which, const MixSettings& s, double bpm) const noexcept
{
    effect.setTempo (bpm);
    if (kind == Kind::delay && which == 0)
    {
        effect.setParameter (1, (float) (std::clamp (s.delayTime, 0, numDelayTimes - 1) + 1));   // synced
        effect.setParameter (2, 92.0f * std::clamp (s.delayFeedback, 0.0f, 1.0f));
        effect.setParameter (3, 100.0f);
        effect.setParameter (4, 10.0f * std::clamp (s.delayTone, 0.0f, 1.0f));
        effect.setParameter (5, (float) std::clamp (s.delayType, 0, 2));
    }
    else if (kind == Kind::delay)
    {
        const double ms = delayTimeBeats (s.delayTime) * 60000.0 / std::max (20.0, bpm);
        effect.setParameter (0, (float) std::clamp (ms, 50.0, 700.0));
        effect.setParameter (1, 9.0f * std::clamp (s.delayFeedback, 0.0f, 1.0f));
        effect.setParameter (2, 100.0f);
        effect.setParameter (3, 0.0f);   // one head
        effect.setParameter (4, 3.0f);
        effect.setParameter (5, 8.0f * (1.0f - std::clamp (s.delayTone, 0.0f, 1.0f)));
    }
    else if (which == 0)
    {
        effect.setParameter (0, 10.0f * std::clamp (s.reverbDecay, 0.0f, 1.0f));
        effect.setParameter (1, 20.0f);
        effect.setParameter (2, 10.0f * std::clamp (s.reverbTone, 0.0f, 1.0f));
        effect.setParameter (3, 100.0f);
        effect.setParameter (4, (float) std::clamp (s.reverbType, 0, 3));
    }
    else
    {
        effect.setParameter (0, 10.0f * std::clamp (s.reverbDecay, 0.0f, 1.0f));
        effect.setParameter (1, 60.0f);
        effect.setParameter (2, 0.0f);   // an octave up
        effect.setParameter (3, 10.0f * std::clamp (s.reverbTone, 0.0f, 1.0f));
        effect.setParameter (4, 100.0f);
    }
}

void SendBus::process (const MixSettings& s, double bpm, float* mainLeft, float* mainRight, int n) noexcept
{
    const int which = kind == Kind::delay ? (s.delayType == 3 ? 1 : 0) : (s.reverbType == 4 ? 1 : 0);
    auto* effect = effects[(size_t) which].get();
    if (effect == nullptr)
        return;

    const auto silentAt = [this] (int i)
    {
        return std::fpclassify (inputs[0][(size_t) i]) == FP_ZERO && std::fpclassify (inputs[1][(size_t) i]) == FP_ZERO;
    };

    int position = 0;
    while (position < n)
    {
        if (! active || which != current)
        {
            // Wake on the first sample sent (the effect's own settings first, so its smoothing starts there).
            if (! active)
                while (position < n && silentAt (position))
                    ++position;
            if (position >= n)
                return;
            setParameters (*effect, which, s, bpm);
            effect->reset();
            current = which;
            quietSamples = 0;
            active = true;
        }
        else
        {
            setParameters (*effect, which, s, bpm);
        }

        const int count = n - position;
        std::copy (inputs[0].begin() + position, inputs[0].begin() + n, work[0].begin());
        std::copy (inputs[1].begin() + position, inputs[1].begin() + n, work[1].begin());
        float* channels[2] = { work[0].data(), work[1].data() };
        effect->process (channels, 2, count);

        // Add the result up to where the bus falls quiet for a second, if it does.
        int i = 0;
        for (; i < count; ++i)
        {
            const float l = work[0][(size_t) i], r = work[1][(size_t) i];
            if (mainLeft != nullptr)  mainLeft[position + i] += l;
            if (mainRight != nullptr) mainRight[position + i] += r;
            const bool quiet = silentAt (position + i) && std::abs (l) < 1.0e-5f && std::abs (r) < 1.0e-5f;
            quietSamples = quiet ? quietSamples + 1 : 0;
            if (quietSamples > (int) fs)
            {
                active = false;   // rests from the next sample; wakes again (reset) on the next send
                ++i;
                break;
            }
        }
        position += i;
    }
}

//==============================================================================
void Ducker::prepare (double sampleRate) noexcept
{
    fs = sampleRate;
    attack = coefficient (0.002, fs);
    reset();
}

void Ducker::render (float* envelope, int n, float releaseSeconds) noexcept
{
    const float fall = (float) std::exp (-1.0 / std::max (1.0, (double) releaseSeconds * fs));
    for (int i = 0; i < n; ++i)
    {
        if (rising)
        {
            level += (1.05f - level) * attack;
            if (level >= 1.0f)
            {
                level = 1.0f;
                rising = false;
            }
        }
        else
        {
            level *= fall;
            if (level < 1.0e-5f)
                level = 0.0f;
        }
        envelope[i] = level;
    }
}

//==============================================================================
void BusCompressor::prepare (double sampleRate) noexcept
{
    attack = coefficient (0.008, sampleRate);
    release = coefficient (0.15, sampleRate);
    reset();
}

void BusCompressor::process (float* left, float* right, int n, float amount) noexcept
{
    if (amount <= 0.0f || left == nullptr || right == nullptr)
    {
        envelope = 0.0f;
        return;
    }

    amount = std::min (amount, 1.0f);
    const float threshold = -6.0f - 24.0f * amount;               // dB
    const float slope = 1.0f - 1.0f / (1.5f + 4.5f * amount);    // ratio 1.5:1 .. 6:1
    const float makeUp = -0.4f * threshold * slope;               // dB
    for (int i = 0; i < n; ++i)
    {
        const float x = std::max (std::abs (left[i]), std::abs (right[i]));
        envelope += (x - envelope) * (x > envelope ? attack : release);
        const float over = 20.0f * std::log10 (std::max (envelope, 1.0e-9f)) - threshold;
        const float gain = std::pow (10.0f, (makeUp - (over > 0.0f ? over * slope : 0.0f)) / 20.0f);
        left[i] *= gain;
        right[i] *= gain;
    }
}

//==============================================================================
void Limiter::prepare (double sampleRate) noexcept
{
    release = (float) std::exp (-1.0 / (0.08 * sampleRate));
    reset();
}

void Limiter::process (float* left, float* right, int n) noexcept
{
    if (left == nullptr || right == nullptr)
        return;

    for (int i = 0; i < n; ++i)
    {
        const float peak = std::max (std::abs (left[i]), std::abs (right[i]));
        if (peak * gain > ceiling)
        {
            gain = ceiling / peak;
        }
        else if (gain < 1.0f)
        {
            gain = 1.0f - (1.0f - gain) * release;
            if (gain > 0.99999f)
                gain = 1.0f;
            if (peak * gain > ceiling)
                gain = ceiling / peak;
        }
        left[i] *= gain;
        right[i] *= gain;
    }
}

} // namespace oap::groovebox
