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
/** Kick: a sine whose pitch falls fast (Punch), a click on top (Click), in
    four models. Classic is the plain kick. Rumble adds the dark low roar of
    underground techno: the kick goes through a small dark room, the room is
    filtered down to the lows and ducked under each new kick. Hard drives the
    kick and its rumble into a waveshaper (industrial, hard techno). Boom is a
    long, nearly pure sub that falls a little in pitch (an 808-style boom). */
class Kick final : public Machine
{
public:
    enum Model { classic, rumble, hard, boom };

    void prepare (double r) override
    {
        fs = r;
        const double scale = r / 48000.0;
        static constexpr int lengths[roomLines] = { 1031, 1327, 1523, 1871 };   // 21 to 39 ms
        for (int i = 0; i < roomLines; ++i)
            room[(size_t) i].assign ((size_t) std::max (8, (int) (lengths[i] * scale)), 0.0f);
        roomDamp = 1.0f - (float) std::exp (-kTwoPi * 240.0 / r);   // one pole at 240 Hz in the loop
        reset();
    }

    void reset() noexcept override
    {
        amp = click = pitchEnv = 0.0f;
        active = false;
        fading = 0.0f;
        clearRoom();
        shapeUp.reset();
        shapeDown.reset();
    }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        const int m = std::clamp (c.model, 0, 3);
        if (m != classic && active && amp > 1.0e-3f)
        {
            // The new kick chokes the old one: it fades out in a few ms instead of jumping.
            fadeOsc = osc;
            fadeFreq = lastFreq;
            fadeAmp = amp;
            fading = 1.0f;
        }
        semitones = (float) (n.note - 36);
        level = accentGain (n, c) * 0.5f;
        amp = 1.0f;
        ampCoef = decayFactor ((m == boom ? 2.2 : m == hard ? 0.5 : 0.42) * c.decayScale, fs);
        pitchEnv = 1.0f;
        pitchCoef = lagFactor (m == boom ? 0.03 + 0.03 * c.shape : m == hard ? 0.006 + 0.02 * c.shape : 0.008 + 0.03 * c.shape, fs);
        click = 1.0f;
        clickCoef = lagFactor (0.0022, fs);
        osc.phase = 0.0;
        sinceNote = 0;
        active = true;
    }

    void noteOff (std::uint32_t, int) noexcept override {}

    void render (float* l, float*, int n, const MachineControls& c) noexcept override
    {
        if (! active) return clear (l, n);
        const int m = std::clamp (c.model, 0, 3);
        if (m != classic)
            return renderModel (l, n, c, m);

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
    static constexpr int roomLines = 4;

    void clearRoom() noexcept
    {
        for (auto& line : room)
            std::fill (line.begin(), line.end(), 0.0f);
        roomPos = {};
        roomLow = {};
        rumbleLow1.reset();
        rumbleLow2.reset();
        rumbleLevel = 0.0f;
        duck = 0.0f;
        follow = 0.0f;
    }

    /** The rumble: the kick in a small dark room (four lines mixed by a Hadamard matrix, damped in the loop). */
    float roomTick (float input, const std::array<float, roomLines>& feedback) noexcept
    {
        std::array<float, roomLines> d {};
        for (int i = 0; i < roomLines; ++i)
            d[(size_t) i] = room[(size_t) i][roomPos[(size_t) i]];
        const float h0 = 0.5f * (d[0] + d[1] + d[2] + d[3]), h1 = 0.5f * (d[0] - d[1] + d[2] - d[3]);
        const float h2 = 0.5f * (d[0] + d[1] - d[2] - d[3]), h3 = 0.5f * (d[0] - d[1] - d[2] + d[3]);
        const float mixed[roomLines] = { h0, h1, h2, h3 };
        for (int i = 0; i < roomLines; ++i)
        {
            auto& line = room[(size_t) i];
            auto& low = roomLow[(size_t) i];
            low = flush (low + roomDamp * (mixed[i] - low));
            line[roomPos[(size_t) i]] = flush (input + feedback[(size_t) i] * low);
            if (++roomPos[(size_t) i] >= line.size())
                roomPos[(size_t) i] = 0;
        }
        return 0.5f * (d[0] + d[1] + d[2] + d[3]);
    }

    void renderModel (float* l, int n, const MachineControls& c, int m) noexcept
    {
        const float base = 46.0f * std::exp2 ((c.pitch + semitones) / 12.0f);
        const float depth = m == boom ? 0.4f + 1.6f * c.shape : m == hard ? 3.0f + 9.0f * c.shape : 1.5f + 6.0f * c.shape;
        const float clickLevel = 0.9f * c.color;
        const bool withRoom = m == rumble || m == hard;

        // The room rings for longer with a longer Decay.
        std::array<float, roomLines> feedback {};
        if (withRoom)
        {
            const double seconds = 1.3 * c.decayScale * fs;
            for (int i = 0; i < roomLines; ++i)
                feedback[(size_t) i] = (float) std::pow (10.0, -3.0 * (double) room[(size_t) i].size() / seconds);
            rumbleLow1.set (110.0f, 0.7f, fs);
            rumbleLow2.set (110.0f, 0.7f, fs);
        }
        const float fadeCoef = lagFactor (0.0015, fs);
        const float duckDown = lagFactor (0.003, fs), duckUp = lagFactor (0.07, fs);
        const int duckHold = (int) (0.05 * fs);
        const float hardDrive = 10.0f;
        const float followRelease = lagFactor (0.06, fs);

        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            const float f = base * (1.0f + depth * pitchEnv);
            lastFreq = f;
            float body = osc.sine (f / fs) * amp;
            if (fading > 1.0e-4f)
            {
                body += fadeOsc.sine (fadeFreq / fs) * fadeAmp * fading;
                fading *= fadeCoef;
            }
            const float tick = clickLevel * click * (0.6f * noise.next() + 0.4f);

            float rumbleOut = 0.0f;
            if (withRoom)
            {
                const float wet = rumbleLow2.lowpass (rumbleLow1.lowpass (roomTick (body, feedback)));
                const float target = sinceNote < duckHold ? 0.0f : 1.0f;
                duck = target + (duck - target) * (target < duck ? duckDown : duckUp);
                rumbleOut = 2.2f * wet * duck;
                rumbleLevel = std::max (std::abs (wet), rumbleLevel * 0.9995f);
            }

            float out;
            switch (m)
            {
                case hard:
                {
                    // Distortion that follows the sound's level: every part of the kick and its rumble is
                    // driven just as hard, and still dies away as it would.
                    const float x = body + 0.7f * rumbleOut;
                    const float size = std::abs (x);
                    follow = size > follow ? size : follow * followRelease;
                    const float e = follow + 1.0e-6f;
                    const auto shape = [e, hardDrive] (float v) { return 0.7f * e * (saturate (hardDrive * v / e + 0.2f) - saturate (0.2f)); };
                    if (c.quality >= qualityUltra)
                    {
                        // ULTRA: shaped at twice the rate, so the overtones it makes do not fold back down.
                        float a, b;
                        shapeUp.up (x, a, b);
                        out = shapeDown.down (shape (a), shape (b));
                    }
                    else
                    {
                        out = shape (x);
                    }
                    break;
                }
                case boom:
                    out = saturate (1.3f * body) * 1.16f;
                    break;
                case rumble:
                default:
                    out = body + rumbleOut;
                    break;
            }
            l[i] = (out + tick) * level;
            amp *= ampCoef;
            pitchEnv *= pitchCoef;
            click *= clickCoef;
            ++sinceNote;
            active = amp > 1.0e-4f || click > 1.0e-4f || fading > 1.0e-4f || (withRoom && rumbleLevel > 3.0e-5f);
            if (! active)
                clearRoom();
        }
    }

    double fs = 48000.0;
    Osc osc, fadeOsc;
    Noise noise;
    float semitones = 0.0f, level = 0.0f, amp = 0.0f, ampCoef = 0.0f, pitchEnv = 0.0f, pitchCoef = 0.0f, click = 0.0f, clickCoef = 0.0f;
    float lastFreq = 46.0f, fadeFreq = 46.0f, fadeAmp = 0.0f, fading = 0.0f;
    std::array<std::vector<float>, roomLines> room;
    std::array<size_t, roomLines> roomPos {};
    std::array<float, roomLines> roomLow {};
    float roomDamp = 0.03f;
    oap::fx::Svf rumbleLow1, rumbleLow2;
    HalfBand shapeUp, shapeDown;   // ULTRA: the hard kick's shaper at twice the rate
    float rumbleLevel = 0.0f, duck = 0.0f, follow = 0.0f;
    int sinceNote = 0;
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
        downHigh.reset();
        downLow.reset();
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
        const int quality = c.quality;
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            current = glideCoef > 0.0f ? target + (current - target) * glideCoef : target;
            const double inc = noteHz (current + c.pitch) / fs;
            accentLag += (accentEnv - accentLag) * (1.0f - accentLagCoef);
            const float hz = c.cutoff * std::exp2 (4.5f * envAmount * filterEnv + 2.0f * c.accent * accentLag);

            float y;
            if (quality >= qualityUltra)
            {
                // ULTRA: the oscillator, the drive and the filter at four times the rate, filtered back down.
                ladder.set (hz, c.resonance, 4.0 * fs);
                float four[4];
                for (auto& v : four)
                {
                    float saw, square;
                    osc.sawAndSquare (0.25 * inc, saw, square);
                    v = ladder.process (saturate ((saw + (square - saw) * c.color) * drive) * driveNorm);
                }
                y = downLow.down (downHigh.down (four[0], four[1]), downHigh.down (four[2], four[3]));
                lastInput = 0.0f;
            }
            else
            {
                float saw, square;
                osc.sawAndSquare (inc, saw, square);
                const float wave = saw + (square - saw) * c.color;
                const float x = saturate (wave * drive) * driveNorm;
                if (quality <= qualityEco)
                {
                    ladder.set (hz, c.resonance, fs);
                    y = ladder.process (x);
                }
                else
                {
                    ladder.set (hz, c.resonance, 2.0 * fs);
                    y = 0.5f * (ladder.process (0.5f * (lastInput + x)) + ladder.process (x));
                }
                lastInput = x;
            }

            amp = gate ? 1.0f + (amp - 1.0f) * attackLag : amp * releaseCoef;
            l[i] = y * amp * level * makeUp;

            filterEnv *= filterCoef;
            accentEnv *= accentCoef;

            if (! gate && amp < 1.0e-4f)
            {
                active = false;
                ladder.reset();
                downHigh.reset();
                downLow.reset();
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
    HalfBand downHigh, downLow;   // ULTRA: four times the rate down to two, two down to one
    float current = 45.0f, target = 45.0f, glideCoef = 0.0f;
    float amp = 0.0f, attackLag = 0.0f, releaseCoef = 0.0f, level = 0.0f;
    float filterEnv = 0.0f, filterCoef = 0.0f, accentEnv = 0.0f, accentCoef = 0.0f, accentLag = 0.0f, accentLagCoef = 0.0f;
    float lastInput = 0.0f;
    std::uint32_t id = 0;
    int note = 0;
    bool gate = false, accented = false, active = false;
};

