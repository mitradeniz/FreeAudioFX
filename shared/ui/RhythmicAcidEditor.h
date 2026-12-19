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
/** The app's icon: the disk of Ra with the Eye of Ra on it, on a matte black tile (drawn to any size). */
void drawRhythmicAcidIcon (juce::Graphics&, juce::Rectangle<float> area);

/** Rhythmic Acid's panel, top to bottom: the transport (PLAY, REC, LOOP), a
    small screen with the state of everything, and the 16 patterns; the
    channels; the step sequencer of the selected channel; one page at a time
    for that channel (SOUND in four pages of knobs, STEP, TRACK); and a strip
    for playing (PLAY, LOOP, PERFORM, SONG, SAMPLER, MIX, FUNNY, EXT). Two
    sun disks of Ra burn softly in the top corners and flare on the beat. */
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
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override;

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
    /** The page over the panel: 0 none (the panel), 1 the MIXER (every channel's sends, pan, fader, meter, mute,
        solo and output), 2 the SESSION grid (clips), 3 the ARRANGEment, 4 AUDIO (quality, output, sound card, CPU),
        5 the ACID BOX (the acid line as the classic bassline boxes write it). */
    void showView (int);
    int getView() const noexcept { return view; }
    void showMixer (bool show) { showView (show ? 1 : 0); }
    bool isMixerShown() const noexcept { return view == 1; }

    // For tests: what the panel is editing.
    int getSelectedChannel() const noexcept { return channel; }
    int getSelectedStep() const noexcept    { return selectedStep; }
    /** Clicks a step button of the current page (0-15), as the mouse would. */
    void clickStep (int button, bool selectOnly = false);
    /** The sequencer showing every channel's track, one under the other (ALL TRACKS), or the selected one's. */
    void showAllTracks (bool all);
    bool isShowingAllTracks() const noexcept { return allTracks; }
    /** A mouse gesture on the steps of the page shown, as the mouse would make it: press on one, drag over the
        others to another, let go (with the right button: clearing). In ALL TRACKS, on that channel's row. */
    void dragOverSteps (int channel, int fromButton, int toButton, bool rightButton);
    /** Moves the selected channel's track one step later (+1) or earlier (-1), round its length. */
    void shiftTrack (int direction);
    int getPage() const noexcept { return page; }
    void selectChannel (int index);
    /** Loads a sample as dropping the file on the panel would; the message is what the panel shows. */
    bool loadSample (const juce::File&);
    juce::String getSamplerMessage() const { return samplerMessage; }
    /** Shows the sampler (0), the mix (1), the keyboard and live recording (2), funny mode (3), performing (4), the song (5),
        outside gear (6) or the looper (7) in the bottom strip. */
    void showBottom (int tab);
    /** Shows the selected channel's SOUND (0, with one of its pages: 0 synth, 1 filter, 2 LFOs, 3 FX), STEP (1) or TRACK (2). */
    void showMiddle (int tab, int soundPage = -1);
    /** Key learn: the next key pressed does this (a parameter, a pattern, a step ...); `what` names it on the screen. */
    void learnKey (const KeyAction& action, const juce::String& what);
    bool isLearningKey() const noexcept { return learningKey; }
    /** The PLAY strip's surface for the selected channel: the names on its pads and buttons ("RIBBON" for the ribbon),
        and a finger pressing (or letting go of) the one with this name. */
    juce::StringArray getPlaySurfaceLabels() const;
    bool tapPlaySurface (const juce::String& label, bool down);
    /** The ACID BOX (view 5): the channel it shows (-1: none plays the acid line); a click on a cell (row: 0 the
        step, 1 NOTE, 2 UP, 3 DOWN, 4 ACCENT, 5 SLIDE, 6 GATE; button 0-15 of its page; the right button: a
        rest); a key of its keyboard (0 = C .. 12 = C); RUN / STOP, GENERATE, UNDO; a slot of the chain (a
        pattern, or below 0: the chain ends there); WRITE or TRANSPOSE with the keyboard. */
    int getAcidBoxChannel() const;
    void clickAcidBox (int row, int button, bool right = false);
    void pressAcidBoxKey (int semitone, bool down);
    void acidBoxRun();
    void acidBoxGenerate();
    void acidBoxUndo();
    void setAcidBoxChainSlot (int slot, int chosen);
    void setAcidBoxTransposing (bool);
    /** Why a channel cannot be heard ("LEVEL OFF", "MUTED", "NOT IN SOLO", "OUTSIDE ONLY"), or nothing. */
    juce::String silentReason (int channel) const;

    /** A channel's instrument; its name as the panel shows it ("ACID", "ACID 2" when there are two, "EMPTY");
        its colour (the instrument's). */
    groovebox::Role instrumentOf (int channel) const noexcept;
    juce::String nameOf (int channel) const;
    juce::Colour colourOf (int channel) const noexcept;
    /** Puts an instrument on a channel (as its tile's menu does) and selects the channel. */
    void chooseInstrument (int channel, groovebox::Role);

