#include "Visuals.h"

#include <algorithm>
#include <cmath>

namespace oap::groovebox
{
namespace
{
constexpr float kTwoPi = 6.28318530717958647692f;

float clamp01 (float v) noexcept { return std::min (1.0f, std::max (0.0f, v)); }

/** A level as the eye takes it: -42 dB and below is dark, -6 dB and above is full. */
float perceive (float v) noexcept
{
    if (v <= 1.0e-5f)
        return 0.0f;
    return clamp01 ((20.0f * std::log10 (v) + 42.0f) / 36.0f);
}

void follow (float& envelope, float x, float attack, float release) noexcept
{
    const float a = std::abs (x);
    envelope += (a - envelope) * (a > envelope ? attack : release);
}

float flushTiny (float v) noexcept { return v < 1.0e-9f ? 0.0f : v; }

LedScene::Pixel hsv (float hue, float saturation, float value) noexcept
{
    hue -= std::floor (hue);
    const float h = hue * 6.0f;
    const int sector = (int) h % 6;
    const float f = h - std::floor (h);
    const float p = value * (1.0f - saturation), q = value * (1.0f - saturation * f), t = value * (1.0f - saturation * (1.0f - f));
    switch (sector)
    {
        case 0:  return { value, t, p };
        case 1:  return { q, value, p };
        case 2:  return { p, value, t };
        case 3:  return { p, q, value };
        case 4:  return { t, p, value };
        default: return { value, p, q };
    }
}
} // namespace

//==============================================================================
void SoundFeed::prepare (double sampleRate) noexcept
{
    const auto pole = [sampleRate] (double hz) { return (float) (1.0 - std::exp (-2.0 * 3.141592653589793 * hz / sampleRate)); };
    const auto lag = [sampleRate] (double seconds) { return (float) (1.0 - std::exp (-1.0 / (seconds * sampleRate))); };
    lowCoef = pole (150.0);
    highCoef = pole (2500.0);
    attack = lag (0.003);
    release = lag (0.15);
    hitFast = lag (0.004);
    hitSlow = lag (0.25);
    minGap = (int) (0.06 * sampleRate);
    decimation = std::max (1, (int) std::lround (sampleRate / 1600.0));
    reset();
}

void SoundFeed::reset() noexcept
{
    lowA = lowB = highA = highB = midA = midB = midC = midD = 0.0f;
    envLow = envMid = envHigh = envAll = 0.0f;
    fastLow = slowLow = fastHigh = slowHigh = 0.0f;
    lowArmed = highArmed = true;
    lowGap = highGap = 0;
    lowHits = highHits = 0;
    counter = position = 0;
    for (auto& r : ring)
        r.store (0.0f, std::memory_order_relaxed);
    written.store (0, std::memory_order_release);
    lowOut.store (0.0f, std::memory_order_relaxed);
    midOut.store (0.0f, std::memory_order_relaxed);
    highOut.store (0.0f, std::memory_order_relaxed);
    levelOut.store (0.0f, std::memory_order_relaxed);
}

void SoundFeed::process (const float* left, const float* right, int n) noexcept
{
    if (left == nullptr && right == nullptr)
        return;

    for (int i = 0; i < n; ++i)
    {
        const float x = left != nullptr && right != nullptr ? 0.5f * (left[i] + right[i]) : left != nullptr ? left[i] : right[i];
        lowA += lowCoef * (x - lowA);
        lowB += lowCoef * (lowA - lowB);
        highA += highCoef * (x - highA);
        const float high1 = x - highA;
        highB += highCoef * (high1 - highB);
        midA += highCoef * (x - midA);
        midB += highCoef * (midA - midB);
        midC += lowCoef * (midB - midC);
        const float mid1 = midB - midC;
        midD += lowCoef * (mid1 - midD);
        follow (envLow, lowB, attack, release);
        follow (envMid, mid1 - midD, attack, release);
        follow (envHigh, high1 - highB, attack, release);
        follow (envAll, x, attack, release);

        // Hits: a fast envelope jumping well above a slow one (kicks and bass notes in the lows, hats in the highs).
        const auto detect = [this] (float v, float& fast, float& slow, bool& armed, int& gap, std::uint32_t& hits)
        {
            const float a = std::abs (v);
            fast += (a - fast) * (a > fast ? hitFast : hitFast * 0.25f);
            slow += (a - slow) * hitSlow;
            if (gap > 0)
                --gap;
            if (armed && gap == 0 && fast > 1.8f * slow + 0.01f)
            {
                ++hits;
                armed = false;
                gap = minGap;
            }
            else if (! armed && fast < 1.2f * slow)
            {
                armed = true;
            }
        };
        detect (lowB, fastLow, slowLow, lowArmed, lowGap, lowHits);
        detect (high1 - highB, fastHigh, slowHigh, highArmed, highGap, highHits);

        if (++counter >= decimation)
        {
            counter = 0;
            ring[(size_t) position].store (x, std::memory_order_relaxed);
            position = (position + 1) % ringSize;
            written.store (position, std::memory_order_release);
        }
    }

    for (float* state : { &lowA, &lowB, &highA, &highB, &midA, &midB, &midC, &midD })
        if (std::abs (*state) < 1.0e-9f)
            *state = 0.0f;
    envLow = flushTiny (envLow);
    envMid = flushTiny (envMid);
    envHigh = flushTiny (envHigh);
    envAll = flushTiny (envAll);
    fastLow = flushTiny (fastLow);
    slowLow = flushTiny (slowLow);
    fastHigh = flushTiny (fastHigh);
    slowHigh = flushTiny (slowHigh);
    lowHitsOut.store (lowHits, std::memory_order_relaxed);
    highHitsOut.store (highHits, std::memory_order_relaxed);
    lowOut.store (envLow, std::memory_order_relaxed);
    midOut.store (envMid, std::memory_order_relaxed);
    highOut.store (envHigh, std::memory_order_relaxed);
    levelOut.store (envAll, std::memory_order_relaxed);
}

SoundFeed::Picture SoundFeed::read() const noexcept
{
    Picture p;
    p.low = lowOut.load (std::memory_order_relaxed);
    p.mid = midOut.load (std::memory_order_relaxed);
    p.high = highOut.load (std::memory_order_relaxed);
    p.level = levelOut.load (std::memory_order_relaxed);
    p.lowHits = lowHitsOut.load (std::memory_order_relaxed);
    p.highHits = highHitsOut.load (std::memory_order_relaxed);
    const int end = written.load (std::memory_order_acquire);
    for (int k = 0; k < waveSize; ++k)
        p.wave[(size_t) k] = ring[(size_t) ((end - waveSize + k + ringSize) % ringSize)].load (std::memory_order_relaxed);
    return p;
}


//==============================================================================
const char* LedScene::modeName (int m) noexcept
{
    static constexpr const char* names[numModes] = { "AUTO", "FACES", "KALEIDOSCOPE", "WAVES", "SUN", "TUNNEL", "OFF" };
    return names[std::clamp (m, 0, numModes - 1)];
}

void LedScene::setMode (int m) noexcept
{
    mode = std::clamp (m, 0, numModes - 1);
}

float LedScene::random01() noexcept
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (float) (seed & 0xffffff) / 16777216.0f;
}

