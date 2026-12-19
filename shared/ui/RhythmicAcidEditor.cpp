#include "RhythmicAcidEditor.h"

#include "groovebox/Live.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <optional>
#include <set>

namespace oap::ui
{
namespace
{
using namespace groovebox;

// A matte black instrument: charcoal panels, warm off-white print, and a few soft LED colours.
const juce::Colour background (0xff111111), panelTop (0xff1c1c1c), panelBottom (0xff161616), line (0xff2c2c2c);
const juce::Colour text (0xffe8e4da), dim (0xff8c877d), lime (0xff95c96b), cyan (0xff6fb7c8), pink (0xffe0646f);
const juce::Colour gold (0xffd9b264);   // the Eye of Ra

const juce::Colour channelColours[activeChannels] = {
    juce::Colour (0xffe0705a), juce::Colour (0xffd9668a), juce::Colour (0xffe2b85a), juce::Colour (0xffde9355),
    juce::Colour (0xff9ccb6c), juce::Colour (0xff69aed6), juce::Colour (0xff9d8ad6), juce::Colour (0xff62bfa7),
    juce::Colour (0xffcf7fb8), juce::Colour (0xffc2cf78), juce::Colour (0xff8294d6)
};   // by instrument (KICK ... SPACE): a channel takes its instrument's colour

juce::Colour colourOfRole (Role role)
{
    return role == Role::reserved ? dim : channelColours[juce::jlimit (0, activeChannels - 1, (int) role)];
}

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

/** The screen's lettering: monospaced, like a small hardware display. */
juce::Font screenFont (float size, bool bold = true)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, bold ? juce::Font::bold : juce::Font::plain));
}

/** Note name the way Live and most DAWs show it (C3 = 60). */
juce::String noteName (int note)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[((note % 12) + 12) % 12]) + juce::String (note / 12 - 2);
}

void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour accent)
{
    // A slightly raised plate: the case's print shows through faintly, a highlight along its top edge.
    const auto rf = r.toFloat();
    g.setGradientFill (juce::ColourGradient (panelTop.withAlpha (0.86f), rf.getX(), rf.getY(), panelBottom.withAlpha (0.88f), rf.getX(), rf.getBottom(), false));
    g.fillRoundedRectangle (rf, 10.0f);
    g.setColour (line);
    g.drawRoundedRectangle (rf.reduced (0.5f), 10.0f, 1.5f);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawHorizontalLine ((int) rf.getY() + 1, rf.getX() + 10.0f, rf.getRight() - 10.0f);

    if (title.isNotEmpty())
    {
        g.setColour (accent);
        g.fillRect (r.getX() + 16, r.getY() + 18, 12, 2);
        g.setColour (dim);
        g.setFont (font (11.0f, true));
        g.drawText (title, r.getX() + 34, r.getY() + 10, r.getWidth() - 50, 18, juce::Justification::centredLeft);
    }
}

/** The Eye of Ra (the wedjat), drawn in strokes into `area` (about 3:2): the brow, the eye with its
    long outer line, the pupil, the falcon's drop below it and the spiral. */
void drawEyeOfRa (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour, float stroke)
{
    const float w = area.getWidth(), h = area.getHeight(), x = area.getX(), y = area.getY();
    const auto at = [x, y, w, h] (float u, float v) { return juce::Point<float> (x + u * w, y + v * h); };
    juce::Path lines;

    // The brow, thick at the nose and thinning out.
    juce::Path brow;
    brow.startNewSubPath (at (0.06f, 0.20f));
    brow.quadraticTo (at (0.45f, 0.00f), at (0.94f, 0.14f));
    brow.lineTo (at (0.92f, 0.22f));
    brow.quadraticTo (at (0.45f, 0.10f), at (0.08f, 0.30f));
    brow.closeSubPath();

    // The eye, and its line out past the corner.
    lines.startNewSubPath (at (0.10f, 0.50f));
    lines.quadraticTo (at (0.40f, 0.24f), at (0.78f, 0.44f));
    lines.lineTo (at (1.00f, 0.46f));
    lines.startNewSubPath (at (0.10f, 0.50f));
    lines.quadraticTo (at (0.42f, 0.70f), at (0.78f, 0.44f));

    // The drop straight down, and the spiral.
    lines.startNewSubPath (at (0.34f, 0.64f));
    lines.quadraticTo (at (0.30f, 0.82f), at (0.30f, 0.98f));
    lines.startNewSubPath (at (0.50f, 0.66f));
    lines.quadraticTo (at (0.62f, 0.86f), at (0.74f, 0.88f));
    lines.quadraticTo (at (0.86f, 0.88f), at (0.84f, 0.76f));
    lines.quadraticTo (at (0.81f, 0.68f), at (0.74f, 0.72f));

    g.setColour (colour);
    g.fillPath (brow);
    g.strokePath (lines, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float r = 0.11f * h;
    g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (at (0.43f, 0.47f)));
}

/** The case: matte black with eyes of Ra printed faintly over it in rows (the panels let them show through). */
void paintCase (juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour (background);
    g.fillRect (area);
    const auto faintGold = gold.withAlpha (0.10f);
    for (int row = 0; row * 64 < area.getHeight(); ++row)
        for (int col = -1; col * 120 < area.getWidth(); ++col)
            drawEyeOfRa (g, { (float) (area.getX() + col * 120 + (row % 2) * 60 + 18), (float) (area.getY() + row * 64 + 14), 42.0f, 28.0f },
                         faintGold, 1.4f);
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
    b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1f1f1f));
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
    s.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff2b2b2b));
    s.setColour (juce::Slider::thumbColourId, text);
    s.setColour (juce::Slider::textBoxTextColourId, text);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.updateText();
}
} // namespace

//==============================================================================
RhythmicAcidPanel::Look::Look()
{
    // Menus, boxes and text fields in the same matte greys (the standard scheme is blue-grey).
    setColourScheme ({ juce::Colour (0xff1a1a1a), juce::Colour (0xff111111), juce::Colour (0xff1f1f1f), juce::Colour (0xff3a3a3a),
                       text, juce::Colour (0xff2b2b2b), juce::Colour (0xff111111), gold, text });
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1f1f1f));
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff3a3a3a));
    setColour (juce::ComboBox::arrowColourId, dim);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1c1c1c));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, gold.withAlpha (0.25f));
    setColour (juce::PopupMenu::highlightedTextColourId, text);
    setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xff1c1c1c));
    setColour (juce::BubbleComponent::outlineColourId, juce::Colour (0xff3a3a3a));
}

juce::Font RhythmicAcidPanel::Look::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font (juce::jmin (12.0f, (float) buttonHeight * 0.45f), true);
}

//==============================================================================
/** The PLAY strip's surface: it plays the selected channel the way its instrument is played.
    ACID: one octave of keys with ACCENT, SLIDE, transpose and the waveform, the way the classic bassline boxes
    are played. BASS: one octave with SLIDE and its four models. Drums: pads, the kit on top (kick, snare, hats,
    perc and the sampler's first slices) and the selected drum tuned below. SAMPLER: a pad for each slice. RAVE:
    chord pads on the scale's degrees, the chord types and the model. SCI-FI: a ribbon to slide along, and its
    models. PAD: two octaves of keys with HOLD. SPACE: two octaves with its models. Every finger plays on its own;
    lower on a key or pad is louder. */
class RhythmicAcidPanel::Keyboard : public juce::Component
{
public:
    explicit Keyboard (RhythmicAcidPanel& p) : panel (p) {}

    static constexpr int numKeys = 25;   // the note keys of the key map (two octaves and a note)

