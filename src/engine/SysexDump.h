#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace rks::sysexdump
{

// MIDI/SYNC DUMP: a sequence (as a MIDI file) or all sequences and songs (as an .ALL file)
// sent as system exclusive messages:
//   F0 7D 'R' 'K' 'S' kind index partHi partLo last  <data, 7 bytes in 8>  F7
// 7D is the ID for non-commercial use; every part holds up to `partBytes` bytes.
enum Kind { sequence = 0, allSeqs = 1 };
constexpr int partBytes = 252;
constexpr uint8_t header[] { 0x7D, 'R', 'K', 'S' };

inline std::vector<juce::MidiMessage> encode (int kind, int index, const juce::MemoryBlock& data)
{
    std::vector<juce::MidiMessage> out;
    const auto* p = static_cast<const uint8_t*> (data.getData());
    const int total = (int) data.getSize();
    const int parts = juce::jmax (1, (total + partBytes - 1) / partBytes);
    for (int part = 0; part < parts; ++part)
    {
        std::vector<uint8_t> b (std::begin (header), std::end (header));
        b.push_back ((uint8_t) (kind & 0x7f));
        b.push_back ((uint8_t) (index & 0x7f));
        b.push_back ((uint8_t) ((part >> 7) & 0x7f));
        b.push_back ((uint8_t) (part & 0x7f));
        b.push_back (part == parts - 1 ? 1 : 0);
        const int from = part * partBytes, to = juce::jmin (total, from + partBytes);
        for (int g = from; g < to; g += 7)
        {
            uint8_t msbs = 0;
            const int n = juce::jmin (7, to - g);
            for (int k = 0; k < n; ++k)
                msbs |= (uint8_t) (((p[g + k] >> 7) & 1) << k);
            b.push_back (msbs);
            for (int k = 0; k < n; ++k)
                b.push_back ((uint8_t) (p[g + k] & 0x7f));
        }
        out.push_back (juce::MidiMessage::createSysExMessage (b.data(), (int) b.size()));
    }
    return out;
}

// collects the parts of a dump; `add` returns true when a dump is complete (then kind / index / data are set)
struct Receiver
{
    int kind = -1, index = 0, nextPart = 0;
    juce::MemoryBlock data, building;

    static bool isDump (const juce::MidiMessage& m)
    {
        if (! m.isSysEx() || m.getSysExDataSize() < 9)
            return false;
        const auto* d = m.getSysExData();
        return std::equal (std::begin (header), std::end (header), d);
    }

    bool add (const juce::MidiMessage& m)
    {
        if (! isDump (m))
            return false;
        const auto* d = m.getSysExData();
        const int size = m.getSysExDataSize();
        const int k = d[4], idx = d[5], part = (d[6] << 7) | d[7];
        const bool last = d[8] != 0;
        if (part == 0)
        {
            building.reset();
            kind = k; index = idx; nextPart = 0;
        }
        if (part != nextPart || k != kind || idx != index)
        {
            nextPart = -1;   // a part was lost: wait for the next dump
            return false;
        }
        ++nextPart;
        for (int i = 9; i < size;)
        {
            const uint8_t msbs = d[i++];
            for (int bit = 0; bit < 7 && i < size; ++bit)
            {
                const uint8_t v = (uint8_t) (d[i++] | (((msbs >> bit) & 1) << 7));
                building.append (&v, 1);
            }
        }
        if (! last)
            return false;
        data = building;
        building.reset();
        nextPart = -1;
        return true;
    }
};

} // namespace rks::sysexdump
