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
void TightLow::prepare (double sampleRate) noexcept
{
    // Butterworth, 4th order: two sections with Q 0.541 and 1.307.
    cut[0].set (cutHz, 0.5412f, sampleRate);
    cut[1].set (cutHz, 1.3066f, sampleRate);
    cut[2].set (cutHz, 0.5412f, sampleRate);
    cut[3].set (cutHz, 1.3066f, sampleRate);
    side[0].set (monoHz, 0.7071f, sampleRate);
    side[1].set (monoHz, 0.7071f, sampleRate);
    midPhase.set (monoHz, 0.7071f, sampleRate);
    restAfter = (int) (0.5 * sampleRate);
    reset();
}

void TightLow::reset() noexcept
{
    for (auto& f : cut)
        f.reset();
    for (auto& f : side)
        f.reset();
    midPhase.reset();
    silentSamples = 0;
    resting = true;
}

void TightLow::process (float* left, float* right, int n) noexcept
{
    if (left == nullptr || right == nullptr)
        return;

    for (int i = 0; i < n; ++i)
    {
        const float l = left[i], r = right[i];
        if (std::fpclassify (l) == FP_ZERO && std::fpclassify (r) == FP_ZERO)
        {
            if (resting)
                continue;   // exactly nothing in, exactly nothing out
            if (++silentSamples >= restAfter)
            {
                reset();
                continue;
            }
        }
        else
        {
            silentSamples = 0;
            resting = false;
        }

        // Linkwitz-Riley: low-pass + high-pass of the side add up to this all-pass, so the middle gets it too.
        float low, band, high;
        midPhase.process (0.5f * (l + r), low, band, high);
        const float mid = low + high - midPhase.getK() * band;
        const float sideHigh = side[1].highpass (side[0].highpass (0.5f * (l - r)));
        left[i] = cut[1].highpass (cut[0].highpass (mid + sideHigh));
        right[i] = cut[3].highpass (cut[2].highpass (mid - sideHigh));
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
        lowest = std::min (lowest, gain);
    }
}

//==============================================================================
const char* stutterDivisionName (int i) noexcept
{
    static constexpr const char* names[numStutterDivisions] = { "1/4", "1/8", "1/16", "1/32" };
    return names[std::clamp (i, 0, numStutterDivisions - 1)];
}

const char* repeatLengthName (int i) noexcept
{
    static constexpr const char* names[numRepeatLengths] = { "Off", "1 Beat", "1/2 Bar", "1 Bar" };
    return names[std::clamp (i, 0, numRepeatLengths - 1)];
}

double repeatLengthBeats (int i) noexcept
{
    static constexpr double beats[numRepeatLengths] = { 0.0, 1.0, 2.0, 4.0 };
    return beats[std::clamp (i, 0, numRepeatLengths - 1)];
}

void PerformFx::prepare (double sampleRate)
{
    fs = sampleRate;
    for (auto& h : history)
        h.assign ((size_t) (historySeconds * fs), 0.0f);
    reset();
}

void PerformFx::reset() noexcept
{
    for (auto& h : history)
        std::fill (h.begin(), h.end(), 0.0f);
    write = 0;
    stuttering = stopping = repeating = false;
    loopPosition = fadeOut = tapeFade = repeatPosition = repeatHeld = repeatFade = 0;
    tapeSpeed = 1.0;
    lowpass = {};
    highpass = {};
    filterNow = buildNow = 0.0f;
}

float PerformFx::read (const std::vector<float>& line, double position) const noexcept
{
    const int size = (int) line.size();
    const double wrapped = std::fmod (position + size, (double) size);
    const int i = (int) wrapped;
    const float t = (float) (wrapped - i);
    return line[(size_t) i] + (line[(size_t) ((i + 1) % size)] - line[(size_t) i]) * t;
}

