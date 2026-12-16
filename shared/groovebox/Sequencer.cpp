#include "Sequencer.h"

#include <algorithm>
#include <cmath>

namespace oap::groovebox
{
namespace
{
constexpr double kJoinTolerance = 1.0e-6;   // quarter notes: blocks closer than this are one timeline
constexpr int kLatestSteps = 5;             // swing + micro timing + retrigs can push a hit this far

/** Whether a step with this probability plays on this pass (same answer every time). */
bool chance (int pattern, int channel, std::int64_t n, int probability) noexcept
{
    if (probability >= 100) return true;
    if (probability <= 0)   return false;

    auto x = ((std::uint64_t) (std::uint32_t) pattern << 40) ^ ((std::uint64_t) (std::uint32_t) channel << 32)
           ^ (std::uint64_t) n ^ 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    x ^= x >> 31;
    return (int) (x % 100u) < probability;
}

/** Where a step falls, in steps from the pattern's start: swing on odd steps, then micro timing. */
double stepPosition (std::int64_t n, const Step& s, double swingDelay) noexcept
{
    const double p = (double) n + ((n & 1) != 0 ? swingDelay : 0.0) + s.micro / (double) ticksPerStep;
    return std::max (0.0, p);
}
} // namespace

//==============================================================================
Sequencer::Sequencer()
{
    for (auto& s : trackSteps)
        s.store (-1);
}

void Sequencer::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    hasLast = false;
    numOffs = 0;
}

double Sequencer::stepsAt (const Bank& bank, int channel, double beat) const noexcept
{
    const auto& track = bank.patterns[(size_t) std::clamp (playing, 0, numPatterns - 1)].tracks[(size_t) std::clamp (channel, 0, maxChannels - 1)];
    return (beat - patternStart) / (0.25 / speedFactor (track.speed));
}

int Sequencer::getTrackStep (int channel) const noexcept
{
    return channel >= 0 && channel < maxChannels ? trackSteps[(size_t) channel].load (std::memory_order_relaxed) : -1;
}

std::int64_t Sequencer::Block::sampleOf (double beat) const noexcept
{
    return originSample + (std::int64_t) std::floor ((beat - originBeat) * samplesPerBeat + 0.5);
}

void Sequencer::Block::add (const SeqEvent& e) noexcept
{
    if (count < maxEvents)
        events[count++] = e;
}

void Sequencer::addOff (int channel, int note, double beat, std::uint32_t id) noexcept
{
    if (numOffs < (int) offs.size())
        offs[(size_t) numOffs++] = { channel, note, beat, id };
}

void Sequencer::endNotes (std::int64_t toSample, Block& block) noexcept
{
    for (int i = 0; i < numOffs;)
    {
        const auto sample = block.sampleOf (offs[(size_t) i].beat);
        if (sample < toSample)
        {
            SeqEvent e;
            e.on = false;
            e.channel = offs[(size_t) i].channel;
            e.note = offs[(size_t) i].note;
            e.id = offs[(size_t) i].id;
            e.velocity = 0.0f;
            e.sampleOffset = (int) std::max<std::int64_t> (0, sample - block.firstSample);
            block.add (e);
            offs[(size_t) i] = offs[(size_t) --numOffs];
        }
        else
        {
            ++i;
        }
    }
}

void Sequencer::endAllNotes (Block& block) noexcept
{
    for (int i = 0; i < numOffs; ++i)
    {
        SeqEvent e;
        e.on = false;
        e.channel = offs[(size_t) i].channel;
        e.note = offs[(size_t) i].note;
        e.id = offs[(size_t) i].id;
        e.velocity = 0.0f;
        e.sampleOffset = 0;
        block.add (e);
    }
    numOffs = 0;
}

//==============================================================================
void Sequencer::playRange (const Pattern& p, int patternIndex, double from, double to,
                           std::int64_t fromSample, std::int64_t toSample, Block& block) noexcept
{
    if (toSample <= fromSample)
        return;

    const double swingDelay = std::clamp ((int) p.swing, 50, 75) / 50.0 - 1.0; // 0 .. 0.5 step

    for (int c = 0; c < maxChannels; ++c)
    {
        const auto& track = p.tracks[(size_t) c];
        const int length = std::clamp ((int) track.length, 1, maxSteps);
        const double dur = 0.25 / speedFactor (track.speed); // quarter notes per step

        const auto first = std::max<std::int64_t> (0, (std::int64_t) std::floor ((from - patternStart) / dur) - kLatestSteps);
        const auto last = (std::int64_t) std::ceil ((to - patternStart) / dur) + 1;

        for (auto n = first; n <= last; ++n)
        {
            const auto& s = track.steps[(size_t) (n % length)];
            if (! s.hasTrig())
                continue;

            const double base = stepPosition (n, s, swingDelay);
            if (block.sampleOf (patternStart + base * dur) >= toSample)
                continue;

            const double rate = retrigInterval (s.retrigRate);
            if (block.sampleOf (patternStart + (base + s.retrigs * rate) * dur) < fromSample)
                continue;

            if (! conditionPasses (s.condition, n / length, fillNow) || ! chance (patternIndex, c, n, s.probability))
                continue;

            for (int h = 0; h <= (int) s.retrigs; ++h)
            {
                const double hitSteps = base + h * rate;
                const double t = patternStart + hitSteps * dur;
                const auto sample = block.sampleOf (t);
                if (sample < fromSample || sample >= toSample)
                    continue;

                SeqEvent e;
                e.sampleOffset = (int) (sample - block.firstSample);
                e.channel = c;
                e.note = s.note;
                e.velocity = s.velocity / 127.0f;
                e.accent = s.hasAccent();
                e.slide = s.hasSlide() && h == (int) s.retrigs;
                e.locks = s.locks;
                e.id = nextId++;
                if (nextId == 0)
                    nextId = 1; // 0 means "a MIDI note" to the engine
                block.add (e);

                double gate = s.length / (double) ticksPerStep;
                if (s.retrigs > 0 && h < (int) s.retrigs)
                    gate = std::min (gate, rate * 0.75);

                if (e.slide)
                {
                    // Tie into the next trig of this track, so the sound glides instead of starting again.
                    for (int k = 1; k <= length; ++k)
                    {
                        const auto& next = track.steps[(size_t) ((n + k) % length)];
                        if (next.hasTrig())
                        {
                            gate = std::max (gate, stepPosition (n + k, next, swingDelay) - hitSteps + 0.1);
                            break;
                        }
                    }
                }

                addOff (c, s.note, t + gate * dur, e.id);
            }
        }
    }
}

