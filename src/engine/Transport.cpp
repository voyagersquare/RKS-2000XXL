#include "Transport.h"

#include <cmath>

namespace rks
{

void Transport::prepare (double sampleRate)
{
    rate = sampleRate;
}

void Transport::play (bool fromStart)
{
    if (fromStart)
        pendingLocate.store (0);
    startClick.store (true);
    playing.store (true);
}

void Transport::stop()
{
    playing.store (false);
    recording.store (false);
    overdub.store (false);
}

juce::String Transport::positionString() const
{
    const int64_t t = tick.load();
    const int tpb = ticksPerBar();
    const int beatTicks = ppq * 4 / juce::jmax (1, tsigDen.load());
    const int64_t bar = t / tpb;
    const int64_t inBar = t % tpb;
    const int64_t beat = inBar / beatTicks;
    const int64_t clk = inBar % beatTicks;
    return juce::String (bar + 1).paddedLeft ('0', 3) + "." + juce::String (beat + 1).paddedLeft ('0', 2)
         + "." + juce::String (clk).paddedLeft ('0', 2);
}

void Transport::process (juce::AudioBuffer<float>& out)
{
    const auto locate = pendingLocate.exchange (-1);
    if (locate >= 0)
    {
        tick.store (locate);
        tickFrac = 0.0;
    }

    const int n = out.getNumSamples();
    const double ticksPerSample = tempo.load() / 60.0 * ppq / rate;
    const int beatTicks = ppq * 4 / juce::jmax (1, tsigDen.load());
    const int tpb = ticksPerBar();
    int64_t t = tick.load();

    for (int i = 0; i < n; ++i)
    {
        if (playing.load (std::memory_order_relaxed))
        {
            if (startClick.exchange (false) && count.load() && t % beatTicks == 0)
            {
                clickPos = 0;
                clickFreq = (t % tpb == 0) ? 1500.0f : 1000.0f;
            }
            tickFrac += ticksPerSample;
            while (tickFrac >= 1.0)
            {
                tickFrac -= 1.0;
                ++t;
                if (loop.load (std::memory_order_relaxed) && t >= lengthTicks())
                    t = 0;
                if (t % beatTicks == 0 && count.load (std::memory_order_relaxed))
                {
                    clickPos = 0;
                    clickFreq = (t % tpb == 0) ? 1500.0f : 1000.0f;
                }
            }
        }

        if (clickPos >= 0)
        {
            const float env = std::exp (-clickPos / (float) (rate * 0.008));
            const float s = std::sin (juce::MathConstants<float>::twoPi * clickFreq * clickPos / (float) rate) * env * clickGain;
            for (int c = 0; c < out.getNumChannels(); ++c)
                out.addSample (c, i, s);
            if (++clickPos > rate * 0.05)
                clickPos = -1;
        }
    }
    tick.store (t);
}

} // namespace rks
