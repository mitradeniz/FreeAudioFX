// Tests for the Rhythmic Acid plugin: its buses and parameters as a host sees
// them, the channels' own outputs and the fallback to the main mix, MIDI in and
// out, program changes, the computer keyboard, the sidechain, the own clock,
// patterns (editing while audio runs, changing pattern on the bar), the saved
// state with its patterns, and the editor.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginSuites.h"
#include "TestFramework.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "plugin/RhythmicAcidProcessor.h"
#include "ui/RhythmicAcidEditor.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <thread>
#include <atomic>
#include <string>
#include <vector>

using testing::check;
using testing::section;

namespace
{
using oap::RhythmicAcidProcessor;

/** A host's transport. */
struct PlayHead : juce::AudioPlayHead
{
    bool playing = true, hasTempo = true;
    double bpm = 120.0, beat = 0.0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        if (hasTempo)
            info.setBpm (bpm);
        info.setIsPlaying (playing);
        if (playing)
            info.setPpqPosition (beat);
        return info;
    }
};

/** Runs the plugin block by block on the calling thread and keeps per-bus peaks. */
struct Rig
{
    explicit Rig (RhythmicAcidProcessor& p, int block = 512) : plugin (p), blockSize (block)
    {
        plugin.setPlayHead (&head);
        plugin.prepareToPlay (rate, blockSize);
        buffer.setSize (juce::jmax (plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()), blockSize);
        peaks.assign ((size_t) plugin.getBusCount (false), 0.0f);
    }

    ~Rig() { plugin.setPlayHead (nullptr); }

    void run (double seconds, std::function<float (std::int64_t)> sidechain = {})
    {
        const auto total = (std::int64_t) std::llround (seconds * rate);
        for (std::int64_t done = 0; done < total; done += blockSize)
        {
            buffer.clear();
            if (sidechain && plugin.isSidechainEnabled())
            {
                auto in = plugin.getBusBuffer (buffer, true, 0);
                for (int c = 0; c < in.getNumChannels(); ++c)
                    for (int i = 0; i < blockSize; ++i)
                        in.setSample (c, i, sidechain (samples + i));
            }

            juce::MidiBuffer midi;
            for (const auto& e : midiIn)
                if (e.second >= samples && e.second < samples + blockSize)
                    midi.addEvent (e.first, (int) (e.second - samples));

            plugin.processBlock (buffer, midi);

            for (const auto m : midi)
                midiOut.push_back ({ m.getMessage(), samples + m.samplePosition });

            for (int b = 0; b < plugin.getBusCount (false); ++b)
            {
                if (! plugin.getBus (false, b)->isEnabled())
                    continue;
                auto bus = plugin.getBusBuffer (buffer, false, b);
                for (int c = 0; c < bus.getNumChannels(); ++c)
                {
                    const auto range = juce::FloatVectorOperations::findMinAndMax (bus.getReadPointer (c), blockSize);
                    finite = finite && std::isfinite (range.getStart()) && std::isfinite (range.getEnd());
                    peaks[(size_t) b] = juce::jmax (peaks[(size_t) b], -range.getStart(), range.getEnd());
                }
            }

            samples += blockSize;
            head.beat += blockSize / rate * head.bpm / 60.0;
        }
    }

    void resetPeaks() { std::fill (peaks.begin(), peaks.end(), 0.0f); }

    RhythmicAcidProcessor& plugin;
    PlayHead head;
    const double rate = 48000.0;
    const int blockSize;
    juce::AudioBuffer<float> buffer;
    std::int64_t samples = 0;
    std::vector<float> peaks;
    bool finite = true;
    std::vector<std::pair<juce::MidiMessage, std::int64_t>> midiIn, midiOut;
};

void setParameter (RhythmicAcidProcessor& p, const juce::String& id, float value)
{
    if (auto* parameter = p.getParameters().getParameter (id))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
}

float parameterValue (RhythmicAcidProcessor& p, const juce::String& id)
{
    return p.getParameters().getRawParameterValue (id)->load();
}

