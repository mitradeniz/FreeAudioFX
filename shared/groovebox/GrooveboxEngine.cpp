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

Target noteTarget (int note, float velocity, const Roles& roles) noexcept
{
    const auto firstWith = [&roles] (int channel)
    {
        if (channel < 0)
            return -1;
        for (int c = 0; c < maxChannels; ++c)
            if (roles[(size_t) c] == roleOf (channel))
                return c;
        return -1;
    };
    auto t = noteTarget (note, velocity);
    t.channel = firstWith (t.channel);
    t.layer = firstWith (t.layer);
    if (t.layer == t.channel)
        t.layer = -1;
    return t;
}

//==============================================================================
Engine::Engine()
{
    for (auto& count : triggerCounts)
        count.store (0);
    for (auto& peak : channelPeaks)
        peak.store (0.0f);
    static constexpr const char* insertIds[numInsertTypes] = { nullptr, "chorus", "phaser", "distortion", "lofi", "freeze" };
    for (int c = 0; c < maxChannels; ++c)
    {
        auto& s = strips[(size_t) c];
        for (int r = 0; r < numRoles; ++r)
            s.machines[(size_t) r] = makeMachine ((Role) r);
        s.role = roleOf (c);
        s.machine = s.machines[(size_t) s.role].get();
        for (int t = 1; t < numInsertTypes; ++t)
            s.inserts[(size_t) t] = fx::createEffect (insertIds[t]);
    }
}

void Engine::configureInsert (fx::Effect& e, int type) noexcept
{
    switch (type)
    {
        case insertDistortion: e.setParameter (0, 6.5f); break;                                      // distortion
        case insertBitcrusher: e.setParameter (0, 6.0f); e.setParameter (1, 5.0f); e.setParameter (5, 100.0f); break;   // bits, rate, mix
        case insertFreeze:     e.setParameter (0, 0.0f); e.setParameter (1, 100.0f); break;          // (frozen 80 ms into each note)
        default:               break;                                                                // chorus and phaser as they come
    }
}

void Engine::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    sequencer.prepare (sampleRate);
    delayBus.prepare (sampleRate);
    reverbBus.prepare (sampleRate);
    ducker.prepare (sampleRate);
    tightLow.prepare (sampleRate);
    compressor.prepare (sampleRate);
    limiter.prepare (sampleRate);
    analyzer.prepare (sampleRate);
    chordListener.prepare (sampleRate);
    tempoTracker.prepare (sampleRate);
    performFx.prepare (sampleRate);
    for (auto& s : strips)
    {
        for (auto& machine : s.machines)
            machine->prepare (sampleRate);
        for (auto& dc : s.dcBlock)
            dc.set (8.0f, sampleRate);
        for (auto& insert : s.inserts)
            if (insert != nullptr)
                insert->prepare (sampleRate, controlInterval);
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
    for (int side = 0; side < 2; ++side)
    {
        s.driveUp[side].reset();
        s.driveDown[side].reset();
    }
    s.filterEnv = 0.0f;
}

void Engine::switchInstrument (int c, Role role) noexcept
{
    // The old instrument stops where it is; the new one starts from rest.
    auto& s = strips[(size_t) c];
    s.machine->reset();
    s.role = role;
    s.machine = s.machines[(size_t) role].get();
    s.machine->reset();
    resetStrip (s);
    s.idle = true;
    s.idleSamples = 0;
    roles[(size_t) c] = role;
    locks[(size_t) c].fill (Lock {});
    slideNext[(size_t) c] = false;
    heldLive[(size_t) c] = 0;
    for (auto& slot : sounding[(size_t) c])
        slot.id = 0;
    livePitchShift[(size_t) c].fill (0);
}

void Engine::releaseAll() noexcept
{
    for (int slot = 0; slot <= maxChannels; ++slot)
        for (int key = 0; key < 128; ++key)
        {
            auto& started = liveTargets[(size_t) slot][(size_t) key];
            for (const int c : { (int) started.channel, (int) started.layer })
                if (c >= 0 && c < maxChannels)
                    endNote (c, 0, key + livePitchShift[(size_t) c][(size_t) key]);
            started = {};
        }
    for (int c = 0; c < maxChannels; ++c)
    {
        for (auto& slot : sounding[(size_t) c])
            if (slot.id != 0)
            {
                endNote (c, slot.id, slot.note);
                slot.id = 0;
            }
        heldLive[(size_t) c] = 0;
    }
    numGenerated = 0;
    for (auto& keys : deferred)
        keys.fill (0.0f);
}

int Engine::tierOf (Role role) noexcept
{
    switch (role)
    {
        case Role::hats: case Role::pad: case Role::space:                       return 0;   // calm: these alone
        case Role::rave: case Role::scifi:                                       return 2;   // the peak adds these
        case Role::kick: case Role::snare: case Role::perc: case Role::acid:
        case Role::bass: case Role::sampler: case Role::reserved: default:       return 1;   // the groove
    }
}

bool Engine::resting (const Settings& settings, int c) const noexcept
{
    return settings.funny.on && settings.funny.build && tierOf (roles[(size_t) c]) > tier;
}

int Engine::funnyPitch (const Settings& settings, int c, int note) const noexcept
{
    // Funny mode moves the pitched instruments' pattern notes (not the drums, not the sampler's slices).
    const auto role = roles[(size_t) c];
    if (! settings.funny.on || ! isPitched (role) || role == Role::sampler)
        return note;
    if (settings.funny.followChords && chordRoot >= 0 && (role == Role::bass || role == Role::pad))
    {
        int interval = ((chordRoot - settings.scaleRoot) % 12 + 12) % 12;
        if (interval > 6)
            interval -= 12;
        return std::clamp (snapToChord (note + interval, chordRoot, chordMinor), 0, 127);
    }
    if (settings.funny.followKey && keyRoot >= 0)
        return std::clamp (snapToScale (note + transpose, keyRoot, keyMinor ? 2 : 1), 0, 127);
    return note;
}

