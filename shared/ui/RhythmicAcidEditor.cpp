#include "RhythmicAcidEditor.h"

#include <cmath>

namespace oap::ui
{
namespace
{
using namespace groovebox;

const juce::Colour background (0xff0b0f18), panelTop (0xff111827), panelBottom (0xff0a0e16), line (0xff1f2a3d);
const juce::Colour text (0xffd9e1f2), dim (0xff7d8aa6), lime (0xffb6ff2e), cyan (0xff2ec5ff), pink (0xffff2e88);

const juce::Colour channelColours[activeChannels] = {
    juce::Colour (0xffff5a36), juce::Colour (0xffff2e88), juce::Colour (0xffffd23f), juce::Colour (0xffff9f1c),
    juce::Colour (0xffb6ff2e), juce::Colour (0xff2ec5ff), juce::Colour (0xff9b6bff), juce::Colour (0xff2effc4),
    juce::Colour (0xffff6ad5), juce::Colour (0xffd4ff5a), juce::Colour (0xff6f8dff)
};

constexpr int editorWidth = 1200, editorHeight = 900;
constexpr int waveX = 36, waveY = 800, waveWidth = 620, waveHeight = 76;   // the sampler's waveform
constexpr int sliceChoices[] = { 1, 2, 3, 4, 6, 8, 12, 16, 24, 32 };
constexpr const char* audioExtensions = "wav;aif;aiff;flac;ogg;mp3;m4a;caf";

/** 0 (free), 1, 2, 4 or 8 bars from a bars menu's item id. */
int barsOfItem (int id) { return id <= 1 ? 0 : 1 << (id - 2); }

juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

/** Note name the way Live and most DAWs show it (C3 = 60). */
juce::String noteName (int note)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[((note % 12) + 12) % 12]) + juce::String (note / 12 - 2);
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
        g.fillRect (r.getX() + 16, r.getY() + 18, 12, 2);
        g.setColour (dim);
        g.setFont (font (11.0f, true));
        g.drawText (title, r.getX() + 34, r.getY() + 10, r.getWidth() - 50, 18, juce::Justification::centredLeft);
    }
}

void label (juce::Graphics& g, const juce::String& s, int x, int y, int w = 90)
{
    g.setColour (dim);
    g.setFont (font (10.5f, true));
    g.drawText (s, x, y, w, 24, juce::Justification::centredLeft);
}

void styleButton (juce::TextButton& b, juce::Colour on, bool toggles = true)
{
    b.setClickingTogglesState (toggles);
    b.setWantsKeyboardFocus (false);
    b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff111724));
    b.setColour (juce::TextButton::buttonOnColourId, on.withAlpha (0.28f));
    b.setColour (juce::TextButton::textColourOffId, toggles ? dim : text);
    b.setColour (juce::TextButton::textColourOnId, on);
}

void styleSlider (juce::Slider& s, double min, double max, double interval, std::function<juce::String (double)> toText)
{
    s.setSliderStyle (juce::Slider::LinearHorizontal);
    s.setTextBoxStyle (juce::Slider::TextBoxRight, true, 70, 20);
    s.setRange (min, max, interval);
    s.textFromValueFunction = std::move (toText);
    s.setWantsKeyboardFocus (false);
    s.setColour (juce::Slider::trackColourId, lime.withAlpha (0.6f));
    s.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff1a2232));
    s.setColour (juce::Slider::thumbColourId, text);
    s.setColour (juce::Slider::textBoxTextColourId, text);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.updateText();
}
} // namespace

//==============================================================================
juce::Font RhythmicAcidPanel::Look::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font (juce::jmin (12.0f, (float) buttonHeight * 0.45f), true);
}

//==============================================================================
/** Two octaves and a note of keys that play the selected channel. */
class RhythmicAcidPanel::Keyboard : public juce::Component
{
public:
    explicit Keyboard (RhythmicAcidPanel& p) : panel (p) {}

    static constexpr int numKeys = 25;

    static bool isBlack (int key) noexcept { const int k = key % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

    juce::Rectangle<float> keyBounds (int key) const
    {
        const float white = (float) getWidth() / 15.0f;
        int whitesBefore = 0;
        for (int k = 0; k < key; ++k)
            whitesBefore += isBlack (k) ? 0 : 1;
        if (! isBlack (key))
            return { (float) whitesBefore * white, 0.0f, white, (float) getHeight() };
        return { (float) whitesBefore * white - white * 0.32f, 0.0f, white * 0.64f, (float) getHeight() * 0.6f };
    }

    int keyAt (juce::Point<float> p) const
    {
        for (int k = 0; k < numKeys; ++k)
            if (isBlack (k) && keyBounds (k).contains (p))
                return k;
        for (int k = 0; k < numKeys; ++k)
            if (! isBlack (k) && keyBounds (k).contains (p))
                return k;
        return -1;
    }

    void paint (juce::Graphics& g) override
    {
        const auto colour = channelColours[panel.channel];
        std::map<int, juce::String> letters;
        for (const auto& [key, action] : panel.processor.keyMap.all())
            if (action.type == KeyAction::note && action.value >= 0 && action.value < numKeys && letters.count (action.value) == 0)
                letters[action.value] = key.toUpperCase();

        for (int pass = 0; pass < 2; ++pass)
            for (int k = 0; k < numKeys; ++k)
            {
                if (isBlack (k) != (pass == 1))
                    continue;
                const auto r = keyBounds (k).reduced (1.0f, 0.0f);
                const bool lit = k == pressed || isHeld (k);
                g.setColour (lit ? colour : (isBlack (k) ? juce::Colour (0xff0b0f18) : juce::Colour (0xff1c2434)));
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (colour.withAlpha (0.35f));
                g.drawRoundedRectangle (r, 3.0f, 1.0f);
                g.setColour (lit ? juce::Colour (0xff05070b) : dim);
                g.setFont (font (9.0f, true));
                if (const auto it = letters.find (k); it != letters.end())
                    g.drawText (it->second, r.toNearestInt().removeFromBottom (16), juce::Justification::centred);
                if (k % 12 == 0)
                    g.drawText (noteName (panel.noteFor (panel.channel, k)), r.toNearestInt().removeFromBottom (30).removeFromTop (14),
                                juce::Justification::centred);
            }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        pressed = keyAt (e.position);
        if (pressed >= 0)
        {
            note = panel.noteFor (panel.channel, pressed);
            noteChannel = panel.channel;
            panel.processor.playKeyNote (note, juce::jlimit (0.2f, 1.0f, 0.4f + 0.6f * e.position.y / (float) getHeight()), true, noteChannel);
        }
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (pressed >= 0)
            panel.processor.playKeyNote (note, 0.0f, false, noteChannel);
        pressed = -1;
        repaint();
    }

private:
    bool isHeld (int key) const
    {
        for (const auto& held : panel.heldKeys)
            if (held.channel == panel.channel && held.note == panel.noteFor (panel.channel, key))
                return true;
        return false;
    }

    RhythmicAcidPanel& panel;
    int pressed = -1, note = 60, noteChannel = 0;
};

//==============================================================================
/** The key map on top of the panel: every key and MIDI controller on what it plays. */
class RhythmicAcidPanel::Overlay : public juce::Component
{
public:
    explicit Overlay (RhythmicAcidPanel& p) : panel (p) { setInterceptsMouseClicks (false, false); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        g.setColour (text);
        g.setFont (font (13.0f, true));
        g.drawText ("KEY MAP  -  keys in white, MIDI controllers in blue  -  FULL MAP changes them; right-click a control for MIDI learn",
                    20, 130, 1160, 20, juce::Justification::centred);
        for (const auto& b : panel.badges())
        {
            g.setColour (b.colour);
            g.fillRoundedRectangle (b.area.toFloat(), 4.0f);
            g.setColour (juce::Colour (0xff05070b));
            g.setFont (font (10.0f, true));
            g.drawText (b.text, b.area, juce::Justification::centred);
        }
    }

private:
    RhythmicAcidPanel& panel;
};

//==============================================================================
/** The whole key map: the computer keyboard, editable, and the MIDI zones and mappings. */
class RhythmicAcidPanel::KeyPage : public juce::Component
{
public:
    explicit KeyPage (RhythmicAcidPanel& p) : panel (p)
    {
        for (auto* b : { &resetButton, &closeButton })
        {
            styleButton (*b, text, false);
            addAndMakeVisible (*b);
        }
        resetButton.onClick = [this] { panel.processor.keyMap.resetToDefault(); repaint(); };
        closeButton.onClick = [this] { panel.showKeyPage (false); };
    }

    void resized() override
    {
        resetButton.setBounds (980, 30, 90, 26);
        closeButton.setBounds (1080, 30, 90, 26);
    }

    struct Key
    {
        juce::String name;
        juce::Rectangle<int> area;
    };

    std::vector<Key> keys() const
    {
        std::vector<Key> result;
        const auto& rows = KeyMap::rows();
        for (int row = 0; row < rows.size(); ++row)
        {
            const auto names = juce::StringArray::fromTokens (rows[row], " ", "");
            for (int i = 0; i < names.size(); ++i)
                result.push_back ({ names[i], { 60 + row * 30 + i * 74, 110 + row * 70, 68, 62 } });
        }
        result.push_back ({ "space", { 270, 390, 440, 50 } });
        result.push_back ({ "return", { 990, 250, 110, 62 } });
        result.push_back ({ "tab", { 60, 390, 140, 50 } });
        return result;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (background);
        g.setColour (lime);
        g.setFont (font (20.0f, true));
        g.drawText ("KEY MAP", 30, 26, 300, 30, juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (12.0f));
        g.drawText ("Click a key to change what it does. Note keys play the selected channel (" + juce::String (channelName (panel.channel))
                        + "), from " + noteName (panel.noteFor (panel.channel, 0)) + ". Saved with the project.",
                    180, 30, 780, 22, juce::Justification::centredLeft);

        for (const auto& key : keys())
        {
            const auto action = key.name == "tab" ? KeyAction {} : panel.processor.keyMap.find (key.name);
            const auto colour = colourOf (action);
            g.setColour (action.type == KeyAction::none ? juce::Colour (0xff111724) : colour.withAlpha (0.3f));
            g.fillRoundedRectangle (key.area.toFloat(), 7.0f);
            g.setColour (action.type == KeyAction::none ? juce::Colour (0xff2a3346) : colour);
            g.drawRoundedRectangle (key.area.toFloat().reduced (0.5f), 7.0f, 1.5f);
            g.setColour (text);
            g.setFont (font (key.name.length() > 1 ? 12.0f : 18.0f, true));
            g.drawText (key.name.toUpperCase(), key.area.withTrimmedBottom (22), juce::Justification::centred);
            g.setColour (action.type == KeyAction::none ? dim : colour);
            g.setFont (font (10.0f, true));
            g.drawText (key.name == "tab" ? juce::String ("SHOW MAP") : action.describe(), key.area.withTrimmedTop (34), juce::Justification::centred);
        }

        // MIDI: the key zones, and the controllers learned.
        g.setColour (text);
        g.setFont (font (13.0f, true));
        g.drawText ("MIDI NOTES", 60, 480, 300, 20, juce::Justification::centredLeft);
        const std::pair<const char*, int> zones[] = { { "C1 D1 F#1 A1: KICK SNARE HATS PERC", 0 }, { "C2-B2: BASS", 5 },
                                                      { "C3-B4: ACID (+ PAD above velocity 90)", 4 }, { "C5-C6: SAMPLER (C5 = first slice)", 7 } };
        int x = 60;
        for (const auto& [name, c] : zones)
        {
            const juce::Rectangle<int> r (x, 508, 262, 40);
            g.setColour (channelColours[c].withAlpha (0.25f));
            g.fillRoundedRectangle (r.toFloat(), 6.0f);
            g.setColour (channelColours[c]);
            g.setFont (font (11.0f, true));
            g.drawFittedText (name, r.reduced (8, 2), juce::Justification::centredLeft, 2);
            x += 272;
        }

        g.setColour (text);
        g.setFont (font (13.0f, true));
        g.drawText ("MIDI CONTROLLERS  -  right-click a knob, button or menu on the panel and choose MIDI learn", 60, 572, 900, 20,
                    juce::Justification::centredLeft);
        int y = 600;
        g.setFont (font (11.5f));
        bool any = false;
        for (const auto& [component, id] : panel.controlParameters)
        {
            const auto mapping = panel.processor.getMidiMapping (id);
            if (mapping.isEmpty() || y > 860)
                continue;
            auto* parameter = panel.processor.getParameters().getParameter (id);
            g.setColour (cyan);
            g.drawText (mapping + "  ->  " + (parameter != nullptr ? parameter->getName (60) : id), 60, y, 600, 18, juce::Justification::centredLeft);
            y += 20;
            any = true;
        }
        if (! any)
        {
            g.setColour (dim);
            g.drawText ("none yet", 60, y, 300, 18, juce::Justification::centredLeft);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (const auto& key : keys())
            if (key.area.contains (e.getPosition()) && key.name != "tab")
                return showMenu (key.name);
    }

private:
    static juce::Colour colourOf (const KeyAction& a)
    {
        switch (a.type)
        {
            case KeyAction::note:       return lime;
            case KeyAction::pad:
            case KeyAction::select:     return channelColours[juce::jlimit (0, activeChannels - 1, a.value)];
            case KeyAction::play:       return lime;
            case KeyAction::record:     return pink;
            case KeyAction::octaveDown:
            case KeyAction::octaveUp:   return cyan;
            case KeyAction::none:
            default:                    return dim;
        }
    }

    void showMenu (const juce::String& key)
    {
        juce::PopupMenu menu, notes, pads, selects;
        const auto current = panel.processor.keyMap.find (key);
        for (int v = 0; v < Keyboard::numKeys; ++v)
            notes.addItem (100 + v, KeyAction { KeyAction::note, v }.describe(), true, current == KeyAction { KeyAction::note, v });
        for (int c = 0; c < activeChannels; ++c)
        {
            pads.addItem (200 + c, channelName (c), true, current == KeyAction { KeyAction::pad, c });
            selects.addItem (300 + c, channelName (c), true, current == KeyAction { KeyAction::select, c });
        }
        menu.addSectionHeader ("Key " + key.toUpperCase());
        menu.addItem (1, "Nothing", true, current.type == KeyAction::none);
        menu.addSubMenu ("Note", notes);
        menu.addSubMenu ("Pad (plays a channel)", pads);
        menu.addSubMenu ("Select channel", selects);
        menu.addItem (2, "Play / stop the own clock", true, current.type == KeyAction::play);
        menu.addItem (3, "Record on / off", true, current.type == KeyAction::record);
        menu.addItem (4, "Octave down", true, current.type == KeyAction::octaveDown);
        menu.addItem (5, "Octave up", true, current.type == KeyAction::octaveUp);

        juce::Component::SafePointer<KeyPage> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, key] (int result)
        {
            if (safe == nullptr || result == 0)
                return;
            KeyAction a;
            if (result == 2)        a = { KeyAction::play, 0 };
            else if (result == 3)   a = { KeyAction::record, 0 };
            else if (result == 4)   a = { KeyAction::octaveDown, 0 };
            else if (result == 5)   a = { KeyAction::octaveUp, 0 };
            else if (result >= 300) a = { KeyAction::select, result - 300 };
            else if (result >= 200) a = { KeyAction::pad, result - 200 };
            else if (result >= 100) a = { KeyAction::note, result - 100 };
            safe->panel.processor.keyMap.set (key, a);
            safe->repaint();
        });
    }

