#pragma once

// Rhythmic Acid's LED screen (plain C++17): what the sound looks like.
//
// SoundFeed runs on the audio thread and keeps, without locks, the main mix's
// level in three bands (lows, mids, highs) and a short picture of its wave.
// LedScene turns that, with the clock's beat and bar, the kick's, snare's and
// hats' hits and the hits it hears in the sound itself, into a small matrix of
// coloured dots in five scenes: geometric smiling faces, a kaleidoscope, waves
// and rings, the sun disks and the Eye of Ra, and a spiral tunnel. Every frame
// leaves a trail that drifts outwards, turns and changes colour; every beat
// pulses; a sudden rise in the music bursts. In AUTO the scene changes every
// eight bars while the music runs. All of it is original drawing.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace oap::groovebox
{
/** The main mix, measured for the screen (audio thread in, any thread out). */
class SoundFeed
{
public:
    static constexpr int waveSize = 64;      // points in the picture of the wave (about 40 ms)

    struct Picture
    {
        float low = 0.0f, mid = 0.0f, high = 0.0f;   // envelopes of the bands (linear, 0 .. about 1)
        float level = 0.0f;                          // of the whole mix
        std::array<float, waveSize> wave {};         // the latest stretch of the wave, oldest first
        std::uint32_t lowHits = 0, highHits = 0;     // hits heard so far in the lows (kicks, bass) and highs (hats)
    };

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Audio thread: the main mix after everything (either side may be null). */
    void process (const float* left, const float* right, int numSamples) noexcept;

    /** Any thread: the latest measurements. */
    Picture read() const noexcept;

private:
    static constexpr int ringSize = 2 * waveSize;

    float lowCoef = 0.02f, highCoef = 0.3f, attack = 0.1f, release = 0.001f;
    float lowA = 0.0f, lowB = 0.0f, highA = 0.0f, highB = 0.0f;   // two-pole low-pass (150 Hz) and high-pass (2.5 kHz)
    float midA = 0.0f, midB = 0.0f, midC = 0.0f, midD = 0.0f;     // and between them, two poles on each side
    float envLow = 0.0f, envMid = 0.0f, envHigh = 0.0f, envAll = 0.0f;
    float fastLow = 0.0f, slowLow = 0.0f, fastHigh = 0.0f, slowHigh = 0.0f, hitFast = 0.0f, hitSlow = 0.0f;
    bool lowArmed = true, highArmed = true;
    int lowGap = 0, highGap = 0, minGap = 2880;
    std::uint32_t lowHits = 0, highHits = 0;
    int decimation = 30, counter = 0, position = 0;
    std::array<std::atomic<float>, ringSize> ring {};
    std::atomic<int> written { 0 };
    std::atomic<float> lowOut { 0.0f }, midOut { 0.0f }, highOut { 0.0f }, levelOut { 0.0f };
    std::atomic<std::uint32_t> lowHitsOut { 0 }, highHitsOut { 0 };
};

//==============================================================================
/** The LED matrix's picture, frame by frame (message thread). */
class LedScene
{
public:
    static constexpr int width = 72, height = 18;

    enum Mode { automatic, faces, kaleidoscope, waves, sun, tunnel, off, numModes };
    enum Scene { faceScene, kaleidoscopeScene, waveScene, sunScene, tunnelScene, numScenes };

    struct Input
    {
        SoundFeed::Picture sound;
        double beat = 0.0;        // the clock's position in quarter notes
        bool running = false;     // the clock runs
        bool kick = false;        // a kick started since the last frame
        bool snare = false;       // a snare (or clap) started since the last frame
        bool hats = false;        // a hat started since the last frame
        bool recording = false;
    };

    struct Pixel
    {
        float r = 0.0f, g = 0.0f, b = 0.0f;   // 0 .. 1
    };

    static const char* modeName (int mode) noexcept;   // "AUTO", "FACES", "KALEIDOSCOPE", "WAVES", "SUN", "TUNNEL", "OFF"

    void setMode (int mode) noexcept;
    int getMode() const noexcept { return mode; }
    /** The scene on screen (in AUTO: the one the music has reached). */
    int getScene() const noexcept { return scene; }

    /** Moves the picture on by `seconds` and draws the next frame. */
    void update (const Input&, float seconds) noexcept;

    const Pixel& at (int x, int y) const noexcept { return pixels[(std::size_t) (y * width + x)]; }
    /** The mean of every dot's brightest colour (0: dark). */
    float brightness() const noexcept;

private:
    void clear() noexcept;
    void put (int x, int y, float hue, float value, float saturation = 1.0f) noexcept;
    void putSoft (float x, float y, float hue, float value, float radius = 0.7f) noexcept;

    void drawFaces() noexcept;
    void drawKaleidoscope() noexcept;
    void drawWaves() noexcept;
    void drawSun() noexcept;
    void drawTunnel() noexcept;
    void drawSparkles() noexcept;
    void feedback (float seconds) noexcept;
    void finish() noexcept;

    float random01() noexcept;

    std::array<Pixel, (std::size_t) (width * height)> pixels {};
    std::array<float, (std::size_t) (width * height)> sparkles {};
    std::array<Pixel, (std::size_t) (width * height)> trail {}, last {};   // the trail, and the frame before
    SoundFeed::Picture sound;

    int mode = automatic, scene = faceScene;
    float time = 0.0f, hue = 0.0f, gain = 0.4f;
    double beatNow = 0.0;
    float low = 0.0f, mid = 0.0f, high = 0.0f, level = 0.0f;   // perceptual, 0 .. 1
    float kickAge = 10.0f, snareAge = 10.0f, hatAge = 10.0f, kickFlash = 0.0f;
    float beatPulse = 0.0f, pulse = 0.0f, energy = 0.0f, slowLevel = 0.0f, burst = 0.0f, burstWait = 0.0f;
    float speed = 1.0f, spin = 1.0f, tunnelDepth = 0.0f, jitter = 0.0f;
    int snares = 0, bar = -1;
    std::uint32_t lowHitsSeen = 0, highHitsSeen = 0;
    bool firstFeed = true;
    std::array<float, 3> blinkIn { 1.3f, 2.7f, 4.1f };
    std::array<float, 3> blinking {};
    float eyeBlinkIn = 3.0f, eyeBlinking = 0.0f;
    bool recording = false;

    struct Ring
    {
        float x = 0.0f, radius = 0.0f, hue = 0.0f;   // (radius below 0: not out yet)
        bool active = false;
    };
    std::array<Ring, 8> rings {};
    int nextRing = 0;

    std::uint32_t seed = 0x2545f491u;
};

} // namespace oap::groovebox
