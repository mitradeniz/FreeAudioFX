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
                                RhythmicAcidProcessor::muteId (c), RhythmicAcidProcessor::outputId (c), RhythmicAcidProcessor::soloId (c) })
            allThere = allThere && p.getParameters().getParameter (id) != nullptr;
    for (int c = 0; c < RhythmicAcidProcessor::numChannels; ++c)
        for (int k = 0; k < oap::groovebox::numParams; ++k)
            allThere = allThere && p.getParameters().getParameter (RhythmicAcidProcessor::paramId (c, k)) != nullptr;
    for (const auto* id : RhythmicAcidProcessor::mixIds)
        allThere = allThere && p.getParameters().getParameter (id) != nullptr;
    for (const auto* id : RhythmicAcidProcessor::loopIds)
        allThere = allThere && p.getParameters().getParameter (id) != nullptr;
    check (allThere && p.getParameters().processor.getParameters().size() == 433,
           "433 parameters: 26 sound settings, mute, output, solo, outside-only and instrument for 12 channels, master, tempo, pattern, 18 for the mix (quality and ceiling too), 5 for playing live, 9 for funny mode, 13 for performing, 6 for outside gear, 7 for looping");
    check (p.getParameters().getParameter ("quality")->getCurrentValueAsText() == "High"
               && p.getParameters().getParameter ("ceiling")->getCurrentValueAsText() == "-0.2 dB",
           "quality starts at High (the sound as it always was), the limiter's ceiling at -0.2 dB");
    check (p.getParameters().getParameter ("tight_low")->getValue() > 0.5f
               && p.getParameters().getParameter (RhythmicAcidProcessor::paramId (0, oap::groovebox::paramModel))->getCurrentValueAsText() == "Classic"
               && p.getParameters().getParameter (RhythmicAcidProcessor::paramId (5, oap::groovebox::paramModel))->getCurrentValueAsText() == "Saw",
           "tight lows are on from the start; the kick and the bass have models (Classic, Saw)");

    // The mix's defaults reach the engine as its own defaults.
    {
        const oap::groovebox::MixSettings d;
        const auto value = [&p] (const char* id) { return p.getParameters().getRawParameterValue (id)->load(); };
        check (juce::roundToInt (value ("delay_type")) == d.delayType && juce::roundToInt (value ("reverb_type")) == d.reverbType
                   && std::abs (value ("delay_feedback") / 100.0f - d.delayFeedback) < 1.0e-4f && value ("limiter") > 0.5f
                   && value ("input_level") <= -59.9f && std::abs (value ("duck_release") / 1000.0f - d.duckRelease) < 1.0e-3f,
               "the mix starts at the engine's defaults, with the input channel off");
    }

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
            const std::int64_t step = ch <= 8 ? 2 * (ch - 1) : 2 * (ch - 9) + 1;   // the eight on the even steps, then 2, 4, 6
            channelsRight = channelsRight && ch >= 1 && ch <= oap::groovebox::activeChannels
                         && m.first.getNoteNumber() == oap::groovebox::defaultNote (ch - 1) && m.second == step * 6000;
        }
        else if (m.first.isNoteOff())
        {
            ++offs;
        }
    }
    check (ons == oap::groovebox::activeChannels && channelsRight, "the MIDI out test sends a note on every step, MIDI channel = channel, on the exact sample");
    check (offs == oap::groovebox::activeChannels, "and every note is ended, also across blocks");

    // Computer keyboard
    RhythmicAcidProcessor k;
    Rig keys (k);
    keys.head.playing = false;
    keys.run (0.1);
    check (keys.peaks[0] == 0.0f, "(silent before a key)");
    k.playKeyNote (64, 0.8f, true);
    keys.run (0.1);
    check (keys.peaks[0] > 0.05f, "a key from the editor plays a note in the next block");

    using oap::KeyAction;
    using oap::KeyMap;
    const KeyMap map;
    const auto action = [&map] (const juce::KeyPress& key) { return map.find (KeyMap::keyName (key)); };
    check (action (juce::KeyPress ('a', juce::ModifierKeys(), 'a')) == KeyAction { KeyAction::note, 0 }
               && action (juce::KeyPress ('w', juce::ModifierKeys(), 'w')) == KeyAction { KeyAction::note, 1 }
               && action (juce::KeyPress (0, juce::ModifierKeys(), (juce::juce_wchar) 0x015f)) == KeyAction { KeyAction::note, 16 }
               && action (juce::KeyPress ('z', juce::ModifierKeys(), 'z')) == KeyAction { KeyAction::pad, 0 }
               && action (juce::KeyPress ('3', juce::ModifierKeys(), '3')) == KeyAction { KeyAction::select, 2 }
               && action (juce::KeyPress (juce::KeyPress::spaceKey)).type == KeyAction::play
               && action (juce::KeyPress ('q', juce::ModifierKeys(), 'q')).type == KeyAction::loop
               && action (juce::KeyPress ('r', juce::ModifierKeys(), 'r')).type == KeyAction::undo
               && action (juce::KeyPress (0, juce::ModifierKeys(), (juce::juce_wchar) 0x00f6)) == KeyAction { KeyAction::repeat, 1 }
               && action (juce::KeyPress (0, juce::ModifierKeys(), (juce::juce_wchar) 0x00e7)) == KeyAction { KeyAction::repeat, 2 }
               && action (juce::KeyPress ('.', juce::ModifierKeys(), '.')) == KeyAction { KeyAction::repeat, 3 }
               && action (juce::KeyPress ('[', juce::ModifierKeys(), '[')).type == KeyAction::none,
           "the default key map: Live's note layout (Turkish letters included), pads, channel select, play, loop, undo, repeats");
    check (KeyMap::keyName (juce::KeyPress ('s', juce::ModifierKeys::commandModifier, 's')).isEmpty(),
           "shortcuts with Cmd or Ctrl are left to the host");

    // A changed key map is saved with the project.
    {
        RhythmicAcidProcessor a, b;
        a.keyMap.set ("q", { KeyAction::record, 0 });
        a.keyMap.set ("a", {});
        a.keyOctave = -1;
        juce::MemoryBlock state;
        a.getStateInformation (state);
        b.setStateInformation (state.getData(), (int) state.getSize());
        check (b.keyMap.find ("q").type == KeyAction::record && b.keyMap.find ("a").type == KeyAction::none && b.keyOctave == -1,
               "a changed key map and the keyboard octave come back with the project");
    }

    // A note for a channel plays that channel, whatever the zones say.
    {
        RhythmicAcidProcessor d;
        setParameter (d, RhythmicAcidProcessor::outputId (5), 1.0f);
        Rig direct (d);
        direct.head.playing = false;
        d.playKeyNote (72, 0.8f, true, 5);
        direct.run (0.1);
        check (direct.peaks[6] > 0.02f && direct.peaks[0] == 0.0f, "a key for the bass plays the bass on its own output");
    }
}

void testLive()
{
    section ("Rhythmic Acid plugin: live recording, MIDI learn, projects");

    using namespace oap::groovebox;
    // Live recording: a note played while the clock runs lands in the playing pattern.
    {
        RhythmicAcidProcessor p;
        p.editPattern (0, [] (Pattern& pt) { pt.clear(); });
        setParameter (p, "record", 1.0f);
        Rig rig (p);
        rig.head.beat = 0.0;
        rig.midiIn = { { juce::MidiMessage::noteOn (1, 52, (juce::uint8) 90), 12000 + 100 }, { juce::MidiMessage::noteOff (1, 52), 12000 + 3000 } };
        rig.run (0.5);
        p.collectRecordedSteps();
        Pattern pt;
        p.copyPattern (0, pt);
        const auto& step = pt.tracks[5].steps[2];
        check (step.hasTrig() && step.note == 52 && step.velocity == 90 && step.length == 12 && step.micro == 0,
               "a bass note played on step 3 is recorded there, quantized, with its velocity and length");
    }

    // MIDI learn: the next controller moves the parameter, and keeps moving it.
    {
        RhythmicAcidProcessor p;
        const auto cutoff = RhythmicAcidProcessor::paramId (4, paramCutoff);
        p.startMidiLearn (cutoff);
        Rig rig (p);
        rig.head.playing = false;
        rig.midiIn = { { juce::MidiMessage::controllerEvent (1, 74, 127), 0 } };
        rig.run (0.02);
        p.applyMidiControllers();
        const float high = p.getParameters().getParameter (cutoff)->getValue();
        rig.midiIn = { { juce::MidiMessage::controllerEvent (1, 74, 0), rig.samples } };
        rig.run (0.02);
        p.applyMidiControllers();
        const float low = p.getParameters().getParameter (cutoff)->getValue();
        check (p.getMidiMapping (cutoff) == "CC 74" && p.getMidiLearnTarget().isEmpty() && high > 0.99f && low < 0.01f,
               "MIDI learn: CC 74 now moves the acid cutoff");

        juce::MemoryBlock state;
        p.getStateInformation (state);
        RhythmicAcidProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.getMidiMapping (cutoff) == "CC 74", "MIDI mappings are saved with the project");
        q.forgetMidi (cutoff);
        check (q.getMidiMapping (cutoff).isEmpty(), "and can be forgotten");
    }

    // Projects as files.
    {
        RhythmicAcidProcessor p;
        p.editPattern (5, [] (Pattern& pt) { pt.swing = 70; });
        setParameter (p, "scale_lock", 1.0f);
        const auto file = juce::File::createTempFile (RhythmicAcidProcessor::projectExtension);
        const bool saved = p.saveProject (file);
        RhythmicAcidProcessor q;
        juce::String error;
        const bool opened = q.loadProject (file, error);
        Pattern pt;
        q.copyPattern (5, pt);
        check (saved && opened && pt.swing == 70 && q.getParameters().getRawParameterValue ("scale_lock")->load() > 0.5f,
               "a project saved to a file opens again with its patterns and settings");
        const auto junk = juce::File::createTempFile (".txt");
        junk.replaceWithText ("not a project");
        check (! q.loadProject (junk, error) && error.isNotEmpty(), "a file that is not a project is refused, with a reason");
        file.deleteFile();
        junk.deleteFile();
    }
}