float LedScene::brightness() const noexcept
{
    float sum = 0.0f;
    for (const auto& p : pixels)
        sum += std::max ({ p.r, p.g, p.b });
    return sum / (float) pixels.size();
}

void LedScene::clear() noexcept
{
    pixels.fill (Pixel {});
}

void LedScene::put (int x, int y, float h, float value, float saturation) noexcept
{
    if (x < 0 || x >= width || y < 0 || y >= height || value <= 0.0f)
        return;
    const auto c = hsv (h, saturation, clamp01 (value * gain * (0.85f + 0.3f * pulse)));   // everything breathes with the beat
    auto& p = pixels[(size_t) (y * width + x)];
    p.r = std::max (p.r, c.r);
    p.g = std::max (p.g, c.g);
    p.b = std::max (p.b, c.b);
}

void LedScene::putSoft (float fx, float fy, float h, float value, float radius) noexcept
{
    const int r = (int) std::ceil (radius) + 1;
    for (int y = (int) fy - r; y <= (int) fy + r; ++y)
        for (int x = (int) fx - r; x <= (int) fx + r; ++x)
        {
            const float d = std::hypot ((float) x - fx, (float) y - fy);
            put (x, y, h, value * clamp01 (1.0f - d / std::max (0.3f, radius)));
        }
}