int Engine::firstWith (Role role) const noexcept
{
    for (int c = 0; c < maxChannels; ++c)
        if (roles[(size_t) c] == role)
            return c;
    return -1;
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
    delayBus.reset();
    reverbBus.reset();
    ducker.reset();
    tightLow.reset();
    compressor.reset();
    limiter.reset();
    inputLeft = inputRight = 0.0f;
    quantizer.reset();
    for (auto& open : openNotes)
        open.channel = -1;
    for (auto& keys : deferred)
        keys.fill (0.0f);
    for (auto& shifts : livePitchShift)
        shifts.fill (0);
    for (auto& keys : liveTargets)
        keys.fill (LiveTarget {});
    clockWasRunning = false;
    analyzer.reset();
    chordListener.reset();
    tempoTracker.reset();
    numGenerated = phraseLength = 0;
    silentBeats = lockPhase = 0.0;
    answerUntil = -1.0;
    transpose = pendingTranspose = 0;
    transposeAt = 0.0;
    keyRoot = pendingKeyRoot = chordRoot = pendingChordRoot = -1;
    chordAt = 0.0;
    barLevel = barPlayed = barSamples = 0.0;
    barOnsets = 0;
    tier = 1;
    risingTo = -1;
    energy = usualEnergy = -1.0f;
    buildUpNow = 0.0f;
    fillNow = false;
    spaceLevel = listenLevel = 0.0f;
    performFx.reset();
    for (auto& slots : sounding)
        slots.fill (Sounding {});
    numCvChanges = gateHold = 0;
    cvNow = 0.0f;
    gateNow = false;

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

void Engine::setTranspose (int channel, int semitones) noexcept
{
    if (channel >= 0 && channel < maxChannels)
        transposeAsked[(size_t) channel].store (std::clamp (semitones, -24, 24), std::memory_order_relaxed);
}

int Engine::getTranspose (int channel) const noexcept
{
    return channel >= 0 && channel < maxChannels ? transposeAsked[(size_t) channel].load (std::memory_order_relaxed) : 0;
}

int Engine::getTransposeNow (int channel) const noexcept
{
    return channel >= 0 && channel < maxChannels ? transposeShown[(size_t) channel].load (std::memory_order_relaxed) : 0;
}

float Engine::takeChannelPeak (int channel) noexcept
{
    return channel >= 0 && channel < maxChannels ? channelPeaks[(size_t) channel].exchange (0.0f, std::memory_order_relaxed) : 0.0f;
}

float Engine::param (const Settings& settings, int channel, int p) const noexcept
{
    for (const auto& lock : locks[(size_t) channel])
        if (lock.active() && lock.param == p)
            return lock.normalised();

    // The crossfader moves what differs between scene A and scene B.
    if (currentBank != nullptr && settings.sceneA != settings.sceneB)
    {
        const auto& a = currentBank->scenes[(size_t) std::clamp (settings.sceneA, 0, numScenes - 1)];
        const auto& b = currentBank->scenes[(size_t) std::clamp (settings.sceneB, 0, numScenes - 1)];
        if (a.stored && b.stored)
        {
            const float va = a.values[(size_t) channel][(size_t) p] / 65535.0f, vb = b.values[(size_t) channel][(size_t) p] / 65535.0f;
            if (a.values[(size_t) channel][(size_t) p] != b.values[(size_t) channel][(size_t) p])
            {
                const float x = std::clamp (settings.crossfader, 0.0f, 1.0f);
                return choiceCount (p) > 0 ? (x < 0.5f ? va : vb) : va + (vb - va) * x;
            }
        }
    }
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
    m.model = choiceIndex (paramModel, p (paramModel));
    m.quality = std::clamp (settings.quality, 0, numQualities - 1);

    // Funny mode's energy: the louder you play, the more the filters open.
    const bool reacting = isLine (roles[(size_t) c]);
    if (settings.funny.on && settings.funny.energy > 0.0f && reacting)
        m.cutoff = std::clamp (m.cutoff * std::exp2 (3.0f * settings.funny.energy * listenLevel), 20.0f, 20000.0f);

    s.cutoffTarget = m.cutoff;
    s.resonance = m.resonance;
    s.envMod = m.envMod;
    s.drive = p (paramDrive);
    s.filterType = choiceIndex (paramFilterType, p (paramFilterType));

    s.delaySendTarget = p (paramDelaySend);
    s.reverbSendTarget = p (paramReverbSend);
    s.duckTarget = p (paramDuck);
    s.insertType = choiceIndex (paramInsert, p (paramInsert));
    s.insertMixTarget = p (paramInsertMix);

    const float level = ! isHeard (settings, c) || settings.channels[(size_t) c].external ? 0.0f : levelGain (p (paramLevel)) * settings.master * kHeadroom
                                         * std::clamp (1.0f - 0.5f * (mods[lfoLevel] + std::abs (mods[lfoLevel])), 0.0f, 1.0f);
    const float pan = std::clamp (panPosition (p (paramPan)) + mods[lfoPan], -1.0f, 1.0f);
    const float angle = (pan + 1.0f) * 0.25f * 3.14159265f;
    s.gainLeftTarget = level * std::cos (angle) * 1.41421356f;   // constant power, unity in the centre
    s.gainRightTarget = level * std::sin (angle) * 1.41421356f;
}

bool Engine::isHeard (const Settings& settings, int c) const noexcept
{
    const auto& ch = settings.channels[(size_t) c];
    return ! ch.mute && (! anySolo || ch.solo);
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
        s.delaySend = s.delaySendTarget;
        s.reverbSend = s.reverbSendTarget;
        s.duck = s.duckTarget;
        s.insertMix = s.insertMixTarget;
        s.idle = false;
    }
    s.sinceNote = 0;
    if (roles[(size_t) c] == Role::kick && isHeard (settings, c))
        ducker.trigger();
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
        triggers[(size_t) numTriggers++] = { chunkBase + offset, channel, note, velocity, fromSequencer };

    triggerCounts[(size_t) channel].fetch_add (1, std::memory_order_relaxed);
}

void Engine::addRelease (int offset, int channel, int note, bool fromSequencer) noexcept
{
    if (numReleases < maxTriggersPerBlock)
        releases[(size_t) numReleases++] = { chunkBase + offset, channel, note, fromSequencer };
}

