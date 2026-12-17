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
    for (auto& p : channelPatterns)
        p.store (0);
    for (auto& q : channelQueued)
        q.store (clipNone);
}

void Sequencer::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    hasLast = false;
    numOffs = 0;
}

bool Sequencer::sourceOf (int channel, int& pattern, double& origin) const noexcept
{
    const auto& s = arranging ? arranged[(size_t) channel] : sources[(size_t) channel];
    if (s.source == clipFollow)
    {
        pattern = playing;
        origin = patternStart;
        return true;
    }
    if (s.source < 0)
        return false;
    pattern = std::clamp (s.source, 0, numPatterns - 1);
    origin = s.origin;
    return true;
}

int Sequencer::patternOf (int channel) const noexcept
{
    int pattern = playing;
    double origin = 0.0;
    sourceOf (std::clamp (channel, 0, maxChannels - 1), pattern, origin);
    return pattern;
}

double Sequencer::stepsAt (const Bank& bank, int channel, double beat) const noexcept
{
    channel = std::clamp (channel, 0, maxChannels - 1);
    int pattern = playing;
    double origin = patternStart;
    if (! sourceOf (channel, pattern, origin))
    {
        pattern = playing;
        origin = patternStart;
    }
    const auto& track = bank.patterns[(size_t) std::clamp (pattern, 0, numPatterns - 1)].tracks[(size_t) channel];
    return (beat - origin) / (0.25 / speedFactor (track.speed));
}

int Sequencer::getTrackStep (int channel) const noexcept
{
    return channel >= 0 && channel < maxChannels ? trackSteps[(size_t) channel].load (std::memory_order_relaxed) : -1;
}

int Sequencer::getChannelPattern (int channel) const noexcept
{
    return channel >= 0 && channel < maxChannels ? channelPatterns[(size_t) channel].load (std::memory_order_relaxed) : -1;
}

int Sequencer::getChannelQueued (int channel) const noexcept
{
    return channel >= 0 && channel < maxChannels ? channelQueued[(size_t) channel].load (std::memory_order_relaxed) : clipNone;
}

int Sequencer::arrangeBarAt (const Bank& bank, double beat, double* barBeat) const noexcept
{
    // Bars since the anchor, from the anchor's bar; past the end, round again from the marker.
    const auto& a = bank.arrangement;
    const int length = std::min ((int) a.length, maxArrangeBars);
    if (length <= 0)
        return -1;
    const auto k = std::max<std::int64_t> (0, (std::int64_t) std::floor ((beat - arrangeAnchorBeat) / 4.0 + 1.0e-9));
    if (barBeat != nullptr)
        *barBeat = arrangeAnchorBeat + 4.0 * (double) k;
    const auto p = (std::int64_t) std::clamp (arrangeAnchorBar, 0, length - 1) + k;
    if (p < length)
        return (int) p;
    const int loopStart = a.startBar();
    return loopStart + (int) ((p - length) % (length - loopStart));
}