    RhythmicAcidPanel& panel;
    juce::TextButton resetButton { "RESET" }, closeButton { "CLOSE" };
};

//==============================================================================
/** The DJ filter left and right, the FX throw up; springs back when let go. */
class RhythmicAcidPanel::XYPad : public juce::Component
{
public:
    explicit XYPad (RhythmicAcidPanel& p) : panel (p) {}

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0a0d14));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (pink.withAlpha (0.25f));
        g.drawVerticalLine (getWidth() / 2, 0.0f, r.getBottom());
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (dim);
        g.setFont (font (9.0f, true));
        g.drawText ("LOW-PASS", 6, getHeight() - 16, 80, 14, juce::Justification::centredLeft);
        g.drawText ("HIGH-PASS", getWidth() - 86, getHeight() - 16, 80, 14, juce::Justification::centredRight);
        g.drawText ("FX THROW", 0, 4, getWidth(), 12, juce::Justification::centred);
        const auto& state = panel.processor.getParameters();
        const float x = state.getRawParameterValue ("perf_filter")->load() / 100.0f, y = state.getRawParameterValue ("perf_throw")->load() / 100.0f;
        const juce::Point<float> dot ((x * 0.5f + 0.5f) * r.getWidth(), (1.0f - y) * r.getHeight());
        g.setColour (pink);
        g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (dot));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (const auto* id : { "perf_filter", "perf_throw" })
            if (auto* p = panel.processor.getParameters().getParameter (id))
                p->beginChangeGesture();
        mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float x = juce::jlimit (0.0f, 1.0f, e.position.x / (float) getWidth());
        const float y = juce::jlimit (0.0f, 1.0f, 1.0f - e.position.y / (float) getHeight());
        panel.setParameter ("perf_filter", x);   // (the range is -100 .. 100: 0.5 is off)
        panel.setParameter ("perf_throw", y);
        repaint();
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! e.mods.isShiftDown())   // shift: stay where let go
        {
            panel.setParameter ("perf_filter", 0.5f);
            panel.setParameter ("perf_throw", 0.0f);
        }
        for (const auto* id : { "perf_filter", "perf_throw" })
            if (auto* p = panel.processor.getParameters().getParameter (id))
                p->endChangeGesture();
        repaint();
    }

private:
    RhythmicAcidPanel& panel;
};