    static bool isBlack (int key) noexcept { const int k = ((key % 12) + 12) % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

    /** Where the key for this key-map note sits (empty when this instrument's surface has no such key). */
    juce::Rectangle<float> keyBounds (int offset) const
    {
        for (const auto& c : cells)
            if (c.kind == noteCell && c.offset == offset)
                return c.area;
        return {};
    }

    /** Called by the panel's timer: follows the channel and its instrument, ends slid notes nobody followed. */
    void update()
    {
        const auto role = panel.instrumentOf (panel.channel);
        if (role != shownRole || panel.channel != shownChannel || panel.processor.keyOctave != shownOctave)
            layout();
        if (pendingOff.note >= 0 && juce::Time::getMillisecondCounter() - pendingOff.at > 300)
            flushPending();
        repaint();
    }

    void resized() override { layout(); }

    void paint (juce::Graphics& g) override
    {
        const auto colour = panel.colourOf (panel.channel);
        if (cells.empty())
        {
            g.setColour (dim);
            g.setFont (font (12.0f, true));
            g.drawFittedText ("An empty channel: click its tile (+ ADD) to give it an instrument", getLocalBounds(), juce::Justification::centred, 2);
            return;
        }

        std::map<int, juce::String> letters;
        for (const auto& [key, action] : panel.processor.keyMap.all())
            if (action.type == KeyAction::note && letters.count (action.value) == 0)
                letters[action.value] = key.toUpperCase();

        // White keys and everything else first, black keys on top.
        for (int pass = 0; pass < 2; ++pass)
            for (size_t i = 0; i < cells.size(); ++i)
            {
                const auto& c = cells[i];
                if (c.black != (pass == 1))
                    continue;
                const bool lit = isLit ((int) i);
                const auto r = c.area.reduced (c.kind == noteCell && ! c.pad ? 1.0f : 2.0f, c.kind == noteCell && ! c.pad ? 0.0f : 2.0f);
                const auto tint = c.channel >= 0 ? panel.colourOf (c.channel) : colour;
                if (c.kind == ribbonCell)
                {
                    paintRibbon (g, c, tint);
                    continue;
                }

                juce::Colour fill = c.black ? juce::Colour (0xff111111) : juce::Colour (0xff262626);
                if (c.kind != noteCell)
                    fill = juce::Colour (0xff1c1c1c);
                if (c.pad)
                    fill = juce::Colour (0xff222222).interpolatedWith (tint, 0.12f);
                if (c.disabled)
                    fill = juce::Colour (0xff181818);
                if (lit)
                    fill = tint;
                g.setColour (fill);
                g.fillRoundedRectangle (r, c.pad ? 5.0f : 3.0f);
                g.setColour (tint.withAlpha (c.disabled ? 0.12f : (lit ? 0.9f : 0.35f)));
                g.drawRoundedRectangle (r, c.pad ? 5.0f : 3.0f, c.pad ? 1.5f : 1.0f);

                g.setColour (lit ? juce::Colour (0xff0c0c0c) : (c.disabled ? dim.withAlpha (0.4f) : (c.kind == noteCell && ! c.pad ? dim : text)));
                if (c.kind == noteCell && ! c.pad)
                {
                    g.setFont (font (9.0f, true));
                    if (const auto it = letters.find (c.offset); it != letters.end())
                        g.drawText (it->second, r.toNearestInt().removeFromBottom (14), juce::Justification::centred);
                    if (! c.black && ((c.note % 12) + 12) % 12 == 0)
                        g.drawText (noteName (c.note), r.toNearestInt().removeFromBottom (28).removeFromTop (14), juce::Justification::centred);
                }
                else
                {
                    auto area = r.toNearestInt().reduced (3, 2);
                    g.setFont (font (juce::jmin (11.0f, r.getHeight() * 0.34f), true));
                    if (c.sub.isNotEmpty())
                    {
                        g.drawFittedText (c.label, area.removeFromTop (area.getHeight() / 2 + 2), juce::Justification::centredBottom, 1);
                        g.setFont (font (8.5f));
                        g.setColour (lit ? juce::Colour (0xff0c0c0c) : dim);
                        g.drawFittedText (c.sub, area, juce::Justification::centredTop, 1);
                    }
                    else
                    {
                        g.drawFittedText (c.label, area, juce::Justification::centred, 2);
                    }
                }
            }
    }

    void mouseDown (const juce::MouseEvent& e) override { pressAt (e.source.getIndex(), e.position); }
    void mouseUp (const juce::MouseEvent& e) override   { releaseSource (e.source.getIndex()); }

    /** The names on the keys', pads' and buttons' faces (tests). */
    juce::StringArray labels() const
    {
        juce::StringArray all;
        for (const auto& c : cells)
            all.add (c.kind == ribbonCell ? juce::String ("RIBBON") : c.label);
        return all;
    }

    /** Presses or lets go of the cell with this label, as a finger would (tests). */
    bool tap (const juce::String& label, bool down)
    {
        constexpr int finger = 99;
        if (! down)
        {
            releaseSource (finger);
            return true;
        }
        for (const auto& c : cells)
            if ((c.kind == ribbonCell ? juce::String ("RIBBON") : c.label) == label)
            {
                pressAt (finger, c.area.getCentre());
                return true;
            }
        return false;
    }

    void pressAt (int source, juce::Point<float> position)
    {
        const int index = cellAt (position);
        if (index < 0)
            return;
        const auto c = cells[(size_t) index];
        if (c.disabled)
            return;
        switch (c.kind)
        {
            case noteCell:
            case ribbonCell:
            {
                const int note = c.kind == ribbonCell ? ribbonNote (c, position) : c.note;
                if (hold && c.kind == noteCell)
                {
                    const auto key = std::make_pair (c.channel, note);
                    if (latched.count (key) > 0)
                    {
                        latched.erase (key);
                        panel.processor.playKeyNote (note, 0.0f, false, c.channel);
                    }
                    else
                    {
                        latched.insert (key);
                        panel.processor.playKeyNote (note, velocityAt (c, position), true, c.channel);
                    }
                    break;
                }
                startNote (source, index, c.channel, note, velocityAt (c, position));
                break;
            }
            case accentCell: accent = ! accent; break;
            case slideCell:  slide = ! slide; if (! slide) flushPending(); break;
            case holdCell:
                hold = ! hold;
                if (! hold)
                    releaseLatched();
                break;
            case releaseCell: releaseLatched(); break;
            case downCell:   panel.processor.keyOctave = juce::jmax (-3, panel.processor.keyOctave - 1); layout(); break;
            case upCell:     panel.processor.keyOctave = juce::jmin (3, panel.processor.keyOctave + 1); layout(); break;
            case modelCell:  setChannelParameter (c.channel, paramModel, choiceNormalised (paramModel, c.value)); break;
            case cycleCell:  setChannelParameter (c.channel, paramModel, choiceNormalised (paramModel, (currentModel (c.channel) + 1) % numModels)); break;
            case chordCell:  setChannelParameter (c.channel, paramShape, ((float) c.value + 0.5f) / 6.0f); break;
            case waveCell:   setChannelParameter (c.channel, paramColor, c.value == 0 ? 0.0f : 1.0f); break;
            case labelCell:
            default:         break;
        }
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        // Sliding a finger along the keys or the ribbon moves from note to note (on a mono synth: a glide).
        const auto it = touches.find (e.source.getIndex());
        if (it == touches.end())
            return;
        const int index = cellAt (e.position);
        if (index < 0)
            return;
        const auto& c = cells[(size_t) index];
        const bool glides = c.kind == ribbonCell || (c.kind == noteCell && ! c.pad);
        if (! glides || c.disabled)
            return;
        const int note = c.kind == ribbonCell ? ribbonNote (c, e.position) : c.note;
        if (note == it->second.note && index == it->second.cell)
            return;
        const auto old = it->second;
        it->second = { index, c.channel, note };
        panel.processor.playKeyNote (note, velocityAt (c, e.position), true, c.channel, accent);   // the new one first: they overlap
        panel.processor.playKeyNote (old.note, 0.0f, false, old.channel);
        repaint();
    }

    void releaseSource (int source)
    {
        const auto it = touches.find (source);
        if (it == touches.end())
            return;
        const auto t = it->second;
        touches.erase (it);
        if (slide && isMono())
        {
            // SLIDE: the note stays until the next one starts, so the two glide (or ends after a moment).
            flushPending();
            pendingOff = { t.channel, t.note, juce::Time::getMillisecondCounter() };
        }
        else
        {
            panel.processor.playKeyNote (t.note, 0.0f, false, t.channel);
        }
        repaint();
    }

private:
    enum Kind { noteCell, ribbonCell, accentCell, slideCell, holdCell, releaseCell, downCell, upCell, modelCell, cycleCell, chordCell, waveCell, labelCell };

    struct Cell
    {
        juce::Rectangle<float> area;
        Kind kind = noteCell;
        int channel = -1, note = 60, value = 0, offset = -1;
        bool black = false, pad = false, disabled = false;
        juce::String label, sub;
    };

    struct Touch
    {
        int cell = -1, channel = 0, note = -1;
    };

    struct Pending
    {
        int channel = 0, note = -1;
        juce::uint32 at = 0;
    };

    bool isMono() const noexcept
    {
        const auto role = panel.instrumentOf (panel.channel);
        return role == Role::acid || role == Role::bass;
    }

    int firstWith (Role role) const noexcept
    {
        if (panel.instrumentOf (panel.channel) == role)
            return panel.channel;
        for (int c = 0; c < maxChannels; ++c)
            if (panel.instrumentOf (c) == role)
                return c;
        return -1;
    }

    int currentModel (int c) const
    {
        if (auto* p = panel.processor.getParameters().getParameter (RhythmicAcidProcessor::paramId (c, paramModel)))
            return choiceIndex (paramModel, p->getValue());
        return 0;
    }

    float channelValue (int c, int param) const
    {
        if (auto* p = panel.processor.getParameters().getParameter (RhythmicAcidProcessor::paramId (c, param)))
            return p->getValue();
        return 0.0f;
    }

    void setChannelParameter (int c, int param, float normalised)
    {
        panel.setParameter (RhythmicAcidProcessor::paramId (c, param), normalised);
    }

    bool isLit (int index) const
    {
        const auto& c = cells[(size_t) index];
        switch (c.kind)
        {
            case accentCell: return accent;
            case slideCell:  return slide;
            case holdCell:   return hold;
            case modelCell:  return currentModel (c.channel) == c.value;
            case chordCell:  return std::min (5, (int) (channelValue (c.channel, paramShape) * 6.0f)) == c.value;
            case waveCell:   return (channelValue (c.channel, paramColor) >= 0.5f) == (c.value == 1);
            case noteCell:
            {
                for (const auto& [source, t] : touches)
                    if (t.cell == index)
                        return true;
                if (latched.count (std::make_pair (c.channel, c.note)) > 0 || (pendingOff.note == c.note && pendingOff.channel == c.channel))
                    return true;
                for (const auto& held : panel.heldKeys)
                    if (held.channel == c.channel && held.note == c.note)
                        return true;
                return false;
            }
            case ribbonCell: case releaseCell: case downCell: case upCell: case cycleCell: case labelCell:
            default:         return false;
        }
    }

    int cellAt (juce::Point<float> p) const
    {
        for (int pass = 1; pass >= 0; --pass)   // black keys lie over the white ones
            for (size_t i = 0; i < cells.size(); ++i)
                if (cells[i].black == (pass == 1) && cells[i].area.contains (p))
                    return (int) i;
        return -1;
    }

    float velocityAt (const Cell& c, juce::Point<float> p) const
    {
        if (accent && isMono())
            return 1.0f;
        const float y = juce::jlimit (0.0f, 1.0f, (p.y - c.area.getY()) / juce::jmax (1.0f, c.area.getHeight()));
        return c.pad ? 0.55f + 0.45f * y : 0.4f + 0.6f * y;
    }

    int ribbonNote (const Cell& c, juce::Point<float> p) const
    {
        const float x = juce::jlimit (0.0f, 0.999f, (p.x - c.area.getX()) / juce::jmax (1.0f, c.area.getWidth()));
        return panel.noteFor (c.channel, (int) (x * 25.0f));
    }

    void startNote (int source, int cell, int c, int note, float velocity)
    {
        if (pendingOff.note >= 0 && pendingOff.channel == c)
        {
            // SLIDE: start the new note while the last one still sounds, then end that one: they glide.
            panel.processor.playKeyNote (note, velocity, true, c, accent && isMono());
            panel.processor.playKeyNote (pendingOff.note, 0.0f, false, pendingOff.channel);
            pendingOff = {};
        }
        else
        {
            flushPending();
            panel.processor.playKeyNote (note, velocity, true, c, accent && isMono());
        }
        touches[source] = { cell, c, note };
    }

    void flushPending()
    {
        if (pendingOff.note >= 0)
            panel.processor.playKeyNote (pendingOff.note, 0.0f, false, pendingOff.channel);
        pendingOff = {};
    }

    void releaseLatched()
    {
        for (const auto& [c, note] : latched)
            panel.processor.playKeyNote (note, 0.0f, false, c);
        latched.clear();
    }

    void releaseAll()
    {
        for (const auto& [source, t] : touches)
            panel.processor.playKeyNote (t.note, 0.0f, false, t.channel);
        touches.clear();
        flushPending();
        releaseLatched();
    }

    // Layout -----------------------------------------------------------------------------------------------
    void addKeys (juce::Rectangle<float> area, int count, int c)
    {
        int whites = 0;
        for (int k = 0; k < count; ++k)
            whites += isBlack (k) ? 0 : 1;
        const float white = area.getWidth() / (float) whites;
        int whitesBefore = 0;
        for (int k = 0; k < count; ++k)
        {
            Cell cell;
            cell.kind = noteCell;
            cell.channel = c;
            cell.offset = k;
            cell.note = panel.noteFor (c, k);
            cell.black = isBlack (k);
            cell.area = cell.black ? juce::Rectangle<float> (area.getX() + (float) whitesBefore * white - white * 0.32f, area.getY(), white * 0.64f, area.getHeight() * 0.6f)
                                   : juce::Rectangle<float> (area.getX() + (float) whitesBefore * white, area.getY(), white, area.getHeight());
            whitesBefore += cell.black ? 0 : 1;
            cells.push_back (cell);
        }
    }

    void addButton (juce::Rectangle<float> area, Kind kind, int c, int value, const juce::String& label, const juce::String& sub = {})
    {
        Cell cell;
        cell.area = area;
        cell.kind = kind;
        cell.channel = c;
        cell.value = value;
        cell.label = label;
        cell.sub = sub;
        cells.push_back (cell);
    }

    void addPad (juce::Rectangle<float> area, int c, int note, const juce::String& label, const juce::String& sub = {})
    {
        Cell cell;
        cell.area = area;
        cell.kind = noteCell;
        cell.channel = c;
        cell.note = note;
        cell.pad = true;
        cell.disabled = c < 0;
        cell.label = label;
        cell.sub = sub;
        cells.push_back (cell);
    }

    /** A grid of `columns` x `rows` cells in `area`; cell (col, row). */
    static juce::Rectangle<float> gridCell (juce::Rectangle<float> area, int columns, int rows, int col, int row)
    {
        const float w = area.getWidth() / (float) columns, h = area.getHeight() / (float) rows;
        return { area.getX() + w * (float) col, area.getY() + h * (float) row, w, h };
    }

    static juce::String degreeName (int degree)
    {
        static constexpr const char* names[] = { "I", "II", "III", "IV", "V", "VI", "VII", "VIII" };
        return names[juce::jlimit (0, 7, degree)];
    }

    int degreeNote (int base, int degree) const
    {
        const int root = juce::roundToInt (panel.processor.getParameters().getRawParameterValue ("scale_root")->load());
        const int scale = juce::roundToInt (panel.processor.getParameters().getRawParameterValue ("scale")->load());
        int n = base + ((root - base) % 12 + 12) % 12;   // the root at or above the base
        for (int d = 0; d < degree;)
            if (inScale (++n, root, scale) || scale == 0)
                ++d;
        return juce::jlimit (0, 127, n);
    }

    void layout()
    {
        releaseAll();
        cells.clear();
        const auto role = panel.instrumentOf (panel.channel);
        const int c = panel.channel;
        shownRole = role;
        shownChannel = c;
        shownOctave = panel.processor.keyOctave;
        accent = accent && role == Role::acid;
        slide = slide && (role == Role::acid || role == Role::bass);
        hold = hold && role == Role::pad;

        const auto all = getLocalBounds().toFloat();
        const auto octaveText = [this] { return "OCT " + juce::String (panel.processor.keyOctave > 0 ? "+" : "") + juce::String (panel.processor.keyOctave); };
        switch (role)
        {
            case Role::acid:
            case Role::bass:
            {
                auto area = all;
                addKeys (area.removeFromLeft (300.0f), 13, c);
                area.removeFromLeft (8.0f);
                if (role == Role::acid)
                {
                    addButton (gridCell (area, 4, 2, 0, 0), accentCell, c, 0, "ACCENT");
                    addButton (gridCell (area, 4, 2, 1, 0), slideCell, c, 0, "SLIDE");
                    addButton (gridCell (area, 4, 2, 2, 0), downCell, c, 0, "DOWN");
                    addButton (gridCell (area, 4, 2, 3, 0), upCell, c, 0, "UP");
                    addButton (gridCell (area, 4, 2, 0, 1), waveCell, c, 0, "SAW");
                    addButton (gridCell (area, 4, 2, 1, 1), waveCell, c, 1, "SQUARE");
                    addButton (gridCell (area, 4, 2, 2, 1).getUnion (gridCell (area, 4, 2, 3, 1)), labelCell, c, 0, octaveText(), "transpose");
                }
                else
                {
                    addButton (gridCell (area, 4, 2, 0, 0), slideCell, c, 0, "SLIDE");
                    addButton (gridCell (area, 4, 2, 1, 0), downCell, c, 0, "DOWN");
                    addButton (gridCell (area, 4, 2, 2, 0), upCell, c, 0, "UP");
                    addButton (gridCell (area, 4, 2, 3, 0), labelCell, c, 0, octaveText(), "transpose");
                    for (int m = 0; m < numModels; ++m)
                        addButton (gridCell (area, 4, 2, m, 1), modelCell, c, m, juce::String (modelName (role, m)).toUpperCase());
                }
                break;
            }

            case Role::kick:
            case Role::snare:
            case Role::hats:
            case Role::perc:
            {
                // The kit on top, the selected drum tuned below.
                static constexpr Role kit[] = { Role::kick, Role::snare, Role::hats, Role::perc };
                const auto padKey = [this] (int channel)
                {
                    for (const auto& [key, action] : panel.processor.keyMap.all())
                        if (action.type == KeyAction::pad && action.value == channel)
                            return "key " + key.toUpperCase();
                    return juce::String();
                };
                for (int i = 0; i < 4; ++i)
                {
                    const int channel = firstWith (kit[i]);
                    addPad (gridCell (all, 8, 2, i, 0), channel, defaultNote (kit[i]), instrumentName (kit[i]), channel >= 0 ? padKey (channel) : juce::String ("none"));
                }
                const int sampler = firstWith (Role::sampler);
                for (int i = 0; i < 4; ++i)
                    addPad (gridCell (all, 8, 2, 4 + i, 0), sampler, 60 + i, "SLICE " + juce::String (i + 1), sampler >= 0 ? juce::String() : juce::String ("none"));
                static constexpr int tunings[] = { -12, -7, -5, -2, 0, 3, 5, 7 };
                for (int i = 0; i < 8; ++i)
                    addPad (gridCell (all, 8, 2, i, 1), c, panel.noteFor (c, tunings[i]),
                            tunings[i] == 0 ? juce::String (instrumentName (role)) : (tunings[i] > 0 ? "+" : "") + juce::String (tunings[i]),
                            tunings[i] == 0 ? juce::String ("own pitch") : juce::String ("semitones"));
                break;
            }

            case Role::sampler:
            {
                const int slices = panel.processor.getSamplerSettings().slices;
                for (int i = 0; i < 16; ++i)
                {
                    addPad (gridCell (all, 8, 2, i % 8, i / 8), c, 60 + i, "S" + juce::String (i + 1), i == 0 && slices == 1 ? juce::String ("whole") : juce::String());
                    cells.back().disabled = i >= slices;
                }
                break;
            }

            case Role::rave:
            {
                // Chord pads on the scale's degrees (from the scale lock's root), the chord types, the model.
                const int base = panel.noteFor (c, 0);
                for (int d = 0; d < 8; ++d)
                {
                    const int note = degreeNote (base, d);
                    addPad (gridCell (all, 8, 2, d, 0), c, note, degreeName (d), noteName (note));
                }
                static constexpr const char* chords[] = { "ONE", "OCTAVE", "MINOR", "MIN 7", "MAJ 7", "SUS" };
                for (int i = 0; i < 6; ++i)
                    addButton (gridCell (all, 8, 2, i, 1), chordCell, c, i, chords[i]);
                addButton (gridCell (all, 8, 2, 6, 1).getUnion (gridCell (all, 8, 2, 7, 1)), cycleCell, c, 0,
                           juce::String (modelName (role, currentModel (c))).toUpperCase(), "tap: next model");
                break;
            }

            case Role::scifi:
            case Role::space:
            case Role::pad:
            {
                auto area = all;
                auto side = area.removeFromRight (128.0f);
                area.removeFromRight (8.0f);
                if (role == Role::scifi)
                {
                    Cell ribbon;
                    ribbon.area = area;
                    ribbon.kind = ribbonCell;
                    ribbon.channel = c;
                    cells.push_back (ribbon);
                }
                else
                {
                    addKeys (area, numKeys, c);
                }
                if (role == Role::pad)
                {
                    addButton (side.removeFromTop (side.getHeight() * 0.6f), holdCell, c, 0, "HOLD", "keys stay on");
                    addButton (side, releaseCell, c, 0, "RELEASE");
                }
                else
                {
                    for (int m = 0; m < numModels; ++m)
                        addButton (gridCell (side, 2, 2, m % 2, m / 2), modelCell, c, m, juce::String (modelName (role, m)).toUpperCase());
                }
                break;
            }

            case Role::reserved:
            default:
                break;
        }
        repaint();
    }

    void paintRibbon (juce::Graphics& g, const Cell& c, juce::Colour tint) const
    {
        const auto r = c.area.reduced (1.0f, 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a1a1a), r.getX(), r.getY(), tint.withAlpha (0.25f), r.getRight(), r.getY(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (tint.withAlpha (0.5f));
        g.drawRoundedRectangle (r, 6.0f, 1.5f);
        for (int k = 0; k <= 25; ++k)
        {
            const float x = r.getX() + r.getWidth() * (float) k / 25.0f;
            g.setColour (tint.withAlpha (k % 12 == 0 ? 0.5f : 0.15f));
            g.drawVerticalLine ((int) x, r.getY() + (k % 12 == 0 ? 4.0f : 18.0f), r.getBottom() - (k % 12 == 0 ? 4.0f : 18.0f));
        }
        g.setColour (dim);
        g.setFont (font (9.0f, true));
        for (int k = 0; k < 25; k += 12)
            g.drawText (noteName (panel.noteFor (c.channel, k)), juce::Rectangle<float> (r.getX() + r.getWidth() * (float) k / 25.0f + 3.0f, r.getBottom() - 14.0f, 40.0f, 12.0f).toNearestInt(),
                        juce::Justification::centredLeft);
        g.drawText ("RIBBON  -  touch and slide", r.toNearestInt().removeFromTop (16), juce::Justification::centred);
        for (const auto& [source, t] : touches)
            if (cells[(size_t) t.cell].kind == ribbonCell)
            {
                const float x = r.getX() + r.getWidth() * ((float) (t.note - panel.noteFor (c.channel, 0)) + 0.5f) / 25.0f;
                g.setColour (tint);
                g.fillRoundedRectangle (juce::Rectangle<float> (x - 5.0f, r.getY() + 2.0f, 10.0f, r.getHeight() - 4.0f), 4.0f);
            }
    }

    RhythmicAcidPanel& panel;
    std::vector<Cell> cells;
    std::map<int, Touch> touches;                 // by finger (the mouse source's index)
    std::set<std::pair<int, int>> latched;        // HOLD: the notes left on (channel, note)
    Pending pendingOff;                           // SLIDE: the last note, until the next one starts
    Role shownRole = Role::reserved;
    int shownChannel = -1, shownOctave = 0;
    bool accent = false, slide = false, hold = false;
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
            g.setColour (juce::Colour (0xff0c0c0c));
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
        g.drawText ("Click a key to change what it does. Note keys play the selected channel (" + panel.nameOf (panel.channel)
                        + "), from " + noteName (panel.noteFor (panel.channel, 0)) + ". Saved with the project.",
                    180, 30, 780, 22, juce::Justification::centredLeft);

        for (const auto& key : keys())
        {
            const auto action = key.name == "tab" ? KeyAction {} : panel.processor.keyMap.find (key.name);
            const auto colour = colourOf (action);
            g.setColour (action.type == KeyAction::none ? juce::Colour (0xff1f1f1f) : colour.withAlpha (0.3f));
            g.fillRoundedRectangle (key.area.toFloat(), 7.0f);
            g.setColour (action.type == KeyAction::none ? juce::Colour (0xff3a3a3a) : colour);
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
    juce::Colour colourOf (const KeyAction& a) const
    {
        switch (a.type)
        {
            case KeyAction::note:       return lime;
            case KeyAction::pad:
            case KeyAction::select:     return panel.colourOf (juce::jlimit (0, maxChannels - 1, a.value));
            case KeyAction::play:       return lime;
            case KeyAction::record:     return pink;
            case KeyAction::octaveDown:
            case KeyAction::octaveUp:   return cyan;
            case KeyAction::undo:       return pink;
            case KeyAction::loop:       return cyan;
            case KeyAction::repeat:     return pink;
            case KeyAction::pattern:    return lime;
            case KeyAction::step:       return juce::Colour (0xffe2b85a);
            case KeyAction::parameter:  return cyan;
            case KeyAction::none:
            default:                    return dim;
        }
    }

    void showMenu (const juce::String& key)
    {
        juce::PopupMenu menu, notes, pads, selects, patterns, steps;
        const auto current = panel.processor.keyMap.find (key);
        for (int v = 0; v < Keyboard::numKeys; ++v)
            notes.addItem (100 + v, KeyAction { KeyAction::note, v }.describe(), true, current == KeyAction { KeyAction::note, v });
        for (int c = 0; c < maxChannels; ++c)
        {
            pads.addItem (200 + c, panel.nameOf (c), true, current == KeyAction { KeyAction::pad, c });
            selects.addItem (300 + c, panel.nameOf (c), true, current == KeyAction { KeyAction::select, c });
        }
        menu.addSectionHeader ("Key " + key.toUpperCase());
        menu.addItem (1, "Nothing", true, current.type == KeyAction::none);
        menu.addSubMenu ("Note", notes);
        menu.addSubMenu ("Pad (plays a channel)", pads);
        menu.addSubMenu ("Select channel", selects);
        for (int i = 0; i < numPatterns; ++i)
            patterns.addItem (400 + i, patternName (i), true, current == KeyAction { KeyAction::pattern, i });
        for (int i = 0; i < 16; ++i)
            steps.addItem (500 + i, "Step " + juce::String (i + 1), true, current == KeyAction { KeyAction::step, i });
        menu.addSubMenu ("Pattern", patterns);
        menu.addSubMenu ("Step (sets or clears it, on the page shown)", steps);
        menu.addItem (2, "Play / stop the own clock", true, current.type == KeyAction::play);
        menu.addItem (3, "Record on / off", true, current.type == KeyAction::record);
        menu.addItem (4, "Octave down", true, current.type == KeyAction::octaveDown);
        menu.addItem (5, "Octave up", true, current.type == KeyAction::octaveUp);
        menu.addItem (6, "Undo the last recording", true, current.type == KeyAction::undo);
        menu.addItem (7, "Loop switch (record, play, overdub)", true, current.type == KeyAction::loop);
        menu.addItem (8, "Repeat the last beat (hold)", true, current == KeyAction { KeyAction::repeat, 1 });
        menu.addItem (9, "Repeat the last half bar (hold)", true, current == KeyAction { KeyAction::repeat, 2 });
        menu.addItem (10, "Repeat the last bar (hold)", true, current == KeyAction { KeyAction::repeat, 3 });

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
            else if (result == 6)   a = { KeyAction::undo, 0 };
            else if (result == 7)   a = { KeyAction::loop, 0 };
            else if (result >= 8 && result <= 10) a = { KeyAction::repeat, result - 7 };
            else if (result >= 500) a = { KeyAction::step, result - 500 };
            else if (result >= 400) a = { KeyAction::pattern, result - 400 };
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
        g.setColour (juce::Colour (0xff0e0e0e));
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

//==============================================================================
/** The mixer: a strip for every channel (sends, duck, pan, fader with its meter, mute, solo, output), the
    input channel and the master, side by side on one page. Everything on it is an ordinary parameter. */
class RhythmicAcidPanel::MixerPage : public juce::Component
{
public:
    static constexpr int numColumns = maxChannels + 2;   // the channels, the input, the master
    static constexpr int inputColumn = maxChannels, masterColumn = maxChannels + 1;
    static constexpr int faderTop = 352, faderHeight = 380;

    explicit MixerPage (RhythmicAcidPanel& p) : panel (p)
    {
        auto& state = panel.processor.getParameters();
        for (int col = 0; col < numColumns; ++col)
        {
            auto& s = strips[(size_t) col];
            const auto ids = idsOf (col);
            juce::Slider* sliders[] = { &s.delay, &s.reverb, &s.duck, &s.pan, &s.fader };
            for (int i = 0; i < 5; ++i)
            {
                auto& slider = *sliders[i];
                slider.setSliderStyle (i == 4 ? juce::Slider::LinearVertical : juce::Slider::RotaryHorizontalVerticalDrag);
                slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
                slider.setPopupDisplayEnabled (true, true, this);
                slider.setWantsKeyboardFocus (false);
                slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff2b2b2b));
                slider.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff2b2b2b));
                slider.setColour (juce::Slider::thumbColourId, text);
                if (ids[(size_t) i].isEmpty())
                    continue;
                s.sliderAttachments.push_back (std::make_unique<SliderAttachment> (state, ids[(size_t) i], slider));
                if (auto* parameter = state.getParameter (ids[(size_t) i]))
                    slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
                panel.controlParameters[&slider] = ids[(size_t) i];
                addAndMakeVisible (slider);
            }
            styleButton (s.mute, juce::Colour (0xffe2b85a));
            styleButton (s.solo, cyan);
            if (col < maxChannels)
            {
                const std::pair<juce::TextButton*, juce::String> buttons[] = { { &s.mute, RhythmicAcidProcessor::muteId (col) },
                                                                                { &s.solo, RhythmicAcidProcessor::soloId (col) },
                                                                                { &s.output, RhythmicAcidProcessor::outputId (col) } };
                for (const auto& [button, id] : buttons)
                {
                    s.buttonAttachments.push_back (std::make_unique<ButtonAttachment> (state, id, *button));
                    panel.controlParameters[button] = id;
                    addAndMakeVisible (*button);
                }
            }
        }
        styleButton (limiterButton, lime);
        limiterAttachment = std::make_unique<ButtonAttachment> (state, "limiter", limiterButton);
        panel.controlParameters[&limiterButton] = "limiter";
        addAndMakeVisible (limiterButton);
        styleButton (tightLowButton, lime);
        tightLowButton.setTooltip ("Cuts what is below 28 Hz and makes the bass below 110 Hz mono: tighter lows on a big sound system");
        tightLowAttachment = std::make_unique<ButtonAttachment> (state, "tight_low", tightLowButton);
        panel.controlParameters[&tightLowButton] = "tight_low";
        addAndMakeVisible (tightLowButton);
        styleButton (closeButton, text, false);
        closeButton.onClick = [this] { panel.showView (0); };
        addAndMakeVisible (closeButton);
        updateColumns();
    }

    juce::Rectangle<int> columnBounds (int col) const { return { 26 + col * 82, 34, 78, 790 }; }

    void resized() override
    {
        closeButton.setBounds (getWidth() - 120, 8, 90, 22);
        for (int col = 0; col < numColumns; ++col)
        {
            const auto c = columnBounds (col);
            auto& s = strips[(size_t) col];
            const int knobX = c.getCentreX() - 24;
            s.delay.setBounds (knobX, 104, 48, 46);
            s.reverb.setBounds (knobX, 164, 48, 46);
            s.duck.setBounds (knobX, 224, 48, 46);
            s.pan.setBounds (knobX, 284, 48, 46);
            s.fader.setBounds (c.getX() + 6, faderTop, 36, faderHeight);
            s.mute.setBounds (c.getX() + 5, 762, 33, 22);
            s.solo.setBounds (c.getX() + 41, 762, 33, 22);
            s.output.setBounds (c.getX() + 5, 790, 69, 22);
        }
        limiterButton.setBounds (columnBounds (masterColumn).getX() + 5, 172, 69, 26);
        tightLowButton.setBounds (columnBounds (masterColumn).getX() + 5, 292, 69, 26);
    }

    /** Takes the meters' levels and shows which channels play what (the panel's timer calls it). */
    void update()
    {
        std::array<float, numColumns> peaks {};
        for (int c = 0; c < maxChannels; ++c)
            peaks[(size_t) c] = panel.processor.takeChannelPeak (c);
        peaks[(size_t) inputColumn] = panel.sidechainLevel;
        peaks[(size_t) masterColumn] = panel.processor.takeMainPeak();
        if (! isVisible())
            return;

        for (int col = 0; col < numColumns; ++col)
        {
            auto& s = strips[(size_t) col];
            const float peak = peaks[(size_t) col];
            s.meter = std::max (peak, s.meter * 0.89f);   // falls about 30 dB a second
            if (peak >= s.hold || --s.holdFor <= 0)
            {
                s.hold = peak;
                s.holdFor = 45;
            }
            if (peak >= 0.999f)
                s.clipFor = 60;
            else if (s.clipFor > 0)
                --s.clipFor;
        }
        if (panel.processor.getInstruments() != shownRoles)
            updateColumns();
        repaint();
    }

    void updateColumns()
    {
        shownRoles = panel.processor.getInstruments();
        for (int col = 0; col < numColumns; ++col)
        {
            auto& s = strips[(size_t) col];
            const bool empty = col < maxChannels && shownRoles[(size_t) col] == Role::reserved;
            const auto colour = colourFor (col);
            const auto ids = idsOf (col);
            juce::Slider* sliders[] = { &s.delay, &s.reverb, &s.duck, &s.pan, &s.fader };
            for (int i = 0; i < 5; ++i)
            {
                sliders[i]->setVisible (! empty && ids[(size_t) i].isNotEmpty());
                sliders[i]->setColour (juce::Slider::rotarySliderFillColourId, colour);
                sliders[i]->setColour (juce::Slider::trackColourId, colour.withAlpha (0.75f));
            }
            for (auto* b : { &s.mute, &s.solo, &s.output })
                b->setVisible (! empty && col < maxChannels);
            styleButton (s.output, colour);
        }
    }

    void paint (juce::Graphics& g) override
    {
        paintCase (g, getLocalBounds());
        drawPanel (g, getLocalBounds().reduced (20, 0).withTrimmedBottom (4),
                   "MIXER  -  every channel at once: sends, duck, pan, fader and meter.  Double-click resets, right-click learns.", lime);

        for (int col = 0; col < numColumns; ++col)
        {
            const auto c = columnBounds (col);
            const auto& s = strips[(size_t) col];
            const bool channelColumn = col < maxChannels;
            const bool empty = channelColumn && panel.instrumentOf (col) == Role::reserved;
            const bool selected = channelColumn && col == panel.channel;
            const auto colour = colourFor (col);

            g.setColour (selected ? colour.withAlpha (0.10f) : juce::Colour (0xff191919));
            g.fillRoundedRectangle (c.toFloat(), 7.0f);
            g.setColour (selected ? colour : colour.withAlpha (empty ? 0.25f : 0.35f));
            g.drawRoundedRectangle (c.toFloat().reduced (0.5f), 7.0f, selected ? 2.0f : 1.0f);

            // The name, and what the column is.
            g.setColour (colour);
            g.fillRect (c.getX() + 6, c.getY() + 10, 3, 14);
            g.setFont (font (11.0f, true));
            g.drawFittedText (nameFor (col), c.getX() + 12, c.getY() + 8, c.getWidth() - 16, 18, juce::Justification::centredLeft, 1, 0.6f);
            g.setColour (dim);
            g.setFont (font (8.5f, true));
            g.drawFittedText (aboutFor (col), c.getX() + 6, c.getY() + 30, c.getWidth() - 10, 30, juce::Justification::topLeft, 2, 0.7f);

            if (empty)
            {
                g.setColour (dim);
                g.setFont (font (12.0f, true));
                g.drawText ("+ ADD", c.withHeight (60).withY (faderTop + faderHeight / 2 - 30), juce::Justification::centred);
                continue;
            }

            // The knobs' names.
            const juce::Slider* knobs[] = { &s.delay, &s.reverb, &s.duck, &s.pan };
            const char* const* names = col == masterColumn ? masterNames : knobNames;
            g.setFont (font (8.5f, true));
            for (int i = 0; i < 4; ++i)
                if (knobs[i]->isVisible())
                {
                    g.setColour (dim);
                    g.drawText (names[i], c.getX(), knobs[i]->getY() - 13, c.getWidth(), 12, juce::Justification::centred);
                }

            // The meter beside the fader, on the fader's scale (-60 to +6 dB, -12 dB in the middle).
            const juce::Rectangle<float> meter ((float) c.getX() + 48.0f, (float) faderTop + 10.0f, 9.0f, (float) faderHeight - 20.0f);
            const auto heightOf = [&meter] (float gain)
            {
                const float db = gain > 0.0f ? juce::Decibels::gainToDecibels (gain, -60.0f) : -60.0f;
                return meter.getHeight() * juce::jlimit (0.0f, 1.0f, levelNormalised (db));
            };
            g.setColour (juce::Colour (0xff2b2b2b));
            g.fillRoundedRectangle (meter, 2.0f);
            const float h = heightOf (s.meter);
            const float zeroDb = meter.getBottom() - heightOf (1.0f);
            g.setGradientFill (juce::ColourGradient (lime, 0.0f, meter.getBottom(), juce::Colour (0xffe2b85a), 0.0f, zeroDb + 20.0f, false));
            g.fillRect (meter.withTop (meter.getBottom() - h));
            if (s.hold > 0.0f)
            {
                g.setColour (s.hold >= 0.999f ? pink : text);
                g.fillRect (meter.getX(), meter.getBottom() - heightOf (s.hold) - 1.0f, meter.getWidth(), 2.0f);
            }
            g.setColour (s.clipFor > 0 ? pink : juce::Colour (0xff3a3a3a));
            g.fillRect (meter.getX(), meter.getY() - 8.0f, meter.getWidth(), 5.0f);

            // Ticks: 0, -12, -24 and -48 dB.
            g.setFont (font (7.5f));
            for (const float db : { 0.0f, -12.0f, -24.0f, -48.0f })
            {
                const float y = meter.getBottom() - meter.getHeight() * levelNormalised (db);
                g.setColour (faintLine);
                g.fillRect (meter.getRight() + 1.0f, y, 4.0f, 1.0f);
                g.setColour (dim.withAlpha (0.7f));
                g.drawText (juce::String ((int) db), (int) meter.getRight() + 5, (int) y - 5, 18, 10, juce::Justification::centredLeft);
            }

            // The fader's value.
            if (auto* parameter = panel.processor.getParameters().getParameter (idsOf (col)[4]))
            {
                g.setColour (text);
                g.setFont (font (10.0f, true));
                g.drawText (parameter->getCurrentValueAsText(), c.getX(), faderTop + faderHeight + 4, c.getWidth(), 14, juce::Justification::centred);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        // A channel's name: select it (an empty one: give it an instrument).
        if (e.eventComponent != this)
            return;
        for (int col = 0; col < maxChannels; ++col)
            if (columnBounds (col).withHeight (60).contains (e.getPosition())
                || (panel.instrumentOf (col) == Role::reserved && columnBounds (col).contains (e.getPosition())))
            {
                if (panel.instrumentOf (col) == Role::reserved || e.mods.isPopupMenu())
                    panel.showInstrumentMenu (col);
                else
                    panel.selectChannel (col);
                repaint();
                return;
            }
    }

private:
    struct Strip
    {
        juce::Slider delay, reverb, duck, pan, fader;
        juce::TextButton mute { "M" }, solo { "S" }, output { "OWN OUT" };
        std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;   // (after the sliders: destroyed first)
        std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
        float meter = 0.0f, hold = 0.0f;
        int holdFor = 0, clipFor = 0;
    };

    static constexpr const char* knobNames[4] = { "DELAY", "REVERB", "DUCK", "PAN" };
    static constexpr const char* masterNames[4] = { "COMP", "", "DUCK REL", "" };
    const juce::Colour faintLine { 0xff474747 };

    /** The parameters of a column: delay, reverb, duck, pan, fader (empty: none). */
    static std::array<juce::String, 5> idsOf (int col)
    {
        using P = RhythmicAcidProcessor;
        if (col < maxChannels)
            return { P::paramId (col, paramDelaySend), P::paramId (col, paramReverbSend), P::paramId (col, paramDuck), P::panId (col), P::levelId (col) };
        if (col == inputColumn)
            return { "input_delay", "input_reverb", "input_duck", "input_pan", "input_level" };
        return { "compressor", {}, "duck_release", {}, "master" };
    }

    juce::Colour colourFor (int col) const
    {
        return col < maxChannels ? panel.colourOf (col) : col == inputColumn ? cyan : lime;
    }

    juce::String nameFor (int col) const
    {
        return col < maxChannels ? panel.nameOf (col) : col == inputColumn ? juce::String ("INPUT") : juce::String ("MASTER");
    }

    juce::String aboutFor (int col) const
    {
        if (col == inputColumn)
            return "the sidechain";
        if (col == masterColumn)
            return "the main mix";
        auto text = "CH " + juce::String (col + 1);
        if (panel.instrumentOf (col) != Role::reserved)
            if (auto* insert = panel.processor.getParameters().getParameter (RhythmicAcidProcessor::paramId (col, paramInsert)))
                if (const int type = choiceIndex (paramInsert, insert->getValue()); type != insertOff)
                    text << "\n" << juce::String (choiceName (paramInsert, type)).toUpperCase();
        return text;
    }

    RhythmicAcidPanel& panel;
    std::array<Strip, numColumns> strips;
    juce::TextButton limiterButton { "LIMITER" }, tightLowButton { "TIGHT LOW" }, closeButton { "CLOSE" };
    std::unique_ptr<ButtonAttachment> limiterAttachment, tightLowAttachment;
    Roles shownRoles {};
};

//==============================================================================
/** The session grid: a column for each channel, a row for each pattern; every cell is that pattern's
    track on that channel (a clip). A click launches it on its channel at the next pattern change; the
    row's button on the right launches the whole row (a scene). */
class RhythmicAcidPanel::SessionPage : public juce::Component
{
public:
    explicit SessionPage (RhythmicAcidPanel& p) : panel (p)
    {
        for (int c = 0; c < maxChannels; ++c)
        {
            auto& b = stopButtons[(size_t) c];
            b.setButtonText ("STOP");
            styleButton (b, dim, false);
            b.onClick = [this, c] { panel.processor.launchClip (c, -1); };
            addAndMakeVisible (b);
        }
        styleButton (stopAllButton, pink, false);
        stopAllButton.onClick = [this] { panel.processor.stopAllClips(); };
        addAndMakeVisible (stopAllButton);
        styleButton (closeButton, text, false);
        closeButton.onClick = [this] { panel.showView (0); };
        addAndMakeVisible (closeButton);
    }

    juce::Rectangle<int> cellBounds (int channel, int row) const { return { 26 + channel * 82, 58 + row * 44, 78, 40 }; }
    juce::Rectangle<int> sceneBounds (int row) const             { return { 26 + maxChannels * 82, 58 + row * 44, 160, 40 }; }

    void resized() override
    {
        closeButton.setBounds (getWidth() - 120, 6, 90, 22);
        for (int c = 0; c < maxChannels; ++c)
            stopButtons[(size_t) c].setBounds (cellBounds (c, numPatterns).withHeight (26).translated (0, 6));
        stopAllButton.setBounds (sceneBounds (numPatterns).withHeight (26).translated (0, 6));
    }

    /** Reads what every clip holds (the panel's timer calls it). */
    void update()
    {
        if (! isVisible())
            return;
        panel.processor.readBank ([this] (const Bank& bank)
        {
            for (int r = 0; r < numPatterns; ++r)
                for (int c = 0; c < maxChannels; ++c)
                {
                    const auto& track = bank.patterns[(size_t) r].tracks[(size_t) c];
                    const int length = juce::jlimit (1, maxSteps, (int) track.length);
                    std::uint32_t bits = 0;
                    for (int i = 0; i < length; ++i)
                        if (track.steps[(size_t) i].hasTrig())
                            bits |= 1u << (i * 16 / length);
                    previews[(size_t) r][(size_t) c] = bits;
                    lengths[(size_t) r][(size_t) c] = length;
                }
        });
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        paintCase (g, getLocalBounds());
        drawPanel (g, getLocalBounds().reduced (20, 0).withTrimmedBottom (4),
                   "SESSION  -  click a clip to play it on its channel (from the next pattern change); a row's button plays the whole row", lime);

        const bool running = panel.processor.isClockRunning();
        const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
        const int playingPattern = panel.processor.getPlayingPattern(), queuedPattern = panel.processor.getQueuedPattern();

        for (int c = 0; c < maxChannels; ++c)
        {
            const bool empty = panel.instrumentOf (c) == Role::reserved;
            const auto colour = panel.colourOf (c);
            const auto head = cellBounds (c, 0).withY (32).withHeight (20);
            g.setColour (colour);
            g.fillRect (head.getX() + 4, head.getY() + 3, 3, 14);
            g.setFont (font (11.0f, true));
            g.drawFittedText (panel.nameOf (c), head.getX() + 10, head.getY(), head.getWidth() - 12, head.getHeight(),
                              juce::Justification::centredLeft, 1, 0.6f);

            const int now = panel.processor.getChannelPattern (c), next = panel.processor.getChannelQueued (c);
            const int step = panel.processor.getTrackStep (c);
            for (int r = 0; r < numPatterns; ++r)
            {
                const auto cell = cellBounds (c, r).toFloat();
                const auto bits = previews[(size_t) r][(size_t) c];
                const bool hasClip = bits != 0 && ! empty;
                const bool playing = hasClip && now == r, queued = ! empty && next == r;
                g.setColour (playing ? colour.withAlpha (0.5f) : hasClip ? colour.withAlpha (0.16f) : juce::Colour (0xff191919));
                g.fillRoundedRectangle (cell, 5.0f);
                if (queued && blink)
                {
                    g.setColour (colour);
                    g.drawRoundedRectangle (cell.reduced (1.0f), 5.0f, 2.0f);
                }
                else if (playing)
                {
                    g.setColour (colour);
                    g.drawRoundedRectangle (cell.reduced (0.5f), 5.0f, 1.5f);
                }
                if (! hasClip)
                {
                    g.setColour (juce::Colour (0xff262626));
                    g.fillRect (juce::Rectangle<float> (6.0f, 6.0f).withCentre (cell.getCentre()));
                    continue;
                }

                // A triangle when it plays, its name, its steps.
                g.setColour (playing ? text : colour);
                if (playing && running)
                {
                    juce::Path play;
                    play.addTriangle (cell.getX() + 6.0f, cell.getY() + 6.0f, cell.getX() + 6.0f, cell.getY() + 16.0f, cell.getX() + 14.0f, cell.getY() + 11.0f);
                    g.fillPath (play);
                }
                g.setFont (font (10.0f, true));
                g.drawText (patternName (r), (int) cell.getX() + (playing && running ? 17 : 6), (int) cell.getY() + 3, 40, 16, juce::Justification::centredLeft);
                for (int i = 0; i < 16; ++i)
                    if ((bits >> i) & 1u)
                        g.fillRect (cell.getX() + 6.0f + i * 4.2f, cell.getBottom() - 14.0f, 3.0f, 7.0f);
                if (playing && running && step >= 0)
                {
                    g.setColour (text);
                    g.fillRect (cell.getX() + 6.0f, cell.getBottom() - 5.0f, (cell.getWidth() - 12.0f) * (float) (step + 1) / (float) lengths[(size_t) r][(size_t) c], 2.0f);
                }
            }
        }

        // The rows (scenes).
        g.setColour (dim);
        g.setFont (font (11.0f, true));
        g.drawText ("ROWS", sceneBounds (0).withY (32).withHeight (20), juce::Justification::centredLeft);
        for (int r = 0; r < numPatterns; ++r)
        {
            const auto b = sceneBounds (r).toFloat();
            const bool isPlaying = r == playingPattern, isQueued = r == queuedPattern;
            g.setColour (isPlaying ? lime.withAlpha (0.3f) : juce::Colour (0xff1f1f1f));
            g.fillRoundedRectangle (b, 5.0f);
            g.setColour (isQueued && blink ? lime : isPlaying ? lime : juce::Colour (0xff3a3a3a));
            g.drawRoundedRectangle (b.reduced (0.5f), 5.0f, isQueued ? 2.0f : 1.0f);
            juce::Path play;
            play.addTriangle (b.getX() + 10.0f, b.getCentreY() - 6.0f, b.getX() + 10.0f, b.getCentreY() + 6.0f, b.getX() + 20.0f, b.getCentreY());
            g.setColour (isPlaying ? lime : dim);
            g.fillPath (play);
            g.setColour (isPlaying ? text : dim);
            g.setFont (font (12.0f, true));
            g.drawText (juce::String (patternName (r)) + "  ROW", (int) b.getX() + 28, (int) b.getY(), 120, (int) b.getHeight(), juce::Justification::centredLeft);
        }

        g.setColour (dim);
        g.setFont (font (10.5f));
        g.drawText ("Each clip is a pattern's track: edit it in the panel. An empty slot stops its channel. Right-click a clip for more.",
                    26, 800, 1100, 16, juce::Justification::centredLeft);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this)
            return;
        const auto pos = e.getPosition();
        for (int r = 0; r < numPatterns; ++r)
        {
            if (sceneBounds (r).contains (pos))
                return panel.processor.launchScene (r);
            for (int c = 0; c < maxChannels; ++c)
                if (cellBounds (c, r).contains (pos))
                {
                    if (panel.instrumentOf (c) == Role::reserved)
                        return panel.showInstrumentMenu (c);
                    const bool hasClip = previews[(size_t) r][(size_t) c] != 0;
                    if (e.mods.isPopupMenu())
                        return showClipMenu (c, r, hasClip);
                    panel.processor.launchClip (c, hasClip ? r : -1);
                    panel.selectChannel (c);
                    return;
                }
        }
    }

private:
    void showClipMenu (int c, int r, bool hasClip)
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (panel.nameOf (c) + "  -  " + patternName (r));
        menu.addItem (1, "Play it", hasClip);
        menu.addItem (2, "Stop " + panel.nameOf (c));
        menu.addItem (3, "Clear this clip", hasClip);
        juce::Component::SafePointer<SessionPage> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, c, r] (int result)
        {
            if (safe == nullptr || result <= 0)
                return;
            auto& processor = safe->panel.processor;
            if (result == 1)
                processor.launchClip (c, r);
            else if (result == 2)
                processor.launchClip (c, -1);
            else if (result == 3)
                processor.editPattern (r, [c] (Pattern& pt) { pt.tracks[(size_t) c].clear(); });
            safe->update();
        });
    }

    RhythmicAcidPanel& panel;
    std::array<juce::TextButton, maxChannels> stopButtons;
    juce::TextButton stopAllButton { "STOP ALL" }, closeButton { "CLOSE" };
    std::array<std::array<std::uint32_t, maxChannels>, numPatterns> previews {};
    std::array<std::array<int, maxChannels>, numPatterns> lengths {};
};

//==============================================================================
/** The arrangement: a row for each channel along the bars. Paint a pattern (the brush) into bars by
    dragging; a run of bars with the same pattern is one clip, played from its start. ARRANGEMENT MODE
    plays it, from the clock's bar 1. */
class RhythmicAcidPanel::ArrangePage : public juce::Component
{
public:
    static constexpr int barsShown = 32, barWidth = 32, gridX = 120, gridY = 96, rowHeight = 52;

    explicit ArrangePage (RhythmicAcidPanel& p) : panel (p)
    {
        styleButton (modeButton, lime);
        modeAttachment = std::make_unique<ButtonAttachment> (panel.processor.getParameters(), "arrange_mode", modeButton);
        panel.controlParameters[&modeButton] = "arrange_mode";
        for (int i = 0; i < numPatterns; ++i)
            brushBox.addItem (patternName (i), i + 1);
        brushBox.setSelectedId (1, juce::dontSendNotification);
        brushBox.setWantsKeyboardFocus (false);
        for (auto* b : { &shorter, &longer, &fromSong, &clearAll, &earlier, &later, &closeButton })
            styleButton (*b, text, false);
        shorter.onClick = [this] { panel.processor.setArrangeLength (juce::jmax (0, (int) arrangement.length - 1)); update(); };
        longer.onClick = [this] { panel.processor.setArrangeLength (juce::jmin (maxArrangeBars, (int) arrangement.length + 1)); update(); };
        fromSong.onClick = [this] { panel.processor.arrangeSong(); update(); };
        clearAll.onClick = [this] { panel.processor.clearArrangement(); update(); };
        earlier.onClick = [this] { firstBar = juce::jmax (0, firstBar - barsShown); update(); };
        later.onClick = [this] { firstBar = juce::jmin (maxArrangeBars - barsShown, firstBar + barsShown); update(); };
        closeButton.onClick = [this] { panel.showView (0); };
        for (auto* c : { (juce::Component*) &modeButton, (juce::Component*) &brushBox, (juce::Component*) &shorter, (juce::Component*) &longer,
                         (juce::Component*) &fromSong, (juce::Component*) &clearAll, (juce::Component*) &earlier, (juce::Component*) &later,
                         (juce::Component*) &closeButton })
            addAndMakeVisible (*c);
    }

