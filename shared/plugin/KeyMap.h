#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <memory>

namespace oap
{
/** What a key of the computer keyboard does in Rhythmic Acid. */
struct KeyAction
{
    enum Type { none, note, pad, select, play, record, octaveDown, octaveUp, undo, loop, repeat,
                pattern, step, parameter };   // (saved by number: only append)

    KeyAction() = default;
    KeyAction (Type t, int v = 0, juce::String tg = {}) : type (t), value (v), target (std::move (tg)) {}

    Type type = none;
    int value = 0;   // note: semitones above the keyboard octave's C; pad and select: the channel; repeat: 1 beat, 2 half bar, 3 bar;
                     // pattern: the pattern (0-15); step: the step button (0-15) of the page shown
    juce::String target;   // parameter: the parameter's ID (a button toggles, a held one is held, a menu steps on, a knob goes to the top while held)

    bool operator== (const KeyAction& o) const noexcept { return type == o.type && value == o.value && target == o.target; }
    bool operator!= (const KeyAction& o) const noexcept { return ! (*this == o); }

    /** A short label: "C", "D#+1", "KICK", "SELECT 5", "PLAY", "REC", "OCT -", "OCT +", "UNDO", "LOOP", "REPEAT 1/2",
        "A05", "STEP 3", or a parameter's ID in capitals. */
    juce::String describe() const;
};

/** Which key does what. Keys are named by the character they type in lower
    case ("a", "ş", ";"), or "space", "return", "tab". */
class KeyMap
{
public:
    KeyMap() { resetToDefault(); }

    /** The name of a pressed key, or "" for keys that belong to the host (with Cmd or Ctrl). */
    static juce::String keyName (const juce::KeyPress&);

    KeyAction find (const juce::String& key) const;
    void set (const juce::String& key, KeyAction);
    void resetToDefault();
    const std::map<juce::String, KeyAction>& all() const noexcept { return actions; }

    std::unique_ptr<juce::XmlElement> toXml() const;
    void fromXml (const juce::XmlElement*);   // nullptr: the default map

    /** The keys of a Turkish Q keyboard, row by row (for drawing it). */
    static const juce::StringArray& rows();

private:
    std::map<juce::String, KeyAction> actions;
};

} // namespace oap