RhythmicAcidPanel::RhythmicAcidPanel (RhythmicAcidProcessor& p)
    : processor (p)
{
    setLookAndFeel (&look);
    hostName = juce::PluginHostType().getHostDescription();
    wrapperName = juce::AudioProcessor::getWrapperTypeDescription (p.wrapperType);

    styleButton (playButton, lime);
    styleButton (midiOutButton, cyan);
    playButton.onClick = [this] { processor.setOwnClockRunning (playButton.getToggleState()); };
    midiOutButton.onClick = [this] { processor.setMidiOutTest (midiOutButton.getToggleState()); };
    addAndMakeVisible (playButton);
    addAndMakeVisible (midiOutButton);

    for (int c = 0; c < activeChannels; ++c)
    {
        auto& ch = channels[(size_t) c];
        styleButton (ch.own, channelColours[c]);
        styleButton (ch.mute, juce::Colour (0xffffd23f));
        styleButton (ch.solo, cyan);
        ch.ownAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::outputId (c), ch.own);
        ch.muteAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::muteId (c), ch.mute);
        ch.soloAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::soloId (c), ch.solo);
        addAndMakeVisible (ch.solo);
        ch.lastCount = processor.getTriggerCount (c);
        addAndMakeVisible (ch.own);
        addAndMakeVisible (ch.mute);
    }

    // Sequencer controls
    for (auto* b : { &lengthDown, &lengthUp, &speedDown, &speedUp, &clearButton, &euclidButton })
    {
        styleButton (*b, text, false);
        addAndMakeVisible (*b);
    }
    lengthDown.onClick = [this] { editTrack ([] (Track& t) { t.length = (std::uint8_t) juce::jmax (1, t.length - 1); }); };
    lengthUp.onClick   = [this] { editTrack ([] (Track& t) { t.length = (std::uint8_t) juce::jmin (maxSteps, t.length + 1); }); };
    speedDown.onClick  = [this] { editTrack ([] (Track& t) { t.speed = (std::uint8_t) juce::jmax (0, t.speed - 1); }); };
    speedUp.onClick    = [this] { editTrack ([] (Track& t) { t.speed = (std::uint8_t) juce::jmin (numSpeeds - 1, t.speed + 1); }); };
    clearButton.onClick = [this] { editTrack ([] (Track& t) { const auto length = t.length, speed = t.speed; t.clear(); t.length = length; t.speed = speed; }); };
    euclidButton.onClick = [this]
    {
        const int note = lastNoteOfTrack();
        editTrack ([this, note] (Track& t) { euclid (t, (int) pulsesSlider.getValue(), (int) stepsSlider.getValue(), (int) rotationSlider.getValue(), note); });
    };

    styleSlider (pulsesSlider, 0, 32, 1, [] (double v) { return juce::String ((int) v); });
    styleSlider (stepsSlider, 1, 32, 1, [] (double v) { return juce::String ((int) v); });
    styleSlider (rotationSlider, 0, 31, 1, [] (double v) { return juce::String ((int) v); });
    styleSlider (swingSlider, 50, 75, 1, [] (double v) { return juce::String ((int) v) + "%"; });
    pulsesSlider.setValue (5, juce::dontSendNotification);
    stepsSlider.setValue (16, juce::dontSendNotification);
    swingSlider.onValueChange = [this]
    {
        if (! updating)
            processor.editPattern (editing, [v = (int) swingSlider.getValue()] (Pattern& pt) { pt.swing = (std::uint8_t) v; });
    };
    for (auto* s : { &pulsesSlider, &stepsSlider, &rotationSlider, &swingSlider })
        addAndMakeVisible (*s);

    // Step inspector
    for (auto* b : { &trigButton, &accentButton, &slideButton })
    {
        styleButton (*b, lime);
        addAndMakeVisible (*b);
    }
    trigButton.onClick   = [this] { if (! updating) editStep ([on = trigButton.getToggleState()] (Step& s) { s.setFlag (Step::trigFlag, on); }); };
    accentButton.onClick = [this] { if (! updating) editStep ([on = accentButton.getToggleState()] (Step& s) { s.setFlag (Step::accentFlag, on); }); };
    slideButton.onClick  = [this] { if (! updating) editStep ([on = slideButton.getToggleState()] (Step& s) { s.setFlag (Step::slideFlag, on); }); };

    styleSlider (noteSlider, 0, 127, 1, [] (double v) { return noteName ((int) v); });
    styleSlider (velocitySlider, 1, 127, 1, [] (double v) { return juce::String ((int) v); });
    styleSlider (lengthSlider, 1, 255, 1, [] (double v) { return juce::String (v / ticksPerStep, 2) + " st"; });
    styleSlider (probabilitySlider, 0, 100, 1, [] (double v) { return juce::String ((int) v) + "%"; });
    styleSlider (microSlider, -maxMicro, maxMicro, 1, [] (double v) { return (v > 0 ? "+" : "") + juce::String ((int) v) + "/24"; });
    styleSlider (retrigSlider, 0, maxRetrigs, 1, [] (double v) { return v < 0.5 ? juce::String ("off") : "x" + juce::String ((int) v); });
    styleSlider (rateSlider, 0, numRetrigRates - 1, 1, [] (double v) { return juce::String (retrigRateName ((int) v)); });

    const auto stepSlider = [this] (juce::Slider& s, std::function<void (Step&, int)> apply)
    {
        s.onValueChange = [this, &s, apply]
        {
            if (! updating)
                editStep ([&s, apply] (Step& step) { apply (step, (int) s.getValue()); });
        };
        addAndMakeVisible (s);
    };
    stepSlider (noteSlider, [] (Step& s, int v) { s.note = (std::uint8_t) v; });
    stepSlider (velocitySlider, [] (Step& s, int v) { s.velocity = (std::uint8_t) v; });
    stepSlider (lengthSlider, [] (Step& s, int v) { s.length = (std::uint8_t) v; });
    stepSlider (probabilitySlider, [] (Step& s, int v) { s.probability = (std::uint8_t) v; });
    stepSlider (microSlider, [] (Step& s, int v) { s.micro = (std::int8_t) v; });
    stepSlider (retrigSlider, [] (Step& s, int v) { s.retrigs = (std::uint8_t) v; });
    stepSlider (rateSlider, [] (Step& s, int v) { s.retrigRate = (std::uint8_t) v; });

    for (int slot = 0; slot < maxLocks; ++slot)
    {
        auto& row = lockRows[(size_t) slot];
        row.param.addItem ("-", 1);
        for (int k = 0; k < numParams; ++k)
            row.param.addItem (paramName (k), k + 2);
        row.param.setWantsKeyboardFocus (false);
        row.param.onChange = [this, slot]
        {
            if (updating)
                return;
            const int k = lockRows[(size_t) slot].param.getSelectedId() - 2;
            float value = defaultValue (k, channel);
            if (auto* parameter = k >= 0 ? processor.getParameters().getParameter (RhythmicAcidProcessor::paramId (channel, k)) : nullptr)
                value = parameter->getValue();
            editStep ([slot, k, value] (Step& s)
            {
                if (k >= 0)
                    for (auto& other : s.locks)
                        if (other.param == k)
                            other = Lock {};   // one slot per setting
                s.locks[(size_t) slot] = k >= 0 ? Lock { (std::uint8_t) k, Lock::encode (value) } : Lock {};
            });
        };
        styleSlider (row.slider, 0.0, 1.0, 0.0, [this, slot] (double v)
        {
            return valueText (lockRows[(size_t) slot].param.getSelectedId() - 2, v);
        });
        row.slider.setColour (juce::Slider::trackColourId, pink.withAlpha (0.7f));
        row.slider.onValueChange = [this, slot]
        {
            if (updating)
                return;
            const float v = (float) lockRows[(size_t) slot].slider.getValue();
            editStep ([slot, v] (Step& s) { if (s.locks[(size_t) slot].active()) s.locks[(size_t) slot].value = Lock::encode (v); });
        };
        addAndMakeVisible (row.param);
        addAndMakeVisible (row.slider);
    }

    for (int k = 0; k < numParams; ++k)
    {
        auto& knob = soundKnobs[(size_t) k];
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 56, 16);
        knob.setWantsKeyboardFocus (false);
        knob.setColour (juce::Slider::rotarySliderFillColourId, lime);
        knob.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff1a2232));
        knob.setColour (juce::Slider::thumbColourId, text);
        knob.setColour (juce::Slider::textBoxTextColourId, text);
        knob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (knob);
    }
    attachSound();

    // The sampler
    for (auto* b : { &loadButton, &slicesDown, &slicesUp, &toStepsButton, &recordButton, &resampleButton })
    {
        styleButton (*b, text, false);
        addAndMakeVisible (*b);
    }
    styleButton (reverseButton, channelColours[7]);
    addAndMakeVisible (reverseButton);
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.caf");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto file = fc.getResult();
                                  if (file.existsAsFile())
                                      loadSample (file);
                              });
    };
    recordButton.onClick = [this] { record (groovebox::Recorder::Source::input); };
    resampleButton.onClick = [this] { record (groovebox::Recorder::Source::output); };
    slicesDown.onClick = [this]
    {
        changeSampler ([] (groovebox::SamplerSettings& s)
        {
            int lower = 1;
            for (int c : sliceChoices)
                if (c < s.slices)
                    lower = c;
            s.slices = lower;
        });
    };
    slicesUp.onClick = [this]
    {
        changeSampler ([] (groovebox::SamplerSettings& s)
        {
            for (int c : sliceChoices)
                if (c > s.slices)
                {
                    s.slices = c;
                    return;
                }
        });
    };
    reverseButton.onClick = [this] { changeSampler ([this] (groovebox::SamplerSettings& s) { s.reverse = reverseButton.getToggleState(); }); };
    toStepsButton.onClick = [this]
    {
        processor.slicesToSteps (editing);
        selectChannel (7);
    };
    barsBox.addItemList ({ "REC: FREE", "REC: 1 BAR", "REC: 2 BARS", "REC: 4 BARS", "REC: 8 BARS" }, 1);
    barsBox.setSelectedId (2, juce::dontSendNotification);
    stretchBox.addItemList ({ "FIT: OFF", "FIT: 1 BAR", "FIT: 2 BARS", "FIT: 4 BARS", "FIT: 8 BARS" }, 1);
    stretchBox.onChange = [this]
    {
        if (updating)
            return;
        const int bars = barsOfItem (stretchBox.getSelectedId());
        changeSampler ([bars] (groovebox::SamplerSettings& s) { s.stretchBars = bars; });
    };
    for (auto* box : { &barsBox, &stretchBox })
    {
        box->setWantsKeyboardFocus (false);
        addAndMakeVisible (*box);
    }

    // The mix
    styleButton (samplerTab, channelColours[7]);
    styleButton (mixTab, lime);
    styleButton (limiterButton, lime);
    samplerTab.setRadioGroupId (17);
    mixTab.setRadioGroupId (17);
    samplerTab.onClick = [this] { showBottom (0); };
    mixTab.onClick = [this] { showBottom (1); };
    addAndMakeVisible (samplerTab);
    addAndMakeVisible (mixTab);
    addChildComponent (limiterButton);
    auto& state = processor.getParameters();
    limiterAttachment = std::make_unique<ButtonAttachment> (state, "limiter", limiterButton);
    const std::pair<juce::ComboBox*, const char*> boxes[] = { { &delayTypeBox, "delay_type" }, { &delayTimeBox, "delay_time" }, { &reverbTypeBox, "reverb_type" } };
    for (const auto& [box, id] : boxes)
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (id)))
            box->addItemList (choice->choices, 1);
        box->setWantsKeyboardFocus (false);
        mixBoxAttachments.push_back (std::make_unique<ComboAttachment> (state, id, *box));
        addChildComponent (*box);
    }
    static constexpr const char* knobIds[] = { "delay_feedback", "delay_tone", "reverb_decay", "reverb_tone", "duck_release",
                                               "compressor", "input_level", "input_pan", "input_delay", "input_reverb" };
    for (size_t i = 0; i <= mixKnobs.size(); ++i)
    {
        auto& knob = i < mixKnobs.size() ? mixKnobs[i] : inputDuckKnob;
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 62, 16);
        knob.setWantsKeyboardFocus (false);
        knob.setColour (juce::Slider::rotarySliderFillColourId, i < 6 ? lime : cyan);
        knob.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff1a2232));
        knob.setColour (juce::Slider::thumbColourId, text);
        knob.setColour (juce::Slider::textBoxTextColourId, text);
        knob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        mixKnobAttachments.push_back (std::make_unique<SliderAttachment> (state, i < mixKnobs.size() ? knobIds[i] : "input_duck", knob));
        addChildComponent (knob);
    }
    // Playing live, the key map, projects
    keyboard = std::make_unique<Keyboard> (*this);
    addChildComponent (*keyboard);
    for (auto* b : { &octaveDown, &octaveUp, &saveButton, &openButton, &fullMapButton })
    {
        styleButton (*b, text, false);
        addAndMakeVisible (*b);
    }
    styleButton (recordButton2, pink);
    styleButton (scaleLockButton, lime);
    styleButton (keyMapButton, cyan);
    styleButton (playTab, pink);
    playTab.setRadioGroupId (17);
    playTab.onClick = [this] { showBottom (2); };
    addAndMakeVisible (playTab);
    addAndMakeVisible (keyMapButton);
    for (auto* c : { (juce::Component*) &recordButton2, (juce::Component*) &scaleLockButton, (juce::Component*) &quantizeKnob,
                     (juce::Component*) &rootBox, (juce::Component*) &scaleBox })
        addChildComponent (*c);
    octaveDown.onClick = [this] { processor.keyOctave = juce::jmax (-3, processor.keyOctave - 1); repaint(); };
    octaveUp.onClick = [this] { processor.keyOctave = juce::jmin (3, processor.keyOctave + 1); repaint(); };
    keyMapButton.onClick = [this] { showKeyOverlay (keyMapButton.getToggleState()); };
    fullMapButton.onClick = [this] { showKeyPage (true); };
    saveButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Save the project", juce::File(), juce::String ("*") + RhythmicAcidProcessor::projectExtension);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto file = fc.getResult();
                                  if (file == juce::File())
                                      return;
                                  file = file.withFileExtension (RhythmicAcidProcessor::projectExtension);
                                  projectMessage = processor.saveProject (file) ? "Saved " + file.getFileName() : "Could not save " + file.getFileName();
                                  repaint();
                              });
    };
    openButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a project", juce::File(), juce::String ("*") + RhythmicAcidProcessor::projectExtension);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (! file.existsAsFile())
                return;
            juce::String error;
            projectMessage = processor.loadProject (file, error) ? "Opened " + file.getFileName() : error;
            attachedChannel = -1;
            attachSound();
            refresh();
        });
    };
    quantizeKnob.setSliderStyle (juce::Slider::LinearHorizontal);
    quantizeKnob.setTextBoxStyle (juce::Slider::TextBoxRight, true, 56, 20);
    quantizeKnob.setWantsKeyboardFocus (false);
    quantizeKnob.setColour (juce::Slider::trackColourId, pink.withAlpha (0.6f));
    quantizeKnob.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff1a2232));
    quantizeKnob.setColour (juce::Slider::thumbColourId, text);
    quantizeKnob.setColour (juce::Slider::textBoxTextColourId, text);
    quantizeKnob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    quantizeAttachment = std::make_unique<SliderAttachment> (state, "quantize", quantizeKnob);
    recordAttachment = std::make_unique<ButtonAttachment> (state, "record", recordButton2);
    scaleLockAttachment = std::make_unique<ButtonAttachment> (state, "scale_lock", scaleLockButton);
    for (const auto& [box, id] : { std::pair<juce::ComboBox*, const char*> { &rootBox, "scale_root" }, { &scaleBox, "scale" } })
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (id)))
            box->addItemList (choice->choices, 1);
        box->setWantsKeyboardFocus (false);
    }
    rootAttachment = std::make_unique<ComboAttachment> (state, "scale_root", rootBox);
    scaleAttachment = std::make_unique<ComboAttachment> (state, "scale", scaleBox);

    // Which control moves which parameter (for MIDI learn).
    for (int c = 0; c < activeChannels; ++c)
    {
        controlParameters[&channels[(size_t) c].own] = RhythmicAcidProcessor::outputId (c);
        controlParameters[&channels[(size_t) c].solo] = RhythmicAcidProcessor::soloId (c);
        controlParameters[&channels[(size_t) c].mute] = RhythmicAcidProcessor::muteId (c);
    }
    for (size_t i = 0; i < mixKnobs.size(); ++i)
        controlParameters[&mixKnobs[i]] = knobIds[i];
    controlParameters[&inputDuckKnob] = "input_duck";
    controlParameters[&delayTypeBox] = "delay_type";
    controlParameters[&delayTimeBox] = "delay_time";
    controlParameters[&reverbTypeBox] = "reverb_type";
    controlParameters[&limiterButton] = "limiter";
    controlParameters[&recordButton2] = "record";
    controlParameters[&quantizeKnob] = "quantize";
    controlParameters[&scaleLockButton] = "scale_lock";
    controlParameters[&rootBox] = "scale_root";
    controlParameters[&scaleBox] = "scale";
    // Funny mode
    styleButton (funnyTab, juce::Colour (0xffffd23f));
    funnyTab.setRadioGroupId (17);
    funnyTab.onClick = [this] { showBottom (3); };
    addAndMakeVisible (funnyTab);
    const std::pair<juce::TextButton*, const char*> funnyButtons[] = { { &funnyButton, "funny" }, { &keyFollowButton, "funny_key" },
                                                                       { &echoButton, "funny_echo" }, { &tempoLockButton, "tempo_lock" } };
    for (const auto& [button, id] : funnyButtons)
    {
        styleButton (*button, juce::Colour (0xffffd23f));
        funnyButtonAttachments.push_back (std::make_unique<ButtonAttachment> (state, id, *button));
        controlParameters[button] = id;
        addChildComponent (*button);
    }
    const char* sliderIds[] = { "funny_hits", "funny_energy", "funny_space" };
    for (size_t i = 0; i < funnySliders.size(); ++i)
    {
        auto& slider = funnySliders[i];
        styleSlider (slider, 0.0, 100.0, 1.0, nullptr);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, true, 48, 20);
        slider.setColour (juce::Slider::trackColourId, juce::Colour (0xffffd23f).withAlpha (0.6f));
        funnySliderAttachments.push_back (std::make_unique<SliderAttachment> (state, sliderIds[i], slider));
        controlParameters[&slider] = sliderIds[i];
        addChildComponent (slider);
    }

    // Performing
    for (auto* tab : { &performTab, &songTab })
    {
        styleButton (*tab, pink);
        tab->setRadioGroupId (17);
        addAndMakeVisible (*tab);
    }
    performTab.onClick = [this] { showBottom (4); };
    songTab.onClick = [this] { showBottom (5); };
    const std::pair<juce::TextButton*, const char*> held[] = { { &stutterButton, "stutter" }, { &tapeStopButton, "tape_stop" }, { &fillButton, "fill" } };
    for (const auto& [button, id] : held)
    {
        styleButton (*button, pink, false);
        button->setColour (juce::TextButton::buttonOnColourId, pink.withAlpha (0.45f));
        const juce::String parameterId (id);
        button->onStateChange = [this, button, parameterId]
        {
            const bool down = button->isDown();
            if (down != (processor.getParameters().getRawParameterValue (parameterId)->load() > 0.5f))
                setParameter (parameterId, down ? 1.0f : 0.0f);
            button->setToggleState (down, juce::dontSendNotification);
        };
        controlParameters[button] = id;
        addChildComponent (*button);
    }
    for (auto* b : { &storeAButton, &storeBButton, &songAddButton, &songDeleteButton, &songLessButton, &songMoreButton, &songClearButton })
    {
        styleButton (*b, text, false);
        addChildComponent (*b);
    }
    styleButton (songModeButton, pink);
    addChildComponent (songModeButton);
    performButtonAttachments.push_back (std::make_unique<ButtonAttachment> (state, "song_mode", songModeButton));
    controlParameters[&songModeButton] = "song_mode";
    styleButton (randomButton, text, false);
    addAndMakeVisible (randomButton);
    randomButton.onClick = [this] { processor.randomizeTrack (editing, channel, juce::Time::getMillisecondCounter() * 2654435761u + (std::uint32_t) channel); refresh(); };
    storeAButton.onClick = [this] { processor.storeScene (sceneABox.getSelectedId() - 1); refresh(); };
    storeBButton.onClick = [this] { processor.storeScene (sceneBBox.getSelectedId() - 1); refresh(); };
    songAddButton.onClick = [this]
    {
        const int adding = editing;
        processor.editBank ([adding] (groovebox::Bank& b) { if (b.songLength < groovebox::maxSongEntries) b.song[(size_t) b.songLength++] = { (std::uint8_t) adding, 1 }; });
        refresh();
    };
    songDeleteButton.onClick = [this]
    {
        const int at = songSelected;
        processor.editBank ([at] (groovebox::Bank& b)
        {
            if (at < 0 || at >= b.songLength)
                return;
            for (int i = at; i + 1 < b.songLength; ++i)
                b.song[(size_t) i] = b.song[(size_t) i + 1];
            --b.songLength;
        });
        refresh();
    };
    const auto repeats = [this] (int change)
    {
        const int at = songSelected;
        processor.editBank ([at, change] (groovebox::Bank& b)
        {
            if (at >= 0 && at < b.songLength)
                b.song[(size_t) at].repeats = (std::uint8_t) juce::jlimit (1, 64, b.song[(size_t) at].repeats + change);
        });
        refresh();
    };
    songLessButton.onClick = [repeats] { repeats (-1); };
    songMoreButton.onClick = [repeats] { repeats (1); };
    songClearButton.onClick = [this] { processor.editBank ([] (groovebox::Bank& b) { b.songLength = 0; }); songSelected = -1; refresh(); };

    const std::pair<juce::ComboBox*, const char*> performBoxes[] = { { &stutterBox, "stutter_div" }, { &sceneABox, "scene_a" }, { &sceneBBox, "scene_b" } };
    for (const auto& [box, id] : performBoxes)
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (id)))
            box->addItemList (choice->choices, 1);
        box->setWantsKeyboardFocus (false);
        performBoxAttachments.push_back (std::make_unique<ComboAttachment> (state, id, *box));
        controlParameters[box] = id;
        addChildComponent (*box);
    }
    for (int i = 0; i < numConditions; ++i)
        conditionBox.addItem (conditionName (i), i + 1);
    conditionBox.setWantsKeyboardFocus (false);
    conditionBox.onChange = [this]
    {
        if (updating)
            return;
        const int condition = conditionBox.getSelectedId() - 1;
        editStep ([condition] (Step& st) { st.condition = (std::uint8_t) juce::jlimit (0, numConditions - 1, condition); });
    };
    addAndMakeVisible (conditionBox);

    styleSlider (crossfader, 0.0, 100.0, 0.1, nullptr);
    crossfader.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    crossfader.setColour (juce::Slider::trackColourId, pink.withAlpha (0.5f));
    styleSlider (buildUpSlider, 0.0, 100.0, 1.0, nullptr);
    buildUpSlider.setTextBoxStyle (juce::Slider::TextBoxRight, true, 44, 20);
    buildUpSlider.setColour (juce::Slider::trackColourId, pink.withAlpha (0.6f));
    resonanceKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    resonanceKnob.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 60, 16);
    resonanceKnob.setColour (juce::Slider::rotarySliderFillColourId, pink);
    resonanceKnob.setColour (juce::Slider::textBoxTextColourId, text);
    resonanceKnob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    const std::pair<juce::Slider*, const char*> performSliders[] = { { &crossfader, "crossfader" }, { &buildUpSlider, "build_up" }, { &resonanceKnob, "perf_reso" } };
    for (const auto& [slider, id] : performSliders)
    {
        slider->setWantsKeyboardFocus (false);
        performSliderAttachments.push_back (std::make_unique<SliderAttachment> (state, id, *slider));
        controlParameters[slider] = id;
        addChildComponent (*slider);
    }
    xyPad = std::make_unique<XYPad> (*this);
    addChildComponent (*xyPad);

    // Outside gear
    styleButton (externalTab, cyan);
    externalTab.setRadioGroupId (17);
    externalTab.onClick = [this] { showBottom (6); };
    addAndMakeVisible (externalTab);
    const std::pair<juce::TextButton*, const char*> extButtons[] = { { &thruButton, "midi_thru" }, { &clockOutButton, "clock_out" }, { &clockInButton, "clock_in" } };
    for (const auto& [button, id] : extButtons)
    {
        styleButton (*button, cyan);
        externalButtonAttachments.push_back (std::make_unique<ButtonAttachment> (state, id, *button));
        controlParameters[button] = id;
        addChildComponent (*button);
    }
    for (int c = 0; c < activeChannels; ++c)
    {
        auto& b = outsideButtons[(size_t) c];
        b.setButtonText (channelName (c));
        styleButton (b, channelColours[c]);
        externalButtonAttachments.push_back (std::make_unique<ButtonAttachment> (state, RhythmicAcidProcessor::externalId (c), b));
        controlParameters[&b] = RhythmicAcidProcessor::externalId (c);
        addChildComponent (b);
    }
    const std::pair<juce::ComboBox*, const char*> extBoxes[] = { { &midiOutBox, "midi_out" }, { &cvChannelBox, "cv_channel" }, { &cvScaleBox, "cv_scale" } };
    for (const auto& [box, id] : extBoxes)
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (id)))
            box->addItemList (choice->choices, 1);
        box->setWantsKeyboardFocus (false);
        externalBoxAttachments.push_back (std::make_unique<ComboAttachment> (state, id, *box));
        controlParameters[box] = id;
        addChildComponent (*box);
    }

    addMouseListener (this, true);

    overlay = std::make_unique<Overlay> (*this);
    keyPage = std::make_unique<KeyPage> (*this);
    addChildComponent (*overlay);
    addChildComponent (*keyPage);

    showBottom (0);

    setWantsKeyboardFocus (true);
    setSize (editorWidth, editorHeight);
    refresh();
    startTimerHz (30);
}

