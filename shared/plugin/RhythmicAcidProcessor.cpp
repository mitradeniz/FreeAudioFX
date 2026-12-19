#include "RhythmicAcidProcessor.h"

#include "ui/RhythmicAcidEditor.h"

#include <algorithm>
#include <cmath>

namespace oap
{
namespace
{
constexpr const char* displayNames[groovebox::maxChannels] = { "Kick", "Snare", "Hats", "Perc", "Acid", "Bass",
                                                               "Pad", "Sampler", "Rave", "Sci-Fi",
                                                               "Space", "Channel 12" };
juce::String decibelText (float value, int)
{
    return value <= -59.95f ? juce::String ("-inf") : juce::String (value, 1);
}

float gainOf (float db) noexcept
{
    return db <= -59.95f ? 0.0f : juce::Decibels::decibelsToGain (db);
}

juce::String panText (float value, int)
{
    const int v = juce::roundToInt (value);
    return v == 0 ? juce::String ("C") : (v < 0 ? "L" + juce::String (-v) : "R" + juce::String (v));
}

/** A sample as 24-bit FLAC. Samples louder than full scale are first turned
    down by a power of two (`scale`), which is exact. */
bool encodeSample (const groovebox::SampleData& sample, juce::MemoryBlock& out, int& channels, float& scale)
{
    const int n = sample.length();
    if (n <= 0)
        return false;

    channels = sample.left == sample.right ? 1 : 2;
    const auto rangeLeft = juce::FloatVectorOperations::findMinAndMax (sample.left.data(), n);
    const auto rangeRight = juce::FloatVectorOperations::findMinAndMax (sample.right.data(), n);
    const float peak = juce::jmax (-rangeLeft.getStart(), rangeLeft.getEnd(), -rangeRight.getStart(), rangeRight.getEnd());
    if (! std::isfinite (peak) || peak > 1.0e6f)
        return false;
    scale = 1.0f;
    while (peak >= scale)
        scale *= 2.0f;

    out.reset();
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (out, false);
    juce::FlacAudioFormat format;   // (FLAC wants a standard rate; the real one is saved beside it)
    auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (48000.0)
                                                      .withNumChannels (channels).withBitsPerSample (24)
                                                      .withQualityOptionIndex (3));
    if (writer == nullptr)
        return false;

    constexpr int chunk = 16384, fullScale = 8388608;
    std::vector<int> converted[2] = { std::vector<int> (chunk), std::vector<int> (chunk) };
    const float* sources[2] = { sample.left.data(), sample.right.data() };
    const float gain = (float) fullScale / scale;
    for (int start = 0; start < n; start += chunk)
    {
        const int len = juce::jmin (chunk, n - start);
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < len; ++i)   // (24 bits at the top of 32)
                converted[ch][(size_t) i] = juce::jlimit (-fullScale, fullScale - 1, juce::roundToInt (sources[ch][start + i] * gain)) * 256;

        const int* data[3] = { converted[0].data(), channels > 1 ? converted[1].data() : nullptr, nullptr };
        if (! writer->write (data, len))
            return false;
    }
    writer.reset();
    return out.getSize() > 0;
}

bool decodeSample (const void* data, size_t size, float scale, groovebox::SampleData& sample)
{
    juce::FlacAudioFormat format;
    std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (new juce::MemoryInputStream (data, size, false), true));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0)
        return false;

    const int n = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (groovebox::maxSampleSeconds * 192000.0));
    sample.left.assign ((size_t) n, 0.0f);
    sample.right.assign ((size_t) n, 0.0f);
    float* channels[2] = { sample.left.data(), sample.right.data() };
    juce::AudioBuffer<float> view (channels, 2, n);
    if (! reader->read (&view, 0, n, 0, true, true))
        return false;
    if (reader->numChannels == 1)
        sample.right = sample.left;
    if (std::isfinite (scale) && scale > 1.0f && scale <= 1.0e6f)
        view.applyGain (scale);
    return true;
}

/** A level control that puts -12 dB in the middle (the engine uses the same curve). */
juce::NormalisableRange<float> levelRange()
{
    return { -60.0f, 6.0f,
             [] (float, float, float n) { return groovebox::levelDb (n); },
             [] (float, float, float v) { return groovebox::levelNormalised (v); },
             [] (float lo, float hi, float v) { return juce::jlimit (lo, hi, std::round (v * 10.0f) / 10.0f); } };
}

/** A range whose normalised values are exactly the engine's. */
juce::NormalisableRange<float> mappedRange (float lo, float hi, float (*toValue) (float), float (*toNormalised) (float))
{
    return { lo, hi,
             [toValue] (float, float, float n) { return toValue (n); },
             [toNormalised] (float, float, float v) { return toNormalised (v); },
             [] (float l, float h, float v) { return juce::jlimit (l, h, v); } };
}

juce::String percentText (float v, int) { return juce::String (juce::roundToInt (v)) + "%"; }

juce::String hertzText (float v, int)
{
    return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
}

juce::String secondsText (float v, int)
{
    return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms" : juce::String (v, 2) + " s";
}

/** The host parameter of one of a channel's sound parameters. Normalised, it is
    exactly what the engine and the parameter locks use, and it starts at the
    channel's own default. */
std::unique_ptr<juce::RangedAudioParameter> soundParameter (const juce::String& id, const juce::String& name, int param, int channel)
{
    using namespace groovebox;
    using Attributes = juce::AudioParameterFloatAttributes;
    const float normalisedDefault = defaultValue (param, channel);

    if (const int count = choiceCount (param); count > 0)
    {
        juce::StringArray items;
        for (int i = 0; i < count; ++i)
            items.add (param == paramModel ? modelName (channel, i) : choiceName (param, i));
        return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, param == paramModel ? 8 : param == paramInsert ? 10 : 3 }, name, items,
                                                             choiceIndex (param, normalisedDefault));
    }

    juce::NormalisableRange<float> range;
    Attributes attributes;
    int version = param >= paramInsertMix ? 10 : param >= paramDelaySend ? 4 : 3;   // (the sends and Duck came in phase 4, inserts in 10)
    switch (param)
    {
        case paramLevel:
            range = levelRange();
            attributes = attributes.withLabel ("dB").withStringFromValueFunction (decibelText);
            version = 1;
            break;
        case paramPan:
            range = juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f);
            attributes = attributes.withStringFromValueFunction (panText);
            version = 1;
            break;
        case paramTune:
            range = juce::NormalisableRange<float> (-24.0f, 24.0f, 0.01f);
            attributes = attributes.withLabel ("st").withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 2); });
            version = 2;
            break;
        case paramDecay:
            range = mappedRange (0.25f, 4.0f, decayScale, decayNormalised);
            attributes = attributes.withStringFromValueFunction ([] (float v, int) { return "x" + juce::String (v, 2); });
            version = 2;
            break;
        case paramCutoff:
            range = mappedRange (20.0f, 20000.0f, cutoffHz, cutoffNormalised);
            attributes = attributes.withStringFromValueFunction (hertzText);
            break;
        case paramAttack:
            range = mappedRange (0.0f, 2.0f, attackSeconds, attackNormalised);
            attributes = attributes.withStringFromValueFunction (secondsText);
            break;
        case paramGlide:
            range = mappedRange (0.005f, 0.5f, glideSeconds, glideNormalised);
            attributes = attributes.withStringFromValueFunction (secondsText);
            break;
        default: // resonance, env mod, drive, colour, shape, accent, LFO depths: 0-100 %
            range = juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f);
            attributes = attributes.withLabel ("%").withStringFromValueFunction (percentText);
            break;
    }

    const float def = range.convertFrom0to1 (normalisedDefault);
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, version }, name, range, def, attributes);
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
juce::String RhythmicAcidProcessor::paramId (int channel, int param)
{
    static constexpr const char* names[groovebox::numParams] = { "level", "pan", "tune", "decay", "cutoff", "reso", "filter",
                                                                 "envmod", "drive", "attack", "color", "shape", "accent", "glide",
                                                                 "lfo1rate", "lfo1depth", "lfo1to", "lfo2rate", "lfo2depth", "lfo2to",
                                                                 "delay", "reverb", "duck", "model", "insert", "insertmix" };
    return param >= 0 && param < groovebox::numParams ? channelId (channel, names[param]) : juce::String();
}