//==============================================================================
void LedScene::update (const Input& in, float seconds) noexcept
{
    seconds = std::max (0.0f, std::min (seconds, 0.5f));
    time += seconds;
    sound = in.sound;
    recording = in.recording;

    // The sound, as the eye takes it: up at once, down quickly.
    const float fall = std::exp (-seconds / 0.09f);
    low = std::max (perceive (sound.low * 1.4f), low * fall);
    mid = std::max (perceive (sound.mid * 2.0f), mid * fall);
    high = std::max (perceive (sound.high * 3.0f), high * fall);
    level = std::max (perceive (sound.level), level * fall);
    energy = std::max (level, low);
    slowLevel += (level - slowLevel) * std::min (1.0f, seconds / 2.5f);

    // Hits: the channels' own triggers, and what the feed hears in the sound (a loop, a break, the input).
    const bool heardLow = ! firstFeed && sound.lowHits != lowHitsSeen;
    const bool heardHigh = ! firstFeed && sound.highHits != highHitsSeen;
    lowHitsSeen = sound.lowHits;
    highHitsSeen = sound.highHits;
    firstFeed = false;
    const bool kick = in.kick || (heardLow && kickAge > 0.09f);
    const bool hat = in.hats || heardHigh;

    if (kick)
    {
        kickAge = 0.0f;
        kickFlash = 1.0f;
        hue += 0.07f;
        rings[(size_t) nextRing] = { 35.5f, 0.0f, hue + 0.5f * random01(), true };
        nextRing = (nextRing + 1) % (int) rings.size();
    }
    else
    {
        kickAge += seconds;
    }
    kickFlash *= std::exp (-seconds / 0.13f);

    if (in.snare)
    {
        snareAge = 0.0f;
        ++snares;
        rings[(size_t) nextRing] = { 6.0f + 60.0f * random01(), 0.0f, hue + 0.33f, true };
        nextRing = (nextRing + 1) % (int) rings.size();
    }
    else
    {
        snareAge += seconds;
    }
    hatAge = hat ? 0.0f : hatAge + seconds;
    jitter = hat ? (random01() - 0.5f) : jitter * 0.6f;

    // The clock: a pulse on every beat (in time even where the kick rests), a colour jump on every bar.
    beatNow = in.beat;
    if (in.running)
    {
        const double beatPhase = in.beat - std::floor (in.beat);
        beatPulse = std::exp (-(float) beatPhase * 6.0f);
        const int nowBar = (int) std::floor (std::max (0.0, in.beat) / 4.0);
        if (nowBar != bar)
        {
            if (bar >= 0)
                hue += 0.17f;
            spin = nowBar % 2 == 0 ? 1.0f : -1.0f;
            bar = nowBar;
        }
    }
    else
    {
        beatPulse *= std::exp (-seconds / 0.2f);
    }
    pulse = std::max (kickFlash, 0.6f * beatPulse);

    // A burst when the music suddenly rises above where it has been (at most every four seconds).
    burstWait = std::max (0.0f, burstWait - seconds);
    if (level - slowLevel > 0.3f && burstWait <= 0.0f)
    {
        burst = 1.0f;
        burstWait = 4.0f;
        for (int k = 0; k < 3; ++k)
        {
            rings[(size_t) nextRing] = { 35.5f, -3.0f * (float) k, hue + 0.2f * (float) k, true };
            nextRing = (nextRing + 1) % (int) rings.size();
        }
    }
    burst *= std::exp (-seconds / 0.35f);

    speed = 0.6f + 2.2f * energy + 1.5f * burst;
    hue += seconds * (0.05f + 0.25f * energy);
    hue -= std::floor (hue);
    tunnelDepth += seconds * (0.8f + 3.0f * energy) + (kick ? 0.35f : 0.0f);

    for (size_t i = 0; i < blinkIn.size(); ++i)
    {
        blinking[i] = std::max (0.0f, blinking[i] - seconds);
        blinkIn[i] -= seconds;
        if (blinkIn[i] <= 0.0f)
        {
            blinking[i] = 0.16f;
            blinkIn[i] = 2.0f + 4.0f * random01();
        }
    }
    eyeBlinking = std::max (0.0f, eyeBlinking - seconds);
    eyeBlinkIn -= seconds;
    if (eyeBlinkIn <= 0.0f)
    {
        eyeBlinking = 0.2f;
        eyeBlinkIn = 3.0f + 4.0f * random01();
    }

    for (auto& r : rings)
        if (r.active)
        {
            r.radius += seconds * (26.0f + 24.0f * energy);
            if (r.radius > 45.0f)
                r = Ring {};
        }

    for (auto& s : sparkles)
        s *= 0.75f;
    const int newSparkles = (int) ((float) (width * height) * (0.002f + 0.015f * high + (hat ? 0.02f : 0.0f)));
    for (int k = 0; k < newSparkles; ++k)
        sparkles[(size_t) std::min (width * height - 1, (int) (random01() * (float) (width * height)))] = 1.0f;

    if (mode == off)
    {
        clear();
        trail.fill (Pixel {});
        last.fill (Pixel {});
        return;
    }
    if (mode == automatic)
        scene = in.running ? (int) std::floor (std::max (0.0, in.beat) / 32.0) % numScenes : (int) (time / 16.0f) % numScenes;
    else
        scene = mode - faces;

    // Alive with the music; resting, a soft glow.
    const bool active = in.running || level > 0.05f;
    const float target = active ? 0.6f + 0.4f * energy : 0.38f;
    gain += (target - gain) * std::min (1.0f, seconds * 6.0f);

    feedback (seconds);
    clear();
    switch (scene)
    {
        case faceScene:         drawFaces(); break;
        case kaleidoscopeScene: drawKaleidoscope(); break;
        case waveScene:         drawWaves(); break;
        case sunScene:          drawSun(); break;
        case tunnelScene:
        default:                drawTunnel(); break;
    }
    finish();
}

