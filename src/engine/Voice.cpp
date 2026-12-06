#include "Voice.h"

#include <cmath>

namespace rks
{

// Envelope time curves. 0..100 on the panel -> seconds. Exponential-ish so that the
// low range (drums) has fine resolution. TODO: measure against a real unit.
double Voice::attackSeconds (int v)
{
    const double x = juce::jlimit (0, 100, v) / 100.0;
    return x <= 0.0 ? 0.0 : 0.001 + 3.0 * x * x * x;
}

double Voice::decaySeconds (int v)
{
    const double x = juce::jlimit (0, 100, v) / 100.0;
    return 0.002 + 6.0 * x * x * x;
}

float Voice::cutoffHz (float amount01) const
{
    // 0 -> 30 Hz, 1 -> 20 kHz, exponential
    const float a = juce::jlimit (0.0f, 1.0f, amount01);
    return 30.0f * std::pow (20000.0f / 30.0f, a);
}

void Voice::prepare (double sr)
{
    outRate = sr;
    active = false;
    stage = Stage::done;
}

void Voice::start (const StartInfo& info, uint64_t startOrder)
{
    startInfo = info;
    order = startOrder;
    const auto& s = *info.sample;

    // pitch: sample rate conversion + tune (sound tune + note tune)
    const double semis = (info.tune + s.tune) / 10.0;
    step = (s.sampleRate / outRate) * std::pow (2.0, semis / 12.0);
    pos = (double) juce::jlimit (0, juce::jmax (0, s.numFrames() - 1), s.start + juce::jmax (0, info.startOffset));

    // amplitude envelope
    const double att = attackSeconds (info.attack);
    attackInc = att <= 0.0 ? 1.0f : (float) (1.0 / (att * outRate));
    env = att <= 0.0 ? 1.0f : 0.0f;
    stage = att <= 0.0 ? Stage::sustain : Stage::attack;

    const double dec = decaySeconds (info.decay);
    // exponential decay reaching -60 dB after `dec` seconds
    decayMul = (float) std::exp (std::log (0.001) / (dec * outRate));
    releaseMul = (float) std::exp (std::log (0.001) / (0.004 * outRate)); // 4 ms

    const int end = juce::jlimit (0, s.numFrames(), s.end > 0 ? s.end : s.numFrames());
    if (info.decayMode == DecayMode::end)
        decayStartPos = juce::jmax ((double) s.start, end - dec * s.sampleRate * std::pow (2.0, semis / 12.0));
    else
        decayStartPos = -1.0; // START mode: decay right after the attack

    // filter
    const float vel01 = info.velocity / 127.0f;
    baseCutoff01 = info.filterFreq / 100.0f
                 - (1.0f - vel01) * (info.velToFilter / 100.0f) * 0.5f;
    res01 = info.filterRes / 15.0f;
    filterOn = baseCutoff01 < 0.999f || info.filterEnvAmount > 0;
    ic1[0] = ic1[1] = ic2[0] = ic2[1] = 0.0f;

    const double fa = attackSeconds (info.filterAttack);
    fAttackInc = fa <= 0.0 ? 1.0f : (float) (1.0 / (fa * outRate));
    fEnv = fa <= 0.0 ? 1.0f : 0.0f;
    fAttacking = fa > 0.0;
    fDecayMul = (float) std::exp (std::log (0.001) / (decaySeconds (info.filterDecay) * outRate));

    // level: MIDI volume, velocity sensitivity and the sound's level
    const float velGain = 1.0f - (info.velToLevel / 100.0f) * (1.0f - vel01);
    gain = (info.level / 100.0f) * velGain * (s.level / 100.0f);

    active = true;
}

void Voice::noteOff()
{
    if (active && startInfo.overlap == VoiceOverlap::noteOff && stage != Stage::release)
        stage = Stage::decay;
}

void Voice::quickRelease()
{
    if (active)
        stage = Stage::release;
}

void Voice::renderAdd (float* left, float* right, int numFrames, bool vintage)
{
    if (! active)
        return;

    const auto& s = *startInfo.sample;
    const float* chL = s.data.getReadPointer (0);
    const float* chR = s.data.getReadPointer (s.isStereo() ? 1 : 0);
    const int end = juce::jlimit (1, s.numFrames(), s.end > 0 ? s.end : s.numFrames());
    const int loopTo = juce::jlimit (0, end - 1, s.loopTo);

    for (int i = 0; i < numFrames; ++i)
    {
        if (pos >= end - 1)
        {
            if (s.loop && end - 1 > loopTo)
                pos = loopTo + std::fmod (pos - loopTo, (double) (end - 1 - loopTo));
            else
            {
                active = false;
                break;
            }
        }

        // ---- amplitude envelope
        switch (stage)
        {
            case Stage::attack:
                env += attackInc;
                if (env >= 1.0f) { env = 1.0f; stage = Stage::sustain; }
                break;
            case Stage::sustain:
                if (startInfo.overlap != VoiceOverlap::noteOff || s.loop)
                {
                    if (decayStartPos < 0.0 || (! s.loop && pos >= decayStartPos))
                        stage = Stage::decay;
                }
                break;
            case Stage::decay:
                env *= decayMul;
                break;
            case Stage::release:
                env *= releaseMul;
                break;
            case Stage::done:
                break;
        }

        if (env < 0.0001f && (stage == Stage::decay || stage == Stage::release))
        {
            active = false;
            stage = Stage::done;
            break;
        }

        // ---- 4-point Hermite interpolation
        const int i1 = (int) pos;
        const float t = (float) (pos - i1);
        const int i0 = juce::jmax (0, i1 - 1);
        const int i2 = juce::jmin (s.numFrames() - 1, i1 + 1);
        const int i3 = juce::jmin (s.numFrames() - 1, i1 + 2);

        auto hermite = [t] (float y0, float y1, float y2, float y3)
        {
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * t + c2) * t + c1) * t + y1;
        };

