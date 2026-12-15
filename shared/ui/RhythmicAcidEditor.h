#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/RhythmicAcidProcessor.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace oap::ui
{

//==============================================================================
/** Rhythmic Acid's working panel until the real one arrives in phase 5: the
    clock and the 16 patterns, the channels (with their outputs), a step
    sequencer for one channel at a time with a step inspector (note, velocity,
    length, probability, micro timing, retrigs, accent, slide and parameter
    locks), Euclidean rhythms and swing, the selected channel's sound, the
    sampler (its sample with the slices, loading, recording, resampling), and
    the host checks of phase 0 (the sidechain, MIDI and the computer keyboard). */
class RhythmicAcidEditor : public juce::AudioProcessorEditor,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer
{
public:
    explicit RhythmicAcidEditor (RhythmicAcidProcessor&);
    ~RhythmicAcidEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    /** Reads the processor's state (the timer calls it; tests may too). */
    void refresh();

    /** The note a key plays with the default key map (Turkish Q and US layouts), or -1. */
    static int noteForKey (const juce::KeyPress&) noexcept;

    // For tests: what the panel is editing.
    int getSelectedChannel() const noexcept { return channel; }
    int getSelectedStep() const noexcept    { return selectedStep; }
    /** Clicks a step button of the current page (0-15), as the mouse would. */
    void clickStep (int button, bool selectOnly = false);
    void selectChannel (int index);
    /** Loads a sample as dropping the file on the panel would; the message is what the panel shows. */
    bool loadSample (const juce::File&);
    juce::String getSamplerMessage() const { return samplerMessage; }

private:
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct ChannelControls
    {
        juce::TextButton own { "OWN" }, mute { "M" };
        std::unique_ptr<ButtonAttachment> ownAttachment, muteAttachment;
        std::uint32_t lastCount = 0;
        float light = 0.0f;
    };

    /** One of a step's four parameter lock slots: which setting, and its value. */
    struct LockRow
    {
        juce::ComboBox param;
        juce::Slider slider;
    };

    struct HeldKey
    {
        int keyCode = 0, note = 0;
    };

    /** Smaller, bold button text. */
    struct Look : juce::LookAndFeel_V4
    {
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    };

    void timerCallback() override { refresh(); }
    void releaseKeys();
    void updateInspector();
    void editStep (const std::function<void (groovebox::Step&)>&);
    void editTrack (const std::function<void (groovebox::Track&)>&);
    int lastNoteOfTrack() const;
    void attachSound();
    juce::String valueText (int param, double normalised) const;
    void refreshSampler();
    void paintSampler (juce::Graphics&);
    void changeSampler (const std::function<void (groovebox::SamplerSettings&)>&);
    void record (groovebox::Recorder::Source);

    juce::Rectangle<int> tileBounds (int channel) const;
    juce::Rectangle<int> patternBounds (int index) const;
    juce::Rectangle<int> stepBounds (int button) const;
    juce::Rectangle<int> pageBounds (int page) const;

    RhythmicAcidProcessor& processor;
    Look look;
    std::array<ChannelControls, groovebox::activeChannels> channels;
    juce::TextButton playButton { "PLAY OWN CLOCK" }, midiOutButton { "SEND MIDI" };

    // Sequencer
    juce::TextButton lengthDown { "-" }, lengthUp { "+" }, speedDown { "<" }, speedUp { ">" }, clearButton { "CLEAR" },
                     euclidButton { "EUCLID" };
    juce::Slider pulsesSlider, stepsSlider, rotationSlider, swingSlider;

    // Step inspector
    juce::TextButton trigButton { "TRIG" }, accentButton { "ACCENT" }, slideButton { "SLIDE" };
    juce::Slider noteSlider, velocitySlider, lengthSlider, probabilitySlider, microSlider, retrigSlider, rateSlider;
    std::array<LockRow, groovebox::maxLocks> lockRows;

    // The selected channel's sound
    std::array<juce::Slider, groovebox::numParams> soundKnobs;
    std::array<std::unique_ptr<SliderAttachment>, groovebox::numParams> soundAttachments;
    int attachedChannel = -1;

    // The sampler
    juce::TextButton loadButton { "LOAD" }, recordButton { "REC IN" }, resampleButton { "RESAMPLE" },
                     slicesDown { "-" }, slicesUp { "+" }, reverseButton { "REVERSE" }, toStepsButton { "SLICES TO STEPS" };
    juce::ComboBox barsBox, stretchBox;
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<std::pair<float, float>> waveform;   // lowest and highest value per pixel column
    std::uint32_t shownSampleVersion = 0xffffffffu;
    juce::String sampleName, samplerMessage;
    double sampleSeconds = 0.0;
    groovebox::SamplerSettings samplerSettings;
    groovebox::Recorder::State recorderState = groovebox::Recorder::State::idle;

    groovebox::Pattern pattern;      // a copy of the pattern being edited
    int editing = 0, channel = 4, selectedStep = 0, page = 0;
    bool updating = false;

    RhythmicAcidProcessor::Transport transport;
    RhythmicAcidProcessor::MidiMonitor midi;
    float sidechainLevel = 0.0f;
    std::vector<HeldKey> heldKeys;
    juce::String hostName, wrapperName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RhythmicAcidEditor)
};

} // namespace oap::ui
