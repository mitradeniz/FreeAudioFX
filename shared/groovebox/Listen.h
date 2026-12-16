#pragma once

// Listening to an outside instrument (plain C++17, nothing allocated after
// prepare()): how loud it plays, where its notes start, which note it plays
// (YIN), which key that adds up to (pitch classes against key profiles), and
// its tempo (autocorrelation of where the notes start). Funny mode reacts to
// it, and the own clock can lock to its tempo.

#include <array>
#include <cstdint>
#include <vector>

namespace oap::groovebox
{
class InputAnalyzer
{
public:
    static constexpr int maxOnsetsPerBlock = 16;

    void prepare (double sampleRate);
    void reset() noexcept;

    /** Analyses a block of the input (mono, any length). */
    void process (const float* input, int numSamples) noexcept;

    // What the last block brought
    int getNumOnsets() const noexcept           { return numOnsets; }
    int getOnset (int index) const noexcept     { return onsets[(std::size_t) index]; }   // sample offset in the block
    bool noteStarted() const noexcept           { return started; }                         // a new note settled in this block

    // The state now
    float getLevel() const noexcept             { return level; }       // 0 (below -60 dBFS) .. 1 (full scale), smoothed
    bool isPlaying() const noexcept             { return playing; }     // above the gate (-45 dBFS) recently
    int getNote() const noexcept                { return note; }        // MIDI note, -1 when no clear pitch
    float getPitch() const noexcept             { return pitchHz; }
    float getPitchConfidence() const noexcept   { return confidence; }
    int getKeyRoot() const noexcept             { return keyRoot; }     // 0 = C
    bool isKeyMinor() const noexcept            { return keyMinor; }
    float getKeyConfidence() const noexcept     { return keyConfidence; }
    const std::array<float, 12>& getChroma() const noexcept { return chroma; }

    /** Onset strength per hop (for tempo tracking): how much the level rose. */
    static constexpr int hopSize = 256;
    int getNumHops() const noexcept             { return numHops; }
    float getHopStrength (int index) const noexcept { return hopStrengths[(std::size_t) index]; }

private:
    void runYin() noexcept;
    void updateKey() noexcept;

    double fs = 48000.0;
    // Level and onsets
    float fastEnv = 0.0f, slowEnv = 0.0f, levelEnv = 0.0f, level = 0.0f;
    float fastAttack = 0.0f, fastRelease = 0.0f, slowAttack = 0.0f, slowRelease = 0.0f, levelCoef = 0.0f;
    float highpassState = 0.0f, highpassPrev = 0.0f, highpassCoef = 0.0f;
    int sinceOnset = 1 << 30, refractory = 2880, gateHold = 0;
    bool playing = false;
    std::array<int, maxOnsetsPerBlock> onsets {};
    int numOnsets = 0;
    // Hops for tempo
    double hopEnergy = 0.0, lastHopLog = 0.0;
    int hopFill = 0, numHops = 0;
    std::array<float, 64> hopStrengths {};
    // Pitch (YIN on the input at half rate)
    std::vector<float> history;   // decimated input, a ring
    std::vector<float> difference, frame;
    int writePos = 0, decimatePhase = 0, sinceYin = 0, window = 1024, maxLag = 440, minLag = 16;
    float decimateSum = 0.0f;
    float pitchHz = 0.0f, confidence = 0.0f;
    int note = -1, candidate = -1, candidateFrames = 0;
    bool started = false;
    // Key
    std::array<float, 12> chroma {};
    int keyRoot = 9;
    bool keyMinor = true;
    float keyConfidence = 0.0f;
};

//==============================================================================
/** Hears chords: the pitch classes of everything that sounds at once (from a
    spectrum, so a strummed chord counts, not only one note), matched against
    major and minor triads. A new chord has to win twice in a row (about a
    tenth of a second) before it is taken. */
class ChordListener
{
public:
    static constexpr int fftSize = 4096, hopSize = 512;    // at about 12 kHz: a third of a second, every 43 ms

    void prepare (double sampleRate);
    void reset() noexcept;

    /** A block of the input (mono, may be null for silence); `playing` from the InputAnalyzer's gate;
        `preferMinor` decides a chord without a third (a power chord). */
    void process (const float* input, int numSamples, bool playing, bool preferMinor) noexcept;

    int getRoot() const noexcept                { return root; }        // 0 = C, -1 before the first chord
    bool isMinor() const noexcept               { return minor; }
    float getConfidence() const noexcept        { return confidence; }
    const std::array<float, 12>& getChroma() const noexcept { return chroma; }

private:
    void analyse (bool playing, bool preferMinor) noexcept;

    int factor = 4, write = 0, phase = 0, sinceHop = 0;
    double rate = 12000.0;
    float sum = 0.0f;
    std::vector<float> ring, re, im, window, cosTable, sinTable, binWeight;
    std::vector<int> bitReverse, binClass;
    std::array<float, 12> chroma {};
    int root = -1, candidate = -1, candidateHops = 0;
    bool minor = false, candidateMinor = false;
    float confidence = 0.0f;
};

//==============================================================================
/** Finds a tempo in where an instrument's notes start: the autocorrelation of
    the onset strength over the last few seconds, 70 .. 180 BPM. */
class TempoTracker
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;

    /** One onset strength per hop (InputAnalyzer::hopSize samples). */
    void add (float strength) noexcept;

    double getBpm() const noexcept          { return bpm; }
    float getConfidence() const noexcept    { return confidence; }

private:
    void estimate() noexcept;

    double hopSeconds = 256.0 / 48000.0, bpm = 0.0, candidate = 0.0;
    std::vector<float> strengths;   // a ring
    std::vector<double> scores;
    int position = 0, filled = 0, sinceEstimate = 0, agreeing = 0;
    float confidence = 0.0f;
};

} // namespace oap::groovebox