    juce::Rectangle<int> cellBounds (int channel, int bar) const
    {
        return { gridX + (bar - firstBar) * barWidth, gridY + channel * rowHeight, barWidth, rowHeight - 6 };
    }

    void resized() override
    {
        closeButton.setBounds (getWidth() - 120, 6, 90, 22);
        modeButton.setBounds (34, 34, 170, 26);
        brushBox.setBounds (270, 34, 80, 26);
        shorter.setBounds (430, 34, 30, 26);
        longer.setBounds (520, 34, 30, 26);
        fromSong.setBounds (570, 34, 110, 26);
        clearAll.setBounds (686, 34, 80, 26);
        earlier.setBounds (1010, 34, 30, 26);
        later.setBounds (1140, 34, 30, 26);
    }

    void update()
    {
        if (! isVisible())
            return;
        arrangement = panel.processor.getArrangement();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        paintCase (g, getLocalBounds());
        drawPanel (g, getLocalBounds().reduced (20, 0).withTrimmedBottom (4),
                   "ARRANGE  -  paint each channel's patterns along the bars (drag; right-drag erases, shift-click picks a pattern)", lime);
        label (g, "BRUSH", 216, 35, 54);
        label (g, "BARS", 386, 35, 44);
        g.setColour (text);
        g.setFont (font (13.0f, true));
        g.drawText (juce::String (arrangement.length), 462, 35, 56, 24, juce::Justification::centred);
        g.setColour (dim);
        g.setFont (font (11.0f, true));
        g.drawText ("BARS " + juce::String (firstBar + 1) + "-" + juce::String (firstBar + barsShown), 1042, 35, 96, 24, juce::Justification::centred);

        // The bar numbers (click one: play from there), the start marker.
        g.setColour (juce::Colour (0xff191919));
        g.fillRoundedRectangle ((float) gridX, 70.0f, (float) (barsShown * barWidth), 22.0f, 4.0f);
        for (int b = firstBar; b < firstBar + barsShown; ++b)
        {
            const auto x = gridX + (b - firstBar) * barWidth;
            g.setColour (b % 4 == 0 ? text : dim);
            g.setFont (font (b % 4 == 0 ? 10.0f : 8.5f, b % 4 == 0));
            g.drawText (juce::String (b + 1), x, 74, barWidth, 16, juce::Justification::centred);
        }
        if (const int start = arrangement.startBar(); arrangement.length > 0 && start >= firstBar && start < firstBar + barsShown)
        {
            const float x = (float) (gridX + (start - firstBar) * barWidth);
            juce::Path flag;
            flag.addTriangle (x, 70.0f, x + 10.0f, 70.0f, x, 80.0f);
            g.setColour (gold);
            g.fillPath (flag);
            g.fillRect (x, 70.0f, 2.0f, (float) (gridY - 70 + maxChannels * rowHeight - 4));
        }

        for (int c = 0; c < maxChannels; ++c)
        {
            const auto colour = panel.colourOf (c);
            const auto rowTop = gridY + c * rowHeight;
            g.setColour (c == panel.channel ? colour.withAlpha (0.12f) : juce::Colour (0xff191919));
            g.fillRoundedRectangle (26.0f, (float) rowTop, 90.0f, (float) rowHeight - 6.0f, 5.0f);
            g.setColour (colour);
            g.fillRect (30, rowTop + 8, 3, 14);
            g.setFont (font (11.0f, true));
            g.drawFittedText (panel.nameOf (c), 37, rowTop + 4, 76, 22, juce::Justification::centredLeft, 1, 0.6f);

            for (int b = firstBar; b < firstBar + barsShown; ++b)
            {
                const auto cell = cellBounds (c, b).toFloat();
                const bool inside = b < arrangement.length;
                g.setColour (inside ? juce::Colour (0xff1d1d1d) : juce::Colour (0xff111111));
                g.fillRect (cell.reduced (0.5f, 0.0f));
                const int pattern = arrangement.at (c, b);
                if (pattern < 0)
                    continue;
                const bool starts = b == 0 || arrangement.at (c, b - 1) != pattern || b == firstBar;
                const bool ends = arrangement.at (c, b + 1) != pattern;
                auto clip = cell.withTrimmedLeft (starts ? 2.0f : 0.0f).withTrimmedRight (ends ? 2.0f : 0.0f).reduced (0.0f, 4.0f);
                g.setColour (colour.withAlpha (0.45f));
                g.fillRect (clip);
                g.setColour (colour);
                g.fillRect (clip.withHeight (3.0f));
                if (starts)
                {
                    g.setColour (text);
                    g.setFont (font (9.5f, true));
                    g.drawText (patternName (pattern), (int) clip.getX() + 3, (int) clip.getY() + 6, 40, 14, juce::Justification::centredLeft);
                }
            }
        }

        // Bar lines every four bars, and where the arrangement plays.
        for (int b = firstBar; b <= firstBar + barsShown; b += 4)
        {
            g.setColour (juce::Colour (0xff3a3a3a));
            g.fillRect (gridX + (b - firstBar) * barWidth, gridY - 4, 1, maxChannels * rowHeight);
        }
        if (arrangement.length > 0 && arrangement.length >= firstBar && arrangement.length <= firstBar + barsShown)
        {
            g.setColour (pink);
            g.fillRect (gridX + (arrangement.length - firstBar) * barWidth - 1, gridY - 6, 2, maxChannels * rowHeight + 2);
        }
        if (panel.processor.isArranging() && panel.processor.isClockRunning() && arrangement.length > 0)
        {
            const double bars = panel.processor.getArrangePosition();
            if (bars >= firstBar && bars < firstBar + barsShown)
            {
                const float x = (float) gridX + (float) ((bars - firstBar) * barWidth);
                g.setColour (text);
                g.fillRect (x, (float) gridY - 8.0f, 2.0f, (float) (maxChannels * rowHeight + 4));
            }
        }

        g.setColour (dim);
        g.setFont (font (10.5f));
        g.drawFittedText ("Click a bar number to play from there (the gold marker); right-click one to end there (the pink line). It plays from the marker to the end, round and round.",
                          26, 800, 1130, 16, juce::Justification::centredLeft, 1, 0.8f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.eventComponent != this)
            return;
        painting = false;
        const auto pos = e.getPosition();

        // The bar numbers: play from that bar (the start marker moves there); right-click: the end is there.
        if (juce::Rectangle<int> (gridX, 68, barsShown * barWidth, 26).contains (pos))
        {
            const int bar = firstBar + juce::jlimit (0, barsShown - 1, (pos.x - gridX) / barWidth);
            if (e.mods.isPopupMenu() || e.mods.isShiftDown())
                panel.processor.setArrangeLength (bar + 1);
            else
                panel.processor.playArrangementFrom (bar);
            update();
            return;
        }
        for (int c = 0; c < maxChannels; ++c)
        {
            if (juce::Rectangle<int> (26, gridY + c * rowHeight, 90, rowHeight - 6).contains (pos))
                return panel.selectChannel (c);
            for (int b = firstBar; b < firstBar + barsShown; ++b)
                if (cellBounds (c, b).contains (pos))
                {
                    if (e.mods.isShiftDown())
                    {
                        if (const int pattern = arrangement.at (c, b); pattern >= 0)
                            brushBox.setSelectedId (pattern + 1, juce::dontSendNotification);
                        return;
                    }
                    painting = true;
                    paintRow = c;
                    paintFrom = b;
                    erasing = e.mods.isPopupMenu();
                    paintTo (b);
                    return;
                }
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! painting || e.eventComponent != this)
            return;
        const int b = firstBar + juce::jlimit (0, barsShown - 1, (e.getPosition().x - gridX) / barWidth);
        if (b != lastPainted)
            paintTo (b);
    }

    /** Paints (or erases) a channel's bars from where the drag began to `bar`. */
    void paintTo (int bar)
    {
        lastPainted = bar;
        panel.processor.setArrangeCells (paintRow, paintFrom, bar, erasing ? -1 : brushBox.getSelectedId() - 1);
        update();
    }

    int getBrush() const { return brushBox.getSelectedId() - 1; }

private:
    RhythmicAcidPanel& panel;
    juce::TextButton modeButton { "ARRANGEMENT MODE" }, shorter { "-" }, longer { "+" }, fromSong { "FROM SONG" }, clearAll { "CLEAR" },
                     earlier { "<" }, later { ">" }, closeButton { "CLOSE" };
    std::unique_ptr<ButtonAttachment> modeAttachment;   // (after its button)
    juce::ComboBox brushBox;
    Arrangement arrangement;
    int firstBar = 0, paintRow = 0, paintFrom = 0, lastPainted = -1;
    bool painting = false, erasing = false;
};

//==============================================================================
/** ACID BOX: the acid channel's track the way the classic bassline boxes write it, on a silver plate.
    Every step shows its note, UP and DOWN, ACCENT, SLIDE and whether it is a note, a tie or a rest; the
    sound's knobs; its own RUN / STOP (in time: from the next pattern change); a keyboard that writes notes
    step by step or transposes the line from the next bar; an acid line generator; and a chain of patterns. */
class RhythmicAcidPanel::AcidBoxPage : public juce::Component
{
public:
    // The grid: where step b of the page is, and its rows.
    static constexpr int gridX = 150, pitch = 62, cellW = 58;
    static constexpr int ledY = 236, noteY = 262, upY = 324, downY = 354, accentY = 384, slideY = 414, gateY = 444, rowH = 26, noteH = 56;
    enum Row { rowLed, rowNote, rowUp, rowDown, rowAccent, rowSlide, rowGate, numRows };
    // The keyboard (13 keys, C to C).
    static constexpr int keysX = 62, keysY = 584, whiteW = 52, keysH = 150;

    /** A button on the silver plate: dark, and lit solid in its colour (dark lettering) when on. */
    static void styleBoxButton (juce::TextButton& b, juce::Colour on, bool toggles = false)
    {
        styleButton (b, on, toggles);
        b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff222220));
        b.setColour (juce::TextButton::buttonOnColourId, on);
        b.setColour (juce::TextButton::textColourOffId, juce::Colour (0xfff2efe6));
        b.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff1d1d1b));
    }

    explicit AcidBoxPage (RhythmicAcidPanel& p) : panel (p)
    {
        static const char* const knobNames[] = { "TUNING", "CUTOFF", "RESO", "ENV MOD", "DECAY", "ACCENT", "GROWL", "VOLUME" };
        for (size_t i = 0; i < knobs.size(); ++i)
        {
            auto& k = knobs[i];
            k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            k.setPopupDisplayEnabled (true, true, this);
            k.setWantsKeyboardFocus (false);
            k.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff2a2a2a));
            k.setColour (juce::Slider::rotarySliderFillColourId, orange);
            k.setColour (juce::Slider::thumbColourId, juce::Colour (0xfff2efe6));
            k.setName (knobNames[i]);
            addAndMakeVisible (k);
        }
        for (auto* b : { &sawButton, &squareButton })
        {
            styleBoxButton (*b, orange);
            addAndMakeVisible (*b);
        }
        sawButton.onClick = [this] { setParam (paramColor, 0.0f); };
        squareButton.onClick = [this] { setParam (paramColor, 1.0f); };

        styleBoxButton (runButton, lime);
        runButton.onClick = [this] { run(); };
        addAndMakeVisible (runButton);
        styleBoxButton (soloButton, cyan, true);
        addAndMakeVisible (soloButton);

        for (auto* b : { &patternDown, &patternUp, &lengthDown, &lengthUp, &shiftLeft, &shiftRight, &clearButton, &octaveDown, &octaveUp,
                         &resetTranspose, &generateButton, &undoButton })
        {
            styleBoxButton (*b, text);
            addAndMakeVisible (*b);
        }
        patternDown.onClick = [this] { panel.processor.launchScene ((panel.editing + numPatterns - 1) % numPatterns); panel.refresh(); };
        patternUp.onClick = [this] { panel.processor.launchScene ((panel.editing + 1) % numPatterns); panel.refresh(); };
        lengthDown.onClick = [this] { edit ([] (Track& t) { t.length = (std::uint8_t) juce::jmax (1, t.length - 1); }); };
        lengthUp.onClick = [this] { edit ([] (Track& t) { t.length = (std::uint8_t) juce::jmin (maxSteps, t.length + 1); }); };
        shiftLeft.onClick = [this] { panel.shiftTrack (-1); };
        shiftRight.onClick = [this] { panel.shiftTrack (1); };
        clearButton.onClick = [this] { edit ([] (Track& t) { const auto length = t.length, speed = t.speed; t.clear(); t.length = length; t.speed = speed; }); };
        octaveDown.onClick = [this] { keyOctave = juce::jmax (-1, keyOctave - 1); repaint(); };
        octaveUp.onClick = [this] { keyOctave = juce::jmin (1, keyOctave + 1); repaint(); };
        resetTranspose.onClick = [this] { panel.processor.setTranspose (channel, 0); repaint(); };
        generateButton.onClick = [this] { generate(); };
        undoButton.onClick = [this] { undoGenerate(); };

        for (auto* b : { &writeMode, &transposeMode, &keysTranspose, &chainOn })
        {
            styleBoxButton (*b, b == &transposeMode || b == &keysTranspose ? gold : lime);
            addAndMakeVisible (*b);
        }
        writeMode.onClick = [this] { transposing = false; update(); };
        transposeMode.onClick = [this] { transposing = true; update(); };
        keysTranspose.setTooltip ("Notes played on this channel (the keyboard, MIDI) transpose the line instead of playing: C3 = as written");
        keysTranspose.onClick = [this] { panel.processor.setKeysTranspose (channel, ! panel.processor.isKeysTranspose (channel)); update(); };
        chainOn.onClick = [this]
        {
            auto chain = panel.processor.getChain();
            chain.on = ! (chain.on && chain.channel == channel);
            chain.channel = channel;
            panel.processor.setChain (chain);
            update();
        };

        static const char* const generatorNames[] = { "DENSITY", "SLIDES", "ACCENTS", "OCTAVES" };
        for (size_t i = 0; i < generator.size(); ++i)
        {
            auto& k = generator[i];
            k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            k.setRange (0.0, 100.0, 1.0);
            k.setPopupDisplayEnabled (true, true, this);
            k.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " %"; };
            k.setWantsKeyboardFocus (false);
            k.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff2a2a2a));
            k.setColour (juce::Slider::rotarySliderFillColourId, lime.darker (0.35f));
            k.setColour (juce::Slider::thumbColourId, juce::Colour (0xfff2efe6));
            k.setName (generatorNames[i]);
            k.onValueChange = [this] { storeGenerator(); };
            addAndMakeVisible (k);
        }

        styleButton (closeButton, text, false);
        closeButton.onClick = [this] { panel.showView (0); };
        addAndMakeVisible (closeButton);
        addAndMakeVisible (addButton);
        styleBoxButton (addButton, lime);
        addButton.onClick = [this]
        {
            const int c = panel.processor.addInstrument (Role::acid);
            if (c >= 0)
                panel.selectChannel (c);
            show();
        };
    }

    /** Opens on the selected channel if it plays the acid line, else on the first acid channel. */
    void show()
    {
        const auto roles = panel.processor.getInstruments();
        channel = -1;
        if (roles[(size_t) panel.channel] == Role::acid)
            channel = panel.channel;
        for (int c = 0; c < maxChannels && channel < 0; ++c)
            if (roles[(size_t) c] == Role::acid)
                channel = c;
        acidChannels.clear();
        for (int c = 0; c < maxChannels; ++c)
            if (roles[(size_t) c] == Role::acid)
                acidChannels.push_back (c);

        // The channel tabs (ACID 1, ACID 2 ...).
        channelButtons.clear();
        for (const int c : acidChannels)
        {
            auto b = std::make_unique<juce::TextButton> (panel.nameOf (c));
            styleBoxButton (*b, orange);
            b->onClick = [this, c] { panel.selectChannel (c); show(); };
            addAndMakeVisible (*b);
            channelButtons.push_back (std::move (b));
        }

        if (channel >= 0)
        {
            if (panel.channel != channel)
                panel.selectChannel (channel);
            auto& state = panel.processor.getParameters();
            static const int params[] = { paramTune, paramCutoff, paramResonance, paramEnvMod, paramDecay, paramAccent, paramShape, paramLevel };
            for (size_t i = 0; i < knobs.size(); ++i)
            {
                attachments[i].reset();
                const auto id = RhythmicAcidProcessor::paramId (channel, params[i]);
                attachments[i] = std::make_unique<SliderAttachment> (state, id, knobs[i]);
                if (auto* parameter = state.getParameter (id))
                    knobs[i].setDoubleClickReturnValue (true, parameter->convertFrom0to1 (defaultValue (params[i], Role::acid)));
                panel.controlParameters[&knobs[i]] = id;
            }
            soloAttachment.reset();
            soloAttachment = std::make_unique<ButtonAttachment> (state, RhythmicAcidProcessor::soloId (channel), soloButton);
        }
        const auto& g = panel.processor.acidLineSettings;
        const float values[] = { g.density, g.slides, g.accents, g.octaves };
        for (size_t i = 0; i < generator.size(); ++i)
            generator[i].setValue (100.0 * values[i], juce::dontSendNotification);
        beforeGenerate.reset();
        selected = juce::jlimit (0, maxSteps - 1, selected);
        resized();
        update();
    }

    int getChannel() const noexcept { return channel; }

    void resized() override
    {
        closeButton.setBounds (getWidth() - 120, 8, 90, 22);
        int x = 300;
        for (auto& b : channelButtons)
        {
            b->setBounds (x, 58, 80, 30);
            x += 86;
        }
        runButton.setBounds (860, 54, 120, 40);
        soloButton.setBounds (988, 54, 50, 40);
        for (size_t i = 0; i < knobs.size(); ++i)
            knobs[i].setBounds (54 + (int) i * 100, 110, 76, 76);
        sawButton.setBounds (870, 114, 90, 30);
        squareButton.setBounds (870, 152, 90, 30);
        patternDown.setBounds (990, 140, 30, 30);
        patternUp.setBounds (1110, 140, 30, 30);
        lengthDown.setBounds (gridX + 60, 484, 28, 26);
        lengthUp.setBounds (gridX + 130, 484, 28, 26);
        shiftLeft.setBounds (gridX + 230, 484, 28, 26);
        shiftRight.setBounds (gridX + 262, 484, 28, 26);
        clearButton.setBounds (gridX + 300, 484, 70, 26);
        writeMode.setBounds (keysX, 540, 90, 28);
        transposeMode.setBounds (keysX + 96, 540, 110, 28);
        octaveDown.setBounds (keysX + 290, 540, 30, 28);
        octaveUp.setBounds (keysX + 384, 540, 30, 28);
        resetTranspose.setBounds (keysX + 250, 768, 70, 26);
        keysTranspose.setBounds (keysX + 326, 768, 124, 26);
        for (size_t i = 0; i < generator.size(); ++i)
            generator[i].setBounds (560 + (int) i * 68, 586, 58, 58);
        generateButton.setBounds (560, 680, 150, 36);
        undoButton.setBounds (716, 680, 110, 36);
        chainOn.setBounds (870, 720, 120, 30);
        addButton.setBounds (getWidth() / 2 - 110, 360, 220, 36);
    }

    /** The buttons' states (the panel's timer calls it). */
    void update()
    {
        if (! isVisible())
            return;
        const bool any = channel >= 0;
        for (auto* c : getChildren())
            if (c != &closeButton && c != &addButton)
                c->setVisible (any);
        addButton.setVisible (! any);
        if (! any)
            return repaint();

        for (size_t i = 0; i < channelButtons.size(); ++i)
            channelButtons[i]->setToggleState (acidChannels[i] == channel, juce::dontSendNotification);
        const float color = panel.processor.getParameters().getParameter (RhythmicAcidProcessor::paramId (channel, paramColor))->getValue();
        sawButton.setToggleState (color < 0.5f, juce::dontSendNotification);
        squareButton.setToggleState (color >= 0.5f, juce::dontSendNotification);
        writeMode.setToggleState (! transposing, juce::dontSendNotification);
        transposeMode.setToggleState (transposing, juce::dontSendNotification);
        keysTranspose.setToggleState (panel.processor.isKeysTranspose (channel), juce::dontSendNotification);
        const auto chain = panel.processor.getChain();
        chainOn.setToggleState (chain.on && chain.channel == channel, juce::dontSendNotification);
        runButton.setButtonText (isStopped() ? "RUN" : "STOP");
        runButton.setToggleState (! isStopped(), juce::dontSendNotification);
        undoButton.setEnabled (beforeGenerate.has_value());
        repaint();
    }

    // For the panel's tests and keys: what a click on a cell, a key or a button does.
    void clickCell (int row, int button, bool right = false) { pressCell (row, button, right); }
    void pressKey (int semitone, bool down)
    {
        if (down)
            keyDown (semitone);
        else
            keyUp();
    }
    void setChainSlot (int slot, int pattern)
    {
        auto chain = panel.processor.getChain();
        auto patterns = chain.patterns;
        if (pattern < 0)
            patterns.resize ((size_t) juce::jmin ((int) patterns.size(), slot));
        else if (slot < (int) patterns.size())
            patterns[(size_t) slot] = pattern;
        else if (slot == (int) patterns.size() && slot < 8)
            patterns.push_back (pattern);
        chain.patterns = patterns;
        if (chain.channel < 0)
            chain.channel = channel;
        panel.processor.setChain (chain);
        update();
    }
    void run()
    {
        if (channel < 0)
            return;
        if (isStopped())
        {
            if (! panel.transport.clockRunning && ! panel.transport.hostPlaying)
                panel.processor.setOwnClockRunning (true);   // (nothing keeps time: the own clock starts, the line with it)
            panel.processor.followPattern (channel);
        }
        else
        {
            panel.processor.launchClip (channel, -1);
        }
        update();
    }
    void generate()
    {
        if (channel < 0)
            return;
        beforeGenerate = panel.pattern.tracks[(size_t) channel];
        auto settings = panel.processor.acidLineSettings;
        settings.steps = juce::jlimit (1, maxSteps, (int) panel.pattern.tracks[(size_t) channel].length);
        auto& state = panel.processor.getParameters();
        const int root = juce::roundToInt (state.getRawParameterValue ("scale_root")->load());
        const int scale = juce::roundToInt (state.getRawParameterValue ("scale")->load());
        const auto seed = juce::Time::getMillisecondCounter() * 2654435761u + (std::uint32_t) ++generated;
        edit ([&settings, root, scale, seed] (Track& t)
        {
            const auto speed = t.speed;
            acidLine (t, root, scale, settings, seed);
            t.speed = speed;
        });
        update();
    }
    void undoGenerate()
    {
        if (! beforeGenerate.has_value() || channel < 0)
            return;
        const auto before = *beforeGenerate;
        edit ([&before] (Track& t) { t = before; });
        beforeGenerate.reset();
        update();
    }
    void setTransposing (bool on) { transposing = on; update(); }

    void paint (juce::Graphics& g) override
    {
        paintCase (g, getLocalBounds());
        drawPanel (g, getLocalBounds().reduced (20, 0).withTrimmedBottom (4),
                   "ACID BOX  -  the acid line as the classic bassline boxes write it, in time with the clock", orange);
        paintPlate (g);
        if (channel < 0)
        {
            g.setColour (ink);
            g.setFont (font (16.0f, true));
            g.drawText ("No channel plays the acid line.", getLocalBounds().withHeight (40).withY (300), juce::Justification::centred);
            return;
        }

        const auto& track = panel.pattern.tracks[(size_t) channel];
        const int playStep = panel.processor.getChannelPattern (channel) == panel.editing && panel.transport.clockRunning
                                 ? panel.processor.getTrackStep (channel) : -1;

        // The name, the run state.
        g.setColour (ink);
        g.setFont (font (30.0f, true));
        g.drawText ("ACID BOX", 52, 50, 220, 36, juce::Justification::centredLeft);
        g.setFont (font (10.0f, true));
        g.setColour (ink.withAlpha (0.7f));
        g.drawText ("BASSLINE SEQUENCER  -  IN TIME WITH THE CLOCK", 54, 82, 260, 14, juce::Justification::centredLeft);
        drawEyeOfRa (g, { 232.0f, 52.0f, 48.0f, 32.0f }, ink.withAlpha (0.85f), 1.8f);
        g.setFont (font (10.5f, true));
        g.setColour (ink);
        g.drawText (runState(), 1046, 54, 110, 40, juce::Justification::centredLeft);

        // Knob names and the wave.
        g.setFont (font (10.5f, true));
        for (size_t i = 0; i < knobs.size(); ++i)
            g.drawText (knobs[i].getName(), knobs[i].getX() - 12, knobs[i].getBottom() + 2, knobs[i].getWidth() + 24, 16, juce::Justification::centred);
        g.drawText ("WAVEFORM", 870, 186, 90, 16, juce::Justification::centred);
        g.drawText ("PATTERN", 990, 112, 150, 20, juce::Justification::centred);
        g.setFont (font (18.0f, true));
        g.drawText (patternName (panel.editing), 1020, 140, 90, 30, juce::Justification::centred);

        // The grid's row names.
        static const char* const rowNames[] = { "STEP", "NOTE", "UP", "DOWN", "ACCENT", "SLIDE", "GATE" };
        g.setFont (font (11.0f, true));
        for (int r = 0; r < numRows; ++r)
            g.drawText (rowNames[r], 52, rowTop (r), 90, rowHeight (r), juce::Justification::centredLeft);

        for (int b = 0; b < 16; ++b)
        {
            const int index = page * 16 + b;
            const bool inside = index < track.length;
            const auto gate = gateOf (track, index);
            const auto& st = track.steps[(size_t) index];
            const auto column = (float) (gridX + b * pitch);

            // The step and its light.
            {
                const auto r = juce::Rectangle<float> (column, (float) ledY, (float) cellW, (float) rowH);
                g.setColour (index == selected ? ink : ink.withAlpha (inside ? 0.6f : 0.25f));
                g.setFont (font (10.0f, true));
                g.drawText (juce::String (index + 1), r.withTrimmedRight (20.0f).toNearestInt(), juce::Justification::centredLeft);
                const auto led = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ r.getRight() - 10.0f, r.getCentreY() });
                g.setColour (index == playStep ? juce::Colour (0xffff3b1f) : juce::Colour (0xff5a2a22));
                g.fillEllipse (led);
                if (index == playStep)
                {
                    g.setColour (juce::Colour (0x66ff3b1f));
                    g.fillEllipse (led.expanded (4.0f));
                }
            }

            // The note.
            {
                const auto r = juce::Rectangle<float> (column, (float) noteY, (float) cellW, (float) noteH);
                g.setColour (! inside ? juce::Colour (0xff8d8f8a) : gate == Gate::note ? juce::Colour (0xff1c1c1c) : juce::Colour (0xff3a3a3a));
                g.fillRoundedRectangle (r, 5.0f);
                if (index == selected)
                {
                    g.setColour (orange);
                    g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 2.0f);
                }
                if (inside)
                {
                    if (gate == Gate::note)
                    {
                        static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                        g.setColour (juce::Colour (0xfff2efe6));
                        g.setFont (font (20.0f, true));
                        g.drawText (names[st.note % 12], r.withTrimmedBottom (14.0f).toNearestInt(), juce::Justification::centred);
                        g.setFont (font (9.5f, true));
                        g.setColour (juce::Colour (0xffb9b6ad));
                        g.drawText (noteName (st.note), r.withTrimmedTop (34.0f).toNearestInt(), juce::Justification::centred);
                    }
                    else
                    {
                        g.setColour (juce::Colour (0xff9a978f));
                        if (gate == Gate::tie)
                            g.fillRect (r.getX(), r.getCentreY() - 2.0f, r.getWidth(), 4.0f);   // the note before goes on
                        else
                            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (r.getCentre()));
                    }
                }
            }

            // UP, DOWN, ACCENT, SLIDE: lit buttons; GATE: what the step is.
            const bool note = inside && gate == Gate::note;
            const bool lit[] = { note && st.note >= acidBaseNote + 12 + 1, note && st.note < acidBaseNote, note && st.hasAccent(), note && st.hasSlide() };
            const int rows[] = { rowUp, rowDown, rowAccent, rowSlide };
            for (int k = 0; k < 4; ++k)
            {
                const auto r = juce::Rectangle<float> (column, (float) rowTop (rows[k]), (float) cellW, (float) rowH).reduced (2.0f, 1.0f);
                paintKey (g, r, lit[k], inside, k == 2 ? juce::Colour (0xffff3b1f) : k == 3 ? orange : juce::Colour (0xffffc23a));
            }
            {
                const auto r = juce::Rectangle<float> (column, (float) gateY, (float) cellW, (float) rowH).reduced (2.0f, 1.0f);
                g.setColour (! inside ? juce::Colour (0xff8d8f8a) : gate == Gate::note ? juce::Colour (0xff1c1c1c)
                                      : gate == Gate::tie ? juce::Colour (0xff4a4a4a) : juce::Colour (0xffb5b7b2));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (gate == Gate::rest ? ink.withAlpha (inside ? 0.7f : 0.3f) : juce::Colour (0xfff2efe6));
                g.setFont (font (9.5f, true));
                g.drawText (gate == Gate::note ? "NOTE" : gate == Gate::tie ? "TIE" : "REST", r.toNearestInt(), juce::Justification::centred);
            }
        }

        // Under the grid: length, pages, shift, clear.
        g.setColour (ink);
        g.setFont (font (10.5f, true));
        g.drawText ("LENGTH", gridX - 98, 484, 70, 26, juce::Justification::centredLeft);
        g.setFont (font (14.0f, true));
        g.drawText (juce::String (track.length), gridX + 90, 484, 38, 26, juce::Justification::centred);
        g.setFont (font (10.5f, true));
        g.drawText ("SHIFT", gridX + 178, 484, 50, 26, juce::Justification::centredLeft);
        const int pages = juce::jmax (1, (track.length + 15) / 16);
        if (pages > 1)
        {
            g.drawText ("PAGE", gridX + 400, 484, 40, 26, juce::Justification::centredLeft);
            for (int p = 0; p < pages; ++p)
            {
                const auto r = pageBounds (p).toFloat();
                g.setColour (p == page ? ink : juce::Colour (0xffa9aba6));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (p == page ? juce::Colour (0xfff2efe6) : ink);
                g.drawText (juce::String (p + 1), r.toNearestInt(), juce::Justification::centred);
            }
        }
        g.setColour (ink.withAlpha (0.75f));
        g.setFont (font (10.0f));
        g.drawFittedText ("Click a step to choose it, drag its NOTE up or down (or the wheel), click UP, DOWN, ACCENT, SLIDE; "
                          "GATE goes NOTE, TIE, REST. Right-click: a rest.",
                          gridX + 700, 478, 300, 40, juce::Justification::centredRight, 3, 0.8f);

        paintKeyboard (g);

        // The transpose.
        {
            const int asked = panel.processor.getTranspose (channel), now = panel.processor.getTransposeNow (channel);
            g.setColour (ink);
            g.setFont (font (10.5f, true));
            g.drawText ("TRANSPOSE", keysX, 768, 80, 26, juce::Justification::centredLeft);
            g.setFont (font (15.0f, true));
            juce::String t = (asked > 0 ? "+" : "") + juce::String (asked);
            if (asked != now)
                t << "  (next bar)";
            g.drawText (t, keysX + 80, 768, 170, 26, juce::Justification::centredLeft);
        }

        // The generator and the chain.
        g.setColour (ink);
        g.setFont (font (11.0f, true));
        g.drawText ("ACID LINE GENERATOR", 560, 540, 270, 28, juce::Justification::centredLeft);
        g.setFont (font (9.5f, true));
        for (const auto& k : generator)
            g.drawText (k.getName(), k.getX() - 8, k.getBottom() + 2, k.getWidth() + 16, 14, juce::Justification::centred);
        g.setFont (font (10.0f));
        g.setColour (ink.withAlpha (0.75f));
        g.drawFittedText ("A new line in the scale of SCALE LOCK (PLAY strip), as long as the track. UNDO takes it back.",
                          560, 724, 270, 40, juce::Justification::topLeft, 3, 0.9f);

        g.setColour (ink);
        g.setFont (font (11.0f, true));
        g.drawText ("CHAIN", 870, 540, 280, 28, juce::Justification::centredLeft);
        const auto chain = panel.processor.getChain();
        const int position = chain.on && chain.channel == channel ? panel.processor.getChainPosition() : -1;
        for (int slot = 0; slot < 8; ++slot)
        {
            const auto r = chainBounds (slot).toFloat();
            const bool used = slot < (int) chain.patterns.size();
            g.setColour (slot == position ? orange : used ? juce::Colour (0xff1c1c1c) : juce::Colour (0xffb5b7b2));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (used ? juce::Colour (0xfff2efe6) : ink.withAlpha (0.5f));
            g.setFont (font (12.0f, true));
            g.drawText (used ? juce::String (patternName (chain.patterns[(size_t) slot])) : (slot == (int) chain.patterns.size() ? "+" : "-"),
                        r.toNearestInt(), juce::Justification::centred);
        }
        g.setFont (font (10.0f));
        g.setColour (ink.withAlpha (0.75f));
        g.drawFittedText ("Click a slot for a pattern, right-click to end the chain there. Each plays to its next pattern change, then the next.",
                          870, 756, 280, 44, juce::Justification::topLeft, 3, 0.9f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto pos = e.getPosition();
        dragStartNote = -1;
        if (channel < 0)
            return;
        for (int p = 0; p < 8; ++p)
            if (pageBounds (p).contains (pos) && p * 16 < panel.pattern.tracks[(size_t) channel].length)
            {
                page = p;
                return repaint();
            }
        for (int slot = 0; slot < 8; ++slot)
            if (chainBounds (slot).contains (pos))
                return chainMenu (slot, e.mods.isPopupMenu());
        if (const int key = keyAt (pos); key >= 0)
            return keyDown (key);
        if (const auto [row, button] = cellAt (pos); row >= 0)
        {
            if (row == rowNote && ! e.mods.isPopupMenu())
            {
                selected = page * 16 + button;
                const auto& st = panel.pattern.tracks[(size_t) channel].steps[(size_t) selected];
                dragStartNote = st.hasTrig() ? st.note : lastNote (selected);
                return repaint();
            }
            pressCell (row, button, e.mods.isPopupMenu());
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragStartNote < 0 || channel < 0)
            return;
        const int note = juce::jlimit (24, 96, dragStartNote - e.getDistanceFromDragStartY() / 8);
        const int index = selected;
        edit ([index, note] (Track& t)
        {
            if (t.steps[(size_t) index].hasTrig())
                t.steps[(size_t) index].note = (std::uint8_t) note;
            else
                setGate (t, index, Gate::note, note);
        });
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragStartNote = -1;
        keyUp();
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        const auto [row, button] = cellAt (e.getPosition());
        if (row != rowNote || channel < 0)
            return;
        const int index = page * 16 + button;
        selected = index;
        const int step = wheel.deltaY > 0.0f ? 1 : -1;
        edit ([index, step, this] (Track& t)
        {
            auto& s = t.steps[(size_t) index];
            if (s.hasTrig())
                s.note = (std::uint8_t) juce::jlimit (24, 96, s.note + step);
            else
                setGate (t, index, Gate::note, lastNote (index));
        });
    }