void testMidiChannels()
{
    section ("Rhythmic Acid plugin: MIDI channels");

    // MIDI channel 9 plays the RAVE channel directly, at the note's own pitch.
    RhythmicAcidProcessor p;
    setParameter (p, RhythmicAcidProcessor::outputId (8), 1.0f);
    Rig rig (p);
    rig.head.playing = false;
    rig.midiIn = { { juce::MidiMessage::noteOn (9, 40, (juce::uint8) 100), 0 } };
    rig.run (0.2);
    check (rig.peaks[9] > 0.02f && rig.peaks[0] == 0.0f, "MIDI channel 9 plays the RAVE channel, whatever the note's zone");

    // All Notes Off (a panic) ends a held pad note.
    RhythmicAcidProcessor q;
    setParameter (q, RhythmicAcidProcessor::outputId (6), 1.0f);
    Rig held (q);
    held.head.playing = false;
    held.midiIn = { { juce::MidiMessage::noteOn (7, 64, (juce::uint8) 100), 0 }, { juce::MidiMessage::allNotesOff (7), 24000 } };
    held.run (0.4);
    const float sounding = held.peaks[7];
    held.run (2.0);
    held.resetPeaks();
    held.run (0.5);
    check (sounding > 0.02f && held.peaks[7] < 1.0e-4f, "MIDI All Notes Off ends a held note (a panic)");
}

void testExternal()
{
    section ("Rhythmic Acid plugin: outside gear");

    // MIDI thru passes what comes in.
    {
        RhythmicAcidProcessor p;
        setParameter (p, "midi_thru", 1.0f);
        Rig rig (p);
        rig.head.playing = false;
        rig.midiIn = { { juce::MidiMessage::controllerEvent (3, 20, 64), 100 } };
        rig.run (0.02);
        check (rig.midiOut.size() == 1 && rig.midiOut[0].first.isController() && rig.midiOut[0].second == 100, "MIDI thru passes MIDI on, on its sample");
    }

    // MIDI clock out: start, then 24 ticks to the beat on their samples (120 BPM: 1000 samples apart).
    {
        RhythmicAcidProcessor p;
        setParameter (p, "clock_out", 1.0f);
        Rig rig (p);
        rig.run (0.5);
        int ticks = 0, starts = 0;
        bool spaced = true;
        std::int64_t last = -1;
        for (const auto& m : rig.midiOut)
        {
            if (m.first.isMidiStart())
                ++starts;
            if (m.first.isMidiClock())
            {
                spaced = spaced && (last < 0 || m.second - last == 1000);
                last = m.second;
                ticks += m.second < 24000 ? 1 : 0;   // the first beat
            }
        }
        check (starts == 1 && ticks == 24 && spaced, "MIDI clock out: a start, then 24 ticks a beat, 1000 samples apart at 120 BPM");
        rig.head.playing = false;
        rig.midiOut.clear();
        rig.run (0.02);
        check (rig.midiOut.size() == 1 && rig.midiOut[0].first.isMidiStop(), "and a stop when the transport stops");
    }

    // MIDI clock in: the sequencer follows an outside clock at 120 BPM.
    {
        RhythmicAcidProcessor p;
        p.selectPattern (oap::groovebox::numPatterns - 1);
        setParameter (p, "clock_in", 1.0f);
        Rig rig (p);
        rig.head.playing = false;
        rig.midiIn.push_back ({ juce::MidiMessage::midiStart(), 0 });
        for (int k = 0; k < 24 * 8; ++k)
            rig.midiIn.push_back ({ juce::MidiMessage::midiClock(), 1000 * k });
        const auto before = p.getTriggerCount (0);
        rig.run (4.0);
        check (p.getTriggerCount (0) >= before + 1 && std::abs (p.getMidiClockBpm() - 120.0) < 1.0 && std::abs (p.getTransport().bpm - 120.0) < 1.0,
               "MIDI clock in: an outside clock at 120 BPM runs the sequencer");
    }

    // CV and gate on the Channel 12 output; an outside-only channel is silent.
    {
        RhythmicAcidProcessor p;
        setParameter (p, "cv_channel", 5.0f);   // the acid line
        setParameter (p, RhythmicAcidProcessor::externalId (4), 1.0f);
        setParameter (p, RhythmicAcidProcessor::outputId (4), 1.0f);
        Rig rig (p);
        rig.head.playing = false;
        rig.midiIn = { { juce::MidiMessage::noteOn (1, 72, (juce::uint8) 80), 0 } };
        rig.run (0.1);
        check (rig.peaks[12] > 0.09f && rig.peaks[5] == 0.0f, "CV: C4 on the acid line puts out one octave and a gate; outside-only, it makes no sound");
    }
}