void LedScene::feedback (float seconds) noexcept
{
    // The frame before, a little zoomed in (so it drifts outwards), turned and with its colours turned, fading:
    // the trails. Louder music: longer trails, a faster drift.
    const bool active = gain > 0.45f;
    const float zoom = 1.0f + (active ? 0.02f + 0.05f * pulse + 0.04f * burst : 0.01f);
    const float angle = spin * (0.003f + 0.012f * energy);
    const float decay = 0.8f * std::pow (active ? 0.55f + 0.25f * energy : 0.45f, seconds * 30.0f);   // dimmer than the scene
    const float turn = 0.03f + 0.08f * energy;
    const float cosA = std::cos (angle), sinA = std::sin (angle);
    const float cosT = std::cos (turn), sinT = std::sin (turn), third = 1.0f / 3.0f, root = std::sqrt (third);
    const float m0 = cosT + (1.0f - cosT) * third, m1 = third * (1.0f - cosT) - root * sinT, m2 = third * (1.0f - cosT) + root * sinT;

    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const float dx = ((float) x - 35.5f) / zoom, dy = ((float) y - 8.5f) / zoom;
            const float sx = 35.5f + dx * cosA + dy * sinA, sy = 8.5f - dx * sinA + dy * cosA;
            const int x0 = (int) std::floor (sx), y0 = (int) std::floor (sy);
            const float fx = sx - (float) x0, fy = sy - (float) y0;
            Pixel c;
            const auto add = [this, &c] (int px, int py, float w)
            {
                if (px < 0 || px >= width || py < 0 || py >= height || w <= 0.0f)
                    return;
                const auto& q = last[(size_t) (py * width + px)];
                c.r += q.r * w;
                c.g += q.g * w;
                c.b += q.b * w;
            };
            add (x0, y0, (1.0f - fx) * (1.0f - fy));
            add (x0 + 1, y0, fx * (1.0f - fy));
            add (x0, y0 + 1, (1.0f - fx) * fy);
            add (x0 + 1, y0 + 1, fx * fy);
            auto& t = trail[(size_t) (y * width + x)];
            t.r = clamp01 ((m0 * c.r + m1 * c.g + m2 * c.b) * decay);
            t.g = clamp01 ((m2 * c.r + m0 * c.g + m1 * c.b) * decay);
            t.b = clamp01 ((m1 * c.r + m2 * c.g + m0 * c.b) * decay);
        }
}

