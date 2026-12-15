#include "RhythmicAcidProcessor.h"

#include "ui/RhythmicAcidEditor.h"

#include <algorithm>

namespace oap
{
namespace
{
constexpr const char* displayNames[groovebox::maxChannels] = { "Kick", "Snare", "Hats", "Perc", "Acid", "Bass",
                                                               "Pad", "Sampler", "Channel 9", "Channel 10",
                                                               "Channel 11", "Channel 12" };
constexpr float silentDb = -60.0f;

juce::String decibelText (float value, int)
{
    return value <= silentDb + 0.05f ? juce::String ("-inf") : juce::String (value, 1);
}

float gainOf (float db) noexcept
{
    return db <= silentDb + 0.05f ? 0.0f : juce::Decibels::decibelsToGain (db);
}

std::unique_ptr<juce::AudioParameterFloat> decibels (const juce::String& id, const juce::String& name, float def)
{
    juce::NormalisableRange<float> range (silentDb, 6.0f, 0.1f);
    range.setSkewForCentre (-12.0f);
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, range, def,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (decibelText));
}

juce::String panText (float value, int)
{
    const int v = juce::roundToInt (value);
    return v == 0 ? juce::String ("C") : (v < 0 ? "L" + juce::String (-v) : "R" + juce::String (v));
}

} // namespace

//==============================================================================
juce::AudioProcessor::BusesProperties RhythmicAcidProcessor::makeBuses()
{
    auto buses = BusesProperties()
                     .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)
                     .withOutput ("Main", juce::AudioChannelSet::stereo(), true);

    for (const auto* name : displayNames)
        buses = buses.withOutput (name, juce::AudioChannelSet::stereo(), true);

    return buses;
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout RhythmicAcidProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (int c = 0; c < numChannels; ++c)
    {
        const juce::String name (displayNames[c]);
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("ch" + juce::String (c + 1), name, " | ");

        group->addChild (decibels (levelId (c), name + " Level", 0.0f));
        group->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { panId (c), 1 }, name + " Pan", juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (panText)));
        group->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { muteId (c), 1 }, name + " Mute", false));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { outputId (c), 1 }, name + " Output", juce::StringArray { "Main", "Own Output" }, 0));

        layout.add (std::move (group));
    }

    layout.add (decibels ("master", "Master Level", 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "tempo", 1 }, "Tempo", juce::NormalisableRange<float> (40.0f, 240.0f, 0.1f), 120.0f,
        juce::AudioParameterFloatAttributes().withLabel ("BPM")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })));

    return layout;
}

RhythmicAcidProcessor::RhythmicAcidProcessor()
    : AudioProcessor (makeBuses()),
      parameters (*this, nullptr, "PARAMETERS", createLayout())
{
    for (int c = 0; c < numChannels; ++c)
    {
        auto& p = channelParameters[(size_t) c];
        p.level = parameters.getRawParameterValue (levelId (c));
        p.pan = parameters.getRawParameterValue (panId (c));
        p.mute = parameters.getRawParameterValue (muteId (c));
        p.output = parameters.getRawParameterValue (outputId (c));
    }

    masterLevel = parameters.getRawParameterValue ("master");
    tempo = parameters.getRawParameterValue ("tempo");
}

//==============================================================================
bool RhythmicAcidProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto stereo = juce::AudioChannelSet::stereo();

    if (layouts.outputBuses.isEmpty() || layouts.outputBuses[0] != stereo)
        return false;

    for (int i = 1; i < layouts.outputBuses.size(); ++i)
        if (! layouts.outputBuses[i].isDisabled() && layouts.outputBuses[i] != stereo)
            return false;

    for (const auto& input : layouts.inputBuses)
        if (! input.isDisabled() && input != stereo && input != juce::AudioChannelSet::mono())
            return false;

    return true;
}

bool RhythmicAcidProcessor::isChannelBusEnabled (int channel) const
{
    const auto* bus = getBus (false, channel + 1);
    return bus != nullptr && bus->isEnabled();
}