//==============================================================================
void testLayout()
{
    section ("Rhythmic Acid plugin: buses and parameters");

    RhythmicAcidProcessor p;
    check (p.getBusCount (true) == 1 && p.getBus (true, 0)->getName() == "Sidechain", "one input: the sidechain");
    check (p.getBusCount (false) == 13 && p.getBus (false, 0)->getName() == "Main"
               && p.getBus (false, 1)->getName() == "Kick" && p.getBus (false, 8)->getName() == "Sampler"
               && p.getBus (false, 12)->getName() == "Channel 12",
           "13 stereo outputs: the main mix and one per channel (12, fixed for later)");
    check (p.getTotalNumOutputChannels() == 26 && p.acceptsMidi() && p.producesMidi(), "26 output channels, MIDI in and out");

    bool allThere = p.getParameters().getParameter ("master") != nullptr && p.getParameters().getParameter ("tempo") != nullptr;
    for (int c = 0; c < RhythmicAcidProcessor::numChannels; ++c)
        for (const auto& id : { RhythmicAcidProcessor::levelId (c), RhythmicAcidProcessor::panId (c),
                                RhythmicAcidProcessor::muteId (c), RhythmicAcidProcessor::outputId (c) })
            allThere = allThere && p.getParameters().getParameter (id) != nullptr;
    for (int c = 0; c < RhythmicAcidProcessor::numChannels; ++c)
        for (int k = 0; k < oap::groovebox::numParams; ++k)
            allThere = allThere && p.getParameters().getParameter (RhythmicAcidProcessor::paramId (c, k)) != nullptr;
    check (allThere && p.getParameters().processor.getParameters().size() == 267,
           "267 parameters: 20 sound settings, mute and output for 12 channels, master, tempo, pattern");

    // Normalised host values are exactly the engine's, and every channel starts at its own defaults.
    bool defaults = true;
    for (int c = 0; c < oap::groovebox::activeChannels; ++c)
        for (int k = 0; k < oap::groovebox::numParams; ++k)
            defaults = defaults && std::abs (p.getParameters().getParameter (RhythmicAcidProcessor::paramId (c, k))->getValue()
                                             - oap::groovebox::defaultValue (k, c)) < 2.0e-3f;
    check (defaults, "every sound setting starts at its channel's default (the acid line darker, the pad slower ...)");

    juce::AudioProcessor::BusesLayout layout = p.getBusesLayout();
    layout.outputBuses.getReference (3) = juce::AudioChannelSet::disabled();
    layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
    check (p.checkBusesLayoutSupported (layout), "channel outputs can be switched off, the sidechain can be mono");
    layout.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
    check (! p.checkBusesLayoutSupported (layout), "the main output stays stereo");
}

void testOutputs()
{
    section ("Rhythmic Acid plugin: outputs");

    RhythmicAcidProcessor p;
    Rig rig (p);
    rig.run (2.1);
    check (rig.peaks[0] > 0.1f && rig.finite, "the test pattern plays on the main output");
    bool othersSilent = true;
    for (size_t b = 1; b < rig.peaks.size(); ++b)
        othersSilent = othersSilent && rig.peaks[b] == 0.0f;
    check (othersSilent, "channels start on the main mix: their own outputs stay silent");

    setParameter (p, RhythmicAcidProcessor::outputId (0), 1.0f); // kick: own output
    rig.resetPeaks();
    rig.run (2.0);
    check (rig.peaks[1] > 0.3f, "the kick moves to its own output");

    // The host switches the kick's output off: the kick returns to the main mix.
    auto layout = p.getBusesLayout();
    layout.outputBuses.getReference (1) = juce::AudioChannelSet::disabled();
    p.releaseResources();
    check (p.setBusesLayout (layout), "(the host switches the kick's output off)");
    Rig after (p);
    setParameter (p, RhythmicAcidProcessor::muteId (1), 1.0f);
    for (int c = 2; c < 8; ++c)
        setParameter (p, RhythmicAcidProcessor::muteId (c), 1.0f);
    after.run (0.2);
    check (! p.isChannelBusEnabled (0) && after.peaks[0] > 0.3f, "and plays on the main mix again");
}

