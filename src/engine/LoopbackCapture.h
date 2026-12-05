#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace rks
{

// Captures the sound the PC is playing (Windows WASAPI loopback of the default output
// device) on its own thread, for sampling "from the PC". read() hands it to the audio
// thread, resampled to the audio device's rate. On other systems it delivers silence.
class LoopbackCapture : private juce::Thread
{
public:
    LoopbackCapture();
    ~LoopbackCapture() override;

    void start();
    void stop();
    bool isCapturing() const { return isThreadRunning(); }
    juce::String getError() const;

    static bool isAvailable();

    // audio thread: n frames at `outRate`
    void read (float* left, float* right, int n, double outRate);

private:
    void run() override;
    void push (const float* left, const float* right, int frames);
    void setError (const juce::String&);

    static constexpr int fifoSize = 1 << 17;
    juce::AbstractFifo fifo { fifoSize };
    juce::AudioBuffer<float> fifoBuf { 2, fifoSize };
    std::atomic<double> captureRate { 48000.0 };

    // audio thread state
    juce::AudioBuffer<float> scratch { 2, 32768 };
    bool primed = false;
    double frac = 0.0;
    float lastL = 0.0f, lastR = 0.0f;

    mutable juce::CriticalSection errorLock;
    juce::String error;
};

} // namespace rks