private:
    const juce::Colour orange { 0xffef7a2c }, ink { 0xff1d1d1b };

    int rowTop (int r) const noexcept
    {
        const int tops[] = { ledY, noteY, upY, downY, accentY, slideY, gateY };
        return tops[r];
    }
    int rowHeight (int r) const noexcept { return r == rowNote ? noteH : rowH; }
    juce::Rectangle<int> pageBounds (int p) const { return { gridX + 440 + p * 30, 484, 26, 26 }; }
    juce::Rectangle<int> chainBounds (int slot) const { return { 870 + (slot % 4) * 70, 574 + (slot / 4) * 44, 64, 38 }; }

    std::pair<int, int> cellAt (juce::Point<int> pos) const
    {
        for (int r = 0; r < numRows; ++r)
            if (pos.y >= rowTop (r) && pos.y < rowTop (r) + rowHeight (r))
                for (int b = 0; b < 16; ++b)
                    if (pos.x >= gridX + b * pitch && pos.x < gridX + b * pitch + cellW)
                        return { r, b };
        return { -1, -1 };
    }

    /** The notes of the keyboard: white keys along, black keys over them (semitone 0 .. 12). */
    juce::Rectangle<float> keyBounds (int semitone) const
    {
        static const int whiteOf[] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6, 7 };
        const bool black = semitone != 12 && juce::MidiMessage::isMidiNoteBlack (semitone);
        const float x = (float) keysX + (float) whiteOf[semitone] * whiteW;
        if (! black)
            return { x, (float) keysY, (float) whiteW - 3.0f, (float) keysH };
        return { x + whiteW - 16.0f, (float) keysY, 30.0f, keysH * 0.6f };
    }
    int keyAt (juce::Point<int> pos) const
    {
        for (int k = 0; k <= 12; ++k)
            if (k != 12 && juce::MidiMessage::isMidiNoteBlack (k) && keyBounds (k).contains (pos.toFloat()))
                return k;
        for (int k = 0; k <= 12; ++k)
            if ((k == 12 || ! juce::MidiMessage::isMidiNoteBlack (k)) && keyBounds (k).contains (pos.toFloat()))
                return k;
        return -1;
    }

    void keyDown (int semitone)
    {
        if (channel < 0)
            return;
        pressedKey = semitone;
        if (transposing)
        {
            panel.processor.setTranspose (channel, semitone + 12 * keyOctave);
            return update();
        }
        // WRITE: the chosen step gets the note (keeping its accent and slide) and the next one is chosen.
        const int note = acidBaseNote + 12 * keyOctave + semitone;
        const int index = selected;
        edit ([index, note] (Track& t)
        {
            if (t.steps[(size_t) index].hasTrig())
                t.steps[(size_t) index].note = (std::uint8_t) note;
            else
                setGate (t, index, Gate::note, note);
        });
        const int length = juce::jmax (1, (int) panel.pattern.tracks[(size_t) channel].length);
        selected = (selected + 1) % length;
        page = selected / 16;
        if (! panel.processor.isKeysTranspose (channel))   // (with KEY TRANSPOSE on, the note would move the line instead)
        {
            auditioned = note;
            panel.processor.playKeyNote (note, 0.8f, true, channel);
        }
        repaint();
    }

    void keyUp()
    {
        pressedKey = -1;
        if (auditioned >= 0 && channel >= 0)
            panel.processor.playKeyNote (auditioned, 0.0f, false, channel);
        auditioned = -1;
        repaint();
    }

    void pressCell (int row, int button, bool right)
    {
        if (channel < 0 || button < 0 || button > 15)
            return;
        const int index = page * 16 + button;
        selected = index;
        const int fallback = lastNote (index);
        if (right)
        {
            edit ([index] (Track& t) { setGate (t, index, Gate::rest, 0); });
            return;
        }
        switch (row)
        {
            case rowUp:
            case rowDown:
                edit ([index, row, fallback] (Track& t)
                {
                    if (! t.steps[(size_t) index].hasTrig())
                        setGate (t, index, Gate::note, fallback);
                    auto& s = t.steps[(size_t) index];
                    const bool up = s.note > acidBaseNote + 12, down = s.note < acidBaseNote;
                    int note = s.note;
                    if (row == rowUp)
                        note += up ? -12 : (down ? 24 : 12);
                    else
                        note += down ? 12 : (up ? -24 : -12);
                    s.note = (std::uint8_t) juce::jlimit (12, 108, note);
                });
                break;
            case rowAccent:
            case rowSlide:
                edit ([index, row, fallback] (Track& t)
                {
                    if (! t.steps[(size_t) index].hasTrig())
                        setGate (t, index, Gate::note, fallback);
                    auto& s = t.steps[(size_t) index];
                    const auto flag = row == rowAccent ? Step::accentFlag : Step::slideFlag;
                    s.setFlag (flag, ! (row == rowAccent ? s.hasAccent() : s.hasSlide()));
                });
                break;
            case rowGate:
                edit ([index, fallback] (Track& t)
                {
                    const auto gate = gateOf (t, index);
                    if (index >= t.length)
                        t.length = (std::uint8_t) juce::jmin (maxSteps, (index / 16 + 1) * 16);
                    if (gate == Gate::note)
                    {
                        if (! setGate (t, index, Gate::tie, 0))
                            setGate (t, index, Gate::rest, 0);
                    }
                    else if (gate == Gate::tie)
                        setGate (t, index, Gate::rest, 0);
                    else
                        setGate (t, index, Gate::note, fallback);
                });
                break;
            case rowLed:
            case rowNote:
            default:
                repaint();
                break;
        }
    }

    /** The note a new note on a step takes: the one before it in the track, else the root. */
    int lastNote (int index) const
    {
        const auto& t = panel.pattern.tracks[(size_t) juce::jmax (0, channel)];
        for (int i = index - 1; i >= 0; --i)
            if (t.steps[(size_t) i].hasTrig())
                return t.steps[(size_t) i].note;
        const int root = juce::roundToInt (panel.processor.getParameters().getRawParameterValue ("scale_root")->load());
        return acidBaseNote + ((root - acidBaseNote) % 12 + 12) % 12;
    }

    void edit (const std::function<void (Track&)>& change)
    {
        if (channel < 0)
            return;
        const int c = channel;
        panel.processor.editPattern (panel.editing, [&change, c] (Pattern& p) { change (p.tracks[(size_t) c]); });
        panel.processor.copyPattern (panel.editing, panel.pattern);
        repaint();
        panel.repaint();
    }

    void setParam (int param, float normalised)
    {
        if (channel < 0)
            return;
        if (auto* parameter = panel.processor.getParameters().getParameter (RhythmicAcidProcessor::paramId (channel, param)))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (normalised);
            parameter->endChangeGesture();
        }
        update();
    }

    void storeGenerator()
    {
        auto& g = panel.processor.acidLineSettings;
        g.density = (float) generator[0].getValue() / 100.0f;
        g.slides = (float) generator[1].getValue() / 100.0f;
        g.accents = (float) generator[2].getValue() / 100.0f;
        g.octaves = (float) generator[3].getValue() / 100.0f;
    }

    bool isStopped() const { return channel < 0 || panel.processor.getClip (channel) == clipStop; }

    juce::String runState() const
    {
        if (! panel.transport.clockRunning)
            return isStopped() ? "STOPPED" : "WAITS FOR\nTHE CLOCK";
        const int queued = panel.processor.getChannelQueued (channel), playing = panel.processor.getChannelPattern (channel);
        if (queued == clipStop)
            return "STOPS ON THE\nNEXT CHANGE";
        if (playing < 0)
            return isStopped() ? "STOPPED" : "STARTS ON THE\nNEXT CHANGE";
        return "PLAYS " + juce::String (patternName (playing));
    }

    void chainMenu (int slot, bool right)
    {
        const auto chain = panel.processor.getChain();
        if (right)
            return setChainSlot (slot, -1);
        if (slot > (int) chain.patterns.size())
            slot = (int) chain.patterns.size();   // (the chain has no gaps: the next free slot)
        juce::PopupMenu menu;
        menu.addSectionHeader ("CHAIN  -  SLOT " + juce::String (slot + 1));
        for (int i = 0; i < numPatterns; ++i)
            menu.addItem (100 + i, patternName (i), true, slot < (int) chain.patterns.size() && chain.patterns[(size_t) slot] == i);
        menu.addSeparator();
        menu.addItem (1, "End the chain here");
        juce::Component::SafePointer<AcidBoxPage> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, slot] (int result)
        {
            if (safe == nullptr || result == 0)
                return;
            safe->setChainSlot (slot, result >= 100 ? result - 100 : -1);
        });
    }

    void paintPlate (juce::Graphics& g) const
    {
        // Brushed silver, with a darker strip for the keyboard and the tools below the grid.
        const auto plate = juce::Rectangle<float> (34.0f, 40.0f, (float) getWidth() - 68.0f, (float) getHeight() - 50.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd2d4cf), 0.0f, plate.getY(), juce::Colour (0xffa3a6a0), 0.0f, plate.getBottom(), false));
        g.fillRoundedRectangle (plate, 10.0f);
        juce::Random grain (7);
        for (float y = plate.getY() + 2.0f; y < plate.getBottom() - 2.0f; y += 2.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (0.02f + 0.05f * grain.nextFloat()));
            g.drawHorizontalLine ((int) y, plate.getX() + 6.0f, plate.getRight() - 6.0f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawRoundedRectangle (plate.reduced (1.0f), 10.0f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawHorizontalLine (226, plate.getX() + 12.0f, plate.getRight() - 12.0f);
        g.drawHorizontalLine (526, plate.getX() + 12.0f, plate.getRight() - 12.0f);
        g.drawVerticalLine (540, 536.0f, plate.getBottom() - 10.0f);
        g.drawVerticalLine (850, 536.0f, plate.getBottom() - 10.0f);
    }

    void paintKey (juce::Graphics& g, juce::Rectangle<float> r, bool lit, bool inside, juce::Colour light) const
    {
        g.setColour (inside ? juce::Colour (0xff2b2b2b) : juce::Colour (0xff8d8f8a));
        g.fillRoundedRectangle (r, 4.0f);
        const auto led = juce::Rectangle<float> (r.getWidth() * 0.42f, 5.0f).withCentre (r.getCentre());
        g.setColour (lit ? light : juce::Colour (0xff4a4440));
        g.fillRoundedRectangle (led, 2.0f);
        if (lit)
        {
            g.setColour (light.withAlpha (0.35f));
            g.fillRoundedRectangle (led.expanded (3.0f), 4.0f);
        }
    }

    void paintKeyboard (juce::Graphics& g) const
    {
        g.setColour (ink);
        g.setFont (font (10.5f, true));
        g.drawText ("OCTAVE", keysX + 222, 540, 64, 28, juce::Justification::centredLeft);
        g.setFont (font (14.0f, true));
        g.drawText ((keyOctave > 0 ? "+" : "") + juce::String (keyOctave), keysX + 322, 540, 60, 28, juce::Justification::centred);
        for (int pass = 0; pass < 2; ++pass)
            for (int k = 0; k <= 12; ++k)
            {
                const bool black = k != 12 && juce::MidiMessage::isMidiNoteBlack (k);
                if (black != (pass == 1))
                    continue;
                const auto r = keyBounds (k);
                const bool down = k == pressedKey;
                g.setColour (black ? (down ? orange.darker (0.3f) : juce::Colour (0xff1c1c1c)) : (down ? orange : juce::Colour (0xfff4f1e8)));
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (juce::Colours::black.withAlpha (0.5f));
                g.drawRoundedRectangle (r, 3.0f, 1.0f);
            }
        g.setColour (ink.withAlpha (0.75f));
        g.setFont (font (10.0f));
        g.drawFittedText (transposing ? "TRANSPOSE: a key moves the whole line from the next bar (C: as written)."
                                      : "WRITE: a key gives the chosen step its note and moves to the next step.",
                          keysX, keysY + keysH + 4, 420, 28, juce::Justification::topLeft, 2, 0.9f);
    }

    RhythmicAcidPanel& panel;
    int channel = -1, page = 0, selected = 0, keyOctave = 0, pressedKey = -1, auditioned = -1, dragStartNote = -1, generated = 0;
    bool transposing = false;
    std::vector<int> acidChannels;
    std::vector<std::unique_ptr<juce::TextButton>> channelButtons;
    std::array<juce::Slider, 8> knobs;
    std::array<std::unique_ptr<SliderAttachment>, 8> attachments;
    std::array<juce::Slider, 4> generator;
    juce::TextButton sawButton { "SAW" }, squareButton { "SQUARE" }, runButton { "RUN" }, soloButton { "S" };
    juce::TextButton patternDown { "<" }, patternUp { ">" }, lengthDown { "-" }, lengthUp { "+" }, shiftLeft { "<" }, shiftRight { ">" },
                     clearButton { "CLEAR" }, octaveDown { "-" }, octaveUp { "+" }, resetTranspose { "RESET" },
                     generateButton { "GENERATE" }, undoButton { "UNDO" }, writeMode { "WRITE" }, transposeMode { "TRANSPOSE" },
                     keysTranspose { "KEY TRANSPOSE" }, chainOn { "CHAIN ON" }, closeButton { "CLOSE" }, addButton { "PUT AN ACID ON A CHANNEL" };
    std::unique_ptr<ButtonAttachment> soloAttachment;
    std::optional<Track> beforeGenerate;
};

//==============================================================================
/** AUDIO: how cleanly it sounds (ECO / HIGH / ULTRA), the output (limiter, ceiling, headroom, master), the
    sound card (in the standalone app; a DAW chooses its own) and how hard the computer works. */
class RhythmicAcidPanel::AudioPage : public juce::Component
{
public:
    explicit AudioPage (RhythmicAcidPanel& p) : panel (p)
    {
        auto& state = panel.processor.getParameters();
        for (int q = 0; q < groovebox::numQualities; ++q)
        {
            auto& b = qualityButtons[(size_t) q];
            b.setButtonText (juce::String (groovebox::qualityName (q)).toUpperCase());
            styleButton (b, q == groovebox::qualityUltra ? gold : lime);
            b.setClickingTogglesState (false);
            b.onClick = [this, q] { setChoice ("quality", q); };
            addAndMakeVisible (b);
        }
        for (size_t i = 0; i < RhythmicAcidProcessor::ceilings.size(); ++i)
        {
            auto& b = ceilingButtons[i];
            b.setButtonText (juce::String (RhythmicAcidProcessor::ceilings[i], 1) + " dB");
            styleButton (b, cyan);
            b.setClickingTogglesState (false);
            b.onClick = [this, i] { setChoice ("ceiling", (int) i); };
            addAndMakeVisible (b);
        }
        styleButton (limiterButton, lime);
        limiterAttachment = std::make_unique<ButtonAttachment> (state, "limiter", limiterButton);
        addAndMakeVisible (limiterButton);

        master.setSliderStyle (juce::Slider::LinearHorizontal);
        master.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
        master.setColour (juce::Slider::trackColourId, lime.withAlpha (0.75f));
        master.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff2b2b2b));
        master.setColour (juce::Slider::thumbColourId, text);
        master.setColour (juce::Slider::textBoxTextColourId, text);
        master.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        master.setWantsKeyboardFocus (false);
        masterAttachment = std::make_unique<SliderAttachment> (state, "master", master);
        if (auto* parameter = state.getParameter ("master"))
            master.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
        panel.controlParameters[&master] = "master";
        addAndMakeVisible (master);

        styleButton (muteInputButton, pink);
        muteInputButton.setTooltip ("Keeps the sound card's input (your guitar, a microphone) out: on, unless you listen on headphones");
        addChildComponent (muteInputButton);
        styleButton (closeButton, text, false);
        closeButton.onClick = [this] { panel.showView (0); };
        addAndMakeVisible (closeButton);
        viewport.setScrollBarsShown (true, false);
        addChildComponent (viewport);
    }

    /** The standalone app's sound card settings, made the first time the page shows. */
    void prepareDevices()
    {
        if (selector != nullptr || ! panel.processor.standaloneDevices)
            return;
        auto* devices = panel.processor.standaloneDevices();
        if (devices == nullptr)
            return;
        selector = std::make_unique<juce::AudioDeviceSelectorComponent> (*devices, 0, panel.processor.getTotalNumInputChannels(),
                                                                         2, panel.processor.getTotalNumOutputChannels(),
                                                                         true, panel.processor.producesMidi(), true, false);
        selector->setSize (deviceArea().getWidth() - 20, 560);
        viewport.setViewedComponent (selector.get(), false);
        viewport.setVisible (true);
        if (panel.processor.standaloneMuteInput)
            if (auto* mute = panel.processor.standaloneMuteInput())
            {
                muteInputButton.getToggleStateValue().referTo (*mute);
                muteInputButton.setVisible (true);
            }
        resized();
    }

    bool hasDevices() const noexcept { return selector != nullptr; }

    juce::Rectangle<int> qualityArea() const { return { 40, 44, 540, 270 }; }
    juce::Rectangle<int> outputArea() const  { return { 600, 44, 560, 270 }; }
    juce::Rectangle<int> deviceArea() const  { return { 40, 330, 700, 490 }; }
    juce::Rectangle<int> nowArea() const     { return { 760, 330, 400, 490 }; }
    juce::Rectangle<float> meterBounds() const { return { 620.0f, 160.0f, 520.0f, 16.0f }; }

    void resized() override
    {
        closeButton.setBounds (getWidth() - 120, 8, 90, 22);
        for (int q = 0; q < groovebox::numQualities; ++q)
            qualityButtons[(size_t) q].setBounds (60 + q * 172, 84, 160, 44);
        limiterButton.setBounds (620, 84, 110, 30);
        for (size_t i = 0; i < ceilingButtons.size(); ++i)
            ceilingButtons[i].setBounds (836 + (int) i * 80, 84, 74, 30);
        master.setBounds (700, 236, 440, 26);
        const auto d = deviceArea();
        viewport.setBounds (d.getX() + 16, d.getY() + 40, d.getWidth() - 32, d.getHeight() - 96);
        if (selector != nullptr)
            selector->setSize (viewport.getWidth() - viewport.getScrollBarThickness() - 4, std::max (560, selector->getHeight()));
        muteInputButton.setBounds (d.getX() + 16, d.getBottom() - 44, 170, 28);
    }

    /** The meters and numbers (the panel's timer calls it). */
    void update()
    {
        const float peak = panel.processor.takeOutputPeak(), gain = panel.processor.takeLimiterGain();
        const float cpuPeakNow = panel.processor.takeCpuPeak();
        if (! isVisible())
            return;
        meter = std::max (peak, meter * 0.89f);
        if (peak >= peakHold || --peakHoldFor <= 0)
        {
            peakHold = peak;
            peakHoldFor = 60;
        }
        const float reduction = gain < 1.0f ? -juce::Decibels::gainToDecibels (gain) : 0.0f;
        if (reduction >= limiting || --limitingFor <= 0)
        {
            limiting = reduction;
            limitingFor = 60;
        }
        cpu = panel.processor.getCpuLoad();
        cpuPeak = std::max (cpuPeakNow, cpuPeak * 0.97f);

        auto& state = panel.processor.getParameters();
        const int quality = juce::roundToInt (state.getRawParameterValue ("quality")->load());
        const int ceiling = juce::roundToInt (state.getRawParameterValue ("ceiling")->load());
        for (int q = 0; q < groovebox::numQualities; ++q)
            qualityButtons[(size_t) q].setToggleState (q == quality, juce::dontSendNotification);
        for (size_t i = 0; i < ceilingButtons.size(); ++i)
            ceilingButtons[i].setToggleState ((int) i == ceiling, juce::dontSendNotification);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        paintCase (g, getLocalBounds());
        drawPanel (g, getLocalBounds().reduced (20, 0).withTrimmedBottom (4),
                   "AUDIO  -  how cleanly it sounds, how loud it leaves, the sound card and how hard the computer works", lime);
        auto& state = panel.processor.getParameters();
        const int quality = juce::roundToInt (state.getRawParameterValue ("quality")->load());

        // QUALITY
        drawPanel (g, qualityArea(), "QUALITY  -  oversampling: what distorts is worked out at a higher rate, so no harsh overtones fold back", gold);
        static const char* const about[groovebox::numQualities] = {
            "The acid filter at the plain rate. The lightest for the computer: for an old laptop or many plugins.",
            "The acid filter at twice the rate: the sound as it always was. The best choice most of the time.",
            "The acid line at four times the rate; the hard kick, the grit bass and every DRIVE at twice. The cleanest highs." };
        for (int q = 0; q < groovebox::numQualities; ++q)
        {
            g.setColour (q == quality ? text : dim);
            g.setFont (font (10.5f));
            g.drawFittedText (about[q], 60 + q * 172, 136, 160, 64, juce::Justification::topLeft, 4, 0.9f);
        }
        g.setColour (dim);
        g.setFont (font (10.5f));
        g.drawFittedText ("Acid filter: 1x / 2x / 4x.   DRIVE, hard kick, grit bass: 1x / 1x / 2x.   The distortion insert: always 4x.\n"
                          "Changes take effect at once and are saved with the project. ULTRA costs about a third more CPU.",
                          60, 214, 500, 40, juce::Justification::topLeft, 3, 0.9f);

        // OUTPUT
        drawPanel (g, outputArea(), "OUTPUT  -  the limiter keeps the main mix under its ceiling", cyan);
        label (g, "CEILING", 760, 91, 70);
        const auto m = meterBounds();
        const auto xOf = [&m] (float gainValue)
        {
            const float db = gainValue > 0.0f ? juce::Decibels::gainToDecibels (gainValue, -48.0f) : -48.0f;
            return m.getX() + m.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
        };
        g.setColour (juce::Colour (0xff2b2b2b));
        g.fillRoundedRectangle (m, 3.0f);
        g.setGradientFill (juce::ColourGradient (lime, m.getX(), 0.0f, juce::Colour (0xffe2b85a), xOf (0.5f), 0.0f, false));
        g.fillRect (m.withRight (xOf (meter)));
        const float ceilingDb = RhythmicAcidProcessor::ceilings[(size_t) juce::jlimit (0, (int) RhythmicAcidProcessor::ceilings.size() - 1,
                                                                                       juce::roundToInt (state.getRawParameterValue ("ceiling")->load()))];
        g.setColour (pink);
        g.fillRect (xOf (juce::Decibels::decibelsToGain (ceilingDb)) - 1.0f, m.getY() - 4.0f, 2.0f, m.getHeight() + 8.0f);
        if (peakHold > 0.0f)
        {
            g.setColour (text);
            g.fillRect (xOf (peakHold) - 1.0f, m.getY(), 2.0f, m.getHeight());
        }
        g.setFont (font (8.5f));
        g.setColour (dim);
        for (const float db : { -48.0f, -36.0f, -24.0f, -12.0f, -6.0f, 0.0f })
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (xOf (juce::Decibels::decibelsToGain (db)) - 15.0f, m.getBottom() + 3.0f, 30.0f, 10.0f),
                        juce::Justification::centred);

        const float peakDb = peakHold > 0.0f ? juce::Decibels::gainToDecibels (peakHold, -100.0f) : -100.0f;
        g.setFont (font (12.0f, true));
        g.setColour (text);
        g.drawText ("PEAK " + (peakDb <= -99.0f ? juce::String ("-") : juce::String (peakDb, 1) + " dB")
                        + "     HEADROOM " + (peakDb <= -99.0f ? juce::String ("-") : juce::String (-peakDb, 1) + " dB")
                        + "     LIMITING " + juce::String (limiting, 1) + " dB",
                    620, 128, 520, 20, juce::Justification::centredLeft);
        label (g, "MASTER", 620, 238, 70);
        g.setFont (font (10.5f));
        g.setColour (limiting > 1.0f ? pink : dim);
        const juce::String advice = state.getRawParameterValue ("limiter")->load() < 0.5f
                                        ? "The limiter is off: keep the peaks under 0 dB yourself."
                                    : limiting > 1.0f ? "The limiter is pushing " + juce::String (limiting, 1) + " dB down: lower MASTER for a cleaner, more open sound."
                                    : peakDb > -99.0f && peakDb < -18.0f ? "Quiet: there is room to raise MASTER."
                                    : "A good level. -1 dB is safer for streaming and MP3, which can go over a little.";
        g.drawFittedText (advice, 620, 272, 520, 30, juce::Justification::topLeft, 2, 0.9f);

        // THE SOUND CARD
        const auto d = deviceArea();
        drawPanel (g, d, "SOUND CARD", cyan);
        if (selector == nullptr)
        {
            g.setColour (text);
            g.setFont (font (13.0f, true));
            g.drawText ("In a DAW the DAW chooses the sound card, the sample rate and the buffer:", d.getX() + 20, d.getY() + 48, d.getWidth() - 40, 20,
                        juce::Justification::centredLeft);
            g.setColour (dim);
            g.setFont (font (12.0f));
            g.drawFittedText ("Ableton Live:  Settings > Audio (Sample Rate, Buffer Size)\n"
                              "Logic Pro:  Settings > Audio > Devices (I/O Buffer Size)\n"
                              "REAPER:  Options > Settings > Audio > Device\n"
                              "Bitwig, Cubase, FL Studio:  their Audio settings\n\n"
                              "In the standalone app these settings are right here.",
                              d.getX() + 20, d.getY() + 80, d.getWidth() - 40, 140, juce::Justification::topLeft, 7, 1.0f);
        }
        else
        {
            g.setColour (dim);
            g.setFont (font (10.5f));
            g.drawFittedText ("Keep the input muted unless you listen on headphones (a microphone by the speakers howls).",
                              d.getX() + 200, d.getBottom() - 46, d.getWidth() - 216, 32, juce::Justification::centredLeft, 2, 0.9f);
        }

        // NOW
        const auto n = nowArea();
        drawPanel (g, n, "NOW", lime);
        const double rate = deviceRate() > 0.0 ? deviceRate() : panel.processor.getSampleRateNow();
        const int block = deviceBuffer() > 0 ? deviceBuffer() : panel.processor.getBlockSize();
        const int extra = deviceLatency();
        const double latencyMs = rate > 0.0 ? 1000.0 * (block + extra) / rate : 0.0;
        const std::pair<juce::String, juce::String> rows[] = {
            { "SAMPLE RATE", rate > 0.0 ? juce::String (juce::roundToInt (rate)) + " Hz" : juce::String ("-") },
            { "BUFFER", block > 0 ? juce::String (block) + " samples  (" + juce::String (rate > 0.0 ? 1000.0 * block / rate : 0.0, 1) + " ms)" : juce::String ("-") },
            { selector != nullptr ? "OUT LATENCY" : "BLOCK LATENCY", rate > 0.0 && block > 0 ? juce::String (latencyMs, 1) + " ms" : juce::String ("-") },
            { "CPU", juce::String (100.0f * cpu, 1) + " %   (peak " + juce::String (juce::roundToInt (100.0f * cpuPeak)) + " %)" },
            { "QUALITY", juce::String (groovebox::qualityName (quality)).toUpperCase() },
            { "RUNS IN", selector != nullptr ? juce::String ("the standalone app") : juce::String (juce::PluginHostType().getHostDescription()) } };
        int y = n.getY() + 44;
        for (const auto& [name, value] : rows)
        {
            g.setColour (dim);
            g.setFont (font (10.5f, true));
            g.drawText (name, n.getX() + 20, y, 120, 26, juce::Justification::centredLeft);
            g.setColour (name == "CPU" && cpuPeak > 0.7f ? pink : text);
            g.setFont (font (15.0f, true));
            g.drawFittedText (value, n.getX() + 140, y, n.getWidth() - 160, 26, juce::Justification::centredLeft, 1, 0.7f);
            y += 34;
        }
        g.setColour (dim);
        g.setFont (font (10.5f));
        g.drawFittedText ("CPU is the share of each buffer's time the groovebox takes. Crackles? Raise the buffer to 256 or 512, "
                          "or choose ECO. For playing live, 128 at 48 kHz (under 3 ms) feels instant.",
                          n.getX() + 20, y + 10, n.getWidth() - 40, 80, juce::Justification::topLeft, 5, 0.9f);
    }

