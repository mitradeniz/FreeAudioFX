#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "groovebox/GrooveboxEngine.h"

#include <array>
#include <atomic>

namespace oap
{

//==============================================================================
/** Rhythmic Acid, the groovebox: an instrument with one stereo output per
    channel, a sidechain input and MIDI in and out.

    Phase 0 is a host test build: the engine plays test tones, and the editor
    shows what the host does with the outputs, the sidechain, MIDI and the
    computer keyboard. The parameter and bus layout is the final one (12
    channels), so projects made with it keep working.

    Outputs: bus 0 is the main mix; buses 1-12 belong to channels 1-12. A channel
    plays on its own bus when its Output parameter says so and the host has the
    bus enabled; otherwise it plays on the main mix. */
class RhythmicAcidProcessor : public juce::AudioProcessor,
                              private juce::VST3ClientExtensions
{
public:
    static constexpr int numChannels = groovebox::maxChannels;

    RhythmicAcidProcessor();
    ~RhythmicAcidProcessor() override = default;

    juce::AudioProcessorValueTreeState& getParameters() noexcept { return parameters; }

    /** Parameter IDs of a channel (index 0-11). They never change. */
    static juce::String levelId (int channel)  { return "ch" + juce::String (channel + 1) + "_level"; }
    static juce::String panId (int channel)    { return "ch" + juce::String (channel + 1) + "_pan"; }
    static juce::String muteId (int channel)   { return "ch" + juce::String (channel + 1) + "_mute"; }
    static juce::String outputId (int channel) { return "ch" + juce::String (channel + 1) + "_out"; }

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

    struct Transport
    {
        bool hostPlaying = false, hostTempo = false, clockRunning = false, ownClock = false;
        double bpm = 120.0, beat = 0.0;
        double sampleRate = 0.0;
        int blockSize = 0;
    };
    Transport getTransport() const noexcept;

    void setTestPattern (bool on) noexcept       { testPattern = on; }
    bool getTestPattern() const noexcept         { return testPattern.load(); }

    /** Sends a MIDI note on every step the test pattern plays (MIDI channel = groovebox channel). */
    void setMidiOutTest (bool on) noexcept       { midiOutTest = on; }
    bool getMidiOutTest() const noexcept         { return midiOutTest.load(); }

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

    /** Plays a note from the computer keyboard; it reaches the audio thread with the next block. */
    void playKeyNote (int note, float velocity, bool on) noexcept;

    /** The last key the editor received, for the keyboard test (message thread only;
        kept here so that it survives closing the editor). */
    juce::String lastKey;

    //==============================================================================
    const juce::String getName() const override { return "OAP Rhythmic Acid"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.5; }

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
    };

    struct PendingOff
    {
        int channel = 1, note = 60, samplesLeft = 0;
    };

    static BusesProperties makeBuses();
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // The sidechain is an auxiliary input, not the main one (VST3).
    bool getPluginHasMainInput() const override { return false; }

    groovebox::Settings readSettings() const noexcept;
    groovebox::Timing readTiming() noexcept;
    void collectNotes (const juce::MidiBuffer&, int numSamples) noexcept;
    void writeMidiOut (juce::MidiBuffer&, int numSamples) noexcept;

    juce::AudioProcessorValueTreeState parameters;
    groovebox::Engine engine;

    struct ChannelParameters
    {
        std::atomic<float>* level = nullptr;
        std::atomic<float>* pan = nullptr;
        std::atomic<float>* mute = nullptr;
        std::atomic<float>* output = nullptr;
    };
    std::array<ChannelParameters, numChannels> channelParameters {};
    std::atomic<float>* masterLevel = nullptr;
    std::atomic<float>* tempo = nullptr;

    std::array<groovebox::Note, groovebox::maxNotesPerBlock> notes {};
    int numNotes = 0;

    juce::AbstractFifo keyFifo { 128 };
    std::array<KeyNote, 128> keyNotes {};

    std::array<PendingOff, 64> pendingOffs {};
    int numPendingOffs = 0;

    std::atomic<bool> testPattern { true }, midiOutTest { false }, ownClock { false };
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