void testMidi()
{
    section ("Rhythmic Acid plugin: MIDI in and out, computer keyboard");

    RhythmicAcidProcessor p;
    Rig rig (p);
    rig.head.playing = false;
    rig.midiIn = { { juce::MidiMessage::noteOn (1, 69, (juce::uint8) 100), 1000 },
                   { juce::MidiMessage::noteOff (1, 69), 6000 } };
    rig.run (0.5);
    const auto monitor = p.getMidiMonitor();
    check (rig.peaks[0] > 0.1f && monitor.lastNote == 69 && monitor.received == 1, "a MIDI note plays, and the monitor shows it");
    check (rig.midiOut.empty() && monitor.sent == 0, "nothing goes out while the MIDI out test is off");

    RhythmicAcidProcessor q;
    q.selectPattern (oap::groovebox::numPatterns - 1); // the channel test pattern
    q.setMidiOutTest (true);
    Rig out (q);
    out.run (1.99); // one bar
    int ons = 0, offs = 0;
    bool channelsRight = true;
    for (const auto& m : out.midiOut)
    {
        if (m.first.isNoteOn())
        {
            ++ons;
            const int ch = m.first.getChannel();
            channelsRight = channelsRight && ch >= 1 && ch <= 8 && m.first.getNoteNumber() == oap::groovebox::defaultNote (ch - 1)
                         && m.second == (std::int64_t) (ch - 1) * 12000;
        }
        else if (m.first.isNoteOff())
        {
            ++offs;
        }
    }
    check (ons == 8 && channelsRight, "the MIDI out test sends a note on every step, MIDI channel = channel, on the exact sample");
    check (offs == 8, "and every note is ended, also across blocks");

    // Computer keyboard
    RhythmicAcidProcessor k;
    Rig keys (k);
    keys.head.playing = false;
    keys.run (0.1);
    check (keys.peaks[0] == 0.0f, "(silent before a key)");
    k.playKeyNote (64, 0.8f, true);
    keys.run (0.1);
    check (keys.peaks[0] > 0.05f, "a key from the editor plays a note in the next block");

    check (oap::ui::RhythmicAcidEditor::noteForKey (juce::KeyPress ('a')) == 60
               && oap::ui::RhythmicAcidEditor::noteForKey (juce::KeyPress ('w')) == 61
               && oap::ui::RhythmicAcidEditor::noteForKey (juce::KeyPress ('z')) == 36
               && oap::ui::RhythmicAcidEditor::noteForKey (juce::KeyPress (0, juce::ModifierKeys(), (juce::juce_wchar) 0x015f)) == 76
               && oap::ui::RhythmicAcidEditor::noteForKey (juce::KeyPress ('q')) == -1,
           "keys follow Live's layout (A = C3), Turkish letters included");
    check (oap::ui::RhythmicAcidEditor::noteForKey (juce::KeyPress ('s', juce::ModifierKeys::commandModifier, 's')) == -1,
           "shortcuts with Cmd or Ctrl are left to the host");
}

void testClockAndSidechain()
{
    section ("Rhythmic Acid plugin: own clock and sidechain");

    RhythmicAcidProcessor p;
    Rig rig (p);
    rig.head.playing = false;
    rig.run (1.0);
    check (rig.peaks[0] == 0.0f && ! p.getTransport().clockRunning, "host stopped: silence");

    p.setOwnClockRunning (true);
    setParameter (p, "tempo", 100.0f);
    rig.head.hasTempo = false;
    rig.run (1.0);
    const auto t = p.getTransport();
    check (rig.peaks[0] > 0.1f && t.ownClock && std::abs (t.bpm - 100.0) < 0.01, "the own clock plays at the Tempo control without a host tempo");

    rig.head.hasTempo = true;
    rig.head.bpm = 140.0;
    rig.run (0.2);
    check (std::abs (p.getTransport().bpm - 140.0) < 0.01, "and at the host's tempo when the host has one");

    RhythmicAcidProcessor s;
    Rig side (s);
    side.head.playing = false;
    side.run (0.3, [] (std::int64_t i) { return 0.4f * (float) std::sin (0.03 * (double) i); });
    check (std::abs (s.takeSidechainPeak() - 0.4f) < 0.01f, "the sidechain level arrives");
    check (side.peaks[0] == 0.0f, "and the sidechain is not passed through to the outputs");
}

