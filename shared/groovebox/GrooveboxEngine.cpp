#include "GrooveboxEngine.h"

#include "SynthDsp.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oap::groovebox
{
namespace
{
constexpr double kTwoPi = 6.283185307179586;
constexpr int kIdleAfter = 4800;     // samples of silence from a machine before its strip rests
constexpr float kHeadroom = 0.7f;    // -3 dB, so that the eight channels together stay below full scale
} // namespace

//==============================================================================
Target noteTarget (int note, float velocity) noexcept
{
    Target t;
    t.pitch = note;

    if (note >= 36 && note <= 47) // C1-B1: drums on fixed keys
    {
        switch (note)
        {
            case 36: t.channel = 0; break;
            case 38: t.channel = 1; break;
            case 42: t.channel = 2; break;
            case 45: t.channel = 3; break;
            default: break;
        }
    }
    else if (note >= 48 && note <= 59) // C2-B2
    {
        t.channel = 5;
    }
    else if (note >= 60 && note <= 83) // C3-B4, with the pad on hard hits
    {
        t.channel = 4;
        if (velocity > 90.0f / 127.0f)
            t.layer = 6;
    }
    else if (note >= 84 && note <= 96) // C5-C6: the sampler, C5 playing its first slice (or its own pitch)
    {
        t.channel = 7;
        t.pitch = note - 24;
    }

    return t;
}

//==============================================================================
Engine::Engine()
{
    for (auto& count : triggerCounts)
        count.store (0);
    for (int c = 0; c < maxChannels; ++c)
        strips[(size_t) c].machine = makeMachine (roleOf (c));
}

void Engine::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    sequencer.prepare (sampleRate);
    for (auto& s : strips)
    {
        s.machine->prepare (sampleRate);
        for (auto& dc : s.dcBlock)
            dc.set (8.0f, sampleRate);
    }
    reset();
}

void Engine::resetStrip (Strip& s) noexcept
{
    for (auto& side : s.filter)
        for (auto& f : side)
            f.reset();
    for (auto& dc : s.dcBlock)
        dc.reset();
    s.filterEnv = 0.0f;
}

void Engine::reset() noexcept
{
    for (auto& s : strips)
    {
        s.machine->reset();
        resetStrip (s);
        s.idle = true;
    }
    for (auto& l : locks)
        l.fill (Lock {});
    slideNext.fill (false);
    heldLive.fill (0);

    numTriggers = 0;
    ownBeat = 0.0;
    sampleCount = 0;
    clockRunning = false;
    ownClockRunning = false;
}

std::uint32_t Engine::getTriggerCount (int channel) const noexcept
{
    return channel >= 0 && channel < maxChannels ? triggerCounts[(size_t) channel].load (std::memory_order_relaxed) : 0u;
}

float Engine::param (const Settings& settings, int channel, int p) const noexcept
{
    for (const auto& lock : locks[(size_t) channel])
        if (lock.active() && lock.param == p)
            return lock.normalised();
    return settings.channels[(size_t) channel].params[(size_t) p];
}

