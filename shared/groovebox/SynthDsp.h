#pragma once

// Small synthesis building blocks for Rhythmic Acid's machines (plain C++17,
// real-time safe): band-limited oscillators, a resonant ladder filter,
// envelopes and noise. The effects' blocks (state variable filter, delay
// line, smoother) come from fx/FxDsp.h.

#include "dsp/TubeStage.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace oap::groovebox::synth
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

inline float noteHz (float note) noexcept       { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }
inline float saturate (float x) noexcept        { return (float) oap::dsp::fastTanh (x); }
inline float flush (float x) noexcept           { return std::abs (x) < 1.0e-20f ? 0.0f : x; }

/** One-pole lag factor: 63 % of the way in `seconds`. */
inline float lagFactor (double seconds, double sampleRate) noexcept
{
    return seconds <= 0.0 ? 0.0f : (float) std::exp (-1.0 / (seconds * sampleRate));
}

/** Exponential decay factor per sample: -60 dB after `seconds`. */
inline float decayFactor (double seconds, double sampleRate) noexcept
{
    return (float) std::exp (std::log (0.001) / std::max (1.0, seconds * sampleRate));
}

//==============================================================================
/** The polynomial correction that takes the aliasing out of a step (PolyBLEP). */
inline float polyBlep (double t, double dt) noexcept
{
    if (t < dt)
    {
        t /= dt;
        return (float) (t + t - t * t - 1.0);
    }
    if (t > 1.0 - dt)
    {
        t = (t - 1.0) / dt;
        return (float) (t * t + t + t + 1.0);
    }
    return 0.0f;
}

/** A band-limited oscillator: saw, square and pulse from one phase. */
struct Osc
{
    double phase = 0.0;

    void advance (double inc) noexcept
    {
        phase += inc;
        if (phase >= 1.0)
            phase -= std::floor (phase);
    }

    float saw (double inc) noexcept
    {
        const float v = (float) (2.0 * phase - 1.0) - polyBlep (phase, inc);
        advance (inc);
        return v;
    }

    float pulse (double inc, double width) noexcept
    {
        width = std::clamp (width, 0.05, 0.95);
        double shifted = phase - width;
        if (shifted < 0.0)
            shifted += 1.0;
        const float v = (phase < width ? 1.0f : -1.0f) + polyBlep (phase, inc) - polyBlep (shifted, inc);
        advance (inc);
        return v;
    }

    /** Saw and square at once (for morphing between them). */
    void sawAndSquare (double inc, float& sawOut, float& squareOut) noexcept
    {
        sawOut = (float) (2.0 * phase - 1.0) - polyBlep (phase, inc);
        double shifted = phase - 0.5;
        if (shifted < 0.0)
            shifted += 1.0;
        squareOut = (phase < 0.5 ? 1.0f : -1.0f) + polyBlep (phase, inc) - polyBlep (shifted, inc);
        advance (inc);
    }

    /** Saw and pulse at once. */
    void sawAndPulse (double inc, double width, float& sawOut, float& pulseOut) noexcept
    {
        width = std::clamp (width, 0.05, 0.95);
        sawOut = (float) (2.0 * phase - 1.0) - polyBlep (phase, inc);
        double shifted = phase - width;
        if (shifted < 0.0)
            shifted += 1.0;
        pulseOut = (phase < width ? 1.0f : -1.0f) + polyBlep (phase, inc) - polyBlep (shifted, inc);
        advance (inc);
    }

    float sine (double inc) noexcept
    {
        const float v = (float) std::sin (kTwoPi * phase);
        advance (inc);
        return v;
    }
};

//==============================================================================
/** Four-pole resonant low-pass ladder (zero-delay feedback, saturating input). */
struct Ladder
{
    float s[4] {};
    float G = 0.0f, k = 0.0f;

    void set (float hz, float resonance, double sampleRate) noexcept
    {
        hz = std::clamp (hz, 10.0f, (float) (0.45 * sampleRate));
        const float g = (float) std::tan (kPi * hz / sampleRate);
        G = g / (1.0f + g);
        k = 4.1f * std::clamp (resonance, 0.0f, 1.0f);
    }

    void reset() noexcept { s[0] = s[1] = s[2] = s[3] = 0.0f; }

    float process (float x) noexcept
    {
        const float b = 1.0f - G;
        const float G2 = G * G, G3 = G2 * G, G4 = G3 * G;
        const float sum = G3 * b * s[0] + G2 * b * s[1] + G * b * s[2] + b * s[3];
        const float y4 = (G4 * x + sum) / (1.0f + k * G4);
        float u = saturate (x - k * y4);
        for (auto& state : s)
        {
            const float v = (u - state) * G;
            const float y = v + state;
            state = flush (y + v);
            u = y;
        }
        return u;
    }
};

