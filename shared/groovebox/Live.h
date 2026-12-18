#pragma once

// Playing Rhythmic Acid live (plain C++17, real-time safe): scale lock, and
// recording what is played into the patterns with a quantizer that learns
// the player's timing (sync mode).

#include "Pattern.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace oap::groovebox
{
//==============================================================================
constexpr int numScales = 12;   // Chromatic, Major, Minor, Dorian, Phrygian, Lydian, Mixolydian,
                                // Harmonic Minor, Minor Pentatonic, Major Pentatonic, Blues, Phrygian Dominant

const char* scaleName (int scale) noexcept;
const char* rootName (int root) noexcept;   // "C" .. "B"

/** True when the note belongs to the scale on that root. */
bool inScale (int note, int root, int scale) noexcept;

/** The nearest note of the scale (the lower one on a tie). */
int snapToScale (int note, int root, int scale) noexcept;

/** Whether a scale sounds minor (it has the minor third and not the major one). */
bool isMinorScale (int scale) noexcept;

/** The nearest note of a major or minor triad (the lower one on a tie). */
int snapToChord (int note, int root, bool minor) noexcept;

//==============================================================================
/** Turns the moment a note was played into a step and a micro timing,
    learning how early or late the player tends to be.

    `position` is where the note fell, in steps from the pattern's start; a
    step's own place is its number, plus the swing on odd steps. The learned
    offset is the player's average distance from the grid; it is taken off
    before the nearest step is chosen, so someone who always plays a little
    late still lands on the beat. What remains is kept as micro timing, as
    much as `strength` leaves (1: right on the grid, 0: exactly as played). */
class SyncQuantizer
{
public:
    struct Result
    {
        std::int64_t step = 0;   // counted from the pattern's start (not yet wrapped to the track's length)
        int micro = 0;           // ticks (1/24 step), -12 .. +12
    };

    void reset() noexcept { offset = 0.0; hits = 0; }

    Result place (double position, double swingDelay, float strength) noexcept;

    /** What has been learned, in steps (positive: the player is late). */
    double getOffset() const noexcept { return offset; }
    int getHits() const noexcept      { return hits; }

private:
    double offset = 0.0;
    int hits = 0;
};

//==============================================================================
/** A change the live recorder makes to a pattern (the message thread applies it to the bank). */
struct RecordedStep
{
    enum Kind : std::uint8_t { started, held };

    Kind kind = started;
    std::uint8_t pattern = 0, channel = 0;
    std::uint8_t step = 0;         // already wrapped to the track's length
    std::uint8_t note = 60, velocity = 100;
    std::int8_t micro = 0;
    std::uint8_t lengthTicks = 12; // for `held`: how long the key was held
    bool accent = false;
};

/** A single-producer, single-consumer queue the audio thread fills and the message thread empties. */
class RecordQueue
{
public:
    bool push (const RecordedStep& s) noexcept
    {
        const auto w = write.load (std::memory_order_relaxed);
        const auto next = (w + 1) % (std::uint32_t) items.size();
        if (next == read.load (std::memory_order_acquire))
            return false;
        items[w] = s;
        write.store (next, std::memory_order_release);
        return true;
    }

    bool pop (RecordedStep& s) noexcept
    {
        const auto r = read.load (std::memory_order_relaxed);
        if (r == write.load (std::memory_order_acquire))
            return false;
        s = items[r];
        read.store ((r + 1) % (std::uint32_t) items.size(), std::memory_order_release);
        return true;
    }

private:
    std::array<RecordedStep, 512> items {};
    std::atomic<std::uint32_t> write { 0 }, read { 0 };
};

} // namespace oap::groovebox