        float l, r;
        if (vintage)
        {
            // the sound as 16-bit words, read with straight-line interpolation
            auto w16 = [] (float v) { return std::round (juce::jlimit (-1.0f, 1.0f, v) * 32767.0f) / 32767.0f; };
            l = w16 (chL[i1]) + (w16 (chL[i2]) - w16 (chL[i1])) * t;
            r = s.isStereo() ? w16 (chR[i1]) + (w16 (chR[i2]) - w16 (chR[i1])) * t : l;
        }
        else
        {
            l = hermite (chL[i0], chL[i1], chL[i2], chL[i3]);
            r = s.isStereo() ? hermite (chR[i0], chR[i1], chR[i2], chR[i3]) : l;
        }

        // ---- filter (TPT state variable, low-pass, 12 dB/oct)
        if (filterOn)
        {
            if (fAttacking)
            {
                fEnv += fAttackInc;
                if (fEnv >= 1.0f) { fEnv = 1.0f; fAttacking = false; }
            }
            else
                fEnv *= fDecayMul;

            const float c01 = baseCutoff01 + fEnv * (startInfo.filterEnvAmount / 100.0f) * (1.0f - baseCutoff01);
            const float fc = juce::jmin (cutoffHz (c01), (float) outRate * 0.45f);
            const float g = std::tan (juce::MathConstants<float>::pi * fc / (float) outRate);
            const float k = 2.0f - 1.9f * res01; // damping: 2 (no resonance) .. 0.1
            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            const float a3 = g * a2;

            float* xs[2] = { &l, &r };
            for (int c = 0; c < 2; ++c)
            {
                const float v0 = *xs[c];
                const float v3 = v0 - ic2[c];
                const float v1 = a1 * ic1[c] + a2 * v3;
                const float v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
                ic1[c] = 2.0f * v1 - ic1[c];
                ic2[c] = 2.0f * v2 - ic2[c];
                *xs[c] = v2;
            }
        }

        left[i] += l * env * gain;
        right[i] += r * env * gain;
        pos += step;
    }
}

} // namespace rks
