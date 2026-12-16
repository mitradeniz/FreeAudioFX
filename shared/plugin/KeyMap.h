#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <memory>

namespace oap
{
/** What a key of the computer keyboard does in Rhythmic Acid. */
struct KeyAction
{
    enum Type { none, note, pad, select, play, record, octaveDown, octaveUp, undo, loop, repeat };   // (saved by number: only append)

    Type type = none;
    int value = 0;   // note: semitones above the keyboard octave's C; pad and select: the channel; repeat: 1 beat, 2 half bar, 3 bar

    bool operator== (const KeyAction& o) const noexcept { return type == o.type && value == o.value; }
    bool operator!= (const KeyAction& o) const noexcept { return ! (*this == o); }

    /** A short label: "C", "D#+1", "KICK", "SELECT 5", "PLAY", "REC", "OCT -", "OCT +", "UNDO", "LOOP", "REPEAT 1/2". */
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
