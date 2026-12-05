#include "Effects.h"

#include <cmath>
#include <vector>

namespace rks
{

namespace
{
constexpr float pi = juce::MathConstants<float>::pi;
constexpr float twoPi = juce::MathConstants<float>::twoPi;

const int frequencies[numFxFrequencies] = { 20, 25, 32, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800,
                                            1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };

const FxParamInfo infos[fxNumParams] = {
    { "distOn", 0, 1, 0 }, { "filtOn", 0, 1, 0 }, { "modOn", 0, 1, 0 }, { "echoOn", 0, 1, 0 }, { "revOn", 0, 1, 1 }, { "mixOn", 0, 1, 1 },
    { "direct", 0, 1, 1 }, { "patch", 0, 2, 0 }, { "output", 0, 4, 0 }, { "distLev", 0, 99, 50 }, { "distPan", -50, 50, 0 },
    { "modLev", 0, 99, 50 }, { "modPan", -50, 50, 0 }, { "modWid", 0, 99, 99 }, { "revLev", 0, 99, 40 }, { "revPan", -50, 50, 0 },
    { "distGain", 0, 99, 0 }, { "distLevel", 0, 99, 99 }, { "ringFreq", 1, 5000, 2000 }, { "ringDepth", 0, 100, 0 },
    { "highFreq", 0, 30, 27 }, { "highGain", -12, 12, 0 }, { "mid1Freq", 0, 30, 22 }, { "mid1Gain", -12, 12, 0 }, { "mid1Q", 1, 99, 50 },
    { "mid1ModSpeed", 0, 100, 20 }, { "mid1ModDepth", 0, 99, 0 }, { "mid2Freq", 0, 30, 12 }, { "mid2Gain", -12, 12, 0 }, { "mid2Q", 1, 99, 50 },
    { "mid2ModSpeed", 0, 100, 5 }, { "mid2ModDepth", 0, 99, 0 }, { "lowFreq", 0, 30, 7 }, { "lowGain", -12, 12, 0 },
    { "modType", 0, 6, 2 }, { "modSpeed", 1, 100, 15 }, { "modDepth", 0, 99, 25 }, { "modFeedback", -99, 99, 0 },
    { "rotSpeed1", 1, 100, 5 }, { "rotAccel", 1, 100, 20 }, { "rotSpeed2", 1, 100, 65 }, { "rotCtrl", 0, 127, 1 },
    { "apSpeed", 1, 100, 5 }, { "apDepth", 0, 99, 99 }, { "apMode", 0, 3, 0 },
    { "pitchL", -1200, 1200, 5 }, { "pitchR", -1200, 1200, -5 }, { "pitchDlyL", 0, 335, 0 }, { "pitchDlyR", 0, 335, 0 },
    { "pitchFbL", 0, 99, 0 }, { "pitchFbR", 0, 99, 0 },
    { "echoType", 0, 3, 3 }, { "echoFbL", 0, 99, 30 }, { "echoFbR", 0, 99, 30 }, { "echoDlyL", 0, 670, 335 }, { "echoDlyR", 0, 670, 335 },
    { "echoHfL", 0, 30, 30 }, { "echoHfR", 0, 30, 30 }, { "echoOffset", -100, 100, 0 },
    { "revType", 0, 6, 0 }, { "revPredelay", 0, 300, 50 }, { "revTime", 0, 99, 51 }, { "revDiffuse", 0, 99, 90 },
    { "revNear", 0, 99, 35 }, { "revLf", 0, 30, 0 }, { "revHf", 0, 30, 28 },
    { "revInput", 0, 4, 0 },
};

// ---- building blocks
struct Delay
{
    std::vector<float> buf;
    int mask = 0, w = 0;
    void prepare (int maxSamples)
    {
        int size = 1;
        while (size < maxSamples + 4) size <<= 1;
        buf.assign ((size_t) size, 0.0f);
        mask = size - 1;
        w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    // d samples ago (d >= 1)
    float read (float d) const
    {
        const float rp = (float) w - juce::jmax (1.0f, d);
        const int i = (int) std::floor (rp);
        const float f = rp - (float) i;
        const float a = buf[(size_t) (i & mask)], b = buf[(size_t) ((i + 1) & mask)];
        return a + (b - a) * f;
    }
    float readInt (int d) const { return buf[(size_t) ((w - juce::jmax (1, d)) & mask)]; }
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] {}, z2[2] {};
    // RBJ cookbook: 0 low shelf, 1 peak, 2 high shelf
    void set (int kind, double sr, double f, double gainDb, double q)
    {
        f = juce::jlimit (10.0, sr * 0.45, f);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = 2.0 * juce::MathConstants<double>::pi * f / sr;
        const double cw = std::cos (w0), sw = std::sin (w0);
        double B0, B1, B2, A0, A1, A2;
        if (kind == 1)
        {
            const double alpha = sw / (2.0 * q);
            B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A;
            A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A;
        }
        else
        {
            const double alpha = sw / 2.0 * std::sqrt (2.0);
            const double s = 2.0 * std::sqrt (A) * alpha;
            if (kind == 0)
            {
                B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s;
            }
            else
            {
                B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s;
            }
        }
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }
    float process (float x, int c)
    {
        const float y = b0 * x + z1[c];
        z1[c] = b1 * x - a1 * y + z2[c];
        z2[c] = b2 * x - a2 * y;
        return y;
    }
    void clear() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }
};

float onePoleCoef (double sr, double hz) { return (float) std::exp (-2.0 * juce::MathConstants<double>::pi * hz / sr); }

void panGains (int pan, float& l, float& r)
{
    // balance: MID = both full, L50 = left only
    l = juce::jmin (1.0f, 1.0f - pan / 50.0f);
    r = juce::jmin (1.0f, 1.0f + pan / 50.0f);
}

// ---- reverb (comb + all-pass network), gated and reverse variants
struct Reverb
{
    static constexpr int numCombs = 8, numAp = 4;
    static constexpr int combTune[numCombs] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
    static constexpr int apTune[numAp] = { 556, 441, 341, 225 };
    double sr = 44100.0;
    Delay comb[2][numCombs], ap[2][numAp], pre, rev;
    float combLp[2][numCombs] {};
    float lfState[2] {}, gateEnv = 0.0f, gateGain = 0.0f;
    int gateHold = 0;

