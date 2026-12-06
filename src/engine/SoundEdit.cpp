#include "SoundEdit.h"

namespace rks::soundedit
{

namespace
{
// settings of `s` on a sound with new audio of `frames` frames
Sample like (const Sample& s, int channels, int frames)
{
    Sample n;
    n.name = s.name;
    n.sampleRate = s.sampleRate;
    n.tune = s.tune;
    n.level = s.level;
    n.beats = s.beats;
    n.data.setSize (juce::jmax (1, channels), juce::jmax (2, frames));
    n.data.clear();
    n.start = 0;
    n.end = n.numFrames();
    return n;
}

void clampRange (const Sample& s, int& st, int& end)
{
    st = juce::jlimit (0, s.numFrames(), st);
    end = juce::jlimit (st, s.numFrames(), end);
}

// linear (LOW), cubic (MED) or windowed-sinc (HIGH) reading at a fractional position
float readAt (const float* d, int n, double pos, int quality)
{
    if (quality >= 2)
    {
        // 16-tap Blackman-windowed sinc
        const int i0 = (int) std::floor (pos);
        const double frac = pos - i0;
        double sum = 0.0, norm = 0.0;
        for (int k = -7; k <= 8; ++k)
        {
            const int i = i0 + k;
            const double x = k - frac;
            const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
            const double w = 0.42 + 0.5 * std::cos (juce::MathConstants<double>::pi * x / 8.0) + 0.08 * std::cos (2.0 * juce::MathConstants<double>::pi * x / 8.0);
            const double c = sinc * w;
            norm += c;
            if (i >= 0 && i < n)
                sum += d[i] * c;
        }
        return (float) (norm != 0.0 ? sum / norm : 0.0);
    }
    const int i1 = juce::jlimit (0, n - 1, (int) pos);
    const int i2 = juce::jmin (n - 1, i1 + 1);
    const float t = (float) (pos - (int) pos);
    if (quality == 1)
    {
        const int i0 = juce::jmax (0, i1 - 1), i3 = juce::jmin (n - 1, i1 + 2);
        const float y0 = d[i0], y1 = d[i1], y2 = d[i2], y3 = d[i3];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }
    return d[i1] + (d[i2] - d[i1]) * t;
}
} // namespace

Sample discard (const Sample& s, int st, int end)
{
    clampRange (s, st, end);
    auto n = section (s, st, end);
    n.loop = s.loop;
    n.loopTo = juce::jlimit (0, n.numFrames() - 1, s.loopTo - st);
    return n;
}

Sample section (const Sample& s, int st, int end)
{
    clampRange (s, st, end);
    auto n = like (s, s.data.getNumChannels(), end - st);
    for (int c = 0; c < s.data.getNumChannels(); ++c)
        n.data.copyFrom (c, 0, s.data, c, st, end - st);
    n.end = juce::jmax (2, end - st);
    return n;
}

Sample insert (const Sample& s, const Sample& other, int at)
{
    at = juce::jlimit (0, s.numFrames(), at);
    // the other sound in this sound's channels and rate
    const double step = other.sampleRate / s.sampleRate;
    const int otherLen = (int) std::floor (other.numFrames() / step);
    const int ch = s.data.getNumChannels();
    auto n = like (s, ch, s.numFrames() + otherLen);
    for (int c = 0; c < ch; ++c)
    {
        n.data.copyFrom (c, 0, s.data, c, 0, at);
        const float* src = other.data.getReadPointer (juce::jmin (c, other.data.getNumChannels() - 1));
        float* dst = n.data.getWritePointer (c);
        for (int i = 0; i < otherLen; ++i)
            dst[at + i] = readAt (src, other.numFrames(), i * step, 1);
        n.data.copyFrom (c, at + otherLen, s.data, c, at, s.numFrames() - at);
    }
    n.start = s.start <= at ? s.start : s.start + otherLen;
    n.end = (s.end > 0 ? s.end : s.numFrames()) + otherLen;
    n.loopTo = s.loopTo < at ? s.loopTo : s.loopTo + otherLen;
    n.loop = s.loop;
    return n;
}

Sample deleteSection (const Sample& s, int st, int end)
{
    clampRange (s, st, end);
    const int cut = end - st;
    auto n = like (s, s.data.getNumChannels(), s.numFrames() - cut);
    for (int c = 0; c < s.data.getNumChannels(); ++c)
    {
        n.data.copyFrom (c, 0, s.data, c, 0, st);
        n.data.copyFrom (c, st, s.data, c, end, s.numFrames() - end);
    }
    auto move = [&] (int p) { return p <= st ? p : (p >= end ? p - cut : st); };
    n.start = juce::jlimit (0, n.numFrames() - 1, move (s.start));
    n.end = juce::jlimit (n.start + 1, n.numFrames(), move (s.end > 0 ? s.end : s.numFrames()));
    n.loopTo = juce::jlimit (0, n.numFrames() - 1, move (s.loopTo));
    n.loop = s.loop;
    return n;
}

Sample silence (const Sample& s, int st, int end)
{
    clampRange (s, st, end);
    Sample n = like (s, s.data.getNumChannels(), s.numFrames());
    n.data.makeCopyOf (s.data);
    for (int c = 0; c < n.data.getNumChannels(); ++c)
        n.data.clear (c, st, end - st);
    n.start = s.start; n.end = s.end; n.loopTo = s.loopTo; n.loop = s.loop;
    return n;
}

Sample reverse (const Sample& s, int st, int end)
{
    clampRange (s, st, end);
    Sample n = like (s, s.data.getNumChannels(), s.numFrames());
    n.data.makeCopyOf (s.data);
    if (end - st > 1)
        n.data.reverse (st, end - st);
    n.start = s.start; n.end = s.end; n.loopTo = s.loopTo; n.loop = s.loop;
    return n;
}

juce::StringArray stretchPresetNames()
{
    return { "FEM VOX", "MALE VOX", "LOW MALE VOX", "VOCAL", "HFREQ RHYTHM", "MFREQ RHYTHM",
             "LFREQ RHYTHM", "PERCUSSION", "LFREQ PERC.", "STACCATO", "LFREQ SLOW", "MUSIC 1",
             "MUSIC 2", "MUSIC 3", "SOFT PERC.", "HFREQ ORCH.", "LFREQ ORCH.", "SLOW ORCH." };
}

Sample timeStretch (const Sample& s, double ratioPercent, int preset, int variant, int adjust)
{
    // WSOLA: overlap-add of windowed grains read from the source at 1/ratio speed, each grain
    // moved (within a search range) to where it best continues the output.
    const double ratio = juce::jlimit (50.0, 200.0, ratioPercent) / 100.0;
    // grain length by material: short for percussive presets, long for slow / bassy ones
    static constexpr double grainMs[18] = { 30, 35, 45, 35, 18, 24, 32, 15, 28, 20, 50, 40, 45, 55, 25, 35, 50, 70 };
    double ms = grainMs[juce::jlimit (0, 17, preset)] * (1.0 - adjust / 100.0);
    ms = juce::jlimit (8.0, 120.0, ms);
    const int grain = juce::jmax (64, (int) (ms * 0.001 * s.sampleRate));
    const int hop = grain / 2;
    const int search = juce::jmax (8, hop / (variant == 0 ? 4 : (variant == 1 ? 2 : 1)));

    const int ch = s.data.getNumChannels();
    const int inLen = s.numFrames();
    const int outLen = juce::jmax (2, (int) std::lround (inLen * ratio));
    auto n = like (s, ch, outLen);
    juce::AudioBuffer<float> norm (1, outLen + grain);
    norm.clear();
    std::vector<float> win ((size_t) grain);
    for (int i = 0; i < grain; ++i)
        win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * i / (float) grain);

