#pragma once

// Rhythmic Acid's sampler: the sample itself, how it is cut into slices, and
// recording - from the sidechain input or from the groovebox's own output
// (resampling) - in time with the clock (plain C++17).

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace oap::groovebox
{
constexpr double maxSampleSeconds = 30.0;
constexpr int maxSlices = 32;

/** A sample: never changed once the audio thread can see it. */
struct SampleData
{
    std::vector<float> left, right;   // the same length; mono samples have right == left
    double sampleRate = 48000.0;
    std::string name;

    int length() const noexcept { return (int) left.size(); }
    bool empty() const noexcept { return left.empty(); }
};

/** How the sampler plays its sample (kept outside the sample, so changing it never copies audio). */
struct SamplerSettings
{
    int slices = 1;          // 1 .. 32 equal slices
    bool reverse = false;
    int stretchBars = 0;     // 0: off; else the whole sample is fitted to this many bars, pitch kept
};

/** Start and length (in samples) of a slice of a sample `length` long. */
void sliceBounds (int length, int slices, int slice, int& start, int& count) noexcept;

/** A one-bar breakbeat at 120 BPM made by the drum machines, so the sampler has something to play. */
std::unique_ptr<SampleData> makeDefaultSample (double sampleRate);

//==============================================================================
/** Records a sample while audio runs. The message thread arms it (memory is
    allocated then), the audio thread fills it from the next bar (or at once
    when no clock runs) until it has the asked length, the space runs out, or
    stop() is called; then the message thread takes the result. */
class Recorder
{
public:
    enum class Source { input, output };
    enum class State { idle, armed, recording, done };

    // Message thread
    void arm (Source, int bars, double sampleRate);   // bars 0: until stop()
    void stop() noexcept                               { stopRequested = true; }
    void cancel() noexcept;
    bool takeResult (SampleData&);                     // when done: the recording, and back to idle
    State getState() const noexcept                    { return (State) state.load (std::memory_order_acquire); }
    Source getSource() const noexcept                  { return source; }
    double getSecondsRecorded() const noexcept;

    // Audio thread
    bool wants (Source s) const noexcept;
    /** Offers one block of the source. `startBeat`/`samplesPerBeat` describe the
        clock (running or not); recording starts on the next bar when it runs. */
    void capture (const float* left, const float* right, int numSamples,
                  bool clockRunning, double startBeat, double samplesPerBeat) noexcept;

private:
    std::vector<float> left, right;
    std::atomic<int> state { (int) State::idle };
    std::atomic<int> written { 0 };
    std::atomic<bool> stopRequested { false };
    Source source = Source::input;
    int bars = 0, target = 0;
    double rate = 48000.0;
};

} // namespace oap::groovebox