    void prepare (double rate)
    {
        sr = rate;
        const double k = sr / 44100.0;
        for (int c = 0; c < 2; ++c)
        {
            for (int i = 0; i < numCombs; ++i) comb[c][i].prepare ((int) ((combTune[i] + 23) * k * 1.6) + 8);
            for (int i = 0; i < numAp; ++i) ap[c][i].prepare ((int) ((apTune[i] + 23) * k) + 8);
        }
        pre.prepare ((int) (0.35 * sr) + 8);
        rev.prepare ((int) (1.2 * sr) + 8);
        clear();
    }
    void clear()
    {
        for (auto& c : comb) for (auto& d : c) d.clear();
        for (auto& c : ap) for (auto& d : c) d.clear();
        pre.clear(); rev.clear();
        std::fill (&combLp[0][0], &combLp[0][0] + 2 * numCombs, 0.0f);
        lfState[0] = lfState[1] = 0.0f;
        gateEnv = gateGain = 0.0f;
        gateHold = 0;
    }

    // mono in, stereo wet out
    void process (const FxSettings& p, const float* in, float* outL, float* outR, int n)
    {
        const auto type = (RevType) p.get (fxRevType);
        const double k = sr / 44100.0;
        static constexpr float sizes[7] = { 1.0f, 0.75f, 0.6f, 0.4f, 0.7f, 0.7f, 0.5f };
        const float size = sizes[(int) type];
        const float time = p.get (fxRevTime) / 99.0f;
        const float fb = juce::jlimit (0.0f, 0.985f, 0.6f + 0.385f * time * (0.7f + 0.3f * size));
        const float damp = onePoleCoef (sr, fxFrequency (p.get (fxRevHf)));
        const float lfCoef = onePoleCoef (sr, fxFrequency (p.get (fxRevLf)));
        const float apg = 0.3f + 0.4f * p.get (fxRevDiffuse) / 99.0f;
        const float near = p.get (fxRevNear) / 99.0f;
        const int preD = juce::jmax (1, (int) (p.get (fxRevPredelay) * 0.001 * sr));
        const bool gated = type == RevType::gated1 || type == RevType::gated2;
        const int gateLen = (int) ((0.05 + 0.6 * time) * sr);
        const float gateRelease = onePoleCoef (sr, type == RevType::gated1 ? 30.0 : 400.0);
        static constexpr float erTimes[6] = { 0.0071f, 0.0113f, 0.0167f, 0.0223f, 0.0297f, 0.0389f };

        for (int i = 0; i < n; ++i)
        {
            pre.push (in[i] * 0.2f);
            const float x = pre.readInt (preD);
            float l = 0.0f, r = 0.0f;
            if (type == RevType::reverse)
            {
                // taps growing louder with their delay: the reverb swells into the next hit
                rev.push (x);
                const int len = (int) ((0.08 + 0.9 * time) * sr);
                constexpr int taps = 24;
                for (int t = 1; t <= taps; ++t)
                {
                    const float g = (float) t / taps;
                    const int d = len * t / taps;
                    l += rev.readInt (d + (t & 1) * 37) * g;
                    r += rev.readInt (d + ((t + 1) & 1) * 41) * g;
                }
                l *= 0.25f; r *= 0.25f;
            }
            else
            {
                for (int c = 0; c < 2; ++c)
                {
                    float sum = 0.0f;
                    for (int j = 0; j < numCombs; ++j)
                    {
                        const int d = (int) ((combTune[j] + c * 23) * k * size);
                        const float y = comb[c][j].readInt (d);
                        combLp[c][j] = y * (1.0f - damp) + combLp[c][j] * damp;
                        comb[c][j].push (x + combLp[c][j] * fb);
                        sum += y;
                    }
                    (c == 0 ? l : r) = sum;
                }
            }
            // diffusion
            for (int c = 0; c < 2; ++c)
            {
                float v = c == 0 ? l : r;
                for (int j = 0; j < numAp; ++j)
                {
                    const int d = (int) ((apTune[j] + c * 23) * k);
                    const float bo = ap[c][j].readInt (d);
                    ap[c][j].push (v + bo * apg);
                    v = bo - v * apg;
                }
                (c == 0 ? l : r) = v;
            }
            // early reflections (Near:): close sources have strong, early reflections
            float er = 0.0f;
            for (int t = 0; t < 6; ++t)
                er += pre.readInt (preD + (int) (erTimes[t] * sr * (0.5f + size))) * (1.0f - t * 0.12f);
            l = l * (1.0f - 0.5f * near) + er * near * 1.5f;
            r = r * (1.0f - 0.5f * near) + er * near * 1.5f;

            if (gated)
            {
                const float a = std::abs (in[i]);
                gateEnv = juce::jmax (a, gateEnv * 0.9995f);
                if (gateEnv > 0.02f) gateHold = gateLen;
                const float target = gateHold > 0 ? 1.0f : 0.0f;
                if (gateHold > 0) --gateHold;
                gateGain = target > gateGain ? target : gateGain * gateRelease;
                l *= gateGain; r *= gateGain;
            }
            // LF damping (one-pole high-pass)
            lfState[0] = l * (1.0f - lfCoef) + lfState[0] * lfCoef;
            lfState[1] = r * (1.0f - lfCoef) + lfState[1] * lfCoef;
            outL[i] = l - lfState[0];
            outR[i] = r - lfState[1];
        }
    }
};

// ---- multi-effect
struct Multi
{
    double sr = 44100.0;
    double ringPhase = 0.0, lfo = 0.0, m1Lfo = 0.0, m2Lfo = 0.0, apLfo = 0.0, rotPhase = 0.0;
    float rotSpeed = 0.5f;
    Biquad hi, mid1, mid2, lo;
    int coefCountdown = 0;
    Delay modDl[2], echo[2], psDl[2];
    float modFb[2] {}, echoLp[2] {};
    float apState[2][6] {}, apFb[2] {};
    double psPhase[2] {};
    Reverb reverb;
    std::vector<float> tmpIn, tapA[2], tapB[2], tapC[2], revIn;

