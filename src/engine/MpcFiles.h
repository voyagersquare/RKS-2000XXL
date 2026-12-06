#pragma once

#include "Sampler.h"
#include "SequenceData.h"

#include <functional>
#include <optional>

namespace rks { class Sequencer; }

namespace rks::mpcfile
{

// The file formats of the MPC2000XL disk, so sounds, programs and sequences can go
// between this program and the instrument (or other software that reads them):
//   .SND  one sound (16-bit, with its start / end / loop / tune / level / beats)
//   .PGM  one program; it names its sounds, which are .SND files in the same folder
//   .APS  all programs + the drum and mixer settings (and the names of all sounds)
//   .MID  one sequence as a standard MIDI file with the MPC2000XL's own text events
//   .ALL  all sequences and songs (read: the sequences)

// "KICK 1" -> 16 ASCII characters, padded with spaces (Č -> C ...)
juce::String akaiName (const juce::String& name, int length = 16);
// a name usable as a file name on the PC
juce::String fileName (const juce::String& name, const juce::String& extension);

// ---- SND
std::optional<Sample> readSnd (const juce::MemoryBlock& data);
juce::MemoryBlock writeSnd (const Sample& s);

// ---- PGM
// The program's sounds are named in the file; `soundIndex` turns a position in that list
// into a sound in memory (-1 = none).
juce::StringArray pgmSoundNames (const juce::MemoryBlock& data);
bool readPgm (const juce::MemoryBlock& data, Program& out, const std::vector<int>& soundIndex);
// `soundName` gives the name of a sound in memory
struct SliderSettings { int note = noteOff_, param = 0, low = -120, high = 120; };
juce::MemoryBlock writePgm (const Program& p, const std::function<juce::String (int)>& soundName,
                            const SliderSettings& slider);

// ---- APS
struct ApsSettings
{
    bool padToInternal = true;
};
juce::StringArray apsSoundNames (const juce::MemoryBlock& data);
// replaces the programs, the master pad assign, the drums' settings and mixers
bool readAps (const juce::MemoryBlock& data, Sampler& sampler, const std::vector<int>& soundIndex, ApsSettings& settings);
juce::MemoryBlock writeAps (Sampler& sampler, const juce::String& name, const ApsSettings& settings);

// ---- MID
bool readMid (const juce::MemoryBlock& data, Sequence& out);
juce::MemoryBlock writeMid (const Sequence& s);

// ---- ALL: the used sequences (index 0..98 -> sequence)
bool readAll (const juce::MemoryBlock& data, std::array<Sequence, 99>& out);
// ---- ALL: the 20 songs (unused ones get `defaultName` + number)
bool readAllSongs (const juce::MemoryBlock& data, std::array<Song, 20>& out, const juce::String& defaultName = "Song");
// ---- ALL: write all sequences, songs and the sequencer settings, like the MPC's SAVE ALL
juce::MemoryBlock writeAll (const rks::Sequencer& sq);

} // namespace rks::mpcfile