//==============================================================================
/** Bass: a mono synth with glide on slides, in four models. Saw: a saw, a
    second detuned saw (Detune: towards a reese) and a square sub an octave
    down (Sub). Sub: a sine for the lows you feel more than hear; Sub moves it
    from the note to the octave below, Detune warms it with a little overdrive
    so it also reads on small speakers. Grit: a saw and a square driven hard
    (EBM, dark techno), with a clean sine sub under the dirt (Sub); Detune
    spreads the two. Reese: three detuned saws (Detune) beating against each
    other, with a clean sine sub (Sub). The sine subs go an octave below the
    note only while that stays above 34 Hz, the lowest a big system plays
    with force (lower, they stay on the note). */
class Bass final : public Machine
{
public:
    enum Model { saw, sub, grit, reese };

    void prepare (double r) override { fs = r; reset(); }
    void reset() noexcept override   { env = Envelope {}; active = false; gritDown.reset(); }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        target = (float) n.note;
        const bool slide = n.legato && env.isActive() && gate;
        glideCoef = slide ? lagFactor (c.glide / 3.0, fs) : 0.0f;
        if (! slide)
        {
            current = target;
            switch (std::clamp (c.model, 0, 3))
            {
                case sub:   env.set (std::max (0.004, (double) c.attack), 0.6 * c.decayScale, 0.85f, 0.08, fs); break;
                case grit:  env.set (std::max (0.001, (double) c.attack), 0.22 * c.decayScale, 0.35f, 0.04, fs); break;
                case reese: env.set (std::max (0.002, (double) c.attack), 0.5 * c.decayScale, 0.8f, 0.1, fs); break;
                case saw:
                default:    env.set (c.attack, 0.4 * c.decayScale, 0.65f, 0.06, fs); break;
            }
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
        const int m = std::clamp (c.model, 0, 3);
        if (m != saw)
            return renderModel (l, n, c, m);

        const float detune = std::exp2 (0.3f * c.shape / 12.0f);
        const float second = std::min (1.0f, c.shape * 3.0f);
        const float subLevel = 0.8f * c.color;
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            current = glideCoef > 0.0f ? target + (current - target) * glideCoef : target;
            const double hz = noteHz (current + c.pitch);
            const float s = a.saw (hz * detune / fs) + second * b.saw (hz / detune / fs) + subLevel * subOsc.pulse (0.5 * hz / fs, 0.5);
            l[i] = s * env.next() * level * 0.32f;
            active = env.isActive();
        }
    }

    bool isActive() const noexcept override { return active; }

