#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <vector>

namespace rks
{

// One recorded drum note.
struct NoteEvent
{
    int64_t tick = 0;     // position, 96 PPQ
    int note = 37;
    int velocity = 100;   // 1..127
    int duration = 24;    // ticks
    int pass = -1;        // recording pass that created it (to avoid double triggering while recording)
    int tune = 0;         // note variation value (Tun:), see Variation in Program.h
    int varType = 0;      // note variation parameter (VarType): TUNING / DECAY / ATTACK / FILTER
};

struct Track
{
    juce::String name;
    bool used = false;
    bool on = true;          // ON:YES/NO (mute)
    int drum = 0;            // DRUM1..4 (0..3)
    int midiOut = 0;         // 0 = OFF, 1..32
    int veloRatio = 100;     // Velo% 1..200
    int programChange = 0;   // 0 = OFF, 1..128
    std::vector<NoteEvent> events; // sorted by tick

    void insert (const NoteEvent& e)
    {
        auto it = std::upper_bound (events.begin(), events.end(), e.tick,
                                    [] (int64_t t, const NoteEvent& x) { return t < x.tick; });
        events.insert (it, e);
    }
};

struct Sequence
{
    juce::String name;
    bool used = false;
    double tempo = 120.0;
    int bars = 2;
    bool loop = true;
    int tsigNum = 4, tsigDen = 4;
    std::array<Track, 64> tracks;

    int ticksPerBar() const { return 96 * 4 * tsigNum / juce::jmax (1, tsigDen); }
    int64_t lengthTicks() const { return (int64_t) ticksPerBar() * juce::jmax (1, bars); }
};

// SONG mode: a list of steps, each plays a sequence a number of times.
struct SongStep
{
    int seq = 0;      // 0..98
    int reps = 1;     // 1..99
};

struct Song
{
    static constexpr int maxSteps = 250;
    juce::String name;
    bool used = false;
    std::vector<SongStep> steps;
    bool loop = false;
    int firstLoopStep = 0, lastLoopStep = 0;   // the loop goes from the end of lastLoopStep back to firstLoopStep
};

} // namespace rks
