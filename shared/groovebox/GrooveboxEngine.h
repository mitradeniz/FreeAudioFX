#pragma once

// The sound engine of Rhythmic Acid, the collection's groovebox (plain C++17,
// no JUCE, nothing allocated while audio runs).
//
// It owns:
//   - 12 channels (v1 uses the first 8; the layout of parameters and outputs is
//     fixed for 12 from the start, so projects never lose their routing),
//   - a clock that follows the host's transport, or runs on its own when there
//     is none (the standalone app, or a stopped host),
//   - the sequencer, which plays the patterns of a bank (see Sequencer.h),
//   - MIDI notes played through the default key zones of the key map,
//   - one stereo output per channel, with a fallback to the main mix,
//   - the level of the sidechain input (the input funny mode will listen to).
// Test tones stand in for the real machines, which come in phase 2.

#include "Channels.h"
#include "Pattern.h"
#include "Sequencer.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace oap::groovebox
{
constexpr int maxTriggersPerBlock = 64;
constexpr int maxNotesPerBlock = 256;

//==============================================================================
struct ChannelSettings
{
    std::array<float, numParams> params {};   // normalised, see Channels.h
    bool mute = false;
    bool ownOutput = false;                   // false: main mix; true: the channel's own output

    ChannelSettings() { for (int p = 0; p < numParams; ++p) params[(std::size_t) p] = defaultValue (p); }
};

struct Settings
{
    std::array<ChannelSettings, maxChannels> channels {};
    float master = 1.0f;       // linear, applies to every output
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
        `bank` is what the sequencer plays (nullptr: nothing), `requestedPattern`
        the pattern it should play. `notes` must be sorted by sampleOffset. The
        sidechain is read before any output is written, so its buffers may be
        the same as the outputs'. */
    void process (const Settings&, const Timing&, const Bank* bank, int requestedPattern,
                  const Note* notes, int numNotes, const Outputs& out, int numSamples,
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

    bool isClockRunning() const noexcept    { return clockRunning.load (std::memory_order_relaxed); }
    bool isOwnClockRunning() const noexcept { return ownClockRunning.load (std::memory_order_relaxed); }

    /** Clock position at the start of the last block, in quarter notes. */
    double getBeat() const noexcept { return beat.load (std::memory_order_relaxed); }

    int getPlayingPattern() const noexcept       { return sequencer.getPlayingPattern(); }
    int getQueuedPattern() const noexcept        { return sequencer.getQueuedPattern(); }
    int getTrackStep (int channel) const noexcept { return sequencer.getTrackStep (channel); }

private:
    struct Voice
    {
        double phase = 0.0, phase2 = 0.0;
        double freq = 0.0, freqDelta = 0.0, glide = 1.0;   // freq + freqDelta, freqDelta *= glide
        float env = 0.0f, attackStep = 0.0f, decay = 0.0f, release = 0.0f;
        float level = 0.0f, noise = 0.0f, tone = 1.0f, buzz = 0.0f, detune = 0.0f;
        bool attacking = false, released = false, active = false, brightNoise = false;
        int pitch = 60;
        std::uint32_t noteId = 0;     // the sequencer note playing (0: a MIDI note)
        std::uint32_t seed = 22222u;
        float lastNoise = 0.0f;
    };

    float param (const Settings&, int channel, int p) const noexcept;
    void startVoice (const Settings&, int channel, int pitch, float velocity, bool accent) noexcept;
    void addTrigger (int offset, int channel, int note, float velocity, bool fromSequencer) noexcept;
    void render (const Settings&, const Outputs&, int start, int end) noexcept;

    double sampleRate = 48000.0;
    std::array<Voice, maxChannels> voices {};
    std::array<std::array<Lock, maxLocks>, maxChannels> locks {};   // locks of the note each channel plays
    std::array<Trigger, maxTriggersPerBlock> triggers {};
    int numTriggers = 0;
    double ownBeat = 0.0;

    Sequencer sequencer;
    std::array<SeqEvent, maxEventsPerBlock> events {};

    std::array<std::atomic<std::uint32_t>, maxChannels> triggerCounts;
    std::atomic<float> sidechainPeak { 0.0f };
    std::atomic<double> beat { 0.0 };
    std::atomic<bool> clockRunning { false }, ownClockRunning { false };
};

} // namespace oap::groovebox