    void prepare (double rate, int maxBlock)
    {
        sr = rate;
        for (int c = 0; c < 2; ++c)
        {
            modDl[c].prepare ((int) (0.05 * sr));
            echo[c].prepare ((int) (1.4 * sr));
            psDl[c].prepare ((int) (0.45 * sr));
            tapA[c].assign ((size_t) maxBlock, 0.0f);
            tapB[c].assign ((size_t) maxBlock, 0.0f);
            tapC[c].assign ((size_t) maxBlock, 0.0f);
        }
        revIn.assign ((size_t) maxBlock, 0.0f);
        reverb.prepare (sr);
        clear();
    }
    void clear()
    {
        for (int c = 0; c < 2; ++c) { modDl[c].clear(); echo[c].clear(); psDl[c].clear(); modFb[c] = echoLp[c] = apFb[c] = 0.0f; }
        std::fill (&apState[0][0], &apState[0][0] + 12, 0.0f);
        hi.clear(); mid1.clear(); mid2.clear(); lo.clear();
        reverb.clear();
    }

    void dist (const FxSettings& p, float& l, float& r)
    {
        const float g = 1.0f + p.get (fxDistGain) * 0.4f;
        if (p.get (fxDistGain) > 0)
        {
            const float norm = 1.0f / std::tanh (g * 0.5f + 0.5f);
            l = std::tanh (l * g) * norm * 0.5f;
            r = std::tanh (r * g) * norm * 0.5f;
        }
        l *= p.get (fxDistLevel) / 99.0f;
        r *= p.get (fxDistLevel) / 99.0f;
        const float depth = p.get (fxRingDepth) / 100.0f;
        if (depth > 0.0f)
        {
            const float m = (float) std::sin (ringPhase);
            l *= 1.0f - depth + depth * m;
            r *= 1.0f - depth + depth * m;
        }
        ringPhase += twoPi * p.get (fxRingFreq) / sr;
        if (ringPhase > twoPi) ringPhase -= twoPi;
    }