RhythmicAcidPanel::~RhythmicAcidPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
    for (const auto& held : heldKeys)
        processor.playKeyNote (held.note, 0.0f, false, held.channel);
}

//==============================================================================
juce::Rectangle<int> RhythmicAcidPanel::tileBounds (int c) const    { return { 32 + c * 103, 170, 97, 68 }; }
juce::Rectangle<int> RhythmicAcidPanel::patternBounds (int i) const { return { 470 + i * 42, 84, 38, 30 }; }
juce::Rectangle<int> RhythmicAcidPanel::stepBounds (int b) const    { return { 36 + juce::roundToInt (b * 45.5), 332, 41, 72 }; }
juce::Rectangle<int> RhythmicAcidPanel::pageBounds (int p) const    { return { 392 + p * 36, 292, 32, 26 }; }

void RhythmicAcidPanel::resized()
{
    playButton.setBounds (36, 84, 130, 30);
    midiOutButton.setBounds (1086, 34, 94, 22);

    for (int c = 0; c < activeChannels; ++c)
    {
        const auto tile = tileBounds (c);
        channels[(size_t) c].own.setBounds (tile.getX() + 6, tile.getY() + 40, 38, 22);
        channels[(size_t) c].solo.setBounds (tile.getX() + 48, tile.getY() + 40, 22, 22);
        channels[(size_t) c].mute.setBounds (tile.getX() + 72, tile.getY() + 40, 22, 22);
    }

    lengthDown.setBounds (96, 292, 28, 26);
    lengthUp.setBounds (170, 292, 28, 26);
    speedDown.setBounds (262, 292, 28, 26);
    speedUp.setBounds (336, 292, 28, 26);
    clearButton.setBounds (690, 292, 74, 26);

    pulsesSlider.setBounds (90, 420, 160, 26);
    stepsSlider.setBounds (306, 420, 160, 26);
    rotationSlider.setBounds (528, 420, 146, 26);
    euclidButton.setBounds (684, 420, 80, 26);
    swingSlider.setBounds (90, 470, 240, 26);

    trigButton.setBounds (806, 300, 110, 28);
    accentButton.setBounds (926, 300, 110, 28);
    slideButton.setBounds (1046, 300, 118, 28);

    int y = 342;
    for (auto* s : { &noteSlider, &velocitySlider, &lengthSlider, &probabilitySlider, &microSlider, &retrigSlider, &rateSlider })
    {
        s->setBounds (890, y, 274, 26);
        y += 30;
    }

    for (int slot = 0; slot < maxLocks; ++slot)
    {
        lockRows[(size_t) slot].param.setBounds (806, 590 + slot * 32, 124, 24);
        lockRows[(size_t) slot].slider.setBounds (938, 590 + slot * 32, 226, 26);
    }

    static constexpr int order[2][13] = { { paramTune, paramDecay, paramAttack, paramColor, paramShape, paramAccent, paramGlide, paramDrive,
                                            paramLevel, paramPan, paramDelaySend, paramReverbSend, paramInsert },
                                          { paramCutoff, paramResonance, paramFilterType, paramEnvMod, paramLfo1Rate, paramLfo1Depth, paramLfo1Target,
                                            paramLfo2Rate, paramLfo2Depth, paramLfo2Target, paramDuck, paramModel, paramInsertMix } };
    for (int row = 0; row < 2; ++row)
        for (int i = 0; i < 13; ++i)
            if (order[row][i] >= 0)
                soundKnobs[(size_t) order[row][i]].setBounds (27 + i * 57, 610 + row * 80, 55, 62);

    samplerTab.setBounds (988, 775, 84, 20);
    mixTab.setBounds (1080, 775, 84, 20);
    {
        juce::TextButton* tabs[] = { &playTab, &funnyTab, &performTab, &songTab, &samplerTab, &mixTab, &externalTab };
        for (int i = 0; i < 7; ++i)
            tabs[i]->setBounds (636 + i * 76, 775, 70, 20);
    }
    midiOutBox.setBounds (100, 812, 120, 24);
    thruButton.setBounds (230, 812, 92, 24);
    clockOutButton.setBounds (328, 812, 96, 24);
    clockInButton.setBounds (430, 812, 90, 24);
    cvChannelBox.setBounds (100, 850, 120, 24);
    cvScaleBox.setBounds (230, 850, 150, 24);
    for (int c = 0; c < activeChannels; ++c)
        outsideButtons[(size_t) c].setBounds (560 + (c % 6) * 100, (c < 6 ? 812 : 850), 94, 24);
    xyPad->setBounds (36, 798, 220, 86);
    stutterButton.setBounds (270, 800, 90, 30);
    tapeStopButton.setBounds (366, 800, 96, 30);
    fillButton.setBounds (468, 800, 70, 30);
    stutterBox.setBounds (270, 852, 90, 24);
    buildUpSlider.setBounds (430, 852, 108, 24);
    sceneABox.setBounds (560, 800, 64, 26);
    storeAButton.setBounds (630, 800, 74, 26);
    storeBButton.setBounds (930, 800, 74, 26);
    sceneBBox.setBounds (1010, 800, 64, 26);
    crossfader.setBounds (560, 846, 514, 30);
    resonanceKnob.setBounds (1090, 806, 70, 72);
    songModeButton.setBounds (36, 848, 100, 26);
    songAddButton.setBounds (142, 848, 60, 26);
    songDeleteButton.setBounds (208, 848, 70, 26);
    songLessButton.setBounds (284, 848, 40, 26);
    songMoreButton.setBounds (330, 848, 40, 26);
    songClearButton.setBounds (376, 848, 64, 26);
    randomButton.setBounds (684, 470, 80, 26);
    conditionBox.setBounds (1040, 262, 124, 22);
    funnyButton.setBounds (36, 804, 96, 26);
    keyFollowButton.setBounds (138, 804, 100, 26);
    echoButton.setBounds (244, 804, 70, 26);
    tempoLockButton.setBounds (320, 804, 104, 26);
    for (size_t i = 0; i < funnySliders.size(); ++i)
        funnySliders[i].setBounds (84 + (int) i * 168, 852, 112, 24);
    delayTypeBox.setBounds (36, 818, 110, 24);
    delayTimeBox.setBounds (36, 852, 110, 24);
    reverbTypeBox.setBounds (310, 818, 110, 24);
    static constexpr int knobX[10] = { 156, 220, 430, 494, 580, 664, 800, 864, 928, 992 };
    for (size_t i = 0; i < mixKnobs.size(); ++i)
        mixKnobs[i].setBounds (knobX[i], 818, 60, 62);
    inputDuckKnob.setBounds (1056, 818, 60, 62);
    limiterButton.setBounds (664 + 66, 834, 60, 24);


    keyboard->setBounds (36, 800, 700, 80);
    octaveDown.setBounds (750, 800, 56, 26);
    octaveUp.setBounds (810, 800, 56, 26);
    recordButton2.setBounds (876, 800, 64, 26);
    quantizeKnob.setBounds (1010, 800, 154, 26);
    scaleLockButton.setBounds (750, 848, 116, 26);
    rootBox.setBounds (876, 848, 64, 26);
    scaleBox.setBounds (946, 848, 218, 26);
    saveButton.setBounds (380, 30, 56, 22);
    openButton.setBounds (440, 30, 56, 22);
    keyMapButton.setBounds (500, 30, 76, 22);
    fullMapButton.setBounds (580, 30, 80, 22);
    overlay->setBounds (getLocalBounds());
    keyPage->setBounds (getLocalBounds());

    loadButton.setBounds (672, 800, 64, 26);
    recordButton.setBounds (742, 800, 78, 26);
    resampleButton.setBounds (826, 800, 88, 26);
    barsBox.setBounds (920, 800, 118, 26);
    slicesDown.setBounds (726, 848, 28, 26);
    slicesUp.setBounds (800, 848, 28, 26);
    reverseButton.setBounds (826, 848, 88, 26);
    stretchBox.setBounds (920, 848, 118, 26);
    toStepsButton.setBounds (1046, 800, 118, 74);
}