juce::AudioProcessorValueTreeState::ParameterLayout RhythmicAcidProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (int c = 0; c < numChannels; ++c)
    {
        const juce::String name (displayNames[c]);
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> ("ch" + juce::String (c + 1), name, " | ");

        group->addChild (soundParameter (levelId (c), name + " Level", groovebox::paramLevel, c));
        group->addChild (soundParameter (panId (c), name + " Pan", groovebox::paramPan, c));
        group->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { muteId (c), 1 }, name + " Mute", false));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { outputId (c), 1 }, name + " Output", juce::StringArray { "Main", "Own Output" }, 0));
        for (int k = groovebox::paramTune; k < groovebox::numParams; ++k)
            group->addChild (soundParameter (paramId (c, k), name + " " + groovebox::paramName (k, c), k, c));
        group->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { soloId (c), 4 }, name + " Solo", false));
        group->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { externalId (c), 11 }, name + " Outside Only", false));
        juce::StringArray instruments;
        for (int r = 0; r < groovebox::numRoles; ++r)
            instruments.add (groovebox::instrumentName ((groovebox::Role) r));
        group->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { instrumentId (c), 15 }, name + " Instrument",
                                                                       instruments, (int) groovebox::roleOf (c)));

        layout.add (std::move (group));
    }

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "master", 1 }, "Master Level", levelRange(), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (decibelText)));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "tempo", 1 }, "Tempo", juce::NormalisableRange<float> (40.0f, 240.0f, 0.1f), 120.0f,
        juce::AudioParameterFloatAttributes().withLabel ("BPM")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })));

    juce::StringArray patterns;
    for (int i = 0; i < groovebox::numPatterns; ++i)
        patterns.add (groovebox::patternName (i));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "pattern", 2 }, "Pattern", patterns, 0));

    // The mix (phase 4)
    {
        using namespace groovebox;
        const auto names = [] (int count, const char* (*name) (int) noexcept)
        {
            juce::StringArray items;
            for (int i = 0; i < count; ++i)
                items.add (name (i));
            return items;
        };
        const auto percent = [] (const char* id, const char* name, float def)
        {
            return std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, 4 }, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
                juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (percentText));
        };
        const MixSettings d;
        auto mix = std::make_unique<juce::AudioProcessorParameterGroup> ("mix", "Mix", "|");
        mix->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "delay_type", 4 }, "Delay Type", names (numDelayTypes, delayTypeName), d.delayType));
        mix->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "delay_time", 4 }, "Delay Time", names (numDelayTimes, delayTimeName), d.delayTime));
        mix->addChild (percent ("delay_feedback", "Delay Feedback", 100.0f * d.delayFeedback));
        mix->addChild (percent ("delay_tone", "Delay Tone", 100.0f * d.delayTone));
        mix->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "reverb_type", 4 }, "Reverb Type", names (numReverbTypes, reverbTypeName), d.reverbType));
        mix->addChild (percent ("reverb_decay", "Reverb Decay", 100.0f * d.reverbDecay));
        mix->addChild (percent ("reverb_tone", "Reverb Tone", 100.0f * d.reverbTone));
        mix->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "duck_release", 4 }, "Duck Release", juce::NormalisableRange<float> (20.0f, 1000.0f, 1.0f, 0.5f), 1000.0f * d.duckRelease,
            juce::AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; })));
        mix->addChild (percent ("compressor", "Compressor", 100.0f * d.compressor));
        mix->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "limiter", 4 }, "Limiter", d.limiter));
        mix->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "tight_low", 19 }, "Tight Low", true));
        {
            juce::StringArray qualities, levels;
            for (int q = 0; q < groovebox::numQualities; ++q)
                qualities.add (groovebox::qualityName (q));
            for (const float db : ceilings)
                levels.add (juce::String (db, 1) + " dB");
            mix->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "quality", 20 }, "Quality", qualities, groovebox::qualityHigh));
            mix->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "ceiling", 20 }, "Limiter Ceiling", levels, 0));
        }
        mix->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "input_level", 4 }, "Input Level", levelRange(), -60.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (decibelText)));
        mix->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "input_pan", 4 }, "Input Pan", juce::NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (panText)));
        mix->addChild (percent ("input_delay", "Input Delay", 0.0f));
        mix->addChild (percent ("input_reverb", "Input Reverb", 0.0f));
        mix->addChild (percent ("input_duck", "Input Duck", 0.0f));
        layout.add (std::move (mix));
    }

    // Playing live (phase 5)
    {
        juce::StringArray roots, scales;
        for (int i = 0; i < 12; ++i)
            roots.add (groovebox::rootName (i));
        for (int i = 0; i < groovebox::numScales; ++i)
            scales.add (groovebox::scaleName (i));
        auto live = std::make_unique<juce::AudioProcessorParameterGroup> ("live", "Live", "|");
        live->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "record", 5 }, "Record", false));
        live->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "quantize", 5 }, "Quantize", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (percentText)));
        live->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "scale_lock", 5 }, "Scale Lock", false));
        live->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "scale_root", 5 }, "Scale Root", roots, 9));
        live->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "scale", 5 }, "Scale", scales, 2));
        layout.add (std::move (live));
    }

    // Funny mode and the tempo lock (phase 6)
    {
        const auto percent = [] (const char* id, const char* name)
        {
            return std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, 6 }, name, juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f,
                juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (percentText));
        };
        auto funny = std::make_unique<juce::AudioProcessorParameterGroup> ("funny", "Funny Mode", "|");
        funny->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "funny", 6 }, "Funny Mode", false));
        funny->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "funny_key", 6 }, "Key Follow", true));
        funny->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "funny_echo", 6 }, "Echo", true));
        funny->addChild (percent ("funny_hits", "Hits"));
        funny->addChild (percent ("funny_energy", "Energy"));
        funny->addChild (percent ("funny_space", "Space"));
        funny->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "tempo_lock", 6 }, "Tempo Lock", false));
        funny->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "funny_chords", 18 }, "Follow Chords", false));
        funny->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "funny_build", 18 }, "Build", false));
        layout.add (std::move (funny));
    }

    // Performing (phase 7)
    {
        const auto percent = [] (const char* id, const char* name, float lowest, float def)
        {
            return std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, 7 }, name, juce::NormalisableRange<float> (lowest, 100.0f, 1.0f), def,
                juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (percentText));
        };
        juce::StringArray scenes, divisions;
        for (int i = 0; i < groovebox::numScenes; ++i)
            scenes.add (juce::String (i + 1));
        for (int i = 0; i < groovebox::numStutterDivisions; ++i)
            divisions.add (groovebox::stutterDivisionName (i));
        auto perform = std::make_unique<juce::AudioProcessorParameterGroup> ("perform", "Perform", "|");
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "fill", 7 }, "Fill", false));
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "song_mode", 7 }, "Song Mode", false));
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "arrange_mode", 17 }, "Arrangement Mode", false));
        perform->addChild (percent ("crossfader", "Crossfader", 0.0f, 0.0f));
        perform->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "scene_a", 7 }, "Scene A", scenes, 0));
        perform->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "scene_b", 7 }, "Scene B", scenes, 1));
        perform->addChild (percent ("perf_filter", "DJ Filter", -100.0f, 0.0f));
        perform->addChild (percent ("perf_reso", "DJ Filter Resonance", 0.0f, 30.0f));
        perform->addChild (percent ("perf_throw", "FX Throw", 0.0f, 0.0f));
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "stutter", 7 }, "Stutter", false));
        perform->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "stutter_div", 7 }, "Stutter Length", divisions, 2));
        perform->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "tape_stop", 7 }, "Tape Stop", false));
        perform->addChild (percent ("build_up", "Build-Up", 0.0f, 0.0f));
        layout.add (std::move (perform));
    }

    // Outside gear (phase 11)
    {
        juce::StringArray cvChannels { "Off" };
        for (int c = 0; c < groovebox::activeChannels; ++c)
            cvChannels.add (displayNames[c]);
        auto ext = std::make_unique<juce::AudioProcessorParameterGroup> ("external", "Outside Gear", "|");
        ext->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "midi_out", 11 }, "MIDI Out",
                                                                     juce::StringArray { "Off", "Sequencer", "Everything" }, 0));
        ext->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "midi_thru", 11 }, "MIDI Thru", false));
        ext->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "clock_out", 11 }, "MIDI Clock Out", false));
        ext->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "clock_in", 11 }, "MIDI Clock In", false));
        ext->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "cv_channel", 11 }, "CV Channel", cvChannels, 0));
        ext->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "cv_scale", 11 }, "CV Scale",
                                                                     juce::StringArray { "1 V/oct, +-10 V", "1 V/oct, +-5 V", "1.2 V/oct, +-10 V" }, 0));
        layout.add (std::move (ext));
    }

    // Looping and the timing help (phase 12)
    {
        juce::StringArray repeats;
        for (int i = 0; i < groovebox::numRepeatLengths; ++i)
            repeats.add (groovebox::repeatLengthName (i));
        auto loop = std::make_unique<juce::AudioProcessorParameterGroup> ("loop", "Loop", "|");
        loop->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "repeat", 12 }, "Repeat", repeats, 0));
        loop->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "timing_help", 12 }, "Timing Help", true));
        loop->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "timing_window", 12 }, "Timing Help Window", juce::NormalisableRange<float> (5.0f, 80.0f, 1.0f), 30.0f,
            juce::AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; })));
        loop->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "loop_source", 12 }, "Loop Source",
                                                                      juce::StringArray { "Mix", "Input" }, 0));
        loop->addChild (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "loop_length", 12 }, "Loop Length",
                                                                      juce::StringArray { "Free", "1 Bar", "2 Bars", "4 Bars", "8 Bars" }, 2));
        loop->addChild (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { "loop_level", 12 }, "Loop Level", levelRange(), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (decibelText)));
        loop->addChild (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "loop_replaces", 13 }, "Loop Replaces Pattern", true));
        layout.add (std::move (loop));
    }

    return layout;
}