    void updateFilter (const FxSettings& p)
    {
        // middle bands swept by their F-MOD LFOs
        const double s1 = std::sin (m1Lfo), s2 = std::sin (m2Lfo);
        const double f1 = fxFrequency (p.get (fxMid1Freq)) * std::pow (2.0, 2.0 * s1 * p.get (fxMid1ModDepth) / 99.0);
        const double f2 = fxFrequency (p.get (fxMid2Freq)) * std::pow (2.0, 2.0 * s2 * p.get (fxMid2ModDepth) / 99.0);
        hi.set (2, sr, fxFrequency (p.get (fxHighFreq)), p.get (fxHighGain), 0.7);
        mid1.set (1, sr, f1, p.get (fxMid1Gain), 0.3 + (100 - p.get (fxMid1Q)) / 10.0);
        mid2.set (1, sr, f2, p.get (fxMid2Gain), 0.3 + (100 - p.get (fxMid2Q)) / 10.0);
        lo.set (0, sr, fxFrequency (p.get (fxLowFreq)), p.get (fxLowGain), 0.7);
    }

    void filt (const FxSettings& p, float& l, float& r)
    {
        if (--coefCountdown <= 0)
        {
            updateFilter (p);
            coefCountdown = 32;
        }
        m1Lfo += twoPi * p.get (fxMid1ModSpeed) * 0.1 / sr;
        m2Lfo += twoPi * p.get (fxMid2ModSpeed) * 0.1 / sr;
        if (m1Lfo > twoPi) m1Lfo -= twoPi;
        if (m2Lfo > twoPi) m2Lfo -= twoPi;
        float* xs[2] = { &l, &r };
        for (int c = 0; c < 2; ++c)
            *xs[c] = lo.process (mid2.process (mid1.process (hi.process (*xs[c], c), c), c), c);
    }

    float pitchShift (int c, float x, int cents, float baseMs, float fb)
    {
        // two read heads sweeping a 40 ms window, cross-faded
        const double ratio = std::pow (2.0, cents / 1200.0);
        const double win = 0.04 * sr;
        const float base = (float) (baseMs * 0.001 * sr) + 2.0f;
        psPhase[c] += (1.0 - ratio) / win;
        psPhase[c] -= std::floor (psPhase[c]);
        float y = 0.0f;
        for (int h = 0; h < 2; ++h)
        {
            double ph = psPhase[c] + h * 0.5;
            ph -= std::floor (ph);
            const float g = (float) std::sin (ph * juce::MathConstants<double>::pi);
            y += psDl[c].read (base + (float) (ph * win)) * g * g;
        }
        psDl[c].push (x + y * fb);
        return y;
    }