//==============================================================================
/** A 2x half-band filter for oversampling: a polyphase IIR (two chains of first-order all-passes, 8
    coefficients, transition band 0.05). Flat to 0.9 of the lower rate's Nyquist frequency, more than
    100 dB down from 1.1 of it on the way down; a delay of only a few samples. One instance either makes
    two samples from one (up) or one from two (down), not both. */
struct HalfBand
{
    static constexpr int order = 8;
    float x[order] {}, y[order] {};

    void reset() noexcept
    {
        for (int k = 0; k < order; ++k)
            x[k] = y[k] = 0.0f;
    }

    void up (float in, float& first, float& second) noexcept
    {
        first = second = in;
        stages (first, second);
    }

    float down (float first, float second) noexcept
    {
        stages (second, first);
        return 0.5f * (first + second);
    }

private:
    void stages (float& a, float& b) noexcept
    {
        static constexpr float c[order] = { 0.0358327884f, 0.1340901419f, 0.2720401434f, 0.4243248713f,
                                            0.5720571972f, 0.7062921421f, 0.8271247620f, 0.9415030942f };
        for (int k = 0; k < order; k += 2)
        {
            const float x0 = x[k], x1 = x[k + 1];
            x[k] = a;
            x[k + 1] = b;
            a = flush ((a - y[k]) * c[k] + x0);
            b = flush ((b - y[k + 1]) * c[k + 1] + x1);
            y[k] = a;
            y[k + 1] = b;
        }
    }
};

//==============================================================================
/** Attack (linear), decay (exponential to the sustain level), sustain, release. */
struct Envelope
{
    enum Stage { idle, attack, decay, sustain, release };

    Stage stage = idle;
    float value = 0.0f;
    float attackStep = 1.0f, decayCoef = 0.0f, sustainLevel = 0.0f, releaseCoef = 0.0f;

    void set (double attackSeconds, double decaySeconds, float sustainValue, double releaseSeconds, double sampleRate) noexcept
    {
        attackStep = attackSeconds <= 0.0005 ? 1.0f : (float) (1.0 / (attackSeconds * sampleRate));
        decayCoef = lagFactor (decaySeconds / 6.9, sampleRate);   // -60 dB of the distance after decaySeconds
        sustainLevel = sustainValue;
        releaseCoef = decayFactor (releaseSeconds, sampleRate);
    }

    void gateOn() noexcept
    {
        if (attackStep >= 1.0f)
        {
            value = 1.0f;
            stage = decay;
        }
        else
        {
            stage = attack;
        }
    }

    void gateOff() noexcept
    {
        if (stage != idle)
            stage = release;
    }

    bool isActive() const noexcept { return stage != idle; }

    float next() noexcept
    {
        switch (stage)
        {
            case attack:
                value += attackStep;
                if (value >= 1.0f) { value = 1.0f; stage = decay; }
                break;
            case decay:
                value = sustainLevel + (value - sustainLevel) * decayCoef;
                if (sustainLevel <= 0.0f && value < 1.0e-5f) { value = 0.0f; stage = idle; }
                else if (sustainLevel > 0.0f && value - sustainLevel < 1.0e-5f) { value = sustainLevel; stage = sustain; }
                break;
            case sustain:
                value = sustainLevel;
                break;
            case release:
                value *= releaseCoef;
                if (value < 1.0e-5f) { value = 0.0f; stage = idle; }
                break;
            case idle:
            default:
                value = 0.0f;
                break;
        }
        return value;
    }
};

//==============================================================================
/** White noise, -1..1 (a fixed sequence, so renders repeat exactly). */
struct Noise
{
    std::uint32_t state = 0x2545f491u;

    float next() noexcept
    {
        state = state * 1664525u + 1013904223u;
        return (float) (state >> 8) * (2.0f / 16777216.0f) - 1.0f;
    }
};

/** A value in -1..1 from two integers (for random LFO steps that repeat exactly). */
inline float hashedRandom (std::int64_t a, std::int64_t b) noexcept
{
    auto x = (std::uint64_t) a * 0x9e3779b97f4a7c15ull ^ ((std::uint64_t) b + 0x632be59bd9b4e019ull);
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    x ^= x >> 31;
    return (float) ((x >> 11) * (1.0 / 9007199254740992.0)) * 2.0f - 1.0f;
}

} // namespace oap::groovebox::synth