void testLoops()
{
    section ("Rhythmic Acid plugin: looping, repeat, the timing help");
    using oap::looper::State;
    using Switch = RhythmicAcidProcessor::LoopSwitch;

    const auto muteAll = [] (RhythmicAcidProcessor& p)
    {
        for (int c = 0; c < RhythmicAcidProcessor::numChannels; ++c)
            setParameter (p, RhythmicAcidProcessor::muteId (c), 1.0f);
        setParameter (p, "delay_feedback", 0.0f);
    };

    // The looper records a bar of the groove (the mix) from the next bar line, then plays it on its own.
    {
        RhythmicAcidProcessor p;
        setParameter (p, "loop_length", 1.0f);   // 1 bar
        Rig rig (p);
        rig.head.beat = 0.5;
        p.sendLoopSwitch (Switch::down);
        p.sendLoopSwitch (Switch::up);
        rig.run (0.1);
        const auto armed = p.getLoopStatus();
        rig.run (4.4);
        const auto playing = p.getLoopStatus();
        check (armed.state == State::Armed || armed.scheduled, "LOOP waits for the next bar line while the clock runs");
        check (playing.state == State::Playing && playing.layers == 1 && std::abs (playing.lengthSeconds - 2.0) < 0.01,
               "and records exactly one bar (2 s at 120 BPM), then plays it");

        muteAll (p);
        rig.run (1.5);
        rig.resetPeaks();
        rig.run (1.0);
        check (rig.peaks[0] > 0.05f, "the loop keeps playing with every channel muted");

        juce::String message;
        check (p.loopToSampler (message) && p.getSample()->name == "Loop 1"
                   && std::abs (p.getSample()->length() - 96000) <= 1, "LOOP -> SAMPLER makes the loop the sample");

        p.sendLoopSwitch (Switch::clear);
        rig.run (0.1);
        check (p.getLoopStatus().state == State::Empty, "CLEAR empties the looper");
    }

    // Looping the input: the guitar on the sidechain is recorded, the loop plays in the mix.
    {
        RhythmicAcidProcessor p;
        setParameter (p, "loop_source", 1.0f);
        setParameter (p, "loop_length", 1.0f);
        muteAll (p);
        Rig rig (p);
        rig.head.playing = false;   // no clock: it records at once, until the switch closes it
        p.sendLoopSwitch (Switch::down);
        p.sendLoopSwitch (Switch::up);
        const auto sine = [] (std::int64_t i) { return 0.4f * (float) std::sin (2.0 * 3.141592653589793 * 220.0 * (double) i / 48000.0); };
        rig.run (1.0, sine);
        p.sendLoopSwitch (Switch::down);
        p.sendLoopSwitch (Switch::up);
        rig.run (0.1, sine);
        rig.resetPeaks();
        rig.run (1.0);   // the input goes quiet
        check (p.getLoopStatus().state == State::Playing && rig.peaks[0] > 0.3f,
               "with LOOP SOURCE on Input the sidechain is looped and heard (its input channel is off)");
    }

    // The loop follows the music: it stops with the clock and starts again with it, on the bar line.
    {
        RhythmicAcidProcessor p;
        setParameter (p, "loop_length", 1.0f);
        Rig rig (p);
        p.sendLoopSwitch (Switch::down);
        p.sendLoopSwitch (Switch::up);
        rig.run (4.5);
        const auto playing = p.getLoopStatus().state;
        const auto kick = p.getTriggerCount (0);
        rig.run (1.0);
        const bool patternRests = p.getTriggerCount (0) == kick;
        rig.head.playing = false;
        rig.run (0.2);
        const auto stopped = p.getLoopStatus().state;
        rig.head.playing = true;
        rig.head.beat = 16.0;
        rig.run (0.2);
        const auto again = p.getLoopStatus();
        check (playing == State::Playing && stopped == State::Stopped && again.state == State::Playing && again.positionSeconds < 0.25,
               "the loop stops when the music stops, and starts again from its beginning when it plays");
        check (patternRests, "while a loop of the mix plays, the pattern rests (REPLACES PATTERN)");

        setParameter (p, "loop_replaces", 0.0f);
        const auto before = p.getTriggerCount (0);
        rig.run (1.0);
        check (p.getTriggerCount (0) > before, "switched off, the pattern plays along with the loop");
    }

    // A loop of silence (recorded with the DAW stopped and nothing playing) never silences the pattern.
    {
        RhythmicAcidProcessor p;
        setParameter (p, "loop_length", 0.0f);   // free length
        Rig rig (p);
        rig.head.playing = false;
        p.sendLoopSwitch (Switch::down);
        p.sendLoopSwitch (Switch::up);
        rig.run (1.0);
        p.sendLoopSwitch (Switch::down);
        p.sendLoopSwitch (Switch::up);
        rig.run (0.2);
        const auto silentLoop = p.getLoopStatus().state;
        rig.head.playing = true;
        rig.resetPeaks();
        rig.run (2.0);
        check (silentLoop == State::Playing && p.getLoopStatus().state == State::Playing && ! p.isLoopReplacingPattern() && rig.peaks[0] > 0.05f,
               "a loop of silence plays, but the pattern goes on (nothing goes quiet)");
    }

    // REC with nothing keeping time starts the own clock; UNDO takes the take back, and puts it back.
    {
        using namespace oap::groovebox;
        RhythmicAcidProcessor p;
        p.editPattern (0, [] (Pattern& pt) { pt.clear(); });
        Rig rig (p);
        rig.head.playing = false;
        p.setRecording (true);
        check (p.isRecording() && p.getOwnClockRunning(), "REC starts the own clock when nothing keeps time");
        rig.midiIn = { { juce::MidiMessage::noteOn (1, 52, (juce::uint8) 90), 12000 + 100 }, { juce::MidiMessage::noteOff (1, 52), 12000 + 3000 } };
        rig.run (0.5);
        p.collectRecordedSteps();
        Pattern recorded, undone, redone;
        p.copyPattern (0, recorded);
        const bool undo = p.undoRecording();
        p.copyPattern (0, undone);
        p.undoRecording();
        p.copyPattern (0, redone);
        check (recorded.tracks[5].steps[2].hasTrig() && undo && ! undone.tracks[5].steps[2].hasTrig() && redone.tracks[5].steps[2].hasTrig(),
               "UNDO takes the last take back, again puts it back");
    }

    // Every track at 32 steps at once: the new steps repeat what was there, the pattern changes every two bars.
    {
        using namespace oap::groovebox;
        RhythmicAcidProcessor p;
        Pattern before, after;
        p.copyPattern (0, before);
        p.setAllLengths (0, 32);
        p.copyPattern (0, after);
        bool all = after.changeLength == 32;
        for (int c = 0; c < activeChannels; ++c)
        {
            all = all && after.tracks[(size_t) c].length == 32;
            for (int i = 0; i < 16; ++i)
                all = all && after.tracks[(size_t) c].steps[(size_t) i + 16].hasTrig() == before.tracks[(size_t) c].steps[(size_t) i].hasTrig();
        }
        check (all, "EVERY TRACK 32: all channels at 32 steps, the second half repeats the first");
    }

    // A style: every channel's sound, the mix, and a starter pattern in the first empty pattern.
    {
        using namespace oap::groovebox;
        RhythmicAcidProcessor p;
        const int written = p.applyStyle (0, true, 5u);   // techno
        Pattern pt;
        p.copyPattern (1, pt);
        const float acidLevel = parameterValue (p, RhythmicAcidProcessor::levelId (4));
        check (written == 1 && p.getSelectedPattern() == 1 && pt.tracks[0].steps[0].hasTrig() && p.getStyle() == 0,
               "STYLE techno writes its starter pattern into A02 (A01 is not empty) and chooses it");
        check (std::abs (acidLevel + 9.0f) < 0.2f && std::abs (parameterValue (p, "delay_feedback") - 45.0f) < 0.5f
                   && juce::roundToInt (parameterValue (p, "scale")) == styleScale (0),
               "and sets the sounds (the acid line quiet), the mix and the scale");
        juce::MemoryBlock state;
        p.getStateInformation (state);
        RhythmicAcidProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.getStyle() == 0, "the style is remembered with the project");
        Pattern before;
        p.copyPattern (1, before);
        check (p.applyStyle (4, false, 1u) == -1, "only the sounds: no pattern written");
    }

    // The timing help is on by default: a note 25 ms early waits for its step (shown in the readout).
    for (const bool help : { true, false })
    {
        RhythmicAcidProcessor p;
        if (! help)
            setParameter (p, "timing_help", 0.0f);
        Rig rig (p);
        rig.midiIn = { { juce::MidiMessage::noteOn (1, 52, (juce::uint8) 90), 12000 - 1200 }, { juce::MidiMessage::noteOff (1, 52), 12000 + 1000 } };
        rig.run (0.5);
        const auto report = p.getTimingReport();
        check (report.notes == 1 && report.helped == (help ? 1u : 0u) && std::abs (report.lastMs + 25.0f) < 0.01f,
               help ? "the timing help lets a 25 ms early note wait for its step" : "and can be switched off");
    }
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
    a.setScreenMode (oap::groovebox::LedScene::sun);
    juce::MemoryBlock state;
    a.getStateInformation (state);

    RhythmicAcidProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());
    check (std::abs (parameterValue (b, RhythmicAcidProcessor::levelId (4)) + 9.5f) < 0.01f
               && parameterValue (b, RhythmicAcidProcessor::panId (2)) == -40.0f
               && parameterValue (b, RhythmicAcidProcessor::muteId (6)) > 0.5f
               && parameterValue (b, RhythmicAcidProcessor::outputId (11)) > 0.5f
               && std::abs (parameterValue (b, "tempo") - 133.0f) < 0.01f
               && b.getScreenMode() == oap::groovebox::LedScene::sun,
           "every parameter comes back (and the LED screen's mode)");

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

