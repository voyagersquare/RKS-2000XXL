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
    // counts every note on per drum and note (live pads and sequence playback): the panel
    // lights a pad when the count of its note changes
    uint32_t noteHitCount (int drum, int note) const
    {
        return juce::isPositiveAndBelow (drum, numDrums) && juce::isPositiveAndBelow (note, 128)
                   ? noteHits[(size_t) drum][(size_t) note].load (std::memory_order_relaxed) : 0u;
    }

    std::atomic<float> masterVolume { 0.8f };          // MAIN VOLUME knob (stereo outputs)
    // vintage sound: voices read 16-bit values with linear interpolation, and the outputs are
    // cut to 16 bits (no dither) and clipped like a 16-bit converter
    std::atomic<bool> vintage { false };

    // ---- MIXER
    static constexpr int maxOutputs = 10;              // stereo L/R + individual outputs 1..8
    // the drums' own mixer (used when a "mix source" is DRUM)
    std::array<std::array<NoteParams, numDrumNotes>, numDrums> drumMix;
    std::atomic<bool> stereoMixSourceDrum { false };   // Stereo mix source: DRUM / PROGRAM
    std::atomic<bool> indivFxSourceDrum { false };     // Indiv/fx source: DRUM / PROGRAM
    std::atomic<bool> copyPgmMixToDrum { true };       // Copy pgm mix to drum: YES / NO
    std::atomic<bool> recordMixChanges { false };      // Record mix changes: YES / NO
    std::atomic<int> masterLevelDb { 0 };              // Master level: -73 (-inf) .. +6 dB
    static constexpr int masterLevelOff = -73;
    std::atomic<int> fxDrum { 0 };                     // FX drum: whose program's effect settings play
    EffectsEngine effects;
    // the mixer values that route a note: the drum's or the program's, per the mix sources
    NoteParams& stereoMix (int drum, int note);
    NoteParams& indivFxMix (int drum, int note);
    void copyProgramMixToDrum (int drum);
    // the drum's mixer belongs to its current program (no copy at the next block)
    void markDrumMixCurrent (int drum) { mixProgramSeen[(size_t) drum] = drumPrograms[(size_t) drum].load(); }
    FxSettings& fxSet (int set) { return getProgram (drumPrograms[(size_t) juce::jlimit (0, numDrums - 1, fxDrum.load())]).fx[(size_t) juce::jlimit (0, numFxSets - 1, set)]; }

    // Load a WAV/AIFF/FLAC file into sound memory (converted to float; keeps its rate).
    static std::optional<Sample> loadFile (const juce::File& f, juce::AudioFormatManager& fm);

private:
    void noteOn (int drum, int note, int velocity);
    void noteOff (int drum, int note);
    void startLayer (int drum, int note, int layerNote, int velocity, NoteParams& np, Variation var);
    void handleMidi (const juce::MidiMessage& m);
    void renderVoices (float* const* outs, int numOuts, int from, int to);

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
    std::array<std::array<std::atomic<uint32_t>, 128>, numDrums> noteHits {};

    double rate = 44100.0;

    // mixing scratch (sized in prepare; longer blocks are processed in pieces)
    int chunkSize = 0;
    std::vector<float> tmpL, tmpR, dummyR;
    std::array<std::vector<float>, numFxSets * 2> sendBuf;
    std::array<float*, numFxSets * 2> sendPtr {};
    std::array<int, 128> lastCC {};                    // rotary speaker speed switch
    std::array<std::atomic<int>, numDrums> mixProgramSeen;  // for Copy pgm mix to drum
};

} // namespace rks