private:
    void setChoice (const juce::String& id, int index)
    {
        if (auto* parameter = panel.processor.getParameters().getParameter (id))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->convertTo0to1 ((float) index));
            parameter->endChangeGesture();
        }
        update();
    }

    juce::AudioIODevice* device() const
    {
        if (selector == nullptr || ! panel.processor.standaloneDevices)
            return nullptr;
        auto* devices = panel.processor.standaloneDevices();
        return devices != nullptr ? devices->getCurrentAudioDevice() : nullptr;
    }
    double deviceRate() const   { auto* d = device(); return d != nullptr ? d->getCurrentSampleRate() : 0.0; }
    int deviceBuffer() const    { auto* d = device(); return d != nullptr ? d->getCurrentBufferSizeSamples() : 0; }
    int deviceLatency() const   { auto* d = device(); return d != nullptr ? d->getOutputLatencyInSamples() : 0; }

    RhythmicAcidPanel& panel;
    std::array<juce::TextButton, groovebox::numQualities> qualityButtons;
    std::array<juce::TextButton, RhythmicAcidProcessor::ceilings.size()> ceilingButtons;
    juce::TextButton limiterButton { "LIMITER" }, muteInputButton { "MUTE INPUT" }, closeButton { "CLOSE" };
    juce::Slider master;
    std::unique_ptr<ButtonAttachment> limiterAttachment;
    std::unique_ptr<SliderAttachment> masterAttachment;
    juce::Viewport viewport;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    float meter = 0.0f, peakHold = 0.0f, limiting = 0.0f, cpu = 0.0f, cpuPeak = 0.0f;
    int peakHoldFor = 0, limitingFor = 0;
};

RhythmicAcidPanel::RhythmicAcidPanel (RhythmicAcidProcessor& p)
    : processor (p)
{
    setLookAndFeel (&look);
    hostName = juce::PluginHostType().getHostDescription();
    wrapperName = juce::AudioProcessor::getWrapperTypeDescription (p.wrapperType);

    // The transport: PLAY (the own clock), REC (into the playing pattern), LOOP (the audio looper)
    styleButton (playButton, lime);
    styleButton (midiOutButton, cyan);
    styleButton (recButton, pink, false);
    styleButton (loopButton, cyan, false);
    playButton.onClick = [this] { processor.setOwnClockRunning (playButton.getToggleState()); };
    midiOutButton.onClick = [this] { processor.setMidiOutTest (midiOutButton.getToggleState()); };
    recButton.onClick = [this] { processor.setRecording (! processor.isRecording()); refresh(); };
    for (auto* b : { &playButton, &recButton, &loopButton })
        addAndMakeVisible (*b);

    for (int c = 0; c < maxChannels; ++c)
    {
        auto& ch = channels[(size_t) c];
        styleButton (ch.own, colourOfRole (roleOf (c)));
        styleButton (ch.mute, juce::Colour (0xffe2b85a));
        styleButton (ch.solo, cyan);
        ch.ownAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::outputId (c), ch.own);
        ch.muteAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::muteId (c), ch.mute);
        ch.soloAttachment = std::make_unique<ButtonAttachment> (processor.getParameters(), RhythmicAcidProcessor::soloId (c), ch.solo);
        addAndMakeVisible (ch.solo);
        ch.lastCount = processor.getTriggerCount (c);
        addChildComponent (ch.own);   // (shown in SOUND > FX for the selected channel)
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

    // One channel's steps, or all twelve as rows; and the track turned a step earlier or later.
    styleButton (allTracksButton, cyan);
    allTracksButton.setClickingTogglesState (false);
    allTracksButton.setTooltip ("Show every channel's steps as rows (and back to one channel)");
    allTracksButton.onClick = [this] { showAllTracks (! allTracks); };
    addAndMakeVisible (allTracksButton);
    for (auto* b : { &shiftLeftButton, &shiftRightButton })
    {
        styleButton (*b, text, false);
        addAndMakeVisible (*b);
    }
    shiftLeftButton.setTooltip ("Move the selected channel's steps one step earlier (the first comes round to the end)");
    shiftRightButton.setTooltip ("Move the selected channel's steps one step later (the last comes round to the start)");
    shiftLeftButton.onClick = [this] { shiftTrack (-1); };
    shiftRightButton.onClick = [this] { shiftTrack (1); };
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
        addChildComponent (*s);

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
            float value = defaultValue (k, instrumentOf (channel));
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
        knob.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff2b2b2b));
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
        knob.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff2b2b2b));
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
    quantizeKnob.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff2b2b2b));
    quantizeKnob.setColour (juce::Slider::thumbColourId, text);
    quantizeKnob.setColour (juce::Slider::textBoxTextColourId, text);
    quantizeKnob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    quantizeAttachment = std::make_unique<SliderAttachment> (state, "quantize", quantizeKnob);
    styleButton (recordButton2, pink, false);
    recordButton2.onClick = [this] { processor.setRecording (! processor.isRecording()); refresh(); };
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
    for (int c = 0; c < maxChannels; ++c)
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
    styleButton (funnyTab, juce::Colour (0xffe2b85a));
    funnyTab.setRadioGroupId (17);
    funnyTab.onClick = [this] { showBottom (3); };
    addAndMakeVisible (funnyTab);
    const std::pair<juce::TextButton*, const char*> funnyButtons[] = { { &funnyButton, "funny" }, { &keyFollowButton, "funny_key" },
                                                                       { &echoButton, "funny_echo" }, { &tempoLockButton, "tempo_lock" },
                                                                       { &chordsButton, "funny_chords" }, { &buildButton, "funny_build" } };
    for (const auto& [button, id] : funnyButtons)
    {
        styleButton (*button, juce::Colour (0xffe2b85a));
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
        slider.setColour (juce::Slider::trackColourId, juce::Colour (0xffe2b85a).withAlpha (0.6f));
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

    // The middle: SOUND (four pages of knobs), STEP, TRACK
    {
        juce::TextButton* tabs[] = { &soundTab, &stepTab, &trackTab };
        for (int i = 0; i < 3; ++i)
        {
            styleButton (*tabs[i], i == 0 ? lime : (i == 1 ? pink : cyan));
            tabs[i]->setRadioGroupId (23);
            tabs[i]->onClick = [this, i] { showMiddle (i); };
            addAndMakeVisible (*tabs[i]);
        }
        static constexpr const char* names[] = { "SYNTH", "FILTER", "LFO", "FX" };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = soundPageButtons[(size_t) i];
            b.setButtonText (names[i]);
            styleButton (b, text);
            b.setRadioGroupId (29);
            b.onClick = [this, i] { showMiddle (0, i); };
            addChildComponent (b);
        }
    }

    // Looping and the timing help
    {
        styleButton (loopTab, cyan);
        loopTab.setRadioGroupId (17);
        loopTab.onClick = [this] { showBottom (7); };
        addAndMakeVisible (loopTab);

        // The loop and stop switches work like a pedal's: pressed and let go (hold, double press).
        const auto momentary = [this] (juce::TextButton& b, RhythmicAcidProcessor::LoopSwitch down, RhythmicAcidProcessor::LoopSwitch up)
        {
            styleButton (b, cyan, false);
            b.onStateChange = [this, &b, down, up]
            {
                const bool isDown = b.isDown();
                if (isDown == b.getToggleState())
                    return;
                b.setToggleState (isDown, juce::dontSendNotification);
                processor.sendLoopSwitch (isDown ? down : up);
            };
        };
        using Switch = RhythmicAcidProcessor::LoopSwitch;
        loopButton.onClick = [this] { pressLoop(); };
        momentary (loopMain, Switch::down, Switch::up);
        momentary (loopStop, Switch::stopDown, Switch::stopUp);
        for (auto* b : { &loopUndo, &loopClear, &loopToSampler, &undoRecButton })
            styleButton (*b, text, false);
        loopUndo.onClick = [this] { processor.sendLoopSwitch (RhythmicAcidProcessor::LoopSwitch::undo); };
        loopClear.onClick = [this] { processor.sendLoopSwitch (RhythmicAcidProcessor::LoopSwitch::clear); flash ("LOOP CLEARED"); };
        loopToSampler.onClick = [this] { processor.loopToSampler (loopMessage); flash (loopMessage.toUpperCase()); };
        undoRecButton.onClick = [this] { flash (processor.undoRecording() ? "UNDO" : "NOTHING TO UNDO"); refresh(); };

        static constexpr const char* repeatNames[] = { "REPEAT BEAT", "REPEAT 1/2", "REPEAT BAR" };
        for (int i = 0; i < 3; ++i)
        {
            auto& b = repeatButtons[(size_t) i];
            b.setButtonText (repeatNames[i]);
            styleButton (b, pink, false);
            b.setColour (juce::TextButton::buttonOnColourId, pink.withAlpha (0.45f));
            b.onStateChange = [this, &b, i]
            {
                const bool isDown = b.isDown();
                if (isDown == b.getToggleState())
                    return;
                b.setToggleState (isDown, juce::dontSendNotification);
                if (auto* param = processor.getParameters().getParameter ("repeat"))
                    param->setValueNotifyingHost (param->convertTo0to1 (isDown ? (float) (i + 1) : 0.0f));
            };
            controlParameters[&b] = "repeat";
        }

        styleButton (timingHelpButton, pink);
        loopButtonAttachments.push_back (std::make_unique<ButtonAttachment> (state, "timing_help", timingHelpButton));
        controlParameters[&timingHelpButton] = "timing_help";
        styleSlider (timingWindowSlider, 5.0, 80.0, 1.0, nullptr);
        timingWindowSlider.setTextBoxStyle (juce::Slider::TextBoxRight, true, 50, 20);
        timingWindowSlider.setColour (juce::Slider::trackColourId, pink.withAlpha (0.6f));
        loopSliderAttachments.push_back (std::make_unique<SliderAttachment> (state, "timing_window", timingWindowSlider));
        controlParameters[&timingWindowSlider] = "timing_window";

        loopLevelKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        loopLevelKnob.setTextBoxStyle (juce::Slider::TextBoxBelow, true, 64, 16);
        loopLevelKnob.setWantsKeyboardFocus (false);
        loopLevelKnob.setColour (juce::Slider::rotarySliderFillColourId, cyan);
        loopLevelKnob.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff2b2b2b));
        loopLevelKnob.setColour (juce::Slider::textBoxTextColourId, text);
        loopLevelKnob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        loopSliderAttachments.push_back (std::make_unique<SliderAttachment> (state, "loop_level", loopLevelKnob));
        controlParameters[&loopLevelKnob] = "loop_level";
        for (const auto& [box, id] : { std::pair<juce::ComboBox*, const char*> { &loopSourceBox, "loop_source" }, { &loopLengthBox, "loop_length" } })
        {
            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (id)))
                box->addItemList (choice->choices, 1);
            box->setWantsKeyboardFocus (false);
            loopBoxAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, id, *box));
            controlParameters[box] = id;
        }
        for (juce::Component* c : { (juce::Component*) &loopMain, (juce::Component*) &loopStop, (juce::Component*) &loopUndo,
                                    (juce::Component*) &loopClear, (juce::Component*) &loopToSampler, (juce::Component*) &loopSourceBox,
                                    (juce::Component*) &loopLengthBox, (juce::Component*) &loopLevelKnob, (juce::Component*) &repeatButtons[0],
                                    (juce::Component*) &repeatButtons[1], (juce::Component*) &repeatButtons[2], (juce::Component*) &undoRecButton,
                                    (juce::Component*) &timingHelpButton, (juce::Component*) &timingWindowSlider })
            addChildComponent (*c);
    }

    // STYLE: a genre's sounds, and a starter pattern
    styleButton (styleMenuButton, lime, false);
    styleMenuButton.onClick = [this] { showStyleMenu(); };
    addAndMakeVisible (styleMenuButton);

    styleButton (loopReplacesButton, cyan);
    loopReplacesAttachment = std::make_unique<ButtonAttachment> (state, "loop_replaces", loopReplacesButton);
    controlParameters[&loopReplacesButton] = "loop_replaces";
    addChildComponent (loopReplacesButton);
    for (int i = 0; i < 3; ++i)
    {
        const int steps = 16 << i;
        allLengths[i].setButtonText (juce::String (steps));
        styleButton (allLengths[i], cyan, false);
        allLengths[i].onClick = [this, steps]
        {
            processor.setAllLengths (editing, steps);
            flash ("EVERY TRACK: " + juce::String (steps) + " STEPS");
            refresh();
        };
        addChildComponent (allLengths[i]);
    }

    // The middle's step and track controls start hidden (SOUND shows first).
    for (juce::Component* c : { (juce::Component*) &trigButton, (juce::Component*) &accentButton, (juce::Component*) &slideButton,
                                (juce::Component*) &noteSlider, (juce::Component*) &velocitySlider, (juce::Component*) &lengthSlider,
                                (juce::Component*) &probabilitySlider, (juce::Component*) &microSlider, (juce::Component*) &retrigSlider,
                                (juce::Component*) &rateSlider, (juce::Component*) &conditionBox, (juce::Component*) &lengthDown,
                                (juce::Component*) &lengthUp, (juce::Component*) &speedDown, (juce::Component*) &speedUp,
                                (juce::Component*) &euclidButton })
        c->setVisible (false);
    for (auto& row : lockRows)
    {
        row.param.setVisible (false);
        row.slider.setVisible (false);
    }
    suns[0].centre = { 50.0f, 30.0f };
    suns[1].centre = { 1150.0f, 30.0f };
    suns[1].time = 7.3f;   // (the two flicker differently)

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
    for (int c = 0; c < maxChannels; ++c)
    {
        auto& b = outsideButtons[(size_t) c];
        b.setButtonText (nameOf (c));
        styleButton (b, colourOf (c));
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
    mixerPage = std::make_unique<MixerPage> (*this);
    sessionPage = std::make_unique<SessionPage> (*this);
    arrangePage = std::make_unique<ArrangePage> (*this);
    audioPage = std::make_unique<AudioPage> (*this);
    acidBoxPage = std::make_unique<AcidBoxPage> (*this);
    addChildComponent (*overlay);
    addChildComponent (*mixerPage);
    addChildComponent (*sessionPage);
    addChildComponent (*arrangePage);
    addChildComponent (*audioPage);
    addChildComponent (*acidBoxPage);
    addChildComponent (*keyPage);
    {
        juce::TextButton* viewButtons[] = { &mixerButton, &sessionButton, &arrangeButton, &audioButton, &acidBoxButton };
        audioButton.setTooltip ("Quality, the output's level and limiter, the sound card and the CPU");
        acidBoxButton.setTooltip ("The acid line as the classic bassline boxes write it: notes, accents, slides, ties, in time");
        for (int v = 0; v < 5; ++v)
        {
            styleButton (*viewButtons[v], lime);
            viewButtons[v]->setClickingTogglesState (false);
            viewButtons[v]->onClick = [this, v] { showView (view == v + 1 ? 0 : v + 1); };
            addAndMakeVisible (*viewButtons[v]);
        }
    }

    showBottom (2);
    showMiddle (0, 0);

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
juce::Rectangle<int> RhythmicAcidPanel::tileBounds (int c) const    { return { 32 + c * 95, 276, 89, 50 }; }
juce::Rectangle<int> RhythmicAcidPanel::instrumentArrowBounds (int c) const
{
    const auto tile = tileBounds (c);
    return { tile.getX() + 2, tile.getY() + 24, 20, 24 };
}
juce::Rectangle<int> RhythmicAcidPanel::patternBounds (int i) const { return { 814 + (i % 4) * 90, 92 + (i / 4) * 37, 84, 31 }; }
juce::Rectangle<int> RhythmicAcidPanel::stepBounds (int b) const    { return { 32 + juce::roundToInt (b * 70.5), 374, 66, 78 }; }
juce::Rectangle<int> RhythmicAcidPanel::pageBounds (int p) const    { return { 704 + p * 34, 347, 30, 22 }; }
juce::Rectangle<int> RhythmicAcidPanel::knobBounds (int slot) const { return { 40 + slot * 142, 572, 116, 116 }; }

namespace
{
/** The SOUND pages: which settings each shows (-1: an empty place). */
constexpr int soundPages[4][8] = {
    { paramTune, paramDecay, paramAttack, paramColor, paramShape, paramAccent, paramGlide, paramModel },
    { paramCutoff, paramResonance, paramFilterType, paramEnvMod, paramDrive, paramLevel, paramPan, -1 },
    { paramLfo1Rate, paramLfo1Depth, paramLfo1Target, paramLfo2Rate, paramLfo2Depth, paramLfo2Target, -1, -1 },
    { paramDelaySend, paramReverbSend, paramDuck, paramInsert, paramInsertMix, -1, -1, -1 }
};
}

void RhythmicAcidPanel::resized()
{
    // The transport
    playButton.setBounds (34, 90, 82, 46);
    recButton.setBounds (122, 90, 82, 46);
    loopButton.setBounds (210, 90, 82, 46);

    for (int c = 0; c < maxChannels; ++c)
    {
        const auto tile = tileBounds (c);
        channels[(size_t) c].solo.setBounds (tile.getRight() - 46, tile.getY() + 25, 20, 20);
        channels[(size_t) c].mute.setBounds (tile.getRight() - 24, tile.getY() + 25, 20, 20);
    }

    // The sequencer's own row
    randomButton.setBounds (986, 347, 86, 22);
    clearButton.setBounds (1078, 347, 86, 22);
    allTracksButton.setBounds (470, 347, 84, 22);
    shiftLeftButton.setBounds (604, 347, 26, 22);
    shiftRightButton.setBounds (632, 347, 26, 22);

    layoutMiddle();

    // The strip
    {
        juce::TextButton* tabs[] = { &playTab, &loopTab, &performTab, &songTab, &samplerTab, &mixTab, &funnyTab, &externalTab };
        for (int i = 0; i < 8; ++i)
            tabs[i]->setBounds (572 + i * 76, 775, 70, 20);
    }
    midiOutBox.setBounds (100, 812, 120, 24);
    thruButton.setBounds (230, 812, 92, 24);
    clockOutButton.setBounds (328, 812, 96, 24);
    clockInButton.setBounds (430, 812, 90, 24);
    cvChannelBox.setBounds (100, 850, 120, 24);
    cvScaleBox.setBounds (230, 850, 150, 24);
    for (int c = 0; c < maxChannels; ++c)
        outsideButtons[(size_t) c].setBounds (560 + (c % 6) * 100, (c < 6 ? 812 : 846), 94, 24);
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
    funnyButton.setBounds (36, 804, 96, 26);
    keyFollowButton.setBounds (138, 804, 100, 26);
    echoButton.setBounds (244, 804, 64, 26);
    chordsButton.setBounds (314, 804, 74, 26);
    buildButton.setBounds (394, 804, 64, 26);
    tempoLockButton.setBounds (464, 804, 104, 26);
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

    // PLAY: the keyboard, then recording and the timing help
    keyboard->setBounds (36, 800, 560, 80);
    octaveDown.setBounds (610, 800, 50, 26);
    octaveUp.setBounds (664, 800, 50, 26);
    recordButton2.setBounds (724, 800, 60, 26);
    undoRecButton.setBounds (788, 800, 60, 26);
    quantizeKnob.setBounds (930, 800, 234, 26);
    scaleLockButton.setBounds (610, 852, 96, 26);
    rootBox.setBounds (710, 852, 54, 26);
    scaleBox.setBounds (768, 852, 150, 26);
    timingHelpButton.setBounds (928, 852, 106, 26);
    timingWindowSlider.setBounds (1038, 852, 126, 26);

    // LOOP
    loopMain.setBounds (36, 800, 104, 76);
    loopStop.setBounds (146, 800, 80, 35);
    loopUndo.setBounds (146, 841, 80, 35);
    loopClear.setBounds (232, 800, 96, 35);
    loopToSampler.setBounds (232, 841, 96, 35);
    loopSourceBox.setBounds (404, 800, 100, 26);
    loopLengthBox.setBounds (404, 846, 100, 26);
    loopLevelKnob.setBounds (512, 794, 64, 74);
    loopReplacesButton.setBounds (590, 852, 160, 24);
    for (int i = 0; i < 3; ++i)
        repeatButtons[(size_t) i].setBounds (820 + i * 117, 800, 110, 76);

    // The header
    styleMenuButton.setBounds (704, 18, 102, 24);
    saveButton.setBounds (812, 18, 60, 24);
    openButton.setBounds (876, 18, 60, 24);
    keyMapButton.setBounds (940, 18, 80, 24);
    fullMapButton.setBounds (1024, 18, 80, 24);
    overlay->setBounds (getLocalBounds());
    keyPage->setBounds (getLocalBounds());
    for (auto* viewPage : { (juce::Component*) mixerPage.get(), (juce::Component*) sessionPage.get(), (juce::Component*) arrangePage.get(),
                            (juce::Component*) audioPage.get(), (juce::Component*) acidBoxPage.get() })
        viewPage->setBounds (0, 60, getWidth(), getHeight() - 60);
    mixerButton.setBounds (366, 18, 58, 24);
    sessionButton.setBounds (428, 18, 66, 24);
    arrangeButton.setBounds (498, 18, 70, 24);
    acidBoxButton.setBounds (572, 18, 72, 24);
    audioButton.setBounds (648, 18, 52, 24);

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

void RhythmicAcidPanel::layoutMiddle()
{
    soundTab.setBounds (36, 516, 76, 22);
    stepTab.setBounds (116, 516, 76, 22);
    trackTab.setBounds (196, 516, 76, 22);
    for (int i = 0; i < 4; ++i)
        soundPageButtons[(size_t) i].setBounds (824 + i * 86, 516, 80, 22);

    // SOUND: up to eight big knobs (the page's settings, see soundPages)
    for (int k = 0; k < numParams; ++k)
        soundKnobs[(size_t) k].setBounds (-200, -200, 10, 10);
    for (int slot = 0; slot < 8; ++slot)
        if (const int k = soundPages[soundPage][slot]; k >= 0)
            soundKnobs[(size_t) k].setBounds (knobBounds (slot));
    for (int c = 0; c < maxChannels; ++c)
        channels[(size_t) c].own.setBounds (knobBounds (5).getX() + 6, 604, 120, 30);

    // STEP
    trigButton.setBounds (40, 556, 120, 30);
    accentButton.setBounds (40, 592, 120, 30);
    slideButton.setBounds (40, 628, 120, 30);
    conditionBox.setBounds (40, 690, 160, 24);
    {
        int y = 556;
        for (auto* sl : { &noteSlider, &velocitySlider, &lengthSlider, &probabilitySlider })
        {
            sl->setBounds (320, y, 250, 26);
            y += 36;
        }
        y = 556;
        for (auto* sl : { &microSlider, &retrigSlider, &rateSlider })
        {
            sl->setBounds (680, y, 210, 26);
            y += 36;
        }
    }
    for (int slot = 0; slot < maxLocks; ++slot)
    {
        lockRows[(size_t) slot].param.setBounds (912, 562 + slot * 36, 112, 24);
        lockRows[(size_t) slot].slider.setBounds (1028, 562 + slot * 36, 136, 26);
    }

    // TRACK
    lengthDown.setBounds (120, 556, 30, 26);
    lengthUp.setBounds (198, 556, 30, 26);
    speedDown.setBounds (330, 556, 30, 26);
    speedUp.setBounds (408, 556, 30, 26);
    swingSlider.setBounds (120, 606, 318, 26);
    pulsesSlider.setBounds (590, 556, 220, 26);
    stepsSlider.setBounds (590, 592, 220, 26);
    rotationSlider.setBounds (590, 628, 220, 26);
    euclidButton.setBounds (830, 556, 120, 98);
    for (int i = 0; i < 3; ++i)
        allLengths[i].setBounds (150 + i * 66, 650, 60, 26);
}

void RhythmicAcidPanel::attachSound()
{
    if (attachedChannel == channel && attachedRole == instrumentOf (channel))
        return;
    attachedChannel = channel;
    attachedRole = instrumentOf (channel);
    for (int k = 0; k < numParams; ++k)
    {
        soundAttachments[(size_t) k].reset();
        soundAttachments[(size_t) k] = std::make_unique<SliderAttachment> (processor.getParameters(), RhythmicAcidProcessor::paramId (channel, k),
                                                                           soundKnobs[(size_t) k]);
        soundKnobs[(size_t) k].setColour (juce::Slider::rotarySliderFillColourId, colourOf (channel));
        controlParameters[&soundKnobs[(size_t) k]] = RhythmicAcidProcessor::paramId (channel, k);
        if (auto* parameter = processor.getParameters().getParameter (RhythmicAcidProcessor::paramId (channel, k)))   // double-click: back to the instrument's default
            soundKnobs[(size_t) k].setDoubleClickReturnValue (true, parameter->convertFrom0to1 (defaultValue (k, attachedRole)));
    }
    // The models are named by the instrument (the host's names are the channel's first instrument's).
    auto& model = soundKnobs[(size_t) paramModel];
    model.textFromValueFunction = [role = attachedRole] (double v) { return juce::String (modelName (role, juce::roundToInt (v))); };
    model.updateText();
    showMiddle (midTab);
}

void RhythmicAcidPanel::showMiddle (int tab, int newSoundPage)
{
    midTab = juce::jlimit (0, 2, tab);
    if (newSoundPage >= 0)
        soundPage = juce::jlimit (0, 3, newSoundPage);
    layoutMiddle();

    // ALL TRACKS covers the middle panel: nothing of it is shown then.
    const bool sound = midTab == 0 && ! allTracks, step = midTab == 1 && ! allTracks, trackShown = midTab == 2 && ! allTracks;
    for (auto* tabButton : { &soundTab, &stepTab, &trackTab })
        tabButton->setVisible (! allTracks);
    soundTab.setToggleState (midTab == 0, juce::dontSendNotification);
    stepTab.setToggleState (midTab == 1, juce::dontSendNotification);
    trackTab.setToggleState (midTab == 2, juce::dontSendNotification);
    for (int i = 0; i < 4; ++i)
    {
        soundPageButtons[(size_t) i].setVisible (sound);
        soundPageButtons[(size_t) i].setToggleState (i == soundPage, juce::dontSendNotification);
    }

    const auto role = instrumentOf (channel);
    const bool hasModel = hasModels (role), empty = role == Role::reserved;
    for (int k = 0; k < numParams; ++k)
    {
        bool onPage = false;
        for (int slot = 0; slot < 8; ++slot)
            onPage = onPage || soundPages[soundPage][slot] == k;
        soundKnobs[(size_t) k].setVisible (sound && onPage && ! empty && (k != paramModel || hasModel));
    }
    for (int c = 0; c < maxChannels; ++c)
        channels[(size_t) c].own.setVisible (sound && soundPage == 3 && c == channel && ! empty);

    for (juce::Component* c : { (juce::Component*) &trigButton, (juce::Component*) &accentButton, (juce::Component*) &slideButton,
                                (juce::Component*) &noteSlider, (juce::Component*) &velocitySlider, (juce::Component*) &lengthSlider,
                                (juce::Component*) &probabilitySlider, (juce::Component*) &microSlider, (juce::Component*) &retrigSlider,
                                (juce::Component*) &rateSlider, (juce::Component*) &conditionBox })
        c->setVisible (step);
    for (auto& row : lockRows)
    {
        row.param.setVisible (step);
        row.slider.setVisible (step);
    }
    for (juce::Component* c : { (juce::Component*) &lengthDown, (juce::Component*) &lengthUp, (juce::Component*) &speedDown,
                                (juce::Component*) &speedUp, (juce::Component*) &swingSlider, (juce::Component*) &pulsesSlider,
                                (juce::Component*) &stepsSlider, (juce::Component*) &rotationSlider, (juce::Component*) &euclidButton,
                                (juce::Component*) &allLengths[0], (juce::Component*) &allLengths[1], (juce::Component*) &allLengths[2] })
        c->setVisible (trackShown);
    repaint();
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
Role RhythmicAcidPanel::instrumentOf (int c) const noexcept
{
    return processor.getInstrument (c);
}

juce::String RhythmicAcidPanel::nameOf (int c) const
{
    const auto role = instrumentOf (c);
    const juce::String name (instrumentName (role));
    if (role == Role::reserved)
        return name;
    int number = 0, count = 0;
    for (int other = 0; other < maxChannels; ++other)
        if (instrumentOf (other) == role)
        {
            ++count;
            number += other <= c ? 1 : 0;
        }
    return count > 1 ? name + " " + juce::String (number) : name;
}

juce::Colour RhythmicAcidPanel::colourOf (int c) const noexcept
{
    return colourOfRole (instrumentOf (c));
}

void RhythmicAcidPanel::showInstrumentMenu (int c)
{
    const auto current = instrumentOf (c);
    juce::PopupMenu menu;
    menu.addSectionHeader (current == Role::reserved ? "CHANNEL " + juce::String (c + 1) + "  -  ADD AN INSTRUMENT"
                                                     : "CHANNEL " + juce::String (c + 1) + "  -  " + nameOf (c));
    for (int r = 0; r < numRoles - 1; ++r)
        menu.addItem (1 + r, instrumentName ((Role) r), true, current == (Role) r);
    menu.addSeparator();
    menu.addItem (100, "Empty this channel", current != Role::reserved);
    menu.addItem (101, "Assign a computer key (selects it)", current != Role::reserved);
    juce::Component::SafePointer<RhythmicAcidPanel> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (tileBounds (c))),
                        [safe, c] (int result)
    {
        if (safe == nullptr || result <= 0)
            return;
        if (result == 101)
            return safe->learnKey ({ KeyAction::select, c }, "select " + safe->nameOf (c));
        safe->chooseInstrument (c, result == 100 ? Role::reserved : (Role) (result - 1));
    });
}

void RhythmicAcidPanel::chooseInstrument (int c, Role role)
{
    c = juce::jlimit (0, maxChannels - 1, c);
    processor.setInstrument (c, role);
    updateInstruments();
    selectChannel (c);
    flash (role == Role::reserved ? "CHANNEL " + juce::String (c + 1) + " EMPTY" : nameOf (c) + " ON CHANNEL " + juce::String (c + 1));
}

void RhythmicAcidPanel::updateInstruments()
{
    shownRoles = processor.getInstruments();
    for (int c = 0; c < maxChannels; ++c)
    {
        const bool empty = shownRoles[(size_t) c] == Role::reserved;
        auto& ch = channels[(size_t) c];
        ch.solo.setVisible (! empty);
        ch.mute.setVisible (! empty);
        styleButton (ch.own, colourOf (c));
        outsideButtons[(size_t) c].setButtonText (nameOf (c));
        styleButton (outsideButtons[(size_t) c], colourOf (c));
    }
    attachSound();   // (again, when the selected channel's instrument changed: names, models and defaults)
    repaint();
}

void RhythmicAcidPanel::selectChannel (int index)
{
    channel = juce::jlimit (0, maxChannels - 1, index);
    page = juce::jlimit (0, 7, selectedStep / 16);
    attachSound();
    updateInspector();
    repaint();
}

int RhythmicAcidPanel::lastNoteOfTrack() const
{
    return lastNoteOfTrack (channel, selectedStep);
}

int RhythmicAcidPanel::lastNoteOfTrack (int c, int around) const
{
    const auto& track = pattern.tracks[(size_t) c];
    for (int k = 0; k < maxSteps; ++k)
    {
        const auto& s = track.steps[(size_t) ((around - k + maxSteps) % maxSteps)];
        if (s.hasTrig())
            return s.note;
    }
    return defaultNote (instrumentOf (c));
}

//==============================================================================
// The sequencer's gestures

std::pair<int, int> RhythmicAcidPanel::stepAt (juce::Point<int> pos) const
{
    for (int b = 0; b < 16; ++b)
    {
        if (! allTracks && stepBounds (b).contains (pos))
            return { channel, b };
        if (allTracks)
            for (int c = 0; c < maxChannels; ++c)
                if (rowStepBounds (c, b).contains (pos))
                    return { c, b };
    }
    return { -1, -1 };
}

bool RhythmicAcidPanel::stepIsOn (int c, int index) const
{
    return index >= 0 && index < maxSteps && pattern.tracks[(size_t) c].steps[(size_t) index].hasTrig();
}

void RhythmicAcidPanel::setStepOn (int c, int index, bool on)
{
    if (index < 0 || index >= maxSteps || stepIsOn (c, index) == on || instrumentOf (c) == Role::reserved)
        return;
    const int note = lastNoteOfTrack (c, index);
    processor.editPattern (editing, [c, index, on, note] (Pattern& p)
    {
        auto& t = p.tracks[(size_t) c];
        if (on && index >= t.length)
            t.length = (std::uint8_t) juce::jmin (maxSteps, (index / 16 + 1) * 16);
        auto& s = t.steps[(size_t) index];
        s.setFlag (Step::trigFlag, on);
        if (on)
            s.note = (std::uint8_t) note;
    });
    processor.copyPattern (editing, pattern);
}

void RhythmicAcidPanel::moveStep (int c, int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= maxSteps || to >= maxSteps)
        return;
    processor.editPattern (editing, [c, from, to] (Pattern& p)
    {
        auto& t = p.tracks[(size_t) c];
        if (to >= t.length)
            t.length = (std::uint8_t) juce::jmin (maxSteps, (to / 16 + 1) * 16);
        t.steps[(size_t) to] = t.steps[(size_t) from];   // its note, velocity, locks and all
        t.steps[(size_t) from] = Step {};
    });
    processor.copyPattern (editing, pattern);
}

