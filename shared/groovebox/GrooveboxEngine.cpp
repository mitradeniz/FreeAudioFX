#include "GrooveboxEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oap::groovebox
{
namespace
{
constexpr double kTwoPi = 6.283185307179586;
constexpr double kStep = 4.0 / (double) stepsPerBar; // quarter notes per step

/** How each role sounds in phase 0: simple test tones, one per channel. */
struct ToneShape
{
    double startHz;      // 0: the note's pitch
    double glideFromHz;  // the pitch falls from here to startHz (0 = no fall)
    double glideSeconds;
    float tone, noise, buzz, detune;
    bool brightNoise;
    float attackSeconds, decaySeconds, gain;
};

ToneShape shapeOf (Role role) noexcept
{
    switch (role)
    {
        case Role::kick:    return { 48.0, 160.0, 0.030, 1.00f, 0.00f, 0.0f, 0.0f, false, 0.000f, 0.28f, 0.90f };
        case Role::snare:   return { 190.0, 250.0, 0.020, 0.45f, 0.55f, 0.0f, 0.0f, false, 0.000f, 0.16f, 0.60f };
        case Role::hats:    return { 0.0, 0.0, 0.0, 0.00f, 1.00f, 0.0f, 0.0f, true, 0.000f, 0.05f, 0.35f };
        case Role::perc:    return { 620.0, 920.0, 0.015, 1.00f, 0.00f, 0.0f, 0.0f, false, 0.000f, 0.09f, 0.50f };
        case Role::acid:    return { 0.0, 0.0, 0.0, 1.00f, 0.00f, 0.6f, 0.0f, false, 0.000f, 0.32f, 0.35f };
        case Role::bass:    return { 0.0, 0.0, 0.0, 1.00f, 0.00f, 0.0f, 0.0f, false, 0.000f, 0.50f, 0.50f };
        case Role::pad:     return { 0.0, 0.0, 0.0, 1.00f, 0.00f, 0.0f, 0.8f, false, 0.040f, 1.40f, 0.25f };
        case Role::sampler: return { 0.0, 0.0, 0.0, 1.00f, 0.00f, 0.3f, 0.0f, false, 0.000f, 0.22f, 0.40f };
        case Role::reserved: break;
    }
    return { 0.0, 0.0, 0.0, 0.0f, 0.0f, 0.0f, 0.0f, false, 0.0f, 0.1f, 0.0f };
}

bool isPitched (Role role) noexcept
{
    return role == Role::acid || role == Role::bass || role == Role::pad || role == Role::sampler;
}

float decayFactor (double seconds, double sampleRate) noexcept
{
    // -60 dB after `seconds`
    return (float) std::exp (std::log (0.001) / std::max (1.0, seconds * sampleRate));
}

double pitchToHz (int pitch) noexcept
{
    return 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
}
} // namespace

//==============================================================================
Role roleOf (int channel) noexcept
{
    static constexpr Role roles[] = { Role::kick, Role::snare, Role::hats, Role::perc,
                                      Role::acid, Role::bass, Role::pad, Role::sampler };
    return channel >= 0 && channel < activeChannels ? roles[channel] : Role::reserved;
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

Target noteTarget (int note, float velocity) noexcept
{
    Target t;
    t.pitch = note;

    if (note >= 36 && note <= 47) // C1-B1: drums on fixed keys
    {
        switch (note)
        {
            case 36: t.channel = 0; break;
            case 38: t.channel = 1; break;
            case 42: t.channel = 2; break;
            case 45: t.channel = 3; break;
            default: break;
        }
    }
    else if (note >= 48 && note <= 59) // C2-B2
    {
        t.channel = 5;
    }
    else if (note >= 60 && note <= 83) // C3-B4, with the pad on hard hits
    {
        t.channel = 4;
        if (velocity > 90.0f / 127.0f)
            t.layer = 6;
    }
    else if (note >= 84 && note <= 96) // C5-C6
    {
        t.channel = 7;
    }

    return t;
}

//==============================================================================
Engine::Engine()
{
    for (auto& count : triggerCounts)
        count.store (0);
}

void Engine::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    reset();
}

void Engine::reset() noexcept
{
    for (auto& v : voices)
        v = Voice {};

    numTriggers = 0;
    lastStep = std::numeric_limits<std::int64_t>::min();
    ownBeat = 0.0;
    clockRunning = false;
    ownClockRunning = false;
}

std::uint32_t Engine::getTriggerCount (int channel) const noexcept
{
    return channel >= 0 && channel < maxChannels ? triggerCounts[(size_t) channel].load (std::memory_order_relaxed) : 0u;
}

void Engine::startVoice (int channel, int pitch, float velocity) noexcept
{
    const auto role = roleOf (channel);
    if (role == Role::reserved)
        return;

    const auto shape = shapeOf (role);
    auto& v = voices[(size_t) channel];
    const auto seed = v.seed;

    v = Voice {};
    v.seed = seed;
    v.pitch = pitch;
    v.active = true;

    const double base = shape.startHz > 0.0 ? shape.startHz : pitchToHz (pitch);
    v.freq = base;
    if (shape.glideFromHz > 0.0)
    {
        v.freqDelta = shape.glideFromHz - base;
        v.glide = std::exp (-1.0 / (shape.glideSeconds * sampleRate));
    }

    v.tone = shape.tone;
    v.noise = shape.noise;
    v.buzz = shape.buzz;
    v.detune = shape.detune;
    v.brightNoise = shape.brightNoise;
    v.level = shape.gain * std::clamp (velocity, 0.0f, 1.0f);
    v.decay = decayFactor (shape.decaySeconds, sampleRate);
    v.release = decayFactor (0.06, sampleRate);

    if (shape.attackSeconds > 0.0f)
    {
        v.env = 0.0f;
        v.attacking = true;
        v.attackStep = (float) (1.0 / std::max (1.0, (double) shape.attackSeconds * sampleRate));
    }
    else
    {
        v.env = 1.0f;
    }
}

void Engine::addTrigger (int offset, int channel, int note, float velocity, bool fromSequencer) noexcept
{
    if (numTriggers < maxTriggersPerBlock)
        triggers[(size_t) numTriggers++] = { offset, channel, note, velocity, fromSequencer };

    triggerCounts[(size_t) channel].fetch_add (1, std::memory_order_relaxed);
}

void Engine::render (const Settings& settings, const Outputs& out, int start, int end) noexcept
{
    if (end <= start)
        return;

    const double invRate = 1.0 / sampleRate;

    for (int c = 0; c < activeChannels; ++c)
    {
        auto& v = voices[(size_t) c];
        if (! v.active)
            continue;

        const auto& ch = settings.channels[(size_t) c];
        const bool own = ch.ownOutput && out.left[(size_t) c] != nullptr && out.right[(size_t) c] != nullptr;
        float* dl = own ? out.left[(size_t) c] : out.mainLeft;
        float* dr = own ? out.right[(size_t) c] : out.mainRight;

        const float angle = (std::clamp (ch.pan, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
        const float g = ch.mute ? 0.0f : ch.gain * settings.master;
        const float gl = g * std::cos (angle) * 1.41421356f; // constant power, unity in the centre
        const float gr = g * std::sin (angle) * 1.41421356f;

        for (int i = start; i < end && v.active; ++i)
        {
            float s = 0.0f;

            if (v.tone > 0.0f)
            {
                const double p = kTwoPi * v.phase;
                s += v.tone * (float) std::sin (p);
                if (v.buzz > 0.0f)
                    s += v.buzz * (0.5f * (float) std::sin (2.0 * p) + 0.33f * (float) std::sin (3.0 * p));
            }

            if (v.detune > 0.0f)
                s += v.detune * (float) std::sin (kTwoPi * v.phase2);

            if (v.noise > 0.0f)
            {
                v.seed = v.seed * 1664525u + 1013904223u;
                const float white = (float) (v.seed >> 8) * (2.0f / 16777216.0f) - 1.0f;
                s += v.noise * (v.brightNoise ? 0.5f * (white - v.lastNoise) : white);
                v.lastNoise = white;
            }

            const double f = v.freq + v.freqDelta;
            v.freqDelta *= v.glide;
            v.phase += f * invRate;
            v.phase -= std::floor (v.phase);
            if (v.detune > 0.0f)
            {
                v.phase2 += f * 1.006 * invRate;
                v.phase2 -= std::floor (v.phase2);
            }

            if (v.attacking)
            {
                v.env += v.attackStep;
                if (v.env >= 1.0f)
                {
                    v.env = 1.0f;
                    v.attacking = false;
                }
            }
            else
            {
                v.env *= v.released ? v.release : v.decay;
                if (v.env < 1.0e-4f)
                    v.active = false;
            }

            const float y = s * v.env * v.level;
            if (dl != nullptr) dl[i] += y * gl;
            if (dr != nullptr) dr[i] += y * gr;
        }
    }
}

//==============================================================================
void Engine::process (const Settings& settings, const Timing& timing, const Note* notes, int numNotes,
                      const Outputs& out, int numSamples, const float* const* sidechain, int sidechainChannels) noexcept
{
    numTriggers = 0;
    if (numSamples <= 0)
        return;

    // 1. The sidechain, before anything is written (its buffers may be the outputs').
    if (sidechain != nullptr)
    {
        float peak = 0.0f;
        for (int c = 0; c < sidechainChannels; ++c)
            if (const float* x = sidechain[c])
                for (int i = 0; i < numSamples; ++i)
                    peak = std::max (peak, std::abs (x[i]));

        float previous = sidechainPeak.load (std::memory_order_relaxed);
        while (peak > previous && ! sidechainPeak.compare_exchange_weak (previous, peak, std::memory_order_relaxed))
        {
        }
    }

    // 2. Clear every output.
    const auto clear = [numSamples] (float* p) { if (p != nullptr) std::memset (p, 0, sizeof (float) * (size_t) numSamples); };
    clear (out.mainLeft);
    clear (out.mainRight);
    for (int c = 0; c < maxChannels; ++c)
    {
        clear (out.left[(size_t) c]);
        clear (out.right[(size_t) c]);
    }

    // 3. The clock: the host's while its transport runs, else the own one if asked for.
    bool running = false, own = false;
    double bpm = 120.0, start = 0.0;

    if (timing.hostPlaying)
    {
        running = true;
        bpm = timing.bpm;
        start = timing.hostBeat;
        ownBeat = 0.0;
    }
    else if (settings.ownClock)
    {
        running = own = true;
        bpm = settings.ownTempo;
        start = ownBeat;
    }
    else
    {
        ownBeat = 0.0;
    }

    bpm = std::clamp (bpm, 20.0, 999.0);
    const double samplesPerBeat = sampleRate * 60.0 / bpm;
    const double end = start + numSamples / samplesPerBeat;

    clockRunning.store (running, std::memory_order_relaxed);
    ownClockRunning.store (own, std::memory_order_relaxed);
    if (running)
        beat.store (start, std::memory_order_relaxed);
    else
        lastStep = std::numeric_limits<std::int64_t>::min();

    // 4. The steps that start in this block.
    struct StepHit { int offset, channel; };
    std::array<StepHit, maxTriggersPerBlock> steps {};
    int numSteps = 0;

    if (running)
    {
        for (auto k = (std::int64_t) std::ceil (start / kStep - 1.0e-9); (double) k * kStep < end; ++k)
        {
            if (k == lastStep)
                continue;

            const auto offset = (int) std::llround (((double) k * kStep - start) * samplesPerBeat);
            if (offset >= numSamples)
                break; // falls into the next block

            lastStep = k;
            const int step = (int) (((k % stepsPerBar) + stepsPerBar) % stepsPerBar);

            if (settings.testPattern && step % 2 == 0 && numSteps < maxTriggersPerBlock)
                steps[(size_t) numSteps++] = { std::max (0, offset), step / 2 };
        }
    }

    if (own)
        ownBeat = end;

    // 5. Play the steps and the notes in time order, rendering the audio in between.
    int position = 0, si = 0, ni = 0;
    while (si < numSteps || ni < numNotes)
    {
        const bool takeStep = ni >= numNotes
                           || (si < numSteps && steps[(size_t) si].offset <= std::clamp (notes[ni].sampleOffset, 0, numSamples - 1));
        const int offset = takeStep ? steps[(size_t) si].offset : std::clamp (notes[ni].sampleOffset, 0, numSamples - 1);

        render (settings, out, position, offset);
        position = std::max (position, offset);

        if (takeStep)
        {
            const int c = steps[(size_t) si++].channel;
            const int note = defaultNote (c);
            startVoice (c, note, 0.8f);
            if (! settings.channels[(size_t) c].mute)
                addTrigger (offset, c, note, 0.8f, true);
        }
        else
        {
            const auto& n = notes[ni++];
            const auto target = noteTarget (n.number, n.velocity);

            for (const int c : { target.channel, target.layer })
            {
                if (c < 0)
                    continue;

                if (n.on && n.velocity > 0.0f)
                {
                    startVoice (c, target.pitch, n.velocity);
                    if (! settings.channels[(size_t) c].mute)
                        addTrigger (offset, c, n.number, n.velocity, false);
                }
                else if (isPitched (roleOf (c)) && voices[(size_t) c].pitch == target.pitch)
                {
                    voices[(size_t) c].released = true;
                }
            }
        }
    }

    render (settings, out, position, numSamples);
}

} // namespace oap::groovebox
