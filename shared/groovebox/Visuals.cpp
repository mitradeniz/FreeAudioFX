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
    decimation = std::max (1, (int) std::lround (sampleRate / 1600.0));
    reset();
}

void SoundFeed::reset() noexcept
{
    lowA = lowB = highA = highB = midA = midB = midC = midD = 0.0f;
    envLow = envMid = envHigh = envAll = 0.0f;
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
    const int end = written.load (std::memory_order_acquire);
    for (int k = 0; k < waveSize; ++k)
        p.wave[(size_t) k] = ring[(size_t) ((end - waveSize + k + ringSize) % ringSize)].load (std::memory_order_relaxed);
    return p;
}

//==============================================================================
const char* LedScene::modeName (int m) noexcept
{
    static constexpr const char* names[numModes] = { "AUTO", "FACES", "KALEIDOSCOPE", "WAVES", "SUN", "OFF" };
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
    const auto c = hsv (h, saturation, clamp01 (value * gain));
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

    // The sound, as the eye takes it: up at once, down gently.
    const float fall = std::exp (-seconds / 0.12f);
    low = std::max (perceive (sound.low * 1.4f), low * fall);
    mid = std::max (perceive (sound.mid * 2.0f), mid * fall);
    high = std::max (perceive (sound.high * 3.0f), high * fall);
    level = std::max (perceive (sound.level), level * fall);

    if (in.kick)
    {
        kickAge = 0.0f;
        kickFlash = 1.0f;
        hue += 0.06f;
        rings[(size_t) nextRing] = { 35.5f, 0.0f, hue + 0.5f * random01() };
        nextRing = (nextRing + 1) % (int) rings.size();
    }
    else
    {
        kickAge += seconds;
    }
    kickFlash *= std::exp (-seconds / 0.15f);

    if (in.snare)
    {
        snareAge = 0.0f;
        ++snares;
        rings[(size_t) nextRing] = { 6.0f + 60.0f * random01(), 0.0f, hue + 0.33f };
        nextRing = (nextRing + 1) % (int) rings.size();
    }
    else
    {
        snareAge += seconds;
    }

    hue += seconds * (0.03f + 0.09f * level);
    hue -= std::floor (hue);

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
        if (r.radius >= 0.0f)
        {
            r.radius += seconds * (26.0f + 20.0f * level);
            if (r.radius > 45.0f)
                r.radius = -1.0f;
        }

    for (auto& s : sparkles)
        s *= 0.78f;
    const int newSparkles = (int) ((float) (width * height) * (0.003f + 0.03f * high));
    for (int k = 0; k < newSparkles; ++k)
        sparkles[(size_t) std::min (width * height - 1, (int) (random01() * (float) (width * height)))] = 1.0f;

    if (mode == off)
    {
        clear();
        return;
    }
    beatNow = in.beat;
    if (mode == automatic)
        scene = in.running ? (int) std::floor (std::max (0.0, in.beat) / 32.0) % numScenes : (int) (time / 16.0f) % numScenes;
    else
        scene = mode - faces;

    // Alive with the music; resting, a soft glow.
    const bool active = in.running || level > 0.05f;
    const float target = active ? 0.55f + 0.45f * std::max (level, low) : 0.38f;
    gain += (target - gain) * std::min (1.0f, seconds * 6.0f);

    clear();
    switch (scene)
    {
        case faceScene:         drawFaces(); break;
        case kaleidoscopeScene: drawKaleidoscope(); break;
        case waveScene:         drawWaves(); break;
        case sunScene:
        default:                drawSun(); break;
    }

    if (recording)
    {
        // A red edge while recording.
        const float pulse = 0.6f + 0.4f * std::sin (time * 8.0f);
        for (int y = 0; y < height; ++y)
        {
            put (0, y, 0.0f, pulse);
            put (width - 1, y, 0.0f, pulse);
        }
    }
}