    // mono mix for the similarity search
    std::vector<float> mono ((size_t) inLen);
    for (int i = 0; i < inLen; ++i)
    {
        float v = 0.0f;
        for (int c = 0; c < ch; ++c) v += s.data.getSample (c, i);
        mono[(size_t) i] = v / (float) ch;
    }

    int prevIn = 0;
    for (int outPos = 0; outPos < outLen; outPos += hop)
    {
        int inPos = (int) std::lround (outPos / ratio);
        if (outPos > 0)
        {
            // continue the previous grain best: compare with what follows it in the source
            const int natural = prevIn + hop;
            int best = inPos;
            double bestScore = -1.0e30;
            for (int k = -search; k <= search; ++k)
            {
                const int cand = inPos + k;
                if (cand < 0 || cand + hop >= inLen || natural + hop >= inLen)
                    continue;
                double score = 0.0;
                for (int i = 0; i < hop; i += 2)
                    score += mono[(size_t) (cand + i)] * mono[(size_t) (natural + i)];
                if (score > bestScore) { bestScore = score; best = cand; }
            }
            inPos = best;
        }
        inPos = juce::jlimit (0, juce::jmax (0, inLen - 1), inPos);
        for (int i = 0; i < grain && outPos + i < outLen; ++i)
        {
            const int src = inPos + i;
            if (src >= inLen)
                break;
            const float w = win[(size_t) i];
            for (int c = 0; c < ch; ++c)
                n.data.addSample (c, outPos + i, s.data.getSample (c, src) * w);
            norm.addSample (0, outPos + i, w);
        }
        prevIn = inPos;
    }
    for (int i = 0; i < outLen; ++i)
    {
        const float w = norm.getSample (0, i);
        if (w > 1.0e-3f)
            for (int c = 0; c < ch; ++c)
                n.data.setSample (c, i, n.data.getSample (c, i) / w);
    }
    auto scale = [&] (int p) { return juce::jlimit (0, outLen, (int) std::lround (p * ratio)); };
    n.start = scale (s.start);
    n.end = juce::jmax (n.start + 1, scale (s.end > 0 ? s.end : inLen));
    n.loopTo = scale (s.loopTo);
    n.loop = s.loop;
    return n;
}

