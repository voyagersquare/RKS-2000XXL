#pragma once

#include "Sample.h"

#include <optional>
#include <vector>

namespace rks::soundedit
{

// TRIM > EDIT and the Sound window's operations. Each returns a new sound; the original
// is not changed (it may be playing). `st` / `end` is the selected section in frames.

Sample discard (const Sample& s, int st, int end);           // keep only the section
Sample section (const Sample& s, int st, int end);           // the section as a new sound
Sample insert (const Sample& s, const Sample& other, int at);// other sound inserted at `at`
Sample deleteSection (const Sample& s, int st, int end);
Sample silence (const Sample& s, int st, int end);
Sample reverse (const Sample& s, int st, int end);
// ratio 50..200 %: 200 = twice as long, same pitch. Preset 0..17 and variant 0..2 (A/B/C)
// choose the analysis window; adjust -50..50 favours transients (+) or bass (-).
Sample timeStretch (const Sample& s, double ratioPercent, int preset, int variant, int adjust);

std::pair<Sample, Sample> stereoToMono (const Sample& s);
Sample monoToStereo (const Sample& left, const Sample& right); // right is cut / padded to left's length
// quality 0..2 (LOW / MED / HIGH), bits 8..16
Sample resample (const Sample& s, double newRate, int quality, int bits);

// sound tempo for the BEAT LOOP FUNCTION (the tune changes it)
double sampleTempo (const Sample& s);                         // from the trim length and beats
double tunedTempo (const Sample& s);                          // with the sound's tune applied

// ZONE: n equal zones of the trimmed part
std::vector<std::pair<int, int>> equalZones (const Sample& s, int n);
// SLICE SOUND: each zone as a sound, `margin` frames longer (not the last one)
std::vector<Sample> slice (const Sample& s, const std::vector<std::pair<int, int>>& zones, int margin);

juce::StringArray stretchPresetNames();

} // namespace rks::soundedit