void RhythmicAcidPanel::pressStep (int c, int button, const juce::ModifierKeys& mods)
{
    const int index = page * 16 + button;
    if (index >= maxSteps || instrumentOf (c) == Role::reserved)
        return;
    if (mods.isAltDown())
    {
        selectedStep = index;
        if (c != channel)
            selectChannel (c);
        return showStepMenu (button);
    }
    selectedStep = index;
    if (c != channel)
        selectChannel (c);   // (ALL TRACKS: the row you work on becomes the selected channel)
    if (mods.isShiftDown())
    {
        showAllTracks (false);
        clickStep (button, true);
        showMiddle (1);
        return;
    }

    const bool on = stepIsOn (c, index);
    if (mods.isPopupMenu())
    {
        stepGesture = { StepGesture::erase, c, index, -1 };   // right button: clear, and clear what you drag over
        setStepOn (c, index, false);
    }
    else if (! on)
    {
        stepGesture = { StepGesture::paint, c, index, -1 };   // set, and set what you drag over
        setStepOn (c, index, true);
    }
    else
    {
        stepGesture = { StepGesture::pressedOn, c, index, -1 };   // a click clears it; a drag moves it
    }
    updateInspector();
    repaint();
}

void RhythmicAcidPanel::dragStep (juce::Point<int> pos)
{
    const auto [c, button] = stepAt (pos);
    if (c < 0 || stepGesture.mode == StepGesture::none)
        return;
    const int index = page * 16 + button;
    switch (stepGesture.mode)
    {
        case StepGesture::paint:
            if (allTracks || c == stepGesture.channel)
                setStepOn (c, index, true);
            break;
        case StepGesture::erase:
            if (allTracks || c == stepGesture.channel)
                setStepOn (c, index, false);
            break;
        case StepGesture::pressedOn:
        case StepGesture::move:
            if (c == stepGesture.channel)
            {
                if (index != stepGesture.origin)
                    stepGesture.mode = StepGesture::move;
                stepGesture.target = index != stepGesture.origin ? index : -1;
            }
            break;
        case StepGesture::none:
        default:
            break;
    }
    repaint();
}

void RhythmicAcidPanel::releaseStep()
{
    const auto g = stepGesture;
    stepGesture = {};
    if (g.mode == StepGesture::pressedOn)
        setStepOn (g.channel, g.origin, false);
    else if (g.mode == StepGesture::move && g.target >= 0)
    {
        moveStep (g.channel, g.origin, g.target);
        selectedStep = g.target;
    }
    updateInspector();
    repaint();
}

void RhythmicAcidPanel::dragOverSteps (int c, int fromButton, int toButton, bool rightButton)
{
    const auto centre = [this, c] (int b) { return (allTracks ? rowStepBounds (c, b) : stepBounds (b)).getCentre(); };
    pressStep (allTracks ? c : channel, fromButton, rightButton ? juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier) : juce::ModifierKeys());
    const int direction = toButton >= fromButton ? 1 : -1;
    for (int b = fromButton; b != toButton + direction; b += direction)
        dragStep (centre (b));
    releaseStep();
}

void RhythmicAcidPanel::shiftTrack (int direction)
{
    editTrack ([direction] (Track& t)
    {
        const int length = juce::jlimit (1, maxSteps, (int) t.length);
        auto first = t.steps.begin(), last = t.steps.begin() + length;
        if (direction > 0)
            std::rotate (first, last - 1, last);   // one step later; the last comes round to the start
        else
            std::rotate (first, first + 1, last);
    });
    flash (direction > 0 ? "TRACK SHIFTED ONE STEP LATER" : "TRACK SHIFTED ONE STEP EARLIER");
}

void RhythmicAcidPanel::showAllTracks (bool all)
{
    if (all == allTracks)
        return;
    allTracks = all;
    allTracksButton.setToggleState (all, juce::dontSendNotification);
    showMiddle (midTab);
    repaint();
}

void RhythmicAcidPanel::showStepMenu (int b)
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("STEP " + juce::String (page * 16 + b + 1));
    menu.addItem (1, "Edit it in STEP");
    menu.addItem (2, "Assign a computer key (sets or clears this step of the page shown)");
    juce::Component::SafePointer<RhythmicAcidPanel> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, b] (int result)
    {
        if (safe == nullptr)
            return;
        if (result == 1)
        {
            safe->showAllTracks (false);
            safe->clickStep (b, true);
            safe->showMiddle (1);
        }
        if (result == 2)
            safe->learnKey ({ KeyAction::step, b }, "step " + juce::String (b + 1));
    });
}

void RhythmicAcidPanel::editTempo()
{
    // Type the tempo in (the own clock's; a DAW sets its own).
    tempoEditor = std::make_unique<juce::TextEditor>();
    auto& editor = *tempoEditor;
    editor.setBounds (bpmBounds().withHeight (34));
    editor.setFont (font (22.0f, true));
    editor.setJustification (juce::Justification::centredLeft);
    editor.setInputRestrictions (6, "0123456789.");
    editor.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff070707));
    editor.setColour (juce::TextEditor::textColourId, text);
    editor.setColour (juce::TextEditor::outlineColourId, lime);
    editor.setText (juce::String (processor.getParameters().getRawParameterValue ("tempo")->load(), 1), false);
    editor.selectAll();
    auto finished = std::make_shared<bool> (false);   // (Return or Esc, then the focus goes: only the first counts)
    const auto done = [this, finished] (bool apply)
    {
        if (tempoEditor == nullptr || *finished)
            return;
        *finished = true;
        if (apply)
            if (auto* p = processor.getParameters().getParameter ("tempo"))
                p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (40.0f, 240.0f, tempoEditor->getText().getFloatValue())));
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RhythmicAcidPanel> (this)]
        {
            if (safe != nullptr)
                safe->tempoEditor.reset();
        });
    };
    editor.onReturnKey = [done] { done (true); };
    editor.onEscapeKey = [done] { done (false); };
    editor.onFocusLost = [done] { done (true); };
    addAndMakeVisible (editor);
    editor.grabKeyboardFocus();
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

    // The tempo on the screen: drag it up or down (double-click to type it); a DAW sets its own.
    if (bpmBounds().contains (pos) && ! e.mods.isPopupMenu())
    {
        if (transport.hostTempo || transport.midiClock)
            flash (transport.midiClock ? "THE MIDI CLOCK SETS THE TEMPO" : "THE DAW SETS THE TEMPO: CHANGE IT THERE");
        else
        {
            draggingTempo = true;
            tempoAtPress = processor.getParameters().getRawParameterValue ("tempo")->load();
        }
        return;
    }

    // The LED screen: a click moves to the next mode, a right-click lists them.
    if (ledBounds().contains (pos))
    {
        if (e.mods.isPopupMenu())
            showScreenMenu();
        else
            setScreenMode ((processor.getScreenMode() + 1) % groovebox::LedScene::numModes);
        return;
    }

    for (int c = 0; c < maxChannels; ++c)
        if (tileBounds (c).contains (pos))
        {
            // An empty tile, a tile's arrow or a right-click: the instrument menu. Else: edit the channel.
            if (instrumentOf (c) == Role::reserved || e.mods.isPopupMenu() || instrumentArrowBounds (c).contains (pos))
            {
                if (instrumentOf (c) != Role::reserved)
                    selectChannel (c);
                return showInstrumentMenu (c);
            }
            return selectChannel (c);
        }

    for (int i = 0; i < numPatterns; ++i)
        if (patternBounds (i).contains (pos))
        {
            if (! e.mods.isPopupMenu())
                return processor.launchScene (i);   // (every channel plays it, also after SESSION stopped them)
            juce::PopupMenu menu;
            menu.addSectionHeader (patternName (i));
            menu.addItem (1, "Assign a computer key");
            juce::Component::SafePointer<RhythmicAcidPanel> safe (this);
            menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, i] (int result)
            {
                if (safe != nullptr && result == 1)
                    safe->learnKey ({ KeyAction::pattern, i }, "pattern " + juce::String (patternName (i)));
            });
            return;
        }

    // The steps: click or drag to set, drag a set step to move it, right-click or right-drag to clear,
    // shift-click to edit one in STEP, alt-click for its menu. In ALL TRACKS a channel's name selects it.
    if (const auto [stepChannel, b] = stepAt (pos); stepChannel >= 0)
        return pressStep (stepChannel, b, e.mods);
    if (allTracks)
        for (int c = 0; c < maxChannels; ++c)
            if (rowNameBounds (c).contains (pos))
            {
                if (instrumentOf (c) != Role::reserved)
                    selectChannel (c);
                return;
            }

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

    if (processor.getInstruments() != shownRoles)
        updateInstruments();
    if (mixerPage != nullptr)
        mixerPage->update();
    if (sessionPage != nullptr)
        sessionPage->update();
    if (arrangePage != nullptr)
        arrangePage->update();
    if (audioPage != nullptr)
        audioPage->update();
    if (acidBoxPage != nullptr)
        acidBoxPage->update();
    for (int c = 0; c < maxChannels; ++c)
    {
        auto& ch = channels[(size_t) c];
        const auto count = processor.getTriggerCount (c);
        ch.light = count != ch.lastCount ? 1.0f : ch.light * 0.8f;
        ch.lastCount = count;
    }

    playButton.setToggleState (processor.getOwnClockRunning(), juce::dontSendNotification);
    midiOutButton.setToggleState (processor.getMidiOutTest(), juce::dontSendNotification);
    const bool recording = processor.isRecording();
    recButton.setColour (juce::TextButton::buttonColourId, recording ? pink.withAlpha (0.35f) : juce::Colour (0xff1f1f1f));
    recordButton2.setColour (juce::TextButton::buttonColourId, recording ? pink.withAlpha (0.35f) : juce::Colour (0xff1f1f1f));
    recButton.setButtonText (recording ? "REC ON" : "REC");
    styleMenuButton.setButtonText (processor.getStyle() >= 0 ? juce::String (styleName (processor.getStyle())) : juce::String ("STYLE"));
    undoRecButton.setEnabled (processor.canUndoRecording());

    loopStatus = processor.getLoopStatus();
    timing = processor.getTimingReport();
    {
        using State = looper::State;
        const auto state = loopStatus.state;
        const juce::String word = state == State::Armed ? "LOOP WAIT" : state == State::Recording ? "LOOP REC" : state == State::Playing ? "LOOP PLAY"
                                : state == State::Overdubbing ? "LOOP DUB" : state == State::Stopped ? "LOOP STOP" : "LOOP";
        const bool busy = state == State::Recording || state == State::Overdubbing;
        // The transport's LOOP says what a click does next; the strip's is the full loop switch.
        loopButton.setButtonText (state == State::Playing || state == State::Overdubbing ? "STOP LOOP" : state == State::Stopped ? "PLAY LOOP" : word);
        loopMain.setButtonText (word);
        for (auto* b : { &loopButton, &loopMain })
        {
            b->setColour (juce::TextButton::buttonColourId, busy ? pink.withAlpha (0.35f) : state == State::Playing ? cyan.withAlpha (0.25f)
                                                                                         : juce::Colour (0xff1f1f1f));
        }
    }
    updateSuns();
    updateLed();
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
        keyboard->update();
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
    bottomTab = juce::jlimit (0, 7, tab);
    const bool loopShown = bottomTab == 7;
    loopTab.setToggleState (loopShown, juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) &loopMain, (juce::Component*) &loopStop, (juce::Component*) &loopUndo,
                                (juce::Component*) &loopClear, (juce::Component*) &loopToSampler, (juce::Component*) &loopSourceBox,
                                (juce::Component*) &loopLengthBox, (juce::Component*) &loopLevelKnob, (juce::Component*) &repeatButtons[0],
                                (juce::Component*) &repeatButtons[1], (juce::Component*) &repeatButtons[2], (juce::Component*) &loopReplacesButton })
        c->setVisible (loopShown);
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
                                (juce::Component*) &tempoLockButton, (juce::Component*) &chordsButton, (juce::Component*) &buildButton,
                                (juce::Component*) &funnySliders[0], (juce::Component*) &funnySliders[1],
                                (juce::Component*) &funnySliders[2] })
        c->setVisible (funny);
    samplerTab.setToggleState (sampler, juce::dontSendNotification);
    mixTab.setToggleState (mix, juce::dontSendNotification);
    playTab.setToggleState (play, juce::dontSendNotification);
    for (juce::Component* c : { (juce::Component*) keyboard.get(), (juce::Component*) &octaveDown, (juce::Component*) &octaveUp,
                                (juce::Component*) &recordButton2, (juce::Component*) &quantizeKnob, (juce::Component*) &scaleLockButton,
                                (juce::Component*) &rootBox, (juce::Component*) &scaleBox, (juce::Component*) &undoRecButton,
                                (juce::Component*) &timingHelpButton, (juce::Component*) &timingWindowSlider })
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
    drawPanel (g, { 20, 770, 1160, 120 }, "MIX  -  each channel's sends are in SOUND > FX", lime);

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
    const auto title = "PLAY  -  " + nameOf (channel) + " from " + noteName (noteFor (channel, 0));
    drawPanel (g, { 20, 770, 1160, 120 }, title, pink);
    if (const auto why = silentReason (channel); why.isNotEmpty())
    {
        // Playing a channel that cannot be heard: say why, and what brings it back.
        const juce::String fix = why == "LEVEL OFF" ? "raise its fader in the MIXER (or choose a style again)"
                               : why == "MUTED" ? "click its M"
                               : why == "NOT IN SOLO" ? "another channel is in solo: click its S"
                               : "it plays your outside gear (EXT)";
        g.setColour (pink);
        g.setFont (font (11.0f, true));
        const float x = 54.0f + juce::GlyphArrangement::getStringWidth (font (11.0f, true), title) + 14.0f;
        g.drawText (why + ": " + fix, juce::Rectangle<float> (x, 780.0f, 566.0f - x, 18.0f), juce::Justification::centredLeft, true);
    }
    label (g, "QUANTIZE", 858, 801, 70);

    // What recording does now, and what the quantizer has learned of your timing.
    g.setFont (font (10.0f, true));
    if (processor.isRecording())
    {
        g.setColour (transport.clockRunning ? pink : pink.withAlpha (0.5f));
        g.drawText (transport.clockRunning ? "RECORDING INTO " + juce::String (patternName (editing)) + " AS IT LOOPS" : juce::String ("REC WAITS FOR THE CLOCK"),
                    610, 830, 310, 16, juce::Justification::centredLeft);
    }
    const int learned = processor.getLearnedNotes();
    const double ms = processor.getLearnedTiming() * 0.25 * 60000.0 / std::max (20.0, transport.bpm);
    g.setColour (dim);
    g.drawText (learned == 0 ? juce::String ("SYNC learns your timing as you record")
                             : "SYNC: you record " + juce::String (std::abs (ms), 0) + " ms " + (ms >= 0.0 ? "late" : "early") + ", taken off",
                928, 830, 236, 16, juce::Justification::centredLeft);
}

void RhythmicAcidPanel::paintFunny (juce::Graphics& g)
{
    const auto yellow = juce::Colour (0xffe2b85a);
    drawPanel (g, { 20, 770, 1160, 120 }, "FUNNY MODE  -  answers the sidechain input", yellow);
    static constexpr const char* names[] = { "HITS", "ENERGY", "SPACE" };
    for (size_t i = 0; i < funnySliders.size(); ++i)
        label (g, names[i], funnySliders[i].getX() - 48, 852, 46);

    // What it hears.
    const int x = 580;
    label (g, "HEARING", x, 799, 60);
    g.setColour (juce::Colour (0xff0e0e0e));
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
        if (state.getRawParameterValue ("funny_chords")->load() > 0.5f)
        {
            const int followed = listening.chordFollowed;
            doing.add (followed < 0 ? juce::String ("CHORDS: listening for a chord")
                                    : "CHORDS: bass and pad on " + juce::String (pitchNames[followed % 12]) + (followed >= 12 ? " minor" : " major"));
        }
        if (state.getRawParameterValue ("funny_build")->load() > 0.5f)
        {
            static constexpr const char* tiers[] = { "CALM", "GROOVE", "PEAK" };
            doing.add ("BUILD: " + juce::String (tiers[juce::jlimit (0, 2, listening.tier)]) + (listening.rising ? "  (building up)" : "")
                       + "  energy " + juce::String (juce::roundToInt (100.0f * listening.energy)) + " / usual "
                       + juce::String (juce::roundToInt (100.0f * listening.usualEnergy)));
        }
    }
    if (state.getRawParameterValue ("tempo_lock")->load() > 0.5f)
        doing.add (transport.hostPlaying ? juce::String ("LOCK: the host's clock leads (in Live, try Tempo Follower)")
                                         : (listening.tempo > 0.0 ? "LOCK: own clock at " + juce::String (listening.tempo, 1) + " BPM" : juce::String ("LOCK: listening for a tempo")));
    g.setColour (on ? yellow : dim);
    g.setFont (font (10.0f, true));
    int y = 824;
    for (const auto& line : doing)
    {
        g.drawFittedText (line, x + 284, y, 312, 13, juce::Justification::centredLeft, 1, 0.8f);
        y += 13;
    }
}

void RhythmicAcidPanel::setParameter (const juce::String& id, float normalised)
{
    if (auto* p = processor.getParameters().getParameter (id))
        p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalised));
}

void RhythmicAcidPanel::paintPerform (juce::Graphics& g)
{
    drawPanel (g, { 20, 770, 1160, 120 }, "PERFORM  -  hold the buttons, drag the pad", pink);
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

    // The host checks: who runs the plugin, and what reaches it.
    const bool knownHost = hostName.isNotEmpty() && hostName != "Unknown";
    const auto rate = transport.sampleRate > 0.0 ? juce::String (juce::roundToInt (transport.sampleRate)) + " Hz" : juce::String ("not running");
    const juce::String midiText = midi.lastNote >= 0 ? noteName (midi.lastNote) + " (" + juce::String (midi.received) + ")" : juce::String ("-");
    g.drawText ((knownHost ? hostName + "  -  " : juce::String()) + wrapperName + "  -  " + rate + "  -  block " + juce::String (transport.blockSize)
                    + "  -  sidechain " + (processor.isSidechainEnabled() ? "on" : "off") + "  -  MIDI in " + midiText + ", out " + juce::String (midi.sent)
                    + "  -  " + processor.lastKey,
                560, 874, 604, 12, juce::Justification::centredLeft);
}

void RhythmicAcidPanel::paintSong (juce::Graphics& g)
{
    const int playing = processor.getSongEntry();
    double bars = 0.0;
    processor.readBank ([&bars] (const groovebox::Bank& b) { bars = b.songBeats() / 4.0; });
    drawPanel (g, { 20, 770, 1160, 120 }, "SONG  -  ADD the pattern you edit, click an entry", pink);
    for (int i = 0; i < std::min (songLength, 15); ++i)
    {
        const auto r = songBounds (i).toFloat();
        g.setColour (i == playing ? pink.withAlpha (0.35f) : juce::Colour (0xff1f1f1f));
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
                    if (const auto k = keyboard->keyBounds (action.value); ! k.isEmpty())
                    {
                        const auto r = getLocalArea (keyboard.get(), k.toNearestInt());
                        on (juce::Rectangle<int> (r.getCentreX() - 12, r.getY() + (Keyboard::isBlack (action.value) ? 4 : r.getHeight() - 30), 24, 16), name, juce::Colours::white);
                    }
                break;
            case KeyAction::pad:
            {
                const auto tile = tileBounds (juce::jlimit (0, maxChannels - 1, action.value));
                on ({ tile.getRight() - 30, tile.getY() + 4, 26, 16 }, name, juce::Colours::white);
                break;
            }
            case KeyAction::select:
            {
                const auto tile = tileBounds (juce::jlimit (0, maxChannels - 1, action.value));
                on ({ tile.getRight() - 58, tile.getY() + 4, 26, 16 }, name, juce::Colour (0xffd6d1c6));
                break;
            }
            case KeyAction::play:
                onComponent (const_cast<juce::TextButton&> (playButton), name, juce::Colours::white);
                break;
            case KeyAction::record:
                onComponent (const_cast<juce::TextButton&> (recButton), name, juce::Colours::white);
                break;
            case KeyAction::loop:
                onComponent (const_cast<juce::TextButton&> (loopButton), name, juce::Colours::white);
                break;
            case KeyAction::undo:
                if (! onComponent (const_cast<juce::TextButton&> (undoRecButton), name, juce::Colours::white))
                    elsewhere.add (name + " UNDO");
                break;
            case KeyAction::repeat:
                if (! onComponent (const_cast<juce::TextButton&> (repeatButtons[(size_t) juce::jlimit (0, 2, action.value - 1)]), name, juce::Colours::white))
                    elsewhere.add (name + " " + action.describe());
                break;
            case KeyAction::pattern:
            {
                const auto r = patternBounds (juce::jlimit (0, numPatterns - 1, action.value));
                on ({ r.getRight() - 28, r.getY() - 8, 26, 16 }, name, juce::Colours::white);
                break;
            }
            case KeyAction::step:
            {
                const int b = juce::jlimit (0, 15, action.value);
                const auto r = allTracks ? rowStepBounds (channel, b) : stepBounds (b);
                on ({ r.getCentreX() - 13, r.getBottom() - 20, 26, 16 }, name, juce::Colours::white);
                break;
            }
            case KeyAction::parameter:
            {
                bool shown = false;
                for (const auto& [component, id] : controlParameters)
                    if (id == action.target && ! shown)
                        shown = onComponent (*component, name, juce::Colours::white);
                if (! shown)
                    if (auto* param = processor.getParameters().getParameter (action.target))
                        elsewhere.add (name + " " + param->getName (20).toUpperCase());
                break;
            }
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
        on ({ 20, 152, 1160, 18 }, "ALSO:  " + elsewhere.joinIntoString ("   "), juce::Colour (0xffd6d1c6));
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
    menu.addSeparator();
    menu.addItem (4, "Assign a computer key");
    juce::String key;
    for (const auto& [name, action] : processor.keyMap.all())
        if (action.type == KeyAction::parameter && action.target == id)
            key = name;
    if (key.isNotEmpty())
        menu.addItem (5, "Forget key " + key.toUpperCase());

    juce::Component::SafePointer<RhythmicAcidPanel> safe (this);
    const auto name = parameter != nullptr ? parameter->getName (40) : id;
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe, id, key, name] (int result)
    {
        if (safe == nullptr)
            return;
        if (result == 1) safe->processor.startMidiLearn (id);
        if (result == 2) safe->processor.forgetMidi (id);
        if (result == 3) safe->processor.cancelMidiLearn();
        if (result == 4) safe->learnKey ({ KeyAction::parameter, 0, id }, name);
        if (result == 5) safe->processor.keyMap.set (key, {});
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

void RhythmicAcidPanel::showView (int newView)
{
    if (mixerPage == nullptr || sessionPage == nullptr || arrangePage == nullptr || audioPage == nullptr || acidBoxPage == nullptr)
        return;
    view = juce::jlimit (0, 5, newView);
    if (view == 4)
        audioPage->prepareDevices();
    juce::Component* pages[] = { mixerPage.get(), sessionPage.get(), arrangePage.get(), audioPage.get(), acidBoxPage.get() };
    juce::TextButton* buttons[] = { &mixerButton, &sessionButton, &arrangeButton, &audioButton, &acidBoxButton };
    for (int v = 0; v < 5; ++v)
    {
        pages[v]->setVisible (view == v + 1);
        buttons[v]->setToggleState (view == v + 1, juce::dontSendNotification);
    }
    if (view > 0)
    {
        pages[view - 1]->toFront (false);
        if (keyPage != nullptr && keyPage->isVisible())
            keyPage->toFront (false);
    }
    if (view == 1)
        mixerPage->updateColumns();
    if (view == 5)
        acidBoxPage->show();
    sessionPage->update();
    arrangePage->update();
    repaint();
}

void RhythmicAcidPanel::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
        return;
    draggingTempo = false;
    if (stepGesture.mode != StepGesture::none)
        releaseStep();
}

void RhythmicAcidPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
        return;
    if (draggingTempo)
    {
        // Up is faster: a tenth of a BPM a pixel with shift, half a BPM without.
        const float bpm = juce::jlimit (40.0f, 240.0f, tempoAtPress - (float) e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.1f : 0.5f));
        if (auto* p = processor.getParameters().getParameter ("tempo"))
            p->setValueNotifyingHost (p->convertTo0to1 (std::round (bpm * 10.0f) / 10.0f));
        repaint();
        return;
    }
    if (stepGesture.mode != StepGesture::none)
        dragStep (e.getPosition());
}

void RhythmicAcidPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.eventComponent == this && bpmBounds().contains (e.getPosition()) && ! transport.hostTempo && ! transport.midiClock)
        editTempo();
}

void RhythmicAcidPanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // The wheel over the sequencer turns its pages.
    if (e.eventComponent != this)
        return;
    if (! sequencerArea (allTracks).contains (e.getPosition()))
        return juce::Component::mouseWheelMove (e, wheel);
    const float delta = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
    wheelTurned += wheel.isReversed ? -delta : delta;
    if (std::abs (wheelTurned) < 0.12f)
        return;
    page = juce::jlimit (0, 7, page + (wheelTurned < 0.0f ? 1 : -1));
    wheelTurned = 0.0f;
    repaint();
}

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
    g.setColour (juce::Colour (0xff0e0e0e));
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
juce::StringArray RhythmicAcidPanel::getPlaySurfaceLabels() const
{
    return keyboard != nullptr ? keyboard->labels() : juce::StringArray();
}

bool RhythmicAcidPanel::tapPlaySurface (const juce::String& label, bool down)
{
    if (keyboard == nullptr)
        return false;
    keyboard->update();
    return keyboard->tap (label, down);
}

int RhythmicAcidPanel::noteFor (int c, int offset) const noexcept
{
    const int octave = 12 * processor.keyOctave;
    const auto role = instrumentOf (c);
    if (! isPitched (role))   // drums: the first key is the drum's own pitch
        return juce::jlimit (0, 127, defaultNote (role) + offset + octave);
    const int base = role == Role::bass ? 36 : role == Role::acid ? 48 : 60;   // each in its own range (C1, C2, C3)
    return juce::jlimit (0, 127, base + offset + octave);
}

void RhythmicAcidPanel::learnKey (const KeyAction& action, const juce::String& what)
{
    keyLearnAction = action;
    keyLearnWhat = what;
    learningKey = true;
    grabKeyboardFocus();
    repaint();
}

