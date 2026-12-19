#pragma once

#include <functional>

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "groovebox/AcidBox.h"
#include "groovebox/GrooveboxEngine.h"
#include "groovebox/Styles.h"
#include "groovebox/Visuals.h"
#include "looper/LooperEngine.h"
#include "plugin/KeyMap.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace oap
{

//==============================================================================
/** Rhythmic Acid, the groovebox: an instrument with one stereo output per
    channel, a sidechain input and MIDI in and out.

    Outputs: bus 0 is the main mix; buses 1-12 belong to channels 1-12. A channel
    plays on its own bus when its Output parameter says so and the host has the
    bus enabled; otherwise it plays on the main mix.

    Patterns: the message thread owns the bank and edits it; every change is
    published to the audio thread as a fresh copy (handed over through atomics,
    never locked or freed on the audio thread). The bank is saved with the
    project. The Pattern parameter (and MIDI program changes) choose the pattern;
    a new pattern starts on the playing pattern's change length.

    The sample: the message thread keeps it (shown and saved with the project as
    FLAC) and gives the audio thread its own copy, handed over the same way. It
    comes from a file, from a recording of the sidechain input, or from
    resampling the groovebox's own main mix. */
class RhythmicAcidProcessor : public juce::AudioProcessor,
                              private juce::VST3ClientExtensions,
                              private juce::Timer
{
public:
    static constexpr int numChannels = groovebox::maxChannels;

    RhythmicAcidProcessor();
    ~RhythmicAcidProcessor() override;

    juce::AudioProcessorValueTreeState& getParameters() noexcept { return parameters; }

    /** Parameter IDs of a channel (index 0-11). They never change. */
    static juce::String levelId (int channel)  { return channelId (channel, "level"); }
    static juce::String panId (int channel)    { return channelId (channel, "pan"); }
    static juce::String muteId (int channel)   { return channelId (channel, "mute"); }
    static juce::String outputId (int channel) { return channelId (channel, "out"); }
    static juce::String soloId (int channel)   { return channelId (channel, "solo"); }
    static juce::String externalId (int channel) { return channelId (channel, "ext"); }
    static juce::String instrumentId (int channel) { return channelId (channel, "instrument"); }

    /** The mix's parameters (phase 4), in the order of mixIds. */
    enum MixParam
    {
        mixDelayType, mixDelayTime, mixDelayFeedback, mixDelayTone, mixReverbType, mixReverbDecay, mixReverbTone,
        mixDuckRelease, mixCompressor, mixLimiter, mixInputLevel, mixInputPan, mixInputDelay, mixInputReverb, mixInputDuck,
        mixTightLow, mixQuality, mixCeiling, numMixParams
    };
    static constexpr std::array<const char*, numMixParams> mixIds {
        "delay_type", "delay_time", "delay_feedback", "delay_tone", "reverb_type", "reverb_decay", "reverb_tone",
        "duck_release", "compressor", "limiter", "input_level", "input_pan", "input_delay", "input_reverb", "input_duck",
        "tight_low", "quality", "ceiling"
    };
    /** The limiter's ceilings (the "ceiling" parameter's choices), in dBFS. */
    static constexpr std::array<float, 4> ceilings { -0.2f, -0.5f, -1.0f, -2.0f };
    /** The outside gear's parameters (phase 11). */
    static constexpr std::array<const char*, 6> externalIds { "midi_out", "midi_thru", "clock_out", "clock_in", "cv_channel", "cv_scale" };

    /** Looping and the timing help: repeat, timing_help, timing_window, loop_source, loop_length, loop_level, loop_replaces. */
    static constexpr std::array<const char*, 7> loopIds { "repeat", "timing_help", "timing_window", "loop_source", "loop_length", "loop_level",
                                                          "loop_replaces" };

    /** The performing parameters (phase 7). */
    static constexpr std::array<const char*, 12> performIds {
        "fill", "song_mode", "crossfader", "scene_a", "scene_b", "perf_filter", "perf_reso", "perf_throw", "stutter", "stutter_div",
        "tape_stop", "build_up"
    };
    /** The parameter behind a sound parameter (groovebox::Param) of a channel:
        ch1_level, ch1_pan, ch1_tune, ch1_decay, ch1_cutoff, ch1_reso ... */
    static juce::String paramId (int channel, int param);

    //==============================================================================
    // Patterns (message thread)

    /** Copies a pattern of the bank. */
    void copyPattern (int index, groovebox::Pattern& out) const;

    /** Changes a pattern; the audio thread gets the change within a few milliseconds. */
    template <typename Edit>
    void editPattern (int index, Edit&& edit)
    {
        {
            const juce::ScopedLock sl (bankLock);
            edit (bank->patterns[(size_t) juce::jlimit (0, groovebox::numPatterns - 1, index)]);
            bankChanged = true;
        }
        publishBank();
    }

    /** Changes the bank as a whole (scenes, the song ...). */
    template <typename Edit>
    void editBank (Edit&& edit)
    {
        {
            const juce::ScopedLock sl (bankLock);
            edit (*bank);
            bankChanged = true;
        }
        publishBank();
    }

    /** Reads the bank (under its lock). */
    template <typename Read>
    void readBank (Read&& read) const
    {
        const juce::ScopedLock sl (bankLock);
        read (static_cast<const groovebox::Bank&> (*bank));
    }

    /** Stores every channel's sound settings as they are now in a scene (0-7). */
    void storeScene (int index);
    /** Sets every channel's track of a pattern to this many steps (16, 32, 64 ...) and the pattern's change
        length with it. Steps that come into use are filled by repeating the track, if they were empty. */
    void setAllLengths (int pattern, int steps);
    /** A style (groovebox::styleName): every channel's sound, the mix and the scale; with `withPattern`
        also its starter pattern, written into the first empty pattern from the one being edited on, which
        is then chosen. Returns that pattern, or -1 (no pattern written, or none empty). */
    int applyStyle (int style, bool withPattern, std::uint32_t seed);
    /** The style chosen last (-1: none), saved with the project. */
    int getStyle() const noexcept { return currentStyle; }
    /** The instrument a channel plays. */
    groovebox::Role getInstrument (int channel) const noexcept;
    groovebox::Roles getInstruments() const noexcept;
    /** Puts an instrument on a channel (empty: Role::reserved). Its sound starts again from the
        instrument's own (in the style chosen last, if any); its level, pan and track stay. */
    void setInstrument (int channel, groovebox::Role);
    /** Puts an instrument on the first empty channel; returns that channel, or -1 when none is empty. */
    int addInstrument (groovebox::Role);
    /** Fills a channel's track of a pattern with a random line or rhythm (in the scale lock's scale). */
    void randomizeTrack (int pattern, int channel, std::uint32_t seed);
    int getSongEntry() const noexcept { return engine.getSongEntry(); }

    /** Hands the bank to the audio thread if it has changed. */
    void publishBank();

    /** Chooses the pattern to play (through the Pattern parameter, so the host sees it). */
    void selectPattern (int index);

    //==============================================================================
    // The session grid and the arrangement (message thread)

    /** Launches a clip: the channel plays that pattern's track from the next pattern change (from its
        start, also when it already plays it); a pattern below 0 stops the channel there. */
    void launchClip (int channel, int pattern);
    /** Launches a row: the pattern is chosen and every channel follows it again. */
    void launchScene (int pattern);
    /** A channel plays the pattern again (from the next pattern change), as the others do: the acid box's RUN. */
    void followPattern (int channel);

    //==============================================================================
    // The acid box (message thread, unless said otherwise)

    /** A channel's pattern transposed by semitones from the next bar line; KEY TRANSPOSE: its live notes do it. */
    void setTranspose (int channel, int semitones) noexcept    { engine.setTranspose (channel, semitones); }
    int getTranspose (int channel) const noexcept              { return engine.getTranspose (channel); }
    int getTransposeNow (int channel) const noexcept           { return engine.getTransposeNow (channel); }
    void setKeysTranspose (int channel, bool on) noexcept;
    bool isKeysTranspose (int channel) const noexcept;
    /** The chain: a channel plays these patterns' tracks in turn (each to its next pattern change). */
    struct Chain
    {
        bool on = false;
        int channel = -1;
        std::vector<int> patterns;   // up to 8
    };
    void setChain (const Chain&);
    Chain getChain() const;
    /** Where the chain is (the entry playing), or -1 (any thread). */
    int getChainPosition() const noexcept                      { return engine.getChainPosition(); }
    /** The acid line generator's settings (saved with the project). */
    groovebox::AcidLineSettings acidLineSettings;
    void stopAllClips();
    /** What the grid asked a channel to play: a pattern, clipFollow or clipStop. */
    int getClip (int channel) const noexcept;
    /** What a channel plays now (a pattern, -1: nothing) and next (a pattern, clipStop, clipNone: no change). */
    int getChannelPattern (int channel) const noexcept { return engine.getChannelPattern (channel); }
    int getChannelQueued (int channel) const noexcept  { return engine.getChannelQueued (channel); }
    /** Whether a loop of the mix plays in place of the pattern now (REPLACES PATTERN). */
    bool isLoopReplacingPattern() const noexcept       { return loopReplacingNow.load (std::memory_order_relaxed); }
    double getBeat() const noexcept                    { return engine.getBeat(); }
    bool isClockRunning() const noexcept               { return engine.isClockRunning(); }
    /** Whether the arrangement plays (the Arrangement Mode parameter). */
    bool isArranging() const noexcept;
    /** Paints bars of the arrangement (0-based, both included) with a pattern (below 0: empty) on a channel
        (below 0: every channel); painting past the end makes the arrangement longer. */
    void setArrangeCells (int channel, int firstBar, int lastBar, int pattern);
    void setArrangeLength (int bars);
    /** Plays the arrangement from a bar (0-based): its start marker moves there, and while it plays it jumps
        there on the next bar line. */
    void playArrangementFrom (int bar);
    /** Where the arrangement plays, in bars from its bar 1 (-1: not in arrangement mode). */
    double getArrangePosition() const noexcept { return engine.getArrangePosition(); }
    /** The song (SONG strip) laid out as the arrangement, every channel playing each entry's pattern. */
    void arrangeSong();
    void clearArrangement();
    groovebox::Arrangement getArrangement() const;
    int getSelectedPattern() const noexcept;
    int getPlayingPattern() const noexcept       { return engine.getPlayingPattern(); }
    int getQueuedPattern() const noexcept        { return engine.getQueuedPattern(); }
    int getTrackStep (int channel) const noexcept { return engine.getTrackStep (channel); }

    //==============================================================================
    // The sampler (message thread)

    /** The sample as it is now (never changed: a new one replaces it). */
    std::shared_ptr<const groovebox::SampleData> getSample() const;
    /** Counts up whenever the sample is replaced. */
    std::uint32_t getSampleVersion() const noexcept { return sampleVersion.load(); }
    void setSample (std::unique_ptr<groovebox::SampleData>, bool isDefault = false);

    /** Loads up to 30 seconds of an audio file (WAV, AIFF, FLAC, Ogg ...). */
    bool loadSampleFile (const juce::File&, juce::String& error);

    groovebox::SamplerSettings getSamplerSettings() const noexcept;
    void setSamplerSettings (const groovebox::SamplerSettings&) noexcept;

    /** Records the sidechain input (or the main mix) from the next bar, for a number of bars (0: until stopped). */
    void startRecording (groovebox::Recorder::Source, int bars);
    void stopRecording() noexcept      { engine.getRecorder().stop(); }
    void cancelRecording() noexcept    { engine.getRecorder().cancel(); }
    groovebox::Recorder::State getRecorderState() const noexcept;
    groovebox::Recorder::Source getRecorderSource() noexcept { return engine.getRecorder().getSource(); }
    double getSecondsRecorded() noexcept { return engine.getRecorder().getSecondsRecorded(); }
    /** Makes a finished recording the sample (the timer does this by itself). */
    void collectRecording();

    /** Lays the slices out on the sampler's track of a pattern, in order and evenly spaced. */
    void slicesToSteps (int pattern);

    //==============================================================================
    // For the editor (message thread)

    /** Counts up every time a channel starts a sound. */
    std::uint32_t getTriggerCount (int channel) const noexcept { return engine.getTriggerCount (channel); }

    /** True when the host has the channel's own output enabled. */
    bool isChannelBusEnabled (int channel) const;

    /** True when the host has the sidechain input enabled. */
    bool isSidechainEnabled() const;

    /** Highest sidechain level since the last call (linear). */
    float takeSidechainPeak() noexcept { return engine.takeSidechainPeak(); }
    /** Meters: a channel's highest level since the last call (after its fader), and the main output's (linear). */
    float takeChannelPeak (int channel) noexcept { return engine.takeChannelPeak (channel); }
    float takeMainPeak() noexcept                { return mainPeak.exchange (0.0f, std::memory_order_relaxed); }

    /** For the AUDIO page (any thread). The output's highest level and the most the limiters took off
        (a gain, 1 = nothing) since the last call; how long a block takes against how long it lasts
        (smoothed, and the worst since the last call); the sample rate and the last block's size. */
    float takeOutputPeak() noexcept              { return outputPeak.exchange (0.0f, std::memory_order_relaxed); }
    /** In the standalone app (set by the plugin's entry point): its sound card settings and its input mute switch. */
    std::function<juce::AudioDeviceManager*()> standaloneDevices;
    std::function<juce::Value*()> standaloneMuteInput;
    float takeLimiterGain() noexcept;
    float getCpuLoad() const noexcept            { return cpuLoad.load (std::memory_order_relaxed); }
    float takeCpuPeak() noexcept                 { return cpuPeak.exchange (0.0f, std::memory_order_relaxed); }
    double getSampleRateNow() const noexcept     { return preparedRate.load(); }
    int getBlockSize() const noexcept            { return lastBlockSize.load (std::memory_order_relaxed); }

    /** The LED screen: the main mix measured for it (any thread), and its mode (see LedScene::Mode; saved with the project). */
    groovebox::SoundFeed::Picture getSoundPicture() const noexcept { return soundFeed.read(); }
    int getScreenMode() const noexcept              { return screenMode.load(); }
    void setScreenMode (int mode) noexcept          { screenMode = juce::jlimit (0, groovebox::LedScene::numModes - 1, mode); }

    struct Transport
    {
        bool hostPlaying = false, hostTempo = false, clockRunning = false, ownClock = false;
        bool midiClock = false;   ///< an outside MIDI clock leads
        double bpm = 120.0, beat = 0.0;
        double sampleRate = 0.0;
        int blockSize = 0;
    };
    Transport getTransport() const noexcept;

    /** Sends a MIDI note for every note the sequencer plays (MIDI channel = groovebox channel): midi_out on Sequencer or off. */
    void setMidiOutTest (bool on) noexcept;
    bool getMidiOutTest() const noexcept         { return externalParameters[0]->load() > 0.5f; }

    /** The clock heard on MIDI in (MIDI clock), for the panel: its tempo, 0 when none. */
    double getMidiClockBpm() const noexcept      { return midiClockBpm.load(); }

    /** Runs the own clock while the host's transport does not run. */
    void setOwnClockRunning (bool on) noexcept   { ownClock = on; }
    bool getOwnClockRunning() const noexcept     { return ownClock.load(); }

    struct MidiMonitor
    {
        int lastNote = -1;
        float lastVelocity = 0.0f;
        std::uint32_t received = 0, sent = 0;
    };
    MidiMonitor getMidiMonitor() const noexcept;

    /** Plays a note from the computer keyboard or the panel's keyboard; it reaches
        the audio thread with the next block. Channel -1: the key zones choose. */
    void playKeyNote (int note, float velocity, bool on, int channel = -1, bool accent = false) noexcept;

    //==============================================================================
    // Playing live (message thread)

    /** What the computer keyboard does (saved with the project). */
    KeyMap keyMap;
    /** The keyboard octave: -3 .. +3 around C3 (saved with the project). */
    int keyOctave = 0;
    /** The panel's size (saved with the project). */
    float uiScale = 0.0f;   // 0: not chosen yet

    /** Writes what live recording played into the bank (the timer does this by itself). */
    void collectRecordedSteps();
    /** REC on or off. Switched on while nothing keeps time, it also starts the own clock: one key
        starts recording into the playing pattern as it loops. */
    void setRecording (bool on);
    bool isRecording() const noexcept { return recordOn->load() > 0.5f; }
    /** Takes back everything the last recording (since REC went on) wrote; again: puts it back. */
    bool undoRecording();
    bool canUndoRecording() const noexcept { return takeUndo != nullptr; }
    /** How the live notes fell against the grid (the timing help's readout). */
    groovebox::TimingReport getTimingReport() const noexcept { return engine.getTimingReport(); }

    //==============================================================================
    // The audio looper: records the main mix or the sidechain input, in bars when the clock runs.
    enum class LoopSwitch { down, up, stopDown, stopUp, undo, clear };
    /** The loop switch works like a loop pedal: press = record, play, overdub; double press = stop;
        hold = undo (clear when stopped). The stop switch: press = stop, hold = clear. */
    void sendLoopSwitch (LoopSwitch) noexcept;
    looper::Status getLoopStatus() const noexcept { return looper.getStatus(); }
    /** Makes the loop the sampler's sample. */
    bool loopToSampler (juce::String& message);
    double getLearnedTiming() const noexcept { return engine.getLearnedOffset(); }
    /** What funny mode hears on the sidechain input. */
    groovebox::Listening getListening() const noexcept { return engine.getListening(); }
    int getLearnedNotes() const noexcept     { return engine.getLearnedHits(); }

    /** MIDI learn: the next controller (CC) that comes in moves this parameter. */
    void startMidiLearn (const juce::String& parameterId);
    void cancelMidiLearn()                         { midiLearnTarget = {}; }
    juce::String getMidiLearnTarget() const        { return midiLearnTarget; }
    void forgetMidi (const juce::String& parameterId);
    /** "CC 74" (with " ch 2" off channel 1) for a mapped parameter, else "". */
    juce::String getMidiMapping (const juce::String& parameterId) const;
    /** Applies the controllers that came in (the timer does this by itself). */
    void applyMidiControllers();

    /** The whole project in a file (patterns, sounds, mix, sample, key map, MIDI mappings). */
    bool saveProject (const juce::File&);
    bool loadProject (const juce::File&, juce::String& error);
    static constexpr const char* projectExtension = ".rhythmicacid";

    /** The last key the editor received, for the keyboard test (message thread only;
        kept here so that it survives closing the editor). */
    juce::String lastKey;

    //==============================================================================
    const juce::String getName() const override { return "OAP Rhythmic Acid"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }   // the reverb and the delay ring on

    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    int getNumPrograms() override                               { return 1; }
    int getCurrentProgram() override                            { return 0; }
    void setCurrentProgram (int) override                       {}
    const juce::String getProgramName (int) override            { return {}; }
    void changeProgramName (int, const juce::String&) override  {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return this; }

private:
    struct KeyNote
    {
        int note = 60;
        float velocity = 0.8f;
        bool on = true;
        int channel = -1;
        bool accent = false;
    };

    struct MidiBinding
    {
        int channel = 1, controller = 0;
        juce::String parameter;
    };

    struct ControllerMove
    {
        std::uint8_t channel = 1, controller = 0, value = 0;
    };


    static juce::String channelId (int channel, const char* what) { return "ch" + juce::String (channel + 1) + "_" + what; }
    static BusesProperties makeBuses();
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // The sidechain is an auxiliary input, not the main one (VST3).
    bool getPluginHasMainInput() const override { return false; }

    void timerCallback() override;
    void takeNewBank() noexcept;
    void takeNewSample() noexcept;
    groovebox::Settings readSettings() const noexcept;
    groovebox::Timing readTiming() noexcept;
    void collectNotes (const juce::MidiBuffer&, int numSamples) noexcept;
    void writeMidiOut (juce::MidiBuffer&, int numSamples) noexcept;
    void runLooper (const groovebox::Outputs&, int numSamples) noexcept;

    juce::AudioProcessorValueTreeState parameters;
    groovebox::Engine engine;

    struct ChannelParameters
    {
        std::array<juce::RangedAudioParameter*, groovebox::numParams> sound {};
        std::atomic<float>* mute = nullptr;
        std::atomic<float>* output = nullptr;
        std::atomic<float>* solo = nullptr;
        std::atomic<float>* external = nullptr;
        std::atomic<float>* instrument = nullptr;
    };
    std::array<std::atomic<float>*, 6> externalParameters {};
    // MIDI clock in and out, MIDI thru
    juce::MidiBuffer thru;
    std::int64_t blockStartSample = 0, lastTickSample = -1, clockTicks = 0;
    double tickInterval = 0.0, clockInBeat = 0.0;
    bool clockInRunning = false, clockInFresh = false, clockOutRunning = false, midiOutWasOn = false;
    std::atomic<double> midiClockBpm { 0.0 };
    void writeClock (juce::MidiBuffer&, int numSamples) noexcept;
    std::array<std::atomic<float>*, numMixParams> mixParameters {};
    std::array<ChannelParameters, numChannels> channelParameters {};
    std::atomic<float>* masterLevel = nullptr;
    std::atomic<float>* tempo = nullptr;
    std::atomic<float>* patternChoice = nullptr;
    std::atomic<float>* arrangeMode = nullptr;
    std::atomic<float>* funnyChords = nullptr;
    std::atomic<float>* funnyBuild = nullptr;
    std::array<std::atomic<int>, numChannels> clipSources;            // the session grid's requests (message thread writes)
    std::array<std::atomic<std::uint32_t>, numChannels> clipSerials;
    std::array<std::atomic<bool>, numChannels> keysTransposing {};
    std::atomic<int> chainChannel { -1 }, chainLength { 0 };
    std::array<std::atomic<int>, 8> chainPatterns {};
    std::atomic<bool> chainOn { false };
    std::atomic<std::uint32_t> arrangeJumpWord { 0 };
    std::uint32_t arrangeJumps = 0;   // (message thread)

    // The bank: edited on the message thread, copied to the audio thread.
    juce::CriticalSection bankLock;
    std::unique_ptr<groovebox::Bank> bank;            // the one that is edited and saved
    bool bankChanged = false;
    groovebox::Bank* audioBank = nullptr;             // owned by the audio thread
    std::atomic<groovebox::Bank*> incomingBank { nullptr }, retiredBank { nullptr };
    std::atomic<int> programRequest { -1 };           // a MIDI program change, until the parameter follows

    // The sample: kept here, copied to the audio thread.
    mutable juce::CriticalSection sampleLock;
    std::shared_ptr<const groovebox::SampleData> sample;
    bool sampleIsDefault = true;
    int recordings = 0;
    groovebox::SampleData* audioSample = nullptr;     // owned by the audio thread
    std::atomic<groovebox::SampleData*> incomingSample { nullptr }, retiredSample { nullptr };
    std::atomic<std::uint32_t> sampleVersion { 0 };
    std::atomic<int> samplerSlices { 16 }, samplerStretch { 0 };
    std::atomic<bool> samplerReverse { false };

    std::array<groovebox::Note, groovebox::maxNotesPerBlock> notes {};
    int numNotes = 0;

    juce::AbstractFifo keyFifo { 128 };
    std::array<KeyNote, 128> keyNotes {};

    std::vector<MidiBinding> midiBindings;            // message thread
    juce::String midiLearnTarget;
    juce::AbstractFifo controllerFifo { 256 };
    std::array<ControllerMove, 256> controllerMoves {};
    std::atomic<float>* recordOn = nullptr;
    std::atomic<float>* quantizeAmount = nullptr;
    std::atomic<float>* scaleLock = nullptr;
    std::atomic<float>* scaleRoot = nullptr;
    std::atomic<float>* scaleChoice = nullptr;
    std::array<std::atomic<float>*, 7> funnyParameters {};   // funny, key, echo, hits, energy, space, tempo lock
    std::array<std::atomic<float>*, 12> performParameters {}; // fill, song mode, crossfader, scenes, filter ... build-up
    std::array<std::atomic<float>*, 7> loopParameters {};     // see loopIds

    int currentStyle = -1;   // (message thread)
    std::atomic<float> mainPeak { 0.0f }, outputPeak { 0.0f }, loopLimiterGain { 1.0f }, cpuLoad { 0.0f }, cpuPeak { 0.0f };
    std::atomic<int> lastBlockSize { 0 };

    // Recording: what the pattern was before the last take wrote into it (message thread)
    std::unique_ptr<groovebox::Pattern> takeUndo;
    int takeUndoIndex = 0;
    bool takeOpen = false, recordWasOn = false;

    // The audio looper
    looper::LooperEngine looper;
    groovebox::SoundFeed soundFeed;
    std::atomic<int> screenMode { 0 };
    juce::AbstractFifo loopFifo { 64 };
    std::array<LoopSwitch, 64> loopQueue {};
    std::array<LoopSwitch, 96> loopWaiting {};   // (audio thread) held back while another thread reads the loop
    int numLoopWaiting = 0;
    bool loopEngaged = false;
    bool loopClockWasRunning = false, loopStoppedByClock = false;   // the loop follows the music: stops and starts with it
    bool loopReplacing = false;                                     // a loop of the mix plays: the pattern rests (next block)
    float loopPeak = 0.0f;                                          // the loudest the loop recorded (a silent loop replaces nothing)
    bool allNotesOff = false;                                       // MIDI All Notes Off / All Sound Off came in (audio thread)
    std::atomic<bool> loopReplacingNow { false };
    juce::AudioBuffer<float> loopInput;           // the sidechain, copied before the engine writes the outputs
    groovebox::Limiter loopLimiter;
    int loops = 0;


    std::atomic<bool> ownClock { false };
    std::atomic<bool> hostPlaying { false }, hostTempo { false };
    std::atomic<double> currentBpm { 120.0 };
    std::atomic<int> lastNote { -1 };
    std::atomic<float> lastVelocity { 0.0f };
    std::atomic<std::uint32_t> notesReceived { 0 }, notesSent { 0 };
    std::atomic<double> preparedRate { 0.0 };
    std::atomic<int> preparedBlock { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RhythmicAcidProcessor)
};

} // namespace oap
