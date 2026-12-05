#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>

namespace rks
{

// A sound in sampler memory. Immutable once it is shared with the audio thread.
struct Sample
{
    juce::String name;
    juce::AudioBuffer<float> data; // 1 (mono) or 2 (stereo) channels
    double sampleRate = 44100.0;
    int start = 0;     // first frame played
    int end = 0;       // one past the last frame played
    int loopTo = 0;    // loop start frame (when loop is on)
    bool loop = false;
    int tune = 0;      // sound tune in 1/10 semitones, -120..120 (like the MPC)

    int numFrames() const noexcept { return data.getNumSamples(); }
    bool isStereo() const noexcept { return data.getNumChannels() > 1; }
};

using SamplePtr = std::shared_ptr<const Sample>;

} // namespace rks