//==============================================================================
void Engine::renderStrip (int c, const Settings& settings, const Outputs& out, int start, int end) noexcept
{
    auto& s = strips[(size_t) c];
    const int n = end - start;
    float left[controlInterval], right[controlInterval];

    s.controls.sidechain = hasInput ? input[0].data() + start : nullptr;
    s.machine->render (left, right, n, s.controls);
    bool stereo = s.machine->isStereo();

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
    const bool driving = s.drive > 0.001f, ultra = settings.quality >= qualityUltra;
    const float driveGain = 1.0f + 24.0f * s.drive * s.drive;
    const float driveNorm = 1.0f / std::sqrt (driveGain);
    // (Channel 12's own output carries the CV and gate while CV is on: the channel then plays on the main mix.)
    const auto own = settings.channels[(size_t) c].ownOutput && out.left[(size_t) c] != nullptr && out.right[(size_t) c] != nullptr
                     && ! (c == maxChannels - 1 && settings.cvChannel >= 0);
    float* dl = (own ? out.left[(size_t) c] : out.mainLeft) + start;
    float* dr = (own ? out.right[(size_t) c] : out.mainRight) + start;
    const float fxThrow = std::clamp (settings.perform.fxThrow, 0.0f, 1.0f);
    const bool sending = ! own && (s.delaySendTarget > 0.0f || s.delaySend > 0.0f || s.reverbSendTarget > 0.0f || s.reverbSend > 0.0f || fxThrow > 0.0f);
    const bool ducking = s.duckTarget > 0.0f || s.duck > 0.0f;
    const float space = settings.funny.on && isLine (roles[(size_t) c]) ? settings.funny.space : 0.0f;
    const float* spaceEnv = spaceEnvelope.data() + start;
    float* delayLeft = delayBus.input (0) + start;
    float* delayRight = delayBus.input (1) + start;
    float* reverbLeft = reverbBus.input (0) + start;
    float* reverbRight = reverbBus.input (1) + start;
    const float* duckEnv = duckEnvelope.data() + start;

    // Drive and the DC blocker, deciding sample by sample when to rest.
    const bool inserting = s.insertType != insertOff && s.inserts[(size_t) s.insertType] != nullptr
                           && (s.insertMixTarget > 0.0f || s.insertMix > 1.0e-5f);
    int count = n;
    for (int i = 0; i < n; ++i)
    {
        float l = left[i];
        float r = stereo ? right[i] : l;

        // Rest once the machine has been silent for a while (counted per sample,
        // so the moment does not depend on how the block was cut).
        const bool silent = std::fpclassify (l) == FP_ZERO && std::fpclassify (r) == FP_ZERO;
        s.idleSamples = (silent && ! s.machine->isActive() && ! inserting) ? s.idleSamples + 1 : 0;
        if (s.idleSamples > kIdleAfter)
        {
            s.idle = true;
            resetStrip (s);
            count = i;
            break;
        }

        if (driving)
        {
            const auto drive = [driveGain, driveNorm] (float v) { return synth::saturate (v * driveGain) * driveNorm; };
            if (ultra)
            {
                // ULTRA: driven at twice the rate, so the overtones it makes do not fold back down.
                float a, b;
                s.driveUp[0].up (l, a, b);
                l = s.driveDown[0].down (drive (a), drive (b));
                if (stereo)
                {
                    s.driveUp[1].up (r, a, b);
                    r = s.driveDown[1].down (drive (a), drive (b));
                }
                else
                {
                    r = l;
                }
            }
            else
            {
                l = drive (l);
                r = stereo ? drive (r) : l;
            }
        }
        left[i] = s.dcBlock[0].process (l);
        right[i] = stereo ? s.dcBlock[1].process (r) : left[i];
    }

    // The insert effect, between the drive and the fader.
    if (inserting && count > 0)
    {
        auto& effect = *s.inserts[(size_t) s.insertType];
        if (s.insertType != s.activeInsert)
        {
            configureInsert (effect, s.insertType);
            effect.reset();
            s.activeInsert = s.insertType;
            s.insertMix = s.insertMixTarget;
        }
        effect.setTempo (60.0 * sampleRate / samplesPerBeat);
        // Freeze lets go at each note and holds again 80 ms into it. When the music stops (no clock,
        // no key held on the channel) it lets go and fades out at once, so nothing is left hanging.
        const bool held = s.insertType != insertFreeze || pieceRunning || heldLive[(size_t) c] > 0;
        if (s.insertType == insertFreeze)
            effect.setParameter (0, held && s.sinceNote >= (int) (0.08 * sampleRate) ? 1.0f : 0.0f);
        const float mixTarget = held ? s.insertMixTarget : 0.0f;
        s.sinceNote = std::min (s.sinceNote + count, 1 << 30);
        float dryLeft[controlInterval], dryRight[controlInterval];
        std::copy (left, left + count, dryLeft);
        std::copy (right, right + count, dryRight);
        float* channels[2] = { left, right };
        effect.process (channels, 2, count);
        for (int i = 0; i < count; ++i)
        {
            s.insertMix += (mixTarget - s.insertMix) * smooth;
            left[i] = dryLeft[i] + (left[i] - dryLeft[i]) * s.insertMix;
            right[i] = dryRight[i] + (right[i] - dryRight[i]) * s.insertMix;
        }
        stereo = true;
    }
    else
    {
        s.activeInsert = insertOff;
        s.insertMix = s.insertMixTarget;
    }

    // Level and pan, ducking, the sends.
    float peak = 0.0f;
    for (int i = 0; i < count; ++i)
    {
        float l = left[i];
        float r = right[i];
        s.gainLeft += (s.gainLeftTarget - s.gainLeft) * smooth;
        s.gainRight += (s.gainRightTarget - s.gainRight) * smooth;
        l *= s.gainLeft;
        r *= s.gainRight;
        if (ducking)
        {
            s.duck += (s.duckTarget - s.duck) * smooth;
            const float g = 1.0f - s.duck * duckEnv[i];
            l *= g;
            r *= g;
        }
        if (space > 0.0f)
        {
            const float g = 1.0f - 0.8f * space * spaceEnv[i];
            l *= g;
            r *= g;
        }
        dl[i] += l;
        dr[i] += r;
        peak = std::max (peak, std::max (std::abs (l), std::abs (r)));
        if (sending)
        {
            s.delaySend += (s.delaySendTarget - s.delaySend) * smooth;
            s.reverbSend += (s.reverbSendTarget - s.reverbSend) * smooth;
            const float toDelay = std::min (1.0f, s.delaySend + fxThrow), toReverb = std::min (1.0f, s.reverbSend + fxThrow);
            delayLeft[i] += l * toDelay;
            delayRight[i] += r * toDelay;
            reverbLeft[i] += l * toReverb;
            reverbRight[i] += r * toReverb;
        }
    }

    // The meter (only this thread raises it; the panel takes it).
    auto& meter = channelPeaks[(size_t) c];
    if (peak > meter.load (std::memory_order_relaxed))
        meter.store (peak, std::memory_order_relaxed);
}

void Engine::render (const Settings& settings, const Outputs& out, int start, int end) noexcept
{
    if (end > start)
        ducker.render (duckEnvelope.data() + start, end - start, settings.mix.duckRelease);

    int position = start;
    while (position < end)
    {
        const auto absolute = sampleCount + position;
        const int intoTick = (int) (absolute % controlInterval);
        if (intoTick == 0)
            for (int c = 0; c < maxChannels; ++c)
                if (! strips[(size_t) c].idle)
                    updateControls (settings, c, beatAt (position));

        const int sliceEnd = std::min (end, position + controlInterval - intoTick);
        for (int c = 0; c < maxChannels; ++c)
            if (! strips[(size_t) c].idle)
                renderStrip (c, settings, out, position, sliceEnd);
        position = sliceEnd;
    }
}

//==============================================================================
void Engine::recordNoteOn (const Settings& settings, const Bank* bank, int c, int number, int pitch, float velocity, double atBeat, bool accent) noexcept
{
    if (! settings.record || bank == nullptr)
        return;

    const int patternIndex = sequencer.patternOf (c);   // (a clip's pattern, when the channel plays one)
    const auto& pattern = bank->patterns[(size_t) patternIndex];
    const auto& track = pattern.tracks[(size_t) c];
    const int length = std::clamp ((int) track.length, 1, maxSteps);
    const double swingDelay = std::clamp ((int) pattern.swing, 50, 75) / 50.0 - 1.0;
    const auto placed = quantizer.place (sequencer.stepsAt (*bank, c, atBeat), swingDelay, settings.quantize);
    learnedOffset.store (quantizer.getOffset(), std::memory_order_relaxed);
    learnedHits.store (quantizer.getHits(), std::memory_order_relaxed);

    RecordedStep r;
    r.kind = RecordedStep::started;
    r.pattern = (std::uint8_t) patternIndex;
    r.channel = (std::uint8_t) c;
    r.step = (std::uint8_t) (((placed.step % length) + length) % length);
    r.note = (std::uint8_t) std::clamp (pitch, 0, 127);
    r.velocity = (std::uint8_t) std::clamp ((int) std::lround (velocity * 127.0f), 1, 127);
    r.micro = (std::int8_t) placed.micro;
    r.accent = accent;
    recordQueue.push (r);

    // Remember it until the key comes up, for the note's length.
    for (auto& open : openNotes)
        if (open.channel < 0)
        {
            open = { c, number, patternIndex, r.step, atBeat, 0.25 / speedFactor (track.speed) };
            break;
        }
}