private:
    /** The octave below, unless that falls under what a sound system can push (then the note itself). */
    static double subOf (double hz) noexcept { return hz * 0.5 >= 34.0 ? hz * 0.5 : hz; }

    void renderModel (float* l, int n, const MachineControls& c, int m) noexcept
    {
        const float warmth = 1.0f + 4.0f * c.shape, warmthNorm = 1.0f / saturate (warmth);
        const float gritSpread = std::exp2 ((0.04f + 0.2f * c.shape) / 12.0f);
        const float reeseSpread = std::exp2 ((0.08f + 0.45f * c.shape) / 12.0f);
        const float cleanSub = 0.5f * c.color;
        for (int i = 0; i < n; ++i)
        {
            if (! active) { l[i] = 0.0f; continue; }
            current = glideCoef > 0.0f ? target + (current - target) * glideCoef : target;
            const double hz = noteHz (current + c.pitch);
            float s;
            switch (m)
            {
                case sub:
                {
                    const float low = sineSub.sine (subOf (hz) / fs), high = sineNote.sine (hz / fs);
                    const float x = c.color * low + (1.0f - c.color) * high;
                    s = 0.42f * saturate (warmth * x) * warmthNorm;
                    break;
                }
                case grit:
                {
                    const auto dirt = [&] (double rate)
                    {
                        const float x = 0.6f * a.saw (hz * gritSpread / rate) + 0.6f * b.pulse (hz / gritSpread / rate, 0.5);
                        return 0.45f * (saturate (3.5f * x + 0.1f) - saturate (0.1f));
                    };
                    // ULTRA: the saw, the square and their drive at twice the rate, filtered back down.
                    const float driven = c.quality >= qualityUltra ? gritDown.down (dirt (2.0 * fs), dirt (2.0 * fs)) : dirt (fs);
                    s = driven + cleanSub * sineSub.sine (subOf (hz) / fs);
                    break;
                }
                case reese:
                default:
                {
                    const float x = a.saw (hz / fs) + b.saw (hz * reeseSpread / fs) + third.saw (hz / reeseSpread / fs);
                    s = 0.3f * saturate (0.7f * x) + cleanSub * sineSub.sine (subOf (hz) / fs);
                    break;
                }
            }
            l[i] = s * env.next() * level;
            active = env.isActive();
        }
    }

    double fs = 48000.0;
    Osc a, b, subOsc, third, sineSub, sineNote;
    HalfBand gritDown;   // ULTRA: the grit model at twice the rate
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
/** The sampler: one slice at a time (a new note chokes the last one with a
    short fade), pitched, reversed, from a later start point (Start), shorter
    or longer (Decay: the slice's length times 0.25 .. 4), through a sample
    rate and bit crusher (Lo-Fi), and optionally stretched to a number of bars
    at the clock's tempo without changing its pitch (overlapping grains). */
class SamplerMachine final : public Machine
{
public:
    void prepare (double r) override
    {
        fs = r;
        fadeLength = (float) std::max (1.0, 0.003 * fs);
        grainLength = 2 * (int) std::lround (0.0215 * fs);
        reset();
    }

    void reset() noexcept override
    {
        for (auto& v : voices)
            v.on = false;
        heldLeft = heldRight = 0.0f;
        holdCount = 0;
    }

