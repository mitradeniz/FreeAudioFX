#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/RhythmicAcidProcessor.h"

#include <array>
#include <memory>
#include <vector>

namespace oap::ui
{

//==============================================================================
/** Rhythmic Acid's phase 0 editor: a test panel that shows what the host does
    with the plugin - the clock, every channel's output, the sidechain input,
    MIDI in and out, and keys from the computer keyboard. The real panel comes
    in phase 5. */
class RhythmicAcidEditor : public juce::AudioProcessorEditor,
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

    /** Reads the processor's state (the timer calls it; tests may too). */
    void refresh();

    /** The note a key plays with the default key map (Turkish Q and US layouts), or -1. */
    static int noteForKey (const juce::KeyPress&) noexcept;

private:
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct ChannelControls
    {
        juce::TextButton own { "OWN" }, mute { "M" };
        std::unique_ptr<ButtonAttachment> ownAttachment, muteAttachment;
        std::uint32_t lastCount = 0;
        float light = 0.0f;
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
    juce::Rectangle<int> tileBounds (int channel) const;

    RhythmicAcidProcessor& processor;
    Look look;
    std::array<ChannelControls, groovebox::activeChannels> channels;
    juce::TextButton playButton { "PLAY OWN CLOCK" }, patternButton { "TEST PATTERN" }, midiOutButton { "SEND TEST NOTES" };

    RhythmicAcidProcessor::Transport transport;
    RhythmicAcidProcessor::MidiMonitor midi;
    float sidechainLevel = 0.0f;
    std::vector<HeldKey> heldKeys;
    juce::String hostName, wrapperName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RhythmicAcidEditor)
};

} // namespace oap::ui