void Sequencer::arrangeAt (const Bank& bank, double beat) noexcept
{
    const auto& a = bank.arrangement;
    double barBeat = 0.0;
    const int bar = arrangeBarAt (bank, beat, &barBeat);
    for (int c = 0; c < maxChannels; ++c)
    {
        auto& s = arranged[(size_t) c];
        s = { clipStop, 0.0, 0 };
        if (bar < 0)
            continue;
        if (const int pattern = a.at (c, bar); pattern >= 0)
            s = { pattern, barBeat - 4.0 * (bar - a.runStart (c, bar)), 0 };
    }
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
void Sequencer::playRange (const Bank& bank, double from, double to, std::int64_t fromSample, std::int64_t toSample, Block& block) noexcept
{
    if (toSample <= fromSample)
        return;

    for (int c = 0; c < maxChannels; ++c)
    {
        int pattern = playing;
        double origin = patternStart;
        if (sourceOf (c, pattern, origin))
            playTrack (bank.patterns[(size_t) pattern], pattern, c, origin, from, to, fromSample, toSample, block);
    }
}

void Sequencer::playTrack (const Pattern& p, int patternIndex, int c, double origin, double from, double to,
                           std::int64_t fromSample, std::int64_t toSample, Block& block) noexcept
{
    const double swingDelay = std::clamp ((int) p.swing, 50, 75) / 50.0 - 1.0; // 0 .. 0.5 step

    {
        const auto& track = p.tracks[(size_t) c];
        const int length = std::clamp ((int) track.length, 1, maxSteps);
        const double dur = 0.25 / speedFactor (track.speed); // quarter notes per step

        const auto first = std::max<std::int64_t> (0, (std::int64_t) std::floor ((from - origin) / dur) - kLatestSteps);
        const auto last = (std::int64_t) std::ceil ((to - origin) / dur) + 1;

        for (auto n = first; n <= last; ++n)
        {
            const auto& s = track.steps[(size_t) (n % length)];
            if (! s.hasTrig())
                continue;

            const double base = stepPosition (n, s, swingDelay);
            if (block.sampleOf (origin + base * dur) >= toSample)
                continue;

            const double rate = retrigInterval (s.retrigRate);
            if (block.sampleOf (origin + (base + s.retrigs * rate) * dur) < fromSample)
                continue;

            if (! conditionPasses (s.condition, n / length, fillNow) || ! chance (patternIndex, c, n, s.probability))
                continue;

            for (int h = 0; h <= (int) s.retrigs; ++h)
            {
                const double hitSteps = base + h * rate;
                const double t = origin + hitSteps * dur;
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
                        int numSamples, SeqEvent* events, int maxEvents, bool fill, const ClipRequests* clips, bool arrange,
                        std::uint32_t arrangeJump) noexcept
{
    static const ClipRequests following {};
    const auto& requests = clips != nullptr ? *clips : following;
    const auto take = [this, &requests] (double origin)   // the launches asked for, from `origin`
    {
        for (int c = 0; c < maxChannels; ++c)
            if (differs (sources[(size_t) c], requests[(size_t) c]))
                sources[(size_t) c] = { requests[(size_t) c].source, origin, requests[(size_t) c].serial };
    };
    const auto pending = [this, &requests]
    {
        for (int c = 0; c < maxChannels; ++c)
            if (differs (sources[(size_t) c], requests[(size_t) c]))
                return true;
        return false;
    };

    fillNow = fill;
    arrange = arrange && bank.arrangement.length > 0;   // (an empty arrangement leaves the channels to the pattern)
    arranging = arrange;
    const bool jumpAsked = (arrangeJump >> 8) != arrangeJumpSeen;
    const int jumpBar = (int) (arrangeJump & 0x7f);
    const auto anchor = [this, &bank] (double beat, int bar)   // the arrangement's bar `bar` starts on the bar line at `beat`
    {
        arrangeAnchorBeat = std::floor (beat / 4.0 + 1.0e-9) * 4.0;
        arrangeAnchorBar = std::clamp (bar, 0, std::max (0, (int) bank.arrangement.length - 1));
    };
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
        take (0.0);
        arrangeJumpSeen = arrangeJump >> 8;   // standing still, the marker is where it will start
        anchor (startBeat, bank.arrangement.startBar());
        wasArranging = false;
        if (arrange)
            arrangeAt (bank, startBeat);
        arrangePosition.store (arrange ? (double) bank.arrangement.startBar() : -1.0, std::memory_order_relaxed);
        playingNow.store (playing, std::memory_order_relaxed);
        queuedNow.store (-1, std::memory_order_relaxed);
        for (int c = 0; c < maxChannels; ++c)
        {
            int pattern = -1;
            double origin = 0.0;
            trackSteps[(size_t) c].store (-1, std::memory_order_relaxed);
            channelPatterns[(size_t) c].store (sourceOf (c, pattern, origin) ? pattern : -1, std::memory_order_relaxed);
            channelQueued[(size_t) c].store (clipNone, std::memory_order_relaxed);
        }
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
        take (patternStart);
        for (auto& s : sources)   // clips start again with the pattern
            s.origin = patternStart;
        anchor (start, bank.arrangement.startBar());   // the arrangement starts at its marker
        arrangeJumpSeen = arrangeJump >> 8;
    }
    lastBpm = bpm;
    if (arrange && ! wasArranging)
        anchor (start, bank.arrangement.startBar());
    if (! arrange)
        arrangeJumpSeen = arrangeJump >> 8;
    wasArranging = arrange;

    block.originBeat = originBeat;
    block.originSample = originSample;
    block.firstSample = nextSample;
    const auto endSample = nextSample + numSamples;
    const double end = start + numSamples / block.samplesPerBeat;
    queued = requestedPattern != playing ? requestedPattern : -1;

    // In pieces: up to the next pattern change or launch (on the change length), or the next bar while
    // the arrangement plays.
    double from = start;
    std::int64_t fromSample = nextSample;
    for (;;)
    {
        if (arrange)
            arrangeAt (bank, from);

        const auto& pattern = bank.patterns[(size_t) playing];
        double to = end;
        std::int64_t toSample = endSample;
        bool change = false;

        if (arrange)
        {
            const double bar = (std::floor (from / 4.0 + 1.0e-9) + 1.0) * 4.0;
            const auto barSample = std::max (fromSample, block.sampleOf (bar));
            if (barSample < endSample)
            {
                to = bar;
                toSample = barSample;
                change = true;
            }
        }
        else if (queued >= 0 || pending())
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

        playRange (bank, from, to, fromSample, toSample, block);
        endNotes (toSample, block);

        if (! change)
            break;

        if (queued >= 0)
        {
            playing = queued;
            queued = -1;
            patternStart = to;
        }
        if (! arrange)
            take (to);
        else if (jumpAsked && arrangeJumpSeen != (arrangeJump >> 8))
        {
            anchor (to, jumpBar);   // a jump: from this bar line on
            arrangeJumpSeen = arrangeJump >> 8;
        }
        from = to;
        fromSample = toSample;
    }
    if (arrange)
    {
        double barBeat = 0.0;
        const int bar = arrangeBarAt (bank, end, &barBeat);
        arrangePosition.store (bar < 0 ? -1.0 : bar + std::clamp ((end - barBeat) / 4.0, 0.0, 0.999), std::memory_order_relaxed);
    }
    else
    {
        arrangePosition.store (-1.0, std::memory_order_relaxed);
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

    // Where each track is now, and what comes next (for the display).
    for (int c = 0; c < maxChannels; ++c)
    {
        int pattern = -1;
        double origin = 0.0;
        if (sourceOf (c, pattern, origin))
        {
            const auto& track = bank.patterns[(size_t) pattern].tracks[(size_t) c];
            const double dur = 0.25 / speedFactor (track.speed);
            const auto n = (std::int64_t) std::floor ((end - origin) / dur - 1.0e-9);
            trackSteps[(size_t) c].store (n >= 0 ? (int) (n % std::max (1, (int) track.length)) : -1, std::memory_order_relaxed);
            channelPatterns[(size_t) c].store (pattern, std::memory_order_relaxed);
        }
        else
        {
            trackSteps[(size_t) c].store (-1, std::memory_order_relaxed);
            channelPatterns[(size_t) c].store (-1, std::memory_order_relaxed);
        }

        int next = clipNone;
        const auto& request = requests[(size_t) c];
        if (! arrange && differs (sources[(size_t) c], request))
            next = request.source == clipFollow ? (queued >= 0 ? queued : playing) : request.source;
        else if (! arrange && sources[(size_t) c].source == clipFollow && queued >= 0)
            next = queued;
        channelQueued[(size_t) c].store (next, std::memory_order_relaxed);
    }
    playingNow.store (playing, std::memory_order_relaxed);
    queuedNow.store (queued, std::memory_order_relaxed);

    return block.count;
}

} // namespace oap::groovebox