void testSampler()
{
    section ("Rhythmic Acid plugin: sampler");

    using namespace oap::groovebox;
    RhythmicAcidProcessor p;
    const auto initial = p.getSample();
    check (initial != nullptr && initial->length() == 96000 && p.getSamplerSettings().slices == 16,
           "it starts with the default break, in 16 slices");

    // A 44.1 kHz stereo WAV file.
    const auto file = juce::File::createTempFile (".wav");
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (24));
        juce::AudioBuffer<float> audio (2, 22050);
        for (int i = 0; i < 22050; ++i)
        {
            audio.setSample (0, i, 0.5f * std::sin ((float) i * 0.05f));
            audio.setSample (1, i, 0.25f * std::sin ((float) i * 0.05f));
        }
        if (writer != nullptr)
            writer->writeFromAudioSampleBuffer (audio, 0, 22050);
    }
    juce::String error;
    const bool loaded = p.loadSampleFile (file, error);
    const auto sample = p.getSample();
    check (loaded && sample->length() == 22050 && sample->sampleRate == 44100.0 && sample->name == file.getFileNameWithoutExtension().toStdString()
               && std::abs (sample->left[100] - 0.5f * std::sin (5.0f)) < 1.0e-5f && std::abs (2.0f * sample->right[100] - sample->left[100]) < 1.0e-5f,
           "a 44.1 kHz stereo WAV file loads");
    check (! p.loadSampleFile (file.getSiblingFile ("no-such-file.wav"), error) && error.isNotEmpty(), "a file that cannot be read is refused, with a reason");

    // It plays: C5 is the first slice.
    {
        Rig rig (p);
        rig.head.playing = false;
        rig.midiIn = { { juce::MidiMessage::noteOn (1, 84, (juce::uint8) 100), 0 } };
        rig.run (0.1);
        check (rig.peaks[0] > 0.05f && rig.finite, "C5 plays it");
    }

    // Saved with the project as FLAC, with the sampler's settings.
    SamplerSettings settings;
    settings.slices = 8;
    settings.reverse = true;
    settings.stretchBars = 2;
    p.setSamplerSettings (settings);
    juce::MemoryBlock state;
    p.getStateInformation (state);
    RhythmicAcidProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    const auto back = q.getSample();
    double worst = 0.0;
    for (int i = 0; back != nullptr && i < back->length() && i < sample->length(); ++i)
        worst = juce::jmax (worst, (double) std::abs (back->left[(size_t) i] - sample->left[(size_t) i]),
                            (double) std::abs (back->right[(size_t) i] - sample->right[(size_t) i]));
    const auto restored = q.getSamplerSettings();
    check (back != nullptr && back->length() == sample->length() && back->sampleRate == 44100.0 && back->name == sample->name && worst < 1.0e-6,
           "the sample comes back with the project (24-bit, error " + std::to_string (worst) + ")");
    check (restored.slices == 8 && restored.reverse && restored.stretchBars == 2, "and so do slices, reverse and stretch");

    // The default sample is not saved, only remembered.
    RhythmicAcidProcessor fresh;
    juce::MemoryBlock small;
    fresh.getStateInformation (small);
    const auto xml = juce::AudioProcessor::getXmlFromBinary (small.getData(), (int) small.getSize());
    const auto* saved = xml != nullptr ? xml->getChildByName ("Sample") : nullptr;
    check (saved != nullptr && saved->getBoolAttribute ("default") && ! saved->hasAttribute ("data"), "the default break is not stored in the project");
    q.setStateInformation (small.getData(), (int) small.getSize());
    check (q.getSample()->length() == 96000 && q.getSamplerSettings().slices == 16, "and loading such a project brings it back");

    // Recording the sidechain: one bar from the next bar.
    {
        Rig rig (p);
        rig.head.beat = 3.75;
        p.startRecording (Recorder::Source::input, 1);
        rig.run (3.0, [] (std::int64_t i) { return 0.25f * std::sin ((float) i * 0.01f); });
        p.collectRecording();
        const auto rec = p.getSample();
        bool exact = rec->length() == 96000;
        for (int i = 0; exact && i < rec->length(); i += 97)
            exact = rec->left[(size_t) i] == 0.25f * std::sin ((float) (6000 + i) * 0.01f);
        check (exact && rec->name == "Recording 1" && p.getRecorderState() == Recorder::State::idle,
               "REC IN records one bar of the sidechain from the next bar, sample for sample");
    }

    // Resampling the main mix while the demo pattern plays.
    {
        Rig rig (p);
        rig.head.beat = 0.0;
        p.selectPattern (0);
        p.startRecording (Recorder::Source::output, 1);
        rig.run (2.5);
        p.collectRecording();
        const auto rec = p.getSample();
        float loudest = 0.0f;
        for (float x : rec->left)
            loudest = juce::jmax (loudest, std::abs (x));
        check (rec->name == "Resample 2" && rec->length() == 96000 && loudest > 0.05f, "RESAMPLE records a bar of the groovebox itself");
    }

    // Slices to steps.
    settings.slices = 8;
    settings.reverse = false;
    settings.stretchBars = 0;
    p.setSamplerSettings (settings);
    p.slicesToSteps (2);
    Pattern laid;
    p.copyPattern (2, laid);
    bool even = true;
    for (int i = 0; i < 16; ++i)
    {
        const auto& step = laid.tracks[7].steps[(size_t) i];
        even = even && step.hasTrig() == (i % 2 == 0) && (! step.hasTrig() || step.note == 60 + i / 2);
    }
    check (even, "SLICES TO STEPS lays eight slices on every other step");

    file.deleteFile();
}

void testMix()
{
    section ("Rhythmic Acid plugin: mix");

    // Solo: only the soloed channel plays (and counts) through pattern A16.
    {
        RhythmicAcidProcessor p;
        p.selectPattern (oap::groovebox::numPatterns - 1);
        setParameter (p, RhythmicAcidProcessor::soloId (1), 1.0f);
        std::uint32_t before[oap::groovebox::activeChannels];
        for (int c = 0; c < oap::groovebox::activeChannels; ++c)
            before[c] = p.getTriggerCount (c);
        Rig rig (p);
        rig.run (2.1);
        bool onlySnare = p.getTriggerCount (1) > before[1];
        for (int c = 0; c < oap::groovebox::activeChannels; ++c)
            onlySnare = onlySnare && (c == 1 || p.getTriggerCount (c) == before[c]);
        check (onlySnare && rig.peaks[0] > 0.01f, "soloing the snare: only the snare plays");
    }

    // The input channel: the sidechain in the main mix at 0 dB, not at all at -inf.
    {
        RhythmicAcidProcessor p;
        Rig rig (p);
        rig.head.playing = false;
        const auto sine = [] (std::int64_t i) { return 0.5f * std::sin ((float) i * 0.02f); };
        rig.run (0.5, sine);
        const float off = rig.peaks[0];
        setParameter (p, "input_level", 0.0f);
        rig.resetPeaks();
        rig.run (0.5, sine);
        check (off == 0.0f && rig.peaks[0] > 0.45f && rig.peaks[0] < 0.55f, "the input channel plays the sidechain when its level is up");
    }
}

void testFunny()
{
    section ("Rhythmic Acid plugin: funny mode");

    // Hits through the plugin: a note on the sidechain plays the perc on the next sixteenth.
    RhythmicAcidProcessor p;
    p.editPattern (0, [] (oap::groovebox::Pattern& pt) { pt.clear(); });
    setParameter (p, "funny", 1.0f);
    setParameter (p, "funny_hits", 100.0f);
    const auto before = p.getTriggerCount (3);
    Rig rig (p);
    rig.run (0.5, [] (std::int64_t i)
    {
        const double t = (double) i / 48000.0 - 0.3;
        return t < 0.0 ? 0.0f : (float) (0.3 * std::exp (-8.0 * t) * std::sin (2.0 * 3.141592653589793 * 196.0 * t));
    });
    const auto heard = p.getListening();
    check (p.getTriggerCount (3) == before + 1 && heard.onsets == 1 && heard.note == 55,
           "a note on the sidechain is heard (G3) and plays the perc once");

    // CHORDS and BUILD: a strummed G major is followed, and the build starts in the groove.
    setParameter (p, "funny_chords", 1.0f);
    setParameter (p, "funny_build", 1.0f);
    rig.run (2.5, [] (std::int64_t i)
    {
        const double t = (double) i / 48000.0;
        double x = 0.0;
        for (const double hz : { 98.0, 123.47, 146.83, 196.0 })
            for (int h = 1; h <= 4; ++h)
                x += 0.08 / h * std::exp (-1.0 * std::fmod (t, 1.0)) * std::sin (2.0 * 3.141592653589793 * hz * h * t);
        return (float) x;
    });
    const auto chord = p.getListening();
    check (chord.chordRoot == 7 && ! chord.chordMinor && chord.chordFollowed == 7 && chord.tier == 1,
           "CHORDS follows a strummed G major, BUILD starts in the groove");
}

void testPerform()
{
    section ("Rhythmic Acid plugin: performing");

    using namespace oap::groovebox;
    RhythmicAcidProcessor p;
    setParameter (p, RhythmicAcidProcessor::paramId (4, paramCutoff), 200.0f);
    p.storeScene (0);
    setParameter (p, RhythmicAcidProcessor::paramId (4, paramCutoff), 5000.0f);
    p.storeScene (1);
    bool stored = false;
    std::uint16_t a = 0, b = 0;
    p.readBank ([&] (const Bank& bank)
    {
        stored = bank.scenes[0].stored && bank.scenes[1].stored && ! bank.scenes[2].stored;
        a = bank.scenes[0].values[4][paramCutoff];
        b = bank.scenes[1].values[4][paramCutoff];
    });
    check (stored && a < b, "scenes store every channel's sound as it is");

    p.randomizeTrack (3, 4, 42);
    Pattern pt;
    p.copyPattern (3, pt);
    int trigs = 0;
    for (int i = 0; i < 16; ++i)
        trigs += pt.tracks[4].steps[(size_t) i].hasTrig() ? 1 : 0;
    check (trigs >= 6, "a random acid line lands on the track");

    p.editBank ([] (Bank& bank) { bank.song[0] = { 2, 3 }; bank.songLength = 1; });
    juce::MemoryBlock state;
    p.getStateInformation (state);
    RhythmicAcidProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    bool back = false;
    q.readBank ([&back] (const Bank& bank) { back = bank.songLength == 1 && bank.song[0].repeats == 3 && bank.scenes[1].stored; });
    check (back, "the song and the scenes are saved with the project");
}

