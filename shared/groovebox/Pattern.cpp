#include "Pattern.h"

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
        && locks == o.locks;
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
    for (int c = 0; c < activeChannels; ++c)
        trig (p.tracks[(size_t) c], 2 * c, defaultNote (c), 102);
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
constexpr std::uint8_t formatVersion = 1;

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
                w.u8 ((std::uint8_t) s.micro); w.u8 (s.retrigs); w.u8 (s.retrigRate);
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
    return out;
}

bool deserialise (const std::uint8_t* data, std::size_t size, Bank& out)
{
    if (data == nullptr || size < 7 || ! std::equal (magic, magic + 4, data))
        return false;

    Reader r { data, size };
    r.pos = 4;
    if (r.u8() != formatVersion)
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

    if (! r.ok)
        return false;

    out = *bank;
    return true;
}

} // namespace oap::groovebox
