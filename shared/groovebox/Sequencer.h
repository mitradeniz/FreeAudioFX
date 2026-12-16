#pragma once

// Rhythmic Acid's sequencer: turns a bank of patterns and the clock into the
// notes of one audio block (plain C++17, no allocation).
//
// Timing works in quarter notes on the clock's timeline. Consecutive blocks
// are joined into one timeline, and every note is given one sample on it by a
// single rule, so it falls into exactly one block whatever the block size
// (even on half samples, as at 44.1 kHz). When the clock jumps (the host
// relocates or loops), notes still sounding are ended and the patterns pick
// up from the new position.
// Pattern changes wait for the next multiple of the playing pattern's change
// length. Probability is decided by a hash of the step's place on the
// timeline, so a pattern plays the same way every time it is rendered.

#include "Pattern.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace oap::groovebox
{
constexpr int maxEventsPerBlock = 512;

/** A note the sequencer starts or ends in a block. */
struct SeqEvent
{
    int sampleOffset = 0;
    int channel = 0;
    int note = 60;
    float velocity = 0.8f;
    bool on = true;
    bool accent = false;
    bool slide = false;                    // this note glides into the next one
    std::uint32_t id = 0;                  // the same on a note's start and end
    std::array<Lock, maxLocks> locks {};   // the step's parameter locks (note-ons only)
};

class Sequencer
{
public:
    Sequencer();

    void prepare (double sampleRate) noexcept;

    /** Plays one block: `running` says whether a clock runs, `startBeat` is its
        position at the block's first sample. Writes the block's events to
        `events` in time order (note-offs before note-ons on the same sample)
        and returns how many there are. With the clock stopped it ends every
        note and switches to `requestedPattern` straight away. */
    int process (const Bank& bank, int requestedPattern, bool running, double startBeat, double bpm,
                 int numSamples, SeqEvent* events, int maxEvents, bool fill = false) noexcept;

    /** Where a moment of the clock falls on a track of the playing pattern, in
        steps from the pattern's start (audio thread, while the clock runs). */
    double stepsAt (const Bank&, int channel, double beat) const noexcept;
    int getPlaying() const noexcept { return playing; }

    // Safe to call from any thread
    int getPlayingPattern() const noexcept  { return playingNow.load (std::memory_order_relaxed); }
    int getQueuedPattern() const noexcept   { return queuedNow.load (std::memory_order_relaxed); }  // -1: none
    int getTrackStep (int channel) const noexcept;                                                // -1: stopped

private:
    struct PendingOff
    {
        int channel = 0, note = 60;
        double beat = 0.0;
        std::uint32_t id = 0;
    };

    struct Block
    {
        double samplesPerBeat = 1.0, originBeat = 0.0;
        std::int64_t originSample = 0, firstSample = 0;
        int numSamples = 0;
        SeqEvent* events = nullptr;
        int maxEvents = 0, count = 0;

        /** The sample a moment on the timeline belongs to (the one rule every block uses). */
        std::int64_t sampleOf (double beat) const noexcept;
        void add (const SeqEvent&) noexcept;
    };

    void playRange (const Pattern&, int patternIndex, double from, double to,
                    std::int64_t fromSample, std::int64_t toSample, Block&) noexcept;
    void endNotes (std::int64_t toSample, Block&) noexcept;
    void endAllNotes (Block&) noexcept;
    void addOff (int channel, int note, double beat, std::uint32_t id) noexcept;

    double sampleRate = 48000.0;
    double lastEnd = 0.0, patternStart = 0.0, lastBpm = 0.0, originBeat = 0.0;
    std::int64_t originSample = 0, nextSample = 0;
    bool hasLast = false, fillNow = false;
    int playing = 0, queued = -1;
    std::uint32_t nextId = 1;

    std::array<PendingOff, 256> offs {};
    int numOffs = 0;

    std::atomic<int> playingNow { 0 }, queuedNow { -1 };
    std::array<std::atomic<int>, maxChannels> trackSteps;
};

} // namespace oap::groovebox
