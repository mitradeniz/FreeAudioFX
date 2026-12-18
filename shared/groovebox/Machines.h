#pragma once

// Rhythmic Acid's sound machines (plain C++17, real-time safe after prepare()).
//
// One machine per channel makes the raw sound of a note: four drum machines
// (kick, snare, hats, FM perc), an acid line with its own resonant ladder
// filter, slide and accent, a mono bass (sub, detuned saws), an eight-voice
// pad with chorus, and a sampler that slices, pitches, reverses, crushes and
// stretches its sample (see Sampler.h). The channel strip around each machine
// (filter, filter envelope, drive, LFOs, level and pan) lives in the engine.
// All of them are original designs; the classic machines are only a guide to
// the kind of sound.

#include "Channels.h"
#include "Sampler.h"

#include <cstdint>
#include <memory>

namespace oap::groovebox
{
/** The sound settings a machine reads, already in real units (with locks and LFOs applied). */
/** How much the sounds that distort are oversampled: ECO (the acid filter at the plain rate), HIGH (the
    acid filter at twice the rate: the sound as it has always been) and ULTRA (the acid line, the hard
    kick, the grit bass and every channel's DRIVE at two or four times the rate, filtered back down). */
enum Quality { qualityEco, qualityHigh, qualityUltra, numQualities };
const char* qualityName (int quality) noexcept;   // "Eco", "High", "Ultra"

struct MachineControls
{
    float pitch = 0.0f;          // semitones added to the note
    float decayScale = 1.0f;     // x0.25 .. x4 of the machine's own decay
    float attack = 0.0f;         // seconds
    float color = 0.5f, shape = 0.5f;
    float accent = 0.5f;         // how much an accent adds
    float glide = 0.05f;         // seconds
    float cutoff = 20000.0f;     // for machines with their own filter (Hz)
    float resonance = 0.1f;
    float envMod = 0.0f;
    double samplesPerBeat = 24000.0;   // the clock's tempo, for anything that follows it
    int model = 0;                     // for machines with several models (see modelName())
    int quality = qualityHigh;         // how far the machines oversample what distorts (see Quality)
    const float* sidechain = nullptr;  // the sidechain input for this slice (mono), or nullptr
};

struct NoteStart
{
    int note = 60;
    float velocity = 0.8f;
    bool accent = false;
    bool legato = false;         // glide from the note that is playing instead of starting again
    std::uint32_t id = 0;        // 0: a note played live (ended by its pitch)
};

class Machine
{
public:
    virtual ~Machine() = default;

    virtual void prepare (double sampleRate) = 0;   // may allocate
    virtual void reset() noexcept = 0;

    virtual void noteOn (const NoteStart&, const MachineControls&) noexcept = 0;
    /** Ends the note with this id (id 0: the live note with this pitch). Drums ignore it. */
    virtual void noteOff (std::uint32_t id, int note) noexcept = 0;

    /** Writes `numSamples` samples to `left` (and to `right` when isStereo()). */
    virtual void render (float* left, float* right, int numSamples, const MachineControls&) noexcept = 0;

    /** The sampler's sample and how to play it; other machines ignore it. The
        sample must stay alive until a different one (or nullptr) is set. */
    virtual void setSample (const SampleData*, const SamplerSettings&) noexcept {}

    virtual bool isActive() const noexcept = 0;
    virtual bool isStereo() const noexcept      { return false; }
    /** True when the machine filters itself (the channel's filter is then not used). */
    virtual bool hasOwnFilter() const noexcept  { return false; }
};

/** The machine for a channel's role (reserved channels get a silent one). */
std::unique_ptr<Machine> makeMachine (Role);

} // namespace oap::groovebox
