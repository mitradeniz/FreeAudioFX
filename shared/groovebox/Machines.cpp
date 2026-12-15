#include "Machines.h"

#include "SynthDsp.h"
#include "fx/FxDsp.h"

#include <array>
#include <cstring>

namespace oap::groovebox
{
namespace
{
using namespace synth;

float accentGain (const NoteStart& n, const MachineControls& c) noexcept
{
    return n.velocity * (n.accent ? 1.0f + 0.6f * c.accent : 1.0f);
}

void clear (float* p, int n) noexcept { std::memset (p, 0, sizeof (float) * (size_t) n); }

//==============================================================================
/** Kick: a sine whose pitch falls fast (Punch), a click on top (Click). */
class Kick final : public Machine
{
public:
    void prepare (double r) override { fs = r; reset(); }
    void reset() noexcept override   { amp = click = pitchEnv = 0.0f; active = false; }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        semitones = (float) (n.note - 36);
        level = accentGain (n, c) * 0.5f;
        amp = 1.0f;
        ampCoef = decayFactor (0.42 * c.decayScale, fs);
        pitchEnv = 1.0f;
        pitchCoef = lagFactor (0.008 + 0.03 * c.shape, fs);
        click = 1.0f;
        clickCoef = lagFactor (0.0022, fs);
        osc.phase = 0.0;
        active = true;
    }

    void noteOff (std::uint32_t, int) noexcept override {}

    void render (float* l, float*, int n, const MachineControls& c) noexcept override
    {
        if (! active) return clear (l, n);
        const float base = 46.0f * std::exp2 ((c.pitch + semitones) / 12.0f);
        const float depth = 1.5f + 6.0f * c.shape;
        const float clickLevel = 0.9f * c.color;
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            const float f = base * (1.0f + depth * pitchEnv);
            const float body = osc.sine (f / fs);
            const float tick = clickLevel * click * (0.6f * noise.next() + 0.4f);
            l[i] = (body * amp + tick) * level;
            amp *= ampCoef;
            pitchEnv *= pitchCoef;
            click *= clickCoef;
            active = amp > 1.0e-4f || click > 1.0e-4f;
        }
    }

    bool isActive() const noexcept override { return active; }

private:
    double fs = 48000.0;
    Osc osc;
    Noise noise;
    float semitones = 0.0f, level = 0.0f, amp = 0.0f, ampCoef = 0.0f, pitchEnv = 0.0f, pitchCoef = 0.0f, click = 0.0f, clickCoef = 0.0f;
    bool active = false;
};

//==============================================================================
/** Snare: two tuned drums heads and a burst of filtered noise (Noise: balance, Snap: noise length). */
class Snare final : public Machine
{
public:
    void prepare (double r) override
    {
        fs = r;
        highpass.set (900.0f, r);
        lowpass.set (9000.0f, r);
        reset();
    }

    void reset() noexcept override { tone = rattle = 0.0f; active = false; highpass.reset(); lowpass.reset(); }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        semitones = (float) (n.note - 38);
        level = accentGain (n, c) * 0.34f;
        tone = rattle = 1.0f;
        pitchEnv = 1.0f;
        toneCoef = decayFactor (0.12 * c.decayScale, fs);
        rattleCoef = decayFactor ((0.08 + 0.32 * c.shape) * c.decayScale, fs);
        pitchCoef = lagFactor (0.01, fs);
        a.phase = b.phase = 0.0;
        active = true;
    }

    void noteOff (std::uint32_t, int) noexcept override {}

    void render (float* l, float*, int n, const MachineControls& c) noexcept override
    {
        if (! active) return clear (l, n);
        const float ratio = std::exp2 ((c.pitch + semitones) / 12.0f);
        const float toneGain = 1.0f - 0.7f * c.color, noiseGain = 0.3f + 0.9f * c.color;
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            const float bend = 1.0f + 0.3f * pitchEnv;
            const float heads = 0.6f * a.sine (185.0 * ratio * bend / fs) + 0.4f * b.sine (330.0 * ratio * bend / fs);
            const float hiss = lowpass.process (highpass.process (noise.next()));
            l[i] = (toneGain * heads * tone + noiseGain * 1.4f * hiss * rattle) * level;
            tone *= toneCoef;
            rattle *= rattleCoef;
            pitchEnv *= pitchCoef;
            active = tone > 1.0e-4f || rattle > 1.0e-4f;
        }
    }

    bool isActive() const noexcept override { return active; }