RhythmicAcidProcessor::RhythmicAcidProcessor()
    : AudioProcessor (makeBuses()),
      parameters (*this, nullptr, "PARAMETERS", createLayout()),
      bank (groovebox::makeDefaultBank())
{
    for (int c = 0; c < numChannels; ++c)
    {
        auto& p = channelParameters[(size_t) c];
        for (int k = 0; k < groovebox::numParams; ++k)
            p.sound[(size_t) k] = parameters.getParameter (paramId (c, k));
        p.mute = parameters.getRawParameterValue (muteId (c));
        p.output = parameters.getRawParameterValue (outputId (c));
        p.solo = parameters.getRawParameterValue (soloId (c));
        p.external = parameters.getRawParameterValue (externalId (c));
        p.instrument = parameters.getRawParameterValue (instrumentId (c));
    }

    for (size_t i = 0; i < mixIds.size(); ++i)
        mixParameters[i] = parameters.getRawParameterValue (mixIds[i]);
    masterLevel = parameters.getRawParameterValue ("master");
    recordOn = parameters.getRawParameterValue ("record");
    quantizeAmount = parameters.getRawParameterValue ("quantize");
    scaleLock = parameters.getRawParameterValue ("scale_lock");
    scaleRoot = parameters.getRawParameterValue ("scale_root");
    scaleChoice = parameters.getRawParameterValue ("scale");
    {
        const char* ids[] = { "funny", "funny_key", "funny_echo", "funny_hits", "funny_energy", "funny_space", "tempo_lock" };
        for (size_t i = 0; i < funnyParameters.size(); ++i)
            funnyParameters[i] = parameters.getRawParameterValue (ids[i]);
        for (size_t i = 0; i < performParameters.size(); ++i)
            performParameters[i] = parameters.getRawParameterValue (performIds[i]);
        for (size_t i = 0; i < externalParameters.size(); ++i)
            externalParameters[i] = parameters.getRawParameterValue (externalIds[i]);
        for (size_t i = 0; i < loopParameters.size(); ++i)
            loopParameters[i] = parameters.getRawParameterValue (loopIds[i]);
    }
    tempo = parameters.getRawParameterValue ("tempo");
    arrangeMode = parameters.getRawParameterValue ("arrange_mode");
    funnyChords = parameters.getRawParameterValue ("funny_chords");
    funnyBuild = parameters.getRawParameterValue ("funny_build");
    for (int c = 0; c < numChannels; ++c)
    {
        clipSources[(size_t) c].store (groovebox::clipFollow);
        clipSerials[(size_t) c].store (0u);
    }
    patternChoice = parameters.getRawParameterValue ("pattern");

    audioBank = new groovebox::Bank (*bank);
    setSample (groovebox::makeDefaultSample (48000.0), true);
    startTimerHz (30);
}

RhythmicAcidProcessor::~RhythmicAcidProcessor()
{
    stopTimer();
    delete audioBank;
    delete incomingBank.exchange (nullptr);
    delete retiredBank.exchange (nullptr);
    delete audioSample;
    delete incomingSample.exchange (nullptr);
    delete retiredSample.exchange (nullptr);
}

//==============================================================================
void RhythmicAcidProcessor::copyPattern (int index, groovebox::Pattern& out) const
{
    const juce::ScopedLock sl (bankLock);
    out = bank->patterns[(size_t) juce::jlimit (0, groovebox::numPatterns - 1, index)];
}

void RhythmicAcidProcessor::publishBank()
{
    std::unique_ptr<groovebox::Bank> copy;
    {
        const juce::ScopedLock sl (bankLock);
        if (! bankChanged)
            return;
        copy = std::make_unique<groovebox::Bank> (*bank);
        bankChanged = false;
    }

    delete incomingBank.exchange (copy.release(), std::memory_order_acq_rel); // one the audio thread never took
    delete retiredBank.exchange (nullptr, std::memory_order_acq_rel);
}

void RhythmicAcidProcessor::takeNewBank() noexcept
{
    // Only when the last retired bank has been collected, so nothing is ever lost or freed here.
    if (incomingBank.load (std::memory_order_acquire) == nullptr || retiredBank.load (std::memory_order_acquire) != nullptr)
        return;

    if (auto* fresh = incomingBank.exchange (nullptr, std::memory_order_acq_rel))
    {
        retiredBank.store (audioBank, std::memory_order_release);
        audioBank = fresh;
    }
}

void RhythmicAcidProcessor::timerCallback()
{
    publishBank();
    delete retiredBank.exchange (nullptr, std::memory_order_acq_rel);
    delete retiredSample.exchange (nullptr, std::memory_order_acq_rel);
    collectRecording();
    collectRecordedSteps();
    applyMidiControllers();
    looper.serviceMemory();

    // A MIDI program change: let the Pattern parameter follow.
    int program = programRequest.load();
    if (program >= 0)
    {
        selectPattern (program);
        if (getSelectedPattern() == program)
            programRequest.compare_exchange_strong (program, -1);
    }
}

//==============================================================================
std::shared_ptr<const groovebox::SampleData> RhythmicAcidProcessor::getSample() const
{
    const juce::ScopedLock sl (sampleLock);
    return sample;
}

void RhythmicAcidProcessor::setSample (std::unique_ptr<groovebox::SampleData> fresh, bool isDefault)
{
    if (fresh == nullptr)
        return;

    auto copy = std::make_unique<groovebox::SampleData> (*fresh);
    {
        const juce::ScopedLock sl (sampleLock);
        sample = std::move (fresh);
        sampleIsDefault = isDefault;
    }
    delete incomingSample.exchange (copy.release(), std::memory_order_acq_rel); // one the audio thread never took
    ++sampleVersion;
}

void RhythmicAcidProcessor::takeNewSample() noexcept
{
    if (incomingSample.load (std::memory_order_acquire) == nullptr || retiredSample.load (std::memory_order_acquire) != nullptr)
        return;

    if (auto* fresh = incomingSample.exchange (nullptr, std::memory_order_acq_rel))
    {
        retiredSample.store (audioSample, std::memory_order_release);
        audioSample = fresh;
    }
}

bool RhythmicAcidProcessor::loadSampleFile (const juce::File& file, juce::String& error)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0 || reader->sampleRate <= 0.0)
    {
        error = "Can't read " + file.getFileName() + " as audio";
        return false;
    }

    const auto longest = (juce::int64) (groovebox::maxSampleSeconds * reader->sampleRate);
    const int n = (int) juce::jmin (reader->lengthInSamples, longest);
    auto loaded = std::make_unique<groovebox::SampleData>();
    loaded->sampleRate = reader->sampleRate;
    loaded->name = file.getFileNameWithoutExtension().toStdString();
    loaded->left.assign ((size_t) n, 0.0f);
    loaded->right.assign ((size_t) n, 0.0f);
    float* channels[2] = { loaded->left.data(), loaded->right.data() };
    juce::AudioBuffer<float> view (channels, 2, n);
    if (! reader->read (&view, 0, n, 0, true, true))
    {
        error = "Can't read " + file.getFileName();
        return false;
    }
    if (reader->numChannels == 1)
        loaded->right = loaded->left;

    error = reader->lengthInSamples > longest ? "Kept the first 30 seconds" : juce::String();
    setSample (std::move (loaded));
    return true;
}

groovebox::SamplerSettings RhythmicAcidProcessor::getSamplerSettings() const noexcept
{
    groovebox::SamplerSettings s;
    s.slices = samplerSlices.load();
    s.reverse = samplerReverse.load();
    s.stretchBars = samplerStretch.load();
    return s;
}

void RhythmicAcidProcessor::setSamplerSettings (const groovebox::SamplerSettings& s) noexcept
{
    samplerSlices = juce::jlimit (1, groovebox::maxSlices, s.slices);
    samplerReverse = s.reverse;
    samplerStretch = juce::jlimit (0, 16, s.stretchBars);
}

void RhythmicAcidProcessor::startRecording (groovebox::Recorder::Source source, int bars)
{
    auto& recorder = engine.getRecorder();
    if (recorder.getState() == groovebox::Recorder::State::done)
        collectRecording();
    const double rate = preparedRate.load();
    recorder.arm (source, bars, rate > 0.0 ? rate : 48000.0);
}

groovebox::Recorder::State RhythmicAcidProcessor::getRecorderState() const noexcept
{
    return const_cast<groovebox::Engine&> (engine).getRecorder().getState();
}

void RhythmicAcidProcessor::collectRecording()
{
    auto& recorder = engine.getRecorder();
    if (recorder.getState() != groovebox::Recorder::State::done)
        return;

    auto recorded = std::make_unique<groovebox::SampleData>();
    const bool resampled = recorder.getSource() == groovebox::Recorder::Source::output;
    if (recorder.takeResult (*recorded))
    {
        recorded->name = (resampled ? "Resample " : "Recording ") + std::to_string (++recordings);
        setSample (std::move (recorded));
    }
}

void RhythmicAcidProcessor::slicesToSteps (int index)
{
    const int slices = samplerSlices.load();
    editPattern (index, [slices] (groovebox::Pattern& p)
    {
        auto& track = p.tracks[7];
        for (auto& step : track.steps)
            step = groovebox::Step {};
        const int count = juce::jmin (slices, (int) track.length);
        for (int i = 0; i < count; ++i)
        {
            auto& step = track.steps[(size_t) (i * track.length / count)];
            step.setFlag (groovebox::Step::trigFlag, true);
            step.note = (std::uint8_t) (60 + i);
            step.velocity = 100;
        }
    });
}

void RhythmicAcidProcessor::selectPattern (int index)
{
    if (auto* p = parameters.getParameter ("pattern"))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (0, groovebox::numPatterns - 1, index)));
}

int RhythmicAcidProcessor::getSelectedPattern() const noexcept
{
    return juce::roundToInt (patternChoice->load());
}

void RhythmicAcidProcessor::launchClip (int channel, int pattern)
{
    channel = juce::jlimit (0, numChannels - 1, channel);
    clipSerials[(size_t) channel].fetch_add (1u);
    clipSources[(size_t) channel].store (pattern < 0 ? groovebox::clipStop : juce::jlimit (0, groovebox::numPatterns - 1, pattern));
}

void RhythmicAcidProcessor::launchScene (int pattern)
{
    selectPattern (pattern);
    for (int c = 0; c < numChannels; ++c)
    {
        clipSerials[(size_t) c].fetch_add (1u);
        clipSources[(size_t) c].store (groovebox::clipFollow);
    }
}

void RhythmicAcidProcessor::followPattern (int channel)
{
    channel = juce::jlimit (0, numChannels - 1, channel);
    clipSerials[(size_t) channel].fetch_add (1u);
    clipSources[(size_t) channel].store (groovebox::clipFollow);
}

