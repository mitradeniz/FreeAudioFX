#include "RhythmicAcidEditor.h"

#include <cmath>

namespace oap::ui
{
namespace
{
const juce::Colour background (0xff0b0f18), panelTop (0xff111827), panelBottom (0xff0a0e16), line (0xff1f2a3d);
const juce::Colour text (0xffd9e1f2), dim (0xff7d8aa6), lime (0xffb6ff2e), cyan (0xff2ec5ff), pink (0xffff2e88);

const juce::Colour channelColours[groovebox::activeChannels] = {
    juce::Colour (0xffff5a36), juce::Colour (0xffff2e88), juce::Colour (0xffffd23f), juce::Colour (0xffff9f1c),
    juce::Colour (0xffb6ff2e), juce::Colour (0xff2ec5ff), juce::Colour (0xff9b6bff), juce::Colour (0xff2effc4)
};

constexpr int editorWidth = 960, editorHeight = 640;

juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

/** Note name the way Live and most DAWs show it (C3 = 60). */
juce::String noteName (int note)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[note % 12]) + juce::String (note / 12 - 2);
}

void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour accent)
{
    const auto rf = r.toFloat();
    g.setGradientFill (juce::ColourGradient (panelTop, rf.getX(), rf.getY(), panelBottom, rf.getX(), rf.getBottom(), false));
    g.fillRoundedRectangle (rf, 10.0f);
    g.setColour (line);
    g.drawRoundedRectangle (rf.reduced (0.5f), 10.0f, 1.5f);

    if (title.isNotEmpty())
    {
        g.setColour (accent);
        g.fillRect (r.getX() + 16, r.getY() + 20, 12, 2);
        g.setColour (dim);
        g.setFont (font (11.0f, true));
        g.drawText (title, r.getX() + 34, r.getY() + 12, r.getWidth() - 50, 18, juce::Justification::centredLeft);
    }
}

void styleButton (juce::TextButton& b, juce::Colour on)
{
    b.setClickingTogglesState (true);
    b.setWantsKeyboardFocus (false);
    b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff111724));
    b.setColour (juce::TextButton::buttonOnColourId, on.withAlpha (0.28f));
    b.setColour (juce::TextButton::textColourOffId, dim);
    b.setColour (juce::TextButton::textColourOnId, on);
}
} // namespace

//==============================================================================
juce::Font RhythmicAcidEditor::Look::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font (juce::jmin (12.5f, (float) buttonHeight * 0.45f), true);
}

RhythmicAcidEditor::RhythmicAcidEditor (RhythmicAcidProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&look);
    hostName = juce::PluginHostType().getHostDescription();
    wrapperName = juce::AudioProcessor::getWrapperTypeDescription (p.wrapperType);

    styleButton (playButton, lime);
    styleButton (patternButton, lime);
    styleButton (midiOutButton, cyan);
    playButton.onClick = [this] { processor.setOwnClockRunning (playButton.getToggleState()); };
    patternButton.onClick = [this] { processor.setTestPattern (patternButton.getToggleState()); };
    midiOutButton.onClick = [this] { processor.setMidiOutTest (midiOutButton.getToggleState()); };
    for (auto* b : { &playButton, &patternButton, &midiOutButton })
        addAndMakeVisible (*b);

    for (int c = 0; c < groovebox::activeChannels; ++c)
    {
        auto& ch = channels[(size_t) c];
        styleButton (ch.own, channelColours[c]);
        styleButton (ch.mute, juce::Colour (0xffffd23f));
        ch.ownAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::outputId (c), ch.own);
        ch.muteAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::muteId (c), ch.mute);
        ch.lastCount = processor.getTriggerCount (c);
        addAndMakeVisible (ch.own);
        addAndMakeVisible (ch.mute);
    }

    setWantsKeyboardFocus (true);
    setSize (editorWidth, editorHeight);
    refresh();
    startTimerHz (30);
}

RhythmicAcidEditor::~RhythmicAcidEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
    for (const auto& held : heldKeys)
        processor.playKeyNote (held.note, 0.0f, false);
}

juce::Rectangle<int> RhythmicAcidEditor::tileBounds (int channel) const
{
    return { 36 + channel * 112, 236, 102, 156 };
}

void RhythmicAcidEditor::resized()
{
    playButton.setBounds (604, 98, 158, 30);
    patternButton.setBounds (772, 98, 152, 30);
    midiOutButton.setBounds (336, 568, 180, 34);

    for (int c = 0; c < groovebox::activeChannels; ++c)
    {
        const auto tile = tileBounds (c);
        channels[(size_t) c].own.setBounds (tile.getX() + 8, tile.getBottom() - 36, tile.getWidth() - 50, 28);
        channels[(size_t) c].mute.setBounds (tile.getRight() - 38, tile.getBottom() - 36, 30, 28);
    }
}

