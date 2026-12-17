#include "Pattern.h"

#include "Live.h"

#include <algorithm>
#include <cmath>

namespace oap::groovebox
{
//==============================================================================
std::uint16_t Lock::encode (float normalised) noexcept
{
    return (std::uint16_t) std::lround (std::clamp (normalised, 0.0f, 1.0f) * 65535.0f);
}

const Lock* Step::findLock (int param) const noexcept
{
    for (const auto& lock : locks)
        if (lock.active() && lock.param == param)
            return &lock;
    return nullptr;
}

bool Step::setLock (int param, float normalised) noexcept
{
    if (param < 0 || param >= numParams)
        return false;

    for (auto& lock : locks)
        if (lock.param == param)
        {
            lock.value = Lock::encode (normalised);
            return true;
        }

    for (auto& lock : locks)
        if (! lock.active())
        {
            lock.param = (std::uint8_t) param;
            lock.value = Lock::encode (normalised);
            return true;
        }

    return false;
}

void Step::clearLock (int param) noexcept
{
    for (auto& lock : locks)
        if (lock.param == param)
            lock = Lock {};
}

bool Step::hasLocks() const noexcept
{
    return std::any_of (locks.begin(), locks.end(), [] (const Lock& l) { return l.active(); });
}

bool Step::operator== (const Step& o) const noexcept
{
    return flags == o.flags && note == o.note && velocity == o.velocity && probability == o.probability
        && length == o.length && micro == o.micro && retrigs == o.retrigs && retrigRate == o.retrigRate
        && condition == o.condition && locks == o.locks;
}

//==============================================================================
namespace
{
struct Ratio { int a, b; };
constexpr Ratio ratios[] = { { 1, 2 }, { 2, 2 }, { 1, 3 }, { 2, 3 }, { 3, 3 }, { 1, 4 }, { 2, 4 }, { 3, 4 }, { 4, 4 },
                             { 1, 8 }, { 2, 8 }, { 3, 8 }, { 4, 8 }, { 5, 8 }, { 6, 8 }, { 7, 8 }, { 8, 8 } };
constexpr int firstRatio = 5;
} // namespace

const char* conditionName (int condition) noexcept
{
    static constexpr const char* names[numConditions] = { "Always", "Fill", "Not Fill", "First", "Not First",
                                                          "1:2", "2:2", "1:3", "2:3", "3:3", "1:4", "2:4", "3:4", "4:4",
                                                          "1:8", "2:8", "3:8", "4:8", "5:8", "6:8", "7:8", "8:8" };
    return names[std::clamp (condition, 0, numConditions - 1)];
}

bool conditionPasses (int condition, std::int64_t loop, bool fill) noexcept
{
    switch (condition)
    {
        case 0: return true;
        case 1: return fill;
        case 2: return ! fill;
        case 3: return loop == 0;
        case 4: return loop != 0;
        default: break;
    }
    if (condition < firstRatio || condition >= numConditions)
        return true;
    const auto r = ratios[condition - firstRatio];
    return loop >= 0 && loop % r.b == r.a - 1;
}

double Bank::songBeats() const noexcept
{
    double total = 0.0;
    for (int i = 0; i < std::min ((int) songLength, maxSongEntries); ++i)
        total += std::max (1, (int) song[(size_t) i].repeats) * patterns[(size_t) std::min ((int) song[(size_t) i].pattern, numPatterns - 1)].changeBeats();
    return total;
}

void Arrangement::clear() noexcept
{
    for (auto& row : cells)
        row.fill (-1);
    length = 0;
    start = 0;
}

int Arrangement::at (int channel, int bar) const noexcept
{
    if (channel < 0 || channel >= maxChannels || bar < 0 || bar >= std::min ((int) length, maxArrangeBars))
        return -1;
    return cells[(size_t) channel][(size_t) bar];
}

int Arrangement::runStart (int channel, int bar) const noexcept
{
    const int pattern = at (channel, bar);
    while (bar > 0 && at (channel, bar - 1) == pattern)
        --bar;
    return std::max (0, bar);
}

void Bank::arrangeSong() noexcept
{
    arrangement.clear();
    int bar = 0;
    for (int i = 0; i < std::min ((int) songLength, maxSongEntries) && bar < maxArrangeBars; ++i)
    {
        const auto& e = song[(size_t) i];
        const int pattern = std::min ((int) e.pattern, numPatterns - 1);
        const int bars = (int) std::ceil (std::max (1, (int) e.repeats) * patterns[(size_t) pattern].changeBeats() / 4.0 - 1.0e-9);
        for (int b = 0; b < bars && bar < maxArrangeBars; ++b, ++bar)
            for (auto& row : arrangement.cells)
                row[(size_t) bar] = (std::int8_t) pattern;
    }
    arrangement.length = (std::uint8_t) bar;
}

int Bank::songEntryAt (double beat) const noexcept
{
    const double total = songBeats();
    if (songLength == 0 || total <= 0.0)
        return -1;
    double t = std::fmod (std::max (0.0, beat), total);
    for (int i = 0; i < std::min ((int) songLength, maxSongEntries); ++i)
    {
        const auto& e = song[(size_t) i];
        const double length = std::max (1, (int) e.repeats) * patterns[(size_t) std::min ((int) e.pattern, numPatterns - 1)].changeBeats();
        if (t < length)
            return i;
        t -= length;
    }
    return songLength - 1;
}

//==============================================================================
namespace
{
/** A small, repeatable random number generator (xorshift). */
struct Random
{
    std::uint32_t state;
    explicit Random (std::uint32_t seed) : state (seed != 0 ? seed : 0x9e3779b9u) {}
    std::uint32_t next() noexcept { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    float unit() noexcept { return (float) (next() & 0xffffff) / 16777216.0f; }
    int below (int n) noexcept { return n > 0 ? (int) (next() % (std::uint32_t) n) : 0; }
};

void setTrig (Step& s, int note, int velocity) noexcept
{
    s = Step {};
    s.setFlag (Step::trigFlag, true);
    s.note = (std::uint8_t) std::clamp (note, 0, 127);
    s.velocity = (std::uint8_t) std::clamp (velocity, 1, 127);
}
} // namespace

void randomLine (Track& t, int root, int scale, int lowestNote, bool bass, std::uint32_t seed) noexcept
{
    Random rng (seed);
    std::array<int, 24> notes {};
    int count = 0;
    for (int n = lowestNote; n < lowestNote + 24 && count < 24; ++n)
        if (inScale (n, root, scale))
            notes[(size_t) count++] = n;
    // The root most often, the octave and the fifth now and then.
    int home = lowestNote;
    while (! inScale (home, root, 0) || (home - root) % 12 != 0)
        ++home;

    for (int i = 0; i < t.length; ++i)
    {
        auto& s = t.steps[(size_t) i];
        const bool strong = i % 4 == 0;
        if (rng.unit() > (strong ? 0.9f : (bass ? 0.5f : 0.65f)))
        {
            s = Step {};
            continue;
        }
        int note = rng.unit() < 0.35f ? home : notes[(size_t) rng.below (std::max (1, bass ? count / 2 : count))];
        if (! bass && rng.unit() < 0.12f)
            note += 12;
        setTrig (s, note, 90 + rng.below (30));
        s.setFlag (Step::accentFlag, rng.unit() < (bass ? 0.15f : 0.25f));
        s.setFlag (Step::slideFlag, rng.unit() < (bass ? 0.1f : 0.22f));
    }
    for (int i = t.length; i < maxSteps; ++i)
        t.steps[(size_t) i] = Step {};
}

void randomRhythm (Track& t, Role role, int root, int scale, std::uint32_t seed) noexcept
{
    Random rng (seed);
    for (auto& s : t.steps)
        s = Step {};
    const int length = t.length;
    const auto chance = [&rng] (float p) { return rng.unit() < p; };
    for (int i = 0; i < length; ++i)
    {
        auto& s = t.steps[(size_t) i];
        switch (role)
        {
            case Role::kick:
                if (i % 4 == 0 || (i % 2 == 1 && chance (0.12f)) || (i % 4 == 2 && chance (0.15f)))
                    setTrig (s, 36, i % 4 == 0 ? 110 : 85);
                break;
            case Role::snare:
                if (i % 8 == 4)
                    setTrig (s, 38, 110);
                else if (chance (0.12f))
                {
                    setTrig (s, 38, 40 + rng.below (30));
                    if (chance (0.3f))
                        s.retrigs = (std::uint8_t) (1 + rng.below (3));
                }
                break;
            case Role::hats:
                if (i % 2 == 0 || chance (0.55f))
                {
                    setTrig (s, 42, i % 4 == 2 ? 110 : 70 + rng.below (30));
                    if (i % 4 == 2 && chance (0.3f))
                        s.setLock (paramShape, 0.75f);   // an open hat on the off-beat
                }
                break;
            case Role::perc:
                if (chance (0.25f))
                    setTrig (s, 45 + rng.below (3) * 3, 70 + rng.below (40));
                break;
            case Role::sampler:
                if (i % 2 == 0 && chance (0.6f))
                    setTrig (s, 60 + rng.below (16), 100);
                break;
            case Role::pad:
                if (i % 16 == 0 || (i % 8 == 0 && chance (0.5f)))
                {
                    int note = 57 + rng.below (7);
                    while (! inScale (note, root, scale))
                        ++note;
                    setTrig (s, note, 70);
                    s.length = 255;
                }
                break;
            case Role::rave:
                if (i % 8 == 4 || (i % 4 == 2 && chance (0.2f)))
                    setTrig (s, 60 + (inScale (63, root, scale) ? 0 : 2), 100);
                break;
            case Role::scifi:
                if (chance (0.15f))
                    setTrig (s, 48 + rng.below (24), 90);
                break;
            case Role::space:
                if (i == 0)
                {
                    setTrig (s, 57, 80);
                    s.length = 255;
                }
                break;
            case Role::acid:
            case Role::bass:
            case Role::reserved:
            default:
                break;
        }
    }
}

//==============================================================================
double speedFactor (int index) noexcept
{
    static constexpr double factors[numSpeeds] = { 0.125, 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
    return factors[std::clamp (index, 0, numSpeeds - 1)];
}

const char* speedName (int index) noexcept
{
    static constexpr const char* names[numSpeeds] = { "1/8x", "1/4x", "1/2x", "3/4x", "1x", "3/2x", "2x" };
    return names[std::clamp (index, 0, numSpeeds - 1)];
}

double retrigInterval (int index) noexcept
{
    static constexpr double steps[numRetrigRates] = { 1.0 / 2.0, 1.0 / 3.0, 1.0 / 4.0, 1.0 / 6.0, 1.0 / 8.0 };
    return steps[std::clamp (index, 0, numRetrigRates - 1)];
}

const char* retrigRateName (int index) noexcept
{
    static constexpr const char* names[numRetrigRates] = { "1/32", "1/48", "1/64", "1/96", "1/128" };
    return names[std::clamp (index, 0, numRetrigRates - 1)];
}

const char* patternName (int index) noexcept
{
    static constexpr const char* names[numPatterns] = { "A01", "A02", "A03", "A04", "A05", "A06", "A07", "A08",
                                                        "A09", "A10", "A11", "A12", "A13", "A14", "A15", "A16" };
    return names[std::clamp (index, 0, numPatterns - 1)];
}

void Track::clear() noexcept
{
    length = 16;
    speed = normalSpeed;
    steps.fill (Step {});
}

void Pattern::clear() noexcept
{
    for (auto& t : tracks)
        t.clear();
    swing = 50;
    changeLength = 16;
}

//==============================================================================
void euclid (Track& track, int pulses, int steps, int rotation, int note) noexcept
{
    steps = std::clamp (steps, 1, maxSteps);
    pulses = std::clamp (pulses, 0, steps);
    rotation = ((rotation % steps) + steps) % steps;
    track.length = (std::uint8_t) steps;

    for (int i = 0; i < steps; ++i)
    {
        auto& step = track.steps[(size_t) ((i + rotation) % steps)];
        const bool pulse = (i * pulses) % steps < pulses;
        step.setFlag (Step::trigFlag, pulse);
        if (pulse)
            step.note = (std::uint8_t) std::clamp (note, 0, 127);
    }
}

namespace
{
void trig (Track& t, int step, int note, int velocity = 100)
{
    auto& s = t.steps[(size_t) step];
    s.setFlag (Step::trigFlag, true);
    s.note = (std::uint8_t) note;
    s.velocity = (std::uint8_t) velocity;
}
} // namespace

void fillDemoPattern (Pattern& p) noexcept
{
    p.clear();
    p.swing = 54;

    auto& kick = p.tracks[0];
    for (int s : { 0, 4, 8, 12 })
        trig (kick, s, 36, 110);

    auto& snare = p.tracks[1];
    for (int s : { 4, 12 })
        trig (snare, s, 38, 100);

    auto& hats = p.tracks[2];
    for (int s = 0; s < 16; ++s)
    {
        trig (hats, s, 42, s % 4 == 2 ? 100 : 50);
        if (s % 2 == 1)
            hats.steps[(size_t) s].probability = 60;
        if (s % 4 == 0)
            hats.steps[(size_t) s].setFlag (Step::trigFlag, false);
    }

    auto& perc = p.tracks[3];
    trig (perc, 3, 45, 90);
    perc.steps[3].micro = 3;
    trig (perc, 11, 45, 90);
    trig (perc, 15, 45, 80);
    perc.steps[15].retrigs = 2;
    perc.steps[15].retrigRate = 2;
    perc.steps[15].probability = 70;

    // ACID: A minor, accents and slides.
    auto& acid = p.tracks[4];
    static constexpr int notes[16] = { 45, 45, 57, 45, 48, 0, 55, 57, 45, 45, 52, 0, 57, 60, 55, 50 };
    for (int s = 0; s < 16; ++s)
        if (notes[s] != 0)
            trig (acid, s, notes[s], 100);
    for (int s : { 0, 7, 12 })
        acid.steps[(size_t) s].setFlag (Step::accentFlag, true);
    for (int s : { 6, 12 })
        acid.steps[(size_t) s].setFlag (Step::slideFlag, true);
    acid.steps[7].setLock (paramDecay, 0.75f);
    acid.steps[13].setLock (paramPan, 0.3f);

    auto& pad = p.tracks[6];
    trig (pad, 0, 57, 70);
    pad.steps[0].length = 255;

    auto& sampler = p.tracks[7];
    trig (sampler, 10, 69, 80);
    sampler.steps[10].probability = 50;
}

void fillChannelTestPattern (Pattern& p) noexcept
{
    p.clear();
    for (int c = 0; c < activeChannels; ++c)   // the first eight on the even steps, the others on 2, 4 and 6
        trig (p.tracks[(size_t) c], c < 8 ? 2 * c : 2 * (c - 8) + 1, defaultNote (c), 102);
}

std::unique_ptr<Bank> makeDefaultBank()
{
    auto bank = std::make_unique<Bank>();
    for (auto& p : bank->patterns)
        p.clear();
    fillDemoPattern (bank->patterns[0]);
    fillChannelTestPattern (bank->patterns[numPatterns - 1]);
    return bank;
}

//==============================================================================
namespace
{
constexpr std::uint8_t magic[4] = { 'R', 'A', 'P', 'B' };
constexpr std::uint8_t formatVersion = 4;   // 2: trig conditions, scenes and the song; 3: the arrangement; 4: its start

struct Writer
{
    std::vector<std::uint8_t>& out;
    void u8 (int v)  { out.push_back ((std::uint8_t) v); }
    void u16 (int v) { u8 (v & 0xff); u8 ((v >> 8) & 0xff); }
};

struct Reader
{
    const std::uint8_t* data;
    std::size_t size, pos = 0;
    bool ok = true;

    int u8()
    {
        if (pos >= size) { ok = false; return 0; }
        return data[pos++];
    }
    int u16() { const int lo = u8(); return lo | (u8() << 8); }
    int s8()  { const int v = u8(); return v > 127 ? v - 256 : v; }
};
} // namespace

std::vector<std::uint8_t> serialise (const Bank& bank)
{
    std::vector<std::uint8_t> out;
    out.reserve (4096);
    Writer w { out };

    for (auto m : magic)
        w.u8 (m);
    w.u8 (formatVersion);
    w.u8 (numPatterns);
    w.u8 (maxChannels);

    const Step blank {};
    for (const auto& p : bank.patterns)
    {
        w.u8 (p.swing);
        w.u16 (p.changeLength);
        for (const auto& t : p.tracks)
        {
            w.u8 (t.length);
            w.u8 (t.speed);
            const auto used = (int) std::count_if (t.steps.begin(), t.steps.end(), [&blank] (const Step& s) { return s != blank; });
            w.u8 (used);
            for (int i = 0; i < maxSteps; ++i)
            {
                const auto& s = t.steps[(size_t) i];
                if (s == blank)
                    continue;
                w.u8 (i);
                w.u8 (s.flags); w.u8 (s.note); w.u8 (s.velocity); w.u8 (s.probability); w.u8 (s.length);
                w.u8 ((std::uint8_t) s.micro); w.u8 (s.retrigs); w.u8 (s.retrigRate); w.u8 (s.condition);
                const auto locks = (int) std::count_if (s.locks.begin(), s.locks.end(), [] (const Lock& l) { return l.active(); });
                w.u8 (locks);
                for (const auto& l : s.locks)
                    if (l.active())
                    {
                        w.u8 (l.param);
                        w.u16 (l.value);
                    }
            }
        }
    }

    // Scenes (only the stored ones), then the song.
    w.u8 (numParams);
    w.u8 ((int) std::count_if (bank.scenes.begin(), bank.scenes.end(), [] (const Scene& sc) { return sc.stored; }));
    for (int i = 0; i < numScenes; ++i)
    {
        const auto& sc = bank.scenes[(size_t) i];
        if (! sc.stored)
            continue;
        w.u8 (i);
        for (const auto& channel : sc.values)
            for (const auto v : channel)
                w.u16 (v);
    }
    w.u8 (bank.songLength);
    for (int i = 0; i < bank.songLength; ++i)
    {
        w.u8 (bank.song[(size_t) i].pattern);
        w.u8 (bank.song[(size_t) i].repeats);
    }

    // The arrangement: its length, then every channel's bars (pattern + 1, 0 for none).
    const auto& a = bank.arrangement;
    w.u8 (a.length);
    for (const auto& row : a.cells)
        for (int b = 0; b < a.length; ++b)
            w.u8 (row[(size_t) b] + 1);
    w.u8 (a.start);
    return out;
}

bool deserialise (const std::uint8_t* data, std::size_t size, Bank& out)
{
    if (data == nullptr || size < 7 || ! std::equal (magic, magic + 4, data))
        return false;

    Reader r { data, size };
    r.pos = 4;
    const int version = r.u8();
    if (version < 1 || version > formatVersion)
        return false;
    const int patterns = r.u8(), channels = r.u8();
    if (! r.ok || patterns < 1 || patterns > 64 || channels < 1 || channels > 64)
        return false;

    auto bank = std::make_unique<Bank>();
    for (auto& p : bank->patterns)
        p.clear();

    for (int pi = 0; pi < patterns && r.ok; ++pi)
    {
        Pattern scratch;
        auto& p = pi < numPatterns ? bank->patterns[(size_t) pi] : scratch;
        p.swing = (std::uint8_t) std::clamp (r.u8(), 50, 75);
        p.changeLength = (std::uint16_t) std::clamp (r.u16(), 1, 1024);

        for (int ci = 0; ci < channels && r.ok; ++ci)
        {
            Track ignored;
            auto& t = ci < maxChannels ? p.tracks[(size_t) ci] : ignored;
            t.length = (std::uint8_t) std::clamp (r.u8(), 1, maxSteps);
            t.speed = (std::uint8_t) std::clamp (r.u8(), 0, numSpeeds - 1);
            const int used = r.u8();
            for (int k = 0; k < used && r.ok; ++k)
            {
                const int index = r.u8();
                Step s;
                s.flags = (std::uint8_t) (r.u8() & 7);
                s.note = (std::uint8_t) std::clamp (r.u8(), 0, 127);
                s.velocity = (std::uint8_t) std::clamp (r.u8(), 1, 127);
                s.probability = (std::uint8_t) std::clamp (r.u8(), 0, 100);
                s.length = (std::uint8_t) std::max (1, r.u8());
                s.micro = (std::int8_t) std::clamp (r.s8(), -maxMicro, maxMicro);
                s.retrigs = (std::uint8_t) std::clamp (r.u8(), 0, maxRetrigs);
                s.retrigRate = (std::uint8_t) std::clamp (r.u8(), 0, numRetrigRates - 1);
                if (version >= 2)
                    s.condition = (std::uint8_t) std::clamp (r.u8(), 0, numConditions - 1);
                const int locks = r.u8();
                for (int li = 0; li < locks && r.ok; ++li)
                {
                    const int param = r.u8();
                    const int value = r.u16();
                    if (li < maxLocks && param < numParams)
                        s.locks[(size_t) li] = { (std::uint8_t) param, (std::uint16_t) value };
                }
                if (index < maxSteps)
                    t.steps[(size_t) index] = s;
            }
        }
    }

    if (version >= 2 && r.ok)
    {
        const int params = r.u8(), scenes = r.u8();
        for (int k = 0; k < scenes && r.ok; ++k)
        {
            const int index = r.u8();
            Scene sc;
            sc.stored = true;
            for (int c = 0; c < channels; ++c)
                for (int p = 0; p < params; ++p)
                {
                    const int v = r.u16();
                    if (c < maxChannels && p < numParams)
                        sc.values[(size_t) c][(size_t) p] = (std::uint16_t) v;
                }
            if (index < numScenes)
                bank->scenes[(size_t) index] = sc;
        }
        bank->songLength = (std::uint8_t) std::min (r.u8(), maxSongEntries);
        for (int i = 0; i < bank->songLength && r.ok; ++i)
        {
            bank->song[(size_t) i].pattern = (std::uint8_t) std::clamp (r.u8(), 0, numPatterns - 1);
            bank->song[(size_t) i].repeats = (std::uint8_t) std::clamp (r.u8(), 1, 64);
        }
    }

    if (version >= 3 && r.ok)
    {
        auto& a = bank->arrangement;
        const int length = r.u8();
        a.length = (std::uint8_t) std::min (length, maxArrangeBars);
        for (int c = 0; c < channels && r.ok; ++c)
            for (int b = 0; b < length; ++b)
            {
                const int v = r.u8() - 1;
                if (c < maxChannels && b < maxArrangeBars)
                    a.cells[(size_t) c][(size_t) b] = (std::int8_t) (v >= 0 && v < numPatterns ? v : -1);
            }
        if (version >= 4 && r.ok)
            a.start = (std::uint8_t) std::clamp (r.u8(), 0, maxArrangeBars - 1);
    }

    if (! r.ok)
        return false;

    out = *bank;
    return true;
}

} // namespace oap::groovebox
