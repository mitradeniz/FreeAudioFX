#include "Listen.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace oap::groovebox
{
namespace
{
float coefficient (double seconds, double sampleRate) noexcept
{
    return (float) (1.0 - std::exp (-1.0 / std::max (1.0, seconds * sampleRate)));
}

constexpr float gate = 0.0056f;   // about -45 dBFS

// Krumhansl and Kessler's key profiles.
constexpr float majorProfile[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
constexpr float minorProfile[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };

float correlation (const std::array<float, 12>& chroma, const float* profile, int root) noexcept
{
    float meanC = 0.0f, meanP = 0.0f;
    for (int i = 0; i < 12; ++i)
    {
        meanC += chroma[(std::size_t) i];
        meanP += profile[i];
    }
    meanC /= 12.0f;
    meanP /= 12.0f;
    float num = 0.0f, dc = 0.0f, dp = 0.0f;
    for (int i = 0; i < 12; ++i)
    {
        const float c = chroma[(std::size_t) ((i + root) % 12)] - meanC, p = profile[i] - meanP;
        num += c * p;
        dc += c * c;
        dp += p * p;
    }
    return dc > 0.0f ? num / std::sqrt (dc * dp) : 0.0f;
}
} // namespace

//==============================================================================
void InputAnalyzer::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    fastAttack = coefficient (0.001, fs);
    fastRelease = coefficient (0.015, fs);
    slowAttack = coefficient (0.03, fs);
    slowRelease = coefficient (0.12, fs);
    levelCoef = coefficient (0.03, fs);
    highpassCoef = (float) std::exp (-2.0 * 3.141592653589793 * 100.0 / fs);
    refractory = (int) (0.06 * fs);

    const double half = fs * 0.5;
    window = (int) std::lround (half * 0.043);
    maxLag = (int) std::ceil (half / 55.0);
    minLag = std::max (2, (int) std::floor (half / 1500.0));
    history.assign ((std::size_t) (window + maxLag + 4), 0.0f);
    difference.assign ((std::size_t) (maxLag + 2), 0.0f);
    frame.assign ((std::size_t) (window + maxLag), 0.0f);
    reset();
}

void InputAnalyzer::reset() noexcept
{
    fastEnv = slowEnv = levelEnv = level = 0.0f;
    highpassState = highpassPrev = 0.0f;
    sinceOnset = 1 << 30;
    gateHold = 0;
    playing = false;
    numOnsets = 0;
    hopEnergy = lastHopLog = 0.0;
    hopFill = numHops = 0;
    std::fill (history.begin(), history.end(), 0.0f);
    writePos = decimatePhase = sinceYin = 0;
    decimateSum = 0.0f;
    pitchHz = confidence = 0.0f;
    note = candidate = -1;
    candidateFrames = 0;
    started = false;
    chroma.fill (0.0f);
    keyRoot = 9;
    keyMinor = true;
    keyConfidence = 0.0f;
}

void InputAnalyzer::process (const float* input, int n) noexcept
{
    numOnsets = 0;
    numHops = 0;
    started = false;
    const int size = (int) history.size();
    const int hold = (int) (0.15 * fs);

    for (int i = 0; i < n; ++i)
    {
        const float x = input != nullptr ? input[i] : 0.0f;

        // Onsets: a fast envelope jumping well above a slow one (above the gate), on the input above 100 Hz.
        const float hp = highpassCoef * (highpassState + x - highpassPrev);
        highpassPrev = x;
        highpassState = hp;
        const float a = std::abs (hp);
        fastEnv += (a - fastEnv) * (a > fastEnv ? fastAttack : fastRelease);
        slowEnv += (a - slowEnv) * (a > slowEnv ? slowAttack : slowRelease);
        levelEnv += (x * x - levelEnv) * levelCoef;
        if (sinceOnset < (1 << 30))
            ++sinceOnset;
        if (fastEnv > gate && fastEnv > 2.0f * slowEnv + 0.001f && sinceOnset > refractory)
        {
            if (numOnsets < maxOnsetsPerBlock)
                onsets[(std::size_t) numOnsets++] = i;
            sinceOnset = 0;
            candidateFrames = 0;   // a new note: its pitch is confirmed afresh
            note = -1;
        }
        gateHold = fastEnv > gate ? hold : std::max (0, gateHold - 1);
        playing = gateHold > 0;

        // Onset strength per hop, for the tempo.
        hopEnergy += (double) x * x;
        if (++hopFill == hopSize)
        {
            const double e = std::log1p (1000.0 * hopEnergy / hopSize);
            if (numHops < (int) hopStrengths.size())
                hopStrengths[(std::size_t) numHops++] = (float) std::max (0.0, e - lastHopLog);
            lastHopLog = e;
            hopFill = 0;
            hopEnergy = 0.0;
        }

        // Pitch: half rate, YIN every 256 of those samples while something plays.
        decimateSum += x;
        if (++decimatePhase == 2)
        {
            history[(std::size_t) writePos] = decimateSum * 0.5f;
            writePos = (writePos + 1) % size;
            decimatePhase = 0;
            decimateSum = 0.0f;
            if (++sinceYin >= 256)
            {
                sinceYin = 0;
                if (playing)
                {
                    runYin();
                }
                else
                {
                    note = candidate = -1;
                    candidateFrames = 0;
                    confidence = 0.0f;
                }
            }
        }
    }

    const float db = 10.0f * std::log10 (levelEnv + 1.0e-12f);
    level = std::clamp ((db + 60.0f) / 60.0f, 0.0f, 1.0f);
}

void InputAnalyzer::runYin() noexcept
{
    const int size = (int) history.size();
    const int total = window + maxLag;
    for (int j = 0; j < total; ++j)
        frame[(std::size_t) j] = history[(std::size_t) ((writePos - total + j + 2 * size) % size)];
    const float* f = frame.data();

    // Difference function, then its cumulative mean normalised form.
    difference[0] = 1.0f;
    double running = 0.0;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        float d = 0.0f;
        for (int j = 0; j < window; ++j)
        {
            const float diff = f[j] - f[j + tau];
            d += diff * diff;
        }
        running += d;
        difference[(std::size_t) tau] = running > 0.0 ? (float) (d * tau / running) : 1.0f;
    }

    int best = -1;
    for (int tau = minLag; tau < maxLag; ++tau)
        if (difference[(std::size_t) tau] < 0.15f)
        {
            while (tau + 1 < maxLag && difference[(std::size_t) tau + 1] < difference[(std::size_t) tau])
                ++tau;
            best = tau;
            break;
        }

    if (best < 0)
    {
        confidence = 0.0f;
        candidateFrames = 0;
        return;
    }

    const float d0 = difference[(std::size_t) best - 1], d1 = difference[(std::size_t) best], d2 = difference[(std::size_t) best + 1];
    const float denom = d0 - 2.0f * d1 + d2;
    const float shift = std::abs (denom) > 1.0e-9f ? 0.5f * (d0 - d2) / denom : 0.0f;
    pitchHz = (float) (fs * 0.5 / ((double) best + shift));
    confidence = std::clamp (1.0f - d1, 0.0f, 1.0f);

    const int heard = (int) std::lround (69.0 + 12.0 * std::log2 (pitchHz / 440.0));
    if (heard == candidate)
        ++candidateFrames;
    else
    {
        candidate = heard;
        candidateFrames = 1;
    }
    if (candidateFrames == 2 && heard != note)
    {
        note = heard;
        started = true;
    }

    // Pitch classes, fading over about ten seconds, then the key now and then.
    const float fade = (float) std::exp (-(512.0 / fs) / 10.0);
    for (auto& c : chroma)
        c *= fade;
    if (note >= 0)
        chroma[(std::size_t) (note % 12)] += confidence * std::max (0.1f, level);
    updateKey();
}

