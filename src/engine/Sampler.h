#pragma once

#include "Program.h"
#include "Voice.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <optional>
#include <vector>

namespace rks
{

// The sampler: sound memory, 4 drum programs (DRUM1..DRUM4 each play one program),
// and 32 voices with dynamic allocation / voice stealing.
class Sampler
{
public:
    static constexpr int numVoices = 32;
    static constexpr int numDrums = 4;
    static constexpr int maxSounds = 256;
    static constexpr int maxPrograms = 24;

    Sampler();

    void prepare (double sampleRate, int maxBlockSize);
    // MIDI channel 1..4 -> DRUM1..DRUM4 (MIDI from the pads goes to DRUM1 for now)
    void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi);

    // ---- message thread
    int addSound (Sample s);                         // returns index or -1 when memory is full
    SamplePtr getSound (int index) const;
    int getNumSounds() const;
    Program& getProgram (int index) { return *programs[(size_t) index]; }
    int getNumPrograms() const { return (int) programs.size(); }
    std::atomic<int>& drumProgram (int drum) { return drumPrograms[(size_t) drum]; }

    std::atomic<float> masterVolume { 0.8f };

    // Load a WAV/AIFF/FLAC file into sound memory (converted to float; keeps its rate).
    static std::optional<Sample> loadFile (const juce::File& f, juce::AudioFormatManager& fm);

private:
    void noteOn (int drum, int note, int velocity);
    void noteOff (int drum, int note);

    std::array<Voice, numVoices> voices;
    uint64_t voiceCounter = 0;

    // Sound memory. The vector is only resized on the message thread under `soundLock`;
    // the audio thread reads it under the same (uncontended, very short) lock.
    mutable juce::SpinLock soundLock;
    std::vector<SamplePtr> sounds;

    std::vector<std::unique_ptr<Program>> programs;
    std::array<std::atomic<int>, numDrums> drumPrograms;

    double rate = 44100.0;
};

} // namespace rks