void RhythmicAcidEditor::mouseDown (const juce::MouseEvent&)
{
    grabKeyboardFocus();
}

//==============================================================================
void RhythmicAcidEditor::refresh()
{
    transport = processor.getTransport();
    midi = processor.getMidiMonitor();

    const float peak = processor.takeSidechainPeak();
    sidechainLevel = std::max (peak, sidechainLevel * 0.85f);

    for (int c = 0; c < groovebox::activeChannels; ++c)
    {
        auto& ch = channels[(size_t) c];
        const auto count = processor.getTriggerCount (c);
        ch.light = count != ch.lastCount ? 1.0f : ch.light * 0.8f;
        ch.lastCount = count;
    }

    playButton.setToggleState (processor.getOwnClockRunning(), juce::dontSendNotification);
    patternButton.setToggleState (processor.getTestPattern(), juce::dontSendNotification);
    midiOutButton.setToggleState (processor.getMidiOutTest(), juce::dontSendNotification);
    repaint();
}

//==============================================================================
int RhythmicAcidEditor::noteForKey (const juce::KeyPress& key) noexcept
{
    if (key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown())
        return -1; // shortcuts belong to the host

    auto c = key.getTextCharacter();
    if (c == 0)
        c = (juce::juce_wchar) key.getKeyCode();
    c = juce::CharacterFunctions::toLowerCase (c);

    // Live's layout: the home row plays white keys, the row above the black keys.
    // "i" is the key right of "ş" on Turkish Q (on US layouts it sits above, where
    // Live has nothing); the US layout's ";" and "'" play the same notes as "ş" and "i".
    switch (c)
    {
        case 'a': return 60;  case 'w': return 61;  case 's': return 62;  case 'e': return 63;
        case 'd': return 64;  case 'f': return 65;  case 't': return 66;  case 'g': return 67;
        case 'y': return 68;  case 'h': return 69;  case 'u': return 70;  case 'j': return 71;
        case 'k': return 72;  case 'o': return 73;  case 'l': return 74;  case 'p': return 75;
        case 0x015f: case ';': return 76;   // ş
        case 'i': case '\'': return 77;
        case 0x00fc: return 78;             // ü
        case 'z': return 36;  case 'x': return 38;  case 'c': return 42;  case 'v': return 45;
        case 'b': return 84;
        default: break;
    }
    return -1;
}

bool RhythmicAcidEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)
    {
        processor.setOwnClockRunning (! processor.getOwnClockRunning());
        processor.lastKey = "Space  ->  own clock " + juce::String (processor.getOwnClockRunning() ? "on" : "off");
        refresh();
        return true;
    }

    const int note = noteForKey (key);
    processor.lastKey = key.getTextDescription() + (note >= 0 ? "  ->  " + noteName (note) + " (" + juce::String (note) + ")"
                                                              : juce::String ("  (not mapped)"));
    repaint();

    if (note < 0)
        return false;

    for (const auto& held : heldKeys)
        if (held.keyCode == key.getKeyCode())
            return true; // auto-repeat of a key that is already down

    heldKeys.push_back ({ key.getKeyCode(), note });
    processor.playKeyNote (note, 0.8f, true);
    return true;
}

bool RhythmicAcidEditor::keyStateChanged (bool isKeyDown)
{
    if (! isKeyDown)
        releaseKeys();
    return false;
}

void RhythmicAcidEditor::releaseKeys()
{
    for (auto it = heldKeys.begin(); it != heldKeys.end();)
    {
        if (! juce::KeyPress::isKeyCurrentlyDown (it->keyCode))
        {
            processor.playKeyNote (it->note, 0.0f, false);
            it = heldKeys.erase (it);
        }
        else
        {
            ++it;
        }
    }
}