void InputAnalyzer::updateKey() noexcept
{
    const float total = std::accumulate (chroma.begin(), chroma.end(), 0.0f);
    float best = -2.0f, second = -2.0f;
    int bestRoot = keyRoot;
    bool bestMinor = keyMinor;
    for (int root = 0; root < 12; ++root)
        for (const bool minor : { false, true })
        {
            const float r = correlation (chroma, minor ? minorProfile : majorProfile, root);
            if (r > best)
            {
                second = best;
                best = r;
                bestRoot = root;
                bestMinor = minor;
            }
            else if (r > second)
            {
                second = r;
            }
        }
    keyRoot = bestRoot;
    keyMinor = bestMinor;
    keyConfidence = total > 1.0f ? std::clamp ((best - 0.45f) / 0.35f, 0.0f, 1.0f) : 0.0f;
}

//==============================================================================
void TempoTracker::prepare (double sampleRate)
{
    hopSeconds = InputAnalyzer::hopSize / (sampleRate > 0.0 ? sampleRate : 48000.0);
    strengths.assign ((std::size_t) std::lround (6.0 / hopSeconds), 0.0f);
    scores.assign ((std::size_t) std::ceil (60.0 / (70.0 * hopSeconds)) + 3, 0.0);
    reset();
}

void TempoTracker::reset() noexcept
{
    std::fill (strengths.begin(), strengths.end(), 0.0f);
    position = filled = sinceEstimate = agreeing = 0;
    bpm = candidate = 0.0;
    confidence = 0.0f;
}