void testSession()
{
    section ("Rhythmic Acid plugin: the session grid and the arrangement");
    using namespace oap::groovebox;

    RhythmicAcidProcessor p;
    p.editPattern (1, [] (Pattern& pt)
    {
        pt.clear();
        auto& st = pt.tracks[4].steps[2];
        st.setFlag (Step::trigFlag, true);
        st.note = 69;
    });
    Rig rig (p);
    rig.run (0.5);
    p.launchClip (4, 1);
    rig.run (0.1);
    const int queued = p.getChannelQueued (4);
    rig.run (2.0);   // past the bar line (2 s at 120 BPM)
    check (queued == 1 && p.getChannelPattern (4) == 1 && p.getChannelPattern (0) == 0 && p.getClip (4) == 1,
           "a launched clip waits for the bar, then the ACID channel plays A02's track while the others go on with A01");
    p.launchScene (2);
    rig.run (2.2);
    check (p.getSelectedPattern() == 2 && p.getChannelPattern (4) == 2 && p.getChannelPattern (0) == 2 && p.getClip (4) == clipFollow,
           "a row (scene) chooses its pattern and every channel follows it");
    p.stopAllClips();
    rig.run (2.2);
    check (p.getChannelPattern (4) == -1 && p.getChannelPattern (0) == -1, "STOP ALL stops every channel on the next bar");

    // The arrangement: every channel plays A01 for two bars, the ACID channel A02 in the second.
    p.setArrangeCells (-1, 0, 1, 0);
    p.setArrangeCells (4, 1, 1, 1);
    const auto a = p.getArrangement();
    check (a.length == 2 && a.at (0, 1) == 0 && a.at (4, 1) == 1 && a.at (4, 0) == 0, "painting the arrangement");
    setParameter (p, "arrange_mode", 1.0f);
    rig.head.beat = 0.0;
    rig.run (0.5);
    const int firstBar = p.getChannelPattern (4);
    rig.run (2.0);
    check (p.isArranging() && firstBar == 0 && p.getChannelPattern (4) == 1 && p.getChannelPattern (0) == 0,
           "ARRANGEMENT MODE plays it bar by bar (over the stopped clips)");

    // A click on its bars plays it from there: on the next bar line while it plays.
    p.setArrangeCells (-1, 2, 3, 2);
    rig.run (0.3);
    p.playArrangementFrom (2);
    rig.run (0.1);
    const double before = p.getArrangePosition();
    rig.run (2.0);
    check (before < 2.0 && std::floor (p.getArrangePosition()) == 2.0 && p.getChannelPattern (0) == 2 && p.getArrangement().start == 2,
           "a click on bar 3 plays the arrangement from there, from the next bar line");

    juce::MemoryBlock state;
    p.getStateInformation (state);
    RhythmicAcidProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    check (q.getArrangement() == p.getArrangement() && parameterValue (q, "arrange_mode") > 0.5f, "the arrangement is saved with the project");

    std::unique_ptr<juce::AudioProcessorEditor> editor (q.createEditorAndMakeActive());
    if (auto* view = dynamic_cast<oap::ui::RhythmicAcidEditor*> (editor.get()))
    {
        auto& panel = view->getPanel();
        panel.showView (2);
        panel.refresh();
        const auto session = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const bool sessionShown = panel.getView() == 2 && session.getWidth() > 0;
        panel.showView (3);
        panel.refresh();
        const auto arrange = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const bool arrangeShown = panel.getView() == 3 && ! panel.isMixerShown() && arrange.getWidth() > 0;
        panel.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        check (sessionShown && arrangeShown && panel.getView() == 0, "the SESSION and ARRANGE pages open over the panel, one at a time; Esc closes them");
        q.editorBeingDeleted (editor.get());
    }
    else
    {
        check (false, "the editor opens");
    }
}

