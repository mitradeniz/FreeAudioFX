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
//
// Each channel plays the playing pattern's track unless the session grid
// launched a clip on it (another pattern's track, counted from where it was
// launched) or stopped it; launches wait for the same boundary as pattern
// changes. In arrangement mode each channel plays what the bank's
// arrangement has in the current bar instead (unless the arrangement is
// empty). The arrangement keeps its own position: it starts at its marker
// on the bar the clock starts in, goes bar by bar to its end and on from
// the marker; a jump (a click on its bars) moves it on the next bar line.

#include "Pattern.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace oap::groovebox
{
constexpr int maxEventsPerBlock = 512;

/** What a channel is asked to play: the playing pattern's track (follow), a clip (a pattern's track)
    or nothing. A new serial launches the same clip again (from its start). */
constexpr int clipFollow = -1, clipStop = -2, clipNone = -3;
struct ClipRequest
{
    int source = clipFollow;
    std::uint32_t serial = 0;
};
using ClipRequests = std::array<ClipRequest, maxChannels>;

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
                 int numSamples, SeqEvent* events, int maxEvents, bool fill = false,
                 const ClipRequests* clips = nullptr, bool arrange = false, std::uint32_t arrangeJump = 0) noexcept;

    /** A jump in the arrangement, as Settings carry it: the bar (0-127) and a serial that changes with
        every jump. */
    static std::uint32_t arrangeJump (int bar, std::uint32_t serial) noexcept { return (serial << 8) | (std::uint32_t) (bar & 0x7f); }

    /** Where a moment of the clock falls on the track a channel plays, in
        steps from its start (audio thread, while the clock runs). */
    double stepsAt (const Bank&, int channel, double beat) const noexcept;
    int getPlaying() const noexcept { return playing; }
    /** The pattern whose track a channel plays (the playing one when it plays nothing; audio thread). */
    int patternOf (int channel) const noexcept;

    // Safe to call from any thread
    int getPlayingPattern() const noexcept  { return playingNow.load (std::memory_order_relaxed); }
    int getQueuedPattern() const noexcept   { return queuedNow.load (std::memory_order_relaxed); }  // -1: none
    int getTrackStep (int channel) const noexcept;                                                // -1: stopped
    /** The pattern whose track a channel plays now (-1: nothing), and what it will play next: a pattern,
        clipStop, or clipNone (no change coming). */
    int getChannelPattern (int channel) const noexcept;
    int getChannelQueued (int channel) const noexcept;
    /** Where the arrangement is, in bars from its bar 1 (its marker while the clock stands); -1 outside
        arrangement mode. */
    double getArrangePosition() const noexcept { return arrangePosition.load (std::memory_order_relaxed); }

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

    struct Source
    {
        int source = clipFollow;   // clipFollow, clipStop or a pattern
        double origin = 0.0;       // where a clip started (its step 0)
        std::uint32_t serial = 0;
    };

    void playRange (const Bank&, double from, double to, std::int64_t fromSample, std::int64_t toSample, Block&) noexcept;
    void playTrack (const Pattern&, int patternIndex, int channel, double origin, double from, double to,
                    std::int64_t fromSample, std::int64_t toSample, Block&) noexcept;
    /** The pattern and start of what a channel plays now; false when it plays nothing. */
    bool sourceOf (int channel, int& pattern, double& origin) const noexcept;
    void arrangeAt (const Bank&, double beat) noexcept;
    static bool differs (const Source& s, const ClipRequest& r) noexcept { return s.source != r.source || s.serial != r.serial; }

public:
    /** Whether a channel has taken this request (it plays it, or will from its start). */
    bool hasTaken (int channel, const ClipRequest& r) const noexcept
    {
        return channel >= 0 && channel < maxChannels && ! differs (sources[(std::size_t) channel], r);
    }

private:
    void endNotes (std::int64_t toSample, Block&) noexcept;
    void endAllNotes (Block&) noexcept;
    void addOff (int channel, int note, double beat, std::uint32_t id) noexcept;

    double sampleRate = 48000.0;
    double lastEnd = 0.0, patternStart = 0.0, lastBpm = 0.0, originBeat = 0.0;
    std::int64_t originSample = 0, nextSample = 0;
    bool hasLast = false, fillNow = false;
    int playing = 0, queued = -1;
    std::uint32_t nextId = 1;
    std::array<Source, maxChannels> sources {};    // the session's: follow, a clip or stopped
    std::array<Source, maxChannels> arranged {};   // the arrangement's, in the current bar
    bool arranging = false, wasArranging = false;
    double arrangeAnchorBeat = 0.0;                // the arrangement's bar `arrangeAnchorBar` began on this beat
    int arrangeAnchorBar = 0;
    std::uint32_t arrangeJumpSeen = 0;
    int arrangeBarAt (const Bank&, double beat, double* barBeat = nullptr) const noexcept;
    std::atomic<double> arrangePosition { -1.0 };

    std::array<PendingOff, 256> offs {};
    int numOffs = 0;

    std::atomic<int> playingNow { 0 }, queuedNow { -1 };
    std::array<std::atomic<int>, maxChannels> trackSteps, channelPatterns, channelQueued;
};

} // namespace oap::groovebox
