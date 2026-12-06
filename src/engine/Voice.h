#pragma once

#include "Program.h"

namespace rks
{

// One of the 32 sampler voices (renders unpanned; the sampler routes it through the mixer): sample playback with pitch, a 12 dB/oct resonant
// low-pass filter and attack/decay envelopes for amplitude and filter cutoff.
class Voice
{
public:
    struct StartInfo
    {
        SamplePtr sample;
        int note = 0;
        int velocity = 127;   // 1..127
        int tune = 0;         // total tune, 1/10 semitones
        int attack = 0, decay = 5;
        DecayMode decayMode = DecayMode::end;
        int filterFreq = 100, filterRes = 0, filterEnvAmount = 0, filterAttack = 0, filterDecay = 0;
        int velToLevel = 100, velToFilter = 0;
        int level = 100;      // MIDI volume (the mixer's level / pan are applied by the sampler)
        int mixNote = 0;      // the program note whose mixer settings route this voice (-1 = audition)
        int muteGroup = 0;
        int muteNote1 = noteOff_, muteNote2 = noteOff_; // Mute assign: notes that stop this one
        int drum = 0;
        int startOffset = 0;  // frames after the sound's start (Velo >> start)
        VoiceOverlap overlap = VoiceOverlap::poly;
    };

    void prepare (double outputSampleRate);
    void start (const StartInfo& info, uint64_t startOrder);
    void noteOff();            // only matters for NOTE OFF voice overlap
    void quickRelease();       // fast fade (voice stealing, mute groups, mono overlap)
    // vintage: linear interpolation of 16-bit sample values (closer to the hardware's playback)
    void renderAdd (float* left, float* right, int numFrames, bool vintage = false);

    bool isActive() const noexcept { return active; }
    int getNote() const noexcept { return startInfo.note; }
    int getMuteGroup() const noexcept { return startInfo.muteGroup; }
    int getDrum() const noexcept { return startInfo.drum; }
    int getMixNote() const noexcept { return startInfo.mixNote; }
    bool isMutedBy (int note) const noexcept { return startInfo.muteNote1 == note || startInfo.muteNote2 == note; }
    uint64_t getOrder() const noexcept { return order; }

private:
    static double attackSeconds (int v);
    static double decaySeconds (int v);
    float cutoffHz (float amount01) const;

    StartInfo startInfo;
    bool active = false;
    double outRate = 44100.0;
    double pos = 0.0, step = 1.0;
    uint64_t order = 0;

    // amplitude envelope
    enum class Stage { attack, sustain, decay, release, done } stage = Stage::done;
    float env = 0.0f, attackInc = 1.0f, decayMul = 0.0f, releaseMul = 0.0f;
    double decayStartPos = 0.0;

    // filter envelope (0..1)
    float fEnv = 0.0f, fAttackInc = 1.0f, fDecayMul = 1.0f;
    bool fAttacking = true;

    // state variable filter (TPT), one per channel
    float ic1[2] {}, ic2[2] {};
    float baseCutoff01 = 1.0f, res01 = 0.0f;
    bool filterOn = false;

    float gain = 1.0f;
};

} // namespace rks
