#include "Sampler.h"

#include "Machines.h"

#include <algorithm>
#include <cmath>

namespace oap::groovebox
{
void sliceBounds (int length, int slices, int slice, int& start, int& count) noexcept
{
    slices = std::clamp (slices, 1, maxSlices);
    slice = std::clamp (slice, 0, slices - 1);
    const auto edge = [&] (int i) { return (int) ((std::int64_t) length * i / slices); };
    start = edge (slice);
    count = edge (slice + 1) - start;
}

//==============================================================================
std::unique_ptr<SampleData> makeDefaultSample (double sampleRate)
{
    // One bar of sixteenths at 120 BPM, played by the kick, snare and hats.
    struct Hit { int step; Role role; float velocity; };
    static constexpr Hit hits[] = {
        { 0, Role::kick, 0.9f },  { 3, Role::kick, 0.5f },  { 6, Role::kick, 0.8f },  { 10, Role::kick, 0.85f },
        { 4, Role::snare, 0.9f }, { 7, Role::snare, 0.3f }, { 12, Role::snare, 0.9f }, { 15, Role::snare, 0.35f },
    };

    auto sample = std::make_unique<SampleData>();
    sample->sampleRate = sampleRate;
    sample->name = "Rhythmic break";

    const int stepLength = (int) std::lround (sampleRate * 0.125);
    const int total = stepLength * 16;
    sample->left.assign ((size_t) total, 0.0f);

    const Role roles[] = { Role::kick, Role::snare, Role::hats };
    std::vector<float> l ((size_t) total), r ((size_t) total);
    for (const auto role : roles)
    {
        auto machine = makeMachine (role);
        machine->prepare (sampleRate);
        MachineControls controls;
        controls.color = role == Role::kick ? 0.35f : 0.5f;
        controls.shape = role == Role::hats ? 0.15f : 0.5f;

        for (int pos = 0; pos < total; pos += 32)
        {
            if (pos % stepLength < 32)
            {
                const int step = pos / stepLength;
                NoteStart n;
                n.note = defaultNote ((int) role);
                n.velocity = 0.0f;
                if (role == Role::hats)
                    n.velocity = step % 2 == 0 ? 0.7f : 0.35f;
                for (const auto& h : hits)
                    if (h.step == step && h.role == role)
                        n.velocity = h.velocity;
                if (n.velocity > 0.0f)
                    machine->noteOn (n, controls);
            }
            const int len = std::min (32, total - pos);
            machine->render (l.data() + pos, r.data() + pos, len, controls);
            for (int i = 0; i < len; ++i)
                sample->left[(size_t) (pos + i)] += l[(size_t) (pos + i)];
        }
    }

    // A little glue, then to -2 dBFS.
    float peak = 0.0f;
    for (auto& x : sample->left)
    {
        x = std::tanh (1.4f * x);
        peak = std::max (peak, std::abs (x));
    }
    if (peak > 0.0f)
        for (auto& x : sample->left)
            x *= 0.79f / peak;

    sample->right = sample->left;
    return sample;
}

//==============================================================================
void Recorder::arm (Source s, int numBars, double sampleRate)
{
    if (getState() != State::idle)
        return;

    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const auto capacity = (std::size_t) (maxSampleSeconds * rate);
    left.assign (capacity, 0.0f);
    right.assign (capacity, 0.0f);
    source = s;
    bars = std::max (0, numBars);
    target = 0;
    written.store (0);
    stopRequested = false;
    state.store ((int) State::armed, std::memory_order_release);
}

void Recorder::cancel() noexcept
{
    int expected = (int) State::armed;
    if (state.compare_exchange_strong (expected, (int) State::idle))
        return;
    if (expected == (int) State::recording)
        stopRequested = true;   // the audio thread finishes it; takeResult() keeps what came
}

bool Recorder::takeResult (SampleData& result)
{
    if (getState() != State::done)
        return false;

    const int n = written.load();
    const bool any = n > 0;
    if (any)
    {
        left.resize ((std::size_t) n);
        right.resize ((std::size_t) n);
        result.left = std::move (left);
        result.right = std::move (right);
        result.sampleRate = rate;
    }
    left = {};
    right = {};
    written.store (0);
    state.store ((int) State::idle, std::memory_order_release);
    return any;
}

double Recorder::getSecondsRecorded() const noexcept
{
    return written.load (std::memory_order_relaxed) / rate;
}

bool Recorder::wants (Source s) const noexcept
{
    const auto st = getState();
    return s == source && (st == State::armed || st == State::recording);
}

void Recorder::capture (const float* l, const float* r, int numSamples, bool clockRunning, double startBeat, double samplesPerBeat) noexcept
{
    if (r == nullptr)
        r = l;

    if (stopRequested.exchange (false))
    {
        state.store ((int) State::done, std::memory_order_release);
        return;
    }

    int offset = 0;
    if (getState() == State::armed)
    {
        // Start on the next bar while a clock runs, else at once.
        if (clockRunning)
        {
            const double bar = std::ceil (startBeat / 4.0 - 1.0e-9) * 4.0;
            offset = (int) std::ceil ((bar - startBeat) * samplesPerBeat - 1.0e-6);
            if (offset >= numSamples)
                return;
            offset = std::max (0, offset);
        }

        const int capacity = (int) left.size();
        target = bars > 0 ? std::min (capacity, (int) std::lround (bars * 4.0 * samplesPerBeat)) : capacity;
        int expected = (int) State::armed;
        if (! state.compare_exchange_strong (expected, (int) State::recording, std::memory_order_acq_rel))
            return;   // cancelled meanwhile
    }

    if (getState() != State::recording || l == nullptr)
        return;

    const int done = written.load (std::memory_order_relaxed);
    const int count = std::min (numSamples - offset, target - done);
    if (count > 0)
    {
        std::copy (l + offset, l + offset + count, left.begin() + done);
        std::copy (r + offset, r + offset + count, right.begin() + done);
        written.store (done + count, std::memory_order_release);
    }
    if (done + std::max (0, count) >= target)
        state.store ((int) State::done, std::memory_order_release);
}

} // namespace oap::groovebox