void testInstruments()
{
    section ("Rhythmic Acid plugin: instruments on the channels");
    using namespace oap::groovebox;

    RhythmicAcidProcessor p;
    check (p.getInstrument (4) == Role::acid && p.getInstrument (11) == Role::reserved && p.getInstruments() == defaultRoles(),
           "the channels start with KICK ... SPACE, the twelfth empty");

    // A second acid: on the empty channel, with the acid's own sound.
    setParameter (p, RhythmicAcidProcessor::levelId (11), -6.0f);
    const int added = p.addInstrument (Role::acid);
    const float color = p.getParameters().getParameter (RhythmicAcidProcessor::paramId (11, paramColor))->getValue();
    check (added == 11 && p.getInstrument (11) == Role::acid && std::abs (color - defaultValue (paramColor, Role::acid)) < 1.0e-4f
               && std::abs (parameterValue (p, RhythmicAcidProcessor::levelId (11)) + 6.0f) < 0.1f,
           "ADD puts an acid on channel 12 with the acid's sound (its level stays)");
    check (p.addInstrument (Role::kick) == -1, "and says so when no channel is empty");

    // Both acids play: the second from its own steps and from MIDI channel 12.
    p.editPattern (0, [] (Pattern& pt)
    {
        pt.clear();
        for (const int c : { 4, 11 })
        {
            auto& st = pt.tracks[(size_t) c].steps[c == 4 ? 0 : 8];
            st.setFlag (Step::trigFlag, true);
            st.note = 57;
        }
    });
    p.selectPattern (0);
    setParameter (p, RhythmicAcidProcessor::outputId (11), 1.0f);
    {
        Rig rig (p);
        rig.run (0.95);   // (step 9 comes at 1 s, at 120 BPM)
        const float before = rig.peaks[12];
        const float meterBefore = p.takeChannelPeak (11);
        rig.run (0.3);
        check (before == 0.0f && rig.peaks[12] > 0.02f && rig.peaks[0] > 0.02f, "two acids play their own steps (the second on its own output)");
        const float meter = p.takeChannelPeak (11), mainMeter = p.takeMainPeak();
        check (meterBefore == 0.0f && std::abs (meter - rig.peaks[12]) < 0.01f && mainMeter > 0.02f && p.takeMainPeak() == 0.0f,
               "the meters: channel 12 reads its own output's peak, the main meter the main output's");
    }
    {
        Rig rig (p);
        rig.head.playing = false;
        rig.midiIn = { { juce::MidiMessage::noteOn (12, 64, (juce::uint8) 100), 0 } };
        rig.run (0.2);
        check (rig.peaks[12] > 0.02f, "MIDI channel 12 plays channel 12");
    }

    // A style writes for the instruments, and the project keeps them.
    setParameter (p, RhythmicAcidProcessor::outputId (11), 0.0f);
    p.setInstrument (0, Role::reserved);
    const int written = p.applyStyle (1, true, 3u);   // acid
    Pattern starter;
    p.copyPattern (written, starter);
    bool second = false, kick = false;
    for (int i = 0; i < maxSteps; ++i)
    {
        second = second || starter.tracks[11].steps[(size_t) i].hasTrig();
        kick = kick || starter.tracks[0].steps[(size_t) i].hasTrig();
    }
    check (written >= 0 && second && ! kick, "a style's starter writes a line for the second acid and nothing on the emptied kick");
    juce::MemoryBlock state;
    p.getStateInformation (state);
    RhythmicAcidProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    check (q.getInstrument (11) == Role::acid && q.getInstrument (0) == Role::reserved, "the instruments are saved with the project");

    // The panel: names with numbers, a menu to change an instrument.
    std::unique_ptr<juce::AudioProcessorEditor> editor (q.createEditorAndMakeActive());
    if (auto* view = dynamic_cast<oap::ui::RhythmicAcidEditor*> (editor.get()))
    {
        auto& panel = view->getPanel();
        panel.refresh();
        check (panel.nameOf (4) == "ACID 1" && panel.nameOf (11) == "ACID 2" && panel.nameOf (0) == "EMPTY", "the panel numbers two acids");
        // The mixer page: every channel's strip, the input and the master; Esc closes it.
        panel.showMixer (true);
        panel.refresh();
        const auto mixerImage = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        const bool shown = panel.isMixerShown() && mixerImage.getWidth() > 0;
        panel.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        check (shown && ! panel.isMixerShown(), "the MIXER page opens over the panel and Esc closes it");
        panel.chooseInstrument (0, Role::bass);
        check (q.getInstrument (0) == Role::bass && panel.getSelectedChannel() == 0 && panel.nameOf (0) == "BASS 1" && panel.nameOf (5) == "BASS 2"
                   && panel.noteFor (0, 0) == 36,
               "choosing BASS for the first channel: it is selected, and plays like a bass (from C1)");
        q.editorBeingDeleted (editor.get());
    }
    else
    {
        check (false, "the editor opens");
    }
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

    // The LED screen in the transport lights up in colour while the groove plays.
    for (int frame = 0; frame < 20; ++frame)
    {
        rig.run (1.0 / 30.0);
        view->refresh();
    }
    const auto shot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    const float sx = (float) shot.getWidth() / 1200.0f, sy = (float) shot.getHeight() / 900.0f;
    int colourful = 0;
    for (int y = 146; y < 202; y += 2)
        for (int x = 38; x < 288; x += 2)
        {
            const auto c = shot.getPixelAt ((int) ((float) x * sx), (int) ((float) y * sy));
            colourful += c.getSaturation() > 0.5f && c.getBrightness() > 0.3f ? 1 : 0;
        }
    const auto picture = p.getSoundPicture();
    check (colourful > 20 && picture.level > 0.0f, "the LED screen lights up in colour with the sound");

    // A wide, short screen (a phone in landscape): the whole panel fits, in the middle.
    const auto desktopSize = editor->getBounds();
    editor->setSize (800, 360);
    const auto shown = view->getPanel().getBoundsInParent();
    check (editor->getLocalBounds().contains (shown) && shown.getHeight() >= 355 && std::abs (shown.getCentreX() - 400) <= 2 && ! view->isCompact(),
           "on a phone-shaped screen the whole panel fits, centred (desktop builds keep the whole panel)");

    // The compact layout (phones): the panel fills the width beside a rail; TOP, STEPS and PLAY move the view, ALL shows it whole.
    view->setCompactLayoutAllowed (true);
    editor->setSize (915, 412);
    const auto top = view->getPanel().getBoundsInParent();
    view->showSection (oap::ui::RhythmicAcidEditor::sectionPlay, false);
    const auto play = view->getPanel().getBoundsInParent();
    view->showSection (oap::ui::RhythmicAcidEditor::sectionAll, false);
    const auto all = view->getPanel().getBoundsInParent();
    check (view->isCompact() && top.getY() == 0 && top.getWidth() >= 820 && top.getRight() <= 915 - 60 && std::abs (play.getBottom() - 412) <= 1
               && editor->getLocalBounds().contains (all) && all.getWidth() < top.getWidth(),
           "on a phone the panel fills the width, the rail moves between its parts, ALL shows it whole");
    view->showSection (oap::ui::RhythmicAcidEditor::sectionTop, false);
    view->setCompactLayoutAllowed (false);
    editor->setBounds (desktopSize);

    // The PLAY strip's surface is made for the selected instrument.
    {
        auto& panel = view->getPanel();
        const auto has = [&panel] (int channel, std::initializer_list<const char*> names)
        {
            panel.selectChannel (channel);
            panel.tapPlaySurface ({}, false);   // (lays it out for this channel)
            const auto labels = panel.getPlaySurfaceLabels();
            for (const auto* n : names)
                if (! labels.contains (n))
                    return false;
            return true;
        };
        check (has (4, { "ACCENT", "SLIDE", "DOWN", "UP", "SAW", "SQUARE" }) && has (5, { "SLIDE", "SAW", "SUB", "GRIT", "REESE" })
                   && has (0, { "KICK", "SNARE", "HATS", "PERC", "SLICE 1", "+7", "-12" }) && has (7, { "S1", "S8", "S16" })
                   && has (8, { "I", "V", "VIII", "ONE", "MINOR", "MIN 7", "SUS" }) && has (9, { "RIBBON", "RING", "LASER" })
                   && has (10, { "BRASS", "CHOIR" }) && has (6, { "HOLD", "RELEASE" }),
               "the PLAY surface fits the instrument: acid line keys, bass models, drum pads, slice pads, chord pads, a ribbon, HOLD");

        // A pad plays its drum; a model button sets the model.
        panel.selectChannel (0);
        const auto snares = p.getTriggerCount (1);
        panel.tapPlaySurface ("SNARE", true);
        rig.run (0.05);
        panel.tapPlaySurface ("SNARE", false);
        rig.run (0.05);
        panel.selectChannel (5);
        panel.tapPlaySurface ("GRIT", true);
        panel.tapPlaySurface ("GRIT", false);
        const auto* model = p.getParameters().getParameter (RhythmicAcidProcessor::paramId (5, oap::groovebox::paramModel));
        check (p.getTriggerCount (1) > snares && oap::groovebox::choiceIndex (oap::groovebox::paramModel, model->getValue()) == 2,
               "the SNARE pad plays the snare, and GRIT turns the bass to its Grit model");
        panel.tapPlaySurface ("SAW", true);
        panel.selectChannel (4);
    }

    rig.head.playing = false;
    rig.run (2.0);
    rig.resetPeaks();
    check (view->keyPressed (juce::KeyPress ('d', juce::ModifierKeys(), 'd')), "a mapped key is taken");
    rig.run (0.1);
    check (rig.peaks[0] > 0.05f && p.lastKey.contains ("E2"), "and plays E2 (the acid line from C2)");
    check (! view->keyPressed (juce::KeyPress ('[', juce::ModifierKeys(), '[')), "an unmapped key is passed on");
    check (view->keyPressed (juce::KeyPress ('q', juce::ModifierKeys(), 'q')), "Q is the loop switch");
    rig.run (0.2);
    check (p.getLoopStatus().state == oap::looper::State::Recording, "and starts recording a loop (no clock: at once)");
    view->getPanel().keyStateChanged (false);   // (the key comes up)
    rig.run (0.6);
    view->keyPressed (juce::KeyPress ('q', juce::ModifierKeys(), 'q'));
    view->getPanel().keyStateChanged (false);
    rig.run (0.2);
    view->refresh();
    const auto afterSecond = p.getLoopStatus().state;
    rig.run (0.6);
    view->keyPressed (juce::KeyPress ('q', juce::ModifierKeys(), 'q'));
    view->getPanel().keyStateChanged (false);
    rig.run (0.2);
    view->refresh();
    check (afterSecond == oap::looper::State::Playing && p.getLoopStatus().state == oap::looper::State::Stopped,
           "Q again plays the loop, and once more stops it (it never layers the loop on itself)");
    p.sendLoopSwitch (RhythmicAcidProcessor::LoopSwitch::clear);
    rig.run (0.1);

    // Key learn: a key for FILL (held), for a pattern and for a knob (to the top while held).
    using oap::KeyAction;
    view->getPanel().learnKey ({ KeyAction::parameter, 0, "fill" }, "Fill");
    view->keyPressed (juce::KeyPress ('[', juce::ModifierKeys(), '['));
    const bool learned = ! view->getPanel().isLearningKey() && p.keyMap.find ("[") == KeyAction { KeyAction::parameter, 0, "fill" };
    view->keyPressed (juce::KeyPress ('[', juce::ModifierKeys(), '['));
    const bool fillOn = parameterValue (p, "fill") > 0.5f;
    view->getPanel().keyStateChanged (false);
    check (learned && fillOn && parameterValue (p, "fill") < 0.5f, "key learn: the key holds FILL while it is down");
    view->getPanel().learnKey ({ KeyAction::pattern, 4 }, "pattern A05");
    view->keyPressed (juce::KeyPress (']', juce::ModifierKeys(), ']'));
    view->keyPressed (juce::KeyPress (']', juce::ModifierKeys(), ']'));
    view->getPanel().keyStateChanged (false);
    check (p.getSelectedPattern() == 4, "a key for a pattern chooses it");
    const auto throwId = juce::String ("perf_throw");
    view->getPanel().learnKey ({ KeyAction::parameter, 0, throwId }, "FX throw");
    view->keyPressed (juce::KeyPress ('\\', juce::ModifierKeys(), '\\'));
    view->keyPressed (juce::KeyPress ('\\', juce::ModifierKeys(), '\\'));
    const float thrown = parameterValue (p, throwId);
    view->getPanel().keyStateChanged (false);
    check (thrown > 99.0f && parameterValue (p, throwId) < 0.5f, "a key for a knob takes it to the top while held, then back");
    {
        const auto xml = p.keyMap.toXml();
        oap::KeyMap loaded;
        loaded.fromXml (xml.get());
        check (loaded.find ("[") == KeyAction { KeyAction::parameter, 0, "fill" } && loaded.find ("]") == KeyAction { KeyAction::pattern, 4 },
               "learned keys are saved with the project");
    }

    const bool clockBefore = p.getOwnClockRunning();
    view->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
    check (p.getOwnClockRunning() != clockBefore, "space starts the own clock");

    view->selectChannel (0);
    const bool before = [&p] { oap::groovebox::Pattern pt; p.copyPattern (p.getSelectedPattern(), pt); return pt.tracks[0].steps[1].hasTrig(); }();
    view->clickStep (1);
    const bool after = [&p] { oap::groovebox::Pattern pt; p.copyPattern (p.getSelectedPattern(), pt); return pt.tracks[0].steps[1].hasTrig(); }();
    check (before != after && view->getSelectedStep() == 1, "clicking a step sets or clears it in the pattern");

    const auto missing = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("rhythmic-acid-missing.wav");
    check (! view->loadSample (missing) && view->getSamplerMessage().isNotEmpty(), "a sample that cannot be loaded says why");

    p.editorBeingDeleted (editor.get());
    editor.reset();
    rig.run (0.1);
    check (rig.finite, "and closes again while audio runs");
}
/** Plays every channel's instrument live and returns the names of those that stayed silent. */
juce::StringArray silentInstruments (RhythmicAcidProcessor& p, Rig& rig)
{
    juce::StringArray silent;
    for (int c = 0; c < oap::groovebox::maxChannels; ++c)
    {
        const auto role = p.getInstruments()[(size_t) c];
        if (role == oap::groovebox::Role::reserved)
            continue;
        rig.run (1.0);   // (the last one's tails)
        rig.resetPeaks();
        const int note = oap::groovebox::isPitched (role) ? 60 : oap::groovebox::defaultNote (role);
        p.playKeyNote (note, 0.8f, true, c);
        rig.run (0.3);
        p.playKeyNote (note, 0.0f, false, c);
        rig.run (0.1);
        if (rig.peaks[0] < 0.01f)
            silent.add (oap::groovebox::instrumentName (role));
    }
    return silent;
}

