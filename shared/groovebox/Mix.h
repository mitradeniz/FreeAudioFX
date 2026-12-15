#pragma once

// Rhythmic Acid's mix (plain C++17, nothing allocated after prepare()): the
// delay and reverb sends, built on the collection's own effects, the kick's
// sidechain ducking, and the main mix's glue compressor and limiter.

#include "fx/Effect.h"

#include <array>
#include <memory>
#include <vector>

namespace oap::groovebox
{
/** The engine works in pieces of at most this many samples. */
constexpr int maxChunk = 512;

constexpr int numDelayTypes = 4;    // Digital, Analog, Ping-Pong, Tape
constexpr int numDelayTimes = 7;    // 1/2 ... 1/16
constexpr int numReverbTypes = 5;   // Room, Hall, Plate, Spring, Shimmer

const char* delayTypeName (int index) noexcept;
const char* delayTimeName (int index) noexcept;
double delayTimeBeats (int index) noexcept;
const char* reverbTypeName (int index) noexcept;

/** Settings of the mix as a whole, in real units. */
struct MixSettings
{
    int delayType = 2;            // ping-pong
    int delayTime = 4;            // a dotted eighth
    float delayFeedback = 0.4f;   // 0 .. 1
    float delayTone = 0.6f;       // 0 (dark) .. 1 (bright)
    int reverbType = 1;           // hall
    float reverbDecay = 0.6f;     // 0 .. 1
    float reverbTone = 0.6f;
    float duckRelease = 0.18f;    // seconds the ducking takes to come back
    float compressor = 0.0f;      // 0: off .. 1: heavy
    bool limiter = true;          // keeps the main mix below -0.2 dBFS
    float inputLevel = 0.0f;      // linear: how loud the sidechain input plays in the main mix (0: not at all)
    float inputPan = 0.0f;        // -1 .. +1
    float inputDelay = 0.0f;      // sends of the input (before its level, so it can be sent alone)
    float inputReverb = 0.0f;
    float inputDuck = 0.0f;       // how far the kick pushes the input down
};

//==============================================================================
/** A send effect: what the channels send is collected in its input, processed
    100 % wet and added to the main mix. It rests (costing nothing, adding
    exactly nothing) once its input and its tail have been silent for a second,
    and wakes on the first sample sent to it. Both moments are found sample by
    sample, so the result does not depend on how the audio was cut into blocks. */
class SendBus
{
public:
    enum class Kind { delay, reverb };

    explicit SendBus (Kind);

    void prepare (double sampleRate);
    void reset() noexcept;

    float* input (int side) noexcept { return inputs[(size_t) side].data(); }
    void clear (int numSamples) noexcept;

    /** Processes what was collected and adds the result to the main mix. */
    void process (const MixSettings&, double bpm, float* mainLeft, float* mainRight, int numSamples) noexcept;

    bool isActive() const noexcept { return active; }

private:
    void setParameters (fx::Effect&, int which, const MixSettings&, double bpm) const noexcept;

    Kind kind;
    std::array<std::unique_ptr<fx::Effect>, 2> effects;   // delay: Delay and Tape Echo; reverb: Reverb and Shimmer
    std::array<std::vector<float>, 2> inputs, work;
    double fs = 48000.0;
    int current = -1, quietSamples = 0;
    bool active = false;
};

//==============================================================================
/** The kick's sidechain envelope: rises in 2 ms on every kick, then falls back. */
class Ducker
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept { level = 0.0f; rising = false; }
    void trigger() noexcept { rising = true; }
    void render (float* envelope, int numSamples, float releaseSeconds) noexcept;

private:
    double fs = 48000.0;
    float level = 0.0f, attack = 0.01f;
    bool rising = false;
};

/** A glue compressor for the main mix (one knob); exactly transparent at 0. */
class BusCompressor
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept { envelope = 0.0f; }
    void process (float* left, float* right, int numSamples, float amount) noexcept;

private:
    float envelope = 0.0f, attack = 0.0f, release = 0.0f;
};

/** A peak limiter without look-ahead (no latency); exactly transparent below its ceiling. */
class Limiter
{
public:
    static constexpr float ceiling = 0.977f;   // -0.2 dBFS

    void prepare (double sampleRate) noexcept;
    void reset() noexcept { gain = 1.0f; }
    void process (float* left, float* right, int numSamples) noexcept;

private:
    float gain = 1.0f, release = 0.0f;
};

} // namespace oap::groovebox