    void setSample (const SampleData* s, const SamplerSettings& st) noexcept override
    {
        if (s != sample)
        {
            reset();
            sample = s;
        }
        settings = st;
    }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        if (sample == nullptr || sample->empty())
            return;

        // A free voice, else the one already fading; the other one fades out.
        Voice* v = &voices[0];
        if (voices[0].on && (! voices[1].on || voices[1].fadingOut))
            v = &voices[1];
        for (auto& other : voices)
            if (&other != v && other.on)
                other.fadingOut = true;

        const int len = sample->length();
        const int slices = std::clamp (settings.slices, 1, maxSlices);
        int start = 0, count = len;
        v->semitones = 0.0f;
        if (slices > 1)
            sliceBounds (len, slices, ((n.note - 60) % slices + slices) % slices, start, count);
        else
            v->semitones = (float) (n.note - 60);

        const int offset = std::min (count - 1, (int) (0.95f * c.color * (float) count));
        v->reverse = settings.reverse;
        v->headStart = v->reverse ? (double) (start + count - 1 - offset) : (double) (start + offset);
        const double available = v->reverse ? v->headStart + 1.0 : (double) len - v->headStart;
        v->playFrames = std::min (available, (double) (count - offset) * (double) c.decayScale);
        v->head = v->headStart;
        v->stretchBars = std::max (0, settings.stretchBars);
        v->level = accentGain (n, c) * 0.5f;
        v->attack = 0.0f;
        v->attackStep = 1.0f / (float) std::max (1.0, std::max (0.0005, (double) c.attack) * fs);
        v->fade = 1.0f;
        v->fadingOut = false;
        v->grains[0] = { v->head, grainLength / 2 };   // at the top of its window ...
        v->grains[1] = { v->head, 0 };                 // ... while the next one starts
        v->on = true;
    }

    void noteOff (std::uint32_t, int) noexcept override {}   // one shots: Decay sets the length

    void render (float* l, float* r, int n, const MachineControls& c) noexcept override
    {
        clear (l, n);
        clear (r, n);
        if (sample == nullptr || ! isActive())
            return;

        const int len = sample->length();
        const float* srcL = sample->left.data();
        const float* srcR = sample->right.data();
        const double baseRate = sample->sampleRate / fs;

        for (auto& v : voices)
        {
            if (! v.on)
                continue;

            const double pitchInc = baseRate * std::exp2 ((c.pitch + v.semitones) / 12.0);
            const bool stretching = v.stretchBars > 0;
            const double headInc = stretching ? (double) len / (v.stretchBars * 4.0 * std::max (1.0, c.samplesPerBeat)) : pitchInc;
            const double dir = v.reverse ? -1.0 : 1.0;

            for (int i = 0; i < n; ++i)
            {
                if (! v.on)
                    break;

                float a = 0.0f, b = 0.0f;
                if (! stretching)
                {
                    a = hermite (srcL, len, v.head);
                    b = hermite (srcR, len, v.head);
                }
                else
                {
                    for (int k = 0; k < 2; ++k)
                    {
                        auto& g = v.grains[k];
                        const float w = 0.5f - 0.5f * (float) std::cos (kTwoPi * g.age / grainLength);
                        a += w * hermite (srcL, len, g.position);
                        b += w * hermite (srcR, len, g.position);
                        g.position += dir * pitchInc;
                        if (++g.age >= grainLength)
                            g = { bestStart (srcL, len, v.head, v.grains[1 - k].position, dir * pitchInc), 0 };
                    }
                }

                // Envelope: attack, the fade at the end of the play length, the choke.
                const double remaining = (v.playFrames - std::abs (v.head - v.headStart)) / headInc;
                float gain = std::min (1.0f, (float) remaining / fadeLength);
                v.attack = std::min (1.0f, v.attack + v.attackStep);
                gain *= v.attack * v.level;
                if (v.fadingOut)
                {
                    v.fade -= 1.0f / fadeLength;
                    gain *= std::max (0.0f, v.fade);
                }

                l[i] += a * gain;
                r[i] += b * gain;
                v.head += dir * headInc;
                v.on = remaining > 0.0 && v.fade > 0.0f;
            }
        }

        // Lo-Fi: hold every few samples and keep fewer bits.
        if (c.shape > 0.01f)
        {
            const int hold = 1 + (int) (c.shape * c.shape * 23.0f);
            const float steps = std::exp2 (15.0f - 11.0f * c.shape);
            for (int i = 0; i < n; ++i)
            {
                if (holdCount <= 0)
                {
                    heldLeft = std::round (l[i] * steps) / steps;
                    heldRight = std::round (r[i] * steps) / steps;
                    holdCount = hold;
                }
                --holdCount;
                l[i] = heldLeft;
                r[i] = heldRight;
            }
            if (! isActive())
                heldLeft = heldRight = 0.0f;
        }
    }

    bool isActive() const noexcept override { return voices[0].on || voices[1].on; }
    bool isStereo() const noexcept override { return true; }