void testEveryInstrumentSounds()
{
    section ("Rhythmic Acid plugin: every instrument sounds when played");

    RhythmicAcidProcessor p;
    Rig rig (p);
    rig.head.playing = false;
    auto silent = silentInstruments (p, rig);
    check (silent.isEmpty(), ("with the starting sounds" + (silent.isEmpty() ? juce::String() : " (silent: " + silent.joinIntoString (", ") + ")")).toStdString());
    juce::StringArray afterStyles;
    for (int s = 0; s < oap::groovebox::numStyles; ++s)
    {
        p.applyStyle (s, false, 1u);
        silent = silentInstruments (p, rig);
        if (! silent.isEmpty())
            afterStyles.add (juce::String (oap::groovebox::styleName (s)) + ": " + silent.joinIntoString (", "));
    }
    p.applyStyle (15, false, 1u);   // BRUTALIST
    check (std::abs (p.getParameters().getRawParameterValue ("tempo")->load() - 160.0f) < 0.05f, "a style sets the own clock's tempo (BRUTALIST: 160 BPM)");
    check (afterStyles.isEmpty(), ("and after every style" + (afterStyles.isEmpty() ? juce::String() : " (silent: " + afterStyles.joinIntoString ("; ") + ")")).toStdString());
}

void testAudioPage()
{
    section ("Rhythmic Acid plugin: AUDIO (quality, output, CPU)");

    RhythmicAcidProcessor p;
    Rig rig (p);
    rig.head.playing = false;
    const auto set = [&p] (const char* id, float value)
    {
        auto* parameter = p.getParameters().getParameter (id);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    };

    // The quality reaches the sound: a driven acid note differs between HIGH and ULTRA, and is as loud.
    const auto acidNote = [&] (int quality)
    {
        set ("quality", (float) quality);
        rig.run (1.0);
        rig.resetPeaks();
        p.playKeyNote (88, 1.0f, true, 4);
        rig.run (0.3);
        p.playKeyNote (88, 0.0f, false, 4);
        return rig.peaks[0];
    };
    set (RhythmicAcidProcessor::paramId (4, oap::groovebox::paramShape).toRawUTF8(), 1.0f);   // (as much drive as it has)
    const float high = acidNote (oap::groovebox::qualityHigh), ultra = acidNote (oap::groovebox::qualityUltra);
    check (high > 0.01f && ultra > 0.5f * high && ultra < 2.0f * high, "the acid line plays in HIGH and ULTRA alike loud");

    // The ceiling: a loud groove stays under -2 dB, and the page learns how much the limiter took off.
    set ("ceiling", 3.0f);   // -2 dB
    set ("master", 6.0f);
    rig.head.playing = true;
    rig.run (0.5);
    p.takeLimiterGain();
    p.takeOutputPeak();
    rig.resetPeaks();
    rig.run (2.0);
    const float limited = p.takeLimiterGain(), peak = p.takeOutputPeak();
    check (rig.peaks[0] <= juce::Decibels::decibelsToGain (-2.0f) + 1.0e-4f && peak <= juce::Decibels::decibelsToGain (-2.0f) + 1.0e-4f && limited < 1.0f,
           "the limiter keeps a loud groove under a -2 dB ceiling, and says how much it took off");
    check (p.getCpuLoad() > 0.0f && p.getCpuLoad() < 1.0f && p.takeCpuPeak() > 0.0f && p.getBlockSize() == rig.blockSize,
           "the CPU load and the block size are measured");

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    auto* view = dynamic_cast<oap::ui::RhythmicAcidEditor*> (editor.get());
    check (view != nullptr, "the editor opens");
    if (view == nullptr)
        return;
    view->getPanel().showView (4);
    view->refresh();
    check (view->getPanel().getView() == 4, "AUDIO opens over the panel");
    view->getPanel().showView (0);
    p.editorBeingDeleted (editor.get());
    editor.reset();
}

void testAcidBox()
{
    section ("Rhythmic Acid plugin: ACID BOX");

    RhythmicAcidProcessor p;
    Rig rig (p);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    auto* view = dynamic_cast<oap::ui::RhythmicAcidEditor*> (editor.get());
    check (view != nullptr, "the editor opens");
    if (view == nullptr)
        return;
    auto& panel = view->getPanel();
    rig.run (0.1);
    view->refresh();
    view->selectChannel (0);   // (the kick: the box finds the acid line itself)
    panel.showView (5);
    const int acid = panel.getAcidBoxChannel();
    check (panel.getView() == 5 && acid >= 0 && p.getInstruments()[(size_t) acid] == oap::groovebox::Role::acid && panel.getSelectedChannel() == acid,
           "ACID BOX opens on the acid line and selects its channel");
    if (acid < 0)
        return;

    const auto track = [&p, acid] { oap::groovebox::Pattern pt; p.copyPattern (p.getSelectedPattern(), pt); return pt.tracks[(size_t) acid]; };
    using oap::groovebox::Gate;
    using oap::groovebox::acidBaseNote;

    // WRITE: choose a step, a key gives it its note, the next one is chosen.
    panel.clickAcidBox (1, 3);
    panel.pressAcidBoxKey (7, true);
    panel.pressAcidBoxKey (7, false);
    panel.pressAcidBoxKey (10, true);
    panel.pressAcidBoxKey (10, false);
    check (gateOf (track(), 3) == Gate::note && track().steps[3].note == acidBaseNote + 7 && track().steps[4].note == acidBaseNote + 10,
           "WRITE: keys give the chosen step its note and move on");

    panel.clickAcidBox (2, 3);
    const int up = track().steps[3].note;
    panel.clickAcidBox (2, 3);
    panel.clickAcidBox (4, 3);
    const bool accented = track().steps[3].hasAccent();
    panel.clickAcidBox (5, 3);
    check (up == acidBaseNote + 19 && track().steps[3].note == acidBaseNote + 7 && accented && track().steps[3].hasSlide(),
           "UP lifts the note an octave (and back), ACCENT and SLIDE light up");

    panel.clickAcidBox (6, 4);   // NOTE -> TIE
    const auto tied = gateOf (track(), 4);
    panel.clickAcidBox (6, 4);   // TIE -> REST
    const auto rested = gateOf (track(), 4);
    panel.clickAcidBox (6, 4);   // REST -> NOTE
    check (tied == Gate::tie && rested == Gate::rest && gateOf (track(), 4) == Gate::note, "GATE goes NOTE, TIE, REST and back");
    panel.clickAcidBox (1, 4, true);
    check (gateOf (track(), 4) == Gate::rest, "a right-click makes a rest");

    const auto before = track();
    panel.acidBoxGenerate();
    bool changed = false;
    for (int i = 0; i < 16; ++i)
        changed = changed || track().steps[(size_t) i] != before.steps[(size_t) i];
    panel.acidBoxUndo();
    bool restored = true;
    for (int i = 0; i < oap::groovebox::maxSteps; ++i)
        restored = restored && track().steps[(size_t) i] == before.steps[(size_t) i];
    check (changed && restored, "GENERATE writes a new line, UNDO brings the old one back");

    // RUN / STOP, TRANSPOSE, the chain.
    panel.acidBoxRun();
    const bool stopped = p.getClip (acid) == oap::groovebox::clipStop;
    panel.acidBoxRun();
    check (stopped && p.getClip (acid) == oap::groovebox::clipFollow, "STOP stops the line (on the next change), RUN brings it back");

    panel.setAcidBoxTransposing (true);
    panel.pressAcidBoxKey (3, true);
    panel.pressAcidBoxKey (3, false);
    check (p.getTranspose (acid) == 3, "TRANSPOSE: a key of the box moves the line");
    p.setKeysTranspose (acid, true);
    p.playKeyNote (55, 0.8f, true, acid);
    p.playKeyNote (55, 0.0f, false, acid);
    rig.run (0.1);
    check (p.getTranspose (acid) == -5, "KEY TRANSPOSE: a played note moves it (C3 = as written)");
    p.setKeysTranspose (acid, false);
    p.setTranspose (acid, 0);

    panel.setAcidBoxChainSlot (0, 1);
    panel.setAcidBoxChainSlot (1, 2);
    panel.setAcidBoxChainSlot (2, 0);
    auto chain = p.getChain();
    check (chain.channel == acid && chain.patterns == std::vector<int> { 1, 2, 0 }, "the chain's slots take patterns");
    chain.on = true;
    p.setChain (chain);
    p.acidLineSettings.density = 0.4f;

    juce::MemoryBlock state;
    p.getStateInformation (state);
    RhythmicAcidProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    const auto loaded = q.getChain();
    check (loaded.on && loaded.channel == acid && loaded.patterns == chain.patterns && std::abs (q.acidLineSettings.density - 0.4f) < 1.0e-4f,
           "the chain and the generator's settings are saved with the project");

    panel.showView (0);
    p.editorBeingDeleted (editor.get());
    editor.reset();
}

