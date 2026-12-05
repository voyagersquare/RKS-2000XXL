#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <memory>

namespace rks
{

// The effects (as the EB16 board): two multi-effects (M1, M2) made of DIST, FILT (4-band),
// MOD, ECHO and REV modules with three routings, and two reverbs (R1, R2) that can take
// their input from their own send, the M send, or a point inside a multi-effect.
// Every program keeps four settings sets: MULTI FX1, MULTI FX2, REVERB 1, REVERB 2.

enum FxP : int
{
    fxDistOn, fxFiltOn, fxModOn, fxEchoOn, fxRevOn, fxMixOn,
    // Effect Mixer window
    fxDirect, fxPatch, fxOutput, fxDistLev, fxDistPan, fxModLev, fxModPan, fxModWid, fxRevLev, fxRevPan,
    // DISTORTION / RINGMOD
    fxDistGain, fxDistLevel, fxRingFreq, fxRingDepth,
    // 4-BAND FILTER (frequencies are indexes into fxFrequencies)
    fxHighFreq, fxHighGain, fxMid1Freq, fxMid1Gain, fxMid1Q, fxMid1ModSpeed, fxMid1ModDepth,
    fxMid2Freq, fxMid2Gain, fxMid2Q, fxMid2ModSpeed, fxMid2ModDepth, fxLowFreq, fxLowGain,
    // MODULATION
    fxModType, fxModSpeed, fxModDepth, fxModFeedback,
    fxRotSpeed1, fxRotAccel, fxRotSpeed2, fxRotCtrl,
    fxApSpeed, fxApDepth, fxApMode,
    fxPitchL, fxPitchR, fxPitchDlyL, fxPitchDlyR, fxPitchFbL, fxPitchFbR,
    // DELAY / ECHO
    fxEchoType, fxEchoFbL, fxEchoFbR, fxEchoDlyL, fxEchoDlyR, fxEchoHfL, fxEchoHfR, fxEchoOffset,
    // REVERB
    fxRevType, fxRevPredelay, fxRevTime, fxRevDiffuse, fxRevNear, fxRevLf, fxRevHf,
    // REVERB 1 / 2: Input
    fxRevInput,
    fxNumParams
};

enum class ModType { phase, flange, chorus, rotary, fmodAutopan, pitchShift, pitchFeedback };
enum class EchoType { monoLeft, monoLR, xover, stereo };
enum class RevType { largeHall, smallHall, largeRoom, smallRoom, gated1, gated2, reverse };

struct FxParamInfo { const char* id; int min, max, def; };
const FxParamInfo& fxParamInfo (int p);
constexpr int numFxFrequencies = 31;
int fxFrequency (int index);                 // Hz
juce::String fxFrequencyText (int index);    // "3k1Hz", "280Hz", "10kHz"
juce::String fxPanText (int pan);            // L50 .. MID .. R50

constexpr int numFxSets = 4;                 // MULTI FX1, MULTI FX2, REVERB 1, REVERB 2

struct FxSettings
{
    std::array<std::atomic<int>, fxNumParams> v;
    FxSettings() { reset (false); }
    void reset (bool reverbSet);
    void copyFrom (const FxSettings& o) { for (int i = 0; i < fxNumParams; ++i) v[(size_t) i].store (o.v[(size_t) i].load()); }
    int get (int p) const noexcept { return v[(size_t) p].load (std::memory_order_relaxed); }
    void set (int p, int value) { const auto& i = fxParamInfo (p); v[(size_t) p].store (juce::jlimit (i.min, i.max, value)); }
};

class EffectsEngine
{
public:
    EffectsEngine();
    ~EffectsEngine();

    void prepare (double sampleRate, int maxBlock);
    void reset();
    // sends[set * 2 + 0/1]: what the voices sent to M1, M2, R1, R2 (left, right). The effect outputs
    // are added to outs: 0/1 = stereo, 2.. = individual outputs 1..8 (when there are such).
    // `controllers`: last value of each MIDI controller (rotary speaker speed switch).
    void process (const std::array<FxSettings, numFxSets>& sets, float* const* sends,
                  float* const* outs, int numOuts, int numFrames, const int* controllers);

    // SOLO / BYPASS of the effect window that is open (set, module 0..4 = DIST FILT MOD ECHO REV)
    std::atomic<int> soloSet { -1 }, soloModule { -1 };
    std::atomic<int> bypassSet { -1 }, bypassModule { -1 };

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace rks