private:
    struct Grain
    {
        double position = 0.0;
        int age = 0;
    };

    struct Voice
    {
        double head = 0.0, headStart = 0.0, playFrames = 0.0;
        Grain grains[2];
        float semitones = 0.0f, level = 0.0f, attack = 0.0f, attackStep = 1.0f, fade = 1.0f;
        int stretchBars = 0;
        bool reverse = false, fadingOut = false, on = false;
    };

    static float at (const float* d, int len, int i) noexcept { return i >= 0 && i < len ? d[i] : 0.0f; }

    /** Where near `head` a new grain should start so that it carries on the
        sound of the grain playing at `reference` (WSOLA): the position whose
        next few milliseconds look most like the reference's. Without it, a
        steady tone would come out slightly sharp or flat. */
    static double bestStart (const float* d, int len, double head, double reference, double step) noexcept
    {
        constexpr int range = 480, window = 160;
        const int centre = (int) std::lround (head);
        int best = centre;
        double bestScore = -1.0e30;
        for (int offset = -range; offset <= range; offset += 2)
        {
            double cross = 0.0, energy = 1.0e-9;
            for (int k = 0; k < window; k += 2)
            {
                const float x = at (d, len, centre + offset + (int) std::lround (k * step));
                cross += x * at (d, len, (int) std::lround (reference + k * step));
                energy += x * x;
            }
            const double score = cross / std::sqrt (energy);
            if (score > bestScore)
            {
                bestScore = score;
                best = centre + offset;
            }
        }
        return best + (reference - std::floor (reference));   // keeps the reference's fraction of a sample
    }

    /** Cubic Hermite interpolation; silence outside the sample. */
    static float hermite (const float* d, int len, double position) noexcept
    {
        const double floored = std::floor (position);
        const int i = (int) floored;
        if (i < -2 || i > len)
            return 0.0f;
        const float t = (float) (position - floored);
        const float xm1 = at (d, len, i - 1), x0 = at (d, len, i), x1 = at (d, len, i + 1), x2 = at (d, len, i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    double fs = 48000.0;
    const SampleData* sample = nullptr;
    SamplerSettings settings;
    std::array<Voice, 2> voices {};
    float fadeLength = 144.0f, heldLeft = 0.0f, heldRight = 0.0f;
    int grainLength = 2064, holdCount = 0;
};

//==============================================================================
/** RAVE: four early-nineties models. Hoover: seven detuned saws and a sub that
    dive into the note; Stab: a chord of saws that decays (house and rave
    stabs); Piano: a bright, decaying house piano; Organ: drawbars, percussion
    and key click. Stab, Piano and Organ play the chord Shape chooses (chord
    memory): single note, octave, minor, minor 7, major 7, sus. */
class Rave final : public Machine
{
public:
    void prepare (double r) override { fs = r; reset(); }

    void reset() noexcept override
    {
        for (auto& v : voices)
            v = Voice {};
        active = false;
    }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        static constexpr int chords[6][4] = { { 0, -1, -1, -1 }, { 0, 12, -1, -1 }, { 0, 3, 7, -1 }, { 0, 3, 7, 10 }, { 0, 4, 7, 11 }, { 0, 5, 7, 14 } };
        const int model = std::clamp (c.model, 0, 3);
        const int chord = model == 0 ? 0 : std::min (5, (int) (c.shape * 6.0f));
        int tones = 0;
        for (int k = 0; k < 4; ++k)
            tones += chords[chord][k] >= 0 ? 1 : 0;

        for (int k = 0; k < tones; ++k)
        {
            Voice* chosen = &voices[0];
            for (auto& v : voices)
            {
                if (! v.env.isActive()) { chosen = &v; break; }
                if (v.env.value < chosen->env.value) chosen = &v;
            }
            auto& v = *chosen;
            v = Voice {};
            v.model = model;
            v.key = n.note;
            v.note = n.note + chords[chord][k];
            v.id = n.id;
            v.level = accentGain (n, c) * (model == 0 ? 0.16f : model == 1 ? 0.22f : model == 2 ? 0.3f : 0.12f) / std::sqrt ((float) tones);
            v.pan = tones > 1 ? ((float) k / (float) (tones - 1) - 0.5f) * 0.6f : 0.0f;
            v.dive = model == 0 ? 7.0f * (0.3f + c.shape) : 0.0f;
            const double decay = (model == 1 ? 0.35 : model == 2 ? 2.5 : 1.0) * c.decayScale;
            const float sustain = model == 0 || model == 3 ? 1.0f : 0.0f;
            v.env.set (std::max (0.001f, c.attack), decay, sustain, model == 3 ? 0.04 : 0.3 * c.decayScale, fs);
            v.env.gateOn();
            v.gate = true;
            for (size_t o = 0; o < v.osc.size(); ++o)
                v.osc[o].phase = hashedRandom ((std::int64_t) o, n.note) * 0.5 + 0.5;
        }
        active = true;
    }

    void noteOff (std::uint32_t noteId, int noteNumber) noexcept override
    {
        for (auto& v : voices)
            if (v.gate && ((noteId != 0 && noteId == v.id) || (noteId == 0 && v.id == 0 && noteNumber == v.key)))
            {
                v.gate = false;
                v.env.gateOff();
            }
    }

    void render (float* l, float* r, int n, const MachineControls& c) noexcept override
    {
        clear (l, n);
        clear (r, n);
        if (! active)
            return;

        const float diveCoef = lagFactor (0.06, fs);
        bool any = false;
        for (auto& v : voices)
        {
            if (! v.env.isActive())
                continue;
            any = true;
            const float gl = std::sqrt (0.5f - 0.5f * v.pan) * 1.41421356f, gr = std::sqrt (0.5f + 0.5f * v.pan) * 1.41421356f;
            for (int i = 0; i < n; ++i)
            {
                if (! v.env.isActive())
                    break;
                const double age = v.age++ / fs;
                float x = 0.0f;
                switch (v.model)
                {
                    case 0:   // hoover
                    {
                        v.dive *= diveCoef;
                        const float vibrato = age > 0.3 ? 0.12f * (float) std::sin (kTwoPi * 5.2 * age) : 0.0f;
                        const double hz = noteHz ((float) v.note + c.pitch + v.dive + vibrato);
                        const float spread = 0.04f + 0.14f * c.color;
                        for (int o = 0; o < 7; ++o)
                            x += v.osc[(size_t) o].saw (hz * std::exp2 ((o - 3) * spread / 12.0) / fs) * (o % 2 == 0 ? 1.0f : 0.8f);
                        x = x / 3.5f + 0.6f * v.sub.pulse (hz * 0.5 / fs, 0.5);
                        break;
                    }
                    case 1:   // stab
                    {
                        const double hz = noteHz ((float) v.note + c.pitch);
                        x = 0.5f * (v.osc[0].saw (hz * 1.0035 / fs) + v.osc[1].saw (hz / 1.0035 / fs)) + 0.4f * c.color * v.osc[2].pulse (hz * 2.0 / fs, 0.5);
                        break;
                    }
                    case 2:   // piano
                    {
                        const double hz = noteHz ((float) v.note + c.pitch);
                        v.osc[0].advance (hz / fs);
                        const double ph = kTwoPi * v.osc[0].phase;
                        const float bright = 0.4f + 0.8f * c.color;
                        x = (float) (std::sin (ph) + bright * 0.6 * std::exp (-age / 0.25) * std::sin (2.0 * ph)
                                     + bright * 0.35 * std::exp (-age / 0.1) * std::sin (3.0 * ph) + bright * 0.2 * std::exp (-age / 0.04) * std::sin (5.0 * ph));
                        break;
                    }
                    default:  // organ
                    {
                        const double hz = noteHz ((float) v.note + c.pitch);
                        v.osc[0].advance (hz * 0.5 / fs);
                        const double ph = kTwoPi * v.osc[0].phase;   // the 16' drawbar's phase: the others are its harmonics
                        const float bright = c.color;
                        x = (float) (0.6 * std::sin (ph) + std::sin (2.0 * ph) + 0.7 * bright * std::sin (4.0 * ph) + 0.5 * bright * std::sin (6.0 * ph)
                                     + 0.4 * bright * std::sin (8.0 * ph) + 0.5 * std::exp (-age / 0.25) * std::sin (6.0 * ph));
                        if (age < 0.004)
                            x += 0.6f * noise.next();
                        break;
                    }
                }
                const float y = x * v.env.next() * v.level;
                l[i] += y * gl;
                r[i] += y * gr;
            }
        }
        active = any;
    }

    bool isActive() const noexcept override { return active; }
    bool isStereo() const noexcept override { return true; }

private:
    struct Voice
    {
        std::array<Osc, 7> osc {};
        Osc sub;
        Envelope env;
        int model = 0, key = 60, note = 60;
        std::uint32_t id = 0;
        float level = 0.0f, pan = 0.0f, dive = 0.0f;
        std::int64_t age = 0;
        bool gate = false;
    };

    double fs = 48000.0;
    std::array<Voice, 8> voices {};
    Noise noise;
    bool active = false;
};