std::pair<Sample, Sample> stereoToMono (const Sample& s)
{
    auto l = like (s, 1, s.numFrames());
    auto r = like (s, 1, s.numFrames());
    l.data.copyFrom (0, 0, s.data, 0, 0, s.numFrames());
    r.data.copyFrom (0, 0, s.data, s.isStereo() ? 1 : 0, 0, s.numFrames());
    for (auto* x : { &l, &r })
    {
        x->start = s.start; x->end = s.end; x->loopTo = s.loopTo; x->loop = s.loop;
    }
    return { std::move (l), std::move (r) };
}

Sample monoToStereo (const Sample& left, const Sample& right)
{
    auto n = like (left, 2, left.numFrames());
    n.data.copyFrom (0, 0, left.data, 0, 0, left.numFrames());
    n.data.copyFrom (1, 0, right.data, 0, 0, juce::jmin (left.numFrames(), right.numFrames()));
    n.start = left.start; n.end = left.end; n.loopTo = left.loopTo; n.loop = left.loop;
    return n;
}

Sample resample (const Sample& s, double newRate, int quality, int bits)
{
    const double step = s.sampleRate / newRate;
    const int len = juce::jmax (2, (int) std::floor (s.numFrames() / step));
    auto n = like (s, s.data.getNumChannels(), len);
    n.sampleRate = newRate;
    const float q = (float) (1 << (juce::jlimit (8, 16, bits) - 1));
    for (int c = 0; c < s.data.getNumChannels(); ++c)
    {
        const float* src = s.data.getReadPointer (c);
        float* dst = n.data.getWritePointer (c);
        for (int i = 0; i < len; ++i)
        {
            float v = readAt (src, s.numFrames(), i * step, quality);
            if (bits < 16)
                v = std::round (v * q) / q;
            dst[i] = v;
        }
    }
    auto scale = [&] (int p) { return juce::jlimit (0, len, (int) std::lround (p / step)); };
    n.start = scale (s.start);
    n.end = juce::jmax (n.start + 1, scale (s.end > 0 ? s.end : s.numFrames()));
    n.loopTo = scale (s.loopTo);
    n.loop = s.loop;
    return n;
}