/** A mouse event on the panel, as the mouse makes it. */
juce::MouseEvent mouseOn (juce::Component& c, juce::Point<int> at, juce::Point<int> downAt, juce::ModifierKeys mods = {})
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), mods, juce::MouseInputSource::defaultPressure,
             juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
             juce::MouseInputSource::defaultTiltY, &c, &c, now, downAt.toFloat(), now, 1, at != downAt };
}

void testSequencer()
{
    section ("Rhythmic Acid plugin: sequencer gestures");

    RhythmicAcidProcessor p;
    Rig rig (p);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditorAndMakeActive());
    auto* view = dynamic_cast<oap::ui::RhythmicAcidEditor*> (editor.get());
    check (view != nullptr, "the editor opens");
    if (view == nullptr)
        return;
    auto& panel = view->getPanel();
    rig.run (0.1);
    view->refresh();

    // Two channels with an instrument, their first page empty.
    int first = -1, second = -1;
    for (int c = 0; c < oap::groovebox::maxChannels; ++c)
        if (p.getInstruments()[(size_t) c] != oap::groovebox::Role::reserved)
        {
            if (first < 0)
                first = c;
            else if (second < 0)
                second = c;
        }
    check (first >= 0 && second > first, "two channels have an instrument");
    if (first < 0 || second <= first)
        return;
    p.editPattern (p.getSelectedPattern(), [first, second] (oap::groovebox::Pattern& pt)
    {
        for (int c : { first, second })
        {
            auto& t = pt.tracks[(size_t) c];
            t.clear();
            t.length = 16;
        }
    });
    view->refresh();
    view->selectChannel (first);

    const auto track = [&p] (int c) { oap::groovebox::Pattern pt; p.copyPattern (p.getSelectedPattern(), pt); return pt.tracks[(size_t) c]; };
    const auto on = [&track] (int c, std::initializer_list<int> steps)
    {
        const auto t = track (c);
        int count = 0;
        for (int i = 0; i < 16; ++i)
            count += t.steps[(size_t) i].hasTrig() ? 1 : 0;
        for (int i : steps)
            if (! t.steps[(size_t) i].hasTrig())
                return false;
        return count == (int) steps.size();
    };

    panel.dragOverSteps (first, 2, 5, false);
    check (on (first, { 2, 3, 4, 5 }), "dragging over empty steps sets each of them");
    panel.dragOverSteps (first, 3, 4, true);
    check (on (first, { 2, 5 }), "dragging with the right button clears what it passes");

    p.editPattern (p.getSelectedPattern(), [first] (oap::groovebox::Pattern& pt) { pt.tracks[(size_t) first].steps[5].note = 50; });
    view->refresh();
    panel.dragOverSteps (first, 5, 8, false);
    check (on (first, { 2, 8 }) && track (first).steps[8].note == 50, "dragging a set step moves it, its note and all");
    panel.dragOverSteps (first, 8, 8, false);
    check (on (first, { 2 }), "clicking a set step clears it");

    panel.shiftTrack (1);
    check (on (first, { 3 }), "the track shifts a step later");
    for (int i = 0; i < 4; ++i)
        panel.shiftTrack (-1);
    check (on (first, { 15 }), "and earlier, the first step coming round to the end");

    // ALL TRACKS: every channel as a row, the middle panel hidden; a row's gesture edits that channel.
    const auto middleTabShown = [&panel]
    {
        for (auto* child : panel.getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (child); b != nullptr && b->getButtonText() == "SOUND")
                return b->isVisible();
        return false;
    };
    check (middleTabShown(), "one channel's view shows SOUND, STEP and TRACK");
    const auto one = panel.createComponentSnapshot ({ 20, 520, 1160, 220 }, true, 1.0f);
    panel.showAllTracks (true);
    check (panel.isShowingAllTracks() && ! middleTabShown(), "ALL TRACKS takes their place");
    panel.dragOverSteps (second, 0, 3, false);
    check (on (second, { 0, 1, 2, 3 }) && panel.getSelectedChannel() == second && on (first, { 15 }),
           "a drag on another row sets that channel's steps and selects it");
    const auto all = panel.createComponentSnapshot ({ 20, 520, 1160, 220 }, true, 1.0f);
    int changed = 0;
    for (int y = 0; y < all.getHeight(); y += 2)
        for (int x = 0; x < all.getWidth(); x += 2)
            changed += all.getPixelAt (x, y) != one.getPixelAt (x, y) ? 1 : 0;
    check (changed > 5000, "and draws the rows over the middle panel");
    panel.showAllTracks (false);
    check (! panel.isShowingAllTracks() && middleTabShown(), "and goes back to one channel");

    // A channel that cannot be heard says why.
    const auto setValue = [&p] (const juce::String& id, float value)
    {
        auto* parameter = p.getParameters().getParameter (id);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    };
    check (panel.silentReason (first).isEmpty(), "a channel that can be heard shows nothing");
    const float level = p.getParameters().getRawParameterValue (RhythmicAcidProcessor::levelId (first))->load();
    setValue (RhythmicAcidProcessor::levelId (first), -60.0f);
    const auto levelOff = panel.silentReason (first);
    setValue (RhythmicAcidProcessor::levelId (first), level);
    setValue (RhythmicAcidProcessor::muteId (first), 1.0f);
    const auto muted = panel.silentReason (first);
    setValue (RhythmicAcidProcessor::muteId (first), 0.0f);
    setValue (RhythmicAcidProcessor::soloId (second), 1.0f);
    const auto notSolo = panel.silentReason (first);
    setValue (RhythmicAcidProcessor::soloId (second), 0.0f);
    check (levelOff == "LEVEL OFF" && muted == "MUTED" && notSolo == "NOT IN SOLO" && panel.silentReason (first).isEmpty(),
           "a silent channel says why: LEVEL OFF, MUTED, NOT IN SOLO");

    // The wheel over the sequencer turns its pages.
    const juce::Point<int> overSteps (600, 410);
    panel.mouseWheelMove (mouseOn (panel, overSteps, overSteps), juce::MouseWheelDetails { 0.0f, -0.3f, false, false, false });
    check (panel.getPage() == 1, "the wheel turns to the next page");
    panel.mouseWheelMove (mouseOn (panel, overSteps, overSteps), juce::MouseWheelDetails { 0.0f, 0.3f, false, false, false });
    check (panel.getPage() == 0, "and back");

    // The tempo on the screen: a DAW sets its own; else drag it.
    auto* tempo = p.getParameters().getRawParameterValue ("tempo");
    const float before = tempo->load();
    const juce::Point<int> bpm (511, 100), up (511, 80);
    panel.mouseDown (mouseOn (panel, bpm, bpm));
    panel.mouseDrag (mouseOn (panel, up, bpm));
    panel.mouseUp (mouseOn (panel, up, bpm));
    check (std::abs (tempo->load() - before) < 0.01f, "dragging the tempo leaves a DAW's alone");
    rig.head.hasTempo = false;
    rig.run (0.1);
    view->refresh();
    panel.mouseDown (mouseOn (panel, bpm, bpm));
    panel.mouseDrag (mouseOn (panel, up, bpm));
    panel.mouseUp (mouseOn (panel, up, bpm));
    check (std::abs (tempo->load() - (before + 10.0f)) < 0.2f, "and changes the own clock's: up is faster");

    p.editorBeingDeleted (editor.get());
    editor.reset();
}
} // namespace

//==============================================================================
void runRhythmicAcidPluginTests()
{
    testLayout();
    testOutputs();
    testMidi();
    testMidiChannels();
    testExternal();
    testLoops();
    testClockAndSidechain();
    testState();
    testSampler();
    testMix();
    testLive();
    testFunny();
    testPerform();
    testPatterns();
    testPatternState();
    testInstruments();
    testSession();
    testEditor();
    testSequencer();
    testEveryInstrumentSounds();
    testAudioPage();
    testAcidBox();
}