void LedScene::finish() noexcept
{
    // The scene over its trail, colours split apart on a strong pulse, a soft white burst, and the red edge.
    for (size_t i = 0; i < pixels.size(); ++i)
    {
        auto& p = pixels[i];
        const auto& t = trail[i];
        p.r = std::max (p.r, t.r);
        p.g = std::max (p.g, t.g);
        p.b = std::max (p.b, t.b);
    }

    if (pulse > 0.35f)
    {
        const auto copy = pixels;
        const float amount = std::min (1.0f, (pulse - 0.35f) * 1.6f);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                auto& p = pixels[(size_t) (y * width + x)];
                const auto& fromLeft = copy[(size_t) (y * width + std::max (0, x - 1))];
                const auto& fromRight = copy[(size_t) (y * width + std::min (width - 1, x + 1))];
                p.r = std::max (p.r, fromLeft.r * amount);
                p.b = std::max (p.b, fromRight.b * amount);
            }
    }

    if (burst > 0.02f)
        for (auto& p : pixels)
        {
            const float lift = 0.2f * burst;
            p.r = clamp01 (p.r + lift);
            p.g = clamp01 (p.g + lift);
            p.b = clamp01 (p.b + lift);
        }

    if (recording)
    {
        const float red = 0.6f + 0.4f * std::sin (time * 8.0f);
        for (int y = 0; y < height; ++y)
            for (const int x : { 0, width - 1 })
            {
                auto& p = pixels[(size_t) (y * width + x)];
                p = { red, 0.0f, 0.0f };
            }
    }
    last = pixels;
}

//==============================================================================
void LedScene::drawFaces() noexcept
{
    // Three geometric heads, a circle, a square and a hexagon, that squash and bounce one after the other on the
    // kick, shake on the hats, blink, wink on the snare, smile wider with the bass and get hypnotic eyes when it
    // gets loud; their outlines run through the rainbow. Behind them, a faint plasma that breathes with the bass.
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const float p = std::sin ((float) x * 0.25f + time * 1.3f * speed) + std::sin ((float) y * 0.5f - time * speed);
            put (x, y, hue + 0.5f + p * 0.1f, 0.03f + 0.08f * low + 0.06f * beatPulse);
        }

    constexpr float radius = 6.4f;
    for (int i = 0; i < 3; ++i)
    {
        const float cx = 12.0f + 24.0f * (float) i + 0.8f * jitter * (i == 1 ? -1.0f : 1.0f);
        const float age = kickAge - 0.07f * (float) i;
        const float bounce = age >= 0.0f && age < 0.8f ? std::exp (-age / 0.13f) : 0.0f;
        const float cy = 8.5f - 1.6f * bounce;
        const float squashX = 1.0f + 0.22f * bounce, squashY = 1.0f - 0.16f * bounce;
        const float tilt = 0.18f * std::sin (time * 1.4f + 2.1f * (float) i) + 0.25f * bounce * (i == 1 ? 1.0f : -1.0f);
        const float cosT = std::cos (tilt), sinT = std::sin (tilt);
        const float faceHue = hue + (float) i / 3.0f;
        const bool wink = snareAge < 0.2f && snares % 3 == i;
        const bool hypnotic = energy > 0.65f;
        const float look = 0.6f * std::sin (time * 0.7f + (float) i);
        const float depth = 0.8f + 2.2f * low + (wink ? 1.0f : 0.0f);
        const float thickness = 0.75f + 0.5f * low;
        constexpr float mouthWidth = 3.6f;

        for (int y = 0; y < height; ++y)
            for (int x = (int) cx - 10; x <= (int) cx + 10; ++x)
            {
                const float dx = (float) x - cx, dy = (float) y - cy;
                const float rx = (dx * cosT + dy * sinT) / squashX, ry = (-dx * sinT + dy * cosT) / squashY;
                const float ax = std::abs (rx), ay = std::abs (ry);
                const float d = i == 0 ? std::hypot (rx, ry) : i == 1 ? std::max (ax, ay) * 1.12f : std::max (ax * 0.866f + ay * 0.5f, ay) * 1.05f;

                // The head, its outline running through the colours, and a glow inside.
                const float edge = 1.0f - std::abs (d - radius) / thickness;
                if (edge > 0.0f)
                    put (x, y, faceHue + std::atan2 (ry, rx) / kTwoPi + time * 0.4f, edge);
                else if (d < radius - 0.8f)
                    put (x, y, faceHue + 0.5f, 0.06f + 0.14f * mid);

                // The eyes: open and looking around, shut while blinking, the right one winks; loud: spinning.
                for (const float ex : { -2.6f, 2.6f })
                {
                    const bool shut = blinking[(size_t) i] > 0.0f || (wink && ex > 0.0f);
                    if (shut)
                    {
                        if (std::abs (ry + 2.0f) < 0.55f && std::abs (rx - ex) < 1.5f)
                            put (x, y, faceHue + 0.15f, 1.0f, 0.25f);
                    }
                    else if (hypnotic)
                    {
                        const float a = time * 9.0f * (ex > 0.0f ? 1.0f : -1.0f);
                        const float ring = std::abs (std::hypot (rx - ex, ry + 2.0f) - 1.3f);
                        if (ring < 0.4f || std::hypot (rx - ex - 0.7f * std::cos (a), ry + 2.0f - 0.7f * std::sin (a)) < 0.7f)
                            put (x, y, faceHue + 0.5f + time, 1.0f, 0.7f);
                    }
                    else if (std::hypot (rx - ex - look, ry + 2.0f) < 1.15f)
                    {
                        put (x, y, faceHue + 0.15f, 1.0f, 0.25f);
                    }
                }

                // The smile: deeper with the bass, and open wide when it hits hard.
                if (ax <= mouthWidth)
                {
                    const float u = 1.0f - (rx / mouthWidth) * (rx / mouthWidth);
                    const float lower = 1.0f + depth * u, upper = 1.0f + 0.35f * depth * u;
                    if (std::abs (ry - lower) < 0.6f)
                        put (x, y, faceHue + 0.1f, 1.0f, 0.6f);
                    else if (low > 0.4f && ry > upper && ry < lower)
                        put (x, y, faceHue + 0.6f, 0.55f);
                }
            }
    }
    drawSparkles();
}