private:
    double fs = 48000.0;
    Osc a, b;
    Noise noise;
    fx::OnePoleHP highpass;
    fx::OnePoleLP lowpass;
    float semitones = 0.0f, level = 0.0f, tone = 0.0f, rattle = 0.0f, pitchEnv = 0.0f, toneCoef = 0.0f, rattleCoef = 0.0f, pitchCoef = 0.0f;
    bool active = false;
};

//==============================================================================
/** Hats: six detuned square waves and some noise through a band-pass (Tone),
    closed or open (Open: the decay). A new hit cuts the last one. */
class Hats final : public Machine
{
public:
    void prepare (double r) override { fs = r; reset(); }
    void reset() noexcept override   { amp = 0.0f; active = false; band.reset(); air.reset(); }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        semitones = (float) (n.note - 42);
        level = accentGain (n, c) * 0.5f;
        amp = 1.0f;
        ampCoef = decayFactor ((0.035 + 0.65 * c.shape * c.shape) * c.decayScale, fs);
        const float centre = 8000.0f * std::exp2 (c.color - 0.5f);
        band.set (centre, 1.1f, fs);
        air.set (6500.0f, 0.7f, fs);
        active = true;
    }

    void noteOff (std::uint32_t, int) noexcept override {}

    void render (float* l, float*, int n, const MachineControls& c) noexcept override
    {
        if (! active) return clear (l, n);
        static constexpr double freqs[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
        const double ratio = std::exp2 ((c.pitch + semitones) / 12.0f) * (0.8 + 0.8 * c.color);
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            float metal = 0.0f;
            for (int k = 0; k < 6; ++k)
            {
                auto& p = phases[(size_t) k];
                metal += p < 0.5 ? 1.0f : -1.0f;
                p += freqs[k] * ratio / fs;
                p -= std::floor (p);
            }
            const float x = metal * (1.0f / 6.0f) + 0.4f * noise.next();
            l[i] = air.highpass (band.bandpass (x)) * amp * level * 1.6f;
            amp *= ampCoef;
            active = amp > 1.0e-4f;
        }
    }

    bool isActive() const noexcept override { return active; }

private:
    double fs = 48000.0;
    std::array<double, 6> phases { 0.0, 0.13, 0.29, 0.41, 0.57, 0.83 };
    Noise noise;
    fx::Svf band, air;
    float semitones = 0.0f, level = 0.0f, amp = 0.0f, ampCoef = 0.0f;
    bool active = false;
};

//==============================================================================
/** Perc: two-operator FM drum (Ratio: the modulator's ratio, FM: how much). */
class Perc final : public Machine
{
public:
    void prepare (double r) override { fs = r; reset(); }
    void reset() noexcept override   { amp = 0.0f; active = false; }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        semitones = (float) (n.note - 45);
        level = accentGain (n, c) * 0.36f;
        amp = indexEnv = pitchEnv = 1.0f;
        ampCoef = decayFactor (0.22 * c.decayScale, fs);
        indexCoef = lagFactor (0.04, fs);
        pitchCoef = lagFactor (0.02, fs);
        carrier.phase = modulator.phase = 0.0;
        active = true;
    }

    void noteOff (std::uint32_t, int) noexcept override {}

    void render (float* l, float*, int n, const MachineControls& c) noexcept override
    {
        if (! active) return clear (l, n);
        static constexpr float ratios[7] = { 0.5f, 1.0f, 1.41f, 2.0f, 2.76f, 3.5f, 4.17f };
        const float ratio = ratios[std::clamp ((int) std::lround (c.color * 6.0f), 0, 6)];
        const float base = 210.0f * std::exp2 ((c.pitch + semitones) / 12.0f);
        const float index = 9.0f * c.shape;
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            const float f = base * (1.0f + 0.35f * pitchEnv);
            const float m = modulator.sine (f * ratio / fs);
            const float y = (float) std::sin (kTwoPi * carrier.phase + index * indexEnv * m);
            carrier.advance (f / fs);
            l[i] = y * amp * level;
            amp *= ampCoef;
            indexEnv *= indexCoef;
            pitchEnv *= pitchCoef;
            active = amp > 1.0e-4f;
        }
    }

    bool isActive() const noexcept override { return active; }