    void mod (const FxSettings& p, const int* controllers, float& l, float& r)
    {
        const auto type = (ModType) p.get (fxModType);
        const float depth = p.get (fxModDepth) / 99.0f;
        const float fb = p.get (fxModFeedback) / 100.0f * 0.95f;
        const double speed = p.get (fxModSpeed) * 0.1;
        float in[2] = { l, r }, out[2] = { l, r };
        switch (type)
        {
            case ModType::phase:
            {
                lfo += twoPi * speed / sr;
                for (int c = 0; c < 2; ++c)
                {
                    const float s = (float) std::sin (lfo + c * pi * 0.5);
                    const float f = 300.0f * std::pow (2.0f, (s * 0.5f + 0.5f) * 3.5f * (0.2f + 0.8f * depth));
                    const float t = std::tan (pi * f / (float) sr);
                    const float a = (t - 1.0f) / (t + 1.0f);
                    float v = in[c] + apFb[c] * fb;
                    for (auto& st : apState[c])
                    {
                        const float y = a * v + st;
                        st = v - a * y;
                        v = y;
                    }
                    apFb[c] = v;
                    out[c] = (in[c] + v) * 0.6f;
                }
                break;
            }
            case ModType::flange:
            case ModType::chorus:
            {
                lfo += twoPi * speed / sr;
                const bool fl = type == ModType::flange;
                for (int c = 0; c < 2; ++c)
                {
                    const float s = (float) std::sin (lfo + c * pi * 0.5) * 0.5f + 0.5f;
                    const float ms = fl ? 0.3f + 4.0f * depth * s : 10.0f + 10.0f * depth * s;
                    const float d = modDl[c].read (ms * 0.001f * (float) sr);
                    modDl[c].push (in[c] + d * fb);
                    out[c] = (in[c] + d) * 0.7f;
                }
                break;
            }
            case ModType::rotary:
            {
                const bool fast = controllers != nullptr && controllers[p.get (fxRotCtrl) & 127] >= 64;
                const float target = (fast ? p.get (fxRotSpeed2) : p.get (fxRotSpeed1)) * 0.1f;
                const float accelS = juce::jmax (0.05f, p.get (fxRotAccel) * 0.1f);
                rotSpeed += (target - rotSpeed) / (accelS * (float) sr);
                rotPhase += twoPi * rotSpeed / sr;
                if (rotPhase > twoPi) rotPhase -= twoPi;
                const float s = (float) std::sin (rotPhase);
                const float mono = (in[0] + in[1]) * 0.5f;
                for (int c = 0; c < 2; ++c)
                {
                    const float side = c == 0 ? s : -s;
                    const float d = modDl[c].read ((1.0f + depth * 0.8f * (side * 0.5f + 0.5f)) * 0.001f * (float) sr);
                    modDl[c].push (mono);
                    out[c] = d * (1.0f + 0.6f * depth * side) * 0.8f;
                }
                break;
            }
            case ModType::fmodAutopan:
            {
                // F-MOD: vibrato with feedback, then AUTOPAN
                lfo += twoPi * speed / sr;
                const float s = (float) std::sin (lfo);
                for (int c = 0; c < 2; ++c)
                {
                    const float d = modDl[c].read ((5.0f + 4.0f * depth * s) * 0.001f * (float) sr);
                    modDl[c].push (in[c] + d * fb);
                    out[c] = depth > 0.0f ? d : in[c];
                }
                apLfo += twoPi * p.get (fxApSpeed) * 0.1 / sr;
                if (apLfo > twoPi) apLfo -= twoPi;
                const float a = (float) std::sin (apLfo), apd = p.get (fxApDepth) / 99.0f;
                switch (p.get (fxApMode))
                {
                    case 0: out[0] *= 1.0f - apd * (a * 0.5f + 0.5f); out[1] *= 1.0f - apd * (0.5f - a * 0.5f); break;
                    case 1: { const float g = 1.0f - apd * (0.5f - a * 0.5f); out[0] *= 1.0f - apd * (a * 0.5f + 0.5f); out[1] *= g; out[0] *= g; break; }
                    case 2: { const float g = 1.0f - apd * (a * 0.5f + 0.5f); out[1] *= 1.0f - apd * (0.5f - a * 0.5f); out[0] *= g; out[1] *= g; break; }
                    default: { const float g = 1.0f - apd * (a * 0.5f + 0.5f); out[0] *= g; out[1] *= g; break; }
                }
                break;
            }
            case ModType::pitchShift:
                out[0] = pitchShift (0, in[0], p.get (fxPitchL), 0.0f, 0.0f);
                out[1] = pitchShift (1, in[1], p.get (fxPitchR), 0.0f, 0.0f);
                break;
            case ModType::pitchFeedback:
                out[0] = pitchShift (0, in[0], p.get (fxPitchL), (float) p.get (fxPitchDlyL), p.get (fxPitchFbL) / 100.0f);
                out[1] = pitchShift (1, in[1], p.get (fxPitchR), (float) p.get (fxPitchDlyR), p.get (fxPitchFbR) / 100.0f);
                break;
        }
        if (lfo > twoPi) lfo -= twoPi;
        l = out[0];
        r = out[1];
    }