void LedScene::drawKaleidoscope() noexcept
{
    // A mirrored pattern that changes its number of mirrors every bar, twists into a spiral, turns faster when it
    // gets loud and zooms in on the beat and the kick.
    static constexpr int mirrors[] = { 6, 8, 5, 12 };
    const int symmetry = mirrors[std::max (0, bar) % 4];
    const float turn = time * spin * (0.25f + 1.2f * energy);
    const float zoom = 1.0f - 0.3f * pulse - 0.2f * burst;
    const float twist = 0.08f * std::sin (time * 0.3f);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const float dx = ((float) x - 35.5f) * zoom, dy = ((float) y - 8.5f) * zoom;
            const float r = std::hypot (dx, dy);
            float a = (std::atan2 (dy, dx) + turn + twist * r) * (float) symmetry / kTwoPi;
            a -= std::floor (a);
            a = std::abs (a - 0.5f) * 2.0f;   // mirrored
            const float v = std::sin (a * 5.0f + r * 0.55f - time * 2.0f * speed) * std::cos (r * 0.22f - time * 0.9f + low * 3.0f)
                            + 0.4f * std::sin (r * 1.3f - time * 3.0f * speed - kickFlash * 3.0f);
            float b = clamp01 (v * 0.65f + 0.42f);
            b = b * b * (0.75f + 0.5f * mid);
            put (x, y, hue + r * 0.03f + a * 0.35f + v * 0.1f, b);
        }
    putSoft (35.5f, 8.5f, hue + 0.5f, pulse, 2.5f + 3.0f * pulse);
    if (hatAge < 0.06f)
        drawSparkles();
}