//==============================================================================
void Engine::updateControls (const Settings& settings, int c, double atBeat) noexcept
{
    auto& s = strips[(size_t) c];
    const auto p = [&] (int k) { return param (settings, c, k); };

    // The LFOs: a sine, and a random step per cycle, both locked to the beat.
    float mods[numLfoTargets] {};
    {
        const double len1 = lfoBeats (p (paramLfo1Rate)), len2 = lfoBeats (p (paramLfo2Rate));
        const float v1 = (float) std::sin (kTwoPi * (atBeat / len1 - std::floor (atBeat / len1))) * p (paramLfo1Depth);
        const float v2 = synth::hashedRandom ((std::int64_t) std::floor (atBeat / len2), c) * p (paramLfo2Depth);
        mods[choiceIndex (paramLfo1Target, p (paramLfo1Target))] += v1;
        mods[choiceIndex (paramLfo2Target, p (paramLfo2Target))] += v2;
    }

    auto& m = s.controls;
    m.pitch = tuneSemitones (p (paramTune)) + 12.0f * mods[lfoPitch];
    m.decayScale = decayScale (p (paramDecay));
    m.attack = attackSeconds (p (paramAttack));
    m.color = std::clamp (p (paramColor) + 0.5f * mods[lfoColor], 0.0f, 1.0f);
    m.shape = p (paramShape);
    m.accent = p (paramAccent);
    m.glide = glideSeconds (p (paramGlide));
    m.cutoff = std::clamp (cutoffHz (p (paramCutoff)) * std::exp2 (4.0f * mods[lfoCutoff]), 20.0f, 20000.0f);
    m.resonance = p (paramResonance);
    m.envMod = p (paramEnvMod);
    m.samplesPerBeat = samplesPerBeat;

    s.cutoffTarget = m.cutoff;
    s.resonance = m.resonance;
    s.envMod = m.envMod;
    s.drive = p (paramDrive);
    s.filterType = choiceIndex (paramFilterType, p (paramFilterType));

    const auto& ch = settings.channels[(size_t) c];
    const float level = ch.mute ? 0.0f : levelGain (p (paramLevel)) * settings.master * kHeadroom
                                         * std::clamp (1.0f - 0.5f * (mods[lfoLevel] + std::abs (mods[lfoLevel])), 0.0f, 1.0f);
    const float pan = std::clamp (panPosition (p (paramPan)) + mods[lfoPan], -1.0f, 1.0f);
    const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
    s.gainLeftTarget = level * std::cos (angle) * 1.41421356f;   // constant power, unity in the centre
    s.gainRightTarget = level * std::sin (angle) * 1.41421356f;
}

void Engine::startNote (const Settings& settings, int c, const NoteStart& note, double atBeat) noexcept
{
    auto& s = strips[(size_t) c];
    updateControls (settings, c, atBeat);
    if (s.idle)
    {
        // Coming out of silence: no glide from old settings.
        s.cutoff = s.cutoffTarget;
        s.gainLeft = s.gainLeftTarget;
        s.gainRight = s.gainRightTarget;
        s.idle = false;
    }
    s.idleSamples = 0;
    s.filterEnv = 1.0f;
    s.filterEnvCoef = synth::decayFactor (0.4 * s.controls.decayScale, sampleRate);
    s.machine->noteOn (note, s.controls);
}

void Engine::endNote (int c, std::uint32_t id, int note) noexcept
{
    strips[(size_t) c].machine->noteOff (id, note);
}

void Engine::addTrigger (int offset, int channel, int note, float velocity, bool fromSequencer) noexcept
{
    if (numTriggers < maxTriggersPerBlock)
        triggers[(size_t) numTriggers++] = { offset, channel, note, velocity, fromSequencer };

    triggerCounts[(size_t) channel].fetch_add (1, std::memory_order_relaxed);
}