void RhythmicAcidProcessor::setKeysTranspose (int channel, bool on) noexcept
{
    keysTransposing[(size_t) juce::jlimit (0, numChannels - 1, channel)].store (on);
}

bool RhythmicAcidProcessor::isKeysTranspose (int channel) const noexcept
{
    return keysTransposing[(size_t) juce::jlimit (0, numChannels - 1, channel)].load();
}

void RhythmicAcidProcessor::setChain (const Chain& chain)
{
    const int length = juce::jmin ((int) chain.patterns.size(), (int) chainPatterns.size());
    for (int i = 0; i < length; ++i)
        chainPatterns[(size_t) i].store (juce::jlimit (0, groovebox::numPatterns - 1, chain.patterns[(size_t) i]));
    chainLength.store (length);
    chainChannel.store (juce::jlimit (-1, numChannels - 1, chain.channel));
    chainOn.store (chain.on);
}

RhythmicAcidProcessor::Chain RhythmicAcidProcessor::getChain() const
{
    Chain chain;
    chain.on = chainOn.load();
    chain.channel = chainChannel.load();
    for (int i = 0; i < chainLength.load(); ++i)
        chain.patterns.push_back (chainPatterns[(size_t) i].load());
    return chain;
}

void RhythmicAcidProcessor::stopAllClips()
{
    for (int c = 0; c < numChannels; ++c)
        launchClip (c, -1);
}

int RhythmicAcidProcessor::getClip (int channel) const noexcept
{
    return clipSources[(size_t) juce::jlimit (0, numChannels - 1, channel)].load();
}

bool RhythmicAcidProcessor::isArranging() const noexcept
{
    return arrangeMode->load() > 0.5f;
}

void RhythmicAcidProcessor::setArrangeCells (int channel, int firstBar, int lastBar, int pattern)
{
    editBank ([=] (groovebox::Bank& b)
    {
        auto& a = b.arrangement;
        const int from = juce::jlimit (0, groovebox::maxArrangeBars - 1, juce::jmin (firstBar, lastBar));
        const int to = juce::jlimit (0, groovebox::maxArrangeBars - 1, juce::jmax (firstBar, lastBar));
        for (int c = channel < 0 ? 0 : channel; c <= (channel < 0 ? numChannels - 1 : juce::jmin (channel, numChannels - 1)); ++c)
            for (int bar = from; bar <= to; ++bar)
                a.cells[(size_t) c][(size_t) bar] = (std::int8_t) (pattern < 0 ? -1 : juce::jlimit (0, groovebox::numPatterns - 1, pattern));
        if (pattern >= 0)
            a.length = (std::uint8_t) juce::jmax ((int) a.length, to + 1);
    });
}

void RhythmicAcidProcessor::playArrangementFrom (int bar)
{
    bar = juce::jlimit (0, groovebox::maxArrangeBars - 1, bar);
    editBank ([bar] (groovebox::Bank& b) { b.arrangement.start = (std::uint8_t) bar; });
    arrangeJumpWord.store (groovebox::Sequencer::arrangeJump (bar, ++arrangeJumps), std::memory_order_release);
}

void RhythmicAcidProcessor::setArrangeLength (int bars)
{
    editBank ([bars] (groovebox::Bank& b) { b.arrangement.length = (std::uint8_t) juce::jlimit (0, groovebox::maxArrangeBars, bars); });
}

void RhythmicAcidProcessor::arrangeSong()
{
    editBank ([] (groovebox::Bank& b) { b.arrangeSong(); });
}

void RhythmicAcidProcessor::clearArrangement()
{
    editBank ([] (groovebox::Bank& b) { b.arrangement.clear(); });
}

groovebox::Arrangement RhythmicAcidProcessor::getArrangement() const
{
    groovebox::Arrangement a;
    readBank ([&a] (const groovebox::Bank& b) { a = b.arrangement; });
    return a;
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
    soundFeed.prepare (sampleRate);
    looper.prepare (sampleRate);
    looper.serviceMemory();
    loopInput.setSize (2, juce::jmax (16, samplesPerBlock));
    loopLimiter.prepare (sampleRate);
    loopLimiter.reset();
    numLoopWaiting = 0;
    loopClockWasRunning = loopStoppedByClock = loopReplacing = false;
    loopPeak = 0.0f;
    loopReplacingNow.store (false);
    preparedRate = sampleRate;
    preparedBlock = samplesPerBlock;
    thru.ensureSize (65536);
}

//==============================================================================
groovebox::Settings RhythmicAcidProcessor::readSettings() const noexcept
{
    groovebox::Settings s;

    for (int c = 0; c < numChannels; ++c)
    {
        const auto& p = channelParameters[(size_t) c];
        auto& ch = s.channels[(size_t) c];
        for (int k = 0; k < groovebox::numParams; ++k)
            ch.params[(size_t) k] = p.sound[(size_t) k]->getValue();
        ch.mute = p.mute->load() > 0.5f;
        ch.solo = p.solo->load() > 0.5f;
        ch.external = p.external->load() > 0.5f;
        ch.ownOutput = p.output->load() > 0.5f;
        ch.role = (groovebox::Role) juce::jlimit (0, groovebox::numRoles - 1, juce::roundToInt (p.instrument->load()));
    }

    const auto mix = [this] (MixParam which) { return mixParameters[(size_t) which]->load(); };
    auto& m = s.mix;
    m.delayType = juce::roundToInt (mix (mixDelayType));
    m.delayTime = juce::roundToInt (mix (mixDelayTime));
    m.delayFeedback = mix (mixDelayFeedback) / 100.0f;
    m.delayTone = mix (mixDelayTone) / 100.0f;
    m.reverbType = juce::roundToInt (mix (mixReverbType));
    m.reverbDecay = mix (mixReverbDecay) / 100.0f;
    m.reverbTone = mix (mixReverbTone) / 100.0f;
    m.duckRelease = mix (mixDuckRelease) / 1000.0f;
    m.compressor = mix (mixCompressor) / 100.0f;
    m.limiter = mix (mixLimiter) > 0.5f;
    m.tightLow = mix (mixTightLow) > 0.5f;
    m.ceiling = juce::Decibels::decibelsToGain (ceilings[(size_t) juce::jlimit (0, (int) ceilings.size() - 1, juce::roundToInt (mix (mixCeiling)))]);
    s.quality = juce::jlimit (0, groovebox::numQualities - 1, juce::roundToInt (mix (mixQuality)));
    m.inputLevel = gainOf (mix (mixInputLevel));
    m.inputPan = mix (mixInputPan) / 100.0f;
    m.inputDelay = mix (mixInputDelay) / 100.0f;
    m.inputReverb = mix (mixInputReverb) / 100.0f;
    m.inputDuck = mix (mixInputDuck) / 100.0f;

    s.record = recordOn->load() > 0.5f;
    s.quantize = quantizeAmount->load() / 100.0f;
    s.scaleLock = scaleLock->load() > 0.5f;
    s.scaleRoot = juce::roundToInt (scaleRoot->load());
    s.scale = juce::roundToInt (scaleChoice->load());

    s.funny.on = funnyParameters[0]->load() > 0.5f;
    s.funny.followKey = funnyParameters[1]->load() > 0.5f;
    s.funny.echo = funnyParameters[2]->load() > 0.5f;
    s.funny.hits = funnyParameters[3]->load() / 100.0f;
    s.funny.energy = funnyParameters[4]->load() / 100.0f;
    s.funny.space = funnyParameters[5]->load() / 100.0f;
    s.funny.followChords = funnyChords->load() > 0.5f;
    s.funny.build = funnyBuild->load() > 0.5f;
    s.tempoLock = funnyParameters[6]->load() > 0.5f;

    const auto perform = [this] (int i) { return performParameters[(size_t) i]->load(); };
    s.fill = perform (0) > 0.5f;
    s.songMode = perform (1) > 0.5f;
    s.arrangeMode = arrangeMode->load() > 0.5f;
    s.arrangeJump = arrangeJumpWord.load (std::memory_order_acquire);
    for (int c = 0; c < numChannels; ++c)
    {
        s.clips[(size_t) c] = { clipSources[(size_t) c].load (std::memory_order_relaxed), clipSerials[(size_t) c].load (std::memory_order_relaxed) };
        s.channels[(size_t) c].keysTranspose = keysTransposing[(size_t) c].load (std::memory_order_relaxed);
    }
    s.chainChannel = chainOn.load (std::memory_order_relaxed) ? chainChannel.load (std::memory_order_relaxed) : -1;
    s.chainLength = chainLength.load (std::memory_order_relaxed);
    for (size_t i = 0; i < s.chain.size(); ++i)
        s.chain[i] = (std::int8_t) chainPatterns[i].load (std::memory_order_relaxed);
    s.crossfader = perform (2) / 100.0f;
    s.sceneA = juce::roundToInt (perform (3));
    s.sceneB = juce::roundToInt (perform (4));
    s.perform.filter = perform (5) / 100.0f;
    s.perform.resonance = perform (6) / 100.0f;
    s.perform.fxThrow = perform (7) / 100.0f;
    s.perform.stutter = perform (8) > 0.5f;
    s.perform.stutterDivision = juce::roundToInt (perform (9));
    s.perform.tapeStop = perform (10) > 0.5f;
    s.perform.buildUp = perform (11) / 100.0f;
    s.perform.repeat = juce::roundToInt (loopParameters[0]->load());
    s.patternSilent = loopReplacing;
    s.timingWindow = loopParameters[1]->load() > 0.5f ? loopParameters[2]->load() / 1000.0f : 0.0f;

    s.cvChannel = juce::roundToInt (externalParameters[4]->load()) - 1;
    static constexpr float scales[] = { 0.1f, 0.2f, 0.12f };
    s.cvPerOctave = scales[juce::jlimit (0, 2, juce::roundToInt (externalParameters[5]->load()))];

    s.master = gainOf (masterLevel->load());
    s.ownClock = ownClock.load();
    s.sample = audioSample;
    s.sampler = getSamplerSettings();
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

    // An outside MIDI clock leads while it runs.
    if (externalParameters[3]->load() > 0.5f && clockInFresh && tickInterval > 0.0)
    {
        t.bpm = 60.0 * preparedRate.load() / (24.0 * tickInterval);
        t.hostPlaying = clockInRunning;
        t.hostBeat = clockInBeat;
        fromHost = true;
    }

    hostPlaying = t.hostPlaying;
    hostTempo = fromHost;
    currentBpm = t.bpm;
    return t;
}