bool RhythmicAcidPanel::keyPressed (const juce::KeyPress& key)
{
    if (learningKey)
    {
        if (key == juce::KeyPress::escapeKey)
        {
            learningKey = false;
            flash ("NO KEY ASSIGNED");
            return true;
        }
        const auto name = KeyMap::keyName (key);
        if (name.isEmpty() || name == "tab")
            return true;
        processor.keyMap.set (name, keyLearnAction);
        learningKey = false;
        flash (name.toUpperCase() + "  ->  " + keyLearnWhat.toUpperCase());
        return true;
    }

    if (key == juce::KeyPress::escapeKey && processor.getMidiLearnTarget().isNotEmpty())
    {
        processor.cancelMidiLearn();
        repaint();
        return true;
    }
    if (key == juce::KeyPress::escapeKey && view != 0)
    {
        showView (0);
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
    HeldKey held;
    held.keyCode = keyCode;
    held.note = -1;
    juce::String what;
    switch (action.type)
    {
        case KeyAction::note:
            held.channel = channel;
            held.note = noteFor (channel, action.value);
            what = noteName (held.note) + " " + nameOf (channel);
            break;
        case KeyAction::pad:
            held.channel = juce::jlimit (0, maxChannels - 1, action.value);
            held.note = instrumentOf (held.channel) == Role::sampler ? 60 : defaultNote (instrumentOf (held.channel));
            what = nameOf (held.channel);
            break;
        case KeyAction::select:
            selectChannel (juce::jlimit (0, maxChannels - 1, action.value));
            what = "select " + nameOf (channel);
            break;
        case KeyAction::play:
            processor.setOwnClockRunning (! processor.getOwnClockRunning());
            what = "own clock " + juce::String (processor.getOwnClockRunning() ? "on" : "off");
            break;
        case KeyAction::record:
            processor.setRecording (! processor.isRecording());
            what = processor.isRecording() ? "record on" : "record off";
            flash (processor.isRecording() ? "REC ON" : "REC OFF");
            break;
        case KeyAction::undo:
            what = processor.undoRecording() ? "undo" : "nothing to undo";
            flash (what.toUpperCase());
            break;
        case KeyAction::loop:
            pressLoop();
            what = "loop";
            break;
        case KeyAction::repeat:
            setParameter ("repeat", juce::jlimit (0.0f, 1.0f, (float) juce::jlimit (1, 3, action.value) / (float) (numRepeatLengths - 1)));
            held.release = 2;
            what = action.describe().toLowerCase();
            break;
        case KeyAction::pattern:
            processor.launchScene (juce::jlimit (0, numPatterns - 1, action.value));
            what = "pattern " + juce::String (patternName (juce::jlimit (0, numPatterns - 1, action.value)));
            break;
        case KeyAction::step:
            clickStep (juce::jlimit (0, 15, action.value));
            what = "step " + juce::String (page * 16 + juce::jlimit (0, 15, action.value) + 1);
            break;
        case KeyAction::parameter:
            if (auto* param = processor.getParameters().getParameter (action.target))
            {
                // Held buttons are held; a switch toggles; a menu steps on; a knob goes to the top while held.
                static const juce::StringArray heldIds { "stutter", "tape_stop", "fill" };
                if (heldIds.contains (action.target))
                {
                    param->setValueNotifyingHost (1.0f);
                    held.release = 3;
                }
                else if (dynamic_cast<juce::AudioParameterBool*> (param) != nullptr)
                {
                    param->setValueNotifyingHost (param->getValue() > 0.5f ? 0.0f : 1.0f);
                }
                else if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param))
                {
                    const int count = choice->choices.size();
                    param->setValueNotifyingHost (param->convertTo0to1 ((float) ((choice->getIndex() + 1) % juce::jmax (1, count))));
                }
                else
                {
                    held.restore = param->getValue();
                    param->setValueNotifyingHost (1.0f);
                    held.release = 4;
                }
                held.target = action.target;
                what = param->getName (30).toLowerCase();
            }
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

void RhythmicAcidPanel::pressLoop()
{
    // Record, play, stop: a second press never layers the loop on itself (OVERDUB is in the LOOP strip).
    using State = looper::State;
    using Switch = RhythmicAcidProcessor::LoopSwitch;
    const auto state = processor.getLoopStatus().state;
    if (state == State::Playing || state == State::Overdubbing)
    {
        processor.sendLoopSwitch (Switch::stopDown);
        processor.sendLoopSwitch (Switch::stopUp);
        flash ("LOOP STOPPED");
    }
    else
    {
        processor.sendLoopSwitch (Switch::down);
        processor.sendLoopSwitch (Switch::up);
        flash (state == State::Recording ? "LOOP PLAYS" : state == State::Stopped ? "LOOP PLAYS AGAIN" : "LOOP RECORDS");
    }
}

void RhythmicAcidPanel::focusLost (FocusChangeType)
{
    // Keys let go while another window has the keyboard never tell us: let go of all of them now,
    // or a note (or a repeat, a stutter ...) would hang on.
    releaseKeys (true);
    repaint();
}

void RhythmicAcidPanel::releaseKeys (bool all)
{
    for (auto it = heldKeys.begin(); it != heldKeys.end();)
    {
        if (all || ! juce::KeyPress::isKeyCurrentlyDown (it->keyCode))
        {
            if (it->note >= 0)
                processor.playKeyNote (it->note, 0.0f, false, it->channel);
            if (it->release == 1)
                processor.sendLoopSwitch (RhythmicAcidProcessor::LoopSwitch::up);
            else if (it->release == 2)
                setParameter ("repeat", 0.0f);
            else if (it->release == 3 || it->release == 4)
                if (auto* param = processor.getParameters().getParameter (it->target))
                    param->setValueNotifyingHost (it->release == 3 ? 0.0f : it->restore);
            it = heldKeys.erase (it);
        }
        else
        {
            ++it;
        }
    }
}

//==============================================================================
void RhythmicAcidPanel::flash (const juce::String& message)
{
    flashText = message;
    flashUntil = juce::Time::getMillisecondCounter() + 1200;
    repaint();
}

int RhythmicAcidPanel::getAcidBoxChannel() const               { return acidBoxPage != nullptr ? acidBoxPage->getChannel() : -1; }
void RhythmicAcidPanel::clickAcidBox (int row, int button, bool right) { if (acidBoxPage != nullptr) acidBoxPage->clickCell (row, button, right); }
void RhythmicAcidPanel::pressAcidBoxKey (int semitone, bool down) { if (acidBoxPage != nullptr) acidBoxPage->pressKey (semitone, down); }
void RhythmicAcidPanel::acidBoxRun()                           { if (acidBoxPage != nullptr) acidBoxPage->run(); }
void RhythmicAcidPanel::acidBoxGenerate()                      { if (acidBoxPage != nullptr) acidBoxPage->generate(); }
void RhythmicAcidPanel::acidBoxUndo()                          { if (acidBoxPage != nullptr) acidBoxPage->undoGenerate(); }
void RhythmicAcidPanel::setAcidBoxChainSlot (int slot, int chosen) { if (acidBoxPage != nullptr) acidBoxPage->setChainSlot (slot, chosen); }
void RhythmicAcidPanel::setAcidBoxTransposing (bool on)        { if (acidBoxPage != nullptr) acidBoxPage->setTransposing (on); }

juce::String RhythmicAcidPanel::silentReason (int c) const
{
    if (instrumentOf (c) == Role::reserved)
        return {};
    auto& parameters = processor.getParameters();
    const auto value = [&parameters] (const juce::String& id)
    {
        const auto* v = parameters.getRawParameterValue (id);
        return v != nullptr ? v->load() : 0.0f;
    };
    if (value (RhythmicAcidProcessor::externalId (c)) > 0.5f)
        return "OUTSIDE ONLY";
    if (value (RhythmicAcidProcessor::muteId (c)) > 0.5f)
        return "MUTED";
    if (value (RhythmicAcidProcessor::levelId (c)) <= -59.9f)
        return "LEVEL OFF";
    if (value (RhythmicAcidProcessor::soloId (c)) < 0.5f)
        for (int other = 0; other < maxChannels; ++other)
            if (value (RhythmicAcidProcessor::soloId (other)) > 0.5f)
                return "NOT IN SOLO";
    return {};
}

void RhythmicAcidPanel::showStyleMenu()
{
    // The dark, hard and fast styles first, then the hard classics; the others in OTHER STYLES at the bottom.
    juce::PopupMenu menu, others;
    menu.addSectionHeader ("STYLE  -  every channel's sound, the mix, the scale and the tempo");
    const auto add = [this] (juce::PopupMenu& to, int i)
    {
        juce::PopupMenu sub;
        sub.addItem (100 + i, "Sounds and a starter pattern (into the first empty pattern)");
        sub.addItem (200 + i, "Only the sounds (the patterns stay)");
        to.addSubMenu (juce::String (styleName (i)) + "   (" + juce::String (juce::roundToInt (styleTempo (i))) + " BPM)", sub, true, nullptr,
                       i == processor.getStyle());
    };
    for (int k = 0; k < numStyles; ++k)
    {
        const int i = styleMenuOrder[k];
        if (k == numDarkStyles)
            menu.addSeparator();
        if (styleIsOther (i))
            add (others, i);
        else
            add (menu, i);
    }
    menu.addSeparator();
    menu.addSubMenu ("OTHER STYLES", others);

    juce::Component::SafePointer<RhythmicAcidPanel> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&styleMenuButton), [safe] (int result)
    {
        if (safe == nullptr || result < 100)
            return;
        const int style = result % 100;
        const bool withPattern = result < 200;
        const int written = safe->processor.applyStyle (style, withPattern, juce::Time::getMillisecondCounter());
        juce::String message = styleName (style);
        if (written >= 0)
            message << "  ->  " << patternName (written);
        else if (withPattern)
            message << "  (no empty pattern: sounds only)";
        const int bpm = juce::roundToInt (styleTempo (style));
        message << (safe->transport.hostTempo ? "  -  SET THE DAW TO " + juce::String (bpm) + " BPM" : "  -  " + juce::String (bpm) + " BPM");
        safe->flash (message);
        safe->refresh();
    });
}

void RhythmicAcidPanel::paintMoveGhost (juce::Graphics& g, int c)
{
    // A step being dragged: dim where it was, outline where it goes.
    if (stepGesture.mode != StepGesture::move || stepGesture.channel != c || stepGesture.target < 0)
        return;
    const auto cell = [this, c] (int index) { return (allTracks ? rowStepBounds (c, index % 16) : stepBounds (index % 16)).toFloat(); };
    if (stepGesture.origin / 16 == page)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (cell (stepGesture.origin), 6.0f);
    }
    if (stepGesture.target / 16 == page)
    {
        const auto r = cell (stepGesture.target);
        g.setColour (colourOf (c).withAlpha (0.45f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (juce::Colours::white);
        juce::Path outline, dashed;
        outline.addRoundedRectangle (r.reduced (1.0f), 6.0f);
        const float dashes[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, outline, dashes, 2);
        g.fillPath (dashed);
    }
}

void RhythmicAcidPanel::paintAllTracks (juce::Graphics& g)
{
    // Every channel's sixteen steps of the page shown, one row each (the channel's colour, its name on the left).
    drawPanel (g, sequencerArea (true), juce::String ("SEQUENCER  -  ALL TRACKS  -  ") + patternName (editing), colourOf (channel));
    const bool playing = editing == processor.getPlayingPattern() && transport.clockRunning;

    int longest = 1;
    for (int c = 0; c < maxChannels; ++c)
        if (instrumentOf (c) != Role::reserved)
            longest = juce::jmax (longest, (int) pattern.tracks[(size_t) c].length);
    const int selectedPlayStep = playing ? processor.getTrackStep (channel) : -1;
    label (g, "PAGE", 664, 349, 40);
    for (int p = 0; p < 8; ++p)
    {
        const auto r = pageBounds (p).toFloat();
        g.setColour (p == page ? colourOf (channel).withAlpha (0.4f) : juce::Colour (0xff1f1f1f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (p * 16 < longest ? (p == page ? text : dim) : dim.withAlpha (0.35f));
        g.setFont (font (11.0f, true));
        g.drawText (juce::String (p + 1), r.toNearestInt(), juce::Justification::centred);
        if (selectedPlayStep >= 0 && selectedPlayStep / 16 == p)
        {
            g.setColour (lime);
            g.fillEllipse (r.getRight() - 7.0f, r.getY() + 3.0f, 4.0f, 4.0f);
        }
    }

    for (int c = 0; c < maxChannels; ++c)
    {
        const auto role = instrumentOf (c);
        const bool empty = role == Role::reserved, selected = c == channel;
        const auto colour = colourOf (c);
        const auto& track = pattern.tracks[(size_t) c];
        const auto& ch = channels[(size_t) c];
        const bool muted = ch.mute.getToggleState();

        // The name: the channel's colour, its light, dimmed when muted.
        const auto name = rowNameBounds (c).toFloat();
        g.setColour (selected ? colour.withAlpha (0.18f) : juce::Colour (0xff171717));
        g.fillRoundedRectangle (name, 5.0f);
        if (selected)
        {
            g.setColour (colour);
            g.drawRoundedRectangle (name.reduced (0.5f), 5.0f, 1.5f);
        }
        g.setColour (empty ? dim.withAlpha (0.4f) : colour.withAlpha (muted ? 0.35f : 1.0f));
        g.fillRect (name.getX() + 5.0f, name.getY() + 6.0f, 3.0f, name.getHeight() - 12.0f);
        g.setColour (empty ? dim.withAlpha (0.5f) : (muted ? dim : text));
        g.setFont (font (10.5f, true));
        g.drawFittedText (empty ? juce::String ("(empty)") : nameOf (c), name.toNearestInt().withTrimmedLeft (13).withTrimmedRight (14),
                          juce::Justification::centredLeft, 1, 0.7f);
        if (! empty)
        {
            g.setColour (colour.withAlpha (0.15f + 0.85f * ch.light));
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ name.getRight() - 9.0f, name.getCentreY() }));
        }

        const int playStep = playing && ! empty ? processor.getTrackStep (c) : -1;
        const bool pitched = isPitched (role);
        for (int b = 0; b < 16; ++b)
        {
            const int index = page * 16 + b;
            const auto r = rowStepBounds (c, b).toFloat();
            const auto& st = track.steps[(size_t) index];
            const bool inside = ! empty && index < track.length, on = inside && st.hasTrig();

            if (! inside)
                g.setColour (juce::Colour (0xff0e0e0e));
            else if (on)
                g.setColour (colour.withAlpha ((muted ? 0.12f : 0.25f) + (muted ? 0.25f : 0.55f) * st.velocity / 127.0f));
            else
                g.setColour (juce::Colour (b % 4 == 0 ? 0xff252525 : 0xff1c1c1c));
            g.fillRoundedRectangle (r, 5.0f);

            if (index == playStep)
            {
                g.setColour (lime);
                g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 2.0f);
            }
            if (selected && index == selectedStep)
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (r, 5.0f, 1.5f);
            }
            if (! on)
            {
                if (inside && c == 0)
                {
                    // (The top row carries the step numbers.)
                    g.setColour (dim.withAlpha (0.6f));
                    g.setFont (font (9.0f, true));
                    g.drawText (juce::String (index + 1), r.toNearestInt().reduced (4, 2), juce::Justification::topLeft);
                }
                continue;
            }

            g.setColour (juce::Colour (0xff0c0c0c));
            g.setFont (font (10.0f, true));
            if (role == Role::sampler && samplerSettings.slices > 1)
            {
                const int slices = samplerSettings.slices;
                g.drawText ("S" + juce::String (((st.note - 60) % slices + slices) % slices + 1), r.toNearestInt(), juce::Justification::centred);
            }
            else if (pitched)
                g.drawText (noteName (st.note), r.toNearestInt(), juce::Justification::centred);
            if (st.hasSlide())
                g.drawText ("~", r.toNearestInt().reduced (4, 0), juce::Justification::centredRight);
            if (st.hasLocks())
            {
                g.setColour (pink);
                g.fillEllipse (r.getRight() - 8.0f, r.getY() + 4.0f, 4.0f, 4.0f);
            }
            if (st.hasAccent())
            {
                g.setColour (juce::Colours::white);
                g.fillRect (r.getX() + 5.0f, r.getBottom() - 3.0f, r.getWidth() - 10.0f, 1.5f);
            }
        }
        paintMoveGhost (g, c);
    }

    g.setColour (dim);
    g.setFont (font (10.5f));
    g.drawFittedText ("Click or drag: set steps  -  drag a set step: move it  -  right-click or right-drag: clear  -  shift-click: edit it in STEP  -  "
                      "alt-click: its menu  -  the wheel: pages  -  click a name: select its channel",
                      36, 745, 1128, 15, juce::Justification::centred, 1, 0.8f);
}

void RhythmicAcidPanel::paintMiddle (juce::Graphics& g)
{
    const auto colour = colourOf (channel);
    drawPanel (g, { 20, 510, 1160, 252 }, {}, colour);
    g.setColour (colour);
    g.fillRect (290, 526, 12, 2);
    g.setFont (font (11.0f, true));

    if (midTab == 0)
    {
        static constexpr const char* about[] = { "the machine's own sound", "filter, drive, level and pan", "two LFOs, in time with the clock",
                                                 "the delay and reverb sends, the duck from the kick, the insert effect" };
        g.setColour (dim);
        g.drawText (nameOf (channel) + "  -  " + about[soundPage], 310, 518, 500, 18, juce::Justification::centredLeft);
        if (instrumentOf (channel) == Role::reserved)
        {
            g.setColour (text);
            g.setFont (font (15.0f, true));
            g.drawText ("This channel is empty.", 40, 590, 1100, 24, juce::Justification::centred);
            g.setColour (dim);
            g.setFont (font (12.0f));
            g.drawText ("Click its tile (+ ADD) to give it an instrument: a second acid, another kick ...", 40, 618, 1100, 20,
                        juce::Justification::centred);
        }
        for (int slot = 0; slot < 8; ++slot)
        {
            const int k = soundPages[soundPage][slot];
            if (k < 0 || ! soundKnobs[(size_t) k].isVisible())
                continue;
            const auto r = knobBounds (slot);
            g.setColour (dim);
            g.setFont (font (11.0f, true));
            g.drawText (juce::String (paramName (k, instrumentOf (channel))).toUpperCase(), r.getX() - 10, r.getY() - 20, r.getWidth() + 20, 16, juce::Justification::centred);
        }
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText ("Drag a knob up or down, double-click it to reset it, right-click it for MIDI learn.  1-0 choose the channel.",
                    40, 730, 900, 18, juce::Justification::centredLeft);
        if (soundPage == 3)
        {
            const auto r = knobBounds (5);
            g.setColour (dim);
            g.setFont (font (11.0f));
            g.drawFittedText ("On its own output in your DAW, the channel plays dry (no sends), ready for your own effects.",
                              r.getX() + 6, 640, 260, 44, juce::Justification::topLeft, 3);
        }
    }
    else if (midTab == 1)
    {
        const auto& st = pattern.tracks[(size_t) channel].steps[(size_t) selectedStep];
        g.setColour (dim);
        g.drawText (nameOf (channel) + "  -  STEP " + juce::String (selectedStep + 1) + (st.hasTrig() ? "" : "  (no trig)"),
                    310, 518, 500, 18, juce::Justification::centredLeft);
        label (g, "CONDITION", 40, 666, 100);
        int y = 557;
        for (const auto* name : { "NOTE", "VELOCITY", "LENGTH", "PROBABILITY" })
        {
            label (g, name, 224, y, 96);
            y += 36;
        }
        y = 557;
        for (const auto* name : { "MICRO", "RETRIGS", "RETRIG RATE" })
        {
            label (g, name, 590, y, 90);
            y += 36;
        }
        label (g, "PARAMETER LOCKS  -  this step only", 912, 534, 260);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawFittedText ("Choose a setting in a lock slot, then move its slider: only this step plays it that way.",
                          224, 700, 660, 36, juce::Justification::topLeft, 2);
    }
    else
    {
        const auto& track = pattern.tracks[(size_t) channel];
        g.setColour (dim);
        g.drawText (nameOf (channel) + "'s track in " + patternName (editing), 310, 518, 500, 18, juce::Justification::centredLeft);
        label (g, "LENGTH", 40, 557, 70);
        label (g, "SPEED", 260, 557, 60);
        label (g, "SWING", 40, 607, 70);
        g.setColour (text);
        g.setFont (font (14.0f, true));
        g.drawText (juce::String (track.length), 150, 557, 48, 24, juce::Justification::centred);
        g.drawText (speedName (track.speed), 360, 557, 48, 24, juce::Justification::centred);
        label (g, "EUCLID", 500, 534, 80);
        label (g, "PULSES", 500, 557, 80);
        label (g, "STEPS", 500, 593, 80);
        label (g, "ROTATE", 500, 629, 80);
        label (g, "EVERY TRACK", 40, 651, 110);
        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawFittedText ("EVERY TRACK sets the length of all the channels' tracks at once (new steps repeat what is there). "
                          "EUCLID spreads PULSES hits as evenly as it can over STEPS, turned by ROTATE, and writes them into the track. "
                          "RANDOM (in the sequencer) writes a new line or rhythm in the scale lock's scale.",
                          40, 690, 900, 44, juce::Justification::topLeft, 3);
    }
}

void RhythmicAcidPanel::paintScreen (juce::Graphics& g, juce::Rectangle<int> area)
{
    const auto bezel = area.toFloat();
    g.setColour (juce::Colour (0xff0b0b0b));
    g.fillRoundedRectangle (bezel, 10.0f);
    g.setColour (line);
    g.drawRoundedRectangle (bezel.reduced (0.5f), 10.0f, 1.5f);

    const auto screen = bezel.reduced (9.0f);
    g.setColour (juce::Colour (0xff070707));
    g.fillRoundedRectangle (screen, 6.0f);
    g.setColour (juce::Colour (0x04ffffff));
    for (float y = screen.getY() + 1.0f; y < screen.getBottom(); y += 3.0f)
        g.drawHorizontalLine ((int) y, screen.getX() + 2.0f, screen.getRight() - 2.0f);

    const juce::Colour ink (0xffece6d8);
    const auto faint = ink.withAlpha (0.38f);
    const int x0 = (int) screen.getX() + 12, y0 = (int) screen.getY() + 6, w = (int) screen.getWidth() - 24;
    const auto now = juce::Time::getMillisecondCounter();
    const bool blink = (now / 300) % 2 == 0;

    // Pattern, tempo, position
    const int playing = processor.getPlayingPattern(), queued = processor.getQueuedPattern();
    g.setColour (ink);
    g.setFont (screenFont (30.0f));
    g.drawText (patternName (transport.clockRunning ? playing : editing), x0, y0, 90, 34, juce::Justification::centredLeft);
    g.setFont (screenFont (10.0f, false));
    g.setColour (faint);
    g.drawText (queued >= 0 && queued != playing && transport.clockRunning ? "NEXT " + juce::String (patternName (queued)) : juce::String ("PATTERN"),
                x0, y0 + 32, 90, 12, juce::Justification::centredLeft);

    g.setColour (ink);
    g.setFont (screenFont (30.0f));
    g.drawText (juce::String (transport.bpm, 1), x0 + 120, y0, 120, 34, juce::Justification::centredLeft);
    g.setFont (screenFont (10.0f, false));
    g.setColour (faint);
    g.drawText ("BPM  " + juce::String (transport.midiClock ? "MIDI CLOCK" : transport.hostPlaying ? "HOST" : transport.ownClock ? "OWN" : "STOP"),
                x0 + 120, y0 + 32, 140, 12, juce::Justification::centredLeft);

    const double beat = std::max (0.0, transport.beat);
    const int bar = (int) std::floor (beat / 4.0) + 1, beatInBar = (int) std::floor (std::fmod (beat, 4.0));
    g.setColour (transport.clockRunning ? ink : faint);
    g.setFont (screenFont (30.0f));
    g.drawText (transport.clockRunning ? juce::String (bar) + "." + juce::String (beatInBar + 1) : juce::String ("-.-"),
                x0 + w - 130, y0, 130, 34, juce::Justification::centredRight);
    for (int b = 0; b < 4; ++b)
    {
        g.setColour (transport.clockRunning && b == beatInBar ? lime : faint.withAlpha (0.25f));
        g.fillRect (x0 + w - 4 - (4 - b) * 16, y0 + 36, 12, 6);
    }

    // The channels: how hard each one just played
    const int top = y0 + 50, height = 36, columnWidth = w / maxChannels;
    for (int c = 0; c < maxChannels; ++c)
    {
        const int x = x0 + c * columnWidth;
        const auto colour = colourOf (c);
        const bool muted = channels[(size_t) c].mute.getToggleState(), soloed = channels[(size_t) c].solo.getToggleState();
        const float light = channels[(size_t) c].light;
        const juce::Rectangle<float> slot ((float) x + 4.0f, (float) top, (float) columnWidth - 8.0f, (float) height);
        g.setColour (faint.withAlpha (0.12f));
        g.fillRect (slot);
        if (! muted)
        {
            const float h = height * juce::jlimit (0.0f, 1.0f, light);
            g.setColour (colour.withAlpha (0.9f));
            g.fillRect (slot.withTop (slot.getBottom() - h));
        }
        else
        {
            g.setColour (faint);
            g.drawRect (slot, 1.0f);
        }
        g.setColour (c == channel ? ink : faint);
        g.setFont (screenFont (9.5f, c == channel));
        static constexpr const char* shortNames[numRoles] = { "KCK", "SNR", "HAT", "PRC", "ACD", "BAS", "PAD", "SMP", "RAV", "SFX", "SPC", "---" };
        g.drawText (shortNames[(int) instrumentOf (c)], x, top + height + 2, columnWidth, 12, juce::Justification::centred);
        if (c == channel)
            g.fillRect (x + 6, top + height + 15, columnWidth - 12, 2);
        if (soloed)
        {
            g.setColour (cyan);
            g.drawText ("S", x, top - 1, columnWidth - 2, 10, juce::Justification::topRight);
        }
    }

    // What runs: play, record, the loop, the repeat, fills, the song, funny mode
    {
        int x = x0;
        const auto chip = [&] (const juce::String& word, juce::Colour colour, bool on)
        {
            g.setFont (screenFont (10.5f));
            const int width = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), word) + 12;
            const juce::Rectangle<float> r ((float) x, (float) (top + height + 22), (float) width, 16.0f);
            g.setColour (on ? colour : faint.withAlpha (0.4f));
            if (on)
                g.fillRoundedRectangle (r, 3.0f);
            else
                g.drawRoundedRectangle (r, 3.0f, 1.0f);
            g.setColour (on ? juce::Colour (0xff070707) : faint);
            g.drawText (word, r.toNearestInt(), juce::Justification::centred);
            x += width + 6;
        };
        chip (transport.clockRunning ? "PLAY" : "STOP", lime, transport.clockRunning);
        const bool recording = processor.isRecording();
        chip ("REC", pink, recording && (transport.clockRunning ? blink : true));

        using State = looper::State;
        juce::String loopWord = "LOOP";
        bool loopOn = loopStatus.state != State::Empty;
        switch (loopStatus.state)
        {
            case State::Armed:       loopWord = "LOOP WAIT"; loopOn = blink; break;
            case State::Recording:   loopWord = loopStatus.scheduled ? "LOOP REC>" : "LOOP REC"; break;
            case State::Playing:     loopWord = "LOOP " + juce::String (loopStatus.layers) + "L"; break;
            case State::Overdubbing: loopWord = "LOOP DUB"; break;
            case State::Stopped:     loopWord = "LOOP STOP"; loopOn = false; break;
            case State::Empty:
            default:                 break;
        }
        if (loopOn && processor.isLoopReplacingPattern())
            loopWord << " ONLY";   // the pattern rests while the loop plays
        chip (loopWord, cyan, loopOn);
        if (const int repeat = juce::roundToInt (processor.getParameters().getRawParameterValue ("repeat")->load()); repeat > 0)
            chip (juce::String ("RPT ") + (repeat == 1 ? "BEAT" : repeat == 2 ? "1/2" : "BAR"), pink, true);
        if (processor.getParameters().getRawParameterValue ("fill")->load() > 0.5f)
            chip ("FILL", pink, true);
        if (processor.getParameters().getRawParameterValue ("song_mode")->load() > 0.5f)
            chip ("SONG " + juce::String (processor.getSongEntry() + 1), pink, true);
        if (processor.getParameters().getRawParameterValue ("funny")->load() > 0.5f)
            chip ("FUNNY", juce::Colour (0xffe2b85a), true);
        if (processor.isArranging())
            chip (processor.getArrangement().length > 0 ? "ARRANGE" : "ARRANGE EMPTY", lime, processor.getArrangement().length > 0);

        // Every channel stopped in SESSION: say so, or the silence is a mystery.
        bool anyPlays = false, anyInstrument = false;
        for (int c = 0; c < maxChannels; ++c)
            if (processor.getInstrument (c) != Role::reserved)
            {
                anyInstrument = true;
                anyPlays = anyPlays || processor.getClip (c) != clipStop;
            }
        if (anyInstrument && ! anyPlays && ! processor.isArranging())
            chip ("ALL STOPPED", pink, blink);
    }

    // Timing, the input, MIDI and the keys
    {
        const int y = top + height + 44;
        g.setFont (screenFont (10.5f, false));
        juce::String timingText = "TIMING  play along to see it";
        if (timing.notes > 0)
        {
            const auto describe = [] (float ms) { return juce::String (std::abs (ms), 0) + " ms " + (ms < -0.5f ? "early" : ms > 0.5f ? "late" : "on"); };
            timingText = "TIMING  " + describe (timing.lastMs) + "   AVG " + describe (timing.averageMs);
        }
        const bool help = processor.getParameters().getRawParameterValue ("timing_help")->load() > 0.5f;
        g.setColour (timing.notes > 0 ? ink : faint);
        g.drawText (timingText + (help ? "   HELP " + juce::String (juce::roundToInt (processor.getParameters().getRawParameterValue ("timing_window")->load())) + " ms"
                                       : juce::String ("   HELP OFF")),
                    x0, y, w - 120, 14, juce::Justification::centredLeft);

        // The sidechain input, and whether the keys reach the panel.
        const float db = juce::Decibels::gainToDecibels (sidechainLevel, -60.0f);
        const float fill = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (faint);
        g.drawText ("IN", x0 + w - 112, y, 20, 14, juce::Justification::centredLeft);
        g.setColour (faint.withAlpha (0.2f));
        g.fillRect (x0 + w - 90, y + 4, 50, 6);
        g.setColour (fill > 0.85f ? pink : lime);
        g.fillRect (x0 + w - 90, y + 4, juce::roundToInt (50.0f * fill), 6);
        g.setColour (hasKeyboardFocus (true) ? lime : faint);
        g.drawText (hasKeyboardFocus (true) ? "KEYS" : "CLICK", x0 + w - 36, y, 36, 14, juce::Justification::centredRight);
    }

    // How far the loop has got
    if (loopStatus.state != looper::State::Empty)
    {
        const double length = loopStatus.state == looper::State::Recording && loopStatus.targetSeconds > 0.0 ? loopStatus.targetSeconds : loopStatus.lengthSeconds;
        const double at = loopStatus.state == looper::State::Recording ? loopStatus.lengthSeconds : loopStatus.positionSeconds;
        const float fraction = length > 0.0 ? (float) juce::jlimit (0.0, 1.0, at / length) : 0.0f;
        const auto progress = juce::Rectangle<float> (screen.getX() + 12.0f, screen.getBottom() - 7.0f, screen.getWidth() - 24.0f, 3.0f);
        g.setColour (faint.withAlpha (0.2f));
        g.fillRect (progress);
        g.setColour (loopStatus.state == looper::State::Recording || loopStatus.state == looper::State::Overdubbing ? pink : cyan);
        g.fillRect (progress.withWidth (progress.getWidth() * fraction));
    }

    // A word about what just happened (or, while learning a key, what to do)
    const juce::String word = learningKey ? "PRESS A KEY FOR " + keyLearnWhat.toUpperCase() : flashText;
    if (word.isNotEmpty() && (learningKey || now < flashUntil))
    {
        g.setFont (screenFont (learningKey ? 15.0f : 20.0f));
        const int width = juce::jmin ((int) screen.getWidth() - 40, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), word) + 40);
        const auto box = juce::Rectangle<int> (width, 40).withCentre (screen.getCentre().toInt());
        g.setColour (juce::Colour (0xf0070707));
        g.fillRoundedRectangle (box.toFloat(), 6.0f);
        g.setColour (ink);
        g.drawRoundedRectangle (box.toFloat(), 6.0f, 1.5f);
        g.drawFittedText (word, box.reduced (8, 0), juce::Justification::centred, 1);
    }
}