    void echoFx (const FxSettings& p, float& l, float& r)
    {
        const auto type = (EchoType) p.get (fxEchoType);
        const float msL = (float) p.get (fxEchoDlyL);
        const float off = p.get (fxEchoOffset) / 100.0f;
        auto samples = [this] (float ms) { return juce::jmax (1.0f, ms * 0.001f * (float) sr); };
        const float dampL = onePoleCoef (sr, fxFrequency (p.get (fxEchoHfL)));
        const float dampR = onePoleCoef (sr, fxFrequency (p.get (fxEchoHfR)));
        const float fbL = p.get (fxEchoFbL) / 100.0f, fbR = p.get (fxEchoFbR) / 100.0f;
        float wl = 0.0f, wr = 0.0f;
        switch (type)
        {
            case EchoType::monoLeft:
            case EchoType::monoLR:
            {
                const float in = type == EchoType::monoLeft ? l : (l + r) * 0.5f;
                const float d = echo[0].read (samples (msL));
                echoLp[0] = d * (1.0f - dampL) + echoLp[0] * dampL;
                echo[0].push (in + echoLp[0] * fbL);
                // L/R delay offset: the right side repeats a little later (or earlier)
                const float d2 = echo[0].read (samples (msL * (1.0f + std::abs (off))));
                wl = off >= 0.0f ? d : d2;
                wr = type == EchoType::monoLeft ? 0.0f : (off >= 0.0f ? d2 : d);
                if (std::abs (off) < 1.0e-6f) wr = type == EchoType::monoLeft ? 0.0f : d;
                break;
            }
            case EchoType::xover:
            {
                const float dl = echo[0].read (samples (msL * 0.5f));
                const float dr = echo[1].read (samples (msL * 0.5f * (1.0f + off)));
                echoLp[0] = dl * (1.0f - dampL) + echoLp[0] * dampL;
                echoLp[1] = dr * (1.0f - dampL) + echoLp[1] * dampL;
                echo[0].push (l + echoLp[1] * fbL);  // left and right swap on every repeat
                echo[1].push (r + echoLp[0] * fbL);
                wl = dl; wr = dr;
                break;
            }
            case EchoType::stereo:
            {
                const float dl = echo[0].read (samples (juce::jmin (335.0f, msL)));
                const float dr = echo[1].read (samples (juce::jmin (335.0f, (float) p.get (fxEchoDlyR))));
                echoLp[0] = dl * (1.0f - dampL) + echoLp[0] * dampL;
                echoLp[1] = dr * (1.0f - dampR) + echoLp[1] * dampR;
                echo[0].push (l + echoLp[0] * fbL);
                echo[1].push (r + echoLp[1] * fbR);
                wl = dl; wr = dr;
                break;
            }
        }
        l += wl;
        r += wr;
    }