void Engine::recordNoteOff (int c, int number, double atBeat) noexcept
{
    for (auto& open : openNotes)
        if (open.channel == c && open.number == number)
        {
            RecordedStep r;
            r.kind = RecordedStep::held;
            r.pattern = (std::uint8_t) open.pattern;
            r.channel = (std::uint8_t) c;
            r.step = (std::uint8_t) open.step;
            r.lengthTicks = (std::uint8_t) std::clamp ((int) std::lround ((atBeat - open.startBeat) / open.stepBeats * 24.0), 1, 255);
            recordQueue.push (r);
            open.channel = -1;
            return;
        }
}

//==============================================================================
void Engine::listen (const Settings& settings, int n, bool running, bool own, double start) noexcept
{
    // What comes in: level, note starts, pitch, key, tempo.
    float mono[maxChunk];
    if (hasInput)
        for (int i = 0; i < n; ++i)
            mono[i] = 0.5f * (input[0][(size_t) i] + input[1][(size_t) i]);
    analyzer.process (hasInput ? mono : nullptr, n);
    chordListener.process (hasInput ? mono : nullptr, n, analyzer.isPlaying(), analyzer.isKeyMinor());
    for (int h = 0; h < analyzer.getNumHops(); ++h)
        tempoTracker.add (analyzer.getHopStrength (h));

    const auto& funny = settings.funny;
    const double end = start + n / samplesPerBeat;
    const bool ownLocked = own && settings.tempoLock;
    for (int k = 0; k < analyzer.getNumOnsets(); ++k)
    {
        const double heardAt = start + analyzer.getOnset (k) / samplesPerBeat;

        // The tempo lock: note starts near a beat pull the own clock's phase towards them.
        if (ownLocked)
        {
            const double error = heardAt - std::round (heardAt);
            if (std::abs (error) < 0.2)
                lockPhase = 0.7 * lockPhase + 0.3 * error;
        }

        // Hits: the perc plays on the next sixteenth.
        if (funny.on && running && funny.hits > 0.0f)
        {
            const double at = (std::floor (heardAt * 4.0 + 1.0e-6) + 1.0) / 4.0;
            const float velocity = std::clamp (funny.hits * (0.5f + 0.5f * analyzer.getLevel()), 0.05f, 1.0f);
            if (const int perc = firstWith (Role::perc); perc >= 0)
            {
                schedule ({ at, perc, defaultNote (Role::perc), velocity, true });
                schedule ({ at + 0.125, perc, defaultNote (Role::perc), 0.0f, false });
            }
        }
    }
    heardOnsets.fetch_add ((std::uint32_t) analyzer.getNumOnsets(), std::memory_order_relaxed);

    // Echo: remember the phrase, and answer it on the next bar once you stop for half a bar.
    if (funny.on && funny.echo && running)
    {
        if (analyzer.noteStarted() && phraseLength < (int) phrase.size())
            phrase[(size_t) phraseLength++] = { analyzer.getNote(), end };
        silentBeats = analyzer.isPlaying() ? 0.0 : silentBeats + n / samplesPerBeat;
        if (phraseLength > 0 && silentBeats >= 2.0)
        {
            const double bar = std::ceil (end / 4.0 - 1.0e-9) * 4.0;
            const int shift = 12 * (int) std::lround ((57 - phrase[0].note) / 12.0);   // into the acid line's range
            for (int i = 0; i < phraseLength; ++i)
            {
                const double at = bar + std::round ((phrase[(size_t) i].beat - phrase[0].beat) * 4.0) / 4.0;
                if (at >= bar + 8.0)
                    break;
                int note = std::clamp (phrase[(size_t) i].note + shift, 24, 96);
                if (analyzer.getKeyConfidence() > 0.4f)   // in the key it hears
                    note = snapToScale (note, analyzer.getKeyRoot(), analyzer.isKeyMinor() ? 2 : 1);
                if (const int acid = firstWith (Role::acid); acid >= 0)
                {
                    schedule ({ at, acid, note, 0.8f, true });
                    schedule ({ at + 0.2, acid, note, 0.0f, false });
                }
                answerUntil = at + 0.25;
            }
            phraseLength = 0;
        }
    }
    else
    {
        phraseLength = 0;
        silentBeats = 0.0;
    }

    // Key follow: from the next bar line, the pitched tracks move to the key you play. They keep their own
    // mode: a minor line moves to the heard key, or to its relative minor when the key is major (and the
    // other way round), and then stays in the heard key's scale.
    if (funny.on && funny.followKey && running)
    {
        if (std::floor (end / 4.0) > std::floor (start / 4.0) && analyzer.getKeyConfidence() > 0.4f)
        {
            const int heard = analyzer.getKeyRoot();
            const bool heardMinorKey = analyzer.isKeyMinor(), ownMinor = isMinorScale (settings.scale);
            const bool sameMode = settings.scale == 0 || ownMinor == heardMinorKey;   // (chromatic: no mode of its own)
            const int home = sameMode ? heard : ownMinor ? heard + 9 : heard + 3;
            int interval = ((home - settings.scaleRoot) % 12 + 12) % 12;
            if (interval > 6)
                interval -= 12;
            pendingTranspose = interval;
            pendingKeyRoot = heard;
            pendingKeyMinor = heardMinorKey;
            transposeAt = std::floor (end / 4.0) * 4.0;
        }
    }
    else
    {
        transpose = pendingTranspose = 0;
        keyRoot = pendingKeyRoot = -1;
    }

    // Chords: on the next beat, the bass and the pad move to the chord you play.
    if (funny.on && funny.followChords && running)
    {
        if (std::floor (end) > std::floor (start) && chordListener.getRoot() >= 0 && chordListener.getConfidence() > 0.3f)
        {
            pendingChordRoot = chordListener.getRoot();
            pendingChordMinor = chordListener.isMinor();
            chordAt = std::floor (end);
        }
    }
    else
    {
        chordRoot = pendingChordRoot = -1;
    }

    // Build: at every bar line, how hard the last bar was played against how you usually play decides
    // the next part: calm, groove or peak. Going up takes a bar of build-up (and a fill at its end);
    // going down happens at once. Silence keeps the groove.
    if (funny.on && funny.build && running)
    {
        const bool playing = analyzer.isPlaying();
        barSamples += n;
        barPlayed += playing ? n : 0;
        barLevel += playing ? (double) analyzer.getLevel() * n : 0.0;
        barOnsets += analyzer.getNumOnsets();
        if (std::floor (end / 4.0) > std::floor (start / 4.0))
        {
            int target = 1;
            if (barPlayed > 0.25 * barSamples)
            {
                const float e = (float) (barLevel / barPlayed) + 0.25f * std::min (1.0f, (float) barOnsets / 8.0f);
                energy = energy < 0.0f ? e : 0.5f * energy + 0.5f * e;
                usualEnergy = usualEnergy < 0.0f ? energy : usualEnergy + 0.05f * (energy - usualEnergy);
                target = energy > usualEnergy + 0.06f ? 2 : energy < usualEnergy - 0.06f ? 0 : 1;
            }
            if (risingTo >= 0)
            {
                tier = risingTo;
                risingTo = -1;
            }
            else if (target > tier)
            {
                risingTo = target;
                riseFrom = std::floor (end / 4.0) * 4.0;
            }
            else if (target < tier)
            {
                tier = target;
            }
            barLevel = barPlayed = barSamples = 0.0;
            barOnsets = 0;
        }
    }
    else
    {
        tier = 1;
        risingTo = -1;
        energy = usualEnergy = -1.0f;
        barLevel = barPlayed = barSamples = 0.0;
        barOnsets = 0;
    }
    const double into = start - riseFrom;
    buildUpNow = risingTo == 2 ? (float) std::clamp (into / 4.0, 0.0, 1.0) : 0.0f;
    fillNow = risingTo >= 0 && into >= 3.0;

    // Energy and space follow how loud you play.
    listenLevel = funny.on ? analyzer.getLevel() : 0.0f;
    const float target = funny.on && analyzer.isPlaying() ? 1.0f : 0.0f;
    const float rise = 1.0f - synth::lagFactor (0.05, sampleRate), fall = 1.0f - synth::lagFactor (0.4, sampleRate);
    for (int i = 0; i < n; ++i)
    {
        spaceLevel += (target - spaceLevel) * (target > spaceLevel ? rise : fall);
        spaceEnvelope[(size_t) i] = spaceLevel;
    }

    heardLevel.store (analyzer.getLevel(), std::memory_order_relaxed);
    heardPlaying.store (analyzer.isPlaying(), std::memory_order_relaxed);
    heardNote.store (analyzer.getNote(), std::memory_order_relaxed);
    heardPitch.store (analyzer.getPitch(), std::memory_order_relaxed);
    heardConfidence.store (analyzer.getPitchConfidence(), std::memory_order_relaxed);
    heardKey.store (analyzer.getKeyRoot(), std::memory_order_relaxed);
    heardMinor.store (analyzer.isKeyMinor(), std::memory_order_relaxed);
    heardKeyConfidence.store (analyzer.getKeyConfidence(), std::memory_order_relaxed);
    heardTempo.store (tempoTracker.getBpm(), std::memory_order_relaxed);
    heardTempoConfidence.store (tempoTracker.getConfidence(), std::memory_order_relaxed);
    heardTranspose.store (pendingTranspose, std::memory_order_relaxed);
    heardAnswering.store (running && answerUntil > start, std::memory_order_relaxed);
    heardChord.store (chordListener.getRoot(), std::memory_order_relaxed);
    heardChordMinor.store (chordListener.isMinor(), std::memory_order_relaxed);
    heardChordConfidence.store (chordListener.getConfidence(), std::memory_order_relaxed);
    heardChordFollowed.store (pendingChordRoot < 0 ? -1 : pendingChordRoot + (pendingChordMinor ? 12 : 0), std::memory_order_relaxed);
    heardTier.store (tier, std::memory_order_relaxed);
    heardRising.store (risingTo >= 0, std::memory_order_relaxed);
    heardEnergy.store (std::max (0.0f, energy), std::memory_order_relaxed);
    heardUsual.store (std::max (0.0f, usualEnergy), std::memory_order_relaxed);
    for (int i = 0; i < 12; ++i)
        heardChroma[(size_t) i].store (analyzer.getChroma()[(size_t) i], std::memory_order_relaxed);
}