private:
    double fs = 48000.0;
    Osc carrier, modulator;
    float semitones = 0.0f, level = 0.0f, amp = 0.0f, ampCoef = 0.0f, indexEnv = 0.0f, indexCoef = 0.0f, pitchEnv = 0.0f, pitchCoef = 0.0f;
    bool active = false;
};

//==============================================================================
/** Acid line: saw or square (Wave), a resonant ladder at twice the sample
    rate swept by a decaying envelope, slides that glide without starting the
    envelope again, accents that open the filter more (and push it up a little
    further each time), and drive into the filter (Growl). */
class Acid final : public Machine
{
public:
    void prepare (double r) override
    {
        fs = r;
        attackLag = lagFactor (0.002, fs);
        releaseCoef = decayFactor (0.012, fs);
        accentLagCoef = lagFactor (0.03, fs);
        accentCoef = decayFactor (0.35, fs);
        reset();
    }

    void reset() noexcept override
    {
        amp = filterEnv = accentEnv = accentLag = lastInput = 0.0f;
        gate = active = false;
        ladder.reset();
    }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        target = (float) n.note;
        if (n.legato && gate)
        {
            glideCoef = lagFactor (c.glide / 3.0, fs);
        }
        else
        {
            current = target;
            glideCoef = 0.0f;
            filterEnv = 1.0f;
            accented = n.accent;
            filterCoef = decayFactor ((accented ? 0.2 : 0.5) * c.decayScale, fs);
            if (accented)
                accentEnv = std::min (1.5f, accentEnv + 1.0f);
        }
        level = n.velocity * (n.accent ? 1.0f + 0.7f * c.accent : 1.0f);
        id = n.id;
        note = n.note;
        gate = active = true;
    }

    void noteOff (std::uint32_t noteId, int noteNumber) noexcept override
    {
        if (gate && ((noteId != 0 && noteId == id) || (noteId == 0 && id == 0 && noteNumber == note)))
            gate = false;
    }

    void render (float* l, float*, int n, const MachineControls& c) noexcept override
    {
        if (! active) return clear (l, n);
        const float drive = 1.0f + 5.0f * c.shape;
        const float driveNorm = 1.0f / saturate (drive);
        const float envAmount = c.envMod + (accented ? 0.5f * c.accent : 0.0f);
        const float makeUp = 0.3f * (1.0f + 1.3f * c.resonance);
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            current = glideCoef > 0.0f ? target + (current - target) * glideCoef : target;
            const double inc = noteHz (current + c.pitch) / fs;
            float saw, square;
            osc.sawAndSquare (inc, saw, square);
            const float wave = saw + (square - saw) * c.color;
            const float x = saturate (wave * drive) * driveNorm;

            accentLag += (accentEnv - accentLag) * (1.0f - accentLagCoef);
            const float hz = c.cutoff * std::exp2 (4.5f * envAmount * filterEnv + 2.0f * c.accent * accentLag);
            ladder.set (hz, c.resonance, 2.0 * fs);
            const float y = 0.5f * (ladder.process (0.5f * (lastInput + x)) + ladder.process (x));
            lastInput = x;

            amp = gate ? 1.0f + (amp - 1.0f) * attackLag : amp * releaseCoef;
            l[i] = y * amp * level * makeUp;

            filterEnv *= filterCoef;
            accentEnv *= accentCoef;

            if (! gate && amp < 1.0e-4f)
            {
                active = false;
                ladder.reset();
                lastInput = 0.0f;
            }
        }
    }

    bool isActive() const noexcept override    { return active; }
    bool hasOwnFilter() const noexcept override { return true; }

private:
    double fs = 48000.0;
    Osc osc;
    Ladder ladder;
    float current = 45.0f, target = 45.0f, glideCoef = 0.0f;
    float amp = 0.0f, attackLag = 0.0f, releaseCoef = 0.0f, level = 0.0f;
    float filterEnv = 0.0f, filterCoef = 0.0f, accentEnv = 0.0f, accentCoef = 0.0f, accentLag = 0.0f, accentLagCoef = 0.0f;
    float lastInput = 0.0f;
    std::uint32_t id = 0;
    int note = 0;
    bool gate = false, accented = false, active = false;
};