int Sequencer::process (const Bank& bank, int requestedPattern, bool running, double startBeat, double bpm,
                        int numSamples, SeqEvent* events, int maxEvents, bool fill) noexcept
{
    fillNow = fill;
    requestedPattern = std::clamp (requestedPattern, 0, numPatterns - 1);

    Block block;
    block.events = events;
    block.maxEvents = maxEvents;
    block.numSamples = std::max (1, numSamples);
    block.samplesPerBeat = sampleRate * 60.0 / std::clamp (bpm, 20.0, 999.0);

    if (! running || numSamples <= 0)
    {
        endAllNotes (block);
        hasLast = false;
        playing = requestedPattern;
        queued = -1;
        playingNow.store (playing, std::memory_order_relaxed);
        queuedNow.store (-1, std::memory_order_relaxed);
        for (auto& s : trackSteps)
            s.store (-1, std::memory_order_relaxed);
        return block.count;
    }

    // Join this block to the last one, or start afresh after a jump.
    double start = startBeat;
    if (hasLast && std::abs (start - lastEnd) < kJoinTolerance)
    {
        start = lastEnd;
        if (std::abs (bpm - lastBpm) > 1.0e-9)
        {
            originBeat = start;      // a new tempo: the timeline's rule starts again here
            originSample = nextSample;
        }
    }
    else
    {
        endAllNotes (block);
        playing = requestedPattern;
        const double change = bank.patterns[(size_t) playing].changeBeats();
        patternStart = std::floor (start / change) * change;
        originBeat = start;
        originSample = nextSample = 0;
    }
    lastBpm = bpm;

    block.originBeat = originBeat;
    block.originSample = originSample;
    block.firstSample = nextSample;
    const auto endSample = nextSample + numSamples;
    const double end = start + numSamples / block.samplesPerBeat;
    queued = requestedPattern != playing ? requestedPattern : -1;

    double from = start;
    std::int64_t fromSample = nextSample;
    for (;;)
    {
        const auto& pattern = bank.patterns[(size_t) playing];
        double to = end;
        std::int64_t toSample = endSample;
        bool change = false;

        if (queued >= 0)
        {
            const double length = pattern.changeBeats();
            const double boundary = patternStart + std::ceil ((from - patternStart) / length - 1.0e-9) * length;
            const auto boundarySample = std::max (fromSample, block.sampleOf (boundary));
            if (boundarySample < endSample)
            {
                to = std::max (from, boundary);
                toSample = boundarySample;
                change = true;
            }
        }

        playRange (pattern, playing, from, to, fromSample, toSample, block);
        endNotes (toSample, block);

        if (! change)
            break;

        playing = queued;
        queued = -1;
        patternStart = to;
        from = to;
        fromSample = toSample;
    }

    lastEnd = end;
    nextSample = endSample;
    hasLast = true;

    // Events in time order; on the same sample a note ends before the next starts,
    // then by channel, so the order never depends on the block size.
    // (Insertion sort: allocates nothing, and the events come nearly sorted.)
    const auto before = [] (const SeqEvent& a, const SeqEvent& b)
    {
        if (a.sampleOffset != b.sampleOffset) return a.sampleOffset < b.sampleOffset;
        if (a.on != b.on)                     return ! a.on;
        if (a.channel != b.channel)           return a.channel < b.channel;
        return a.id < b.id;
    };
    for (int i = 1; i < block.count; ++i)
    {
        const SeqEvent e = events[i];
        int j = i;
        for (; j > 0 && before (e, events[j - 1]); --j)
            events[j] = events[j - 1];
        events[j] = e;
    }

    // Where each track is now (for the display).
    const auto& pattern = bank.patterns[(size_t) playing];
    for (int c = 0; c < maxChannels; ++c)
    {
        const auto& track = pattern.tracks[(size_t) c];
        const double dur = 0.25 / speedFactor (track.speed);
        const auto n = (std::int64_t) std::floor ((end - patternStart) / dur - 1.0e-9);
        trackSteps[(size_t) c].store (n >= 0 ? (int) (n % std::max (1, (int) track.length)) : -1, std::memory_order_relaxed);
    }
    playingNow.store (playing, std::memory_order_relaxed);
    queuedNow.store (queued, std::memory_order_relaxed);

    return block.count;
}

} // namespace oap::groovebox