//==============================================================================
void Engine::renderStrip (int c, const Settings& settings, const Outputs& out, int start, int end) noexcept
{
    auto& s = strips[(size_t) c];
    const int n = end - start;
    float left[controlInterval], right[controlInterval];

    s.machine->render (left, right, n, s.controls);
    const bool stereo = s.machine->isStereo();

    // Filter (unless the machine filters itself, or it is wide open).
    const bool filtering = ! s.machine->hasOwnFilter()
                        && ! (s.filterType == filterLp24 || s.filterType == filterLp12 ? s.cutoffTarget >= 19000.0f && s.cutoff >= 19000.0f && s.envMod <= 0.0f
                                                                                       : false);
    const float smooth = 1.0f - synth::lagFactor (0.004, sampleRate);
    const float q = 0.5f + 9.5f * s.resonance * s.resonance;
    for (int i = 0; i < n; ++i)
    {
        s.cutoff += (s.cutoffTarget - s.cutoff) * smooth;
        const float env = s.filterEnv;
        s.filterEnv *= s.filterEnvCoef;
        if (! filtering)
            continue;

        const float hz = std::min (s.cutoff * std::exp2 (5.0f * s.envMod * env), (float) (0.45 * sampleRate));
        for (int side = 0; side < (stereo ? 2 : 1); ++side)
        {
            float& x = side == 0 ? left[i] : right[i];
            auto& stages = s.filter[side];
            switch (s.filterType)
            {
                case filterLp24:
                    stages[0].set (hz, 0.54f, sampleRate);
                    stages[1].set (hz, q, sampleRate);
                    x = stages[1].lowpass (stages[0].lowpass (x));
                    break;
                case filterLp12:
                    stages[0].set (hz, q, sampleRate);
                    x = stages[0].lowpass (x);
                    break;
                case filterBp:
                    stages[0].set (hz, q, sampleRate);
                    x = stages[0].bandpass (x);
                    break;
                default:
                    stages[0].set (hz, q, sampleRate);
                    x = stages[0].highpass (x);
                    break;
            }
        }
    }

    // Drive, then level and pan.
    const bool driving = s.drive > 0.001f;
    const float driveGain = 1.0f + 24.0f * s.drive * s.drive;
    const float driveNorm = 1.0f / std::sqrt (driveGain);
    const auto own = settings.channels[(size_t) c].ownOutput && out.left[(size_t) c] != nullptr && out.right[(size_t) c] != nullptr;
    float* dl = (own ? out.left[(size_t) c] : out.mainLeft) + start;
    float* dr = (own ? out.right[(size_t) c] : out.mainRight) + start;

    for (int i = 0; i < n; ++i)
    {
        float l = left[i];
        float r = stereo ? right[i] : l;

        // Rest once the machine has been silent for a while (counted per sample,
        // so the moment does not depend on how the block was cut).
        const bool silent = std::fpclassify (l) == FP_ZERO && std::fpclassify (r) == FP_ZERO;
        s.idleSamples = (silent && ! s.machine->isActive()) ? s.idleSamples + 1 : 0;
        if (s.idleSamples > kIdleAfter)
        {
            s.idle = true;
            resetStrip (s);
            return;
        }

        if (driving)
        {
            l = synth::saturate (l * driveGain) * driveNorm;
            r = stereo ? synth::saturate (r * driveGain) * driveNorm : l;
        }
        l = s.dcBlock[0].process (l);
        r = stereo ? s.dcBlock[1].process (r) : l;
        s.gainLeft += (s.gainLeftTarget - s.gainLeft) * smooth;
        s.gainRight += (s.gainRightTarget - s.gainRight) * smooth;
        dl[i] += l * s.gainLeft;
        dr[i] += r * s.gainRight;
    }

}

void Engine::render (const Settings& settings, const Outputs& out, int start, int end) noexcept
{
    int position = start;
    while (position < end)
    {
        const auto absolute = sampleCount + position;
        const int intoTick = (int) (absolute % controlInterval);
        if (intoTick == 0)
            for (int c = 0; c < activeChannels; ++c)
                if (! strips[(size_t) c].idle)
                    updateControls (settings, c, beatAt (position));

        const int sliceEnd = std::min (end, position + controlInterval - intoTick);
        for (int c = 0; c < activeChannels; ++c)
            if (! strips[(size_t) c].idle)
                renderStrip (c, settings, out, position, sliceEnd);
        position = sliceEnd;
    }
}