private:
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct ChannelControls
    {
        juce::TextButton own { "OWN OUTPUT" }, solo { "S" }, mute { "M" };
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
        int release = 0;   // what letting go does besides the note: 1 the loop switch comes up, 2 the repeat ends,
                           // 3 the parameter `target` goes off, 4 it goes back to `restore`
        juce::String target;
        float restore = 0.0f;
    };

    /** The sun disk of Ra in a corner: its flames flicker, it flares on the kick and burns red while recording. */
    struct Sun
    {
        juce::Point<float> centre;
        float pulse = 0.0f, time = 0.0f;
    };

    class Keyboard;
    class Overlay;
    class KeyPage;
    class MixerPage;
    class SessionPage;
    class ArrangePage;
    class AudioPage;
    class AcidBoxPage;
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
        Look();
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    };

    void timerCallback() override { refresh(); }
    /** Lets go of the keys that came up (all of them: also those whose key-up went to another window). */
    void releaseKeys (bool all = false);
    /** The transport's LOOP and its key: record, play, stop. */
    void pressLoop();
    void updateInspector();
    void editStep (const std::function<void (groovebox::Step&)>&);
    void editTrack (const std::function<void (groovebox::Track&)>&);
    int lastNoteOfTrack() const;
    int lastNoteOfTrack (int channel, int around) const;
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
    void paintLoop (juce::Graphics&);
    void paintScreen (juce::Graphics&, juce::Rectangle<int>);
    void paintMiddle (juce::Graphics&);
    void paintSun (juce::Graphics&, const Sun&) const;
    void updateSuns();
    void updateLed();
    void paintLed (juce::Graphics&);
    void setScreenMode (int mode);
    void showScreenMenu();
    static juce::Rectangle<int> ledBounds() { return { 34, 142, 258, 64 }; }
    void flash (const juce::String& message);
    void layoutMiddle();
    void showStyleMenu();
    juce::Rectangle<int> songBounds (int index) const { return { 36 + index * 70, 800, 64, 38 }; }
    void setParameter (const juce::String& id, float normalised);
    void triggerKey (const juce::String& key, int keyCode, bool down);
    std::vector<Badge> badges() const;
    void showControlMenu (juce::Component&, const juce::String& parameterId);
    juce::String parameterOf (juce::Component*) const;

    juce::Rectangle<int> tileBounds (int channel) const;
    juce::Rectangle<int> instrumentArrowBounds (int channel) const;   // a tile's arrow: its instrument menu
    void showInstrumentMenu (int channel);
    void updateInstruments();   // names, colours and controls after the instruments changed
    juce::Rectangle<int> patternBounds (int index) const;
    juce::Rectangle<int> stepBounds (int button) const;
    juce::Rectangle<int> pageBounds (int page) const;
    // ALL TRACKS: a channel's row of steps and its name
    static juce::Rectangle<int> rowStepBounds (int channel, int button) { return { 132 + juce::roundToInt (button * 65.5), 374 + channel * 31, 62, 28 }; }
    static juce::Rectangle<int> rowNameBounds (int channel)            { return { 32, 374 + channel * 31, 94, 28 }; }
    static juce::Rectangle<int> sequencerArea (bool all)               { return { 20, 342, 1160, all ? 420 : 160 }; }
    static juce::Rectangle<int> bpmBounds()                            { return { 451, 77, 120, 46 }; }   // the tempo on the screen
    std::pair<int, int> stepAt (juce::Point<int>) const;   // (channel, button) under the mouse, or (-1, -1)
    bool stepIsOn (int channel, int index) const;
    void pressStep (int channel, int button, const juce::ModifierKeys&);
    void dragStep (juce::Point<int>);
    void releaseStep();
    void setStepOn (int channel, int index, bool on);
    void moveStep (int channel, int from, int to);
    void showStepMenu (int button);
    void paintAllTracks (juce::Graphics&);
    void paintMoveGhost (juce::Graphics&, int channel);
    void editTempo();
    juce::Rectangle<int> knobBounds (int slot) const;

    RhythmicAcidProcessor& processor;
    Look look;
    std::array<ChannelControls, groovebox::maxChannels> channels;
    juce::TextButton playButton { "PLAY" }, midiOutButton { "SEND MIDI" }, recButton { "REC" }, loopButton { "LOOP" };

    // The middle: SOUND (in pages), STEP, TRACK
    juce::TextButton soundTab { "SOUND" }, stepTab { "STEP" }, trackTab { "TRACK" };
    std::array<juce::TextButton, 4> soundPageButtons;
    int midTab = 0, soundPage = 0;

    // Looping (the LOOP strip) and the timing help (PLAY)
    juce::TextButton loopTab { "LOOP" }, loopMain { "LOOP" }, loopStop { "STOP" }, loopUndo { "UNDO" }, loopClear { "CLEAR" },
                     loopToSampler { "TO SAMPLER" }, undoRecButton { "UNDO" }, timingHelpButton { "TIMING HELP" };
    std::array<juce::TextButton, 3> repeatButtons;
    juce::ComboBox loopSourceBox, loopLengthBox;
    juce::Slider loopLevelKnob, timingWindowSlider;
    std::vector<std::unique_ptr<ButtonAttachment>> loopButtonAttachments;
    std::vector<std::unique_ptr<SliderAttachment>> loopSliderAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> loopBoxAttachments;
    looper::Status loopStatus;
    groovebox::TimingReport timing;
    juce::String loopMessage, flashText;
    juce::uint32 flashUntil = 0;
    juce::TextButton loopReplacesButton { "REPLACES PATTERN" }, allLengths[3], styleMenuButton { "STYLE" };
    std::unique_ptr<ButtonAttachment> loopReplacesAttachment;   // (after its button: destroyed before it)

    groovebox::Roles shownRoles {};   // the instruments the panel shows (refresh notices changes)

    // Key learn
    KeyAction keyLearnAction;
    juce::String keyLearnWhat;
    bool learningKey = false;

    // The sequencer's gestures: painting, clearing, moving a step; the pages turned by the wheel; the tempo dragged
    struct StepGesture
    {
        enum Mode { none, paint, erase, pressedOn, move };
        Mode mode = none;
        int channel = -1, origin = -1, target = -1;
    };
    StepGesture stepGesture;
    bool allTracks = false, draggingTempo = false;
    float wheelTurned = 0.0f, tempoAtPress = 120.0f;
    juce::TextButton allTracksButton { "ALL TRACKS" }, shiftLeftButton { "<" }, shiftRightButton { ">" };
    std::unique_ptr<juce::TextEditor> tempoEditor;

    // The suns of Ra in the top corners
    std::array<Sun, 2> suns;
    juce::Random random;

    // The LED screen in the transport: the picture (one pixel per dot) and the black around round dots
    groovebox::LedScene ledScene;
    juce::Image ledFrame, ledMask;
    std::uint64_t ledKicks = 0, ledSnares = 0, ledHats = 0;   // the kicks', snares' and hats' triggers counted so far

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
    groovebox::Role attachedRole = groovebox::Role::reserved;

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
    std::unique_ptr<MixerPage> mixerPage;
    std::unique_ptr<SessionPage> sessionPage;
    std::unique_ptr<ArrangePage> arrangePage;
    std::unique_ptr<AudioPage> audioPage;
    std::unique_ptr<AcidBoxPage> acidBoxPage;
    juce::TextButton mixerButton { "MIXER" }, sessionButton { "SESSION" }, arrangeButton { "ARRANGE" }, audioButton { "AUDIO" }, acidBoxButton { "ACID BOX" };
    int view = 0;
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
                     tempoLockButton { "TEMPO LOCK" }, chordsButton { "CHORDS" }, buildButton { "BUILD" };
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
    std::array<juce::TextButton, groovebox::maxChannels> outsideButtons;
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
class RhythmicAcidEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit RhythmicAcidEditor (RhythmicAcidProcessor&);

    /** On a phone the panel fills the screen's width (big enough to touch) and a rail of buttons on the right
        moves the view between its parts; ALL shows the whole panel. Tablets and desktops show it whole. */
    enum Section { sectionTop, sectionSteps, sectionPlay, sectionAll, numSections };
    void showSection (int section, bool animate = true);
    int getSection() const noexcept                 { return section; }
    bool isCompact() const noexcept                 { return compact; }
    /** The compact layout is used on iOS and Android; tests switch it on elsewhere. */
    void setCompactLayoutAllowed (bool allowed)     { compactAllowed = allowed; resized(); }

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
    void timerCallback() override;
    void placePanel();
    float topRowOf (int which) const noexcept;

    RhythmicAcidProcessor& processor;
    RhythmicAcidPanel panel;

    std::array<juce::TextButton, numSections> sectionButtons;
   #if JUCE_IOS || JUCE_ANDROID
    bool compactAllowed = true;
   #else
    bool compactAllowed = false;
   #endif
    bool compact = false;
    int section = sectionTop;
    juce::Rectangle<int> viewArea;     // where the panel shows (the editor without the rail and the notch)
    float viewScale = 1.0f, viewY = 0.0f, targetY = 0.0f;   // the panel's scale, and its row at the top of the view

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RhythmicAcidEditor)
};

} // namespace oap::ui