void LedScene::drawWaves() noexcept
{
    // A plasma that moves with the mids and pulses on the beat, rings that burst out on the kick and the snare,
    // and the wave itself in rainbow colours with its mirror image.
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const float fx = (float) x, fy = (float) y;
            const float t = time * speed;
            const float p = std::sin (fx * 0.17f + t * 1.1f) + std::sin (fy * 0.37f - t * 0.8f) + std::sin ((fx + fy) * 0.11f + t * 0.5f)
                            + std::sin (std::hypot (fx - 35.5f, fy - 8.5f) * 0.32f - t * 1.6f);
            put (x, y, hue + p * 0.09f, 0.05f + 0.16f * mid + 0.08f * high + 0.12f * beatPulse);
        }

    for (const auto& ring : rings)
    {
        if (! ring.active || ring.radius < 0.0f)
            continue;
        const float fade = 1.0f - ring.radius / 45.0f;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                const float e = 1.0f - std::abs (std::hypot ((float) x - ring.x, (float) y - 8.5f) - ring.radius) / 0.9f;
                if (e > 0.0f)
                    put (x, y, ring.hue, e * fade);
            }
    }

    float peak = 0.0f;
    for (float v : sound.wave)
        peak = std::max (peak, std::abs (v));
    const float scale = 7.0f / std::max (peak, 0.03f);
    float previous = -1.0f;
    for (int x = 0; x < width; ++x)
    {
        const float t = (float) x * (float) (SoundFeed::waveSize - 1) / (float) (width - 1);
        const int i = std::min ((int) t, SoundFeed::waveSize - 2);
        const float s = sound.wave[(size_t) i] + (sound.wave[(size_t) i + 1] - sound.wave[(size_t) i]) * (t - (float) i);
        const float y = std::min ((float) height - 1.0f, std::max (0.0f, 8.5f - s * scale));
        const float from = previous < 0.0f ? y : std::min (previous, y), to = previous < 0.0f ? y : std::max (previous, y);
        const float lineHue = hue + (float) x / (float) width + time * 0.2f;
        for (int row = (int) std::floor (from); row <= (int) std::ceil (to); ++row)
        {
            put (x, row, lineHue, 0.75f + 0.25f * level, 0.6f);
            put (x, height - 1 - row, lineHue + 0.5f, 0.35f + 0.2f * level, 0.8f);   // the mirror image
        }
        previous = y;
    }
}