//==============================================================================
void RhythmicAcidEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);

    // Header
    {
        g.setFont (font (30.0f, true));
        const juce::String first ("RHYTHMIC "), second ("ACID");
        const int firstWidth = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), first);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2effc4), 24.0f, 0.0f, juce::Colour (0xff9b6bff), 24.0f + (float) firstWidth, 0.0f, false));
        g.drawText (first, 24, 18, firstWidth + 4, 40, juce::Justification::centredLeft);
        g.setColour (lime);
        g.drawText (second, 24 + firstWidth, 18, 120, 40, juce::Justification::centredLeft);

        g.setColour (pink);
        g.setFont (font (11.0f, true));
        g.drawText ("PHASE 0  -  HOST TEST", 24 + firstWidth + 100, 30, 180, 18, juce::Justification::centredLeft);

        g.setColour (text);
        g.setFont (font (13.0f, true));
        const bool knownHost = hostName.isNotEmpty() && hostName != "Unknown";
        g.drawText (knownHost ? hostName + "  -  " + wrapperName : wrapperName, 500, 20, 440, 18, juce::Justification::centredRight);
        g.setColour (dim);
        g.setFont (font (12.0f));
        const auto rate = transport.sampleRate > 0.0 ? juce::String (juce::roundToInt (transport.sampleRate)) + " Hz" : juce::String ("not running");
        g.drawText (rate + "  -  block " + juce::String (transport.blockSize), 500, 40, 440, 18, juce::Justification::centredRight);
    }

    // Clock
    {
        const juce::Rectangle<int> r (20, 86, 920, 104);
        drawPanel (g, r, "CLOCK", lime);

        const auto source = transport.hostPlaying ? juce::String ("HOST TRANSPORT")
                          : transport.ownClock    ? juce::String ("OWN CLOCK")
                                                  : juce::String ("STOPPED");
        g.setColour (transport.clockRunning ? lime : dim);
        g.setFont (font (18.0f, true));
        g.drawText (source, 36, 112, 200, 24, juce::Justification::centredLeft);

        g.setColour (text);
        g.setFont (font (14.0f, true));
        g.drawText (juce::String (transport.bpm, 1) + " BPM", 240, 112, 110, 24, juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (12.0f));
        g.drawText (transport.hostTempo ? "tempo from the host" : "tempo control", 340, 112, 140, 24, juce::Justification::centredLeft);

        if (transport.clockRunning)
        {
            const double beat = std::max (0.0, transport.beat);
            const int bar = (int) std::floor (beat / 4.0) + 1;
            const int beatInBar = (int) std::floor (std::fmod (beat, 4.0)) + 1;
            g.setColour (text);
            g.setFont (font (14.0f, true));
            g.drawText ("BAR " + juce::String (bar) + "  BEAT " + juce::String (beatInBar), 470, 112, 130, 24, juce::Justification::centredLeft);
        }

        // The 16 steps: which channel plays where, and where the clock is.
        const int current = transport.clockRunning ? (int) std::floor (std::fmod (std::max (0.0, transport.beat) * 4.0, 16.0)) : -1;
        for (int s = 0; s < groovebox::stepsPerBar; ++s)
        {
            const juce::Rectangle<float> cell (36.0f + (float) s * 55.5f, 148.0f, 49.0f, 28.0f);
            const bool plays = s % 2 == 0 && processor.getTestPattern();
            const auto colour = plays ? channelColours[s / 2] : juce::Colour (0xff263046);
            g.setColour (colour.withAlpha (plays ? 0.3f : 1.0f));
            g.fillRoundedRectangle (cell, 5.0f);
            if (s == current)
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (cell, 5.0f, 2.0f);
            }
            g.setColour (plays ? colour : dim);
            g.setFont (font (10.0f, true));
            g.drawText (plays ? juce::String (groovebox::channelName (s / 2)) : juce::String (s + 1), cell.toNearestInt(), juce::Justification::centred);
        }
    }

    // Outputs
    {
        drawPanel (g, { 20, 202, 920, 204 }, "OUTPUTS  -  each channel can have its own output in the DAW", cyan);

        for (int c = 0; c < groovebox::activeChannels; ++c)
        {
            const auto tile = tileBounds (c);
            const auto colour = channelColours[c];
            const auto& ch = channels[(size_t) c];

            g.setColour (juce::Colour (0xff0f1420));
            g.fillRoundedRectangle (tile.toFloat(), 8.0f);
            g.setColour (colour.withAlpha (0.5f));
            g.drawRoundedRectangle (tile.toFloat().reduced (0.5f), 8.0f, 1.2f);
            g.setColour (colour);
            g.fillRect (tile.getX() + 8, tile.getY() + 10, 4, 18);
            g.setFont (font (13.0f, true));
            g.drawText (groovebox::channelName (c), tile.getX() + 18, tile.getY() + 8, tile.getWidth() - 20, 22, juce::Justification::centredLeft);

            const juce::Point<float> centre ((float) tile.getCentreX(), (float) tile.getY() + 60.0f);
            g.setColour (colour.withAlpha (0.15f + 0.85f * ch.light));
            g.fillEllipse (juce::Rectangle<float> (28.0f, 28.0f).withCentre (centre));
            if (ch.light > 0.05f)
            {
                g.setColour (colour.withAlpha (0.35f * ch.light));
                g.fillEllipse (juce::Rectangle<float> (44.0f, 44.0f).withCentre (centre));
            }

            const bool own = ch.own.getToggleState();
            const bool busOn = processor.isChannelBusEnabled (c);
            g.setFont (font (10.5f, true));
            g.setColour (own && busOn ? colour : dim);
            g.drawText (! own ? "-> MAIN" : (busOn ? "-> OWN OUTPUT" : "-> MAIN (OFF)"),
                        tile.getX() + 4, tile.getY() + 86, tile.getWidth() - 8, 18, juce::Justification::centred);
        }
    }

    // Sidechain
    {
        const juce::Rectangle<int> r (20, 420, 290, 200);
        drawPanel (g, r, "SIDECHAIN INPUT", pink);

        const bool enabled = processor.isSidechainEnabled();
        const float db = juce::Decibels::gainToDecibels (sidechainLevel, -90.0f);
        g.setFont (font (15.0f, true));
        g.setColour (! enabled ? dim : (db > -70.0f ? lime : text));
        g.drawText (! enabled ? "input is off" : (db > -70.0f ? "signal" : "on, silent"), 36, 450, 250, 24, juce::Justification::centredLeft);

        const juce::Rectangle<float> meter (36.0f, 484.0f, 258.0f, 12.0f);
        g.setColour (juce::Colour (0xff1a2232));
        g.fillRoundedRectangle (meter, 6.0f);
        const float fill = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (pink);
        g.fillRoundedRectangle (meter.withWidth (meter.getWidth() * fill), 6.0f);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText (db > -89.0f ? juce::String (db, 1) + " dB" : juce::String ("-inf"), 36, 500, 258, 18, juce::Justification::centredRight);
        g.drawFittedText ("Choose a track as this plugin's sidechain in the DAW. Funny mode will listen here (phase 6).",
                          36, 526, 258, 80, juce::Justification::topLeft, 4);
    }

    // MIDI
    {
        const juce::Rectangle<int> r (320, 420, 290, 200);
        drawPanel (g, r, "MIDI", cyan);

        g.setColour (dim);
        g.setFont (font (11.0f, true));
        g.drawText ("IN", 336, 450, 40, 20, juce::Justification::centredLeft);
        g.setColour (midi.lastNote >= 0 ? text : dim);
        g.setFont (font (15.0f, true));
        g.drawText (midi.lastNote >= 0 ? noteName (midi.lastNote) + "  (" + juce::String (midi.lastNote) + ")  vel "
                                             + juce::String (juce::roundToInt (midi.lastVelocity * 127.0f))
                                       : juce::String ("no notes yet"),
                    370, 450, 230, 20, juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (11.5f));
        g.drawText (juce::String (midi.received) + (midi.received == 1 ? " note received" : " notes received"),
                    370, 472, 230, 18, juce::Justification::centredLeft);

        g.setFont (font (11.0f, true));
        g.drawText ("OUT", 336, 506, 40, 20, juce::Justification::centredLeft);
        g.setFont (font (11.5f));
        g.drawFittedText ("A note on every test step, MIDI channel = channel number", 370, 506, 230, 36, juce::Justification::topLeft, 2);
        g.drawText (juce::String (midi.sent) + " sent", 524, 576, 80, 18, juce::Justification::centredLeft);
    }

    // Computer keyboard
    {
        const juce::Rectangle<int> r (620, 420, 320, 200);
        drawPanel (g, r, "COMPUTER KEYBOARD", lime);

        const bool focus = hasKeyboardFocus (true);
        g.setFont (font (15.0f, true));
        g.setColour (focus ? lime : dim);
        g.drawText (focus ? "keys reach the plugin" : "click here, then press keys", 636, 450, 290, 24, juce::Justification::centredLeft);

        g.setColour (text);
        g.setFont (font (13.0f, true));
        g.drawText (processor.lastKey.isNotEmpty() ? "last key: " + processor.lastKey : juce::String ("last key: -"),
                    636, 480, 290, 20, juce::Justification::centredLeft);

        g.setColour (dim);
        g.setFont (font (11.5f));
        g.drawFittedText (juce::String::fromUTF8 ("A W S E D F T G Y H U J K O L P \xc5\x9e \xc4\xb0 \xc3\x9c play ACID (C3 up)\n"
                                                   "Z X C V B: kick, snare, hats, perc, sampler\n"
                                                   "Space: own clock on / off"),
                          636, 512, 290, 90, juce::Justification::topLeft, 5);
    }
}

} // namespace oap::ui