void Engine::schedule (const Generated& g) noexcept
{
    if (numGenerated < (int) generated.size())
        generated[(size_t) numGenerated++] = g;
}

int Engine::collectGenerated (Note* out, int max, int n, bool running, double start) noexcept
{
    const double end = start + n / samplesPerBeat;
    int count = 0;
    for (int i = 0; i < numGenerated;)
    {
        const auto g = generated[(size_t) i];
        const bool due = running ? g.beat < end : ! g.on;   // with the clock stopped: only the note-offs, now
        if (! running && g.on)
        {
            generated[(size_t) i] = generated[(size_t) --numGenerated];
            continue;
        }
        if (due && count < max)
        {
            const int offset = running ? std::clamp ((int) std::ceil ((g.beat - start) * samplesPerBeat - 1.0e-6), 0, n - 1) : 0;
            out[count++] = { offset, g.note, g.on ? g.velocity : 0.0f, g.on, g.channel, true };
            generated[(size_t) i] = generated[(size_t) --numGenerated];
            continue;
        }
        ++i;
    }
    return count;
}

//==============================================================================
TimingReport Engine::getTimingReport() const noexcept
{
    return { timingLast.load (std::memory_order_relaxed), timingAverage.load (std::memory_order_relaxed),
             timingNotes.load (std::memory_order_relaxed), timingHelped.load (std::memory_order_relaxed) };
}

bool Engine::helpTiming (const Settings& settings, const Bank* bank, const Note& n, const Target& target, int offset,
                         double bpm, int& numMerged, int numSamples) noexcept
{
    if (n.fromFunny || target.channel < 0 || bank == nullptr)
        return false;

    const int c = target.channel;
    const int key = std::clamp (n.number, 0, 127);
    auto& moved = deferred[(size_t) std::clamp (n.channel + 1, 0, maxChannels)][(size_t) key];

    // Plays a note later, at `atBeat`: within this piece in time order, else with a later one.
    const auto later = [&] (double atBeat, bool on)
    {
        const int at = (int) std::ceil ((atBeat - blockBeat) * samplesPerBeat - 1.0e-6);
        Note note = n;
        note.on = on;
        note.velocity = on ? n.velocity : 0.0f;
        note.fromFunny = true;
        if (at < numSamples && numMerged < (int) merged.size())
        {
            note.sampleOffset = std::max (offset, at);
            int j = numMerged;
            while (j > 0 && merged[(size_t) j - 1].sampleOffset > note.sampleOffset)
            {
                merged[(size_t) j] = merged[(size_t) j - 1];
                --j;
            }
            merged[(size_t) j] = note;
            ++numMerged;
        }
        else
        {
            schedule ({ atBeat, n.channel, n.number, note.velocity, on });
        }
    };

    if (! n.on || n.velocity <= 0.0f)
    {
        if (moved <= 0.0f)
            return false;
        const double wait = moved;
        moved = 0.0f;
        recordNoteOff (c, key, beatAt (offset));   // recorded as played
        later (beatAt (offset) + wait, false);
        return true;
    }

    // Where the note fell: steps from the pattern's start, against the steps around it (odd ones swing).
    const auto& pattern = bank->patterns[(size_t) sequencer.patternOf (c)];
    const double stepBeats = 0.25 / speedFactor (pattern.tracks[(size_t) c].speed);
    const double swingDelay = std::clamp ((int) pattern.swing, 50, 75) / 50.0 - 1.0;
    const double position = sequencer.stepsAt (*bank, c, beatAt (offset));
    const auto placeOf = [swingDelay] (std::int64_t k) { return (double) k + ((k % 2 + 2) % 2 == 1 ? swingDelay : 0.0); };
    const auto base = (std::int64_t) std::floor (position) - 1;
    double previous = placeOf (base), next = placeOf (base + 3);
    for (auto k = base; k <= base + 3; ++k)
    {
        const double place = placeOf (k);
        if (place <= position)
            previous = std::max (previous, place);
        if (place >= position - 1.0e-9)
            next = std::min (next, place);
    }
    const double nearest = position - previous <= next - position ? previous : next;
    const float ms = (float) ((position - nearest) * stepBeats * 60000.0 / bpm);
    timingLast.store (ms, std::memory_order_relaxed);
    timingAverage.store (timingNotes.load (std::memory_order_relaxed) == 0 ? ms : timingAverage.load (std::memory_order_relaxed) * 0.8f + ms * 0.2f,
                         std::memory_order_relaxed);
    timingNotes.fetch_add (1, std::memory_order_relaxed);

    const double waitBeats = (next - position) * stepBeats;
    if (settings.timingWindow <= 0.0f || waitBeats * samplesPerBeat < 1.0 || waitBeats * 60.0 / bpm > settings.timingWindow)
        return false;

    // Recorded where it was played (the quantizer learns from that), heard on its step.
    const bool lockable = isLine (roles[(size_t) c]);
    const int pitch = settings.scaleLock && lockable ? snapToScale (target.pitch, settings.scaleRoot, settings.scale) : target.pitch;
    recordNoteOn (settings, bank, c, key, pitch, n.velocity, beatAt (offset), n.accent);
    moved = (float) waitBeats;
    timingHelped.fetch_add (1, std::memory_order_relaxed);
    later (beatAt (offset) + waitBeats, true);
    return true;
}

