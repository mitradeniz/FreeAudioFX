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
    juce::Colour (0xffb6ff2e), juce::Colour (0xff2ec5ff), juce::Colour (0xff9b6bff), juce::Colour (0xff2effc4)
};

constexpr int editorWidth = 1200, editorHeight = 780;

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

/** A sound parameter's normalised value in its own units. */
juce::String paramText (int param, double normalised)
{
    const auto n = (float) normalised;
    switch (param)
    {
        case paramLevel: { const float db = levelDb (n); return db <= -59.95f ? juce::String ("-inf") : juce::String (db, 1) + " dB"; }
        case paramPan:   { const int v = juce::roundToInt (panPosition (n) * 100.0f); return v == 0 ? juce::String ("C") : (v < 0 ? "L" + juce::String (-v) : "R" + juce::String (v)); }
        case paramTune:  { const float st = tuneSemitones (n); return (st > 0.0f ? "+" : "") + juce::String (st, 2) + " st"; }
        case paramDecay: return "x" + juce::String (decayScale (n), 2);
        default:         return juce::String (n, 2);
    }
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
juce::Font RhythmicAcidEditor::Look::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font (juce::jmin (12.0f, (float) buttonHeight * 0.45f), true);
}

RhythmicAcidEditor::RhythmicAcidEditor (RhythmicAcidProcessor& p)
    : AudioProcessorEditor (p), processor (p)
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
        ch.ownAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::outputId (c), ch.own);
        ch.muteAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::muteId (c), ch.mute);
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

    for (int k = 0; k < numParams; ++k)
    {
        auto& row = lockRows[(size_t) k];
        styleButton (row.toggle, pink);
        styleSlider (row.slider, 0.0, 1.0, 0.0, [k] (double v) { return paramText (k, v); });
        row.slider.setColour (juce::Slider::trackColourId, pink.withAlpha (0.7f));
        row.toggle.onClick = [this, k]
        {
            if (updating)
                return;
            const bool on = lockRows[(size_t) k].toggle.getToggleState();
            const float value = (float) lockRows[(size_t) k].slider.getValue();
            editStep ([k, on, value] (Step& s) { if (on) s.setLock (k, value); else s.clearLock (k); });
        };
        row.slider.onValueChange = [this, k]
        {
            if (! updating)
                editStep ([k, v = (float) lockRows[(size_t) k].slider.getValue()] (Step& s) { s.setLock (k, v); });
        };
        addAndMakeVisible (row.toggle);
        addAndMakeVisible (row.slider);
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

//==============================================================================
juce::Rectangle<int> RhythmicAcidEditor::tileBounds (int c) const    { return { 32 + c * 142, 170, 134, 68 }; }
juce::Rectangle<int> RhythmicAcidEditor::patternBounds (int i) const { return { 470 + i * 42, 84, 38, 30 }; }
juce::Rectangle<int> RhythmicAcidEditor::stepBounds (int b) const    { return { 36 + juce::roundToInt (b * 45.5), 332, 41, 72 }; }
juce::Rectangle<int> RhythmicAcidEditor::pageBounds (int p) const    { return { 392 + p * 36, 292, 32, 26 }; }

void RhythmicAcidEditor::resized()
{
    playButton.setBounds (36, 84, 130, 30);
    midiOutButton.setBounds (286, 712, 110, 28);

    for (int c = 0; c < activeChannels; ++c)
    {
        const auto tile = tileBounds (c);
        channels[(size_t) c].own.setBounds (tile.getX() + 8, tile.getY() + 40, 70, 22);
        channels[(size_t) c].mute.setBounds (tile.getX() + 84, tile.getY() + 40, 28, 22);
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

    for (int k = 0; k < numParams; ++k)
    {
        lockRows[(size_t) k].toggle.setBounds (806, 590 + k * 30, 60, 24);
        lockRows[(size_t) k].slider.setBounds (940, 590 + k * 30, 224, 26);
    }
}

//==============================================================================
void RhythmicAcidEditor::selectChannel (int index)
{
    channel = juce::jlimit (0, activeChannels - 1, index);
    page = juce::jlimit (0, 7, selectedStep / 16);
    updateInspector();
    repaint();
}

int RhythmicAcidEditor::lastNoteOfTrack() const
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

void RhythmicAcidEditor::editStep (const std::function<void (Step&)>& edit)
{
    const int c = channel, i = selectedStep;
    processor.editPattern (editing, [&edit, c, i] (Pattern& p) { edit (p.tracks[(size_t) c].steps[(size_t) i]); });
    processor.copyPattern (editing, pattern);
    updateInspector();
    repaint();
}

void RhythmicAcidEditor::editTrack (const std::function<void (Track&)>& edit)
{
    const int c = channel;
    processor.editPattern (editing, [&edit, c] (Pattern& p) { edit (p.tracks[(size_t) c]); });
    processor.copyPattern (editing, pattern);
    updateInspector();
    repaint();
}

void RhythmicAcidEditor::clickStep (int button, bool selectOnly)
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

void RhythmicAcidEditor::mouseDown (const juce::MouseEvent& e)
{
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
}

//==============================================================================
void RhythmicAcidEditor::updateInspector()
{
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

    for (int k = 0; k < numParams; ++k)
    {
        auto& row = lockRows[(size_t) k];
        const auto* lock = s.findLock (k);
        row.toggle.setToggleState (lock != nullptr, juce::dontSendNotification);
        float base = defaultValue (k);
        if (auto* p = processor.getParameters().getParameter (RhythmicAcidProcessor::paramId (channel, k)))
            base = p->getValue();
        row.slider.setValue (lock != nullptr ? lock->normalised() : base, juce::dontSendNotification);
        row.slider.setAlpha (lock != nullptr ? 1.0f : 0.55f);
    }
}

void RhythmicAcidEditor::refresh()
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
        g.setFont (font (28.0f, true));
        const juce::String first ("RHYTHMIC "), second ("ACID");
        const int firstWidth = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), first);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2effc4), 24.0f, 0.0f, juce::Colour (0xff9b6bff), 24.0f + (float) firstWidth, 0.0f, false));
        g.drawText (first, 24, 14, firstWidth + 4, 36, juce::Justification::centredLeft);
        g.setColour (lime);
        g.drawText (second, 24 + firstWidth, 14, 110, 36, juce::Justification::centredLeft);
        g.setColour (pink);
        g.setFont (font (11.0f, true));
        g.drawText ("PHASE 1  -  SEQUENCER", 24 + firstWidth + 94, 24, 200, 18, juce::Justification::centredLeft);

        const bool knownHost = hostName.isNotEmpty() && hostName != "Unknown";
        g.setColour (text);
        g.setFont (font (13.0f, true));
        g.drawText (knownHost ? hostName + "  -  " + wrapperName : wrapperName, 700, 14, 480, 18, juce::Justification::centredRight);
        g.setColour (dim);
        g.setFont (font (12.0f));
        const auto rate = transport.sampleRate > 0.0 ? juce::String (juce::roundToInt (transport.sampleRate)) + " Hz" : juce::String ("not running");
        g.drawText (rate + "  -  block " + juce::String (transport.blockSize), 700, 34, 480, 18, juce::Justification::centredRight);
    }

    // Clock and patterns
    {
        drawPanel (g, { 20, 66, 1160, 66 }, {}, lime);
        const auto source = transport.hostPlaying ? juce::String ("HOST") : transport.ownClock ? juce::String ("OWN CLOCK") : juce::String ("STOPPED");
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
            g.setFont (font (12.5f, true));
            g.drawText (channelName (c), tile.getX() + 14, tile.getY() + 5, 90, 20, juce::Justification::centredLeft);

            const juce::Point<float> centre ((float) tile.getRight() - 16.0f, (float) tile.getY() + 15.0f);
            g.setColour (colour.withAlpha (0.15f + 0.85f * ch.light));
            g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (centre));

            const bool own = ch.own.getToggleState(), busOn = processor.isChannelBusEnabled (c);
            g.setColour (own && busOn ? colour : dim);
            g.setFont (font (9.5f, true));
            g.drawText (! own ? "-> MAIN" : (busOn ? "-> OWN OUTPUT" : "-> MAIN (OFF)"), tile.getX() + 14, tile.getY() + 22, 116, 14,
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
            if (pitched)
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
        for (int k = 0; k < numParams; ++k)
            label (g, juce::String (paramName (k)).toUpperCase(), 876, 590 + k * 30, 64);
    }

    // Sidechain
    {
        drawPanel (g, { 20, 566, 240, 194 }, "SIDECHAIN INPUT", pink);
        const bool enabled = processor.isSidechainEnabled();
        const float db = juce::Decibels::gainToDecibels (sidechainLevel, -90.0f);
        g.setFont (font (14.0f, true));
        g.setColour (! enabled ? dim : (db > -70.0f ? lime : text));
        g.drawText (! enabled ? "input is off" : (db > -70.0f ? "signal" : "on, silent"), 36, 596, 210, 22, juce::Justification::centredLeft);
        const juce::Rectangle<float> meter (36.0f, 628.0f, 208.0f, 10.0f);
        g.setColour (juce::Colour (0xff1a2232));
        g.fillRoundedRectangle (meter, 5.0f);
        g.setColour (pink);
        g.fillRoundedRectangle (meter.withWidth (meter.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f)), 5.0f);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText (db > -89.0f ? juce::String (db, 1) + " dB" : juce::String ("-inf"), 36, 642, 208, 16, juce::Justification::centredRight);
        g.drawFittedText ("Funny mode will listen here (phase 6).", 36, 670, 208, 40, juce::Justification::topLeft, 2);
    }

    // MIDI
    {
        drawPanel (g, { 270, 566, 250, 194 }, "MIDI", cyan);
        label (g, "IN", 286, 594, 30);
        g.setColour (midi.lastNote >= 0 ? text : dim);
        g.setFont (font (14.0f, true));
        g.drawText (midi.lastNote >= 0 ? noteName (midi.lastNote) + "  vel " + juce::String (juce::roundToInt (midi.lastVelocity * 127.0f))
                                       : juce::String ("no notes yet"),
                    316, 594, 200, 24, juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText (juce::String (midi.received) + (midi.received == 1 ? " note received" : " notes received"), 316, 618, 200, 16,
                    juce::Justification::centredLeft);
        g.drawFittedText ("Program changes 1-16 choose the pattern. SEND MIDI sends what the sequencer plays (MIDI channel = channel).",
                          286, 642, 222, 60, juce::Justification::topLeft, 4);
        g.drawText (juce::String (midi.sent) + " sent", 404, 718, 100, 16, juce::Justification::centredLeft);
    }

    // Computer keyboard
    {
        drawPanel (g, { 530, 566, 250, 194 }, "COMPUTER KEYBOARD", lime);
        const bool focus = hasKeyboardFocus (true);
        g.setFont (font (13.0f, true));
        g.setColour (focus ? lime : dim);
        g.drawText (focus ? "keys reach the plugin" : "click the panel first", 546, 594, 224, 22, juce::Justification::centredLeft);
        g.setColour (text);
        g.setFont (font (12.0f, true));
        g.drawText ("last: " + (processor.lastKey.isNotEmpty() ? processor.lastKey : juce::String ("-")), 546, 618, 224, 20,
                    juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawFittedText (juce::String::fromUTF8 ("A W S E D F T G Y H U J K O L P \xc5\x9e \xc4\xb0 \xc3\x9c: ACID from C3\n"
                                                   "Z X C V B: kick, snare, hats, perc, sampler\n"
                                                   "Space: own clock"),
                          546, 646, 224, 80, juce::Justification::topLeft, 5);
    }
}

} // namespace oap::ui
