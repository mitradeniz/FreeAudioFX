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
//   - a channel strip per channel: its machine (Machines.h), a filter with an
//     envelope, drive, two tempo-locked LFOs, level and pan,
//   - one stereo output per channel, with a fallback to the main mix,
//   - the level of the sidechain input (the input funny mode will listen to),
//   - a recorder for the sampler: the sidechain input, or its own main mix,
//   - the mix (Mix.h): delay and reverb sends, the kick's ducking, the
//     sidechain input as a channel of its own, solo, and the main mix's
//     compressor and limiter.
// Sound settings are read every 32 samples, counted from the start, so the
// output does not depend on the host's block size.

#include "Channels.h"
#include "Machines.h"
#include "Listen.h"
#include "Live.h"
#include "Mix.h"
#include "Pattern.h"
#include "Sampler.h"
#include "Sequencer.h"
#include "SynthDsp.h"
#include "fx/Effect.h"
#include "fx/FxDsp.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace oap::groovebox
{
constexpr int maxTriggersPerBlock = 64;
constexpr int maxNotesPerBlock = 256;

//==============================================================================
struct ChannelSettings
{
    std::array<float, numParams> params {};   // normalised, see Channels.h
    bool mute = false;
    bool external = false;                    // plays outside only (MIDI out, CV): its own sound is silent
    bool solo = false;                        // while any channel is soloed, the others are silent
    bool ownOutput = false;                   // false: main mix; true: the channel's own output (dry: no sends)
    Role role = Role::reserved;               // the instrument it plays (Settings starts each with roleOf)
    bool keysTranspose = false;               // live notes on it transpose its pattern (see Engine::setTranspose) instead of playing

    ChannelSettings() { for (int p = 0; p < numParams; ++p) params[(std::size_t) p] = defaultValue (p); }
};

/** Funny mode: how Rhythmic Acid reacts to the instrument on the sidechain input. */
struct FunnySettings
{
    bool on = false;
    bool followKey = false;    // the pitched lines move to the key you play (keeping their own mode), on the next bar, and stay in it
    bool followChords = false; // the bass and the pad play the chord you play, from the next beat
    bool build = false;        // the song builds up and breaks down with how hard you play (on the bar lines)
    bool echo = false;         // when you stop, the acid line answers with what you just played
    float hits = 0.0f;         // your note starts play the perc, on the next sixteenth (how loud)
    float energy = 0.0f;       // how loud you play opens the acid's, bass's and pad's filters
    float space = 0.0f;        // while you play, the acid line, bass and pad make room
};

struct Settings
{
    Settings()
    {
        for (int c = 0; c < maxChannels; ++c)
        {
            channels[(std::size_t) c].role = roleOf (c);
            for (int p = 0; p < numParams; ++p)
                channels[(std::size_t) c].params[(std::size_t) p] = defaultValue (p, c);
        }
    }

    std::array<ChannelSettings, maxChannels> channels {};
    float master = 1.0f;       // linear, applies to every output
    bool ownClock = false;     // run the own clock while the host's transport is not running
    double ownTempo = 120.0;   // BPM of the own clock

    const SampleData* sample = nullptr;   // the sampler's sample (must outlive the block)
    SamplerSettings sampler;
    MixSettings mix;
    int quality = qualityHigh; // how much what distorts is oversampled (see Quality)

    // Playing live
    bool record = false;       // live notes are written into the playing pattern while the clock runs
    float quantize = 1.0f;     // how far recorded notes move onto the grid (0: as played)
    bool scaleLock = false;    // live notes on the pitched channels snap to the scale
    int scaleRoot = 0, scale = 1;
    float timingWindow = 0.0f; // timing help: while the clock runs, a live note this early (seconds) waits for its step (0: off)

    FunnySettings funny;
    bool tempoLock = false;    // the own clock follows the tempo heard on the sidechain input

    // Performing
    bool fill = false;         // trigs with a fill condition play (and "not fill" ones rest)
    bool patternSilent = false;// the sequencer's notes do not start (live notes still play): a loop of the mix replaces it
    bool songMode = false;     // the bank's song chooses the pattern, along the clock's timeline
    bool arrangeMode = false;  // the bank's arrangement chooses what every channel plays, bar by bar (before the song)
    ClipRequests clips {};     // the session grid: what each channel plays (follow the pattern, a clip, nothing)
    std::uint32_t arrangeJump = 0;   // a jump in the arrangement (Sequencer::arrangeJump): bar and serial
    float crossfader = 0.0f;   // 0: scene A .. 1: scene B (only what differs between them moves)
    int sceneA = 0, sceneB = 1;
    PerformSettings perform;

    // The acid box's chain: one channel plays these patterns' tracks in turn, each to its next pattern change
    // (unless the channel was stopped in the session). length 0: no chain.
    int chainChannel = -1;
    int chainLength = 0;
    std::array<std::int8_t, 8> chain {};

    // Outside gear
    int cvChannel = -1;        // the channel whose notes become pitch CV and gate on channel 12's output (-1: off)
    float cvPerOctave = 0.1f;  // full scale per octave (0.1: 1 V/oct on a +-10 V interface)
};

/** What the engine hears on the sidechain input (for the panel). */
struct Listening
{
    float level = 0.0f;
    bool playing = false;
    int note = -1;
    float pitch = 0.0f, confidence = 0.0f;
    int keyRoot = 9;
    bool keyMinor = true;
    float keyConfidence = 0.0f;
    std::array<float, 12> chroma {};
    double tempo = 0.0;
    float tempoConfidence = 0.0f;
    int transpose = 0;           // what key follow does now
    bool answering = false;      // the echo is playing
    int chordRoot = -1;          // the chord heard (0 = C; -1: none yet)
    bool chordMinor = false;
    float chordConfidence = 0.0f;
    int chordFollowed = -1;      // the chord the bass and pad play now (-1: their own notes)
    int tier = 1;                // build: 0 calm, 1 groove, 2 peak
    bool rising = false;         // build: a bar of build-up before the next tier
    float energy = 0.0f, usualEnergy = 0.0f;
    std::uint32_t onsets = 0;    // counts up on every note start heard
};

/** How the live notes fell against the grid (for the panel). */
struct TimingReport
{
    float lastMs = 0.0f;         // the last note-on: early (-) or late (+), against the nearest step
    float averageMs = 0.0f;      // the same, averaged over the last notes
    std::uint32_t notes = 0;     // live note-ons measured
    std::uint32_t helped = 0;    // note-ons the timing help let wait for their step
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
    int channel = -1;          // -1: the key zones choose; else this channel plays it at `number`
    bool fromFunny = false;    // played by funny mode, or let wait by the timing help (never recorded)
    bool accent = false;       // played with an accent (the ACCENT of the acid line's play surface)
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

/** A sound the engine ended in the last block (with the note its start reported). */
struct Release
{
    int sampleOffset = 0;
    int channel = 0;
    int note = 60;
    bool fromSequencer = false;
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
/** The same with the channels' instruments: a zone plays the first channel with its instrument (none: -1). */
Target noteTarget (int note, float velocity, const Roles&) noexcept;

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
    /** The sounds ended in the last block, in time order. */
    int getNumReleases() const noexcept                 { return numReleases; }
    const Release& getRelease (int index) const noexcept { return releases[(std::size_t) index]; }
    /** The clock at the start of the last block: running, its position, its tempo. */
    bool wasBlockRunning() const noexcept { return blockRunning; }
    double getBlockStartBeat() const noexcept { return blockStartBeat; }

    //==============================================================================
    // Safe to call from any thread

    /** Counts up every time the channel starts a sound (while unmuted). */
    std::uint32_t getTriggerCount (int channel) const noexcept;

    /** Highest sidechain level since the last call (linear). */
    float takeSidechainPeak() noexcept { return sidechainPeak.exchange (0.0f); }

    /** Ends every note now (the keys held, the sequencer's, funny mode's): a panic. Audio thread. */
    void releaseAll() noexcept;

    /** A channel's highest level since the last call, after its fader, pan and ducking (linear; for meters). */
    float takeChannelPeak (int channel) noexcept;
    /** A channel's pattern played this many semitones up or down, from the next bar line (at once while no
        clock runs). Any thread. The transpose in use now, for the panel. */
    void setTranspose (int channel, int semitones) noexcept;
    int getTranspose (int channel) const noexcept;
    int getTransposeNow (int channel) const noexcept;
    /** Where the chain is (the entry playing), or -1. */
    int getChainPosition() const noexcept { return chainShown.load (std::memory_order_relaxed); }

    /** The most the main mix's limiter took off since the last call (a gain: 1 = nothing). */
    float takeLimiterGain() noexcept { return limiterGain.exchange (1.0f, std::memory_order_relaxed); }

    bool isClockRunning() const noexcept    { return clockRunning.load (std::memory_order_relaxed); }
    bool isOwnClockRunning() const noexcept { return ownClockRunning.load (std::memory_order_relaxed); }

    /** Clock position at the start of the last block, in quarter notes. */
    double getBeat() const noexcept { return beat.load (std::memory_order_relaxed); }

    int getPlayingPattern() const noexcept       { return sequencer.getPlayingPattern(); }
    int getQueuedPattern() const noexcept        { return sequencer.getQueuedPattern(); }
    int getTrackStep (int channel) const noexcept { return sequencer.getTrackStep (channel); }
    int getChannelPattern (int channel) const noexcept { return sequencer.getChannelPattern (channel); }
    int getChannelQueued (int channel) const noexcept  { return sequencer.getChannelQueued (channel); }
    double getArrangePosition() const noexcept         { return sequencer.getArrangePosition(); }

    /** Steps recorded from live notes, for the message thread to write into the bank. */
    bool takeRecordedStep (RecordedStep& s) noexcept { return recordQueue.pop (s); }
    /** The player's timing the quantizer has learned, in steps (from any thread; positive: late). */
    double getLearnedOffset() const noexcept { return learnedOffset.load (std::memory_order_relaxed); }
    int getLearnedHits() const noexcept      { return learnedHits.load (std::memory_order_relaxed); }
    /** How the live notes fell against the grid (from any thread). */
    TimingReport getTimingReport() const noexcept;

    /** What the engine hears on the sidechain input (from any thread). */
    Listening getListening() const noexcept;
    /** The song entry playing (-1: song mode off or no song). */
    int getSongEntry() const noexcept { return songEntry.load (std::memory_order_relaxed); }

    /** The tempo the clock ran at in the last block. */
    double getClockBpm() const noexcept { return clockBpm.load (std::memory_order_relaxed); }

    /** Arm and collect recordings on the message thread; the engine feeds it. */
    Recorder& getRecorder() noexcept { return recorder; }

private:
    static constexpr int controlInterval = 32;

    /** One channel: its machine and everything after it. */
    struct Strip
    {
        std::array<std::unique_ptr<Machine>, numRoles> machines {};   // one of each, made up front (switching allocates nothing)
        Machine* machine = nullptr;                                   // the one playing
        Role role = Role::reserved;
        float delaySendTarget = 0.0f, reverbSendTarget = 0.0f, duckTarget = 0.0f;
        float delaySend = 0.0f, reverbSend = 0.0f, duck = 0.0f;
        std::array<std::unique_ptr<fx::Effect>, numInsertTypes> inserts {};   // [insertOff] stays empty
        int insertType = insertOff, activeInsert = insertOff, sinceNote = 0;
        float insertMixTarget = 0.5f, insertMix = 0.5f;
        MachineControls controls;
        fx::Svf filter[2][2];                   // [left/right][stage]
        fx::OnePoleHP dcBlock[2];               // takes out the DC some sounds start with
        synth::HalfBand driveUp[2], driveDown[2];   // ULTRA: the drive at twice the rate
        float cutoffTarget = 20000.0f, cutoff = 20000.0f, resonance = 0.1f, envMod = 0.0f;
        float drive = 0.0f, gainLeftTarget = 0.0f, gainRightTarget = 0.0f, gainLeft = 0.0f, gainRight = 0.0f;
        float filterEnv = 0.0f, filterEnvCoef = 0.0f;
        int filterType = filterLp24, idleSamples = 0;
        bool idle = true;
    };

    float param (const Settings&, int channel, int p) const noexcept;
    void updateControls (const Settings&, int channel, double beat) noexcept;
    void startNote (const Settings&, int channel, const NoteStart&, double beat) noexcept;
    void endNote (int channel, std::uint32_t id, int note) noexcept;
    void addTrigger (int offset, int channel, int note, float velocity, bool fromSequencer) noexcept;
    void resetStrip (Strip&) noexcept;
    void switchInstrument (int channel, Role) noexcept;
    int firstWith (Role) const noexcept;   // the first channel playing an instrument, or -1
    static bool isLine (Role r) noexcept { return r == Role::acid || r == Role::bass || r == Role::pad; }
    static void configureInsert (fx::Effect&, int type) noexcept;
    void render (const Settings&, const Outputs&, int start, int end) noexcept;
    void processChunk (const Settings&, const Timing&, const Bank*, int requestedPattern, const Note* notes, int numNotes,
                       int noteBase, const Outputs&, int numSamples, const float* const* sidechain, int sidechainChannels) noexcept;
    void mixInput (const Settings&, const Outputs&, int numSamples) noexcept;
    bool isHeard (const Settings&, int channel) const noexcept;
    void renderStrip (int channel, const Settings&, const Outputs&, int start, int end) noexcept;
    double beatAt (int offset) const noexcept { return blockBeat + offset / samplesPerBeat; }

    double sampleRate = 48000.0;
    std::array<Strip, maxChannels> strips;
    Roles roles = defaultRoles();                                   // the channels' instruments, as the strips play them
    std::array<std::array<Lock, maxLocks>, maxChannels> locks {};   // locks of the note each channel plays
    std::array<bool, maxChannels> slideNext {};                     // the last sequencer note slides into the next
    std::array<int, maxChannels> heldLive {};                       // live notes held on each channel
    std::array<Trigger, maxTriggersPerBlock> triggers {};
    int numTriggers = 0;
    std::array<Release, maxTriggersPerBlock> releases {};
    int numReleases = 0;
    bool blockRunning = false;
    double blockStartBeat = 0.0;
    struct Sounding { std::uint32_t id = 0; int note = 60; };
    std::array<std::array<Sounding, 16>, maxChannels> sounding {};   // the note each sequencer note started with, by id
    void addRelease (int offset, int channel, int note, bool fromSequencer) noexcept;
    // CV and gate
    struct CvChange { int offset = 0; float cv = 0.0f; bool gate = false, trigger = false; };
    std::array<CvChange, 128> cvChanges {};
    int numCvChanges = 0, gateHold = 0;
    float cvNow = 0.0f;
    bool gateNow = false;
    double ownBeat = 0.0, blockBeat = 0.0, samplesPerBeat = 24000.0;
    bool pieceRunning = false;                                      // the clock runs in the piece being rendered
    std::int64_t sampleCount = 0;                                   // samples rendered since prepare()
    int chunkBase = 0;                                              // where the chunk being rendered starts in the block
    bool anySolo = false;

    // The mix
    SendBus delayBus { SendBus::Kind::delay }, reverbBus { SendBus::Kind::reverb };
    Ducker ducker;
    TightLow tightLow;
    BusCompressor compressor;
    Limiter limiter;
    std::array<float, maxChunk> duckEnvelope {};
    std::array<std::array<float, maxChunk>, 2> input {};             // the sidechain, copied before outputs are written
    bool hasInput = false;
    float inputLeft = 0.0f, inputRight = 0.0f;                      // the input's smoothed gains

    Sequencer sequencer;
    std::array<SeqEvent, maxEventsPerBlock> events {};
    Recorder recorder;

    // Live recording
    struct OpenNote
    {
        int channel = -1, number = 0, pattern = 0, step = 0;
        double startBeat = 0.0, stepBeats = 0.25;
    };
    void recordNoteOn (const Settings&, const Bank*, int channel, int number, int pitch, float velocity, double atBeat, bool accent = false) noexcept;
    void recordNoteOff (int channel, int number, double atBeat) noexcept;
    SyncQuantizer quantizer;
    RecordQueue recordQueue;
    std::array<OpenNote, 32> openNotes {};
    std::array<std::array<std::int8_t, 128>, maxChannels> livePitchShift {};   // what scale lock did to each held key
    struct LiveTarget
    {
        std::int8_t channel = -1, layer = -1;
    };
    /** Where each held key started (by MIDI channel + 1, then key), so it ends there: a hard hit's pad layer
        too (its note-off has no velocity to tell), and wherever the zones point by then. */
    std::array<std::array<LiveTarget, 128>, maxChannels + 1> liveTargets {};
    // Timing help: how far (in beats) each live key's note-on was moved, so its note-off moves as far
    std::array<std::array<float, 128>, maxChannels + 1> deferred {};   // [note's channel + 1][key]
    bool helpTiming (const Settings&, const Bank*, const Note&, const Target&, int offset, double bpm, int& numMerged, int numSamples) noexcept;
    std::atomic<float> timingLast { 0.0f }, timingAverage { 0.0f };
    std::atomic<std::uint32_t> timingNotes { 0 }, timingHelped { 0 };
    std::atomic<double> learnedOffset { 0.0 };
    std::atomic<int> learnedHits { 0 };
    bool clockWasRunning = false;

    // Funny mode and the tempo lock
    struct Generated
    {
        double beat = 0.0;
        int channel = 0, note = 60;
        float velocity = 0.8f;
        bool on = true;
    };
    struct Heard
    {
        int note = 60;
        double beat = 0.0;
    };
    void listen (const Settings&, int numSamples, bool running, bool own, double start) noexcept;
    void schedule (const Generated&) noexcept;
    int collectGenerated (Note* out, int max, int numSamples, bool running, double start) noexcept;
    InputAnalyzer analyzer;
    ChordListener chordListener;
    TempoTracker tempoTracker;
    std::array<Generated, 128> generated {};
    int numGenerated = 0;
    std::array<Heard, 16> phrase {};
    int phraseLength = 0;
    double silentBeats = 0.0, lockPhase = 0.0, answerUntil = -1.0;
    int transpose = 0, pendingTranspose = 0;
    double transposeAt = 0.0;
    int keyRoot = -1, pendingKeyRoot = -1;             // the heard key the lines stay in (-1: none yet)
    bool keyMinor = true, pendingKeyMinor = true;
    int chordRoot = -1, pendingChordRoot = -1;         // the chord the bass and pad follow (-1: none)
    bool chordMinor = false, pendingChordMinor = false;
    double chordAt = 0.0;
    // Build: the energy of each bar, the usual one, and the tier it leads to.
    double barLevel = 0.0, barPlayed = 0.0, barSamples = 0.0;
    int barOnsets = 0, tier = 1, risingTo = -1;
    double riseFrom = 0.0;
    float energy = -1.0f, usualEnergy = -1.0f, buildUpNow = 0.0f;
    bool fillNow = false;
    static int tierOf (Role) noexcept;
    bool resting (const Settings&, int channel) const noexcept;
    int funnyPitch (const Settings&, int channel, int note) const noexcept;
    std::array<float, maxChunk> spaceEnvelope {};
    float spaceLevel = 0.0f, listenLevel = 0.0f;
    std::array<Note, maxNotesPerBlock + 128> merged {};
    std::atomic<float> heardLevel { 0.0f }, heardPitch { 0.0f }, heardConfidence { 0.0f }, heardKeyConfidence { 0.0f }, heardTempoConfidence { 0.0f };
    std::atomic<int> heardNote { -1 }, heardKey { 9 }, heardTranspose { 0 }, heardChord { -1 }, heardChordFollowed { -1 }, heardTier { 1 };
    std::atomic<bool> heardPlaying { false }, heardMinor { true }, heardAnswering { false }, heardChordMinor { false }, heardRising { false };
    std::atomic<float> heardChordConfidence { 0.0f }, heardEnergy { 0.0f }, heardUsual { 0.0f };
    std::atomic<double> heardTempo { 0.0 }, clockBpm { 120.0 };
    std::array<std::atomic<float>, 12> heardChroma {};
    std::atomic<std::uint32_t> heardOnsets { 0 };

    // Performing
    PerformFx performFx;
    const Bank* currentBank = nullptr;
    std::atomic<int> songEntry { -1 };

    std::array<std::atomic<std::uint32_t>, maxChannels> triggerCounts;
    std::array<std::atomic<float>, maxChannels> channelPeaks;
    std::atomic<float> limiterGain { 1.0f };

    // Transposing a channel's pattern (the acid box): asked for, waiting for its bar line, in use.
    std::array<std::atomic<int>, maxChannels> transposeAsked {};
    std::array<std::atomic<int>, maxChannels> transposeShown {};
    std::array<int, maxChannels> transposeWanted {}, transposeNow {};
    std::array<double, maxChannels> transposeFrom {};

    // The chain: what the engine asks the chained channel to play.
    ClipRequest chainRequest { clipStop, 0 };
    int chainIndex = 0, chainSeenChannel = -1, chainSeenLength = 0;
    std::array<std::int8_t, 8> chainSeen {};
    std::uint32_t chainSerial = 0x80000000u;
    std::atomic<int> chainShown { -1 };
    std::atomic<float> sidechainPeak { 0.0f };
    std::atomic<double> beat { 0.0 };
    std::atomic<bool> clockRunning { false }, ownClockRunning { false };
};

} // namespace oap::groovebox