void RhythmicAcidPanel::attachSound()
{
    if (attachedChannel == channel)
        return;
    attachedChannel = channel;
    for (int k = 0; k < numParams; ++k)
    {
        soundAttachments[(size_t) k].reset();
        soundAttachments[(size_t) k] = std::make_unique<SliderAttachment> (processor.getParameters(), RhythmicAcidProcessor::paramId (channel, k),
                                                                           soundKnobs[(size_t) k]);
        soundKnobs[(size_t) k].setColour (juce::Slider::rotarySliderFillColourId, channelColours[channel]);
        controlParameters[&soundKnobs[(size_t) k]] = RhythmicAcidProcessor::paramId (channel, k);
    }
    const auto role = roleOf (channel);
    soundKnobs[(size_t) paramModel].setVisible (role == Role::rave || role == Role::scifi || role == Role::space);
}

juce::String RhythmicAcidPanel::valueText (int param, double normalised) const
{
    if (param < 0 || param >= numParams)
        return {};
    if (auto* p = processor.getParameters().getParameter (RhythmicAcidProcessor::paramId (channel, param)))
        return p->getText ((float) normalised, 12) + (p->getLabel().isNotEmpty() && p->getLabel() != "%" ? " " + p->getLabel() : juce::String());
    return juce::String (normalised, 2);
}

//==============================================================================
void RhythmicAcidPanel::selectChannel (int index)
{
    channel = juce::jlimit (0, activeChannels - 1, index);
    page = juce::jlimit (0, 7, selectedStep / 16);
    attachSound();
    updateInspector();
    repaint();
}

int RhythmicAcidPanel::lastNoteOfTrack() const
{
    const auto& track = pattern.tracks[(size_t) channel];
    for (int k = 0; k < maxSteps; ++k)
    {
        const auto& s = track.steps[(size_t) ((selectedStep - k + maxSteps) % maxSteps)];
        if (s.hasTrig())
            return s.note;
    }
    return defaultNote (channel);
}

void RhythmicAcidPanel::editStep (const std::function<void (Step&)>& edit)
{
    const int c = channel, i = selectedStep;
    processor.editPattern (editing, [&edit, c, i] (Pattern& p) { edit (p.tracks[(size_t) c].steps[(size_t) i]); });
    processor.copyPattern (editing, pattern);
    updateInspector();
    repaint();
}

void RhythmicAcidPanel::editTrack (const std::function<void (Track&)>& edit)
{
    const int c = channel;
    processor.editPattern (editing, [&edit, c] (Pattern& p) { edit (p.tracks[(size_t) c]); });
    processor.copyPattern (editing, pattern);
    updateInspector();
    repaint();
}

void RhythmicAcidPanel::clickStep (int button, bool selectOnly)
{
    const int index = page * 16 + button;
    if (button < 0 || button > 15 || index >= maxSteps)
        return;

    selectedStep = index;
    if (! selectOnly)
    {
        const bool wasOn = pattern.tracks[(size_t) channel].steps[(size_t) index].hasTrig();
        const int note = lastNoteOfTrack();
        if (index >= pattern.tracks[(size_t) channel].length)
            editTrack ([index] (Track& t) { t.length = (std::uint8_t) juce::jmin (maxSteps, (index / 16 + 1) * 16); });
        editStep ([wasOn, note] (Step& s)
        {
            s.setFlag (Step::trigFlag, ! wasOn);
            if (! wasOn)
                s.note = (std::uint8_t) note;
        });
    }
    updateInspector();
    repaint();
}

void RhythmicAcidPanel::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
    {
        // A right-click on a control: MIDI learn.
        if (e.mods.isPopupMenu())
            if (const auto id = parameterOf (e.eventComponent); id.isNotEmpty())
                showControlMenu (*e.eventComponent, id);
        return;
    }

    grabKeyboardFocus();
    const auto pos = e.getPosition();

    for (int c = 0; c < activeChannels; ++c)
        if (tileBounds (c).contains (pos))
            return selectChannel (c);

    for (int i = 0; i < numPatterns; ++i)
        if (patternBounds (i).contains (pos))
            return processor.selectPattern (i);

    for (int b = 0; b < 16; ++b)
        if (stepBounds (b).contains (pos))
            return clickStep (b, e.mods.isShiftDown() || e.mods.isPopupMenu());

    for (int p = 0; p < 8; ++p)
        if (pageBounds (p).contains (pos))
        {
            page = p;
            repaint();
            return;
        }

    if (bottomTab == 5)
        for (int i = 0; i < std::min (songLength, 15); ++i)
            if (songBounds (i).contains (pos))
            {
                songSelected = i;
                repaint();
                return;
            }
}

//==============================================================================
void RhythmicAcidPanel::updateInspector()
{
    {
        const juce::ScopedValueSetter<bool> guard (updating, true);
        conditionBox.setSelectedId (pattern.tracks[(size_t) channel].steps[(size_t) selectedStep].condition + 1, juce::dontSendNotification);
    }
    const juce::ScopedValueSetter<bool> guard (updating, true);
    const auto& track = pattern.tracks[(size_t) channel];
    const auto& s = track.steps[(size_t) selectedStep];

    trigButton.setToggleState (s.hasTrig(), juce::dontSendNotification);
    accentButton.setToggleState (s.hasAccent(), juce::dontSendNotification);
    slideButton.setToggleState (s.hasSlide(), juce::dontSendNotification);
    noteSlider.setValue (s.note, juce::dontSendNotification);
    velocitySlider.setValue (s.velocity, juce::dontSendNotification);
    lengthSlider.setValue (s.length, juce::dontSendNotification);
    probabilitySlider.setValue (s.probability, juce::dontSendNotification);
    microSlider.setValue (s.micro, juce::dontSendNotification);
    retrigSlider.setValue (s.retrigs, juce::dontSendNotification);
    rateSlider.setValue (s.retrigRate, juce::dontSendNotification);
    swingSlider.setValue (pattern.swing, juce::dontSendNotification);

    for (int slot = 0; slot < maxLocks; ++slot)
    {
        auto& row = lockRows[(size_t) slot];
        const auto& lock = s.locks[(size_t) slot];
        const bool active = lock.active() && lock.param < numParams;
        row.param.setSelectedId (active ? lock.param + 2 : 1, juce::dontSendNotification);
        row.slider.setValue (active ? lock.normalised() : 0.0, juce::dontSendNotification);
        row.slider.setEnabled (active);
        row.slider.setAlpha (active ? 1.0f : 0.35f);
        row.slider.updateText();
    }
}

void RhythmicAcidPanel::refresh()
{
    transport = processor.getTransport();
    midi = processor.getMidiMonitor();
    editing = processor.getSelectedPattern();
    processor.copyPattern (editing, pattern);

    const float peak = processor.takeSidechainPeak();
    sidechainLevel = std::max (peak, sidechainLevel * 0.85f);

    for (int c = 0; c < activeChannels; ++c)
    {
        auto& ch = channels[(size_t) c];
        const auto count = processor.getTriggerCount (c);
        ch.light = count != ch.lastCount ? 1.0f : ch.light * 0.8f;
        ch.lastCount = count;
    }

    playButton.setToggleState (processor.getOwnClockRunning(), juce::dontSendNotification);
    midiOutButton.setToggleState (processor.getMidiOutTest(), juce::dontSendNotification);
    updateInspector();
    refreshSampler();
    listening = processor.getListening();
    processor.readBank ([this] (const groovebox::Bank& b)
    {
        song = b.song;
        songLength = b.songLength;
        for (int i = 0; i < numScenes; ++i)
            sceneStored[(size_t) i] = b.scenes[(size_t) i].stored;
    });
    if (xyPad != nullptr && xyPad->isVisible())
        xyPad->repaint();
    onsetLight = listening.onsets != lastOnsets ? 1.0f : onsetLight * 0.75f;
    lastOnsets = listening.onsets;
    if (keyboard != nullptr && keyboard->isVisible())
        keyboard->repaint();
    if (isKeyOverlayShown())
        overlay->repaint();
    repaint();
}

//==============================================================================
void RhythmicAcidPanel::refreshSampler()
{
    using State = groovebox::Recorder::State;
    samplerSettings = processor.getSamplerSettings();

    const auto version = processor.getSampleVersion();
    if (version != shownSampleVersion)
    {
        shownSampleVersion = version;
        const auto sample = processor.getSample();
        waveform.assign ((size_t) waveWidth, { 0.0f, 0.0f });
        sampleName = sample != nullptr ? juce::String (sample->name) : juce::String ("no sample");
        sampleSeconds = sample != nullptr && sample->sampleRate > 0.0 ? sample->length() / sample->sampleRate : 0.0;
        const int n = sample != nullptr ? sample->length() : 0;
        for (int x = 0; x < waveWidth && n > 0; ++x)
        {
            const int from = (int) ((juce::int64) n * x / waveWidth);
            const int to = juce::jmax (from + 1, (int) ((juce::int64) n * (x + 1) / waveWidth));
            float lo = 0.0f, hi = 0.0f;
            for (int i = from; i < to && i < n; ++i)
            {
                const float v = 0.5f * (sample->left[(size_t) i] + sample->right[(size_t) i]);
                lo = juce::jmin (lo, v);
                hi = juce::jmax (hi, v);
            }
            waveform[(size_t) x] = { lo, hi };
        }
    }

    const auto previous = recorderState;
    recorderState = processor.getRecorderState();
    const bool busy = recorderState == State::armed || recorderState == State::recording;
    const bool fromInput = processor.getRecorderSource() == groovebox::Recorder::Source::input;
    if ((previous == State::armed || previous == State::recording) && ! busy)
        samplerMessage = "New sample: " + sampleName;

    recordButton.setButtonText (busy && fromInput ? (recorderState == State::armed ? "CANCEL" : "STOP") : "REC IN");
    resampleButton.setButtonText (busy && ! fromInput ? (recorderState == State::armed ? "CANCEL" : "STOP") : "RESAMPLE");
    reverseButton.setToggleState (samplerSettings.reverse, juce::dontSendNotification);
    int stretchItem = 1;
    for (int id = 2; id <= 5; ++id)
        if (barsOfItem (id) == samplerSettings.stretchBars)
            stretchItem = id;
    updating = true;
    stretchBox.setSelectedId (stretchItem, juce::dontSendNotification);
    updating = false;
}

void RhythmicAcidPanel::changeSampler (const std::function<void (groovebox::SamplerSettings&)>& change)
{
    auto settings = processor.getSamplerSettings();
    change (settings);
    processor.setSamplerSettings (settings);
    refreshSampler();
    repaint();
}

void RhythmicAcidPanel::showBottom (int tab)
{
    bottomTab = juce::jlimit (0, 6, tab);
    externalTab.setToggleState (bottomTab == 6, juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) &midiOutBox, (juce::Component*) &thruButton, (juce::Component*) &clockOutButton,
                                (juce::Component*) &clockInButton, (juce::Component*) &cvChannelBox, (juce::Component*) &cvScaleBox })
        c->setVisible (bottomTab == 6);
    for (auto& b : outsideButtons)
        b.setVisible (bottomTab == 6);
    const bool sampler = bottomTab == 0, mix = bottomTab == 1, play = bottomTab == 2, funny = bottomTab == 3, perform = bottomTab == 4,
               songShown = bottomTab == 5;
    funnyTab.setToggleState (funny, juce::dontSendNotification);
    performTab.setToggleState (perform, juce::dontSendNotification);
    songTab.setToggleState (songShown, juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) xyPad.get(), (juce::Component*) &stutterButton, (juce::Component*) &tapeStopButton,
                                (juce::Component*) &fillButton, (juce::Component*) &stutterBox, (juce::Component*) &buildUpSlider,
                                (juce::Component*) &sceneABox, (juce::Component*) &storeAButton, (juce::Component*) &storeBButton,
                                (juce::Component*) &sceneBBox, (juce::Component*) &crossfader, (juce::Component*) &resonanceKnob })
        if (c != nullptr)
            c->setVisible (perform);
    for (juce::Component* c : { (juce::Component*) &songModeButton, (juce::Component*) &songAddButton, (juce::Component*) &songDeleteButton,
                                (juce::Component*) &songLessButton, (juce::Component*) &songMoreButton, (juce::Component*) &songClearButton })
        c->setVisible (songShown);
    for (juce::Component* c : { (juce::Component*) &funnyButton, (juce::Component*) &keyFollowButton, (juce::Component*) &echoButton,
                                (juce::Component*) &tempoLockButton, (juce::Component*) &funnySliders[0], (juce::Component*) &funnySliders[1],
                                (juce::Component*) &funnySliders[2] })
        c->setVisible (funny);
    samplerTab.setToggleState (sampler, juce::dontSendNotification);
    mixTab.setToggleState (mix, juce::dontSendNotification);
    playTab.setToggleState (play, juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) keyboard.get(), (juce::Component*) &octaveDown, (juce::Component*) &octaveUp,
                                (juce::Component*) &recordButton2, (juce::Component*) &quantizeKnob, (juce::Component*) &scaleLockButton,
                                (juce::Component*) &rootBox, (juce::Component*) &scaleBox })
        if (c != nullptr)
            c->setVisible (play);
    for (juce::Component* c : { (juce::Component*) &loadButton, (juce::Component*) &recordButton, (juce::Component*) &resampleButton,
                                (juce::Component*) &slicesDown, (juce::Component*) &slicesUp, (juce::Component*) &reverseButton,
                                (juce::Component*) &toStepsButton, (juce::Component*) &barsBox, (juce::Component*) &stretchBox })
        c->setVisible (sampler);
    for (juce::Component* c : { (juce::Component*) &delayTypeBox, (juce::Component*) &delayTimeBox, (juce::Component*) &reverbTypeBox,
                                (juce::Component*) &limiterButton, (juce::Component*) &inputDuckKnob })
        c->setVisible (mix);
    for (auto& knob : mixKnobs)
        knob.setVisible (mix);
    repaint();
}