void RhythmicAcidPanel::paintLoop (juce::Graphics& g)
{
    drawPanel (g, { 20, 770, 1160, 120 }, "LOOP  -  record the mix or the input, in bars", cyan);
    label (g, "SOURCE", 340, 801, 60);
    label (g, "LENGTH", 340, 847, 60);
    g.setColour (dim);
    g.setFont (font (10.5f, true));
    g.drawText ("LEVEL", 512, 864, 64, 16, juce::Justification::centred);

    using State = looper::State;
    juce::String state = "EMPTY  -  press LOOP (or Q)";
    switch (loopStatus.state)
    {
        case State::Armed:       state = "WAITS FOR THE BAR LINE"; break;
        case State::Recording:   state = "RECORDING  " + juce::String (loopStatus.lengthSeconds, 1) + " s"; break;
        case State::Playing:     state = "PLAYING  " + juce::String (loopStatus.layers) + (loopStatus.layers == 1 ? " layer" : " layers"); break;
        case State::Overdubbing: state = "OVERDUB  layer " + juce::String (loopStatus.layers + 1); break;
        case State::Stopped:     state = "STOPPED  -  LOOP plays it again"; break;
        case State::Empty:
        default:                 break;
    }
    g.setColour (loopStatus.state == State::Recording || loopStatus.state == State::Overdubbing ? pink : text);
    g.setFont (font (13.0f, true));
    g.drawText (state, 590, 800, 220, 22, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (font (10.5f));
    g.drawFittedText ("LOOP: record, play, overdub. Twice quickly: stop. Hold: undo (when stopped: clear). "
                      "It starts and stops with the music.",
                      590, 822, 222, 28, juce::Justification::topLeft, 2);
    if (loopMessage.isNotEmpty())
    {
        g.setColour (cyan);
        g.drawText (loopMessage, 36, 878, 520, 12, juce::Justification::centredLeft);
    }
}

void RhythmicAcidPanel::updateSuns()
{
    for (auto& sun : suns)
    {
        sun.time += 1.0f / 30.0f;
        sun.pulse = channels[0].light > 0.95f ? 1.0f : sun.pulse * 0.85f;   // a flare on every kick
    }
}

void RhythmicAcidPanel::updateLed()
{
    // The kicks, snares and hats that started since the last frame, on whichever channels play them.
    std::uint64_t kicks = 0, snares = 0, hats = 0;
    for (int c = 0; c < maxChannels; ++c)
    {
        const auto role = instrumentOf (c);
        if (role == Role::kick)
            kicks += processor.getTriggerCount (c);
        else if (role == Role::snare)
            snares += processor.getTriggerCount (c);
        else if (role == Role::hats)
            hats += processor.getTriggerCount (c);
    }

    groovebox::LedScene::Input in;
    in.sound = processor.getSoundPicture();
    in.beat = transport.beat;
    in.running = transport.clockRunning;
    in.kick = kicks != ledKicks;
    in.snare = snares != ledSnares;
    in.hats = hats != ledHats;
    in.recording = processor.isRecording() || loopStatus.state == looper::State::Recording;
    ledKicks = kicks;
    ledSnares = snares;
    ledHats = hats;
    ledScene.setMode (processor.getScreenMode());
    ledScene.update (in, 1.0f / 30.0f);

    // One pixel per dot: its colour, and as much alpha as its brightest part, so an unlit dot shows the dark under it.
    using Scene = groovebox::LedScene;
    if (! ledFrame.isValid())
        ledFrame = juce::Image (juce::Image::ARGB, Scene::width, Scene::height, true);
    for (int y = 0; y < Scene::height; ++y)
        for (int x = 0; x < Scene::width; ++x)
        {
            const auto& p = ledScene.at (x, y);
            const float a = std::max ({ p.r, p.g, p.b });
            ledFrame.setPixelAt (x, y, a <= 0.002f ? juce::Colours::transparentBlack
                                                   : juce::Colour::fromFloatRGBA (p.r / a, p.g / a, p.b / a, a));
        }
}

void RhythmicAcidPanel::paintLed (juce::Graphics& g)
{
    using Scene = groovebox::LedScene;
    const auto area = ledBounds().toFloat();

    // The bezel and the dark of the unlit dots.
    g.setColour (juce::Colour (0xff050505));
    g.fillRoundedRectangle (area.expanded (3.0f), 5.0f);
    g.setColour (line);
    g.drawRoundedRectangle (area.expanded (3.5f), 5.5f, 1.0f);
    g.setColour (juce::Colour (0xff1a1a1a));
    g.fillRect (area);

    // The black around round dots, drawn once at four times the size (sharp at any zoom).
    if (! ledMask.isValid())
    {
        constexpr int scale = 4;
        const int w = ledBounds().getWidth() * scale, h = ledBounds().getHeight() * scale;
        ledMask = juce::Image (juce::Image::ARGB, w, h, true);
        const float cellW = (float) w / (float) Scene::width, cellH = (float) h / (float) Scene::height;
        const float radius = 0.4f * std::min (cellW, cellH);
        juce::Image::BitmapData pixels (ledMask, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const float fx = std::fmod ((float) x + 0.5f, cellW) - 0.5f * cellW, fy = std::fmod ((float) y + 0.5f, cellH) - 0.5f * cellH;
                const float alpha = juce::jlimit (0.0f, 1.0f, (std::hypot (fx, fy) - radius) / 1.5f);
                pixels.setPixelColour (x, y, juce::Colours::black.withAlpha (alpha));
            }
    }

    if (ledFrame.isValid())
    {
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImage (ledFrame, area);                    // the dots, sharp
    }
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (ledMask, area);
    if (ledFrame.isValid())
    {
        g.setOpacity (0.4f);
        g.drawImage (ledFrame, area);                    // and their glow over the gaps
        g.setOpacity (1.0f);
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), area.getX(), area.getY(),
                                             juce::Colours::transparentWhite, area.getX(), area.getCentreY(), false));
    g.fillRect (area);   // a little glass
}

void RhythmicAcidPanel::setScreenMode (int mode)
{
    processor.setScreenMode (mode);
    flash ("SCREEN: " + juce::String (groovebox::LedScene::modeName (processor.getScreenMode())));
}

void RhythmicAcidPanel::showScreenMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("SCREEN  -  what the sound looks like");
    for (int m = 0; m < groovebox::LedScene::numModes; ++m)
        menu.addItem (m + 1, groovebox::LedScene::modeName (m), true, m == processor.getScreenMode());
    juce::Component::SafePointer<RhythmicAcidPanel> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (ledBounds())), [safe] (int result)
    {
        if (safe != nullptr && result > 0)
            safe->setScreenMode (result - 1);
    });
}

void drawRhythmicAcidIcon (juce::Graphics& g, juce::Rectangle<float> area)
{
    // A matte black tile (with the margin a desktop icon has round it), the disk of Ra burning in its middle
    // with a ring of flames, and the Eye of Ra on the disk, dark against the gold.
    const float size = std::min (area.getWidth(), area.getHeight());
    const auto tile = juce::Rectangle<float> (size * 0.82f, size * 0.82f).withCentre (area.getCentre());
    const float s = tile.getWidth(), corner = 0.225f * s;
    {
        juce::ColourGradient plate (juce::Colour (0xff242322), tile.getX(), tile.getY(), juce::Colour (0xff0b0b0b), tile.getX(), tile.getBottom(), false);
        g.setGradientFill (plate);
        g.fillRoundedRectangle (tile, corner);
        juce::Graphics::ScopedSaveState state (g);
        juce::Path clip;
        clip.addRoundedRectangle (tile, corner);
        g.reduceClipRegion (clip);
        const auto faint = gold.withAlpha (0.07f);   // the case's print
        for (int row = 0; row < 7; ++row)
            for (int col = -1; col < 5; ++col)
                drawEyeOfRa (g, { tile.getX() + (col + 0.5f * (row % 2)) * 0.26f * s, tile.getY() + row * 0.155f * s + 0.02f * s, 0.15f * s, 0.10f * s },
                             faint, 0.006f * s);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (tile.reduced (0.004f * s), corner, 0.008f * s);
    }

    const auto c = tile.getCentre().translated (0.0f, -0.01f * s);
    const float radius = 0.27f * s;
    const auto core = juce::Colour (0xfff2d27c), edge = juce::Colour (0xffc9672c);
    {
        juce::ColourGradient glow (edge.withAlpha (0.45f), c.x, c.y, edge.withAlpha (0.0f), c.x + radius * 1.62f, c.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (3.24f * radius, 3.24f * radius).withCentre (c));
    }
    constexpr int tongues = 24;
    for (int i = 0; i < tongues; ++i)
    {
        const float angle = juce::MathConstants<float>::twoPi * (float) i / (float) tongues;
        const float length = radius * (i % 2 == 0 ? 0.36f : 0.24f) * (1.0f + 0.12f * std::sin (2.3f * (float) i));
        const juce::Point<float> dir (std::cos (angle), std::sin (angle));
        const float width = 0.13f;
        const juce::Point<float> side (std::cos (angle + width), std::sin (angle + width)), other (std::cos (angle - width), std::sin (angle - width));
        juce::Path tongue;
        tongue.startNewSubPath (c + side * (radius * 0.96f));
        tongue.quadraticTo (c + dir * (radius + length * 0.5f) + side * (0.03f * radius), c + dir * (radius + length));
        tongue.quadraticTo (c + dir * (radius + length * 0.5f) + other * (0.03f * radius), c + other * (radius * 0.96f));
        tongue.closeSubPath();
        juce::ColourGradient fire (juce::Colour (0xffffc860).withAlpha (0.9f), c.x + dir.x * radius, c.y + dir.y * radius,
                                   edge.withAlpha (0.0f), c.x + dir.x * (radius + length), c.y + dir.y * (radius + length), false);
        fire.addColour (0.5, edge.brighter (0.2f).withAlpha (0.6f));
        g.setGradientFill (fire);
        g.fillPath (tongue);
    }
    const auto disk = juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (c);
    juce::ColourGradient fill (core.brighter (0.1f), c.x - 0.3f * radius, c.y - 0.35f * radius, edge, c.x + radius, c.y + radius, true);
    g.setGradientFill (fill);
    g.fillEllipse (disk);
    g.setColour (gold);
    g.drawEllipse (disk.reduced (0.01f * s), 0.016f * s);
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.fillEllipse (juce::Rectangle<float> (0.7f * radius, 0.26f * radius).withCentre (c.translated (-0.3f * radius, -0.66f * radius)));

    // The eye on the disk.
    drawEyeOfRa (g, juce::Rectangle<float> (1.5f * radius, 1.0f * radius).withCentre (c.translated (0.02f * radius, 0.08f * radius)),
                 juce::Colour (0xff17120c), 0.07f * radius);
}

void RhythmicAcidPanel::paintSun (juce::Graphics& g, const Sun& sun) const
{
    // The disk of Ra: a molten gold disk with a soft glow and a ring of small flames that flicker a little.
    const bool recording = processor.isRecording() || loopStatus.state == looper::State::Recording;
    const auto core = juce::Colour (0xfff2d27c), edge = recording ? juce::Colour (0xffd0463a) : juce::Colour (0xffc9672c);
    const auto c = sun.centre;
    const float radius = 14.0f, t = sun.time, flare = sun.pulse;

    // The glow.
    {
        juce::ColourGradient glow (edge.withAlpha (0.28f + 0.18f * flare), c.x, c.y, edge.withAlpha (0.0f), c.x + radius + 14.0f, c.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (2.0f * (radius + 14.0f), 2.0f * (radius + 14.0f)).withCentre (c));
    }

    // The flames: sixteen tongues, each flickering at its own pace.
    constexpr int tongues = 16;
    for (int i = 0; i < tongues; ++i)
    {
        const float angle = juce::MathConstants<float>::twoPi * ((float) i + 0.5f * std::sin (t * 0.7f + (float) i)) / (float) tongues;
        const float flicker = 0.5f + 0.25f * std::sin (t * (5.0f + 0.37f * (float) i) + 1.7f * (float) i)
                                   + 0.25f * std::sin (t * (8.3f + 0.21f * (float) i) + 0.9f * (float) i);
        const float length = 3.5f + 5.0f * flicker + 4.0f * flare;
        const float width = 0.24f;
        const juce::Point<float> dir (std::cos (angle), std::sin (angle));
        const juce::Point<float> side (std::cos (angle + width), std::sin (angle + width)), other (std::cos (angle - width), std::sin (angle - width));
        juce::Path tongue;
        tongue.startNewSubPath (c + side * (radius - 1.0f));
        tongue.quadraticTo (c + dir * (radius + length * 0.5f) + side * 2.0f, c + dir * (radius + length));
        tongue.quadraticTo (c + dir * (radius + length * 0.5f) + other * 2.0f, c + other * (radius - 1.0f));
        tongue.closeSubPath();
        juce::ColourGradient fire (juce::Colour (0xffffc860).withAlpha (0.7f), c.x + dir.x * radius, c.y + dir.y * radius,
                                   edge.withAlpha (0.0f), c.x + dir.x * (radius + length), c.y + dir.y * (radius + length), false);
        fire.addColour (0.45, edge.brighter (0.2f).withAlpha (0.45f));
        g.setGradientFill (fire);
        g.fillPath (tongue);
    }

    // The disk, lit from above.
    const auto disk = juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (c);
    juce::ColourGradient fill (core.brighter (0.15f * flare), c.x - 4.0f, c.y - 5.0f, edge, c.x + radius, c.y + radius, true);
    g.setGradientFill (fill);
    g.fillEllipse (disk);
    g.setColour (gold.withAlpha (0.9f));
    g.drawEllipse (disk.reduced (0.5f), 1.2f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillEllipse (c.x - 7.0f, c.y - 9.0f, 7.0f, 4.0f);
}

void RhythmicAcidPanel::paint (juce::Graphics& g)
{
    paintCase (g, getLocalBounds());

    // Header: the suns in the corners, the Eye of Ra and the name, the pages, the files and the key map
    {
        g.setColour (background);
        g.fillRect (0, 0, getWidth(), 58);
        for (const auto& sun : suns)
            paintSun (g, sun);
        drawEyeOfRa (g, { 94.0f, 13.0f, 46.0f, 32.0f }, gold, 2.2f);
        g.setFont (font (27.0f, true));
        const juce::String first ("RHYTHMIC "), second ("ACID");
        const int x = 150;
        const int firstWidth = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), first);
        g.setColour (text);
        g.drawText (first, x, 12, firstWidth + 4, 36, juce::Justification::centredLeft);
        g.setColour (gold);
        g.drawText (second, x + firstWidth, 12, 110, 36, juce::Justification::centredLeft);
    }

    // The transport
    {
        drawPanel (g, { 20, 62, 280, 182 }, "TRANSPORT", lime);
        // Who keeps time, by the title (the tempo and the bar are on the screen).
        const auto source = transport.midiClock ? juce::String ("MIDI CLOCK") : transport.hostPlaying ? juce::String ("HOST PLAYS")
                          : transport.ownClock ? juce::String ("OWN CLOCK") : juce::String ("STOPPED");
        g.setColour (transport.clockRunning ? lime : dim);
        g.setFont (font (11.0f, true));
        g.drawText (source, 150, 72, 142, 16, juce::Justification::centredRight);
        paintLed (g);
        g.setColour (dim);
        g.setFont (font (10.5f));
        g.drawText ("SPACE play   ENTER rec   Q loop", 34, 212, 260, 16, juce::Justification::centredLeft);
    }

    // The screen
    paintScreen (g, { 310, 62, 480, 182 });

    // The patterns
    {
        drawPanel (g, { 800, 62, 380, 182 }, "PATTERNS", lime);
        const int playing = processor.getPlayingPattern(), queued = processor.getQueuedPattern();
        const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
        for (int i = 0; i < numPatterns; ++i)
        {
            const auto r = patternBounds (i).toFloat();
            const bool isPlaying = i == playing && transport.clockRunning;
            g.setColour (isPlaying ? lime.withAlpha (0.35f) : juce::Colour (0xff1f1f1f));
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
            g.setFont (font (12.0f, true));
            g.drawText (patternName (i), r.toNearestInt(), juce::Justification::centred);
        }
    }

    // Channels
    {
        drawPanel (g, { 20, 252, 1160, 82 }, "CHANNELS  -  click one to edit it, its arrow to change its instrument", cyan);
        for (int c = 0; c < maxChannels; ++c)
        {
            const auto tile = tileBounds (c);
            const auto colour = colourOf (c);
            const auto& ch = channels[(size_t) c];
            if (instrumentOf (c) == Role::reserved)
            {
                // An empty channel: a dashed tile to add an instrument on.
                juce::Path outline;
                outline.addRoundedRectangle (tile.toFloat().reduced (0.5f), 8.0f);
                const float dashes[] = { 5.0f, 4.0f };
                juce::Path dashed;
                juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
                g.setColour (c == channel ? text : dim.withAlpha (0.7f));
                g.fillPath (dashed);
                g.setFont (font (12.0f, true));
                g.drawText ("+ ADD", tile, juce::Justification::centred);
                continue;
            }
            g.setColour (c == channel ? colour.withAlpha (0.12f) : juce::Colour (0xff191919));
            g.fillRoundedRectangle (tile.toFloat(), 8.0f);
            g.setColour (c == channel ? colour : colour.withAlpha (0.35f));
            g.drawRoundedRectangle (tile.toFloat().reduced (0.5f), 8.0f, c == channel ? 2.0f : 1.0f);
            g.setColour (colour);
            g.fillRect (tile.getX() + 6, tile.getY() + 7, 4, 16);
            g.setFont (font (11.5f, true));
            g.drawFittedText (nameOf (c), tile.getX() + 14, tile.getY() + 4, tile.getWidth() - 36, 20, juce::Justification::centredLeft, 1, 0.7f);

            // The arrow to the instrument menu.
            {
                const auto arrow = instrumentArrowBounds (c).toFloat();
                juce::Path triangle;
                triangle.addTriangle (arrow.getX() + 4.0f, arrow.getCentreY() - 2.0f, arrow.getX() + 12.0f, arrow.getCentreY() - 2.0f,
                                      arrow.getX() + 8.0f, arrow.getCentreY() + 3.0f);
                g.setColour (colour.withAlpha (c == channel ? 0.9f : 0.5f));
                g.fillPath (triangle);
            }

            const juce::Point<float> centre ((float) tile.getRight() - 14.0f, (float) tile.getY() + 14.0f);
            g.setColour (colour.withAlpha (0.15f + 0.85f * ch.light));
            g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (centre));

            if (const auto why = silentReason (c); why.isNotEmpty())
            {
                // Why it cannot be heard (a style that left it at LEVEL OFF, a mute, a solo elsewhere ...).
                g.setColour (pink);
                g.setFont (font (8.5f, true));
                g.drawFittedText (why, tile.getX() + 14, tile.getY() + 28, tile.getWidth() - 62, 14, juce::Justification::centredLeft, 1, 0.8f);
            }
            else if (ch.own.getToggleState())
            {
                g.setColour (processor.isChannelBusEnabled (c) ? colour : dim);
                g.setFont (font (8.5f, true));
                g.drawText ("OWN", tile.getX() + 18, tile.getY() + 28, 24, 14, juce::Justification::centredLeft);
            }
        }
    }

    // Sequencer: the selected channel's steps, or (ALL TRACKS) every channel's as rows.
    if (allTracks)
        paintAllTracks (g);
    else
    {
        const auto colour = colourOf (channel);
        const auto& track = pattern.tracks[(size_t) channel];
        drawPanel (g, sequencerArea (false), juce::String ("SEQUENCER  -  ") + nameOf (channel) + "  -  " + patternName (editing), colour);

        const int playStep = editing == processor.getPlayingPattern() && transport.clockRunning ? processor.getTrackStep (channel) : -1;
        label (g, "PAGE", 664, 349, 40);
        for (int p = 0; p < 8; ++p)
        {
            const auto r = pageBounds (p).toFloat();
            const bool used = p * 16 < track.length;
            g.setColour (p == page ? colour.withAlpha (0.4f) : juce::Colour (0xff1f1f1f));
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

        const bool pitched = isPitched (instrumentOf (channel));
        for (int b = 0; b < 16; ++b)
        {
            const int index = page * 16 + b;
            const auto r = stepBounds (b).toFloat();
            const auto& st = track.steps[(size_t) index];
            const bool inside = index < track.length;

            if (! inside)
                g.setColour (juce::Colour (0xff0e0e0e));
            else if (st.hasTrig())
                g.setColour (colour.withAlpha (0.25f + 0.55f * st.velocity / 127.0f));
            else
                g.setColour (juce::Colour (b % 4 == 0 ? 0xff252525 : 0xff1f1f1f));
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

            g.setFont (font (10.0f, true));
            g.setColour (inside ? (st.hasTrig() ? juce::Colour (0xff0c0c0c) : dim) : dim.withAlpha (0.3f));
            g.drawText (juce::String (index + 1), r.toNearestInt().reduced (5, 3), juce::Justification::topLeft);
            if (! st.hasTrig() || ! inside)
                continue;

            g.setColour (juce::Colour (0xff0c0c0c));
            if (instrumentOf (channel) == Role::sampler && samplerSettings.slices > 1)
            {
                const int slices = samplerSettings.slices;
                g.setFont (font (12.0f, true));
                g.drawText ("S" + juce::String (((st.note - 60) % slices + slices) % slices + 1), r.toNearestInt(), juce::Justification::centred);
            }
            else if (pitched)
            {
                g.setFont (font (12.0f, true));
                g.drawText (noteName (st.note), r.toNearestInt(), juce::Justification::centred);
            }
            g.setFont (font (9.0f, true));
            juce::String marks;
            if (st.probability < 100) marks << (int) st.probability << "% ";
            if (st.retrigs > 0) marks << "x" << (int) st.retrigs << " ";
            if (st.hasSlide()) marks << "~";
            g.drawText (marks.trim(), r.toNearestInt().reduced (3, 4), juce::Justification::centredBottom);
            if (st.hasLocks())
            {
                g.setColour (pink);
                g.fillEllipse (r.getRight() - 10.0f, r.getY() + 5.0f, 5.0f, 5.0f);
            }
            if (st.hasAccent())
            {
                g.setColour (juce::Colours::white);
                g.fillRect (r.getX() + 6.0f, r.getBottom() - 4.0f, r.getWidth() - 12.0f, 2.0f);
            }
        }
        paintMoveGhost (g, channel);

        g.setColour (dim);
        g.setFont (font (11.0f));
        g.drawText ("LENGTH " + juce::String (track.length) + "   SPEED " + speedName (track.speed) + "   SWING " + juce::String ((int) pattern.swing)
                        + "%   (change them in TRACK)",
                    36, 462, 520, 24, juce::Justification::centredLeft);
        g.setFont (font (10.5f));
        g.drawFittedText ("Click or drag: set steps  -  drag a set step: move it  -  right-click or right-drag: clear\n"
                          "shift-click: edit it in STEP  -  alt-click: its menu  -  the wheel: pages",
                          560, 458, 604, 34, juce::Justification::centredRight, 2, 0.85f);
    }
    label (g, "SHIFT", 560, 349, 44);

    if (! allTracks)
        paintMiddle (g);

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
    else if (bottomTab == 6)
        paintExternal (g);
    else
        paintLoop (g);

    // MIDI learn, or what happened to the project.
    g.setFont (font (10.5f, true));
    if (const auto target = processor.getMidiLearnTarget(); target.isNotEmpty())
    {
        auto* parameter = processor.getParameters().getParameter (target);
        g.setColour (pink);
        g.drawFittedText ("MIDI LEARN: move a control for " + (parameter != nullptr ? parameter->getName (40) : target)
                        + "  (Esc cancels)", 366, 44, 560, 15, juce::Justification::centredLeft, 1);
    }
    else if (projectMessage.isNotEmpty())
    {
        g.setColour (dim);
        g.drawFittedText (projectMessage, 366, 44, 560, 15, juce::Justification::centredLeft, 1);
    }
}

//==============================================================================
RhythmicAcidEditor::RhythmicAcidEditor (RhythmicAcidProcessor& p)
    : AudioProcessorEditor (p), processor (p), panel (p)
{
    addAndMakeVisible (panel);

    static constexpr const char* sectionNames[numSections] = { "TOP", "STEPS", "PLAY", "ALL" };
    for (int i = 0; i < numSections; ++i)
    {
        auto& b = sectionButtons[(size_t) i];
        b.setButtonText (sectionNames[i]);
        styleButton (b, lime);
        b.setRadioGroupId (91);
        b.setToggleState (i == section, juce::dontSendNotification);
        b.onClick = [this, i] { showSection (i); };
        addChildComponent (b);
    }

   #if JUCE_IOS || JUCE_ANDROID
    // A phone or tablet: the app's window fills the screen; resized() fits the panel to it (on a phone with the
    // compact layout), so nothing is cut off.
    setResizable (false, false);
    setSize (RhythmicAcidPanel::panelWidth / 2, RhythmicAcidPanel::panelHeight / 2);
   #else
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
   #endif
}

void RhythmicAcidEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);
}

void RhythmicAcidEditor::resized()
{
    const float width = (float) RhythmicAcidPanel::panelWidth, height = (float) RhythmicAcidPanel::panelHeight;
    auto area = getLocalBounds();
   #if JUCE_IOS || JUCE_ANDROID
    // Keep clear of a notch or rounded corners.
    if (auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
        area = display->safeAreaInsets.subtractedFrom (area);
   #endif

    // Whole, when that is big enough to touch; else the compact layout (a phone).
    const float whole = std::min ((float) area.getWidth() / width, (float) area.getHeight() / height);
    compact = compactAllowed && whole < 0.72f;
    for (int i = 0; i < numSections; ++i)
        sectionButtons[(size_t) i].setVisible (compact);
    if (compact)
    {
        auto rail = area.removeFromRight (juce::jlimit (64, 96, area.getWidth() / 12)).reduced (6, 8);
        const int gap = 8, h = (rail.getHeight() - gap * (numSections - 1)) / numSections;
        for (int i = 0; i < numSections; ++i)
        {
            sectionButtons[(size_t) i].setBounds (rail.removeFromTop (h));
            rail.removeFromTop (gap);
        }
    }
    viewArea = area;
    panel.setBounds (0, 0, RhythmicAcidPanel::panelWidth, RhythmicAcidPanel::panelHeight);
    viewY = targetY = topRowOf (section);
    placePanel();

   #if ! (JUCE_IOS || JUCE_ANDROID)
    if (! compact)
        processor.uiScale = whole;
   #endif
}

float RhythmicAcidEditor::topRowOf (int which) const noexcept
{
    // The panel's row at the top of the view for each part (panel coordinates), when it fills the width.
    const float scale = (float) viewArea.getWidth() / (float) RhythmicAcidPanel::panelWidth;
    const float shown = scale > 0.0f ? (float) viewArea.getHeight() / scale : 0.0f;
    const float lowest = std::max (0.0f, (float) RhythmicAcidPanel::panelHeight - shown);
    switch (which)
    {
        case sectionSteps: return juce::jlimit (0.0f, lowest, 250.0f);   // the channels, the sequencer and its page
        case sectionPlay:  return lowest;                                // down to the strip for playing
        case sectionTop:
        default:           return 0.0f;                                  // the transport, the screen and the patterns
    }
}

void RhythmicAcidEditor::placePanel()
{
    const float width = (float) RhythmicAcidPanel::panelWidth, height = (float) RhythmicAcidPanel::panelHeight;
    const auto area = viewArea.toFloat();
    if (! compact || section == sectionAll)
    {
        // As large as fits, keeping the panel's shape, in the middle (on a desktop the window keeps the shape itself).
        viewScale = std::min (area.getWidth() / width, area.getHeight() / height);
        panel.setTransform (juce::AffineTransform::scale (viewScale).translated (area.getX() + 0.5f * (area.getWidth() - width * viewScale),
                                                                                 area.getY() + 0.5f * (area.getHeight() - height * viewScale)));
        return;
    }
    viewScale = area.getWidth() / width;
    panel.setTransform (juce::AffineTransform::scale (viewScale).translated (area.getX(), area.getY() - viewY * viewScale));
}

void RhythmicAcidEditor::showSection (int which, bool animate)
{
    section = juce::jlimit (0, numSections - 1, which);
    for (int i = 0; i < numSections; ++i)
        sectionButtons[(size_t) i].setToggleState (i == section, juce::dontSendNotification);
    targetY = topRowOf (section);
    if (! animate || section == sectionAll || ! compact)
    {
        viewY = targetY;
        stopTimer();
        placePanel();
        return;
    }
    startTimerHz (60);
}

void RhythmicAcidEditor::timerCallback()
{
    // Glide to the part asked for.
    viewY += (targetY - viewY) * 0.3f;
    if (std::abs (targetY - viewY) < 0.5f)
    {
        viewY = targetY;
        stopTimer();
    }
    placePanel();
}

} // namespace oap::ui
