// Tests for Rhythmic Acid's LED screen: the sound feed hears the lows, mids
// and highs where they are and keeps a picture of the wave; every scene draws
// finite colours, rests dimly when nothing plays and lights up with the music;
// the faces smile wider with the bass, the kick (or a hit heard in the sound)
// sends out rings, every beat pulses, AUTO moves on every eight bars, OFF is
// dark, and the same input draws the same frame.

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/Visuals.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using testing::check;
using testing::section;
using namespace oap::groovebox;

namespace
{
constexpr double fs = 48000.0;

SoundFeed::Picture feedOf (double hz, float level, int samples = 9600)
{
    SoundFeed feed;
    feed.prepare (fs);
    std::vector<float> l ((size_t) samples), r ((size_t) samples);
    for (int i = 0; i < samples; ++i)
        l[(size_t) i] = r[(size_t) i] = level * (float) std::sin (2.0 * 3.141592653589793 * hz * i / fs);
    for (int pos = 0; pos < samples; pos += 256)
        feed.process (l.data() + pos, r.data() + pos, std::min (256, samples - pos));
    return feed.read();
}

void testFeed()
{
    section ("Visuals: the sound feed");

    const auto bass = feedOf (50.0, 0.5f), voice = feedOf (700.0, 0.5f), air = feedOf (6000.0, 0.5f), silence = feedOf (50.0, 0.0f);
    check (bass.low > 3.0f * bass.mid && bass.low > 3.0f * bass.high && voice.mid > 2.0f * voice.low && voice.mid > 2.0f * voice.high
               && air.high > 3.0f * air.low && air.high > 2.0f * air.mid,
           "the lows, mids and highs are heard where they are");
    check (silence.low == 0.0f && silence.level == 0.0f && bass.level > 0.3f, "silence reads nothing; a loud sine reads loud");

    float peak = 0.0f;
    bool changes = false;
    for (size_t i = 0; i < bass.wave.size(); ++i)
    {
        peak = std::max (peak, std::abs (bass.wave[i]));
        changes = changes || (i > 0 && bass.wave[i] != bass.wave[i - 1]);
    }
    check (peak > 0.4f && peak <= 0.5f && changes, "and keeps a picture of the wave");

    // Hits: eight kick-like bursts in four seconds are heard as eight; a steady tone as one at most.
    SoundFeed feed;
    feed.prepare (fs);
    std::vector<float> kicks ((size_t) (4 * fs));
    for (size_t i = 0; i < kicks.size(); ++i)
    {
        const double t = std::fmod ((double) i / fs, 0.5);
        kicks[i] = (float) (0.7 * std::exp (-t * 12.0) * std::sin (2.0 * 3.141592653589793 * 55.0 * t));
    }
    for (size_t pos = 0; pos < kicks.size(); pos += 512)
        feed.process (kicks.data() + pos, kicks.data() + pos, (int) std::min<size_t> (512, kicks.size() - pos));
    const auto heard = feed.read();
    const auto steady = feedOf (55.0, 0.5f, (int) (2 * fs));
    check (heard.lowHits == 8 && steady.lowHits <= 1, "it hears kicks in the sound itself (a loop, a break, the input)");
}

LedScene::Input inputOf (const SoundFeed::Picture& sound, double beat, bool running, bool kick = false)
{
    LedScene::Input in;
    in.sound = sound;
    in.beat = beat;
    in.running = running;
    in.kick = kick;
    return in;
}

bool finiteAndInRange (const LedScene& s)
{
    for (int y = 0; y < LedScene::height; ++y)
        for (int x = 0; x < LedScene::width; ++x)
        {
            const auto& p = s.at (x, y);
            for (float v : { p.r, p.g, p.b })
                if (! std::isfinite (v) || v < 0.0f || v > 1.0f)
                    return false;
        }
    return true;
}

void testScenes()
{
    section ("Visuals: the LED scenes");

    const auto loud = feedOf (55.0, 0.7f), quiet = feedOf (55.0, 0.0f);
    bool fine = true, restsDim = true, lightsUp = true;
    for (int mode = LedScene::faces; mode <= LedScene::tunnel; ++mode)
    {
        LedScene idle, playing;
        idle.setMode (mode);
        playing.setMode (mode);
        for (int frame = 0; frame < 60; ++frame)
        {
            idle.update (inputOf (quiet, 0.0, false), 1.0f / 30.0f);
            playing.update (inputOf (loud, frame * 0.1, true, frame % 8 == 0), 1.0f / 30.0f);
        }
        fine = fine && finiteAndInRange (idle) && finiteAndInRange (playing) && idle.getScene() == mode - LedScene::faces;
        restsDim = restsDim && idle.brightness() > 0.005f && idle.brightness() < 0.25f;
        lightsUp = lightsUp && playing.brightness() > 1.3f * idle.brightness();
    }
    check (fine, "faces, kaleidoscope, waves, sun and tunnel draw colours in range");
    check (restsDim && lightsUp, "with nothing playing they glow softly; with the music they light up");

    // The faces smile wider with the bass: more lit dots under the eyes.
    const auto mouthDots = [] (const LedScene& s)
    {
        int lit = 0;
        for (int y = 9; y < LedScene::height; ++y)
            for (int x = 0; x < LedScene::width; ++x)
                lit += std::max ({ s.at (x, y).r, s.at (x, y).g, s.at (x, y).b }) > 0.5f ? 1 : 0;
        return lit;
    };
    LedScene calm, bassy;
    calm.setMode (LedScene::faces);
    bassy.setMode (LedScene::faces);
    for (int frame = 0; frame < 10; ++frame)
    {
        calm.update (inputOf (feedOf (55.0, 0.02f, 2400), 2.0, true), 1.0f / 30.0f);
        bassy.update (inputOf (feedOf (55.0, 0.9f, 2400), 2.0, true), 1.0f / 30.0f);
    }
    check (mouthDots (bassy) > mouthDots (calm), "the faces smile wider (and open their mouths) with the bass");

    // A kick sends a ring out from the middle.
    LedScene before, after;
    before.setMode (LedScene::waves);
    after.setMode (LedScene::waves);
    for (int frame = 0; frame < 30; ++frame)
        before.update (inputOf (quiet, 4.0, true), 1.0f / 30.0f), after.update (inputOf (quiet, 4.0, true), 1.0f / 30.0f);
    after.update (inputOf (quiet, 4.0, true, true), 1.0f / 30.0f);
    before.update (inputOf (quiet, 4.0, true), 1.0f / 30.0f);
    for (int frame = 0; frame < 6; ++frame)
        before.update (inputOf (quiet, 4.0, true), 1.0f / 30.0f), after.update (inputOf (quiet, 4.0, true), 1.0f / 30.0f);
    check (after.brightness() > before.brightness() * 1.05f, "a kick sends a ring out");

    // A hit heard in the sound does the same, with no trigger from a channel.
    LedScene quietScene, heardScene;
    quietScene.setMode (LedScene::waves);
    heardScene.setMode (LedScene::waves);
    auto withHit = quiet;
    for (int frame = 0; frame < 30; ++frame)
        quietScene.update (inputOf (quiet, 4.0, true), 1.0f / 30.0f), heardScene.update (inputOf (quiet, 4.0, true), 1.0f / 30.0f);
    withHit.lowHits = quiet.lowHits + 1;
    for (int frame = 0; frame < 6; ++frame)
        quietScene.update (inputOf (quiet, 4.0, true), 1.0f / 30.0f), heardScene.update (inputOf (withHit, 4.0, true), 1.0f / 30.0f);
    check (heardScene.brightness() > quietScene.brightness() * 1.05f, "a hit heard in the sound sends a ring out too");

    // Every beat pulses: just after the beat the tunnel is brighter than half way to the next.
    const auto brightAt = [&loud] (double phase)
    {
        LedScene s;
        s.setMode (LedScene::tunnel);
        for (int frame = 0; frame < 20; ++frame)
            s.update (inputOf (loud, 8.0 + phase, true), 1.0f / 30.0f);
        return s.brightness();
    };
    check (brightAt (0.02) > 1.05f * brightAt (0.6), "every beat pulses, in time with the clock");

    // AUTO moves on every eight bars; OFF is dark; the same input draws the same frame.
    LedScene automatic;
    automatic.update (inputOf (loud, 0.0, true), 1.0f / 30.0f);
    const int first = automatic.getScene();
    automatic.update (inputOf (loud, 31.9, true), 1.0f / 30.0f);
    const int stillFirst = automatic.getScene();
    automatic.update (inputOf (loud, 32.0, true), 1.0f / 30.0f);
    const int second = automatic.getScene();
    automatic.update (inputOf (loud, 5.0 * 32.0, true), 1.0f / 30.0f);
    check (first == 0 && stillFirst == 0 && second == 1 && automatic.getScene() == 0, "AUTO changes the scene every eight bars, round the five");

    LedScene dark;
    dark.setMode (LedScene::off);
    dark.update (inputOf (loud, 1.0, true, true), 1.0f / 30.0f);
    LedScene a, b;
    for (int frame = 0; frame < 40; ++frame)
    {
        a.update (inputOf (loud, frame * 0.25, true, frame % 4 == 0), 1.0f / 30.0f);
        b.update (inputOf (loud, frame * 0.25, true, frame % 4 == 0), 1.0f / 30.0f);
    }
    bool same = true;
    for (int y = 0; y < LedScene::height; ++y)
        for (int x = 0; x < LedScene::width; ++x)
            same = same && a.at (x, y).r == b.at (x, y).r && a.at (x, y).g == b.at (x, y).g && a.at (x, y).b == b.at (x, y).b;
    check (dark.brightness() == 0.0f && same && std::string (LedScene::modeName (LedScene::kaleidoscope)) == "KALEIDOSCOPE",
           "OFF is dark, and the same input draws the same frame");
}
} // namespace

void runVisualsTests()
{
    testFeed();
    testScenes();
}