bool RhythmicAcidProcessor::isSidechainEnabled() const
{
    const auto* bus = getBus (true, 0);
    return bus != nullptr && bus->isEnabled();
}

void RhythmicAcidProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    numPendingOffs = 0;
    preparedRate = sampleRate;
    preparedBlock = samplesPerBlock;
}

//==============================================================================
groovebox::Settings RhythmicAcidProcessor::readSettings() const noexcept
{
    groovebox::Settings s;

    for (int c = 0; c < numChannels; ++c)
    {
        const auto& p = channelParameters[(size_t) c];
        auto& ch = s.channels[(size_t) c];
        ch.gain = gainOf (p.level->load());
        ch.pan = p.pan->load() / 100.0f;
        ch.mute = p.mute->load() > 0.5f;
        ch.ownOutput = p.output->load() > 0.5f;
    }

    s.master = gainOf (masterLevel->load());
    s.testPattern = testPattern.load();
    s.ownClock = ownClock.load();
    return s;
}

groovebox::Timing RhythmicAcidProcessor::readTiming() noexcept
{
    groovebox::Timing t;
    bool fromHost = false;

    if (auto* head = getPlayHead())
    {
        if (const auto position = head->getPosition())
        {
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 0.0)
            {
                t.bpm = *bpm;
                fromHost = true;
            }

            if (position->getIsPlaying())
            {
                if (const auto beat = position->getPpqPosition())
                {
                    t.hostPlaying = true;
                    t.hostBeat = *beat;
                }
            }
        }
    }

    if (! fromHost)
        t.bpm = (double) tempo->load();

    hostPlaying = t.hostPlaying;
    hostTempo = fromHost;
    currentBpm = t.bpm;
    return t;
}

void RhythmicAcidProcessor::collectNotes (const juce::MidiBuffer& midi, int numSamples) noexcept
{
    numNotes = 0;
    const auto add = [this] (int offset, int number, float velocity, bool on)
    {
        if (numNotes < (int) notes.size())
            notes[(size_t) numNotes++] = { offset, number, velocity, on };
    };

    // The computer keyboard plays at the start of the block.
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    keyFifo.prepareToRead (keyFifo.getNumReady(), start1, size1, start2, size2);
    for (int i = 0; i < size1; ++i)
        add (0, keyNotes[(size_t) (start1 + i)].note, keyNotes[(size_t) (start1 + i)].velocity, keyNotes[(size_t) (start1 + i)].on);
    for (int i = 0; i < size2; ++i)
        add (0, keyNotes[(size_t) (start2 + i)].note, keyNotes[(size_t) (start2 + i)].velocity, keyNotes[(size_t) (start2 + i)].on);
    keyFifo.finishedRead (size1 + size2);

    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        const int offset = juce::jlimit (0, juce::jmax (0, numSamples - 1), metadata.samplePosition);

        if (message.isNoteOn())
        {
            add (offset, message.getNoteNumber(), message.getFloatVelocity(), true);
            lastNote = message.getNoteNumber();
            lastVelocity = message.getFloatVelocity();
            notesReceived.fetch_add (1);
        }
        else if (message.isNoteOff())
        {
            add (offset, message.getNoteNumber(), 0.0f, false);
        }
    }
}

void RhythmicAcidProcessor::writeMidiOut (juce::MidiBuffer& midi, int numSamples) noexcept
{
    // Note-offs left over from earlier blocks.
    for (int i = 0; i < numPendingOffs;)
    {
        auto& p = pendingOffs[(size_t) i];
        if (p.samplesLeft < numSamples)
        {
            midi.addEvent (juce::MidiMessage::noteOff (p.channel, p.note), p.samplesLeft);
            pendingOffs[(size_t) i] = pendingOffs[(size_t) --numPendingOffs];
        }
        else
        {
            p.samplesLeft -= numSamples;
            ++i;
        }
    }

    if (! midiOutTest.load())
        return;

    const int length = juce::jmax (1, (int) (0.1 * preparedRate.load()));

    for (int i = 0; i < engine.getNumTriggers(); ++i)
    {
        const auto& t = engine.getTrigger (i);
        if (! t.fromSequencer)
            continue;

        const int channel = t.channel + 1;
        midi.addEvent (juce::MidiMessage::noteOn (channel, t.note, t.velocity), t.sampleOffset);
        notesSent.fetch_add (1);

        const int off = t.sampleOffset + length;
        if (off < numSamples)
            midi.addEvent (juce::MidiMessage::noteOff (channel, t.note), off);
        else if (numPendingOffs < (int) pendingOffs.size())
            pendingOffs[(size_t) numPendingOffs++] = { channel, t.note, off - numSamples };
    }
}

void RhythmicAcidProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    collectNotes (midi, numSamples);

    // The sidechain (its channels are shared with the outputs; the engine reads it first).
    const float* sidechain[2] = { nullptr, nullptr };
    int sidechainChannels = 0;
    if (isSidechainEnabled())
    {
        const auto input = getBusBuffer (buffer, true, 0);
        sidechainChannels = juce::jmin (2, input.getNumChannels());
        for (int c = 0; c < sidechainChannels; ++c)
            sidechain[c] = input.getReadPointer (c);
    }

    groovebox::Outputs out;
    {
        auto main = getBusBuffer (buffer, false, 0);
        if (main.getNumChannels() >= 2)
        {
            out.mainLeft = main.getWritePointer (0);
            out.mainRight = main.getWritePointer (1);
        }
    }

    for (int c = 0; c < numChannels; ++c)
    {
        if (! isChannelBusEnabled (c))
            continue;

        auto bus = getBusBuffer (buffer, false, c + 1);
        if (bus.getNumChannels() >= 2)
        {
            out.left[(size_t) c] = bus.getWritePointer (0);
            out.right[(size_t) c] = bus.getWritePointer (1);
        }
    }

    const auto timing = readTiming();
    auto settings = readSettings();
    settings.ownTempo = timing.bpm; // the own clock keeps the host's tempo when there is one
    engine.process (settings, timing, notes.data(), numNotes, out, numSamples, sidechain, sidechainChannels);

    // Channels the buffer has beyond the outputs (inputs only) must not echo the input.
    for (int c = getTotalNumOutputChannels(); c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);

    midi.clear();
    writeMidiOut (midi, numSamples);
}

//==============================================================================
RhythmicAcidProcessor::Transport RhythmicAcidProcessor::getTransport() const noexcept
{
    Transport t;
    t.hostPlaying = hostPlaying.load();
    t.hostTempo = hostTempo.load();
    t.clockRunning = engine.isClockRunning();
    t.ownClock = engine.isOwnClockRunning();
    t.bpm = currentBpm.load();
    t.beat = engine.getBeat();
    t.sampleRate = preparedRate.load();
    t.blockSize = preparedBlock.load();
    return t;
}

RhythmicAcidProcessor::MidiMonitor RhythmicAcidProcessor::getMidiMonitor() const noexcept
{
    return { lastNote.load(), lastVelocity.load(), notesReceived.load(), notesSent.load() };
}

void RhythmicAcidProcessor::playKeyNote (int note, float velocity, bool on) noexcept
{
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    keyFifo.prepareToWrite (1, start1, size1, start2, size2);
    if (size1 > 0)
        keyNotes[(size_t) start1] = { note, velocity, on };
    else if (size2 > 0)
        keyNotes[(size_t) start2] = { note, velocity, on };
    keyFifo.finishedWrite (size1 + size2);
}

//==============================================================================
juce::AudioProcessorEditor* RhythmicAcidProcessor::createEditor()
{
    return new ui::RhythmicAcidEditor (*this);
}

void RhythmicAcidProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root ("RhythmicAcid");
    root.setAttribute ("version", 1);
    if (auto xml = parameters.copyState().createXml())
        root.addChildElement (xml.release());
    copyXmlToBinary (root, destData);
}

void RhythmicAcidProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("RhythmicAcid"))
        return;

    if (const auto* state = xml->getChildByName (parameters.state.getType()))
        parameters.replaceState (juce::ValueTree::fromXml (*state));
}

} // namespace oap