//==============================================================================
/** SCI-FI: four models from old science fiction. Ring: a ring modulator of
    the note and a second oscillator at an odd ratio (Ratio), which Motion
    sweeps; S&H: a pulse whose pitch jumps at random within Ratio's range on
    every 1/32 .. 1/4 note (Motion); Laser: a sine and noise that fall from
    three octaves above in Motion's time; Metal: inharmonic FM with a long,
    darkening ring. */
class SciFi final : public Machine
{
public:
    void prepare (double r) override { fs = r; reset(); }

    void reset() noexcept override
    {
        for (auto& v : voices)
            v = Voice {};
        active = false;
    }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        Voice* chosen = &voices[0];
        for (auto& v : voices)
        {
            if (! v.env.isActive()) { chosen = &v; break; }
            if (v.env.value < chosen->env.value) chosen = &v;
        }
        auto& v = *chosen;
        v = Voice {};
        v.model = std::clamp (c.model, 0, 3);
        v.note = n.note;
        v.id = n.id;
        v.level = accentGain (n, c) * (v.model == 1 ? 0.22f : v.model == 2 ? 0.35f : 0.3f);
        v.seed = (std::uint32_t) n.note * 2654435761u + (std::uint32_t) n.id;
        const double decay = (v.model == 2 ? 0.35 : v.model == 3 ? 3.0 : 0.6) * c.decayScale;
        const float sustain = v.model == 0 ? 0.6f : v.model == 1 ? 1.0f : 0.0f;
        v.env.set (std::max (0.002f, c.attack), decay, sustain, 0.25 * c.decayScale, fs);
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
        clear (l, n);
        clear (r, n);
        if (! active)
            return;