void TempoTracker::add (float strength) noexcept
{
    if (strengths.empty())
        return;
    strengths[(std::size_t) position] = strength;
    position = (position + 1) % (int) strengths.size();
    filled = std::min (filled + 1, (int) strengths.size());
    if (++sinceEstimate >= 64 && filled >= (int) strengths.size() / 2)
    {
        sinceEstimate = 0;
        estimate();
    }
}

void TempoTracker::estimate() noexcept
{
    const int size = (int) strengths.size();
    const int lagMin = (int) std::floor (60.0 / (180.0 * hopSeconds));
    const int lagMax = (int) std::ceil (60.0 / (70.0 * hopSeconds));
    const int span = filled - 2 * lagMax - 2;
    if (span < lagMax)
        return;

    const auto at = [&] (int i) { return strengths[(std::size_t) ((position - filled + i + 2 * size) % size)]; };   // oldest first
    const auto r = [&] (int lag)
    {
        double sum = 0.0;
        for (int i = 0; i < span; ++i)
            sum += (double) at (i) * at (i + lag);
        return sum;
    };

    double energy = r (0), bestScore = 0.0;
    int best = -1;
    for (int lag = lagMin - 1; lag <= lagMax + 1; ++lag)
    {
        scores[(std::size_t) lag] = r (lag) + 0.5 * r (2 * lag);
        if (lag >= lagMin && lag <= lagMax && scores[(std::size_t) lag] > bestScore)
        {
            bestScore = scores[(std::size_t) lag];
            best = lag;
        }
    }
    if (best < 0 || energy <= 0.0)
    {
        confidence = 0.0f;
        return;
    }

    // Notes on every beat score as well at twice the period: take the faster tempo then.
    for (int half = best / 2 - 1; half <= best / 2 + 1; ++half)
        if (half >= lagMin && scores[(std::size_t) half] >= 0.9 * bestScore)
        {
            best = half;
            bestScore = scores[(std::size_t) half];
            for (int k = half - 1; k <= half + 1; ++k)
                if (k >= lagMin && scores[(std::size_t) k] > bestScore)
                {
                    best = k;
                    bestScore = scores[(std::size_t) k];
                }
            break;
        }

    const double s0 = scores[(std::size_t) best - 1], s1 = scores[(std::size_t) best], s2 = scores[(std::size_t) best + 1];
    const double denom = s0 - 2.0 * s1 + s2;
    const double lag = best + (std::abs (denom) > 1.0e-12 ? 0.5 * (s0 - s2) / denom : 0.0);
    const double estimateBpm = 60.0 / (lag * hopSeconds);
    confidence = (float) std::clamp (bestScore / (1.5 * energy), 0.0, 1.0);

    // Follow small changes at once; take a new tempo when two estimates agree on it.
    if (bpm > 0.0 && std::abs (estimateBpm - bpm) < 0.04 * bpm)
    {
        bpm += (estimateBpm - bpm) * 0.5;
        agreeing = 0;
    }
    else if (candidate > 0.0 && std::abs (estimateBpm - candidate) < 0.04 * candidate)
    {
        if (++agreeing >= 1)
        {
            bpm = estimateBpm;
            agreeing = 0;
        }
    }
    else
    {
        candidate = estimateBpm;
        agreeing = 0;
        if (bpm <= 0.0)
            bpm = 0.0;
    }
}

} // namespace oap::groovebox