Listening Engine::getListening() const noexcept
{
    Listening l;
    l.level = heardLevel.load (std::memory_order_relaxed);
    l.playing = heardPlaying.load (std::memory_order_relaxed);
    l.note = heardNote.load (std::memory_order_relaxed);
    l.pitch = heardPitch.load (std::memory_order_relaxed);
    l.confidence = heardConfidence.load (std::memory_order_relaxed);
    l.keyRoot = heardKey.load (std::memory_order_relaxed);
    l.keyMinor = heardMinor.load (std::memory_order_relaxed);
    l.keyConfidence = heardKeyConfidence.load (std::memory_order_relaxed);
    l.tempo = heardTempo.load (std::memory_order_relaxed);
    l.tempoConfidence = heardTempoConfidence.load (std::memory_order_relaxed);
    l.transpose = heardTranspose.load (std::memory_order_relaxed);
    l.answering = heardAnswering.load (std::memory_order_relaxed);
    l.chordRoot = heardChord.load (std::memory_order_relaxed);
    l.chordMinor = heardChordMinor.load (std::memory_order_relaxed);
    l.chordConfidence = heardChordConfidence.load (std::memory_order_relaxed);
    l.chordFollowed = heardChordFollowed.load (std::memory_order_relaxed);
    l.tier = heardTier.load (std::memory_order_relaxed);
    l.rising = heardRising.load (std::memory_order_relaxed);
    l.energy = heardEnergy.load (std::memory_order_relaxed);
    l.usualEnergy = heardUsual.load (std::memory_order_relaxed);
    l.onsets = heardOnsets.load (std::memory_order_relaxed);
    for (int i = 0; i < 12; ++i)
        l.chroma[(size_t) i] = heardChroma[(size_t) i].load (std::memory_order_relaxed);
    return l;
}