//==============================================================================
void LedScene::drawFaces() noexcept
{
    // Three geometric heads, a circle, a square and a hexagon, that bounce one after the other on the kick,
    // blink now and then, wink on the snare and smile wider with the bass.
    constexpr float radius = 6.4f;
    for (int i = 0; i < 3; ++i)
    {
        const float cx = 12.0f + 24.0f * (float) i;
        const float age = kickAge - 0.07f * (float) i;
        const float bounce = age >= 0.0f && age < 0.8f ? std::exp (-age / 0.13f) : 0.0f;
        const float cy = 8.5f - 1.6f * bounce;
        const float tilt = 0.18f * std::sin (time * 1.4f + 2.1f * (float) i) + 0.25f * bounce * (i == 1 ? 1.0f : -1.0f);
        const float cosT = std::cos (tilt), sinT = std::sin (tilt);
        const float faceHue = hue + (float) i / 3.0f;
        const bool wink = snareAge < 0.2f && snares % 3 == i;
        const float look = 0.6f * std::sin (time * 0.7f + (float) i);
        const float depth = 0.8f + 2.2f * low + (wink ? 1.0f : 0.0f);
        constexpr float mouthWidth = 3.6f;

        for (int y = 0; y < height; ++y)
            for (int x = (int) cx - 9; x <= (int) cx + 9; ++x)
            {
                const float dx = (float) x - cx, dy = (float) y - cy;
                const float rx = dx * cosT + dy * sinT, ry = -dx * sinT + dy * cosT;
                const float ax = std::abs (rx), ay = std::abs (ry);
                const float d = i == 0 ? std::hypot (rx, ry) : i == 1 ? std::max (ax, ay) * 1.12f : std::max (ax * 0.866f + ay * 0.5f, ay) * 1.05f;

                // The head and a faint glow inside it.
                const float edge = 1.0f - std::abs (d - radius) / 0.75f;
                if (edge > 0.0f)
                    put (x, y, faceHue, edge);
                else if (d < radius - 0.8f)
                    put (x, y, faceHue + 0.5f, 0.06f + 0.14f * mid);

                // The eyes: open (bright dots that look around), shut while blinking, the right one winks.
                for (const float ex : { -2.6f, 2.6f })
                {
                    const bool shut = blinking[(size_t) i] > 0.0f || (wink && ex > 0.0f);
                    if (shut ? (std::abs (ry + 2.0f) < 0.55f && std::abs (rx - ex) < 1.5f) : std::hypot (rx - ex - look, ry + 2.0f) < 1.15f)
                        put (x, y, faceHue + 0.15f, 1.0f, 0.25f);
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
    // A mirrored pattern of six (or eight) that turns faster when it gets loud and zooms in on the kick.
    const int symmetry = (int) std::floor (std::max (0.0, beatNow) / 16.0) % 2 == 0 ? 6 : 8;
    const float turn = time * (0.25f + 0.9f * level);
    const float zoom = 1.0f - 0.28f * kickFlash;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const float dx = ((float) x - 35.5f) * zoom, dy = ((float) y - 8.5f) * zoom;
            const float r = std::hypot (dx, dy);
            float a = (std::atan2 (dy, dx) + turn) * (float) symmetry / kTwoPi;
            a -= std::floor (a);
            a = std::abs (a - 0.5f) * 2.0f;   // mirrored
            const float v = std::sin (a * 5.0f + r * 0.55f - time * 2.0f) * std::cos (r * 0.22f - time * 0.9f + low * 2.5f)
                            + 0.35f * std::sin (r * 0.9f - time * 3.0f - kickFlash * 3.0f);
            float b = clamp01 (v * 0.6f + 0.45f);
            b = b * b * (0.75f + 0.5f * mid);
            put (x, y, hue + r * 0.022f + a * 0.25f + v * 0.08f, b);
        }
    putSoft (35.5f, 8.5f, hue + 0.5f, kickFlash, 2.5f + 3.0f * kickFlash);
}

void LedScene::drawWaves() noexcept
{
    // A plasma that moves with the mids, rings that burst out on the kick (and the snare), and the wave itself.
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const float fx = (float) x, fy = (float) y;
            const float p = std::sin (fx * 0.17f + time * 1.1f) + std::sin (fy * 0.37f - time * 0.8f) + std::sin ((fx + fy) * 0.11f + time * 0.5f)
                            + std::sin (std::hypot (fx - 35.5f, fy - 8.5f) * 0.32f - time * 1.6f);
            put (x, y, hue + p * 0.07f, 0.06f + 0.16f * mid + 0.08f * high);
        }

    for (const auto& ring : rings)
    {
        if (ring.radius < 0.0f)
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
        for (int row = (int) std::floor (from); row <= (int) std::ceil (to); ++row)
            put (x, row, hue + 0.5f, 0.7f + 0.3f * level, 0.5f);
        previous = y;
    }
}

void LedScene::drawSun() noexcept
{
    // Two sun disks with turning rays, longer when it gets loud, and between them the Eye of Ra,
    // its colours melting, its pupil wandering and widening with the bass; now and then it blinks.
    for (const float sx : { 9.0f, 62.5f })
    {
        const float r0 = 3.2f + 1.2f * low + 0.8f * kickFlash;
        const float reach = r0 + 2.5f + 4.0f * level;
        const float spin = time * (sx < 36.0f ? 0.4f : -0.4f);
        for (int y = 0; y < height; ++y)
            for (int x = (int) sx - 10; x <= (int) sx + 10; ++x)
            {
                const float dx = (float) x - sx, dy = (float) y - 8.5f, d = std::hypot (dx, dy);
                if (d < r0)
                {
                    put (x, y, 0.09f + 0.03f * std::sin (time), 1.0f - 0.3f * d / r0, 0.85f);
                    continue;
                }
                float a = std::atan2 (dy, dx) * 12.0f / kTwoPi + spin;
                a -= std::floor (a);
                const float ray = clamp01 (1.0f - std::abs (a - 0.5f) * 5.0f);
                if (d > r0 + 0.4f && d < reach)
                    put (x, y, 0.05f + 0.1f * std::sin (time + d * 0.3f), ray * (1.0f - (d - r0) / (reach - r0 + 0.01f)));
            }
    }

    const auto melt = [this] (int x, int y) { return hue + 0.12f * std::sin ((float) x * 0.16f + time * 0.9f) + 0.08f * std::sin ((float) y * 0.45f - time * 1.2f); };
    constexpr float cx = 36.0f, cy = 8.5f, halfWidth = 11.0f;
    const float open = eyeBlinking > 0.0f ? 0.12f : 1.0f;
    const float pupilX = cx + 3.5f * std::sin (time * 0.55f), pupilR = 1.9f + 0.8f * low;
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
                    if (std::hypot ((float) x - pupilX, fy - cy + 0.6f) < pupilR)
                        put (x, y, melt (x, y) + 0.5f, 1.0f);
                    else
                        put (x, y, melt (x, y) + 0.3f, 0.2f);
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

void LedScene::drawSparkles() noexcept
{
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (const float s = sparkles[(size_t) (y * width + x)]; s > 0.05f)
                put (x, y, hue + 0.5f + (float) x * 0.01f, 0.8f * s, 0.3f);
}

} // namespace oap::groovebox