void PerformFx::process (float* left, float* right, int n, const PerformSettings& p, double samplesPerBeat,
                         bool running, double startBeat) noexcept
{
    if (left == nullptr || right == nullptr || history[0].empty())
        return;

    const int size = (int) history[0].size();
    const bool filtering = std::abs (p.filter) > 0.001f || p.buildUp > 0.001f || std::abs (filterNow) > 0.001f || buildNow > 0.001f;
    const bool timeFx = p.stutter || p.tapeStop || stuttering || stopping || fadeOut > 0 || tapeFade > 0
                        || p.repeat > 0 || repeating || repeatFade > 0;
    if (! filtering && ! timeFx)
    {
        // Keep the history up to date, and nothing else.
        for (int i = 0; i < n; ++i)
        {
            history[0][(size_t) write] = left[i];
            history[1][(size_t) write] = right[i];
            write = (write + 1) % size;
        }
        lowpass = {};
        highpass = {};
        filterNow = buildNow = 0.0f;
        return;
    }

    const int fade = std::max (1, (int) (0.003 * fs));
    const float smooth = 1.0f - (float) std::exp (-1.0 / (0.02 * fs));
    for (int i = 0; i < n; ++i)
    {
        const float inL = left[i], inR = right[i];
        if (! (repeating && repeatHeld > fade))   // (a repeat keeps what it plays: the history stands still)
        {
            history[0][(size_t) write] = inL;
            history[1][(size_t) write] = inR;
        }
        float l = inL, r = inR;

        // Stutter: the first pass plays (and records) live, then the moment repeats.
        if (p.stutter && ! stuttering)
        {
            stuttering = true;
            loopStart = write;
            static constexpr double beats[numStutterDivisions] = { 1.0, 0.5, 0.25, 0.125 };
            loopLength = std::max (fade * 2, (int) std::lround (beats[std::clamp (p.stutterDivision, 0, numStutterDivisions - 1)] * samplesPerBeat));
            loopLength = std::min (loopLength, size / 2);
            loopPosition = 0;
        }
        else if (! p.stutter && stuttering)
        {
            stuttering = false;
            fadeOut = fade;
        }
        if (stuttering && loopPosition >= loopLength)
        {
            const int k = loopPosition % loopLength;
            float sl = history[0][(size_t) ((loopStart + k) % size)], sr = history[1][(size_t) ((loopStart + k) % size)];
            if (k < fade)   // a short crossfade from the loop's end into its start
            {
                const float g = (float) k / (float) fade;
                const int tail = (loopStart + loopLength + k) % size;
                sl = sl * g + history[0][(size_t) tail] * (1.0f - g);
                sr = sr * g + history[1][(size_t) tail] * (1.0f - g);
            }
            l = sl;
            r = sr;
        }
        if (stuttering)
            ++loopPosition;
        else if (fadeOut > 0)
        {
            const float g = (float) fadeOut / (float) fade;
            const int k = loopPosition % loopLength;
            l = l * (1.0f - g) + history[0][(size_t) ((loopStart + k) % size)] * g;
            r = r * (1.0f - g) + history[1][(size_t) ((loopStart + k) % size)] * g;
            --fadeOut;
            ++loopPosition;
        }

        // Repeat: the last whole beat, half bar or bar plays again, at the place in it the clock
        // has reached now (so it stays in time), until the key comes up.
        if (p.repeat > 0 && ! repeating)
        {
            const double beats = repeatLengthBeats (p.repeat);
            repeatLength = std::clamp ((int) std::lround (beats * samplesPerBeat), fade * 2, (size - fade * 4) / 2);
            double phase = 0.0;
            if (running)
            {
                const double at = startBeat + i / samplesPerBeat;
                const double cycle = std::floor (at / beats + 1.0e-9) * beats;
                phase = std::clamp ((at - cycle) * samplesPerBeat, 0.0, (double) (repeatLength - 1));
            }
            const int into = (int) std::lround (phase);
            repeatStart = ((write - into - repeatLength) % size + size) % size;   // the stretch before this one
            repeatPosition = into;
            repeatHeld = 0;
            repeating = true;
        }
        else if (p.repeat <= 0 && repeating)
        {
            repeating = false;
            repeatFade = fade;
        }
        if (repeating || repeatFade > 0)
        {
            const int k = repeatPosition % repeatLength;
            float sl = history[0][(size_t) ((repeatStart + k) % size)], sr = history[1][(size_t) ((repeatStart + k) % size)];
            if (k < fade)   // a short crossfade from the stretch's end into its start
            {
                const float g = (float) k / (float) fade;
                const int tail = (repeatStart + repeatLength + k) % size;
                sl = sl * g + history[0][(size_t) tail] * (1.0f - g);
                sr = sr * g + history[1][(size_t) tail] * (1.0f - g);
            }
            const float g = repeating ? std::min (1.0f, (float) (repeatHeld + 1) / (float) fade) : (float) repeatFade / (float) fade;
            l = l * (1.0f - g) + sl * g;
            r = r * (1.0f - g) + sr * g;
            ++repeatPosition;
            if (repeating)
                ++repeatHeld;
            else
                --repeatFade;
        }

        // Tape stop: a read head that slows to a standstill over a beat.
        if (p.tapeStop && ! stopping)
        {
            stopping = true;
            tapePosition = write;
            tapeSpeed = 1.0;
        }
        else if (! p.tapeStop && stopping)
        {
            stopping = false;
            tapeFade = fade;
        }
        if (stopping)
        {
            l = read (history[0], tapePosition) * (float) std::min (1.0, tapeSpeed * 4.0);
            r = read (history[1], tapePosition) * (float) std::min (1.0, tapeSpeed * 4.0);
            tapePosition += tapeSpeed;
            tapeSpeed = std::max (0.0, tapeSpeed - 1.0 / std::max (1.0, samplesPerBeat));
        }
        else if (tapeFade > 0)
        {
            const float g = 1.0f - (float) tapeFade / (float) fade;
            l *= g;
            r *= g;
            --tapeFade;
        }
        write = (write + 1) % size;

        // The DJ filter and the build-up.
        filterNow += (p.filter - filterNow) * smooth;
        buildNow += (p.buildUp - buildNow) * smooth;
        if (filtering)
        {
            const float q = 0.6f + 6.0f * p.resonance * p.resonance;
            const float k = 1.0f / q;
            const auto stage = [k] (Svf& f, float x, float g, bool high)
            {
                const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
                const float v3 = x - f.ic2;
                const float v1 = a1 * f.ic1 + a2 * v3;
                const float v2 = f.ic2 + a2 * f.ic1 + a3 * v3;
                f.ic1 = 2.0f * v1 - f.ic1;
                f.ic2 = 2.0f * v2 - f.ic2;
                return high ? x - k * v1 - v2 : v2;
            };
            const auto gainFor = [this] (float hz) { return (float) std::tan (3.141592653589793 * std::min (hz, (float) (0.45 * fs)) / fs); };
            if (filterNow < -0.001f)
            {
                const float g = gainFor (20000.0f * std::pow (0.01f, -filterNow));
                l = stage (lowpass[0], l, g, false);
                r = stage (lowpass[1], r, g, false);
            }
            const float highHz = std::max (filterNow > 0.001f ? 20.0f * std::pow (200.0f, filterNow) : 0.0f,
                                           buildNow > 0.001f ? 20.0f * std::pow (100.0f, buildNow) : 0.0f);
            if (highHz > 0.0f)
            {
                const float g = gainFor (highHz);
                l = stage (highpass[0], l, g, true);
                r = stage (highpass[1], r, g, true);
            }
            if (buildNow > 0.001f)
            {
                noise = noise * 1664525u + 1013904223u;
                const float white = ((float) (noise >> 9) / 4194304.0f - 1.0f) * 0.12f * buildNow * buildNow;
                l += white;
                r += white;
            }
        }
        left[i] = l;
        right[i] = r;
    }
}

} // namespace oap::groovebox
