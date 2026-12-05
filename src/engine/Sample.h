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
    int level = 100;   // sound level 0..200 (TRIM > PARAMS)
    int beats = 4;     // BEAT LOOP FUNCTION: beats in the loop
    // a copy made by withNewSettings() plays the audio of the original: this keeps it alive
    std::shared_ptr<const void> audioOwner;

    int numFrames() const noexcept { return data.getNumSamples(); }
    bool isStereo() const noexcept { return data.getNumChannels() > 1; }
};

using SamplePtr = std::shared_ptr<const Sample>;

// A copy of a sound for changing its settings (name, start, end, loop, tune, level...)
// that shares the audio data instead of copying it.
inline std::shared_ptr<Sample> withNewSettings (const SamplePtr& s)
{
    auto n = std::make_shared<Sample>();
    n->name = s->name;
    n->sampleRate = s->sampleRate;
    n->start = s->start; n->end = s->end; n->loopTo = s->loopTo; n->loop = s->loop;
    n->tune = s->tune; n->level = s->level; n->beats = s->beats;
    n->audioOwner = s->audioOwner != nullptr ? s->audioOwner : std::static_pointer_cast<const void> (s);
    n->data.setDataToReferTo (const_cast<float* const*> (s->data.getArrayOfReadPointers()),
                              s->data.getNumChannels(), s->data.getNumSamples());
    return n;
}

} // namespace rks