void RhythmicAcidProcessor::collectNotes (const juce::MidiBuffer& midi, int numSamples) noexcept
{
    numNotes = 0;
    const auto add = [this] (int offset, int number, float velocity, bool on, int channel = -1, bool accent = false)
    {
        if (numNotes < (int) notes.size())
        {
            notes[(size_t) numNotes] = { offset, number, velocity, on, channel };
            notes[(size_t) numNotes++].accent = accent;
        }
    };

    // The computer keyboard plays at the start of the block.
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    keyFifo.prepareToRead (keyFifo.getNumReady(), start1, size1, start2, size2);
    for (int i = 0; i < size1 + size2; ++i)
    {
        const auto& k = keyNotes[(size_t) (i < size1 ? start1 + i : start2 + i - size1)];
        add (0, k.note, k.velocity, k.on, k.channel, k.accent);
    }
    keyFifo.finishedRead (size1 + size2);

    // MIDI clock in: where the outside clock stood at this block's start, then what came in during it.
    clockInFresh = lastTickSample >= 0 && blockStartSample - lastTickSample < (std::int64_t) (0.5 * preparedRate.load());
    if (clockInRunning && tickInterval > 0.0)
        clockInBeat = ((double) clockTicks + juce::jlimit (0.0, 1.0, (double) (blockStartSample - lastTickSample) / tickInterval)) / 24.0;
    midiClockBpm = clockInFresh && tickInterval > 0.0 ? 60.0 * preparedRate.load() / (24.0 * tickInterval) : 0.0;

    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage();
        const int offset = juce::jlimit (0, juce::jmax (0, numSamples - 1), metadata.samplePosition);

        if (message.isMidiClock())
        {
            const auto at = blockStartSample + offset;
            if (lastTickSample >= 0)
            {
                const double gap = (double) (at - lastTickSample);
                if (gap > 0.0 && gap < preparedRate.load())
                    tickInterval = tickInterval <= 0.0 ? gap : tickInterval * 0.9 + gap * 0.1;
            }
            lastTickSample = at;
            if (clockInRunning)
                ++clockTicks;
            continue;
        }
        if (message.isMidiStart())    { clockInRunning = true; clockTicks = 0; continue; }
        if (message.isMidiContinue()) { clockInRunning = true; continue; }
        if (message.isMidiStop())     { clockInRunning = false; continue; }
        if (message.isAllNotesOff() || message.isAllSoundOff())   // a host's or a controller's panic
        {
            allNotesOff = true;
            continue;
        }
        if (message.isSongPositionPointer())
        {
            clockTicks = (std::int64_t) message.getSongPositionPointerMidiBeat() * 6;
            continue;
        }

        // MIDI channel 1 plays through the key zones; channels 2-12 play that channel directly.
        const int target = message.getChannel() >= 2 && message.getChannel() <= numChannels ? message.getChannel() - 1 : -1;
        if (message.isNoteOn())
        {
            add (offset, message.getNoteNumber(), message.getFloatVelocity(), true, target);
            lastNote = message.getNoteNumber();
            lastVelocity = message.getFloatVelocity();
            notesReceived.fetch_add (1);
        }
        else if (message.isNoteOff())
        {
            add (offset, message.getNoteNumber(), 0.0f, false, target);
        }
        else if (message.isProgramChange() && message.getProgramChangeNumber() < groovebox::numPatterns)
        {
            programRequest = message.getProgramChangeNumber();
        }
        else if (message.isController())
        {
            int w1 = 0, n1 = 0, w2 = 0, n2 = 0;
            controllerFifo.prepareToWrite (1, w1, n1, w2, n2);
            if (n1 + n2 > 0)
                controllerMoves[(size_t) (n1 > 0 ? w1 : w2)] = { (std::uint8_t) message.getChannel(), (std::uint8_t) message.getControllerNumber(),
                                                                  (std::uint8_t) message.getControllerValue() };
            controllerFifo.finishedWrite (n1 + n2);
        }
    }
}

void RhythmicAcidProcessor::writeMidiOut (juce::MidiBuffer& midi, int numSamples) noexcept
{
    juce::ignoreUnused (numSamples);
    const int mode = juce::roundToInt (externalParameters[0]->load());   // off, sequencer, everything
    if (mode == 0)
    {
        if (midiOutWasOn)   // nothing left hanging on the gear
            for (int c = 1; c <= numChannels; ++c)
                midi.addEvent (juce::MidiMessage::allNotesOff (c), 0);
        midiOutWasOn = false;
        return;
    }
    midiOutWasOn = true;

    // Note-ons and their note-offs, MIDI channel = channel, on the samples they play.
    for (int i = 0; i < engine.getNumReleases(); ++i)
    {
        const auto& r = engine.getRelease (i);
        if (r.fromSequencer || mode == 2)
            midi.addEvent (juce::MidiMessage::noteOff (r.channel + 1, r.note), r.sampleOffset);
    }
    for (int i = 0; i < engine.getNumTriggers(); ++i)
    {
        const auto& t = engine.getTrigger (i);
        if (! t.fromSequencer && mode != 2)
            continue;
        midi.addEvent (juce::MidiMessage::noteOn (t.channel + 1, t.note, t.velocity), t.sampleOffset);
        notesSent.fetch_add (1);
    }
}

void RhythmicAcidProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const auto started = juce::Time::getHighResolutionTicks();

    takeNewBank();
    takeNewSample();
    collectNotes (midi, numSamples);
    if (allNotesOff)
    {
        engine.releaseAll();
        allNotesOff = false;
    }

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

    // The looper's input, when it loops the sidechain: copied now, the engine writes the outputs next.
    const bool loopsInput = juce::roundToInt (loopParameters[3]->load()) == 1;
    if (loopsInput && loopInput.getNumSamples() < numSamples)
        loopInput.setSize (2, numSamples, false, false, true);   // (only if the host sends a bigger block than it said)
    if (loopsInput)
        for (int c = 0; c < 2; ++c)
        {
            const float* from = sidechain[juce::jmin (c, juce::jmax (0, sidechainChannels - 1))];
            if (sidechainChannels > 0 && from != nullptr)
                loopInput.copyFrom (c, 0, from, numSamples);
            else
                loopInput.clear (c, 0, numSamples);
        }

    const auto timing = readTiming();
    auto settings = readSettings();
    settings.ownTempo = timing.bpm; // the own clock keeps the host's tempo when there is one
    const int program = programRequest.load();
    const int pattern = program >= 0 ? program : getSelectedPattern();
    engine.process (settings, timing, audioBank, pattern, notes.data(), numNotes, out, numSamples, sidechain, sidechainChannels);
    runLooper (out, numSamples);

    // The main meter, after everything.
    float peak = 0.0f;
    for (const float* side : { out.mainLeft, out.mainRight })
        if (side != nullptr)
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (side, numSamples);
            peak = std::max ({ peak, -range.getStart(), range.getEnd() });
        }
    if (peak > mainPeak.load (std::memory_order_relaxed))
        mainPeak.store (peak, std::memory_order_relaxed);
    if (peak > outputPeak.load (std::memory_order_relaxed))
        outputPeak.store (peak, std::memory_order_relaxed);
    soundFeed.process (out.mainLeft, out.mainRight, numSamples);   // for the LED screen

    // How long the block took against how long it lasts (the AUDIO page's CPU).
    {
        const double seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - started);
        const double rate = preparedRate.load();
        if (numSamples > 0 && rate > 0.0)
        {
            const auto load = (float) (seconds * rate / numSamples);
            cpuLoad.store (cpuLoad.load (std::memory_order_relaxed) * 0.95f + 0.05f * load, std::memory_order_relaxed);
            if (load > cpuPeak.load (std::memory_order_relaxed))
                cpuPeak.store (load, std::memory_order_relaxed);
        }
        lastBlockSize.store (numSamples, std::memory_order_relaxed);
    }

    // Channels the buffer has beyond the outputs (inputs only) must not echo the input.
    for (int c = getTotalNumOutputChannels(); c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);

    const bool thruOn = externalParameters[1]->load() > 0.5f;
    if (thruOn)
    {
        thru.clear();
        thru.addEvents (midi, 0, numSamples, 0);
    }
    midi.clear();
    writeMidiOut (midi, numSamples);
    writeClock (midi, numSamples);
    if (thruOn)
        midi.addEvents (thru, 0, numSamples, 0);
    blockStartSample += numSamples;
}