void RhythmicAcidPanel::paintMix (juce::Graphics& g)
{
    drawPanel (g, { 20, 770, 1160, 120 }, "MIX  -  sends are set per channel (DELAY, REVERB, DUCK in SOUND); channels on their own output stay dry", lime);

    const auto group = [&g] (const juce::String& name, int x, int w, juce::Colour colour)
    {
        g.setColour (colour.withAlpha (0.5f));
        g.fillRect (x, 798, w, 1);
        g.setColour (colour);
        g.setFont (font (10.0f, true));
        g.drawText (name, x, 799, w, 14, juce::Justification::centredLeft);
    };
    group ("DELAY", 36, 246, lime);
    group ("REVERB", 310, 246, lime);
    group ("DUCK", 580, 64, lime);
    group ("MASTER", 664, 126, lime);
    group ("INPUT  (the sidechain as a channel)", 800, 316, cyan);

    static constexpr const char* names[] = { "FEEDBACK", "TONE", "DECAY", "TONE", "RELEASE", "COMP", "LEVEL", "PAN", "DELAY", "REVERB" };
    g.setColour (dim);
    g.setFont (font (9.0f, true));
    for (size_t i = 0; i < mixKnobs.size(); ++i)
        g.drawText (names[i], mixKnobs[i].getX() - 4, 811, mixKnobs[i].getWidth() + 8, 10, juce::Justification::centred);
    g.drawText ("DUCK", inputDuckKnob.getX() - 4, 811, inputDuckKnob.getWidth() + 8, 10, juce::Justification::centred);
}

void RhythmicAcidPanel::paintPlay (juce::Graphics& g)
{
    const int learned = processor.getLearnedNotes();
    const double ms = processor.getLearnedTiming() * 0.25 * 60000.0 / std::max (20.0, transport.bpm);
    const juce::String sync = learned == 0 ? juce::String ("SYNC: learns your timing as you record")
                                           : "SYNC: you play " + juce::String (std::abs (ms), 0) + " ms " + (ms >= 0.0 ? "late" : "early")
                                                 + " (from " + juce::String (learned) + " notes), taken off";
    drawPanel (g, { 20, 770, 1160, 120 }, "PLAY  -  " + juce::String (channelName (channel)) + " from " + noteName (noteFor (channel, 0))
                                              + "  -  " + sync, pink);
    label (g, "QUANTIZE", 948, 801, 62);
    if (processor.getParameters().getRawParameterValue ("record")->load() > 0.5f)
    {
        g.setColour (transport.clockRunning ? pink : pink.withAlpha (0.5f));
        g.setFont (font (10.0f, true));
        g.drawText (transport.clockRunning ? "RECORDING INTO " + juce::String (patternName (editing)) : juce::String ("REC WAITS FOR THE CLOCK"),
                    750, 828, 300, 16, juce::Justification::centredLeft);
    }
}

void RhythmicAcidPanel::paintFunny (juce::Graphics& g)
{
    const auto yellow = juce::Colour (0xffffd23f);
    drawPanel (g, { 20, 770, 1160, 120 }, "FUNNY MODE  -  reacts to the instrument on the sidechain input", yellow);
    static constexpr const char* names[] = { "HITS", "ENERGY", "SPACE" };
    for (size_t i = 0; i < funnySliders.size(); ++i)
        label (g, names[i], funnySliders[i].getX() - 48, 852, 46);

    // What it hears.
    const int x = 580;
    label (g, "HEARING", x, 799, 60);
    g.setColour (juce::Colour (0xff0a0d14));
    g.fillRoundedRectangle ((float) x + 64.0f, 806.0f, 110.0f, 10.0f, 3.0f);
    g.setColour (listening.playing ? yellow : dim);
    g.fillRoundedRectangle ((float) x + 64.0f, 806.0f, 110.0f * listening.level, 10.0f, 3.0f);
    g.setColour (yellow.withAlpha (0.15f + 0.85f * onsetLight));
    g.fillEllipse ((float) x + 180.0f, 804.0f, 14.0f, 14.0f);

    static const char* pitchNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    g.setColour (text);
    g.setFont (font (12.0f, true));
    g.drawText (listening.note >= 0 ? noteName (listening.note) + "  " + juce::String (juce::roundToInt (listening.pitch)) + " Hz" : juce::String ("-"),
                x + 204, 800, 110, 20, juce::Justification::centredLeft);
    g.drawText (listening.keyConfidence > 0.0f ? juce::String (pitchNames[((listening.keyRoot % 12) + 12) % 12]) + (listening.keyMinor ? " minor  " : " major  ")
                                                     + juce::String (juce::roundToInt (100.0f * listening.keyConfidence)) + "%"
                                               : juce::String ("key: listening"),
                x + 314, 800, 140, 20, juce::Justification::centredLeft);
    g.drawText (listening.tempo > 0.0 ? juce::String (listening.tempo, 1) + " BPM" : juce::String ("tempo: -"), x + 458, 800, 126, 20,
                juce::Justification::centredLeft);

    // The pitch classes it has heard.
    float most = 0.0001f;
    for (float c : listening.chroma)
        most = std::max (most, c);
    for (int i = 0; i < 12; ++i)
    {
        const float h = 34.0f * listening.chroma[(size_t) i] / most;
        g.setColour (i == listening.keyRoot ? yellow : yellow.withAlpha (0.45f));
        g.fillRect ((float) x + (float) i * 22.0f, 866.0f - h, 18.0f, h);
        g.setColour (dim);
        g.setFont (font (8.5f, true));
        g.drawText (pitchNames[i], x + i * 22 - 2, 868, 22, 12, juce::Justification::centred);
    }

    // What it does about it.
    juce::StringArray doing;
    const auto& state = processor.getParameters();
    const bool on = state.getRawParameterValue ("funny")->load() > 0.5f;
    if (! on)
        doing.add ("Switch on FUNNY MODE to react");
    else
    {
        if (state.getRawParameterValue ("funny_key")->load() > 0.5f)
            doing.add ("KEY FOLLOW: " + (listening.transpose == 0 ? juce::String ("home key") : (listening.transpose > 0 ? "+" : "") + juce::String (listening.transpose) + " semitones"));
        if (state.getRawParameterValue ("funny_echo")->load() > 0.5f)
            doing.add (listening.answering ? juce::String ("ECHO: answering") : juce::String ("ECHO: listening"));
    }
    if (state.getRawParameterValue ("tempo_lock")->load() > 0.5f)
        doing.add (transport.hostPlaying ? juce::String ("LOCK: the host's clock leads (in Live, try Tempo Follower)")
                                         : (listening.tempo > 0.0 ? "LOCK: own clock at " + juce::String (listening.tempo, 1) + " BPM" : juce::String ("LOCK: listening for a tempo")));
    g.setColour (on ? yellow : dim);
    g.setFont (font (10.5f, true));
    int y = 826;
    for (const auto& line : doing)
    {
        g.drawText (line, x + 284, y, 300, 14, juce::Justification::centredLeft);
        y += 16;
    }
}

void RhythmicAcidPanel::setParameter (const juce::String& id, float normalised)
{
    if (auto* p = processor.getParameters().getParameter (id))
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalised));
}

void RhythmicAcidPanel::paintPerform (juce::Graphics& g)
{
    drawPanel (g, { 20, 770, 1160, 120 }, "PERFORM  -  hold STUTTER, TAPE STOP or FILL; drag the pad (shift: stays)", pink);
    label (g, "BUILD-UP", 366, 852, 64);
    const auto sceneText = [this] (const juce::ComboBox& box)
    {
        const int i = box.getSelectedId() - 1;
        return i >= 0 && i < numScenes && sceneStored[(size_t) i] ? juce::String ("stored") : juce::String ("empty");
    };
    g.setColour (dim);
    g.setFont (font (10.0f, true));
    g.drawText ("SCENE A  " + sceneText (sceneABox), 712, 806, 120, 14, juce::Justification::centredLeft);
    g.drawText (sceneText (sceneBBox) + "  SCENE B", 806, 806, 120, 14, juce::Justification::centredRight);
    g.drawText ("CROSSFADER  -  moves what differs between the two scenes", 560, 832, 514, 12, juce::Justification::centred);
    g.drawText ("RESO", 1090, 798, 70, 12, juce::Justification::centred);
}

void RhythmicAcidPanel::paintExternal (juce::Graphics& g)
{
    drawPanel (g, { 20, 770, 1160, 120 }, "OUTSIDE GEAR  -  MIDI, clock, CV and gate", cyan);
    label (g, "MIDI OUT", 36, 812, 64);
    label (g, "CV", 36, 850, 64);
    g.setColour (dim);
    g.setFont (font (9.5f, true));
    const double clock = processor.getMidiClockBpm();
    g.drawText (clock > 0.0 ? "MIDI clock heard: " + juce::String (clock, 1) + " BPM" : juce::String ("No MIDI clock heard"),
                100, 796, 420, 13, juce::Justification::centredLeft);
    g.drawText ("OUTSIDE ONLY: the notes go out, the channel's own sound is off", 560, 796, 600, 13, juce::Justification::centredLeft);
    g.drawFittedText ("Channel 12 output: pitch left, gate right (DC-coupled interface). Ableton Link waits for the licence decision.",
                      388, 846, 166, 32, juce::Justification::centredLeft, 3);
}

void RhythmicAcidPanel::paintSong (juce::Graphics& g)
{
    const int playing = processor.getSongEntry();
    double bars = 0.0;
    processor.readBank ([&bars] (const groovebox::Bank& b) { bars = b.songBeats() / 4.0; });
    drawPanel (g, { 20, 770, 1160, 120 }, "SONG  -  ADD puts the pattern you edit at the end; click an entry to change it", pink);
    for (int i = 0; i < std::min (songLength, 15); ++i)
    {
        const auto r = songBounds (i).toFloat();
        g.setColour (i == playing ? pink.withAlpha (0.35f) : juce::Colour (0xff111724));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (i == songSelected ? juce::Colours::white : pink.withAlpha (0.4f));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, i == songSelected ? 2.0f : 1.0f);
        g.setColour (text);
        g.setFont (font (11.0f, true));
        g.drawText (patternName (song[(size_t) i].pattern), r.toNearestInt().withTrimmedBottom (16), juce::Justification::centred);
        g.setColour (dim);
        g.setFont (font (9.5f, true));
        g.drawText ("x" + juce::String (song[(size_t) i].repeats), r.toNearestInt().withTrimmedTop (20), juce::Justification::centred);
    }
    if (songLength > 15)
    {
        g.setColour (dim);
        g.drawText ("+" + juce::String (songLength - 15), 1086, 810, 70, 20, juce::Justification::centredLeft);
    }
    g.setColour (dim);
    g.setFont (font (11.0f, true));
    g.drawText (songLength == 0 ? juce::String ("No song yet")
                                : juce::String (songLength) + " entries, " + juce::String (bars, 0) + " bars, then from the top"
                                      + (processor.getParameters().getRawParameterValue ("song_mode")->load() > 0.5f ? "  -  playing along the timeline" : ""),
                452, 851, 700, 20, juce::Justification::centredLeft);
}

