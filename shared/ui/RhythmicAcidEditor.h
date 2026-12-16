#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/RhythmicAcidProcessor.h"

#include <array>
#include <functional>
#include <map>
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
    sampler (its sample with the slices, loading, recording, resampling), the
    mix (delay, reverb, ducking, compressor, limiter, the input channel), and
    the host checks of phase 0 (the sidechain, MIDI and the computer keyboard). */
class RhythmicAcidPanel : public juce::Component,
                          public juce::FileDragAndDropTarget,
                          private juce::Timer
{
public:
    static constexpr int panelWidth = 1200, panelHeight = 900;

    explicit RhythmicAcidPanel (RhythmicAcidProcessor&);
    ~RhythmicAcidPanel() override;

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

    /** The note an offset of the keyboard (0 = the octave's C) plays on a channel. */
    int noteFor (int channel, int offset) const noexcept;
    /** Shows the key map on top of the panel (also while Tab is held). */
    void showKeyOverlay (bool);
    bool isKeyOverlayShown() const noexcept;
    /** Opens or closes the full key map page. */
    void showKeyPage (bool);

    // For tests: what the panel is editing.
    int getSelectedChannel() const noexcept { return channel; }
    int getSelectedStep() const noexcept    { return selectedStep; }
    /** Clicks a step button of the current page (0-15), as the mouse would. */
    void clickStep (int button, bool selectOnly = false);
    void selectChannel (int index);
    /** Loads a sample as dropping the file on the panel would; the message is what the panel shows. */
    bool loadSample (const juce::File&);
    juce::String getSamplerMessage() const { return samplerMessage; }
    /** Shows the sampler (0), the mix (1), the keyboard and live recording (2), funny mode (3), performing (4), the song (5) or outside gear (6) in the bottom strip. */
    void showBottom (int tab);

private:
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct ChannelControls
    {
        juce::TextButton own { "OWN" }, solo { "S" }, mute { "M" };
        std::unique_ptr<ButtonAttachment> ownAttachment, soloAttachment, muteAttachment;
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
        int keyCode = 0, note = 0, channel = -1;
    };

    class Keyboard;
    class Overlay;
    class KeyPage;
    class XYPad;
    struct Badge
    {
        juce::Rectangle<int> area;
        juce::String text;
        juce::Colour colour;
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
    void paintMix (juce::Graphics&);
    void paintPlay (juce::Graphics&);
    void paintFunny (juce::Graphics&);
    void paintPerform (juce::Graphics&);
    void paintSong (juce::Graphics&);
    void paintExternal (juce::Graphics&);
    juce::Rectangle<int> songBounds (int index) const { return { 36 + index * 70, 800, 64, 38 }; }
    void setParameter (const juce::String& id, float normalised);
    void triggerKey (const juce::String& key, int keyCode, bool down);
    std::vector<Badge> badges() const;
    void showControlMenu (juce::Component&, const juce::String& parameterId);
    juce::String parameterOf (juce::Component*) const;
    void mouseUp (const juce::MouseEvent&) override;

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

    // The mix
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    juce::TextButton samplerTab { "SAMPLER" }, mixTab { "MIX" }, playTab { "PLAY" }, limiterButton { "LIMITER" };
    juce::ComboBox delayTypeBox, delayTimeBox, reverbTypeBox;
    std::array<juce::Slider, 10> mixKnobs;   // feedback, tone, decay, tone, release, comp, input level, pan, delay, reverb
    juce::Slider inputDuckKnob;
    std::vector<std::unique_ptr<SliderAttachment>> mixKnobAttachments;   // (after the sliders: destroyed before them)
    std::vector<std::unique_ptr<ComboAttachment>> mixBoxAttachments;
    std::unique_ptr<ButtonAttachment> limiterAttachment;
    int bottomTab = 0;

    // Playing live, key map, projects
    std::unique_ptr<Keyboard> keyboard;
    std::unique_ptr<Overlay> overlay;
    std::unique_ptr<KeyPage> keyPage;
    juce::TextButton octaveDown { "OCT -" }, octaveUp { "OCT +" }, recordButton2 { "REC" }, scaleLockButton { "SCALE LOCK" },
                     keyMapButton { "KEY MAP" }, fullMapButton { "FULL MAP" }, saveButton { "SAVE" }, openButton { "OPEN" };
    juce::Slider quantizeKnob;
    juce::ComboBox rootBox, scaleBox;
    std::unique_ptr<SliderAttachment> quantizeAttachment;
    std::unique_ptr<ButtonAttachment> recordAttachment, scaleLockAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> rootAttachment, scaleAttachment;
    std::map<juce::Component*, juce::String> controlParameters;   // for MIDI learn

    // Funny mode
    juce::TextButton funnyTab { "FUNNY" }, funnyButton { "FUNNY MODE" }, keyFollowButton { "KEY FOLLOW" }, echoButton { "ECHO" },
                     tempoLockButton { "TEMPO LOCK" };
    std::array<juce::Slider, 3> funnySliders;   // hits, energy, space
    std::vector<std::unique_ptr<ButtonAttachment>> funnyButtonAttachments;
    std::vector<std::unique_ptr<SliderAttachment>> funnySliderAttachments;
    groovebox::Listening listening;

    // Performing
    juce::TextButton performTab { "PERFORM" }, songTab { "SONG" }, stutterButton { "STUTTER" }, tapeStopButton { "TAPE STOP" },
                     fillButton { "FILL" }, storeAButton { "STORE A" }, storeBButton { "STORE B" }, songModeButton { "SONG MODE" },
                     songAddButton { "ADD" }, songDeleteButton { "DELETE" }, songLessButton { "x -" }, songMoreButton { "x +" },
                     songClearButton { "CLEAR" }, randomButton { "RANDOM" };
    juce::ComboBox stutterBox, sceneABox, sceneBBox, conditionBox;
    juce::Slider crossfader, buildUpSlider, resonanceKnob;
    std::unique_ptr<XYPad> xyPad;
    std::vector<std::unique_ptr<ButtonAttachment>> performButtonAttachments;
    std::vector<std::unique_ptr<SliderAttachment>> performSliderAttachments;
    std::vector<std::unique_ptr<ComboAttachment>> performBoxAttachments;
    std::array<groovebox::SongEntry, groovebox::maxSongEntries> song {};
    int songLength = 0, songSelected = -1;
    std::array<bool, groovebox::numScenes> sceneStored {};

    // Outside gear
    juce::TextButton externalTab { "EXT" }, thruButton { "MIDI THRU" }, clockOutButton { "CLOCK OUT" }, clockInButton { "CLOCK IN" };
    juce::ComboBox midiOutBox, cvChannelBox, cvScaleBox;
    std::array<juce::TextButton, groovebox::activeChannels> outsideButtons;
    std::vector<std::unique_ptr<ButtonAttachment>> externalButtonAttachments;
    std::vector<std::unique_ptr<ComboAttachment>> externalBoxAttachments;
    std::uint32_t lastOnsets = 0;
    float onsetLight = 0.0f;
    juce::String projectMessage;
    bool tabHeld = false;

    groovebox::Pattern pattern;      // a copy of the pattern being edited
    int editing = 0, channel = 4, selectedStep = 0, page = 0;
    bool updating = false;

    RhythmicAcidProcessor::Transport transport;
    RhythmicAcidProcessor::MidiMonitor midi;
    float sidechainLevel = 0.0f;
    std::vector<HeldKey> heldKeys;
    juce::String hostName, wrapperName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RhythmicAcidPanel)
};

//==============================================================================
/** The plugin window: the panel, scaled to the window's size (drag the corner). */
class RhythmicAcidEditor : public juce::AudioProcessorEditor
{
public:
    explicit RhythmicAcidEditor (RhythmicAcidProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

    RhythmicAcidPanel& getPanel() noexcept { return panel; }

    // For tests and the snapshot tool (the panel does the work)
    void refresh()                                  { panel.refresh(); }
    bool keyPressed (const juce::KeyPress& k) override { return panel.keyPressed (k); }
    int getSelectedChannel() const noexcept         { return panel.getSelectedChannel(); }
    int getSelectedStep() const noexcept            { return panel.getSelectedStep(); }
    void clickStep (int button, bool selectOnly = false) { panel.clickStep (button, selectOnly); }
    void selectChannel (int index)                  { panel.selectChannel (index); }
    bool loadSample (const juce::File& f)           { return panel.loadSample (f); }
    juce::String getSamplerMessage() const          { return panel.getSamplerMessage(); }
    void showBottom (int tab)                       { panel.showBottom (tab); }

private:
    RhythmicAcidProcessor& processor;
    RhythmicAcidPanel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RhythmicAcidEditor)
};

} // namespace oap::ui