void RhythmicAcidProcessor::runLooper (const groovebox::Outputs& out, int numSamples) noexcept
{
    // Switches from the panel and the keys.
    loopFifo.read (loopFifo.getNumReady()).forEach ([this] (int index)
    {
        if (numLoopWaiting < (int) loopWaiting.size())
            loopWaiting[(size_t) numLoopWaiting++] = loopQueue[(size_t) index];
    });

    static constexpr double bars[] = { 0.0, 1.0, 2.0, 4.0, 8.0 };
    const bool loopsInput = juce::roundToInt (loopParameters[3]->load()) == 1;
    looper::Settings ls;
    ls.level = gainOf (loopParameters[5]->load());
    ls.monitor = ! loopsInput;            // the mix passes; the input is only recorded (it reaches the mix as the input channel)
    ls.sync = true;
    ls.quantize = looper::Quantize::Bar;
    ls.fixedBars = bars[juce::jlimit (0, 4, juce::roundToInt (loopParameters[4]->load()))];
    looper::Timing lt;
    lt.bpm = engine.getClockBpm();
    lt.beatsPerBar = 4.0;
    lt.hostPlaying = engine.wasBlockRunning();
    lt.hostBeat = engine.getBlockStartBeat();
    lt.hostBarStart = std::floor (lt.hostBeat / 4.0 + 1.0e-9) * 4.0;
    looper.beginBlock (ls, lt);

    // The loop follows the music: it stops when the clock stops, and starts again from its beginning
    // with the clock (on the bar line), so it never runs on beside the groove out of time.
    {
        const auto status = looper.getStatus();
        const bool running = lt.hostPlaying;
        const auto push = [this] (LoopSwitch type)
        {
            if (numLoopWaiting < (int) loopWaiting.size())
                loopWaiting[(size_t) numLoopWaiting++] = type;
        };
        if (loopClockWasRunning && ! running && (status.state == looper::State::Playing || status.state == looper::State::Overdubbing))
        {
            push (LoopSwitch::stopDown);
            push (LoopSwitch::stopUp);
            loopStoppedByClock = true;
        }
        else if (! loopClockWasRunning && running)
        {
            if (status.state == looper::State::Playing)   // (it ran on its own: start it again in time)
            {
                push (LoopSwitch::stopDown);
                push (LoopSwitch::stopUp);
            }
            if (status.state == looper::State::Playing || (loopStoppedByClock && status.state == looper::State::Stopped))
            {
                push (LoopSwitch::down);
                push (LoopSwitch::up);
            }
            loopStoppedByClock = false;
        }
        loopClockWasRunning = running;
    }

    if (numLoopWaiting > 0)
    {
        if (looper.acceptsEvents())
        {
            for (int i = 0; i < numLoopWaiting; ++i)
                switch (loopWaiting[(size_t) i])
                {
                    case LoopSwitch::down:     looper.mainSwitch (true); break;
                    case LoopSwitch::up:       looper.mainSwitch (false); break;
                    case LoopSwitch::stopDown: looper.stopSwitch (true); break;
                    case LoopSwitch::stopUp:   looper.stopSwitch (false); break;
                    case LoopSwitch::undo:     looper.undoSwitch(); break;
                    case LoopSwitch::clear:    looper.clear(); break;
                }
            numLoopWaiting = 0;
            loopEngaged = true;
        }
        else
        {
            looper.requestAbort();   // another thread is copying the loop: it gives way, the switches follow next block
        }
    }

    // An empty looper costs nothing: it only runs once it has been switched on.
    if (! loopEngaged || out.mainLeft == nullptr || out.mainRight == nullptr)
        return;

    // How loud what the loop records (the mix) is: a loop of silence never replaces the pattern.
    {
        const auto before = looper.getStatus();
        if (before.state == looper::State::Empty)
            loopPeak = 0.0f;
        else if (! loopsInput && (before.state == looper::State::Recording || before.state == looper::State::Overdubbing))
            for (const float* side : { out.mainLeft, out.mainRight })
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax (side, numSamples);
                loopPeak = std::max ({ loopPeak, -range.getStart(), range.getEnd() });
            }
    }

    if (loopsInput)
    {
        float* l = loopInput.getWritePointer (0);
        float* r = loopInput.getWritePointer (1);
        looper.process (l, r, numSamples);   // the input in, the loop out
        juce::FloatVectorOperations::add (out.mainLeft, l, numSamples);
        juce::FloatVectorOperations::add (out.mainRight, r, numSamples);
    }
    else
    {
        looper.process (out.mainLeft, out.mainRight, numSamples);
    }

    const auto status = looper.getStatus();
    if (status.state != looper::State::Empty && mixParameters[mixLimiter]->load() > 0.5f)
    {
        loopLimiter.setCeiling (juce::Decibels::decibelsToGain (ceilings[(size_t) juce::jlimit (0, (int) ceilings.size() - 1,
                                                                                               juce::roundToInt (mixParameters[mixCeiling]->load()))]));
        loopLimiter.process (out.mainLeft, out.mainRight, numSamples);
        const float lowest = loopLimiter.takeLowestGain();
        if (lowest < loopLimiterGain.load (std::memory_order_relaxed))
            loopLimiterGain.store (lowest, std::memory_order_relaxed);
    }
    loopReplacing = ! loopsInput && loopParameters[6]->load() > 0.5f && loopPeak > 0.001f   // (above -60 dB)
                    && (status.state == looper::State::Playing || status.state == looper::State::Overdubbing);
    if (status.state == looper::State::Empty && ! status.scheduled && numLoopWaiting == 0)
    {
        loopEngaged = false;
        loopReplacing = false;
    }
    loopReplacingNow.store (loopReplacing, std::memory_order_relaxed);
}

float RhythmicAcidProcessor::takeLimiterGain() noexcept
{
    return std::min (engine.takeLimiterGain(), loopLimiterGain.exchange (1.0f, std::memory_order_relaxed));
}

void RhythmicAcidProcessor::sendLoopSwitch (LoopSwitch type) noexcept
{
    loopFifo.write (1).forEach ([this, type] (int index) { loopQueue[(size_t) index] = type; });
}

bool RhythmicAcidProcessor::loopToSampler (juce::String& message)
{
    std::vector<float> left, right;
    double bpm = 0.0;
    std::uint32_t generation = 0;
    const auto result = looper.copyLoop (left, right, bpm, generation);
    if (result == looper::LooperEngine::Result::empty)
    {
        message = "Record a loop first";
        return false;
    }
    if (result != looper::LooperEngine::Result::ok)
    {
        message = "The loop is being recorded: try again when it plays";
        return false;
    }

    const double rate = juce::jmax (1.0, preparedRate.load());
    const auto most = (size_t) (groovebox::maxSampleSeconds * rate);
    auto data = std::make_unique<groovebox::SampleData>();
    data->left.assign (left.begin(), left.begin() + (std::ptrdiff_t) std::min (most, left.size()));
    data->right.assign (right.begin(), right.begin() + (std::ptrdiff_t) std::min (most, right.size()));
    data->sampleRate = rate;
    data->name = "Loop " + std::to_string (++loops);
    message = juce::String (data->name) + (left.size() > most ? " (its first 30 s)" : "") + " is the sample now";
    setSample (std::move (data));
    return true;
}

void RhythmicAcidProcessor::writeClock (juce::MidiBuffer& midi, int numSamples) noexcept
{
    const bool on = externalParameters[2]->load() > 0.5f;
    const bool running = on && engine.wasBlockRunning();
    const double bpm = std::max (20.0, engine.getClockBpm());
    const double samplesPerBeat = preparedRate.load() * 60.0 / bpm;
    const double startBeat = engine.getBlockStartBeat();

    if (running && ! clockOutRunning)
    {
        if (startBeat < 1.0e-3)
            midi.addEvent (juce::MidiMessage::midiStart(), 0);
        else
        {
            midi.addEvent (juce::MidiMessage::songPositionPointer ((int) std::floor (startBeat * 4.0)), 0);
            midi.addEvent (juce::MidiMessage::midiContinue(), 0);
        }
    }
    else if (! running && clockOutRunning)
    {
        midi.addEvent (juce::MidiMessage::midiStop(), 0);
    }
    clockOutRunning = running;
    if (! running)
        return;

    // 24 ticks to the beat, on the samples they fall on.
    const double endBeat = startBeat + numSamples / samplesPerBeat;
    for (auto tick = (std::int64_t) std::ceil (startBeat * 24.0 - 1.0e-9); (double) tick / 24.0 < endBeat; ++tick)
    {
        const int offset = juce::jlimit (0, numSamples - 1, (int) std::lround (((double) tick / 24.0 - startBeat) * samplesPerBeat));
        midi.addEvent (juce::MidiMessage::midiClock(), offset);
    }
}

void RhythmicAcidProcessor::setMidiOutTest (bool on) noexcept
{
    if (auto* p = parameters.getParameter ("midi_out"))
        p->setValueNotifyingHost (p->convertTo0to1 (on ? 1.0f : 0.0f));
}