//==============================================================================
void Engine::process (const Settings& settings, const Timing& timing, const Bank* bank, int requestedPattern,
                      const Note* notes, int numNotes, const Outputs& out, int numSamples,
                      const float* const* sidechain, int sidechainChannels) noexcept
{
    numTriggers = 0;
    if (numSamples <= 0)
        return;

    // 1. The clock: the host's while its transport runs, else the own one if asked for.
    bool running = false, own = false;
    double bpm = 120.0, start = 0.0;

    if (timing.hostPlaying)
    {
        running = true;
        bpm = timing.bpm;
        start = timing.hostBeat;
        ownBeat = 0.0;
    }
    else if (settings.ownClock)
    {
        running = own = true;
        bpm = settings.ownTempo;
        start = ownBeat;
    }
    else
    {
        ownBeat = 0.0;
    }

    bpm = std::clamp (bpm, 20.0, 999.0);
    samplesPerBeat = sampleRate * 60.0 / bpm;
    blockBeat = running ? start : (double) sampleCount / samplesPerBeat; // LFOs run on even when the clock does not
    clockRunning.store (running, std::memory_order_relaxed);
    ownClockRunning.store (own, std::memory_order_relaxed);
    if (running)
        beat.store (start, std::memory_order_relaxed);
    if (own)
        ownBeat = start + numSamples / samplesPerBeat;

    // 2. The sidechain, before anything is written (its buffers may be the outputs'):
    //    its level, and the sampler's recording when it records the input.
    if (sidechain != nullptr)
    {
        float peak = 0.0f;
        for (int c = 0; c < sidechainChannels; ++c)
            if (const float* x = sidechain[c])
                for (int i = 0; i < numSamples; ++i)
                    peak = std::max (peak, std::abs (x[i]));

        float previous = sidechainPeak.load (std::memory_order_relaxed);
        while (peak > previous && ! sidechainPeak.compare_exchange_weak (previous, peak, std::memory_order_relaxed))
        {
        }

        if (sidechainChannels > 0 && recorder.wants (Recorder::Source::input))
            recorder.capture (sidechain[0], sidechainChannels > 1 ? sidechain[1] : sidechain[0], numSamples,
                              running, start, samplesPerBeat);
    }

    // 3. Clear every output, and hand the sampler its sample.
    const auto clear = [numSamples] (float* p) { if (p != nullptr) std::memset (p, 0, sizeof (float) * (size_t) numSamples); };
    clear (out.mainLeft);
    clear (out.mainRight);
    for (int c = 0; c < maxChannels; ++c)
    {
        clear (out.left[(size_t) c]);
        clear (out.right[(size_t) c]);
    }
    for (auto& strip : strips)
        strip.machine->setSample (settings.sample, settings.sampler);

    // 4. What the sequencer plays in this block.
    const int numEvents = bank != nullptr
                            ? sequencer.process (*bank, requestedPattern, running, start, bpm, numSamples, events.data(), (int) events.size())
                            : 0;

    // 5. Play the sequencer's and the MIDI notes in time order, rendering the audio in between.
    int position = 0, ei = 0, ni = 0;
    while (ei < numEvents || ni < numNotes)
    {
        const int noteOffset = ni < numNotes ? std::clamp (notes[ni].sampleOffset, 0, numSamples - 1) : numSamples;
        const bool takeEvent = ei < numEvents && events[(size_t) ei].sampleOffset <= noteOffset;
        const int offset = takeEvent ? events[(size_t) ei].sampleOffset : noteOffset;

        render (settings, out, position, offset);
        position = std::max (position, offset);

        if (takeEvent)
        {
            const auto& e = events[(size_t) ei++];
            const int c = e.channel;
            if (roleOf (c) == Role::reserved)
                continue;

            if (e.on)
            {
                locks[(size_t) c] = e.locks;
                NoteStart note;
                note.note = e.note;
                note.velocity = e.velocity;
                note.accent = e.accent;
                note.legato = slideNext[(size_t) c];
                note.id = e.id;
                slideNext[(size_t) c] = e.slide;
                startNote (settings, c, note, beatAt (offset));
                if (! settings.channels[(size_t) c].mute)
                    addTrigger (offset, c, e.note, e.velocity, true);
            }
            else
            {
                endNote (c, e.id, e.note);
            }
        }
        else
        {
            const auto& n = notes[ni++];
            const auto target = noteTarget (n.number, n.velocity);

            for (const int c : { target.channel, target.layer })
            {
                if (c < 0)
                    continue;

                if (n.on && n.velocity > 0.0f)
                {
                    locks[(size_t) c].fill (Lock {});   // played live: the channel's own settings
                    NoteStart note;
                    note.note = target.pitch;
                    note.velocity = n.velocity;
                    note.legato = heldLive[(size_t) c] > 0;   // overlapping keys glide, as on a mono synth
                    ++heldLive[(size_t) c];
                    startNote (settings, c, note, beatAt (offset));
                    if (! settings.channels[(size_t) c].mute)
                        addTrigger (offset, c, n.number, n.velocity, false);
                }
                else
                {
                    heldLive[(size_t) c] = std::max (0, heldLive[(size_t) c] - 1);
                    endNote (c, 0, target.pitch);
                }
            }
        }
    }

    render (settings, out, position, numSamples);
    sampleCount += numSamples;

    // 6. Resampling: the sampler records the main mix.
    if (recorder.wants (Recorder::Source::output))
        recorder.capture (out.mainLeft, out.mainRight, numSamples, running, start, samplesPerBeat);
}

} // namespace oap::groovebox
