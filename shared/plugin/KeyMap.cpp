#include "KeyMap.h"

#include "groovebox/Channels.h"
#include "groovebox/Pattern.h"

namespace oap
{
juce::String KeyAction::describe() const
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    switch (type)
    {
        case note:       return juce::String (names[((value % 12) + 12) % 12]) + (value >= 12 ? "+" + juce::String (value / 12) : juce::String());
        case pad:        return groovebox::channelName (value);
        case select:     return "SELECT " + juce::String (value + 1);
        case play:       return "PLAY";
        case record:     return "REC";
        case octaveDown: return "OCT -";
        case octaveUp:   return "OCT +";
        case undo:       return "UNDO";
        case loop:       return "LOOP";
        case repeat:     return value <= 1 ? "REPEAT BEAT" : value == 2 ? "REPEAT 1/2" : "REPEAT BAR";
        case pattern:    return groovebox::patternName (value);
        case step:       return "STEP " + juce::String (value + 1);
        case parameter:  return target.toUpperCase();
        case none:
        default:         return {};
    }
}

juce::String KeyMap::keyName (const juce::KeyPress& key)
{
    if (key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown())
        return {};
    if (key.getKeyCode() == juce::KeyPress::spaceKey)  return "space";
    if (key.getKeyCode() == juce::KeyPress::returnKey) return "return";
    if (key.getKeyCode() == juce::KeyPress::tabKey)    return "tab";

    auto c = key.getTextCharacter();
    if (c == 0)
        c = (juce::juce_wchar) key.getKeyCode();
    if (c <= 32)
        return {};
    return juce::String::charToString (juce::CharacterFunctions::toLowerCase (c));
}

KeyAction KeyMap::find (const juce::String& key) const
{
    const auto it = actions.find (key);
    return it != actions.end() ? it->second : KeyAction {};
}

void KeyMap::set (const juce::String& key, KeyAction action)
{
    if (key.isEmpty())
        return;
    if (action.type == KeyAction::none)
        actions.erase (key);
    else
        actions[key] = action;
}

void KeyMap::resetToDefault()
{
    actions.clear();

    // Live's layout: the home row plays white keys, the row above the black keys. On
    // Turkish Q "ş" and "i" follow "l" (";" and "'" on US keyboards), then "ü" above.
    const std::pair<const char*, int> notes[] = { { "a", 0 }, { "w", 1 }, { "s", 2 }, { "e", 3 }, { "d", 4 }, { "f", 5 },
                                                  { "t", 6 }, { "g", 7 }, { "y", 8 }, { "h", 9 }, { "u", 10 }, { "j", 11 },
                                                  { "k", 12 }, { "o", 13 }, { "l", 14 }, { "p", 15 }, { ";", 16 }, { "'", 17 } };
    for (const auto& [key, value] : notes)
        actions[key] = { KeyAction::note, value };
    actions[juce::String::charToString ((juce::juce_wchar) 0x015f)] = { KeyAction::note, 16 };   // ş
    actions["i"] = { KeyAction::note, 17 };
    actions[juce::String::charToString ((juce::juce_wchar) 0x00fc)] = { KeyAction::note, 18 };   // ü

    const std::pair<const char*, int> pads[] = { { "z", 0 }, { "x", 1 }, { "c", 2 }, { "v", 3 }, { "b", 7 } };
    for (const auto& [key, channel] : pads)
        actions[key] = { KeyAction::pad, channel };
    for (int c = 0; c < 10; ++c)   // 1-9, then 0 for the tenth
        actions[juce::String ((c + 1) % 10)] = { KeyAction::select, c };

    actions["space"] = { KeyAction::play, 0 };
    actions["return"] = { KeyAction::record, 0 };
    actions["n"] = { KeyAction::octaveDown, 0 };
    actions["m"] = { KeyAction::octaveUp, 0 };

    // Looping: Q is the loop switch, R takes the last recording back; the keys after M repeat the
    // last beat, half bar and bar while held (Turkish Q: ö ç . - US: , . /).
    actions["q"] = { KeyAction::loop, 0 };
    actions["r"] = { KeyAction::undo, 0 };
    actions[juce::String::charToString ((juce::juce_wchar) 0x00f6)] = { KeyAction::repeat, 1 };   // ö
    actions[juce::String::charToString ((juce::juce_wchar) 0x00e7)] = { KeyAction::repeat, 2 };   // ç
    actions[","] = { KeyAction::repeat, 1 };
    actions["."] = { KeyAction::repeat, 3 };
    actions["/"] = { KeyAction::repeat, 3 };
}

std::unique_ptr<juce::XmlElement> KeyMap::toXml() const
{
    auto xml = std::make_unique<juce::XmlElement> ("KeyMap");
    for (const auto& [key, action] : actions)
    {
        auto* k = xml->createNewChildElement ("Key");
        k->setAttribute ("name", key);
        k->setAttribute ("type", (int) action.type);
        k->setAttribute ("value", action.value);
        if (action.target.isNotEmpty())
            k->setAttribute ("target", action.target);
    }
    return xml;
}

void KeyMap::fromXml (const juce::XmlElement* xml)
{
    if (xml == nullptr || ! xml->hasTagName ("KeyMap"))
    {
        resetToDefault();
        return;
    }
    actions.clear();
    for (const auto* k : xml->getChildWithTagNameIterator ("Key"))
    {
        const int type = k->getIntAttribute ("type");
        if (type > KeyAction::none && type <= KeyAction::parameter)
            set (k->getStringAttribute ("name"), { (KeyAction::Type) type, k->getIntAttribute ("value"), k->getStringAttribute ("target") });
    }
}

const juce::StringArray& KeyMap::rows()
{
    static const juce::StringArray layout = []
    {
        const auto s = [] (int c) { return juce::String::charToString ((juce::juce_wchar) c); };
        juce::StringArray r;
        r.add (juce::StringArray { "1", "2", "3", "4", "5", "6", "7", "8", "9", "0" }.joinIntoString (" "));
        r.add (juce::StringArray { "q", "w", "e", "r", "t", "y", "u", s (0x0131), "o", "p", s (0x011f), s (0x00fc) }.joinIntoString (" "));
        r.add (juce::StringArray { "a", "s", "d", "f", "g", "h", "j", "k", "l", s (0x015f), "i" }.joinIntoString (" "));
        r.add (juce::StringArray { "z", "x", "c", "v", "b", "n", "m", s (0x00f6), s (0x00e7), "." }.joinIntoString (" "));
        return r;
    }();
    return layout;
}

} // namespace oap