//==============================================================================
RhythmicAcidProcessor::Transport RhythmicAcidProcessor::getTransport() const noexcept
{
    Transport t;
    t.hostPlaying = hostPlaying.load();
    t.hostTempo = hostTempo.load();
    t.clockRunning = engine.isClockRunning();
    t.ownClock = engine.isOwnClockRunning();
    t.midiClock = externalParameters[3]->load() > 0.5f && midiClockBpm.load() > 0.0;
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

void RhythmicAcidProcessor::playKeyNote (int note, float velocity, bool on, int channel, bool accent) noexcept
{
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    keyFifo.prepareToWrite (1, start1, size1, start2, size2);
    if (size1 > 0)
        keyNotes[(size_t) start1] = { note, velocity, on, channel, accent };
    else if (size2 > 0)
        keyNotes[(size_t) start2] = { note, velocity, on, channel, accent };
    keyFifo.finishedWrite (size1 + size2);
}

//==============================================================================
void RhythmicAcidProcessor::setRecording (bool on)
{
    if (auto* p = parameters.getParameter ("record"))
        p->setValueNotifyingHost (on ? 1.0f : 0.0f);
    if (on && ! engine.isClockRunning())
        ownClock = true;
}

bool RhythmicAcidProcessor::undoRecording()
{
    if (takeUndo == nullptr)
        return false;
    editPattern (takeUndoIndex, [this] (groovebox::Pattern& pattern) { std::swap (pattern, *takeUndo); });
    takeOpen = false;   // a new note starts a new take
    return true;
}

void RhythmicAcidProcessor::collectRecordedSteps()
{
    // Every time REC goes on, a new take starts: its first note keeps the pattern as it was, for UNDO.
    const bool recording = isRecording();
    if (recording && ! recordWasOn)
        takeOpen = false;
    recordWasOn = recording;

    groovebox::RecordedStep r;
    bool any = false;
    {
        const juce::ScopedLock sl (bankLock);
        while (engine.takeRecordedStep (r))
        {
            if (! takeOpen && r.kind == groovebox::RecordedStep::started)
            {
                takeUndoIndex = juce::jlimit (0, groovebox::numPatterns - 1, (int) r.pattern);
                takeUndo = std::make_unique<groovebox::Pattern> (bank->patterns[(size_t) takeUndoIndex]);
                takeOpen = true;
            }
            auto& track = bank->patterns[(size_t) juce::jlimit (0, groovebox::numPatterns - 1, (int) r.pattern)]
                              .tracks[(size_t) juce::jlimit (0, groovebox::maxChannels - 1, (int) r.channel)];
            auto& step = track.steps[(size_t) juce::jlimit (0, groovebox::maxSteps - 1, (int) r.step)];
            if (r.kind == groovebox::RecordedStep::started)
            {
                step = groovebox::Step {};
                step.setFlag (groovebox::Step::trigFlag, true);
                step.note = r.note;
                step.velocity = r.velocity;
                step.micro = r.micro;
                step.setFlag (groovebox::Step::accentFlag, r.accent);
            }
            else if (step.hasTrig())
            {
                step.length = r.lengthTicks;
            }
            any = true;
        }
        if (any)
            bankChanged = true;
    }
    if (any)
        publishBank();
}

void RhythmicAcidProcessor::storeScene (int index)
{
    groovebox::Scene scene;
    scene.stored = true;
    for (int c = 0; c < numChannels; ++c)
        for (int k = 0; k < groovebox::numParams; ++k)
            scene.values[(size_t) c][(size_t) k] = groovebox::Lock::encode (channelParameters[(size_t) c].sound[(size_t) k]->getValue());
    editBank ([index, &scene] (groovebox::Bank& b) { b.scenes[(size_t) juce::jlimit (0, groovebox::numScenes - 1, index)] = scene; });
}

int RhythmicAcidProcessor::applyStyle (int style, bool withPattern, std::uint32_t seed)
{
    style = juce::jlimit (0, groovebox::numStyles - 1, style);
    const auto set = [this] (const juce::String& id, float value)
    {
        if (auto* p = parameters.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };

    // The sounds, by the instrument each channel plays.
    for (int c = 0; c < numChannels; ++c)
    {
        std::array<float, groovebox::numParams> sound {};
        groovebox::styleSound (style, getInstrument (c), sound);
        for (int k = 0; k < groovebox::numParams; ++k)
            if (auto* p = channelParameters[(size_t) c].sound[(size_t) k])
                p->setValueNotifyingHost (sound[(size_t) k]);
    }

    // The mix and the scale.
    groovebox::MixSettings m;
    groovebox::styleMix (style, m);
    set ("delay_type", (float) m.delayType);
    set ("delay_time", (float) m.delayTime);
    set ("delay_feedback", 100.0f * m.delayFeedback);
    set ("delay_tone", 100.0f * m.delayTone);
    set ("reverb_type", (float) m.reverbType);
    set ("reverb_decay", 100.0f * m.reverbDecay);
    set ("reverb_tone", 100.0f * m.reverbTone);
    set ("duck_release", 1000.0f * m.duckRelease);
    set ("compressor", 100.0f * m.compressor);
    set ("limiter", m.limiter ? 1.0f : 0.0f);
    set ("scale", (float) groovebox::styleScale (style));
    set ("tempo", (float) groovebox::styleTempo (style));   // (the own clock's; a DAW keeps its own tempo)

    int slices = 16, stretch = 0;
    groovebox::styleSampler (style, slices, stretch);
    if (stretch > 0)
    {
        auto sampler = getSamplerSettings();
        sampler.slices = slices;
        sampler.stretchBars = stretch;
        setSamplerSettings (sampler);
    }
    currentStyle = style;

    if (! withPattern)
        return -1;

    // The starter pattern goes into the first empty pattern, from the one being edited on.
    const int from = getSelectedPattern();
    int target = -1;
    readBank ([from, &target] (const groovebox::Bank& b)
    {
        for (int k = 0; k < groovebox::numPatterns && target < 0; ++k)
        {
            const int i = (from + k) % groovebox::numPatterns;
            bool empty = true;
            for (const auto& t : b.patterns[(size_t) i].tracks)
                for (const auto& st : t.steps)
                    empty = empty && ! st.hasTrig();
            if (empty)
                target = i;
        }
    });
    if (target < 0)
        return -1;

    const int root = juce::roundToInt (scaleRoot->load());
    const auto roles = getInstruments();
    editPattern (target, [style, root, seed, roles] (groovebox::Pattern& p) { groovebox::styleStarter (style, p, root, seed, roles); });
    selectPattern (target);
    return target;
}

void RhythmicAcidProcessor::setAllLengths (int pattern, int steps)
{
    steps = juce::jlimit (1, groovebox::maxSteps, steps);
    editPattern (pattern, [steps] (groovebox::Pattern& p)
    {
        for (int c = 0; c < groovebox::maxChannels; ++c)
        {
            auto& t = p.tracks[(size_t) c];
            const int old = juce::jlimit (1, groovebox::maxSteps, (int) t.length);
            bool empty = true;
            for (int i = old; i < steps; ++i)
                empty = empty && ! t.steps[(size_t) i].hasTrig();
            if (empty)
                for (int i = old; i < steps; ++i)
                    t.steps[(size_t) i] = t.steps[(size_t) (i % old)];
            t.length = (std::uint8_t) steps;
        }
        p.changeLength = (std::uint16_t) juce::jmax (16, steps);
    });
}

groovebox::Role RhythmicAcidProcessor::getInstrument (int channel) const noexcept
{
    const auto* p = channelParameters[(size_t) juce::jlimit (0, numChannels - 1, channel)].instrument;
    return (groovebox::Role) juce::jlimit (0, groovebox::numRoles - 1, juce::roundToInt (p->load()));
}

groovebox::Roles RhythmicAcidProcessor::getInstruments() const noexcept
{
    groovebox::Roles roles {};
    for (int c = 0; c < numChannels; ++c)
        roles[(size_t) c] = getInstrument (c);
    return roles;
}

void RhythmicAcidProcessor::setInstrument (int channel, groovebox::Role role)
{
    using namespace groovebox;
    channel = juce::jlimit (0, numChannels - 1, channel);
    if (auto* p = parameters.getParameter (instrumentId (channel)))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) (int) role));

    // A new sound from the instrument's own (or the style's); level and pan stay as they were.
    std::array<float, numParams> sound {};
    if (currentStyle >= 0)
        styleSound (currentStyle, role, sound);
    else
        for (int k = 0; k < numParams; ++k)
            sound[(size_t) k] = defaultValue (k, role);
    for (int k = paramTune; k < numParams; ++k)
        if (auto* p = channelParameters[(size_t) channel].sound[(size_t) k])
            p->setValueNotifyingHost (sound[(size_t) k]);
}

int RhythmicAcidProcessor::addInstrument (groovebox::Role role)
{
    for (int c = 0; c < numChannels; ++c)
        if (getInstrument (c) == groovebox::Role::reserved)
        {
            setInstrument (c, role);
            return c;
        }
    return -1;
}

void RhythmicAcidProcessor::randomizeTrack (int pattern, int channel, std::uint32_t seed)
{
    using namespace groovebox;
    const int root = juce::roundToInt (scaleRoot->load()), scale = juce::roundToInt (scaleChoice->load());
    const auto role = getInstrument (channel);
    editPattern (pattern, [=] (Pattern& p)
    {
        auto& track = p.tracks[(size_t) juce::jlimit (0, maxChannels - 1, channel)];
        if (role == Role::acid)
            randomLine (track, root, scale, 45, false, seed);
        else if (role == Role::bass)
            randomLine (track, root, scale, 33, true, seed);
        else
            randomRhythm (track, role, root, scale, seed);
    });
}

void RhythmicAcidProcessor::startMidiLearn (const juce::String& parameterId)
{
    if (parameters.getParameter (parameterId) != nullptr)
        midiLearnTarget = parameterId;
}

void RhythmicAcidProcessor::forgetMidi (const juce::String& parameterId)
{
    midiBindings.erase (std::remove_if (midiBindings.begin(), midiBindings.end(), [&] (const MidiBinding& b) { return b.parameter == parameterId; }),
                        midiBindings.end());
}

juce::String RhythmicAcidProcessor::getMidiMapping (const juce::String& parameterId) const
{
    for (const auto& b : midiBindings)
        if (b.parameter == parameterId)
            return "CC " + juce::String (b.controller) + (b.channel != 1 ? " ch " + juce::String (b.channel) : juce::String());
    return {};
}

