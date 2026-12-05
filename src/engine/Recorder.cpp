#include "Recorder.h"
#include "LoopbackCapture.h"

namespace rks
{

Recorder::Recorder() : loopback (std::make_unique<LoopbackCapture>())
{
    loopBuf.setSize (2, maxBlock);
    monBuf.setSize (2, maxBlock);
}

Recorder::~Recorder() = default;

bool Recorder::pcMixAvailable() { return LoopbackCapture::isAvailable(); }

juce::String Recorder::pcMixError() const { return loopback->getError(); }

void Recorder::prepare (double sampleRate)
{
    rate = sampleRate;
}

void Recorder::addMonitor (float* outL, float* outR, int n)
{
    if (! monitoredFrames)
        return;
    n = juce::jmin (n, monitoredFrames);
    juce::FloatVectorOperations::add (outL, monBuf.getReadPointer (0), n);
    if (outR != outL)
        juce::FloatVectorOperations::add (outR, monBuf.getReadPointer (1), n);
}

void Recorder::setScreenActive (bool active)
{
    monitorActive = active;
    updateLoopback();
}

void Recorder::setSource (Source s)
{
    source = (int) s;
    updateLoopback();
}

void Recorder::updateLoopback()
{
    // the PC sound is only captured while it can be heard on the meters or recorded
    if ((Source) source.load() == Source::pcMix && (monitorActive.load() || getState() != State::idle))
        loopback->start();
    else
        loopback->stop();
}

bool Recorder::arm()
{
    if (getState() != State::idle)
        return false;

    armedMode = (Mode) mode.load();
    numChannels = armedMode == Mode::stereo ? 2 : 1;
    prerecFrames = juce::jmax (0, (int) (prerecMs * rate / 1000.0));
    const int timeFrames = juce::jmax (1, (int) (timeSeconds * rate));
    buffer.setSize (numChannels, prerecFrames + timeFrames);
    buffer.clear();
    ring.setSize (numChannels, juce::jmax (1, prerecFrames));
    ring.clear();
    ringPos = ringFill = 0;
    recPos = 0;
    recLength = prerecFrames + timeFrames;
    startFrame = 0;
    threshold = thresholdDb <= -64 ? 0.0f : juce::Decibels::decibelsToGain ((float) thresholdDb);

    startRequested = threshold <= 0.0f;
    stopRequested = false;
    cancelRequested = false;
    state.store ((int) State::waiting, std::memory_order_release);
    updateLoopback();
    return true;
}

void Recorder::startNow() { startRequested = true; }
void Recorder::stopNow() { stopRequested = true; }

void Recorder::cancel()
{
    const auto s = getState();
    if (s == State::waiting || s == State::recording)
    {
        cancelRequested = true;
        // the audio thread goes back to idle; wait for it briefly so the caller sees it
        for (int i = 0; i < 50 && getState() != State::idle; ++i)
            juce::Thread::sleep (2);
        if (getState() != State::idle)
            state = (int) State::idle; // no audio running
    }
    else if (s == State::finished)
        state = (int) State::idle;
}

std::optional<Sample> Recorder::takeResult()
{
    if (getState() != State::finished)
        return std::nullopt;

    Sample s;
    s.data.setSize (numChannels, juce::jmax (2, recPos));
    s.data.clear();
    for (int c = 0; c < numChannels; ++c)
        s.data.copyFrom (c, 0, buffer, c, 0, juce::jmin (recPos, s.data.getNumSamples()));
    s.sampleRate = rate;
    s.start = juce::jmin (startFrame, s.data.getNumSamples() - 1);
    s.end = s.data.getNumSamples();
    buffer.setSize (0, 0);
    ring.setSize (0, 0);
    state = (int) State::idle;
    updateLoopback();
    return s;
}

float Recorder::readLevel (int channel)
{
    return (channel == 0 ? levelL : levelR).exchange (0.0f);
}

void Recorder::process (const float* const* in, int numIn, int n)
{
    const auto src = (Source) source.load();
    const float g = gain.load();
    // monitor (never for the PC sound: it would feed back into itself)
    const bool mon = monitorActive.load() && monitor.load() && src != Source::pcMix;
    monitoredFrames = 0;

    for (int done = 0; done < n;)
    {
        const int len = juce::jmin (n - done, loopBuf.getNumSamples());
        float* wl = loopBuf.getWritePointer (0);
        float* wr = loopBuf.getWritePointer (1);

        // ---- input -> wl / wr (with REC GAIN)
        if (src == Source::pcMix)
        {
            loopback->read (wl, wr, len, rate);
        }
        else
        {
            const int base = src == Source::digital ? 2 : 0;
            const float* il = numIn > base ? in[base] : nullptr;
            const float* ir = numIn > base + 1 ? in[base + 1] : il;
            if (il != nullptr) juce::FloatVectorOperations::copy (wl, il + done, len);
            else               juce::FloatVectorOperations::clear (wl, len);
            if (ir != nullptr) juce::FloatVectorOperations::copy (wr, ir + done, len);
            else               juce::FloatVectorOperations::clear (wr, len);
        }
        if (g != 1.0f)
        {
            juce::FloatVectorOperations::multiply (wl, g, len);
            juce::FloatVectorOperations::multiply (wr, g, len);
        }

        const auto m = (Mode) mode.load();
        if (m == Mode::monoL) juce::FloatVectorOperations::copy (wr, wl, len);
        if (m == Mode::monoR) juce::FloatVectorOperations::copy (wl, wr, len);

        // ---- meters (MONO L shows only LEFT, MONO R only RIGHT)
        const auto rl = juce::FloatVectorOperations::findMinAndMax (wl, len);
        const auto rr = juce::FloatVectorOperations::findMinAndMax (wr, len);
        const float pl = m == Mode::monoR ? 0.0f : juce::jmax (-rl.getStart(), rl.getEnd());
        const float pr = m == Mode::monoL ? 0.0f : juce::jmax (-rr.getStart(), rr.getEnd());
        if (pl > levelL.load()) levelL = pl;
        if (pr > levelR.load()) levelR = pr;

        // ---- monitor: kept for addMonitor()
        if (mon && done + len <= monBuf.getNumSamples())
        {
            monBuf.copyFrom (0, done, wl, len);
            monBuf.copyFrom (1, done, wr, len);
            monitoredFrames = done + len;
        }

        // ---- recording
        const float* ch[2] = { armedMode == Mode::monoR ? wr : wl, wr };
        auto st = (State) state.load (std::memory_order_acquire);
        if (cancelRequested.load() && (st == State::waiting || st == State::recording))
        {
            cancelRequested = false;
            state = (int) State::idle;
            st = State::idle;
        }

        for (int i = 0; i < len && (st == State::waiting || st == State::recording); ++i)
        {
            if (st == State::waiting)
            {
                bool trigger = startRequested.load();
                for (int c = 0; c < numChannels && ! trigger; ++c)
                    trigger = std::abs (ch[c][i]) >= threshold;

                if (trigger)
                {
                    // pre-record: the ring buffer, oldest frame first
                    const int ringLen = ring.getNumSamples();
                    for (int k = 0; k < ringFill; ++k)
                    {
                        const int rp = (ringPos - ringFill + k + ringLen) % ringLen;
                        for (int c = 0; c < numChannels; ++c)
                            buffer.setSample (c, k, ring.getSample (c, rp));
                    }
                    recPos = startFrame = ringFill;
                    recLength = ringFill + (buffer.getNumSamples() - prerecFrames);
                    st = State::recording;
                    state = (int) st;
                }
                else
                {
                    if (prerecFrames > 0)
                    {
                        for (int c = 0; c < numChannels; ++c)
                            ring.setSample (c, ringPos, ch[c][i]);
                        ringPos = (ringPos + 1) % ring.getNumSamples();
                        ringFill = juce::jmin (ringFill + 1, prerecFrames);
                    }
                    continue;
                }
            }

            // recording
            for (int c = 0; c < numChannels; ++c)
                buffer.setSample (c, recPos, ch[c][i]);
            ++recPos;
            if (recPos >= recLength || stopRequested.load())
            {
                st = State::finished;
                state.store ((int) st, std::memory_order_release);
            }
        }
        done += len;
    }
}

} // namespace rks