void testState()
{
    section ("Rhythmic Acid plugin: saved state");

    RhythmicAcidProcessor a;
    setParameter (a, RhythmicAcidProcessor::levelId (4), -9.5f);
    setParameter (a, RhythmicAcidProcessor::panId (2), -40.0f);
    setParameter (a, RhythmicAcidProcessor::muteId (6), 1.0f);
    setParameter (a, RhythmicAcidProcessor::outputId (11), 1.0f);
    setParameter (a, "tempo", 133.0f);
    juce::MemoryBlock state;
    a.getStateInformation (state);

    RhythmicAcidProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());
    check (std::abs (parameterValue (b, RhythmicAcidProcessor::levelId (4)) + 9.5f) < 0.01f
               && parameterValue (b, RhythmicAcidProcessor::panId (2)) == -40.0f
               && parameterValue (b, RhythmicAcidProcessor::muteId (6)) > 0.5f
               && parameterValue (b, RhythmicAcidProcessor::outputId (11)) > 0.5f
               && std::abs (parameterValue (b, "tempo") - 133.0f) < 0.01f,
           "every parameter comes back");

    RhythmicAcidProcessor c;
    const char junk[] = "not a state";
    c.setStateInformation (junk, (int) sizeof (junk));
    c.setStateInformation (nullptr, 0);
    check (parameterValue (c, "tempo") == 120.0f, "a broken state is ignored");
}

void testPatterns()
{
    section ("Rhythmic Acid plugin: patterns");

    using namespace oap::groovebox;

    // Editing while audio runs reaches the sequencer.
    RhythmicAcidProcessor p;
    p.selectPattern (2); // empty
    Rig rig (p);
    rig.run (1.0);
    check (rig.peaks[0] == 0.0f, "an empty pattern is silent");
    p.editPattern (2, [] (Pattern& pt) { pt.tracks[0].steps[0].setFlag (Step::trigFlag, true); });
    rig.resetPeaks();
    rig.run (2.1);
    check (rig.peaks[0] > 0.3f, "a step set from the message thread plays");

    // The Pattern parameter waits for the bar.
    RhythmicAcidProcessor q;
    Rig bars (q);
    bars.run (0.75);  // 1.5 beats in
    q.selectPattern (5);
    bars.run (0.05);
    const bool waiting = q.getQueuedPattern() == 5 && q.getPlayingPattern() == 0;
    bars.run (1.4);
    check (waiting && q.getPlayingPattern() == 5 && q.getQueuedPattern() == -1, "a new pattern starts on the next bar");

    // A MIDI program change chooses the pattern too.
    RhythmicAcidProcessor r;
    Rig program (r);
    program.head.playing = false;
    program.midiIn = { { juce::MidiMessage::programChange (1, 7), 10 } };
    program.run (0.05);
    check (r.getPlayingPattern() == 7, "program change 8 plays A08 (taken straight away with the clock stopped)");

    // Many edits while audio runs: every copy of the bank is handed over and freed safely.
    RhythmicAcidProcessor t;
    Rig busy (t);
    std::atomic<bool> stop { false };
    std::thread audio ([&busy, &stop] { while (! stop) busy.run (0.01); });
    for (int i = 0; i < 400; ++i)
        t.editPattern (i % numPatterns, [i] (Pattern& pt) { pt.tracks[(size_t) (i % 8)].steps[(size_t) (i % 16)].setFlag (Step::trigFlag, i % 3 != 0); });
    stop = true;
    audio.join();
    check (busy.finite, "400 edits while audio runs");
}