std::vector<RhythmicAcidPanel::Badge> RhythmicAcidPanel::badges() const
{
    std::vector<Badge> result;
    juce::StringArray elsewhere;
    std::map<juce::Component*, int> stacked;
    const auto on = [&] (juce::Rectangle<int> r, const juce::String& t, juce::Colour c) { result.push_back ({ r, t, c }); };
    const auto onComponent = [&] (juce::Component& comp, const juce::String& t, juce::Colour c)
    {
        if (! comp.isVisible())
            return false;
        const auto r = getLocalArea (&comp, comp.getLocalBounds());
        const int n = stacked[&comp]++;
        on ({ r.getX() + n * 46, r.getY() - 8, 44, 16 }, t, c);
        return true;
    };

    for (const auto& [key, action] : processor.keyMap.all())
    {
        const auto name = key.toUpperCase();
        switch (action.type)
        {
            case KeyAction::note:
                if (bottomTab == 2 && keyboard != nullptr && action.value < Keyboard::numKeys)
                {
                    const auto r = getLocalArea (keyboard.get(), keyboard->keyBounds (action.value).toNearestInt());
                    on (juce::Rectangle<int> (r.getCentreX() - 12, r.getY() + (Keyboard::isBlack (action.value) ? 4 : 50), 24, 16), name, juce::Colours::white);
                }
                break;
            case KeyAction::pad:
            {
                const auto tile = tileBounds (juce::jlimit (0, activeChannels - 1, action.value));
                on ({ tile.getRight() - 30, tile.getY() + 4, 26, 16 }, name, juce::Colours::white);
                break;
            }
            case KeyAction::select:
            {
                const auto tile = tileBounds (juce::jlimit (0, activeChannels - 1, action.value));
                on ({ tile.getRight() - 58, tile.getY() + 4, 26, 16 }, name, juce::Colour (0xffc9d2e3));
                break;
            }
            case KeyAction::play:
                onComponent (const_cast<juce::TextButton&> (playButton), name, juce::Colours::white);
                break;
            case KeyAction::record:
                if (! onComponent (const_cast<juce::TextButton&> (recordButton2), name, juce::Colours::white))
                    elsewhere.add (name + " REC");
                break;
            case KeyAction::octaveDown:
                if (! onComponent (const_cast<juce::TextButton&> (octaveDown), name, juce::Colours::white))
                    elsewhere.add (name + " OCT -");
                break;
            case KeyAction::octaveUp:
                if (! onComponent (const_cast<juce::TextButton&> (octaveUp), name, juce::Colours::white))
                    elsewhere.add (name + " OCT +");
                break;
            case KeyAction::none:
            default:
                break;
        }
    }
    if (bottomTab != 2)
        elsewhere.add ("A-row and W-row: notes (open PLAY to see them on the keys)");

    for (const auto& [component, id] : controlParameters)
        if (const auto mapping = processor.getMidiMapping (id); mapping.isNotEmpty())
            onComponent (*component, mapping.replace ("CC ", "CC"), cyan);

    if (! elsewhere.isEmpty())
        on ({ 20, 152, 1160, 18 }, "ALSO:  " + elsewhere.joinIntoString ("   "), juce::Colour (0xffc9d2e3));
    return result;
}

void RhythmicAcidPanel::showControlMenu (juce::Component& target, const juce::String& id)
{
    juce::PopupMenu menu;
    auto* parameter = processor.getParameters().getParameter (id);
    menu.addSectionHeader (parameter != nullptr ? parameter->getName (40) : id);
    menu.addItem (1, "MIDI learn: move a control on your controller");
    const auto mapping = processor.getMidiMapping (id);
    if (mapping.isNotEmpty())
        menu.addItem (2, "Forget " + mapping);
    if (processor.getMidiLearnTarget().isNotEmpty())
        menu.addItem (3, "Cancel MIDI learn");

    juce::Component::SafePointer<RhythmicAcidPanel> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe, id] (int result)
    {
        if (safe == nullptr)
            return;
        if (result == 1) safe->processor.startMidiLearn (id);
        if (result == 2) safe->processor.forgetMidi (id);
        if (result == 3) safe->processor.cancelMidiLearn();
        safe->repaint();
    });
}

juce::String RhythmicAcidPanel::parameterOf (juce::Component* c) const
{
    for (; c != nullptr && c != this; c = c->getParentComponent())
        if (const auto it = controlParameters.find (c); it != controlParameters.end())
            return it->second;
    return {};
}

void RhythmicAcidPanel::showKeyOverlay (bool show)
{
    if (overlay == nullptr)
        return;
    overlay->setVisible (show);
    overlay->toFront (false);
    repaint();
}

bool RhythmicAcidPanel::isKeyOverlayShown() const noexcept
{
    return overlay != nullptr && overlay->isVisible();
}

void RhythmicAcidPanel::showKeyPage (bool show)
{
    if (keyPage == nullptr)
        return;
    keyPage->setVisible (show);
    if (show)
        keyPage->toFront (false);
    else
        grabKeyboardFocus();
    repaint();
}

void RhythmicAcidPanel::mouseUp (const juce::MouseEvent&) {}

void RhythmicAcidPanel::record (groovebox::Recorder::Source source)
{
    using State = groovebox::Recorder::State;
    const auto state = processor.getRecorderState();
    if (state == State::armed)
    {
        processor.cancelRecording();
        samplerMessage = "Recording cancelled";
    }
    else if (state == State::recording)
    {
        processor.stopRecording();
    }
    else
    {
        processor.startRecording (source, barsOfItem (barsBox.getSelectedId()));
        if (source == groovebox::Recorder::Source::output)
            samplerMessage = "Resampling the main mix";
        else
            samplerMessage = processor.isSidechainEnabled() ? "Recording the sidechain input"
                                                            : "Waiting for the sidechain input: route audio to it in the host";
    }
    refreshSampler();
    repaint();
}

bool RhythmicAcidPanel::loadSample (const juce::File& file)
{
    juce::String error;
    const bool ok = processor.loadSampleFile (file, error);
    samplerMessage = ok ? (error.isNotEmpty() ? error : "Loaded " + file.getFileName()) : error;
    refreshSampler();
    repaint();
    return ok;
}

bool RhythmicAcidPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension (audioExtensions))
            return true;
    return false;
}

void RhythmicAcidPanel::filesDropped (const juce::StringArray& files, int, int)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension (audioExtensions) && loadSample (juce::File (f)))
            break;
}

void RhythmicAcidPanel::paintSampler (juce::Graphics& g)
{
    using State = groovebox::Recorder::State;
    const auto colour = channelColours[7];
    const int slices = samplerSettings.slices;
    drawPanel (g, { 20, 770, 1160, 120 }, "SAMPLER  -  " + sampleName + "  -  " + juce::String (sampleSeconds, 2) + " s", colour);

    // Recording, or the last message.
    const bool blink = (juce::Time::getMillisecondCounter() / 300) % 2 == 0;
    g.setFont (font (11.0f, true));
    if (recorderState == State::armed)
    {
        g.setColour (blink ? pink : pink.withAlpha (0.4f));
        g.drawText ("ARMED  -  starts on the next bar", 420, 776, 210, 18, juce::Justification::centredRight);
    }
    else if (recorderState == State::recording)
    {
        g.setColour (pink);
        g.drawText ("REC  " + juce::String (processor.getSecondsRecorded(), 1) + " s", 420, 776, 210, 18, juce::Justification::centredRight);
    }
    else if (samplerMessage.isNotEmpty())
    {
        g.setColour (dim);
        g.drawText (samplerMessage, 420, 776, 210, 18, juce::Justification::centredRight);
    }

    // The waveform, with its slices.
    const juce::Rectangle<int> area (waveX, waveY, waveWidth, waveHeight);
    g.setColour (juce::Colour (0xff0a0d14));
    g.fillRoundedRectangle (area.toFloat(), 6.0f);
    for (int i = 1; i < slices; i += 2)
    {
        const int x0 = waveX + waveWidth * i / slices, x1 = waveX + waveWidth * (i + 1) / slices;
        g.setColour (colour.withAlpha (0.06f));
        g.fillRect (x0, waveY, x1 - x0, waveHeight);
    }
    const float mid = (float) waveY + waveHeight * 0.5f, half = waveHeight * 0.46f;
    g.setColour (colour.withAlpha (0.9f));
    for (int x = 0; x < (int) waveform.size(); ++x)
    {
        const auto [lo, hi] = waveform[(size_t) x];
        g.drawVerticalLine (waveX + x, mid - juce::jmin (1.0f, hi) * half, mid - juce::jmax (-1.0f, lo) * half + 1.0f);
    }
    g.setFont (font (9.0f, true));
    for (int i = 0; i < slices; ++i)
    {
        const int x = waveX + waveWidth * i / slices;
        if (i > 0)
        {
            g.setColour (lime.withAlpha (0.55f));
            g.drawVerticalLine (x, (float) waveY, (float) (waveY + waveHeight));
        }
        if (slices <= 16)
        {
            g.setColour (dim);
            g.drawText (juce::String (i + 1), x + 3, waveY + 2, 24, 12, juce::Justification::centredLeft);
        }
    }
    if (samplerSettings.reverse || samplerSettings.stretchBars > 0)
    {
        g.setColour (pink);
        g.drawText (juce::String (samplerSettings.reverse ? "REVERSED  " : "") + (samplerSettings.stretchBars > 0 ? "STRETCHED" : ""),
                    waveX + 8, waveY + waveHeight - 16, waveWidth - 16, 14, juce::Justification::centredRight);
    }

    label (g, "SLICES", 672, 849, 54);
    g.setColour (text);
    g.setFont (font (13.0f, true));
    g.drawText (juce::String (slices), 754, 849, 46, 24, juce::Justification::centred);
}

//==============================================================================
int RhythmicAcidPanel::noteFor (int c, int offset) const noexcept
{
    const int octave = 12 * processor.keyOctave;
    if (! isPitched (roleOf (c)))   // drums: the first key is the drum's own pitch
        return juce::jlimit (0, 127, defaultNote (c) + offset + octave);
    return juce::jlimit (0, 127, 60 + offset + octave);
}

bool RhythmicAcidPanel::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && processor.getMidiLearnTarget().isNotEmpty())
    {
        processor.cancelMidiLearn();
        repaint();
        return true;
    }

    const auto name = KeyMap::keyName (key);
    if (name == "tab")
    {
        tabHeld = true;
        showKeyOverlay (true);
        return true;
    }

    for (const auto& held : heldKeys)
        if (held.keyCode == key.getKeyCode())
            return true;   // auto-repeat of a key that is already down

    if (processor.keyMap.find (name).type == KeyAction::none)
    {
        processor.lastKey = key.getTextDescription() + "  (not mapped)";
        repaint();
        return false;
    }

    triggerKey (name, key.getKeyCode(), true);
    return true;
}

void RhythmicAcidPanel::triggerKey (const juce::String& name, int keyCode, bool down)
{
    if (! down)
        return;

    const auto action = processor.keyMap.find (name);
    HeldKey held { keyCode, -1, -1 };
    juce::String what;
    switch (action.type)
    {
        case KeyAction::note:
            held.channel = channel;
            held.note = noteFor (channel, action.value);
            what = noteName (held.note) + " " + channelName (channel);
            break;
        case KeyAction::pad:
            held.channel = juce::jlimit (0, activeChannels - 1, action.value);
            held.note = roleOf (held.channel) == Role::sampler ? 60 : defaultNote (held.channel);
            what = channelName (held.channel);
            break;
        case KeyAction::select:
            selectChannel (juce::jlimit (0, activeChannels - 1, action.value));
            what = "select " + juce::String (channelName (channel));
            break;
        case KeyAction::play:
            processor.setOwnClockRunning (! processor.getOwnClockRunning());
            what = "own clock " + juce::String (processor.getOwnClockRunning() ? "on" : "off");
            break;
        case KeyAction::record:
            if (auto* rec = processor.getParameters().getParameter ("record"))
                rec->setValueNotifyingHost (rec->getValue() > 0.5f ? 0.0f : 1.0f);
            what = "record";
            break;
        case KeyAction::octaveDown:
        case KeyAction::octaveUp:
            processor.keyOctave = juce::jlimit (-3, 3, processor.keyOctave + (action.type == KeyAction::octaveUp ? 1 : -1));
            what = "octave " + juce::String (processor.keyOctave);
            break;
        case KeyAction::none:
        default:
            break;
    }

    heldKeys.push_back (held);
    if (held.note >= 0)
        processor.playKeyNote (held.note, 0.8f, true, held.channel);
    processor.lastKey = name.toUpperCase() + "  ->  " + what;
    refresh();
}

bool RhythmicAcidPanel::keyStateChanged (bool isKeyDown)
{
    if (tabHeld && ! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::tabKey))
    {
        tabHeld = false;
        showKeyOverlay (keyMapButton.getToggleState());
    }
    if (! isKeyDown)
        releaseKeys();
    return false;
}

void RhythmicAcidPanel::releaseKeys()
{
    for (auto it = heldKeys.begin(); it != heldKeys.end();)
    {
        if (! juce::KeyPress::isKeyCurrentlyDown (it->keyCode))
        {
            if (it->note >= 0)
                processor.playKeyNote (it->note, 0.0f, false, it->channel);
            it = heldKeys.erase (it);
        }
        else
        {
            ++it;
        }
    }
}

