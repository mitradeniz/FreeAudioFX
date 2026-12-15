#pragma once

// The sound engine of Rhythmic Acid, the collection's groovebox (plain C++17,
// no JUCE, nothing allocated while audio runs).
//
// Phase 0 builds the frame the later machines plug into:
//   - 12 channels (v1 uses the first 8; the layout of parameters and outputs is
//     fixed for 12 from the start, so projects never lose their routing),
//   - a clock that follows the host's transport, or runs on its own when there
//     is none (the standalone app, or a stopped host),
//   - a test pattern that gives every channel its own step, so each output can
//     be told apart in a DAW,
//   - MIDI notes played through the default key zones of the key map,
//   - one stereo output per channel, with a fallback to the main mix,
//   - the level of the sidechain input (the input funny mode will listen to).
// The test tones stand in for the real machines, which come in phase 2.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace oap::groovebox
{
constexpr int maxChannels = 12;    // channels the layout is fixed for
constexpr int activeChannels = 8;  // channels v1 uses
constexpr int stepsPerBar = 16;
constexpr int maxTriggersPerBlock = 64;
constexpr int maxNotesPerBlock = 256;

/** What a channel is for. Channels 9-12 are reserved for later machines. */
enum class Role { kick, snare, hats, perc, acid, bass, pad, sampler, reserved };

Role roleOf (int channel) noexcept;

/** Short upper-case name of a channel: "KICK" ... "SAMPLER", then "CH 9" ... "CH 12". */
const char* channelName (int channel) noexcept;

/** The note a channel plays in the test pattern (also its MIDI out note). */
int defaultNote (int channel) noexcept;

//==============================================================================
struct ChannelSettings
{
    float gain = 1.0f;        // linear
    float pan = 0.0f;         // -1 = left, +1 = right
    bool mute = false;
    bool ownOutput = false;   // false: main mix; true: the channel's own output
};

struct Settings
{
    std::array<ChannelSettings, maxChannels> channels {};
    float master = 1.0f;       // linear, applies to every output
    bool testPattern = true;   // each channel plays on its own step of the bar
    bool ownClock = false;     // run the own clock while the host's transport is not running
    double ownTempo = 120.0;   // BPM of the own clock
};

/** The host's transport for one block. */
struct Timing
{
    bool hostPlaying = false;  // transport running and its position known
    double hostBeat = 0.0;     // position in quarter notes at the first sample of the block
    double bpm = 120.0;        // the host's tempo
};

/** A MIDI note, `sampleOffset` within the block. */
struct Note
{
    int sampleOffset = 0;
    int number = 60;
    float velocity = 0.8f;     // 0..1
    bool on = true;
};

/** A sound the engine started in the last block. */
struct Trigger
{
    int sampleOffset = 0;
    int channel = 0;
    int note = 60;
    float velocity = 0.8f;
    bool fromSequencer = false;  // false: started by a MIDI note
};

/** Where a block goes: the main mix, and one stereo pair per channel. A channel
    whose pair is missing (nullptr) goes to the main mix, whatever its setting. */
struct Outputs
{
    float* mainLeft = nullptr;
    float* mainRight = nullptr;
    std::array<float*, maxChannels> left {}, right {};
};

/** Which channel a MIDI note plays with the key map's default zones, and at what pitch. */
struct Target
{
    int channel = -1;   // -1: the note does nothing
    int pitch = 60;
    int layer = -1;     // a second channel that plays too, or -1
};

Target noteTarget (int note, float velocity) noexcept;

//==============================================================================
class Engine
{
public:
    Engine();

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Renders one block. Every output in `out` is written (not added to).
        `notes` must be sorted by sampleOffset. The sidechain is read before any
        output is written, so its buffers may be the same as the outputs'. */
    void process (const Settings&, const Timing&, const Note* notes, int numNotes,
                  const Outputs& out, int numSamples,
                  const float* const* sidechain = nullptr, int sidechainChannels = 0) noexcept;

    /** The sounds started in the last block (unmuted channels only), in time order. */
    int getNumTriggers() const noexcept                 { return numTriggers; }
    const Trigger& getTrigger (int index) const noexcept { return triggers[(std::size_t) index]; }

    //==============================================================================
    // Safe to call from any thread

    /** Counts up every time the channel starts a sound (while unmuted). */
    std::uint32_t getTriggerCount (int channel) const noexcept;

    /** Highest sidechain level since the last call (linear). */
    float takeSidechainPeak() noexcept { return sidechainPeak.exchange (0.0f); }

    /** True while the clock runs (the host's or the own one). */
    bool isClockRunning() const noexcept { return clockRunning.load (std::memory_order_relaxed); }

    /** True while the own clock is the one running. */
    bool isOwnClockRunning() const noexcept { return ownClockRunning.load (std::memory_order_relaxed); }

    /** Clock position at the start of the last block, in quarter notes. */
    double getBeat() const noexcept { return beat.load (std::memory_order_relaxed); }

private:
    struct Voice
    {
        double phase = 0.0, phase2 = 0.0;
        double freq = 0.0, freqDelta = 0.0, glide = 1.0;   // freq + freqDelta, freqDelta *= glide
        float env = 0.0f, attackStep = 0.0f, decay = 0.0f, release = 0.0f;
        float level = 0.0f, noise = 0.0f, tone = 1.0f, buzz = 0.0f, detune = 0.0f;
        bool attacking = false, released = false, active = false, brightNoise = false;
        int pitch = 60;
        std::uint32_t seed = 22222u;
        float lastNoise = 0.0f;
    };

    void startVoice (int channel, int pitch, float velocity) noexcept;
    void addTrigger (int offset, int channel, int note, float velocity, bool fromSequencer) noexcept;
    void render (const Settings&, const Outputs&, int start, int end) noexcept;

    double sampleRate = 48000.0;
    std::array<Voice, maxChannels> voices {};
    std::array<Trigger, maxTriggersPerBlock> triggers {};
    int numTriggers = 0;

    std::int64_t lastStep = std::numeric_limits<std::int64_t>::min();
    double ownBeat = 0.0;

    std::array<std::atomic<std::uint32_t>, maxChannels> triggerCounts;
    std::atomic<float> sidechainPeak { 0.0f };
    std::atomic<double> beat { 0.0 };
    std::atomic<bool> clockRunning { false }, ownClockRunning { false };
};

} // namespace oap::groovebox
