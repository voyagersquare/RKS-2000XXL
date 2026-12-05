#include "DefaultKit.h"

#include <cmath>
#include <functional>

namespace rks
{
namespace
{
constexpr double sr = 44100.0;
constexpr float twoPi = juce::MathConstants<float>::twoPi;

struct Noise
{
    uint32_t s = 0x12345678u;
    float next() noexcept
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) (s & 0xffffff) / (float) 0x7fffff - 1.0f;
    }
};

Sample make (const char* name, double seconds, const std::function<float (double t, Noise&)>& fn)
{
    Sample s;
    s.name = name;
    s.sampleRate = sr;
    const int n = (int) (seconds * sr);
    s.data.setSize (1, n);
    Noise noise;
    auto* d = s.data.getWritePointer (0);
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        d[i] = fn (i / sr, noise);
        peak = juce::jmax (peak, std::abs (d[i]));
    }
    if (peak > 0.0f)
        s.data.applyGain (0.89f / peak);
    // 16-bit quantisation, like the original hardware
    for (int i = 0; i < n; ++i)
        d[i] = std::round (d[i] * 32767.0f) / 32767.0f;
    s.end = n;
    return s;
}

float expEnv (double t, double tau) { return (float) std::exp (-t / tau); }

// one-pole high-pass for metallic/noise sounds
struct HP { float a, x1 = 0, y1 = 0; explicit HP (float fc) : a ((float) std::exp (-twoPi * fc / sr)) {}
            float operator() (float x) { const float y = a * (y1 + x - x1); x1 = x; y1 = y; return y; } };

float metal (double t)
{
    static const float f[] = { 205.3f, 369.6f, 304.4f, 522.7f, 540.0f, 800.0f };
    float s = 0;
    for (float x : f)
        s += (std::fmod ((float) t * x * 1.7f, 1.0f) < 0.5f ? 1.0f : -1.0f);
    return s / 6.0f;
}
} // namespace

void loadDefaultKit (Sampler& sampler)
{
    std::vector<Sample> kit;

    kit.push_back (make ("KICK", 0.6, [] (double t, Noise&) {
        const double f = 48.0 + 110.0 * std::exp (-t / 0.035);
        const double ph = twoPi * (48.0 * t + 110.0 * 0.035 * (1.0 - std::exp (-t / 0.035)));
        (void) f;
        return (float) std::tanh (1.6 * std::sin (ph)) * expEnv (t, 0.18) + (t < 0.002 ? 0.4f : 0.0f);
    }));
    kit.push_back (make ("SNARE", 0.4, [hp = HP (900.0f)] (double t, Noise& n) mutable {
        const float body = (float) std::sin (twoPi * 185.0 * t) * expEnv (t, 0.05);
        return 0.6f * body + hp (n.next()) * expEnv (t, 0.12);
    }));
    kit.push_back (make ("HAT CL", 0.12, [hp = HP (7000.0f)] (double t, Noise& n) mutable {
        return hp (0.6f * n.next() + 0.4f * metal (t)) * expEnv (t, 0.025);
    }));
    kit.push_back (make ("HAT OP", 0.7, [hp = HP (6500.0f)] (double t, Noise& n) mutable {
        return hp (0.6f * n.next() + 0.4f * metal (t)) * expEnv (t, 0.22);
    }));
    kit.push_back (make ("CLAP", 0.45, [hp = HP (1200.0f)] (double t, Noise& n) mutable {
        float e = 0;
        for (double o : { 0.0, 0.011, 0.022 })
            if (t >= o) e = juce::jmax (e, expEnv (t - o, 0.008));
        e = juce::jmax (e, t > 0.03 ? expEnv (t - 0.03, 0.11) * 0.7f : 0.0f);
        return hp (n.next()) * e;
    }));
    kit.push_back (make ("RIM", 0.12, [] (double t, Noise&) {
        return (float) (std::sin (twoPi * 1700.0 * t) + 0.6 * std::sin (twoPi * 470.0 * t)) * expEnv (t, 0.012);
    }));
    const std::pair<const char*, double> toms[] { { "TOM LO", 95.0 }, { "TOM MID", 140.0 }, { "TOM HI", 200.0 } };
    for (const auto& [nm, f0] : toms)
    {
        const double f = f0;
        kit.push_back (make (nm, 0.6, [f] (double t, Noise& n) {
            const double ph = twoPi * (f * t + f * 0.5 * 0.05 * (1.0 - std::exp (-t / 0.05)));
            return (float) std::sin (ph) * expEnv (t, 0.2) + 0.05f * n.next() * expEnv (t, 0.01);
        }));
    }
    kit.push_back (make ("CRASH", 1.8, [hp = HP (4000.0f)] (double t, Noise& n) mutable {
        return hp (0.7f * n.next() + 0.3f * metal (t * 1.3)) * expEnv (t, 0.6);
    }));
    kit.push_back (make ("RIDE", 1.4, [hp = HP (3000.0f)] (double t, Noise& n) mutable {
        return hp (0.25f * n.next() + 0.75f * metal (t * 2.1)) * expEnv (t, 0.5)
             + 0.3f * (float) std::sin (twoPi * 3200.0 * t) * expEnv (t, 0.3);
    }));
    kit.push_back (make ("COWBELL", 0.35, [] (double t, Noise&) {
        const float a = std::fmod ((float) t * 545.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
        const float b = std::fmod ((float) t * 815.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
        return (a + b) * 0.5f * expEnv (t, 0.08);
    }));
    kit.push_back (make ("SHAKER", 0.18, [hp = HP (5000.0f)] (double t, Noise& n) mutable {
        const float e = (float) (t < 0.03 ? t / 0.03 : std::exp (-(t - 0.03) / 0.04));
        return hp (n.next()) * e;
    }));
    kit.push_back (make ("BASS", 0.9, [] (double t, Noise&) {
        const double f = 55.0;
        return (float) std::tanh (2.0 * std::sin (twoPi * f * t) + 0.5 * std::sin (twoPi * 2 * f * t)) * expEnv (t, 0.4);
    }));
    kit.push_back (make ("ZAP", 0.3, [] (double t, Noise&) {
        const double ph = twoPi * (80.0 * t + 1500.0 * 0.03 * (1.0 - std::exp (-t / 0.03)));
        return (float) std::sin (ph) * expEnv (t, 0.09);
    }));

    // bank A, pads A01..A16 -> default notes of those pads
    auto& pgm = sampler.getProgram (0);
    pgm.name = "NewPgm-A";
    for (size_t i = 0; i < kit.size() && i < 16; ++i)
    {
        const int idx = sampler.addSound (std::move (kit[i]));
        if (auto* np = pgm.forNote (pgm.padNote[i]))
        {
            np->sampleIndex = idx;
            np->decay = 5;
        }
    }
    // open hat is cut by the closed hat (pad A03 cuts A04's sound, like a real kit)
    if (auto* np = pgm.forNote (pgm.padNote[2])) np->muteGroup = 1;
    if (auto* np = pgm.forNote (pgm.padNote[3])) np->muteGroup = 1;
}

} // namespace rks
