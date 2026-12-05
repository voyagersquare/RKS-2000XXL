#pragma once

#include "Sample.h"

#include <atomic>
#include <optional>

namespace rks
{

class LoopbackCapture;

// Sampling (SAMPLE mode): reads the audio interface inputs (or, on Windows, the sound the
// PC is playing), shows the level, monitors, and records with threshold, pre-record and
// a fixed time, like the MPC2000XL's sampling screen.
//
// Threading: process() runs on the audio thread. arm() allocates and must be called only
// while the state is idle; the audio thread owns the buffers while waiting/recording.
class Recorder
{
public:
    enum class State { idle = 0, waiting, recording, finished };
    enum class Source { analog = 0, digital, pcMix };   // inputs 1/2, inputs 3/4, PC sound (loopback)
    enum class Mode { stereo = 0, monoL, monoR };

    Recorder();
    ~Recorder();

    void prepare (double sampleRate);

    // audio thread: `in` = the device's active input channels (read before the output is
    // written: some drivers share the buffers), then addMonitor() mixes the input into the output
    void process (const float* const* in, int numIn, int n);
    void addMonitor (float* outL, float* outR, int n);

    // ---- settings (message thread)
    std::atomic<int> source { (int) Source::analog };
    std::atomic<int> mode { (int) Mode::stereo };
    std::atomic<bool> monitor { true };        // Monitor: L/R
    std::atomic<bool> monitorActive { false }; // true while the SAMPLE screen is shown
    std::atomic<float> gain { 1.0f };          // REC GAIN knob
    int thresholdDb = -20;                     // -64 (= start at once) .. 0
    double timeSeconds = 10.0;
    int prerecMs = 100;

    void setScreenActive (bool active);   // the SAMPLE screen is shown: monitor + meters
    void setSource (Source s);

    // ---- recording (message thread)
    bool arm();          // allocates, then waits for the threshold
    void startNow();     // START while waiting
    void stopNow();      // STOP while recording
    void cancel();
    State getState() const { return (State) state.load(); }
    double getSampleRate() const { return rate; }
    // the finished recording (state must be `finished`); the state goes back to idle
    std::optional<Sample> takeResult();

    // levels (linear peak since the last call), for the meters
    float readLevel (int channel);

    // PC sound capture is only available on Windows
    static bool pcMixAvailable();
    juce::String pcMixError() const;

private:
    void updateLoopback();

    double rate = 44100.0;
    std::atomic<int> state { (int) State::idle };
    std::atomic<bool> startRequested { false }, stopRequested { false }, cancelRequested { false };

    // recording buffers (owned by the audio thread while waiting/recording)
    juce::AudioBuffer<float> buffer;     // pre-record part + recorded part
    juce::AudioBuffer<float> ring;       // pre-record ring buffer
    int ringPos = 0, ringFill = 0;
    int recPos = 0, recLength = 0;       // in `buffer`
    int prerecFrames = 0, startFrame = 0;
    int numChannels = 2;
    Mode armedMode = Mode::stereo;
    float threshold = 0.0f;

    std::atomic<float> levelL { 0.0f }, levelR { 0.0f };

    // PC sound (Windows loopback)
    std::unique_ptr<LoopbackCapture> loopback;
    static constexpr int maxBlock = 8192;
    juce::AudioBuffer<float> loopBuf, monBuf;
    int monitoredFrames = 0;
};

} // namespace rks