void testPatternState()
{
    section ("Rhythmic Acid plugin: patterns are saved with the project");

    using namespace oap::groovebox;
    RhythmicAcidProcessor a;
    a.editPattern (3, [] (Pattern& pt)
    {
        pt.swing = 66;
        auto& s = pt.tracks[4].steps[9];
        s.setFlag (Step::trigFlag, true);
        s.note = 52;
        s.setLock (paramTune, 0.75f);
        pt.tracks[4].length = 23;
    });
    a.selectPattern (3);
    juce::MemoryBlock state;
    a.getStateInformation (state);

    RhythmicAcidProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());
    Pattern x, y;
    a.copyPattern (3, x);
    b.copyPattern (3, y);
    bool same = x.swing == y.swing && b.getSelectedPattern() == 3;
    for (int c = 0; c < maxChannels; ++c)
    {
        same = same && x.tracks[(size_t) c].length == y.tracks[(size_t) c].length;
        for (int i = 0; i < maxSteps; ++i)
            same = same && x.tracks[(size_t) c].steps[(size_t) i] == y.tracks[(size_t) c].steps[(size_t) i];
    }
    check (same, "patterns and the chosen pattern come back");

    // A phase 0 project (no patterns saved) gets the default bank.
    juce::XmlElement old ("RhythmicAcid");
    old.setAttribute ("version", 1);
    old.addChildElement (b.getParameters().copyState().createXml().release());
    juce::MemoryBlock oldState;
    juce::AudioProcessor::copyXmlToBinary (old, oldState);
    b.setStateInformation (oldState.getData(), (int) oldState.getSize());
    Pattern demo;
    b.copyPattern (0, demo);
    check (demo.tracks[0].steps[0].hasTrig() && demo.tracks[4].steps[0].hasTrig(), "an older project without patterns gets the demo bank");
}

void testEditor()
{
    section ("Rhythmic Acid plugin: editor");

    RhythmicAcidProcessor p;
    Rig rig (p);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    auto* view = dynamic_cast<oap::ui::RhythmicAcidEditor*> (editor.get());
    check (view != nullptr, "the editor opens");
    if (view == nullptr)
        return;

    rig.run (1.0);
    view->refresh();
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    std::vector<juce::uint32> seen;
    for (int y = 0; y < image.getHeight(); y += 3)
        for (int x = 0; x < image.getWidth(); x += 3)
        {
            const auto argb = image.getPixelAt (x, y).getARGB();
            if (std::find (seen.begin(), seen.end(), argb) == seen.end() && seen.size() < 2000)
                seen.push_back (argb);
        }
    check (seen.size() > 100, "it draws the test panel");

    rig.head.playing = false;
    rig.run (2.0);
    rig.resetPeaks();
    check (view->keyPressed (juce::KeyPress ('d', juce::ModifierKeys(), 'd')), "a mapped key is taken");
    rig.run (0.1);
    check (rig.peaks[0] > 0.05f && p.lastKey.contains ("E3"), "and plays E3");
    check (! view->keyPressed (juce::KeyPress ('q', juce::ModifierKeys(), 'q')), "an unmapped key is passed on");

    const bool clockBefore = p.getOwnClockRunning();
    view->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
    check (p.getOwnClockRunning() != clockBefore, "space starts the own clock");

    view->selectChannel (0);
    const bool before = [&p] { oap::groovebox::Pattern pt; p.copyPattern (p.getSelectedPattern(), pt); return pt.tracks[0].steps[1].hasTrig(); }();
    view->clickStep (1);
    const bool after = [&p] { oap::groovebox::Pattern pt; p.copyPattern (p.getSelectedPattern(), pt); return pt.tracks[0].steps[1].hasTrig(); }();
    check (before != after && view->getSelectedStep() == 1, "clicking a step sets or clears it in the pattern");

    p.editorBeingDeleted (editor.get());
    editor.reset();
    rig.run (0.1);
    check (rig.finite, "and closes again while audio runs");
}
} // namespace

//==============================================================================
void runRhythmicAcidPluginTests()
{
    testLayout();
    testOutputs();
    testMidi();
    testClockAndSidechain();
    testState();
    testPatterns();
    testPatternState();
    testEditor();
}