void RhythmicAcidProcessor::applyMidiControllers()
{
    int r1 = 0, n1 = 0, r2 = 0, n2 = 0;
    controllerFifo.prepareToRead (controllerFifo.getNumReady(), r1, n1, r2, n2);
    for (int i = 0; i < n1 + n2; ++i)
    {
        const auto move = controllerMoves[(size_t) (i < n1 ? r1 + i : r2 + i - n1)];
        if (midiLearnTarget.isNotEmpty())
        {
            // One controller per parameter, one parameter per controller.
            midiBindings.erase (std::remove_if (midiBindings.begin(), midiBindings.end(), [&] (const MidiBinding& b)
                                                { return b.parameter == midiLearnTarget || (b.channel == move.channel && b.controller == move.controller); }),
                                midiBindings.end());
            midiBindings.push_back ({ move.channel, move.controller, midiLearnTarget });
            midiLearnTarget = {};
        }
        for (const auto& b : midiBindings)
            if (b.channel == move.channel && b.controller == move.controller)
                if (auto* parameter = parameters.getParameter (b.parameter))
                    parameter->setValueNotifyingHost ((float) move.value / 127.0f);
    }
    controllerFifo.finishedRead (n1 + n2);
}

bool RhythmicAcidProcessor::saveProject (const juce::File& file)
{
    juce::MemoryBlock state;
    getStateInformation (state);
    return file.replaceWithData (state.getData(), state.getSize());
}

bool RhythmicAcidProcessor::loadProject (const juce::File& file, juce::String& error)
{
    juce::MemoryBlock data;
    if (! file.loadFileAsData (data))
    {
        error = "Can't read " + file.getFileName();
        return false;
    }
    const auto xml = getXmlFromBinary (data.getData(), (int) data.getSize());
    if (xml == nullptr || ! xml->hasTagName ("RhythmicAcid"))
    {
        error = file.getFileName() + " is not a Rhythmic Acid project";
        return false;
    }
    setStateInformation (data.getData(), (int) data.getSize());
    error = {};
    return true;
}

//==============================================================================
juce::AudioProcessorEditor* RhythmicAcidProcessor::createEditor()
{
    return new ui::RhythmicAcidEditor (*this);
}

void RhythmicAcidProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root ("RhythmicAcid");
    root.setAttribute ("version", 2);
    if (auto xml = parameters.copyState().createXml())
        root.addChildElement (xml.release());

    std::vector<std::uint8_t> data;
    {
        const juce::ScopedLock sl (bankLock);
        data = groovebox::serialise (*bank);
    }
    root.createNewChildElement ("Patterns")->setAttribute ("data", juce::Base64::toBase64 (data.data(), data.size()));

    // The sampler: its settings, and its sample unless it is the default one.
    auto* sampler = root.createNewChildElement ("Sample");
    const auto settings = getSamplerSettings();
    sampler->setAttribute ("slices", settings.slices);
    sampler->setAttribute ("reverse", settings.reverse);
    sampler->setAttribute ("stretch", settings.stretchBars);
    std::shared_ptr<const groovebox::SampleData> current;
    bool isDefault = true;
    {
        const juce::ScopedLock sl (sampleLock);
        current = sample;
        isDefault = sampleIsDefault;
    }
    juce::MemoryBlock audio;
    int channels = 1;
    float scale = 1.0f;
    sampler->setAttribute ("default", isDefault || current == nullptr);
    if (! isDefault && current != nullptr && encodeSample (*current, audio, channels, scale))
    {
        sampler->setAttribute ("name", juce::String (current->name));
        sampler->setAttribute ("rate", current->sampleRate);
        sampler->setAttribute ("scale", scale);
        sampler->setAttribute ("data", audio.toBase64Encoding());
    }

    // Playing live: the key map, the keyboard octave, MIDI mappings, the panel's size.
    root.addChildElement (keyMap.toXml().release());
    auto* play = root.createNewChildElement ("Play");
    play->setAttribute ("octave", keyOctave);
    play->setAttribute ("uiScale", (double) uiScale);
    play->setAttribute ("style", currentStyle);
    play->setAttribute ("screen", screenMode.load());
    {
        // The acid box: its chain and its line generator.
        auto* box = root.createNewChildElement ("AcidBox");
        const auto chain = getChain();
        juce::StringArray entries;
        for (const int p : chain.patterns)
            entries.add (juce::String (p));
        box->setAttribute ("chainOn", chain.on);
        box->setAttribute ("chainChannel", chain.channel);
        box->setAttribute ("chain", entries.joinIntoString (","));
        box->setAttribute ("density", (double) acidLineSettings.density);
        box->setAttribute ("slides", (double) acidLineSettings.slides);
        box->setAttribute ("accents", (double) acidLineSettings.accents);
        box->setAttribute ("octaves", (double) acidLineSettings.octaves);
        box->setAttribute ("steps", acidLineSettings.steps);
    }
    auto* learned = root.createNewChildElement ("MidiMap");
    for (const auto& b : midiBindings)
    {
        auto* m = learned->createNewChildElement ("Map");
        m->setAttribute ("channel", b.channel);
        m->setAttribute ("cc", b.controller);
        m->setAttribute ("param", b.parameter);
    }

    copyXmlToBinary (root, destData);
}

void RhythmicAcidProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("RhythmicAcid"))
        return;

    if (const auto* state = xml->getChildByName (parameters.state.getType()))
        parameters.replaceState (juce::ValueTree::fromXml (*state));

    // The patterns (states from phase 0 have none: they get the default bank).
    auto loaded = groovebox::makeDefaultBank();
    if (const auto* patterns = xml->getChildByName ("Patterns"))
    {
        juce::MemoryOutputStream bytes;
        if (juce::Base64::convertFromBase64 (bytes, patterns->getStringAttribute ("data")))
        {
            auto candidate = std::make_unique<groovebox::Bank>();
            if (groovebox::deserialise (static_cast<const std::uint8_t*> (bytes.getData()), bytes.getDataSize(), *candidate))
                loaded = std::move (candidate);
        }
    }

    {
        const juce::ScopedLock sl (bankLock);
        *bank = *loaded;
        bankChanged = true;
        takeUndo.reset();   // (an undo belongs to the patterns it was made on)
        takeOpen = false;
    }
    publishBank();

    // The sampler (states before phase 3 have none: the default break, in 16 slices).
    groovebox::SamplerSettings settings;
    settings.slices = 16;
    std::unique_ptr<groovebox::SampleData> restored;
    if (const auto* sampler = xml->getChildByName ("Sample"))
    {
        settings.slices = sampler->getIntAttribute ("slices", 16);
        settings.reverse = sampler->getBoolAttribute ("reverse", false);
        settings.stretchBars = sampler->getIntAttribute ("stretch", 0);

        juce::MemoryBlock audio;
        const double rate = sampler->getDoubleAttribute ("rate", 0.0);
        if (! sampler->getBoolAttribute ("default", true) && rate >= 8000.0 && rate <= 768000.0
            && audio.fromBase64Encoding (sampler->getStringAttribute ("data")))
        {
            auto candidate = std::make_unique<groovebox::SampleData>();
            if (decodeSample (audio.getData(), audio.getSize(), (float) sampler->getDoubleAttribute ("scale", 1.0), *candidate))
            {
                candidate->sampleRate = rate;
                candidate->name = sampler->getStringAttribute ("name").toStdString();
                restored = std::move (candidate);
            }
        }
    }
    setSamplerSettings (settings);

    keyMap.fromXml (xml->getChildByName ("KeyMap"));
    if (const auto* play = xml->getChildByName ("Play"))
    {
        keyOctave = juce::jlimit (-3, 3, play->getIntAttribute ("octave"));
        uiScale = (float) play->getDoubleAttribute ("uiScale", uiScale);
        currentStyle = juce::jlimit (-1, groovebox::numStyles - 1, play->getIntAttribute ("style", -1));
        setScreenMode (play->getIntAttribute ("screen", 0));
    }
    {
        Chain chain;
        acidLineSettings = {};
        if (const auto* box = xml->getChildByName ("AcidBox"))
        {
            chain.on = box->getBoolAttribute ("chainOn");
            chain.channel = box->getIntAttribute ("chainChannel", -1);
            for (const auto& entry : juce::StringArray::fromTokens (box->getStringAttribute ("chain"), ",", {}))
                if (entry.isNotEmpty() && chain.patterns.size() < 8)
                    chain.patterns.push_back (entry.getIntValue());
            const auto unit = [box] (const char* name, float fallback) { return juce::jlimit (0.0f, 1.0f, (float) box->getDoubleAttribute (name, fallback)); };
            acidLineSettings.density = unit ("density", acidLineSettings.density);
            acidLineSettings.slides = unit ("slides", acidLineSettings.slides);
            acidLineSettings.accents = unit ("accents", acidLineSettings.accents);
            acidLineSettings.octaves = unit ("octaves", acidLineSettings.octaves);
            acidLineSettings.steps = juce::jlimit (1, groovebox::maxSteps, box->getIntAttribute ("steps", 16));
        }
        setChain (chain);
    }
    midiBindings.clear();
    if (const auto* learned = xml->getChildByName ("MidiMap"))
        for (const auto* m : learned->getChildWithTagNameIterator ("Map"))
            if (parameters.getParameter (m->getStringAttribute ("param")) != nullptr)
                midiBindings.push_back ({ juce::jlimit (1, 16, m->getIntAttribute ("channel", 1)), juce::jlimit (0, 127, m->getIntAttribute ("cc")),
                                          m->getStringAttribute ("param") });

    bool hasDefault = false;
    {
        const juce::ScopedLock sl (sampleLock);
        hasDefault = sampleIsDefault;
    }
    if (restored != nullptr)
        setSample (std::move (restored));
    else if (! hasDefault)
        setSample (groovebox::makeDefaultSample (48000.0), true);
}

} // namespace oap