Sample bitReduce (const Sample& s, int bits, int downsample, bool dither, int mixPercent)
{
    bits = juce::jlimit (1, 16, bits);
    downsample = juce::jlimit (1, 64, downsample);
    const float wet = juce::jlimit (0, 100, mixPercent) / 100.0f;
    const float steps = (float) (1 << (bits - 1));
    auto n = like (s, s.data.getNumChannels(), s.numFrames());
    n.sampleRate = s.sampleRate;
    n.start = s.start; n.end = s.end; n.loopTo = s.loopTo; n.loop = s.loop;
    juce::Random rnd (12345);
    for (int c = 0; c < s.data.getNumChannels(); ++c)
    {
        const float* src = s.data.getReadPointer (c);
        float* dst = n.data.getWritePointer (c);
        float held = 0.0f;
        for (int i = 0; i < s.numFrames(); ++i)
        {
            if (i % downsample == 0)
            {
                // the sample is held for `downsample` frames (no filter: the aliasing is the sound)
                float v = src[i];
                if (dither)
                    v += (rnd.nextFloat() - rnd.nextFloat()) / steps;   // triangular, 1 LSB
                held = juce::jlimit (-1.0f, 1.0f, std::round (v * steps) / steps);
            }
            dst[i] = src[i] * (1.0f - wet) + held * wet;
        }
    }
    return n;
}

Sample speed (const Sample& s, double factor, int quality)
{
    factor = juce::jlimit (0.125, 8.0, factor);
    // read the sound `factor` times faster at the same sample rate
    auto n = resample (s, s.sampleRate / factor, quality, 16);
    n.sampleRate = s.sampleRate;
    return n;
}

Sample stretchWide (const Sample& s, double ratioPercent, int preset)
{
    double r = juce::jlimit (25.0, 400.0, ratioPercent) / 100.0;
    Sample out = s;
    // at most 200 % / 50 % per pass
    while (r > 2.0 + 1e-9) { out = timeStretch (out, 200.0, preset, 1, 0); r /= 2.0; }
    while (r < 0.5 - 1e-9) { out = timeStretch (out, 50.0, preset, 1, 0); r *= 2.0; }
    if (std::abs (r - 1.0) > 1e-6)
        out = timeStretch (out, r * 100.0, preset, 1, 0);
    out.name = s.name;
    return out;
}

Sample pitchShift (const Sample& s, double semitones, int preset)
{
    const double f = std::pow (2.0, juce::jlimit (-24.0, 24.0, semitones) / 12.0);
    if (std::abs (f - 1.0) < 1e-6)
        return s;
    // longer by f, then f times faster: same length, pitch f
    auto n = speed (stretchWide (s, f * 100.0, preset), f, 2);
    n.name = s.name;
    return n;
}

double sampleTempo (const Sample& s)
{
    // the loop (To .. End) when looping, else the trimmed part, is `beats` beats long
    const int end = s.end > 0 ? s.end : s.numFrames();
    const int len = s.loop ? end - s.loopTo : end - s.start;
    if (len <= 0 || s.beats <= 0)
        return 0.0;
    return 60.0 * s.beats * s.sampleRate / len;
}

double tunedTempo (const Sample& s)
{
    return sampleTempo (s) * std::pow (2.0, s.tune / 120.0);
}

std::vector<std::pair<int, int>> equalZones (const Sample& s, int count)
{
    count = juce::jlimit (1, 16, count);
    const int st = s.start, end = s.end > 0 ? s.end : s.numFrames();
    std::vector<std::pair<int, int>> z;
    for (int i = 0; i < count; ++i)
        z.push_back ({ st + (int) ((int64_t) (end - st) * i / count), st + (int) ((int64_t) (end - st) * (i + 1) / count) });
    return z;
}

std::vector<Sample> slice (const Sample& s, const std::vector<std::pair<int, int>>& zones, int margin)
{
    std::vector<Sample> out;
    for (size_t i = 0; i < zones.size(); ++i)
    {
        const int extra = i + 1 < zones.size() ? margin : 0;
        auto n = section (s, zones[i].first, juce::jmin (s.numFrames(), zones[i].second + extra));
        n.name = s.name.substring (0, 13) + juce::String ((int) i + 1);
        n.loop = false;
        out.push_back (std::move (n));
    }
    return out;
}

} // namespace rks::soundedit
