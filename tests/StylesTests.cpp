// Tests for Rhythmic Acid's styles: every style's sounds, mix and starter
// pattern are complete, in range and in key, the same seed writes the same
// pattern, and the pattern plays.

#include "TestFramework.h"
#include "TestSuites.h"

#if defined (__GNUC__) || defined (__clang__)
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

#include "groovebox/GrooveboxEngine.h"
#include "groovebox/Live.h"
#include "groovebox/Styles.h"

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using testing::check;
using testing::section;
using namespace oap::groovebox;

namespace
{
void testStyleSounds()
{
    section ("Styles: sounds and mix");

    bool named = true, inRange = true, differ = false, kicksDiffer = false;
    for (int s = 0; s < numStyles; ++s)
    {
        named = named && std::string (styleName (s)).size() > 2 && styleTempo (s) >= 60.0 && styleTempo (s) <= 180.0;
        for (int c = 0; c < activeChannels; ++c)
        {
            std::array<float, numParams> p {};
            styleSound (s, c, p);
            for (float v : p)
                inRange = inRange && std::isfinite (v) && v >= 0.0f && v <= 1.0f;
            for (int k = 0; k < numParams; ++k)
                differ = differ || std::abs (p[(size_t) k] - defaultValue (k, c)) > 1.0e-4f;
        }
        std::array<float, numParams> a {}, b {};
        styleSound (s, 0, a);
        styleSound ((s + 1) % numStyles, 0, b);
        kicksDiffer = kicksDiffer || a != b;
    }
    check (named && inRange, "every style has a name, a usual tempo, and every sound setting in range");
    check (differ && kicksDiffer, "styles change the sounds (the kick differs from style to style)");

    MixSettings techno, ambient;
    styleMix (0, techno);
    styleMix (numStyles - 1, ambient);
    check (techno.compressor > 0.2f && ambient.reverbDecay > techno.reverbDecay && techno.limiter, "and the mix (techno glued, ambient wide)");
}

void testStarters()
{
    section ("Styles: starter patterns");

    bool allPlay = true, inKey = true, kicks = true;
    for (int s = 0; s < numStyles; ++s)
    {
        Pattern p;
        styleStarter (s, p, 9, 1234u);
        int trigs = 0;
        for (int c = 0; c < activeChannels; ++c)
        {
            const auto& t = p.tracks[(size_t) c];
            for (int i = 0; i < t.length; ++i)
            {
                const auto& st = t.steps[(size_t) i];
                if (! st.hasTrig())
                    continue;
                ++trigs;
                const auto role = roleOf (c);
                if (role == Role::acid || role == Role::bass || role == Role::pad || role == Role::rave || role == Role::space || role == Role::scifi)
                    inKey = inKey && inScale (st.note, 9, styleScale (s));
            }
        }
        allPlay = allPlay && trigs >= 8;
        bool kick = false;
        for (int i = 0; i < 16; ++i)
            kick = kick || p.tracks[0].steps[(size_t) i].hasTrig();
        kicks = kicks && (kick || s == numStyles - 1);   // (ambient has no kick)
    }
    check (allPlay && kicks, "every style writes a starter pattern with a groove");
    check (inKey, "its lines are in the style's scale on the root asked for");

    Pattern a, b, c;
    styleStarter (1, a, 9, 7u);
    styleStarter (1, b, 9, 7u);
    styleStarter (1, c, 9, 8u);
    bool same = true, other = false;
    for (int i = 0; i < 16; ++i)
    {
        same = same && a.tracks[4].steps[(size_t) i] == b.tracks[4].steps[(size_t) i];
        other = other || a.tracks[4].steps[(size_t) i] != c.tracks[4].steps[(size_t) i];
    }
    check (same && other, "the same seed writes the same acid line, another seed another one");

    // Written for the channels' instruments: a second acid on channel 12 gets a line of its own, an emptied channel none.
    auto roles = defaultRoles();
    roles[11] = Role::acid;
    roles[0] = Role::reserved;
    Pattern two;
    styleStarter (1, two, 9, 7u, roles);
    int firstHits = 0, secondHits = 0, emptyHits = 0;
    bool differs = false;
    for (int i = 0; i < maxSteps; ++i)
    {
        firstHits += two.tracks[4].steps[(size_t) i].hasTrig() ? 1 : 0;
        secondHits += two.tracks[11].steps[(size_t) i].hasTrig() ? 1 : 0;
        emptyHits += two.tracks[0].steps[(size_t) i].hasTrig() ? 1 : 0;
        differs = differs || two.tracks[4].steps[(size_t) i] != two.tracks[11].steps[(size_t) i];
    }
    check (firstHits > 0 && secondHits > 0 && differs && emptyHits == 0, "starters follow the instruments: two acid lines, nothing on an empty channel");
    std::array<float, numParams> acidOnTwelve {}, acid {};
    styleSound (1, Role::acid, acidOnTwelve);
    styleSound (1, 4, acid);
    check (acidOnTwelve == acid, "and the sounds too: an acid sounds like the style's acid on any channel");

    // A deep house starter plays: swung, two bars long, stabs on the rave channel.
    Pattern house;
    styleStarter (4, house, 0, 1u);
    check (house.swing > 50 && house.changeLength == 32 && house.tracks[8].length == 32, "deep house: swung, two bars, chord stabs");

    auto bank = std::make_unique<Bank>();
    styleStarter (0, bank->patterns[0], 9, 3u);
    Engine e;
    e.prepare (48000.0);
    Settings settings;
    for (int ch = 0; ch < activeChannels; ++ch)
        styleSound (0, ch, settings.channels[(size_t) ch].params);
    std::vector<float> l (512), r (512);
    double peak = 0.0;
    for (int block = 0; block < 200; ++block)
    {
        Outputs out;
        out.mainLeft = l.data();
        out.mainRight = r.data();
        Timing t;
        t.hostPlaying = true;
        t.bpm = 130.0;
        t.hostBeat = block * 512 / 48000.0 * 130.0 / 60.0;
        e.process (settings, t, bank.get(), 0, nullptr, 0, out, 512);
        for (float v : l)
            peak = std::max (peak, (double) std::abs (v));
    }
    check (peak > 0.1 && peak <= 1.0, "the techno starter plays with the techno sounds");
}
} // namespace

void runStylesTests()
{
    testStyleSounds();
    testStarters();
}
