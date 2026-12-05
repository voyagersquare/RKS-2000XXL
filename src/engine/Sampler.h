#pragma once

#include "Program.h"
#include "Voice.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>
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
    static constexpr int previewNote = -1;   // marks the audition voice

    Sampler();

    void prepare (double sampleRate, int maxBlockSize);
    // MIDI channel 1..4 -> DRUM1..DRUM4 (MIDI from the pads goes to DRUM1 for now)
    void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi);

    // ---- message thread
    int addSound (Sample s);                         // returns index or -1 when memory is full
    SamplePtr getSound (int index) const;
    int getNumSounds() const;
    void setSound (int index, SamplePtr s);          // replaces a sound (edits make new sounds)
    // change a sound's settings (name, start, end, loop, tune, level, beats); the audio is shared
    void editSound (int index, const std::function<void (Sample&)>& edit);
    void deleteSound (int index);                    // programs' notes playing it become OFF
    void deleteAllSounds();
    Program& getProgram (int index) { return *programs[(size_t) juce::jlimit (0, maxPrograms - 1, index)]; }
    int getNumPrograms() const { return numPrograms.load(); }
    int addProgram (const juce::String& name);       // -1 when all 24 are used
    void setNumPrograms (int n) { numPrograms = juce::jlimit (1, maxPrograms, n); }

    // empties sound memory and resets the programs (new project / before loading one)
    void clearAll();
    // audition a sound (KEEP or RETRY window, sound editing)
    void preview (SamplePtr s);
    void stopPreview() { stopPreviewPending = true; }
    std::atomic<int>& drumProgram (int drum) { return drumPrograms[(size_t) drum]; }

    // ---- program management (PROGRAM mode)
    void deleteProgram (int index);                  // the rest move down; at least one remains
    void deleteAllPrograms();
    void copyProgram (int from, int to);
    // Pad assign: writes the master assign too when the program uses it
    void setPadNote (int program, int pad, int note);
    void setMasterAssign (int program, bool master);
    void initPadAssign (int program, bool master);   // back to the default assignment
    std::array<std::atomic<int>, numPads> masterPadNote;
    // PURGE: sounds that no program uses
    int countUnusedSounds() const;
    int purgeUnusedSounds();                          // returns how many were removed
    bool isSoundUsed (int index) const;

    // ---- per drum MIDI settings (PROGRAM / DRUM screen)
    struct DrumSettings
    {
        std::atomic<bool> receiveProgramChange { true };
        std::atomic<bool> receiveVolume { true };
        std::atomic<int> midiVolume { 127 };          // Current val.
    };
    std::array<DrumSettings, numDrums> drumSettings;
    std::atomic<int> lastVelocity { 127 };            // "Velo:" fields show the last pad hit

    std::atomic<float> masterVolume { 0.8f };

    // Load a WAV/AIFF/FLAC file into sound memory (converted to float; keeps its rate).
    static std::optional<Sample> loadFile (const juce::File& f, juce::AudioFormatManager& fm);

private:
    void noteOn (int drum, int note, int velocity);
    void noteOff (int drum, int note);
    void startLayer (int drum, int note, int velocity, NoteParams& np, Variation var);

    // note variation received just before a note on (controllers 110 + 111), per drum
    std::array<Variation, numDrums> pendingVar {};
    std::array<int, numDrums> pendingVarHigh {};

    std::array<Voice, numVoices> voices;
    uint64_t voiceCounter = 0;

    // Sound memory. The vector is only resized on the message thread under `soundLock`;
    // the audio thread reads it under the same (uncontended, very short) lock.
    mutable juce::SpinLock soundLock;
    std::vector<SamplePtr> sounds;

    // all 24 programs exist from the start (the audio thread indexes them without locks)
    std::vector<std::unique_ptr<Program>> programs;
    std::atomic<int> numPrograms { 2 };
    SamplePtr previewSample;                  // under soundLock
    std::atomic<bool> previewPending { false }, stopPreviewPending { false }, killAllPending { false };
    std::array<std::atomic<int>, numDrums> drumPrograms;

    double rate = 44100.0;
};

} // namespace rks
