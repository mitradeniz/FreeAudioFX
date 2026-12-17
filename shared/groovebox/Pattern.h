#pragma once

// Patterns of Rhythmic Acid's sequencer (plain C++17).
//
// A bank holds 16 patterns; a pattern holds one track per channel; a track
// holds up to 128 steps and loops on its own length and speed, so tracks of
// different lengths drift against each other (polymeters). A step with a trig
// plays a note; it also carries velocity, length, probability, micro timing,
// retrigs, accent and slide, a trig condition, and up to four parameter
// locks: sound parameters that apply to that note only. A bank also holds
// eight scenes (snapshots of every channel's sound for the crossfader) and a
// song (a chain of patterns).
//
// A bank is large (about 600 KB): keep it on the heap.

#include "Channels.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace oap::groovebox
{
constexpr int maxSteps = 128;
constexpr int maxLocks = 4;
constexpr int numPatterns = 16;
constexpr int ticksPerStep = 24;          // the unit of note length and micro timing
constexpr int maxMicro = ticksPerStep / 2;
constexpr int maxRetrigs = 7;
constexpr std::uint8_t noLock = 0xff;

/** A parameter lock: a sound parameter's value for one step. */
struct Lock
{
    std::uint8_t param = noLock;
    std::uint16_t value = 0;   // normalised value * 65535

    bool active() const noexcept           { return param != noLock; }
    float normalised() const noexcept      { return (float) value / 65535.0f; }
    static std::uint16_t encode (float normalised) noexcept;
    bool operator== (const Lock& o) const noexcept { return param == o.param && value == o.value; }
};

struct Step
{
    enum : std::uint8_t { trigFlag = 1, accentFlag = 2, slideFlag = 4 };

    std::uint8_t flags = 0;
    std::uint8_t note = 60;          // MIDI note (pitched channels)
    std::uint8_t velocity = 100;     // 1..127
    std::uint8_t probability = 100;  // percent
    std::uint8_t length = 12;        // ticks (1/24 step), 1..255
    std::int8_t micro = 0;           // ticks, -12..+12: early or late
    std::uint8_t retrigs = 0;        // extra hits after the first, 0..7
    std::uint8_t retrigRate = 0;     // index into retrigInterval()
    std::uint8_t condition = 0;      // index into conditionName(): when the trig plays
    std::array<Lock, maxLocks> locks {};

    bool hasTrig() const noexcept   { return (flags & trigFlag) != 0; }
    bool hasAccent() const noexcept { return (flags & accentFlag) != 0; }
    bool hasSlide() const noexcept  { return (flags & slideFlag) != 0; }
    void setFlag (std::uint8_t flag, bool on) noexcept { flags = (std::uint8_t) (on ? (flags | flag) : (flags & ~flag)); }

    /** The lock for a parameter, or nullptr. */
    const Lock* findLock (int param) const noexcept;
    /** Sets a lock; false when all four slots hold other parameters. */
    bool setLock (int param, float normalised) noexcept;
    void clearLock (int param) noexcept;
    bool hasLocks() const noexcept;

    bool operator== (const Step& o) const noexcept;
    bool operator!= (const Step& o) const noexcept { return ! (*this == o); }
};

/** Track speeds, relative to sixteenth notes: 1/8x 1/4x 1/2x 3/4x 1x 3/2x 2x. */
constexpr int numSpeeds = 7;
constexpr int normalSpeed = 4;
double speedFactor (int index) noexcept;
const char* speedName (int index) noexcept;

/** Retrig spacing in steps: 1/2, 1/3, 1/4, 1/6, 1/8 of a step. */
constexpr int numRetrigRates = 5;
double retrigInterval (int index) noexcept;
const char* retrigRateName (int index) noexcept;

/** Trig conditions: always, fill, not fill, first loop, not first, then A:B (loop A of every B). */
constexpr int numConditions = 22;
const char* conditionName (int condition) noexcept;
/** Whether a trig with this condition plays on this loop of its track (counted from 0). */
bool conditionPasses (int condition, std::int64_t loop, bool fill) noexcept;

struct Track
{
    std::uint8_t length = 16;            // 1..128 steps
    std::uint8_t speed = normalSpeed;
    std::array<Step, maxSteps> steps {};

    void clear() noexcept;
};

struct Pattern
{
    std::array<Track, maxChannels> tracks {};
    std::uint8_t swing = 50;             // 50 (straight) .. 75 percent
    std::uint16_t changeLength = 16;     // a new pattern starts on a multiple of this many sixteenths

    double changeBeats() const noexcept { return changeLength / 4.0; }
    void clear() noexcept;
};

/** A snapshot of every channel's sound settings (normalised * 65535). */
constexpr int numScenes = 8;
struct Scene
{
    bool stored = false;
    std::array<std::array<std::uint16_t, numParams>, maxChannels> values {};
};

/** A song: patterns one after another, each repeated (its change length times `repeats`). */
constexpr int maxSongEntries = 64;
struct SongEntry
{
    std::uint8_t pattern = 0, repeats = 1;
};

/** The arrangement: for each channel, the pattern whose track it plays in each bar (-1: nothing). It
    plays from its start marker when the clock starts, to its end (`length` bars), then from the marker
    again. A run of bars with the same pattern is one clip: its track plays from the run's first bar. */
constexpr int maxArrangeBars = 128;
struct Arrangement
{
    std::array<std::array<std::int8_t, maxArrangeBars>, maxChannels> cells;
    std::uint8_t length = 0;   // bars (0: no arrangement)
    std::uint8_t start = 0;    // the bar it plays from (0-based)

    Arrangement() noexcept { clear(); }
    void clear() noexcept;
    /** The pattern a channel plays in a bar (0-based, within the length), or -1. */
    int at (int channel, int bar) const noexcept;
    /** The first bar of the clip playing in a bar (the run of the same pattern that bar is in). */
    int runStart (int channel, int bar) const noexcept;
    /** The start marker, within the arrangement. */
    int startBar() const noexcept { return length > 0 ? std::min ((int) start, (int) length - 1) : 0; }
    bool operator== (const Arrangement& o) const noexcept { return cells == o.cells && length == o.length && start == o.start; }
};

struct Bank
{
    std::array<Pattern, numPatterns> patterns {};
    std::array<Scene, numScenes> scenes {};
    std::array<SongEntry, maxSongEntries> song {};
    std::uint8_t songLength = 0;
    Arrangement arrangement;

    /** The song's length in quarter notes. */
    double songBeats() const noexcept;
    /** The entry playing at a moment of the song (it loops); -1 without a song. */
    int songEntryAt (double beat) const noexcept;
    /** Lays the song out as an arrangement: every channel plays each entry's pattern for its length
        (rounded up to whole bars). */
    void arrangeSong() noexcept;
};

/** "A01" ... "A16". */
const char* patternName (int index) noexcept;

//==============================================================================
// Editing helpers

/** Spreads `pulses` trigs as evenly as possible over `steps` steps (Euclidean
    rhythm), shifted right by `rotation`; sets the track's length to `steps`.
    Steps that get a trig keep their other settings; the note is set. */
void euclid (Track&, int pulses, int steps, int rotation, int note) noexcept;

/** A random acid line (or bass line) in a scale: notes, accents, slides, octaves. */
void randomLine (Track&, int root, int scale, int lowestNote, bool bass, std::uint32_t seed) noexcept;
/** A random rhythm for a drum channel (or slices for the sampler, chords for the pad). */
void randomRhythm (Track&, Role, int root, int scale, std::uint32_t seed) noexcept;

/** An acid groove in A minor for the eight channels. */
void fillDemoPattern (Pattern&) noexcept;
/** Every channel once per bar on its own step (kick on 1, snare on 3 ... sampler on 15): for testing outputs. */
void fillChannelTestPattern (Pattern&) noexcept;
/** A01: the demo groove, A16: the channel test, the rest empty. */
std::unique_ptr<Bank> makeDefaultBank();

//==============================================================================
// Saving

std::vector<std::uint8_t> serialise (const Bank&);
/** Reads what serialise() wrote. Returns false (and leaves `out` alone) when the data is not a bank. */
bool deserialise (const std::uint8_t* data, std::size_t size, Bank& out);

} // namespace oap::groovebox
