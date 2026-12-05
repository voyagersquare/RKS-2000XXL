#pragma once

#include "engine/Sampler.h"
#include "engine/Sequencer.h"

namespace rks::project
{

// A project file (.rksp) holds everything that is in the machine's memory: the sounds,
// the 24 programs, the 99 sequences and the sequencer settings. It is a zip archive with
// project.xml and the sounds as WAV files (sounds/001.wav ...), so the sounds can also be
// taken out with any zip program.
constexpr const char* extension = ".rksp";

juce::Result save (const juce::File& file, Sampler& sampler, Sequencer& sequencer);
juce::Result load (const juce::File& file, Sampler& sampler, Sequencer& sequencer, juce::AudioFormatManager& formats);

// a sound (frames [start, start + numFrames)) as a 24-bit WAV file in memory
juce::MemoryBlock wavData (const Sample& s, int start, int numFrames);

// back to a blank machine (the default kit is loaded by the caller)
void clear (Sampler& sampler, Sequencer& sequencer);

// summary of the project's contents without the audio, to detect unsaved changes
// (call with sequencer.lock held)
juce::int64 fingerprint (Sampler& sampler, Sequencer& sequencer);

} // namespace rks::project
