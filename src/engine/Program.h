#pragma once

#include "Effects.h"
#include "Sample.h"

#include <array>
#include <atomic>
#include <vector>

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
// how a note generates sound (program ASSIGN screen, Mode:)
enum class SoundMode { normal, simult, velSw, dcySw };
constexpr int noteOff_ = 34;   // "--/OFF" in note fields (one below the drum note range)

// Note variation (NOTE VARIATION slider, 16 LEVELS, the Tun: field of note events):
// which parameter of the note is changed, and the value.
enum class VarType { tuning, decay, attack, filter };
struct Variation
{
    int type = 0;    // VarType
    int value = 0;   // TUNING -120..120, DECAY / ATTACK 0..100, FILTER -50..50
    bool isNeutral() const { return type == (int) VarType::tuning && value == 0; }
};
// the variation travels to the sampler as two controller messages just before the note on
constexpr int varCcHigh = 110, varCcLow = 111;
inline void encodeVariation (Variation v, int& high, int& low)
{
    const int u = juce::jlimit (0, 240, v.value + 120);
    high = (v.type & 3) * 2 + (u >> 7);
    low = u & 127;
}
inline Variation decodeVariation (int high, int low)
{
    return { (high >> 1) & 3, ((high & 1) << 7 | (low & 127)) - 120 };
}
inline int varMin (int type) { return type == (int) VarType::tuning ? -120 : (type == (int) VarType::filter ? -50 : 0); }
inline int varMax (int type) { return type == (int) VarType::tuning ? 120 : (type == (int) VarType::filter ? 50 : 100); }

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
    // Mode: NORMAL / SIMULT (also play notes) / VEL SW / DCY SW (If over: .. use: note)
    std::atomic<int> soundMode { (int) SoundMode::normal };
    std::atomic<int> optNote1 { noteOff_ }, optNote2 { noteOff_ };
    std::atomic<int> optOver1 { 44 }, optOver2 { 88 };
    // Velo >> attack / start / pitch
    std::atomic<int> veloAttack { 0 };     // 0..100
    std::atomic<int> veloStart { 0 };      // 0..100
    std::atomic<int> veloPitch { 0 };      // -120..120
    // Mute assign: this note stops when one of these notes plays
    std::atomic<int> muteNote1 { noteOff_ }, muteNote2 { noteOff_ };
    // MIXER: individual output, effect send
    std::atomic<int> indivOut { 0 };       // 0 = off, 1..8 = mono outputs, 9..12 = pairs 1/2 .. 7/8
    std::atomic<int> indivLevel { 100 };   // 0..100
    std::atomic<int> followStereo { 0 };   // indiv. level follows the stereo level
    std::atomic<int> fxPath { 0 };         // 0 = off, 1 = M1, 2 = M2, 3 = R1, 4 = R2
    std::atomic<int> fxLevel { 100 };      // 0..100

    void copyFrom (const NoteParams& o)
    {
        for (auto f : allFields())
            (this->*f).store ((o.*f).load());
    }

    static const std::vector<std::atomic<int> NoteParams::*>& allFields()
    {
        static const std::vector<std::atomic<int> NoteParams::*> f {
            &NoteParams::sampleIndex, &NoteParams::tune, &NoteParams::attack, &NoteParams::decay,
            &NoteParams::decayMode, &NoteParams::filterFreq, &NoteParams::filterRes,
            &NoteParams::filterEnvAmount, &NoteParams::filterAttack, &NoteParams::filterDecay,
            &NoteParams::velToLevel, &NoteParams::velToFilter, &NoteParams::voiceOverlap,
            &NoteParams::muteGroup, &NoteParams::level, &NoteParams::pan, &NoteParams::soundMode,
            &NoteParams::optNote1, &NoteParams::optNote2, &NoteParams::optOver1, &NoteParams::optOver2,
            &NoteParams::veloAttack, &NoteParams::veloStart, &NoteParams::veloPitch,
            &NoteParams::muteNote1, &NoteParams::muteNote2,
            &NoteParams::indivOut, &NoteParams::indivLevel, &NoteParams::followStereo,
            &NoteParams::fxPath, &NoteParams::fxLevel };
        return f;
    }

    void reset()
    {
        sampleIndex = -1; tune = 0; attack = 0; decay = 5; decayMode = (int) DecayMode::end;
        filterFreq = 100; filterRes = 0; filterEnvAmount = 0; filterAttack = 0; filterDecay = 0;
        velToLevel = 100; velToFilter = 0; voiceOverlap = (int) VoiceOverlap::poly;
        muteGroup = 0; level = 100; pan = 0;
        soundMode = (int) SoundMode::normal; optNote1 = optNote2 = noteOff_; optOver1 = 44; optOver2 = 88;
        veloAttack = 0; veloStart = 0; veloPitch = 0; muteNote1 = muteNote2 = noteOff_;
        indivOut = 0; indivLevel = 100; followStereo = 0; fxPath = 0; fxLevel = 100;
    }

    // the MIXER values only (stereo level / pan, individual output, effect send)
    static const std::vector<std::atomic<int> NoteParams::*>& mixFields()
    {
        static const std::vector<std::atomic<int> NoteParams::*> f {
            &NoteParams::level, &NoteParams::pan, &NoteParams::indivOut, &NoteParams::indivLevel,
            &NoteParams::followStereo, &NoteParams::fxPath, &NoteParams::fxLevel };
        return f;
    }
    void copyMixFrom (const NoteParams& o)
    {
        for (auto f : mixFields())
            (this->*f).store ((o.*f).load (std::memory_order_relaxed), std::memory_order_relaxed);
    }
};

struct Program
{
    juce::String name { "NewPgm-A" };
    int programChange = 1;        // MIDI program change 1..128 that selects it
    bool masterAssign = false;    // Pad assign: MASTER (pads follow the master assign)
    std::array<NoteParams, numDrumNotes> notes;
    std::array<std::atomic<int>, numPads> padNote;
    std::array<FxSettings, numFxSets> fx;   // MULTI FX1, MULTI FX2, REVERB 1, REVERB 2

    Program()
    {
        resetFx();
        for (int i = 0; i < numPads; ++i)
            padNote[(size_t) i] = defaultPadNotes[(size_t) i];
    }

    void reset (const juce::String& newName, int pgmChange = 1)
    {
        name = newName;
        programChange = pgmChange;
        masterAssign = false;
        for (auto& n : notes) n.reset();
        for (int i = 0; i < numPads; ++i)
            padNote[(size_t) i] = defaultPadNotes[(size_t) i];
        resetFx();
    }

    void resetFx()
    {
        for (size_t i = 0; i < fx.size(); ++i)
            fx[i].reset (i >= 2);
    }

    void copyFrom (const Program& o)
    {
        name = o.name;
        programChange = o.programChange;
        masterAssign = o.masterAssign;
        for (size_t i = 0; i < notes.size(); ++i)
            notes[i].copyFrom (o.notes[i]);
        for (size_t i = 0; i < padNote.size(); ++i)
            padNote[i] = o.padNote[i].load();
        for (size_t i = 0; i < fx.size(); ++i)
            fx[i].copyFrom (o.fx[i]);
    }

    // the first pad playing a note, -1 if none
    int padForNote (int midiNote) const
    {
        for (int i = 0; i < numPads; ++i)
            if (padNote[(size_t) i] == midiNote)
                return i;
        return -1;
    }

    NoteParams* forNote (int midiNote)
    {
        const int i = midiNote - firstDrumNote;
        return (i >= 0 && i < numDrumNotes) ? &notes[(size_t) i] : nullptr;
    }
};

} // namespace rks