        bool any = false;
        for (auto& v : voices)
        {
            if (! v.env.isActive())
                continue;
            any = true;
            for (int i = 0; i < n; ++i)
            {
                if (! v.env.isActive())
                    break;
                const double age = (double) v.age++ / fs;
                const double hz = noteHz ((float) v.note + c.pitch);
                float x = 0.0f, side = 0.0f;
                switch (v.model)
                {
                    case 0:   // ring
                    {
                        const double ratio = 0.5 + 3.37 * c.color;
                        const double sweep = std::exp2 (0.5 * c.shape * std::sin (kTwoPi * (0.3 + 4.0 * c.shape) * age));
                        x = v.a.sine (hz / fs) * v.b.sine (hz * ratio * sweep / fs);
                        side = x;
                        break;
                    }
                    case 1:   // sample and hold
                    {
                        static constexpr double beats[4] = { 0.125, 0.25, 0.5, 1.0 };
                        const auto period = (std::int64_t) std::max (32.0, beats[std::min (3, (int) (c.shape * 4.0f))] * c.samplesPerBeat);
                        if (v.age % period == 1 || v.age == 1)
                        {
                            v.seed = v.seed * 1664525u + 1013904223u;
                            const int range = 1 + (int) (12.0f * c.color);
                            v.offset = (float) ((int) (v.seed >> 16) % (2 * range + 1) - range);
                        }
                        const double jumped = hz * std::exp2 (v.offset / 12.0);
                        x = 0.6f * v.a.pulse (jumped / fs, 0.3) + 0.4f * v.b.saw (jumped * 1.005 / fs);
                        side = 0.6f * x;
                        break;
                    }
                    case 2:   // laser
                    {
                        const double fall = 0.04 + 0.4 * c.shape;
                        const double zap = hz * std::exp2 (3.0 * std::exp (-age / fall));
                        const float hiss = noise.next() * c.color * (float) std::exp (-age / (fall * 0.5));
                        x = v.a.sine (zap / fs) + 0.5f * hiss;
                        side = x;
                        break;
                    }
                    default:  // metal
                    {
                        const double ratio = 1.4142 + 2.3 * c.color;
                        const double index = (1.0 + 7.0 * c.shape) * std::exp (-age / 0.6) + 0.5;
                        const double m1 = std::sin (kTwoPi * v.b.phase), m2 = std::sin (kTwoPi * v.c.phase);
                        v.b.advance (hz * ratio / fs);
                        v.c.advance (hz * 3.73 / fs);
                        x = (float) std::sin (kTwoPi * v.a.phase + index * m1 + 0.4 * index * m2);
                        v.a.advance (hz / fs);
                        side = (float) std::sin (kTwoPi * v.a.phase * 1.002 + index * m1);
                        break;
                    }
                }
                const float g = v.env.next() * v.level;
                l[i] += x * g;
                r[i] += side * g;
            }
        }
        active = any;
    }

    bool isActive() const noexcept override { return active; }
    bool isStereo() const noexcept override { return true; }

private:
    struct Voice
    {
        Osc a, b, c;
        Envelope env;
        int model = 0, note = 60;
        std::uint32_t id = 0, seed = 1;
        float level = 0.0f, offset = 0.0f;
        std::int64_t age = 0;
        bool gate = false;
    };

    double fs = 48000.0;
    std::array<Voice, 6> voices {};
    Noise noise;
    bool active = false;
};

//==============================================================================
/** SPACE: Brass (two saws and a pulse through a filter that swells open with
    each note, in the manner of the big polysynths of the late seventies);
    Strings (saws at the note and an octave up, the way string machines
    divided them down); Choir (saws through three vowel formants, ooh to
    aah with Bright); Vocoder (the held notes as a carrier, shaped band by
    band by the sidechain input). Ensemble: a three-voice chorus on all of
    them. */
class Space final : public Machine
{
public:
    void prepare (double r) override
    {
        fs = r;
        for (auto& line : ensemble)
            line.prepare ((int) (0.03 * r) + 4);
        // The vocoder's sixteen bands, 120 Hz .. 7 kHz.
        for (int b = 0; b < numBands; ++b)
        {
            const float hz = 120.0f * std::pow (7000.0f / 120.0f, (float) b / (numBands - 1));
            bands[(size_t) b].hz = hz;
            bands[(size_t) b].carrier.set (hz, 8.0f, r);
            bands[(size_t) b].modulator.set (hz, 8.0f, r);
        }
        follow = lagFactor (0.01, r);
        reset();
    }

    void reset() noexcept override
    {
        for (auto& v : voices)
            v = Voice {};
        for (auto& line : ensemble)
            line.reset();
        for (auto& b : bands)
        {
            b.carrier.reset();
            b.modulator.reset();
            b.level = 0.0f;
        }
        active = false;
        silentSamples = 0;
    }