    // in: the M send; taps A (dist/filter), B (mod/echo), C (reverb) for the outputs and the reverbs
    void process (const FxSettings& p, const float* inL, const float* inR, int n, const int* controllers,
                  int soloModule, int bypassModule)
    {
        auto on = [&] (int param, int module) { return p.get (param) != 0 && bypassModule != module; };
        const bool dOn = on (fxDistOn, 0), fOn = on (fxFiltOn, 1), mOn = on (fxModOn, 2), eOn = on (fxEchoOn, 3), rOn = on (fxRevOn, 4);
        const int patch = p.get (fxPatch);
        for (int i = 0; i < n; ++i)
        {
            float l = inL[i], r = inR[i];
            if (dOn) dist (p, l, r);
            if (fOn) filt (p, l, r);
            tapA[0][(size_t) i] = l; tapA[1][(size_t) i] = r;
            float bl = l, br = r;
            auto modEcho = [&] (float& x, float& y) { if (mOn) mod (p, controllers, x, y); if (eOn) echoFx (p, x, y); };
            if (patch == 1)
            {
                revIn[(size_t) i] = (l + r) * 0.5f;    // REV -> MOD/ECHO: done after the reverb below
            }
            else
            {
                modEcho (bl, br);
                tapB[0][(size_t) i] = bl; tapB[1][(size_t) i] = br;
                revIn[(size_t) i] = patch == 0 ? (bl + br) * 0.5f : (l + r) * 0.5f;
            }
        }
        if (rOn)
            reverb.process (p, revIn.data(), tapC[0].data(), tapC[1].data(), n);
        else
            for (int i = 0; i < n; ++i)
                tapC[0][(size_t) i] = tapC[1][(size_t) i] = revIn[(size_t) i];
        if (patch == 1)
            for (int i = 0; i < n; ++i)
            {
                float x = tapC[0][(size_t) i], y = tapC[1][(size_t) i];
                if (mOn) mod (p, controllers, x, y);
                if (eOn) echoFx (p, x, y);
                tapB[0][(size_t) i] = x; tapB[1][(size_t) i] = y;
            }
        (void) soloModule;
    }
};
} // namespace

// ============================================================== public
const FxParamInfo& fxParamInfo (int p) { return infos[juce::jlimit (0, (int) fxNumParams - 1, p)]; }

int fxFrequency (int index) { return frequencies[juce::jlimit (0, numFxFrequencies - 1, index)]; }

juce::String fxFrequencyText (int index)
{
    const int f = fxFrequency (index);
    if (f < 1000) return juce::String (f) + "Hz";
    if (f % 1000 == 0) return juce::String (f / 1000) + "kHz";
    return juce::String (f / 1000) + "k" + juce::String ((f % 1000) / 100) + "Hz";
}

juce::String fxPanText (int pan)
{
    if (pan == 0) return "MID";
    return (pan < 0 ? "L" : "R") + juce::String (std::abs (pan)).paddedLeft ('0', 2);
}

void FxSettings::reset (bool reverbSet)
{
    for (int i = 0; i < fxNumParams; ++i)
        v[(size_t) i].store (infos[i].def);
    if (reverbSet)
    {
        v[fxRevLev].store (60);
        v[fxRevType].store ((int) RevType::smallHall);
    }
}

struct EffectsEngine::Impl
{
    Multi multi[2];
    Reverb rev[2];
    std::vector<float> wet[2][2], mono;
    int maxBlock = 0;
};

EffectsEngine::EffectsEngine() : impl (std::make_unique<Impl>()) {}
EffectsEngine::~EffectsEngine() = default;

void EffectsEngine::prepare (double sampleRate, int maxBlock)
{
    impl->maxBlock = maxBlock;
    for (auto& m : impl->multi) m.prepare (sampleRate, maxBlock);
    for (auto& r : impl->rev) r.prepare (sampleRate);
    for (auto& w : impl->wet) for (auto& c : w) c.assign ((size_t) maxBlock, 0.0f);
    impl->mono.assign ((size_t) maxBlock, 0.0f);
}

void EffectsEngine::reset()
{
    for (auto& m : impl->multi) m.clear();
    for (auto& r : impl->rev) r.clear();
}

