#pragma once

#include "Sample.h"

#include <array>
#include <atomic>

namespace rks
{

// MIDI note range used by drum programs: notes 35..98 (64 notes), as on the MPC2000XL.
constexpr int firstDrumNote = 35;
constexpr int numDrumNotes = 64;
constexpr int numPads = 64; // 4 banks x 16 pads

// Default pad -> note assignment of a new program (pad A01 = note 37, A02 = 36, ...).
constexpr std::array<int, numPads> defaultPadNotes {
    37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53,
    54, 69, 81, 80, 65, 66, 76, 77, 56, 62, 63, 64, 73, 74, 71, 39,
    52, 57, 58, 59, 60, 61, 67, 68, 70, 72, 75, 78, 79, 35, 41, 50,
    83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98 };

enum class VoiceOverlap { poly, mono, noteOff };
enum class DecayMode { end, start };

// Parameters of one note in a drum program. Edited on the message thread and read
// by the audio thread at note-on, so every field is atomic.
struct NoteParams
{
    std::atomic<int> sampleIndex { -1 };   // index into the sampler's sound memory, -1 = none
    std::atomic<int> tune { 0 };           // 1/10 semitones, -120..120
    std::atomic<int> attack { 0 };         // 0..100
    std::atomic<int> decay { 5 };          // 0..100
    std::atomic<int> decayMode { (int) DecayMode::end };
    std::atomic<int> filterFreq { 100 };   // 0..100 (100 = open)
    std::atomic<int> filterRes { 0 };      // 0..15
    std::atomic<int> filterEnvAmount { 0 };// 0..100
    std::atomic<int> filterAttack { 0 };   // 0..100
    std::atomic<int> filterDecay { 0 };    // 0..100
    std::atomic<int> velToLevel { 100 };   // 0..100
    std::atomic<int> velToFilter { 0 };    // 0..100
    std::atomic<int> voiceOverlap { (int) VoiceOverlap::poly };
    std::atomic<int> muteGroup { 0 };      // 0 = off, 1..32
    std::atomic<int> level { 100 };        // mixer level 0..100
    std::atomic<int> pan { 0 };            // -50 (L) .. 50 (R)

    void reset()
    {
        sampleIndex = -1; tune = 0; attack = 0; decay = 5; decayMode = (int) DecayMode::end;
        filterFreq = 100; filterRes = 0; filterEnvAmount = 0; filterAttack = 0; filterDecay = 0;
        velToLevel = 100; velToFilter = 0; voiceOverlap = (int) VoiceOverlap::poly;
        muteGroup = 0; level = 100; pan = 0;
    }
};

struct Program
{
    juce::String name { "NewPgm-A" };
    std::array<NoteParams, numDrumNotes> notes;
    std::array<std::atomic<int>, numPads> padNote;

    Program()
    {
        for (int i = 0; i < numPads; ++i)
            padNote[(size_t) i] = defaultPadNotes[(size_t) i];
    }

    void reset (const juce::String& newName)
    {
        name = newName;
        for (auto& n : notes) n.reset();
        for (int i = 0; i < numPads; ++i)
            padNote[(size_t) i] = defaultPadNotes[(size_t) i];
    }

    NoteParams* forNote (int midiNote)
    {
        const int i = midiNote - firstDrumNote;
        return (i >= 0 && i < numDrumNotes) ? &notes[(size_t) i] : nullptr;
    }
};

} // namespace rks