void LedScene::drawSun() noexcept
{
    // Two sun disks with rays that spin faster and grow when it gets loud, and between them the Eye of Ra:
    // its colours melt (more with the mids), its pupil wanders and widens with the bass, spins when it gets
    // loud, and now and then the eye blinks.
    for (const float sx : { 9.0f, 62.5f })
    {
        const float r0 = 3.2f + 1.2f * low + 1.0f * pulse;
        const float reach = r0 + 2.5f + 5.0f * level;
        const float turn = time * (sx < 36.0f ? 1.0f : -1.0f) * (0.4f + 2.0f * energy);
        for (int y = 0; y < height; ++y)
            for (int x = (int) sx - 11; x <= (int) sx + 11; ++x)
            {
                const float dx = (float) x - sx, dy = (float) y - 8.5f, d = std::hypot (dx, dy);
                if (d < r0)
                {
                    put (x, y, 0.09f + 0.04f * std::sin (time + d), 1.0f - 0.3f * d / r0, 0.85f);
                    continue;
                }
                float a = std::atan2 (dy, dx) * 12.0f / kTwoPi + turn;
                a -= std::floor (a);
                float b2 = std::atan2 (dy, dx) * 24.0f / kTwoPi - turn * 1.5f;
                b2 -= std::floor (b2);
                const float ray = std::max (clamp01 (1.0f - std::abs (a - 0.5f) * 5.0f), 0.5f * energy * clamp01 (1.0f - std::abs (b2 - 0.5f) * 6.0f));
                if (d > r0 + 0.4f && d < reach)
                    put (x, y, hue + 0.05f + 0.15f * std::sin (time + d * 0.3f), ray * (1.0f - (d - r0) / (reach - r0 + 0.01f)));
            }
    }

    const float meltAmount = 0.12f + 0.25f * mid;
    const auto melt = [this, meltAmount] (int x, int y)
    {
        return hue + meltAmount * std::sin ((float) x * 0.16f + time * 0.9f * speed) + 0.6f * meltAmount * std::sin ((float) y * 0.45f - time * 1.2f);
    };
    constexpr float cx = 36.0f, cy = 8.5f, halfWidth = 11.0f;
    const float open = eyeBlinking > 0.0f ? 0.12f : 1.0f;
    const float pupilX = cx + 3.5f * std::sin (time * 0.55f), pupilR = 1.9f + 0.8f * low + 0.5f * pulse;
    const bool spinning = energy > 0.65f;
    for (int y = 0; y < height; ++y)
        for (int x = 23; x <= 49; ++x)
        {
            const float dx = (float) x - cx, fy = (float) y;
            const float u = 1.0f - (dx / halfWidth) * (dx / halfWidth);
            if (u >= 0.0f)
            {
                const float top = cy - 0.2f - 4.0f * u * open, bottom = cy + 2.6f * u * open;
                if (std::abs (fy - top) < 0.6f || std::abs (fy - bottom) < 0.6f)
                    put (x, y, melt (x, y), 1.0f);
                else if (fy > top && fy < bottom)
                {
                    const float pd = std::hypot ((float) x - pupilX, fy - cy + 0.6f);
                    if (pd < pupilR)
                    {
                        const float swirl = spinning ? std::sin (std::atan2 (fy - cy + 0.6f, (float) x - pupilX) * 3.0f + pd * 2.0f - time * 10.0f) : 1.0f;
                        put (x, y, melt (x, y) + 0.5f, spinning ? 0.55f + 0.45f * swirl : 1.0f);
                    }
                    else
                    {
                        put (x, y, melt (x, y) + 0.3f, 0.2f);
                    }
                }
            }

            // The brow above.
            const float b = 1.0f - (dx / 12.5f) * (dx / 12.5f);
            if (b >= 0.0f && std::abs (fy - (2.6f - 1.5f * b)) < 0.6f)
                put (x, y, melt (x, y), 0.9f);
        }

    // Below: the straight mark and the curl.
    for (int y = 11; y < height; ++y)
        put (33, y, melt (33, y), 0.9f);
    for (int k = 0; k <= 12; ++k)
    {
        const float t = (float) k / 12.0f;
        putSoft (38.5f + 5.5f * t, 11.0f + 4.0f * t, melt (40, 13), 0.9f, 0.6f);
    }
    for (int y = 11; y < height; ++y)
        for (int x = 41; x <= 49; ++x)
            if (std::abs (std::hypot ((float) x - 45.5f, (float) y - 14.2f) - 1.6f) < 0.55f)
                put (x, y, melt (x, y), 0.9f);

    drawSparkles();
}

void LedScene::drawTunnel() noexcept
{
    // A chequered tunnel you fly into (rings and spiral arms in log-polar space): it rushes faster when it gets
    // loud, jumps forward on every kick, changes its number of arms every bar and turns the other way, and glows
    // in the middle on the beat.
    const int arms = (std::max (0, bar) % 2 == 0) ? 4 : 6;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const float dx = ((float) x - 35.5f) * 0.6f, dy = ((float) y - 8.5f) * 1.15f;
            const float r = std::hypot (dx, dy) + 0.35f;
            const float a = std::atan2 (dy, dx);
            const float logR = std::log (r);
            const float spiral = std::sin ((float) arms * a + spin * 3.0f * logR + time * spin * (0.5f + 1.5f * energy));
            const float ringWave = std::sin (5.0f * logR - tunnelDepth * 3.0f);
            const float chequer = spiral * ringWave;
            float b = clamp01 (0.5f + 0.9f * chequer);
            b = b * b * clamp01 (r / 1.5f) * (0.75f + 0.35f * mid);
            put (x, y, hue + 0.25f * logR + (chequer > 0.0f ? 0.0f : 0.5f) + 0.1f * std::sin (a * 2.0f), b);
        }
    putSoft (35.5f, 8.5f, hue + 0.5f, 0.6f * pulse + 0.4f * low, 2.0f + 3.0f * pulse);
    if (hatAge < 0.06f)
        drawSparkles();
}

void LedScene::drawSparkles() noexcept
{
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (const float s = sparkles[(size_t) (y * width + x)]; s > 0.05f)
                put (x, y, hue + 0.5f + (float) x * 0.01f, 0.8f * s, 0.3f);
}

} // namespace oap::groovebox