void EffectsEngine::process (const std::array<FxSettings, numFxSets>& sets, float* const* sends,
                             float* const* outs, int numOuts, int n, const int* controllers)
{
    auto& I = *impl;
    if (n > I.maxBlock || numOuts < 1)
        return;
    float* outL = outs[0];
    float* outR = numOuts > 1 ? outs[1] : outs[0];
    const int solo = soloSet.load(), soloMod = soloModule.load();
    const int byp = bypassSet.load(), bypMod = bypassModule.load();

    // ---- multi-effects
    for (int m = 0; m < 2; ++m)
    {
        const auto& p = sets[(size_t) m];
        auto& mu = I.multi[m];
        mu.process (p, sends[2 * m], sends[2 * m + 1], n, controllers, solo == m ? soloMod : -1, byp == m ? bypMod : -1);
        if (! p.get (fxMixOn))
            continue;
        float gl[3], gr[3];
        panGains (p.get (fxDistPan), gl[0], gr[0]);
        panGains (p.get (fxModPan), gl[1], gr[1]);
        panGains (p.get (fxRevPan), gl[2], gr[2]);
        float lev[3] = { p.get (fxDistLev) / 99.0f, p.get (fxModLev) / 99.0f, p.get (fxRevLev) / 99.0f };
        // taps of modules that are off are silent
        if (! p.get (fxDistOn) && ! p.get (fxFiltOn)) lev[0] = 0.0f;
        if (! p.get (fxModOn) && ! p.get (fxEchoOn)) lev[1] = 0.0f;
        if (! p.get (fxRevOn)) lev[2] = 0.0f;
        if (solo == m && soloMod >= 0)
        {
            // SOLO: only the open module's point is heard
            const int tap = soloMod <= 1 ? 0 : (soloMod <= 3 ? 1 : 2);
            for (int t = 0; t < 3; ++t) lev[t] = t == tap ? 1.0f : 0.0f;
        }
        const float wid = p.get (fxModWid) / 99.0f;
        const int output = p.get (fxOutput);
        float* dl = outL;
        float* dr = outR;
        if (output > 0 && numOuts >= 2 + output * 2)
        {
            dl = outs[2 * output];
            dr = outs[2 * output + 1];
        }
        for (int i = 0; i < n; ++i)
        {
            const size_t s = (size_t) i;
            const float bm = (mu.tapB[0][s] + mu.tapB[1][s]) * 0.5f, bs = (mu.tapB[0][s] - mu.tapB[1][s]) * 0.5f;
            const float bl = bm + bs * wid, br = bm - bs * wid;
            dl[i] += mu.tapA[0][s] * lev[0] * gl[0] + bl * lev[1] * gl[1] + mu.tapC[0][s] * lev[2] * gl[2];
            dr[i] += mu.tapA[1][s] * lev[0] * gr[0] + br * lev[1] * gr[1] + mu.tapC[1][s] * lev[2] * gr[2];
        }
    }

    // ---- reverbs: input from their send, the M send, or a point in the multi-effect
    for (int r = 0; r < 2; ++r)
    {
        const auto& p = sets[(size_t) (2 + r)];
        if (! p.get (fxMixOn) || ! p.get (fxRevOn) || (byp == 2 + r && bypMod == 4))
            continue;
        const auto& mu = I.multi[r];
        const int input = p.get (fxRevInput);
        for (int i = 0; i < n; ++i)
        {
            const size_t s = (size_t) i;
            float x = 0.0f;
            switch (input)
            {
                case 1: x = sends[2 * r][i] + sends[2 * r + 1][i]; break;
                case 2: x = mu.tapA[0][s] + mu.tapA[1][s]; break;
                case 3: x = mu.tapB[0][s] + mu.tapB[1][s]; break;
                case 4: x = mu.tapC[0][s] + mu.tapC[1][s]; break;
                default: x = sends[4 + 2 * r][i] + sends[5 + 2 * r][i]; break;
            }
            I.mono[s] = x * 0.5f;
        }
        I.rev[r].process (p, I.mono.data(), I.wet[r][0].data(), I.wet[r][1].data(), n);
        float gl, gr;
        panGains (p.get (fxRevPan), gl, gr);
        const float lev = p.get (fxRevLev) / 99.0f;
        for (int i = 0; i < n; ++i)
        {
            outL[i] += I.wet[r][0][(size_t) i] * lev * gl;
            outR[i] += I.wet[r][1][(size_t) i] * lev * gr;
        }
    }
}

} // namespace rks