//==============================================================================
void Engine::mixInput (const Settings& settings, const Outputs& out, int n) noexcept
{
    const auto& m = settings.mix;
    const float angle = (std::clamp (m.inputPan, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
    const float level = anySolo ? 0.0f : std::max (0.0f, m.inputLevel) * settings.master;
    const float targetLeft = level * std::cos (angle) * 1.41421356f;
    const float targetRight = level * std::sin (angle) * 1.41421356f;
    const bool sends = m.inputDelay > 0.0f || m.inputReverb > 0.0f;
    if (! hasInput || (targetLeft <= 0.0f && targetRight <= 0.0f && inputLeft <= 0.0f && inputRight <= 0.0f && ! sends))
    {
        inputLeft = targetLeft;
        inputRight = targetRight;
        return;
    }

    const float smooth = 1.0f - synth::lagFactor (0.01, sampleRate);
    const float delaySend = anySolo ? 0.0f : m.inputDelay, reverbSend = anySolo ? 0.0f : m.inputReverb;
    float* dl = delayBus.input (0);
    float* dr = delayBus.input (1);
    float* rl = reverbBus.input (0);
    float* rr = reverbBus.input (1);
    for (int i = 0; i < n; ++i)
    {
        const float g = 1.0f - std::clamp (m.inputDuck, 0.0f, 1.0f) * duckEnvelope[(size_t) i];
        const float l = input[0][(size_t) i] * g, r = input[1][(size_t) i] * g;
        inputLeft += (targetLeft - inputLeft) * smooth;
        inputRight += (targetRight - inputRight) * smooth;
        if (out.mainLeft != nullptr)  out.mainLeft[i] += l * inputLeft;
        if (out.mainRight != nullptr) out.mainRight[i] += r * inputRight;
        dl[i] += l * delaySend;
        dr[i] += r * delaySend;
        rl[i] += l * reverbSend;
        rr[i] += r * reverbSend;
    }
}

//==============================================================================
void Engine::process (const Settings& settings, const Timing& timing, const Bank* bank, int requestedPattern,
                      const Note* notes, int numNotes, const Outputs& out, int numSamples,
                      const float* const* sidechain, int sidechainChannels) noexcept
{
    numTriggers = 0;
    numReleases = 0;
    anySolo = false;
    for (int c = 0; c < maxChannels; ++c)
    {
        anySolo = anySolo || settings.channels[(size_t) c].solo;
        if (settings.channels[(size_t) c].role != strips[(size_t) c].role)
            switchInstrument (c, settings.channels[(size_t) c].role);
    }

    // In pieces of at most maxChunk samples (what the mix's buffers hold).
    const double hostBeatsPerSample = std::clamp (timing.bpm, 20.0, 999.0) / (60.0 * sampleRate);
    int ni = 0;
    for (int done = 0; done < numSamples; done += maxChunk)
    {
        const int n = std::min (maxChunk, numSamples - done);
        int count = 0;
        while (ni + count < numNotes && std::clamp (notes[ni + count].sampleOffset, 0, numSamples - 1) < done + n)
            ++count;

        Timing piece = timing;
        piece.hostBeat = timing.hostBeat + done * hostBeatsPerSample;
        Outputs part;
        const auto at = [done] (float* p) { return p != nullptr ? p + done : nullptr; };
        part.mainLeft = at (out.mainLeft);
        part.mainRight = at (out.mainRight);
        for (int c = 0; c < maxChannels; ++c)
        {
            part.left[(size_t) c] = at (out.left[(size_t) c]);
            part.right[(size_t) c] = at (out.right[(size_t) c]);
        }
        const float* side[2] = { nullptr, nullptr };
        for (int c = 0; c < std::min (2, sidechainChannels); ++c)
            side[c] = sidechain != nullptr && sidechain[c] != nullptr ? sidechain[c] + done : nullptr;

        chunkBase = done;
        processChunk (settings, piece, bank, requestedPattern, notes + ni, count, done, part, n,
                      sidechain != nullptr ? side : nullptr, std::min (2, sidechainChannels));
        ni += count;
    }
    chunkBase = 0;
}

void Engine::processChunk (const Settings& settings, const Timing& timing, const Bank* bank, int requestedPattern,
                           const Note* notes, int numNotes, int noteBase, const Outputs& out, int numSamples,
                           const float* const* sidechain, int sidechainChannels) noexcept
{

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
        if (settings.tempoLock && tempoTracker.getBpm() > 0.0 && tempoTracker.getConfidence() > 0.25f)
            bpm = tempoTracker.getBpm() * (1.0 - std::clamp (0.25 * lockPhase, -0.04, 0.04));   // nudged towards the beats heard
        start = ownBeat;
    }
    else
    {
        ownBeat = 0.0;
    }

    if (! running && clockWasRunning)
    {
        for (auto& open : openNotes)
            open.channel = -1;
        for (auto& keys : deferred)
            keys.fill (0.0f);
    }
    clockWasRunning = running;

    bpm = std::clamp (bpm, 20.0, 999.0);
    samplesPerBeat = sampleRate * 60.0 / bpm;
    blockBeat = running ? start : (double) sampleCount / samplesPerBeat; // LFOs run on even when the clock does not
    pieceRunning = running;
    clockRunning.store (running, std::memory_order_relaxed);
    ownClockRunning.store (own, std::memory_order_relaxed);
    clockBpm.store (bpm, std::memory_order_relaxed);
    if (chunkBase == 0)
    {
        blockRunning = running;
        blockStartBeat = start;
    }
    numCvChanges = 0;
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

        // A copy for the input channel, made now: the outputs are written next.
        hasInput = sidechainChannels > 0 && sidechain[0] != nullptr;
        if (hasInput)
        {
            const float* right = sidechainChannels > 1 && sidechain[1] != nullptr ? sidechain[1] : sidechain[0];
            std::copy (sidechain[0], sidechain[0] + numSamples, input[0].begin());
            std::copy (right, right + numSamples, input[1].begin());
        }
    }
    else
    {
        hasInput = false;
    }

    listen (settings, numSamples, running, own, start);
    if (! (own && settings.tempoLock))
        lockPhase = 0.0;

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
    delayBus.clear (numSamples);
    reverbBus.clear (numSamples);

    // 4. What the sequencer plays in this block.
    currentBank = bank;
    int requested = requestedPattern;
    if (settings.songMode && ! settings.arrangeMode && bank != nullptr && bank->songLength > 0)
    {
        // Ask for the next entry's pattern one change length ahead, so it starts exactly on its boundary.
        const double change = bank->patterns[(size_t) sequencer.getPlaying()].changeBeats();
        const int entry = bank->songEntryAt (running ? start + change * (1.0 - 1.0e-6) : start);
        if (entry >= 0)
            requested = bank->song[(size_t) entry].pattern;
        songEntry.store (bank->songEntryAt (start), std::memory_order_relaxed);
    }
    else
    {
        songEntry.store (-1, std::memory_order_relaxed);
    }
    // The acid box's chain: the engine asks the chained channel for each pattern in turn, the next one as
    // soon as the last was taken (so each plays to the next pattern change). A channel stopped in the
    // session stays stopped; the arrangement leads while it plays.
    auto clips = settings.clips;
    const int chained = settings.chainChannel;
    const bool chaining = chained >= 0 && chained < maxChannels && settings.chainLength > 0 && ! settings.arrangeMode
                          && settings.clips[(size_t) chained].source != clipStop;
    if (chaining)
    {
        const int length = std::min (settings.chainLength, (int) settings.chain.size());
        if (chained != chainSeenChannel || length != chainSeenLength || settings.chain != chainSeen)
        {
            chainSeenChannel = chained;
            chainSeenLength = length;
            chainSeen = settings.chain;
            chainIndex = 0;
            chainRequest = { std::clamp ((int) settings.chain[0], 0, numPatterns - 1), ++chainSerial };
        }
        clips[(size_t) chained] = chainRequest;
    }
    else
    {
        chainSeenChannel = -1;
        chainSeenLength = 0;
    }
    const int numEvents = bank != nullptr
                            ? sequencer.process (*bank, requested, running, start, bpm, numSamples, events.data(), (int) events.size(), settings.fill || fillNow,
                                                 &clips, settings.arrangeMode, settings.arrangeJump)
                            : 0;
    if (chaining && running && sequencer.hasTaken (chained, chainRequest))
    {
        chainShown.store (chainIndex, std::memory_order_relaxed);
        chainIndex = (chainIndex + 1) % chainSeenLength;
        chainRequest = { std::clamp ((int) chainSeen[(size_t) chainIndex], 0, numPatterns - 1), ++chainSerial };
    }
    else if (! chaining)
    {
        chainShown.store (-1, std::memory_order_relaxed);
    }

    // Transposes asked for start on the next bar line (at once while no clock runs).
    for (int c = 0; c < maxChannels; ++c)
    {
        const int asked = transposeAsked[(size_t) c].load (std::memory_order_relaxed);
        if (asked != transposeWanted[(size_t) c])
        {
            transposeWanted[(size_t) c] = asked;
            transposeFrom[(size_t) c] = running ? std::ceil (start / 4.0 - 1.0e-9) * 4.0 : -1.0e30;
        }
        if (! running)
            transposeNow[(size_t) c] = transposeWanted[(size_t) c];
        transposeShown[(size_t) c].store (transposeNow[(size_t) c], std::memory_order_relaxed);
    }

    // 5. Play the sequencer's, the MIDI and funny mode's notes in time order, rendering the audio in between.
    int numMerged = 0;
    for (int i = 0; i < numNotes && numMerged < (int) merged.size(); ++i)
    {
        auto copy = notes[i];
        copy.sampleOffset = std::clamp (copy.sampleOffset - noteBase, 0, numSamples - 1);
        merged[(size_t) numMerged++] = copy;
    }
    numMerged += collectGenerated (merged.data() + numMerged, (int) merged.size() - numMerged, numSamples, running, start);
    for (int i = 1; i < numMerged; ++i)   // (insertion sort: stable, no allocation)
        for (int j = i; j > 0 && merged[(size_t) j - 1].sampleOffset > merged[(size_t) j].sampleOffset; --j)
            std::swap (merged[(size_t) j - 1], merged[(size_t) j]);

    int position = 0, ei = 0, ni = 0;
    while (ei < numEvents || ni < numMerged)
    {
        const int noteOffset = ni < numMerged ? merged[(size_t) ni].sampleOffset : numSamples;
        const bool takeEvent = ei < numEvents && events[(size_t) ei].sampleOffset <= noteOffset;
        const int offset = takeEvent ? events[(size_t) ei].sampleOffset : noteOffset;

        render (settings, out, position, offset);
        position = std::max (position, offset);

        if (takeEvent)
        {
            const auto& e = events[(size_t) ei++];
            const int c = e.channel;
            if (roles[(size_t) c] == Role::reserved || (e.on && (settings.patternSilent || resting (settings, c))))
                continue;

            if (e.on)
            {
                locks[(size_t) c] = e.locks;
                if (beatAt (offset) >= transposeAt - 1.0e-9)
                {
                    transpose = pendingTranspose;
                    keyRoot = pendingKeyRoot;
                    keyMinor = pendingKeyMinor;
                }
                if (beatAt (offset) >= chordAt - 1.0e-9)
                {
                    chordRoot = pendingChordRoot;
                    chordMinor = pendingChordMinor;
                }
                if (beatAt (offset) >= transposeFrom[(size_t) c] - 1.0e-9)
                {
                    transposeNow[(size_t) c] = transposeWanted[(size_t) c];
                    transposeShown[(size_t) c].store (transposeNow[(size_t) c], std::memory_order_relaxed);
                }
                NoteStart note;
                note.note = funnyPitch (settings, c, std::clamp (e.note + transposeNow[(size_t) c], 0, 127));
                note.velocity = e.velocity;
                note.accent = e.accent;
                note.legato = slideNext[(size_t) c];
                note.id = e.id;
                slideNext[(size_t) c] = e.slide;
                startNote (settings, c, note, beatAt (offset));
                if (isHeard (settings, c))
                {
                    addTrigger (offset, c, note.note, e.velocity, true);
                    auto& slots = sounding[(size_t) c];
                    auto* slot = &slots[0];
                    for (auto& candidate : slots)
                        if (candidate.id == 0) { slot = &candidate; break; }
                    *slot = { e.id, note.note };
                    if (c == settings.cvChannel && numCvChanges < (int) cvChanges.size())
                        cvChanges[(size_t) numCvChanges++] = { offset, (float) (note.note - 60) / 12.0f * settings.cvPerOctave, true, ! isPitched (roles[(size_t) c]) };
                }
            }
            else
            {
                endNote (c, e.id, e.note);
                for (auto& slot : sounding[(size_t) c])
                    if (slot.id == e.id && e.id != 0)
                    {
                        addRelease (offset, c, slot.note, true);
                        if (c == settings.cvChannel && numCvChanges < (int) cvChanges.size())
                            cvChanges[(size_t) numCvChanges++] = { offset, cvNow, false, false };
                        slot.id = 0;
                        break;
                    }
            }
        }
        else
        {
            const auto n = merged[(size_t) ni++];
            auto target = noteTarget (n.number, n.velocity, roles);
            if (n.channel >= 0 && n.channel < maxChannels)
                target = { n.channel, n.number, -1 };
            if (target.channel >= 0 && target.channel < maxChannels && settings.channels[(size_t) target.channel].keysTranspose && ! n.fromFunny)
            {
                // KEY TRANSPOSE: the key moves the channel's pattern (C3 = as written), and plays nothing.
                if (n.on && n.velocity > 0.0f)
                    transposeAsked[(size_t) target.channel].store (std::clamp (n.number - 60, -24, 24), std::memory_order_relaxed);
                continue;
            }
            auto& started = liveTargets[(size_t) std::clamp (n.channel + 1, 0, maxChannels)][(size_t) std::clamp (n.number, 0, 127)];
            const bool keyDown = n.on && n.velocity > 0.0f;
            if (! keyDown && (started.channel >= 0 || started.layer >= 0))
            {
                target.channel = started.channel;   // a key ends where it started
                target.layer = started.layer;
                started = {};
            }
            if (running && helpTiming (settings, bank, n, target, offset, bpm, numMerged, numSamples))
                continue;   // it plays a little later, on its step
            if (keyDown)
                started = { (std::int8_t) target.channel, (std::int8_t) target.layer };

            for (const int c : { target.channel, target.layer })
            {
                if (c < 0 || roles[(size_t) c] == Role::reserved)
                    continue;

                const bool lockable = isLine (roles[(size_t) c]);
                const int key = std::clamp (n.number, 0, 127);
                auto& shift = livePitchShift[(size_t) c][(size_t) key];
                if (n.on && n.velocity > 0.0f)
                {
                    const int pitch = settings.scaleLock && lockable ? snapToScale (target.pitch, settings.scaleRoot, settings.scale) : target.pitch;
                    shift = (std::int8_t) (pitch - target.pitch);
                    locks[(size_t) c].fill (Lock {});   // played live: the channel's own settings
                    NoteStart note;
                    note.note = pitch;
                    note.velocity = n.velocity;
                    note.accent = n.accent;
                    note.legato = heldLive[(size_t) c] > 0;   // overlapping keys glide, as on a mono synth
                    ++heldLive[(size_t) c];
                    startNote (settings, c, note, beatAt (offset));
                    if (isHeard (settings, c))
                    {
                        addTrigger (offset, c, n.number, n.velocity, false);
                        if (c == settings.cvChannel && numCvChanges < (int) cvChanges.size())
                            cvChanges[(size_t) numCvChanges++] = { offset, (float) (pitch - 60) / 12.0f * settings.cvPerOctave, true, ! isPitched (roles[(size_t) c]) };
                    }
                    if (c == target.channel && running && ! n.fromFunny)
                        recordNoteOn (settings, bank, c, key, pitch, n.velocity, beatAt (offset), n.accent);
                }
                else
                {
                    heldLive[(size_t) c] = std::max (0, heldLive[(size_t) c] - 1);
                    endNote (c, 0, target.pitch + shift);
                    addRelease (offset, c, n.number, false);
                    if (c == settings.cvChannel && heldLive[(size_t) c] == 0 && numCvChanges < (int) cvChanges.size())
                        cvChanges[(size_t) numCvChanges++] = { offset, cvNow, false, false };
                    if (c == target.channel && ! n.fromFunny)
                        recordNoteOff (c, key, beatAt (offset));
                }
            }
        }
    }

    render (settings, out, position, numSamples);
    sampleCount += numSamples;

    // CV and gate on channel 12's output: pitch on the left, gate on the right (drums: a 10 ms trigger).
    if (settings.cvChannel >= 0 && out.left[11] != nullptr && out.right[11] != nullptr)
    {
        int k = 0;
        for (int i = 0; i < numSamples; ++i)
        {
            while (k < numCvChanges && cvChanges[(size_t) k].offset <= i)
            {
                const auto& change = cvChanges[(size_t) k++];
                if (change.gate)
                    cvNow = change.cv;
                gateNow = change.gate;
                gateHold = change.trigger ? (int) (0.01 * sampleRate) : -1;
            }
            out.left[11][i] = cvNow;
            out.right[11][i] = gateNow ? 1.0f : 0.0f;
            if (gateHold > 0 && --gateHold == 0)
                gateNow = false;
        }
    }

    // 6. The input channel, the sends' returns, then the main mix's lows, compressor and limiter.
    mixInput (settings, out, numSamples);
    delayBus.process (settings.mix, bpm, out.mainLeft, out.mainRight, numSamples);
    reverbBus.process (settings.mix, bpm, out.mainLeft, out.mainRight, numSamples);
    auto perform = settings.perform;
    perform.buildUp = std::max (perform.buildUp, buildUpNow);   // (funny mode's build-up bar)
    performFx.process (out.mainLeft, out.mainRight, numSamples, perform, samplesPerBeat, running, start);
    if (settings.mix.tightLow)
        tightLow.process (out.mainLeft, out.mainRight, numSamples);
    else
        tightLow.reset();
    compressor.process (out.mainLeft, out.mainRight, numSamples, settings.mix.compressor);
    if (settings.mix.limiter)
    {
        limiter.setCeiling (settings.mix.ceiling);
        limiter.process (out.mainLeft, out.mainRight, numSamples);
        const float lowest = limiter.takeLowestGain();
        float held = limiterGain.load (std::memory_order_relaxed);
        while (lowest < held && ! limiterGain.compare_exchange_weak (held, lowest, std::memory_order_relaxed)) {}
    }

    // 7. Resampling: the sampler records the main mix.
    if (recorder.wants (Recorder::Source::output))
        recorder.capture (out.mainLeft, out.mainRight, numSamples, running, start, samplesPerBeat);
}

} // namespace oap::groovebox