//==============================================================================
/** Bass: a mono synth with a saw, a second detuned saw (Detune: towards a
    reese) and a square sub an octave down (Sub), with glide on slides. */
class Bass final : public Machine
{
public:
    void prepare (double r) override { fs = r; reset(); }
    void reset() noexcept override   { env = Envelope {}; active = false; }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        target = (float) n.note;
        const bool slide = n.legato && env.isActive() && gate;
        glideCoef = slide ? lagFactor (c.glide / 3.0, fs) : 0.0f;
        if (! slide)
        {
            current = target;
            env.set (c.attack, 0.4 * c.decayScale, 0.65f, 0.06, fs);
            env.gateOn();
        }
        level = accentGain (n, c);
        id = n.id;
        note = n.note;
        gate = active = true;
    }

    void noteOff (std::uint32_t noteId, int noteNumber) noexcept override
    {
        if (gate && ((noteId != 0 && noteId == id) || (noteId == 0 && id == 0 && noteNumber == note)))
        {
            gate = false;
            env.gateOff();
        }
    }

    void render (float* l, float*, int n, const MachineControls& c) noexcept override
    {
        if (! active) return clear (l, n);
        const float detune = std::exp2 (0.3f * c.shape / 12.0f);
        const float second = std::min (1.0f, c.shape * 3.0f);
        const float sub = 0.8f * c.color;
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            current = glideCoef > 0.0f ? target + (current - target) * glideCoef : target;
            const double hz = noteHz (current + c.pitch);
            const float s = a.saw (hz * detune / fs) + second * b.saw (hz / detune / fs) + sub * subOsc.pulse (0.5 * hz / fs, 0.5);
            l[i] = s * env.next() * level * 0.32f;
            active = env.isActive();
        }
    }

    bool isActive() const noexcept override { return active; }

private:
    double fs = 48000.0;
    Osc a, b, subOsc;
    Envelope env;
    float current = 45.0f, target = 45.0f, glideCoef = 0.0f, level = 0.0f;
    std::uint32_t id = 0;
    int note = 0;
    bool gate = false, active = false;
};

//==============================================================================
/** Space pad: eight voices of two detuned oscillators (Spread), saw or a
    slowly moving pulse (Pulse), and a stereo chorus. */
class Pad final : public Machine
{
public:
    void prepare (double r) override
    {
        fs = r;
        const int maxDelay = (int) (0.012 * r) + 4;
        left.prepare (maxDelay);
        right.prepare (maxDelay);
        reset();
    }

    void reset() noexcept override
    {
        for (auto& v : voices)
        {
            v.env = Envelope {};
            v.a.phase = v.b.phase = 0.0;
            v.gate = false;
            v.id = 0;
        }
        left.reset();
        right.reset();
        active = false;
    }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        // A free voice, else the quietest one.
        Voice* chosen = &voices[0];
        for (auto& v : voices)
        {
            if (! v.env.isActive()) { chosen = &v; break; }
            if (v.env.value < chosen->env.value) chosen = &v;
        }
        auto& v = *chosen;
        v.note = n.note;
        v.id = n.id;
        v.level = accentGain (n, c);
        v.env.set (std::max (0.003f, c.attack), 0.6, 0.75f, 0.9 * c.decayScale, fs);
        v.env.gateOn();
        v.gate = true;
        active = true;
    }

    void noteOff (std::uint32_t noteId, int noteNumber) noexcept override
    {
        for (auto& v : voices)
            if (v.gate && ((noteId != 0 && noteId == v.id) || (noteId == 0 && v.id == 0 && noteNumber == v.note)))
            {
                v.gate = false;
                v.env.gateOff();
            }
    }

    void render (float* l, float* r, int n, const MachineControls& c) noexcept override
    {
        if (! active)
        {
            clear (l, n);
            clear (r, n);
            return;
        }

        const float spread = std::exp2 (0.25f * c.shape / 12.0f);
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = r[i] = 0.0f; continue; }
            pwm += 0.55 / fs;
            pwm -= std::floor (pwm);
            const double width = 0.5 + 0.35 * std::sin (kTwoPi * pwm);
            float sum = 0.0f;
            bool any = false;
            for (auto& v : voices)
            {
                if (! v.env.isActive())
                    continue;
                any = true;
                const double hz = noteHz ((float) v.note + c.pitch);
                float sawA, pulseA, sawB, pulseB;
                v.a.sawAndPulse (hz * spread / fs, width, sawA, pulseA);
                v.b.sawAndPulse (hz / spread / fs, 1.0 - width, sawB, pulseB);
                const float saws = sawA + sawB, pulses = pulseA + pulseB;
                sum += (saws + (pulses - saws) * c.color) * v.env.next() * v.level;
            }
            const float dry = sum * 0.4f;

            chorus += 0.45 / fs;
            chorus -= std::floor (chorus);
            const float mod = (float) std::sin (kTwoPi * chorus);
            left.push (dry);
            right.push (dry);
            const float dl = (float) ((0.0035 + 0.0015 * mod) * fs), dr = (float) ((0.0035 - 0.0015 * mod) * fs);
            l[i] = 0.7f * dry + 0.6f * left.read (dl);
            r[i] = 0.7f * dry + 0.6f * right.read (dr);

            silentSamples = any ? 0 : silentSamples + 1;
            if (silentSamples > (int) (0.02 * fs)) // the chorus has emptied out
            {
                active = false;
                silentSamples = 0;
                left.reset();
                right.reset();
            }
        }
    }

    bool isActive() const noexcept override { return active; }
    bool isStereo() const noexcept override { return true; }

