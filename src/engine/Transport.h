#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>

namespace rks
{

// Sequencer clock: 96 PPQ, tempo, play/stop, loop, metronome ("Count").
// The position is advanced by the audio thread; the UI reads it.
// Note recording / playback of events comes in the next milestone.
class Transport
{
public:
    static constexpr int ppq = 96;

    void prepare (double sampleRate);
    // Renders the metronome click into `out` (added) and advances the clock.
    void process (juce::AudioBuffer<float>& out);

    void play (bool fromStart);
    void stop();
    bool isPlaying() const { return playing.load(); }

    // ---- shared settings (message thread writes, audio thread reads)
    std::atomic<double> tempo { 120.0 };   // 30.0 .. 300.0
    std::atomic<int> tsigNum { 4 }, tsigDen { 4 };
    std::atomic<int> bars { 2 };           // sequence length
    std::atomic<bool> loop { true };
    std::atomic<bool> count { false };     // metronome on/off
    std::atomic<bool> recording { false }, overdub { false };

    int64_t getTick() const { return tick.load(); }
    void setTick (int64_t t) { pendingLocate.store (t); }
    int ticksPerBar() const { return ppq * 4 * tsigNum.load() / juce::jmax (1, tsigDen.load()); }
    int64_t lengthTicks() const { return (int64_t) ticksPerBar() * juce::jmax (1, bars.load()); }

    // "001.01.00" style position
    juce::String positionString() const;

private:
    double rate = 44100.0;
    std::atomic<bool> playing { false };
    std::atomic<int64_t> tick { 0 };
    std::atomic<int64_t> pendingLocate { -1 };
    std::atomic<bool> startClick { false };
    double tickFrac = 0.0;

    // metronome click voice
    int clickPos = -1;
    float clickFreq = 1000.0f, clickGain = 0.5f;
};

} // namespace rks