void RhythmicAcidPanel::paint (juce::Graphics& g)
{
    g.fillAll (background);

    // Header
    {
        g.setFont (font (28.0f, true));
        const juce::String first ("RHYTHMIC "), second ("ACID");
        const int firstWidth = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), first);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2effc4), 24.0f, 0.0f, juce::Colour (0xff9b6bff), 24.0f + (float) firstWidth, 0.0f, false));
        g.drawText (first, 24, 14, firstWidth + 4, 36, juce::Justification::centredLeft);
        g.setColour (lime);
        g.drawText (second, 24 + firstWidth, 14, 110, 36, juce::Justification::centredLeft);
        g.setColour (pink);
        g.setFont (font (11.0f, true));
        g.drawText ("PHASE 11  -  EXTERNAL", 24 + firstWidth + 94, 24, 200, 18, juce::Justification::centredLeft);

        const bool knownHost = hostName.isNotEmpty() && hostName != "Unknown";
        const auto rate = transport.sampleRate > 0.0 ? juce::String (juce::roundToInt (transport.sampleRate)) + " Hz" : juce::String ("not running");
        g.setColour (dim);
        g.setFont (font (12.0f));
        g.drawText ((knownHost ? hostName + "  -  " : juce::String()) + wrapperName + "  -  " + rate + "  -  block " + juce::String (transport.blockSize),
                    560, 10, 620, 18, juce::Justification::centredRight);

        // The host checks of phase 0, in one line.
        const bool sidechainOn = processor.isSidechainEnabled();
        const float db = juce::Decibels::gainToDecibels (sidechainLevel, -90.0f);
        const juce::String sidechainText = ! sidechainOn ? "off" : (db > -70.0f ? juce::String (juce::roundToInt (db)) + " dB" : juce::String ("silent"));
        const juce::String midiText = midi.lastNote >= 0 ? noteName (midi.lastNote) + " (" + juce::String (midi.received) + ")" : juce::String ("-");
        const bool focus = hasKeyboardFocus (true);
        g.setColour (text);
        g.setFont (font (11.5f, true));
        g.drawText ("SIDECHAIN " + sidechainText + "     MIDI IN " + midiText + "     OUT " + juce::String (midi.sent)
                        + "     KEYS " + (focus ? juce::String ("ok") : juce::String ("click panel")) + "  " + processor.lastKey,
                    380, 34, 696, 22, juce::Justification::centredRight);
    }

    // Clock and patterns
    {
        drawPanel (g, { 20, 66, 1160, 66 }, {}, lime);
        const auto source = transport.midiClock ? juce::String ("MIDI CLOCK") : transport.hostPlaying ? juce::String ("HOST") : transport.ownClock ? juce::String ("OWN CLOCK") : juce::String ("STOPPED");
        g.setColour (transport.clockRunning ? lime : dim);
        g.setFont (font (15.0f, true));
        g.drawText (source, 180, 78, 120, 20, juce::Justification::centredLeft);
        g.setColour (text);
        g.setFont (font (13.0f, true));
        g.drawText (juce::String (transport.bpm, 1) + " BPM", 300, 78, 90, 20, juce::Justification::centredLeft);
        if (transport.clockRunning)
        {
            const double beat = std::max (0.0, transport.beat);
            g.drawText ("BAR " + juce::String ((int) std::floor (beat / 4.0) + 1) + "  BEAT " + juce::String ((int) std::floor (std::fmod (beat, 4.0)) + 1),
                        180, 100, 200, 20, juce::Justification::centredLeft);
        }

        const int playing = processor.getPlayingPattern(), queued = processor.getQueuedPattern();
        const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
        for (int i = 0; i < numPatterns; ++i)
        {
            const auto r = patternBounds (i).toFloat();
            const bool isPlaying = i == playing && transport.clockRunning;
            g.setColour (isPlaying ? lime.withAlpha (0.35f) : juce::Colour (0xff111724));
            g.fillRoundedRectangle (r, 5.0f);
            if (i == queued && blink)
            {
                g.setColour (lime);
                g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 1.5f);
            }
            if (i == editing)
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (r, 5.0f, 2.0f);
            }
            g.setColour (isPlaying ? lime : (i == editing ? text : dim));
            g.setFont (font (11.0f, true));
            g.drawText (patternName (i), r.toNearestInt(), juce::Justification::centred);
        }
        label (g, "PATTERN", 410, 87, 60);
    }

    // Channels
    {
        drawPanel (g, { 20, 142, 1160, 104 }, "CHANNELS  -  click one to edit it", cyan);
        for (int c = 0; c < activeChannels; ++c)
        {
            const auto tile = tileBounds (c);
            const auto colour = channelColours[c];
            const auto& ch = channels[(size_t) c];
            g.setColour (juce::Colour (0xff0f1420));
            g.fillRoundedRectangle (tile.toFloat(), 8.0f);
            g.setColour (c == channel ? colour : colour.withAlpha (0.35f));
            g.drawRoundedRectangle (tile.toFloat().reduced (0.5f), 8.0f, c == channel ? 2.0f : 1.0f);
            g.setColour (colour);
            g.fillRect (tile.getX() + 6, tile.getY() + 8, 4, 16);
            g.setFont (font (11.5f, true));
            g.drawText (channelName (c), tile.getX() + 14, tile.getY() + 5, 64, 20, juce::Justification::centredLeft);

            const juce::Point<float> centre ((float) tile.getRight() - 16.0f, (float) tile.getY() + 15.0f);
            g.setColour (colour.withAlpha (0.15f + 0.85f * ch.light));
            g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (centre));

            const bool own = ch.own.getToggleState(), busOn = processor.isChannelBusEnabled (c);
            g.setColour (own && busOn ? colour : dim);
            g.setFont (font (9.5f, true));
            g.drawText (! own ? "-> MAIN" : (busOn ? "-> OWN" : "-> MAIN (OFF)"), tile.getX() + 14, tile.getY() + 22, 80, 14,
                        juce::Justification::centredLeft);
        }
    }

    // Sequencer
    {
        const auto colour = channelColours[channel];
        const auto& track = pattern.tracks[(size_t) channel];
        drawPanel (g, { 20, 256, 760, 300 }, juce::String ("SEQUENCER  -  ") + channelName (channel) + "  -  " + patternName (editing), colour);

        label (g, "LENGTH", 36, 293, 60);
        g.setColour (text);
        g.setFont (font (13.0f, true));
        g.drawText (juce::String (track.length), 124, 293, 46, 24, juce::Justification::centred);
        label (g, "SPEED", 212, 293, 50);
        g.setColour (text);
        g.drawText (speedName (track.speed), 290, 293, 46, 24, juce::Justification::centred);

        const int playStep = editing == processor.getPlayingPattern() && transport.clockRunning ? processor.getTrackStep (channel) : -1;
        for (int p = 0; p < 8; ++p)
        {
            const auto r = pageBounds (p).toFloat();
            const bool used = p * 16 < track.length;
            g.setColour (p == page ? colour.withAlpha (0.4f) : juce::Colour (0xff111724));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (used ? (p == page ? text : dim) : dim.withAlpha (0.35f));
            g.setFont (font (11.0f, true));
            g.drawText (juce::String (p + 1), r.toNearestInt(), juce::Justification::centred);
            if (playStep >= 0 && playStep / 16 == p)
            {
                g.setColour (lime);
                g.fillEllipse (r.getRight() - 7.0f, r.getY() + 3.0f, 4.0f, 4.0f);
            }
        }

        const bool pitched = isPitched (roleOf (channel));
        for (int b = 0; b < 16; ++b)
        {
            const int index = page * 16 + b;
            const auto r = stepBounds (b).toFloat();
            const auto& s = track.steps[(size_t) index];
            const bool inside = index < track.length;

            if (! inside)
                g.setColour (juce::Colour (0xff0a0d14));
            else if (s.hasTrig())
                g.setColour (colour.withAlpha (0.25f + 0.55f * s.velocity / 127.0f));
            else
                g.setColour (juce::Colour (b % 4 == 0 ? 0xff182032 : 0xff111724));
            g.fillRoundedRectangle (r, 6.0f);

            if (index == playStep)
            {
                g.setColour (lime);
                g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f);
            }
            if (index == selectedStep)
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (r, 6.0f, 2.0f);
            }

            g.setFont (font (9.5f, true));
            g.setColour (inside ? (s.hasTrig() ? juce::Colour (0xff05070b) : dim) : dim.withAlpha (0.3f));
            g.drawText (juce::String (index + 1), r.toNearestInt().reduced (4, 2), juce::Justification::topLeft);
            if (! s.hasTrig() || ! inside)
                continue;

            g.setColour (juce::Colour (0xff05070b));
            if (roleOf (channel) == Role::sampler && samplerSettings.slices > 1)
            {
                const int slices = samplerSettings.slices;
                g.setFont (font (11.0f, true));
                g.drawText ("S" + juce::String (((s.note - 60) % slices + slices) % slices + 1), r.toNearestInt(), juce::Justification::centred);
            }
            else if (pitched)
            {
                g.setFont (font (11.0f, true));
                g.drawText (noteName (s.note), r.toNearestInt(), juce::Justification::centred);
            }
            g.setFont (font (9.0f, true));
            juce::String marks;
            if (s.probability < 100) marks << (int) s.probability << "% ";
            if (s.retrigs > 0) marks << "x" << (int) s.retrigs << " ";
            if (s.hasSlide()) marks << "~";
            g.drawText (marks.trim(), r.toNearestInt().reduced (3, 4), juce::Justification::centredBottom);
            if (s.hasLocks())
            {
                g.setColour (pink);
                g.fillEllipse (r.getRight() - 9.0f, r.getY() + 4.0f, 5.0f, 5.0f);
            }
            if (s.hasAccent())
            {
                g.setColour (juce::Colours::white);
                g.fillRect (r.getX() + 6.0f, r.getBottom() - 4.0f, r.getWidth() - 12.0f, 2.0f);
            }
        }

        label (g, "PULSES", 36, 421, 54);
        label (g, "STEPS", 258, 421, 48);
        label (g, "ROTATE", 474, 421, 54);
        label (g, "SWING", 36, 471, 54);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawFittedText ("Click a step to set or clear it, shift-click to only select it. "
                          "Moving a LOCK slider locks that sound setting for the selected step only.",
                          36, 508, 728, 30, juce::Justification::centredLeft, 2);
    }

    // Step inspector
    {
        const auto& s = pattern.tracks[(size_t) channel].steps[(size_t) selectedStep];
        drawPanel (g, { 790, 256, 390, 504 }, "STEP " + juce::String (selectedStep + 1) + (s.hasTrig() ? "" : "  (no trig)"), pink);
        int y = 343;
        for (const auto* name : { "NOTE", "VELOCITY", "LENGTH", "PROBABILITY", "MICRO", "RETRIGS", "RETRIG RATE" })
        {
            label (g, name, 806, y, 84);
            y += 30;
        }
        label (g, "PARAMETER LOCKS  -  this step only", 806, 560, 260);
    }

    // Sound of the selected channel
    {
        drawPanel (g, { 20, 566, 760, 194 }, juce::String ("SOUND  -  ") + channelName (channel), channelColours[channel]);
        for (int k = 0; k < numParams; ++k)
        {
            if (! soundKnobs[(size_t) k].isVisible())
                continue;
            const auto r = soundKnobs[(size_t) k].getBounds();
            g.setColour (dim);
            g.setFont (font (8.5f, true));
            g.drawText (juce::String (paramName (k, channel)).toUpperCase(), r.getX() - 2, r.getY() - 14, r.getWidth() + 4, 14, juce::Justification::centred);
        }
    }

    if (bottomTab == 0)
        paintSampler (g);
    else if (bottomTab == 1)
        paintMix (g);
    else if (bottomTab == 2)
        paintPlay (g);
    else if (bottomTab == 3)
        paintFunny (g);
    else if (bottomTab == 4)
        paintPerform (g);
    else if (bottomTab == 5)
        paintSong (g);
    else
        paintExternal (g);

    // MIDI learn, or what happened to the project.
    g.setFont (font (11.5f, true));
    if (const auto target = processor.getMidiLearnTarget(); target.isNotEmpty())
    {
        auto* parameter = processor.getParameters().getParameter (target);
        g.setColour (pink);
        g.drawText ("MIDI LEARN: move a control on your MIDI controller for " + (parameter != nullptr ? parameter->getName (40) : target)
                        + "   (Esc cancels)", 380, 54, 800, 14, juce::Justification::centredLeft);
    }
    else if (projectMessage.isNotEmpty())
    {
        g.setColour (dim);
        g.drawText (projectMessage, 380, 54, 800, 14, juce::Justification::centredLeft);
    }
}

//==============================================================================
RhythmicAcidEditor::RhythmicAcidEditor (RhythmicAcidProcessor& p)
    : AudioProcessorEditor (p), processor (p), panel (p)
{
    addAndMakeVisible (panel);

    float scale = processor.uiScale;
    if (scale <= 0.0f)
    {
        // First time: as large as fits the screen, up to full size.
        scale = 1.0f;
        if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            if (display->userBounds.getHeight() > 0)
                scale = juce::jlimit (0.6f, 1.0f, (float) (display->userBounds.getHeight() - 110) / (float) RhythmicAcidPanel::panelHeight);
    }
    setResizable (true, true);
    setResizeLimits (RhythmicAcidPanel::panelWidth / 2, RhythmicAcidPanel::panelHeight / 2,
                     RhythmicAcidPanel::panelWidth * 3 / 2, RhythmicAcidPanel::panelHeight * 3 / 2);
    if (auto* limits = getConstrainer())
        limits->setFixedAspectRatio ((double) RhythmicAcidPanel::panelWidth / (double) RhythmicAcidPanel::panelHeight);
    setSize (juce::roundToInt ((float) RhythmicAcidPanel::panelWidth * scale), juce::roundToInt ((float) RhythmicAcidPanel::panelHeight * scale));
}

void RhythmicAcidEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
}

void RhythmicAcidEditor::resized()
{
    const float scale = (float) getWidth() / (float) RhythmicAcidPanel::panelWidth;
    panel.setTransform (juce::AffineTransform::scale (scale));
    panel.setBounds (0, 0, RhythmicAcidPanel::panelWidth, RhythmicAcidPanel::panelHeight);
    processor.uiScale = scale;
}

} // namespace oap::ui