    void noteOn (const NoteStart& n, const MachineControls& c) noexcept override
    {
        Voice* chosen = &voices[0];
        for (auto& v : voices)
        {
            if (! v.env.isActive()) { chosen = &v; break; }
            if (v.env.value < chosen->env.value) chosen = &v;
        }
        auto& v = *chosen;
        v = Voice {};
        v.model = std::clamp (c.model, 0, 3);
        v.note = n.note;
        v.id = n.id;
        v.level = accentGain (n, c) * (v.model == 0 ? 0.2f : v.model == 1 ? 0.18f : v.model == 2 ? 0.3f : 0.5f);
        v.bright = n.velocity;
        const double attack = std::max ((double) c.attack, v.model == 1 ? 0.15 : v.model == 2 ? 0.1 : 0.01);
        v.env.set (attack, 0.8, v.model == 0 ? 0.8f : 1.0f, (v.model == 1 ? 0.8 : 0.4) * c.decayScale, fs);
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

        // Choir formants: ooh (Bright 0) to aah (1).
        const float f1 = 350.0f + 450.0f * c.color, f2 = 600.0f + 550.0f * c.color, f3 = 2700.0f + 200.0f * c.color;
        for (auto& v : voices)
            if (v.model == 2 && v.env.isActive())
            {
                v.formants[0].set (f1, 6.0f, fs);
                v.formants[1].set (f2, 7.0f, fs);
                v.formants[2].set (f3, 9.0f, fs);
            }
        for (int i = 0; i < n; ++i)
        {
            float dry = 0.0f, carrier = 0.0f;
            bool any = false;
            for (auto& v : voices)
            {
                if (! v.env.isActive())
                    continue;
                any = true;
                const double age = (double) v.age++ / fs;
                const float env = v.env.next();
                switch (v.model)
                {
                    case 0:   // brass
                    {
                        const double hz = noteHz ((float) v.note + c.pitch);
                        const float raw = 0.5f * (v.a.saw (hz * 1.004 / fs) + v.b.saw (hz / 1.004 / fs)) + 0.3f * v.c.pulse (hz * 0.5 / fs, 0.4);
                        const float swell = (float) (1.0 - std::exp (-age / (0.06 + 0.25 * c.shape))) * (float) std::exp (-age / 1.2);
                        const float cutoff = std::min (16000.0f, (float) hz * (1.5f + (6.0f + 18.0f * c.color) * swell * (0.5f + v.bright)));
                        v.filter.set (cutoff, 0.8f, fs);
                        dry += v.filter.lowpass (raw) * env * v.level;
                        break;
                    }
                    case 1:   // strings
                    {
                        const double hz = noteHz ((float) v.note + c.pitch);
                        const float raw = v.a.saw (hz / fs) + (0.5f + 0.5f * c.color) * v.b.saw (hz * 2.0 / fs);
                        dry += raw * env * v.level;
                        break;
                    }
                    case 2:   // choir
                    {
                        const double hz = noteHz ((float) v.note + c.pitch + 0.15f * (float) std::sin (kTwoPi * 5.0 * age));
                        const float raw = v.a.saw (hz / fs) + 0.5f * v.b.pulse (hz * 1.003 / fs, 0.3);
                        const float voice = v.formants[0].bandpass (raw) + 0.7f * v.formants[1].bandpass (raw) + 0.35f * v.formants[2].bandpass (raw);
                        dry += voice * env * v.level;
                        break;
                    }
                    default:  // vocoder carrier
                    {
                        const double hz = noteHz ((float) v.note + c.pitch);
                        carrier += (v.a.saw (hz / fs) + 0.5f * v.b.saw (hz * 1.006 / fs)) * env * v.level;
                        break;
                    }
                }
            }

            // The vocoder: each band of the carrier follows that band of the sidechain.
            if (std::fpclassify (carrier) != FP_ZERO || vocoding)
            {
                const float m = c.sidechain != nullptr ? c.sidechain[i] : 0.0f;
                const float hiss = 0.15f * c.color * noise.next();
                float shaped = 0.0f;
                float energy = 0.0f;
                for (auto& b : bands)
                {
                    const float mb = b.modulator.bandpass (m);
                    b.level = std::abs (mb) + (b.level - std::abs (mb)) * follow;
                    shaped += b.carrier.bandpass (carrier + (b.hz > 4000.0f ? hiss : 0.0f)) * b.level * 6.0f;
                    energy += b.level;
                }
                dry += shaped;
                vocoding = energy > 1.0e-6f || std::fpclassify (carrier) != FP_ZERO;
                any = any || vocoding;
            }

            // Ensemble: three delay lines, slowly and quickly modulated.
            float wetL = 0.0f, wetR = 0.0f;
            const double slow = 0.6 / fs, quick = 5.7 / fs;
            ensemblePhase[0] += slow;
            ensemblePhase[1] += quick;
            for (auto& p : ensemblePhase)
                p -= std::floor (p);
            for (int k = 0; k < 3; ++k)
            {
                auto& line = ensemble[(size_t) k];
                line.push (dry);
                const double offset = k / 3.0;
                const double mod = 0.6 * std::sin (kTwoPi * (ensemblePhase[0] + offset)) + 0.4 * std::sin (kTwoPi * (ensemblePhase[1] + offset));
                const float tap = line.read ((float) ((0.009 + 0.004 * mod) * fs));
                wetL += tap * (k == 0 ? 0.9f : k == 1 ? 0.3f : 0.6f);
                wetR += tap * (k == 0 ? 0.3f : k == 1 ? 0.9f : 0.6f);
            }
            const float mix = c.shape;
            l[i] = dry * (1.0f - 0.5f * mix) + wetL * mix * 0.7f;
            r[i] = dry * (1.0f - 0.5f * mix) + wetR * mix * 0.7f;

            silentSamples = any ? 0 : silentSamples + 1;
            if (silentSamples > (int) (0.04 * fs))
            {
                active = false;
                silentSamples = 0;
                for (auto& line : ensemble)
                    line.reset();
                for (int k = i + 1; k < n; ++k)
                    l[k] = r[k] = 0.0f;
                return;
            }
        }
    }

    bool isActive() const noexcept override { return active; }
    bool isStereo() const noexcept override { return true; }

private:
    static constexpr int numBands = 16;

    struct Voice
    {
        Osc a, b, c;
        Envelope env;
        fx::Svf filter;
        std::array<fx::Svf, 3> formants {};
        int model = 0, note = 60;
        std::uint32_t id = 0;
        float level = 0.0f, bright = 0.8f;
        std::int64_t age = 0;
        bool gate = false;
    };

    struct Band
    {
        float hz = 1000.0f, level = 0.0f;
        fx::Svf carrier, modulator;
    };

    double fs = 48000.0;
    std::array<Voice, 8> voices {};
    std::array<fx::DelayLine, 3> ensemble;
    std::array<double, 2> ensemblePhase {};
    std::array<Band, numBands> bands {};
    Noise noise;
    float follow = 0.0f;
    int silentSamples = 0;
    bool active = false, vocoding = false;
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

const char* qualityName (int quality) noexcept
{
    static constexpr const char* names[numQualities] = { "Eco", "High", "Ultra" };
    return names[std::clamp (quality, 0, numQualities - 1)];
}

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
        case Role::sampler:  return std::make_unique<SamplerMachine>();
        case Role::rave:     return std::make_unique<Rave>();
        case Role::scifi:    return std::make_unique<SciFi>();
        case Role::space:    return std::make_unique<Space>();
        case Role::reserved: break;
    }
    return std::make_unique<Silent>();
}

} // namespace oap::groovebox
