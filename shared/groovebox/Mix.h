#pragma once

// Rhythmic Acid's mix (plain C++17, nothing allocated after prepare()): the
// delay and reverb sends, built on the collection's own effects, the kick's
// sidechain ducking, and the main mix's glue compressor and limiter.

#include "fx/Effect.h"
#include "fx/FxDsp.h"

#include <algorithm>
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
    bool limiter = true;          // keeps the main mix below its ceiling
    float ceiling = 0.977f;       // the limiter's ceiling (linear: 0.977 = -0.2 dBFS)
    bool tightLow = false;        // the main mix's lows: nothing below 28 Hz, one bass in the middle below 110 Hz (the plugin turns it on)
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

/** Tidies the lows of the main mix for a big sound system: cuts what is
    below 28 Hz (rumble the speakers can't play but still has to push, 24 dB
    an octave) and makes everything below 110 Hz mono, so the bass hits the
    middle of the room in one piece. Once its input has been exactly silent for
    half a second it rests and adds exactly nothing (found sample by sample,
    so it does not depend on how the audio was cut into blocks). */
class TightLow
{
public:
    static constexpr float cutHz = 28.0f, monoHz = 110.0f;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void process (float* left, float* right, int numSamples) noexcept;

private:
    std::array<fx::Svf, 4> cut;     // two 4th-order Butterworth high-passes (left: 0, 1; right: 2, 3)
    std::array<fx::Svf, 2> side;    // a Linkwitz-Riley (4th order) high-pass on the side (left - right) ...
    fx::Svf midPhase;               // ... and the all-pass it adds up to on the middle, so the stereo above stays as it was
    int silentSamples = 0, restAfter = 24000;
    bool resting = true;
};

/** A peak limiter without look-ahead (no latency); exactly transparent below its ceiling. */
class Limiter
{
public:
    static constexpr float defaultCeiling = 0.977f;   // -0.2 dBFS

    void prepare (double sampleRate) noexcept;
    void reset() noexcept { gain = 1.0f; lowest = 1.0f; }
    /** The highest level it lets through (linear, 0.1 .. 1). */
    void setCeiling (float linear) noexcept { ceiling = std::clamp (linear, 0.1f, 1.0f); }
    float getCeiling() const noexcept       { return ceiling; }
    void process (float* left, float* right, int numSamples) noexcept;
    /** The lowest gain it used since the last call (1: it did nothing). */
    float takeLowestGain() noexcept         { const float g = lowest; lowest = 1.0f; return g; }

private:
    float gain = 1.0f, release = 0.0f, ceiling = defaultCeiling, lowest = 1.0f;
};

//==============================================================================
/** Live performance effects on the main mix. */
struct PerformSettings
{
    float filter = 0.0f;       // -1 (low-pass down to 200 Hz) .. 0 (off) .. +1 (high-pass up to 4 kHz)
    float resonance = 0.3f;    // 0 .. 1
    float fxThrow = 0.0f;      // every channel on the main mix also sends this much to the delay and the reverb
    bool stutter = false;      // repeats the last moment while held
    int stutterDivision = 2;   // 1/4, 1/8, 1/16, 1/32 of a note
    bool tapeStop = false;     // slows the mix down to a stop over a beat while held
    float buildUp = 0.0f;      // 0 .. 1: a rising high-pass and noise
    int repeat = 0;            // while held: 0 off, else the last beat (1), half bar (2) or bar (3) repeats, in time
};

constexpr int numStutterDivisions = 4;
const char* stutterDivisionName (int index) noexcept;
constexpr int numRepeatLengths = 4;   // off, 1 beat, 1/2 bar, 1 bar
const char* repeatLengthName (int index) noexcept;
double repeatLengthBeats (int index) noexcept;

class PerformFx
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    /** Exactly transparent with everything off. `startBeat` is the clock's position at the first
        sample while `running` (the repeat keeps to the bars with it). */
    void process (float* left, float* right, int numSamples, const PerformSettings&, double samplesPerBeat,
                  bool running = false, double startBeat = 0.0) noexcept;

    static constexpr double historySeconds = 10.0;

private:
    float read (const std::vector<float>& line, double position) const noexcept;

    double fs = 48000.0;
    std::array<std::vector<float>, 2> history;   // the last few seconds of the mix
    int write = 0;
    // Stutter
    bool stuttering = false;
    int loopStart = 0, loopLength = 1, loopPosition = 0, fadeOut = 0;
    // Repeat: the last whole stretch of the clock (beat, half bar, bar), played in time
    bool repeating = false;
    int repeatStart = 0, repeatLength = 1, repeatPosition = 0, repeatHeld = 0, repeatFade = 0;
    // Tape stop
    bool stopping = false;
    double tapePosition = 0.0, tapeSpeed = 1.0;
    int tapeFade = 0;
    // Filter
    struct Svf { float ic1 = 0.0f, ic2 = 0.0f; };
    std::array<Svf, 2> lowpass {}, highpass {};
    float filterNow = 0.0f, buildNow = 0.0f;
    std::uint32_t noise = 12345u;
};

} // namespace oap::groovebox