private:
    struct Voice
    {
        Osc a, b;
        Envelope env;
        int note = 60;
        std::uint32_t id = 0;
        float level = 0.0f;
        bool gate = false;
    };

    double fs = 48000.0, pwm = 0.0, chorus = 0.0;
    std::array<Voice, 8> voices {};
    fx::DelayLine left, right;
    int silentSamples = 0;
    bool active = false;
};

//==============================================================================
/** Stands in for the sampler until phase 3: a plucked tone. */
class TestTone final : public Machine
{
public:
    void prepare (double r) override { fs = r; reset(); }
    void reset() noexcept override   { amp = 0.0f; active = false; }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        note = n.note;
        level = accentGain (n, c) * 0.3f;
        amp = 1.0f;
        coef = decayFactor (0.25 * c.decayScale, fs);
        osc.phase = 0.0;
        active = true;
    }

    void noteOff (std::uint32_t, int) noexcept override {}

    void render (float* l, float*, int n, const MachineControls& c) noexcept override
    {
        if (! active) return clear (l, n);
        const double inc = noteHz ((float) note + c.pitch) / fs;
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            const double p = kTwoPi * osc.phase;
            const float s = (float) (std::sin (p) + 0.3 * std::sin (2.0 * p) * c.color);
            osc.advance (inc);
            l[i] = s * amp * level;
            amp *= coef;
            active = amp > 1.0e-4f;
        }
    }

    bool isActive() const noexcept override { return active; }

private:
    double fs = 48000.0;
    Osc osc;
    int note = 60;
    float level = 0.0f, amp = 0.0f, coef = 0.0f;
    bool active = false;
};

class Silent final : public Machine
{
public:
    void prepare (double) override {}
    void reset() noexcept override {}
    void noteOn (const NoteStart&, const MachineControls&) noexcept override {}
    void noteOff (std::uint32_t, int) noexcept override {}
    void render (float* l, float*, int n, const MachineControls&) noexcept override { clear (l, n); }
    bool isActive() const noexcept override { return false; }
};
} // namespace

std::unique_ptr<Machine> makeMachine (Role role)
{
    switch (role)
    {
        case Role::kick:     return std::make_unique<Kick>();
        case Role::snare:    return std::make_unique<Snare>();
        case Role::hats:     return std::make_unique<Hats>();
        case Role::perc:     return std::make_unique<Perc>();
        case Role::acid:     return std::make_unique<Acid>();
        case Role::bass:     return std::make_unique<Bass>();
        case Role::pad:      return std::make_unique<Pad>();
        case Role::sampler:  return std::make_unique<TestTone>();
        case Role::reserved: break;
    }
    return std::make_unique<Silent>();
}

} // namespace oap::groovebox
