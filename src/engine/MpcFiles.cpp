#include "MpcFiles.h"
#include "Sequencer.h"

#include <algorithm>
#include <cstring>
#include <map>

namespace rks::mpcfile
{

namespace
{
// ---------------------------------------------------------------- byte helpers
struct Reader
{
    const uint8_t* p;
    size_t size, pos = 0;
    bool ok = true;

    explicit Reader (const juce::MemoryBlock& m) : p (static_cast<const uint8_t*> (m.getData())), size (m.getSize()) {}
    bool has (size_t n) const { return ok && pos + n <= size; }
    int u8() { if (! has (1)) { ok = false; return 0; } return p[pos++]; }
    int s8() { return (int) (int8_t) (uint8_t) u8(); }
    int u16() { const int a = u8(); return a | (u8() << 8); }
    int s16() { return (int) (int16_t) (uint16_t) u16(); }
    uint32_t u32() { const uint32_t a = (uint32_t) u16(); return a | ((uint32_t) u16() << 16); }
    juce::String text (int n)
    {
        if (! has ((size_t) n)) { ok = false; return {}; }
        juce::String s;
        for (int i = 0; i < n; ++i)
        {
            const auto c = (char) p[pos + (size_t) i];
            if (c == 0) break;
            s += juce::String::charToString ((juce::juce_wchar) (uint8_t) c);
        }
        pos += (size_t) n;
        return s.trimEnd();
    }
    void skip (size_t n) { if (! has (n)) ok = false; else pos += n; }
};

struct Writer
{
    juce::MemoryOutputStream out;
    void u8 (int v) { out.writeByte ((char) (uint8_t) v); }
    void u16 (int v) { u8 (v & 255); u8 ((v >> 8) & 255); }
    void u32 (uint32_t v) { u16 ((int) (v & 0xffff)); u16 ((int) (v >> 16)); }
    void bytes (std::initializer_list<int> b) { for (int v : b) u8 (v); }
    void bytes (const uint8_t* b, size_t n) { for (size_t i = 0; i < n; ++i) u8 (b[i]); }
    // name padded with spaces, then a 0 byte (17 bytes for a 16 character name)
    void name (const juce::String& s, int length = 16) { const auto a = akaiName (s, length); for (int i = 0; i < length; ++i) u8 ((int) a[i]); u8 (0); }
    juce::MemoryBlock block() { return out.getMemoryBlock(); }
};

constexpr int lastNote = firstDrumNote + numDrumNotes - 1;
int noteFromFile (int v) { return v >= firstDrumNote && v <= lastNote ? v : noteOff_; }
int noteToFile (int v) { return v >= firstDrumNote && v <= lastNote ? v : 0; }

// The effect settings block of a program, as the instrument writes it for a new program
// (the effects themselves are kept in this program's own project files).
const uint8_t defaultFxBlock[200] = {
    0x02,0x00,0x48,0x00,0xd0,0x07,0x00,0x00,0x63,0x01,0x14,0x08,0x1d,0xfc,0x32,0x33,0x02,0x32,0x3c,0x08,
    0x05,0x0a,0x14,0x14,0x32,0x00,0x00,0x02,0x0f,0x19,0x00,0x05,0x41,0x14,0x1e,0x01,0x05,0x00,0x00,0x05,
    0x63,0x00,0xf4,0xff,0x0c,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02,0x00,0x4f,0x01,0x4f,0x01,0x00,0x42,
    0x4f,0x01,0x00,0x42,0x4f,0x01,0x00,0x42,0x32,0x00,0x63,0x28,0x00,0x3c,0x00,0x00,0xd0,0x07,0x00,0x00,
    0x63,0x01,0x14,0x08,0x1d,0xfc,0x32,0x33,0x02,0x32,0x3c,0x08,0x05,0x0a,0x14,0x14,0x32,0x00,0x00,0x02,
    0x0f,0x19,0x00,0x05,0x41,0x14,0x1e,0x01,0x05,0x00,0x00,0x05,0x63,0x00,0xf4,0xff,0x0c,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x02,0x00,0x4f,0x01,0x4f,0x01,0x00,0x42,0x4f,0x01,0x00,0x42,0x4f,0x01,0x00,0x42,
    0x32,0x00,0x63,0x28,0x00,0x3c,0x00,0x00,0x04,0x00,0x0c,0x00,0x00,0x00,0x32,0x00,0x23,0x00,0x3e,0x33,
    0x5a,0x32,0x14,0x00,0x00,0x00,0x32,0x00,0x23,0x00,0x3e,0x33,0x5a,0x32,0x14,0x00,0x00,0x00,0x32,0x00,
    0x23,0x00,0x3e,0x33,0x5a,0x32,0x14,0x00,0x00,0x00,0x32,0x00,0x23,0x00,0x3e,0x33,0x5a,0x32,0x14,0x00 };

// ---------------------------------------------------------------- program parts
// one note's parameters: the sound (1 byte in a PGM, 2 in an APS), then 24 bytes
void readNote (Reader& r, NoteParams& n, bool wideSound, const std::vector<int>& soundIndex)
{
    const int snd = wideSound ? r.u16() : r.u8();
    const int none = wideSound ? 0xffff : 0xff;
    n.sampleIndex = (snd == none || snd >= (int) soundIndex.size()) ? -1 : soundIndex[(size_t) snd];
    n.soundMode = juce::jlimit (0, 3, r.u8());
    n.optOver1 = r.u8();
    n.optNote1 = noteFromFile (r.u8());
    n.optOver2 = r.u8();
    n.optNote2 = noteFromFile (r.u8());
    n.voiceOverlap = juce::jlimit (0, 2, r.u8());
    n.muteNote1 = noteFromFile (r.u8());
    n.muteNote2 = noteFromFile (r.u8());
    n.tune = juce::jlimit (-120, 120, r.s16());
    n.attack = juce::jlimit (0, 100, r.u8());
    n.decay = juce::jlimit (0, 100, r.u8());
    n.decayMode = r.u8() != 0 ? 1 : 0;
    n.filterFreq = juce::jlimit (0, 100, r.u8());
    n.filterRes = juce::jlimit (0, 15, r.u8());
    n.filterAttack = juce::jlimit (0, 100, r.u8());
    n.filterDecay = juce::jlimit (0, 100, r.u8());
    n.filterEnvAmount = juce::jlimit (0, 100, r.u8());
    n.velToLevel = juce::jlimit (0, 100, r.u8());
    n.veloAttack = juce::jlimit (0, 100, r.u8());
    n.veloStart = juce::jlimit (0, 100, r.u8());
    n.velToFilter = juce::jlimit (0, 100, r.u8());
    r.u8();                                   // the note's slider parameter
    n.veloPitch = juce::jlimit (-120, 120, r.s8());
}

void writeNote (Writer& w, const NoteParams& n, bool wideSound, int fileSound)
{
    if (wideSound) w.u16 (fileSound < 0 ? 0xffff : fileSound);
    else           w.u8 (fileSound < 0 ? 0xff : fileSound);
    w.u8 (n.soundMode);
    w.u8 (n.optOver1);
    w.u8 (noteToFile (n.optNote1));
    w.u8 (n.optOver2);
    w.u8 (noteToFile (n.optNote2));
    w.u8 (n.voiceOverlap);
    w.u8 (noteToFile (n.muteNote1));
    w.u8 (noteToFile (n.muteNote2));
    w.u16 (n.tune.load() & 0xffff);
    w.u8 (n.attack); w.u8 (n.decay); w.u8 (n.decayMode);
    w.u8 (n.filterFreq); w.u8 (n.filterRes);
    w.u8 (n.filterAttack); w.u8 (n.filterDecay); w.u8 (n.filterEnvAmount);
    w.u8 (n.velToLevel); w.u8 (n.veloAttack); w.u8 (n.veloStart); w.u8 (n.velToFilter);
    w.u8 (0);
    w.u8 (n.veloPitch.load() & 0xff);
}

// a pad's mixer: effect path, level, pan, indiv. level, indiv. output, effect send level
void readMixer (Reader& r, NoteParams& n)
{
    n.fxPath = juce::jlimit (0, 4, r.u8());
    n.level = juce::jlimit (0, 100, r.u8());
    n.pan = juce::jlimit (-50, 50, r.u8() - 50);
    n.indivLevel = juce::jlimit (0, 100, r.u8());
    n.indivOut = juce::jlimit (0, 8, r.u8());
    n.fxLevel = juce::jlimit (0, 100, r.u8());
}

void writeMixer (Writer& w, const NoteParams& n)
{
    const int out = n.indivOut.load();
    w.u8 (n.fxPath);
    w.u8 (n.level);
    w.u8 (n.pan + 50);
    w.u8 (n.indivLevel);
    w.u8 (out > 8 ? 2 * (out - 8) - 1 : out);   // a pair is saved as its first output
    w.u8 (n.fxLevel);
}

void writeSlider (Writer& w, const SliderSettings& s)
{
    // note, then low / high of TUNING, DECAY, ATTACK, FILTER (the one in use gets the range)
    int lo[4] = { -120, 12, 0, -50 }, hi[4] = { 120, 45, 20, 50 };
    lo[s.param & 3] = s.low;
    hi[s.param & 3] = s.high;
    w.u8 (noteToFile (s.note));
    for (int i = 0; i < 4; ++i) { w.u8 (lo[i] & 0xff); w.u8 (hi[i] & 0xff); }
}

// the body that a PGM and each APS program share (after the name)
void readProgramBody (Reader& r, Program& p, bool wideSound, const std::vector<int>& soundIndex)
{
    r.skip (9);                                    // slider
    p.programChange = juce::jlimit (1, 128, r.u8() + 1);
    r.skip (5);
    for (auto& n : p.notes)
        readNote (r, n, wideSound, soundIndex);
    r.skip (1);
    for (auto& n : p.notes)
        readMixer (r, n);
    r.skip (3);
    for (int i = 0; i < numPads; ++i)
    {
        const int note = r.u8();
        p.padNote[(size_t) i] = note >= firstDrumNote && note <= lastNote ? note : defaultPadNotes[(size_t) i];
    }
    r.skip (200);                                  // effects
}

void writeProgramBody (Writer& w, const Program& p, bool wideSound, const std::function<int (int)>& fileSound,
                       const SliderSettings& slider, int sliderByte)
{
    writeSlider (w, slider);
    w.u8 (juce::jlimit (1, 128, p.programChange) - 1);
    w.bytes ({ 0x23, 0x40, 0x00, sliderByte, 0x00 });
    for (const auto& n : p.notes)
        writeNote (w, n, wideSound, fileSound (n.sampleIndex));
    w.u8 (0x06);
    for (const auto& n : p.notes)
        writeMixer (w, n);
    w.bytes ({ 0x00, 0x40, 0x00 });
    for (const auto& n : p.padNote)
        w.u8 (noteToFile (n));
    w.bytes (defaultFxBlock, sizeof (defaultFxBlock));
}

juce::StringArray readNames (Reader& r)
{
    juce::StringArray names;
    const int count = r.u16();
    for (int i = 0; i < count && r.ok; ++i)
        names.add (r.text (17));
    return names;
}

// note variation: Tun -120..120 is saved in steps of 2 around 64, Filter -50..50 around 50
int variationToFile (int type, int value)
{
    if (type == (int) VarType::tuning) return juce::jlimit (4, 124, (value + 128) / 2);
    if (type == (int) VarType::filter) return juce::jlimit (0, 100, value + 50);
    return juce::jlimit (0, 100, value);
}

int variationFromFile (int type, int v)
{
    if (type == (int) VarType::tuning) return juce::jlimit (-120, 120, v * 2 - 128);
    if (type == (int) VarType::filter) return juce::jlimit (-50, 50, v - 50);
    return juce::jlimit (0, 100, v);
}

int tsigFromBar (int ticksPerBeat, int barTicks, int& num, int& den)
{
    if (ticksPerBeat <= 0 || barTicks <= 0)
        return 0;
    den = juce::jlimit (1, 32, 384 / ticksPerBeat);
    num = juce::jlimit (1, 32, barTicks / ticksPerBeat);
    return 1;
}
} // namespace

// ================================================================ names
juce::String akaiName (const juce::String& name, int length)
{
    juce::String s;
    for (auto c : name)
    {
        switch (c)
        {
            case 0x10C: case 0x106: c = 'C'; break;   // Č Ć
            case 0x10D: case 0x107: c = 'c'; break;
            case 0x17D: c = 'Z'; break; case 0x17E: c = 'z'; break;
            case 0x160: c = 'S'; break; case 0x161: c = 's'; break;
            case 0x110: c = 'D'; break; case 0x111: c = 'd'; break;
            default: break;
        }
        s += juce::String::charToString (c >= 32 && c < 127 ? c : (juce::juce_wchar) '_');
    }
    return s.substring (0, length).paddedRight (' ', length);
}

juce::String fileName (const juce::String& name, const juce::String& extension)
{
    auto base = akaiName (name).trimEnd();
    for (auto bad : { '\\', '/', ':', '*', '?', '"', '<', '>', '|' })
        base = base.replaceCharacter (bad, '_');
    if (base.isEmpty())
        base = "NONAME";
    return base + extension.toUpperCase();
}

// ================================================================ SND
std::optional<Sample> readSnd (const juce::MemoryBlock& data)
{
    Reader r (data);
    if (r.u8() != 0x01 || r.u8() != 0x04)
        return std::nullopt;
    Sample s;
    s.name = r.text (17);
    s.level = juce::jlimit (0, 200, r.u8());
    s.tune = juce::jlimit (-120, 120, r.s8());
    const bool stereo = r.u8() != 0;
    const int start = (int) r.u32(), end = (int) r.u32(), frames = (int) r.u32(), loopLength = (int) r.u32();
    s.loop = r.u8() != 0;
    s.beats = juce::jlimit (1, 32, r.u8());
    s.sampleRate = r.u16();
    if (! r.ok || frames <= 0 || s.sampleRate <= 0 || ! r.has ((size_t) frames * (stereo ? 4 : 2)))
        return std::nullopt;
    s.data.setSize (stereo ? 2 : 1, frames);
    // 16-bit, the whole left channel first, then the right
    for (int c = 0; c < s.data.getNumChannels(); ++c)
    {
        auto* d = s.data.getWritePointer (c);
        for (int i = 0; i < frames; ++i)
            d[i] = (float) r.s16() / 32768.0f;
    }
    s.end = juce::jlimit (1, frames, end > 0 ? end : frames);
    s.start = juce::jlimit (0, s.end - 1, start);
    s.loopTo = juce::jlimit (0, s.end - 1, s.end - loopLength);
    return s;
}

juce::MemoryBlock writeSnd (const Sample& s)
{
    Writer w;
    const int frames = s.numFrames();
    const int end = juce::jlimit (1, juce::jmax (1, frames), s.end > 0 ? s.end : frames);
    w.bytes ({ 0x01, 0x04 });
    w.name (s.name);
    w.u8 (juce::jlimit (0, 200, s.level));
    w.u8 (s.tune & 0xff);
    w.u8 (s.isStereo() ? 1 : 0);
    w.u32 ((uint32_t) juce::jlimit (0, end - 1, s.start));
    w.u32 ((uint32_t) end);
    w.u32 ((uint32_t) frames);
    w.u32 ((uint32_t) juce::jmax (0, end - s.loopTo));
    w.u8 (s.loop ? 1 : 0);
    w.u8 (juce::jlimit (1, 32, s.beats));
    w.u16 ((int) std::lround (s.sampleRate));
    for (int c = 0; c < s.data.getNumChannels(); ++c)
    {
        const auto* d = s.data.getReadPointer (c);
        for (int i = 0; i < frames; ++i)
            w.u16 ((int) (int16_t) juce::jlimit (-32768, 32767, (int) std::lround (d[i] * 32767.0f)) & 0xffff);
    }
    return w.block();
}

// ================================================================ PGM
juce::StringArray pgmSoundNames (const juce::MemoryBlock& data)
{
    Reader r (data);
    if (r.u8() != 0x07 || r.u8() != 0x04)
        return {};
    return readNames (r);
}

bool readPgm (const juce::MemoryBlock& data, Program& out, const std::vector<int>& soundIndex)
{
    Reader r (data);
    if (r.u8() != 0x07 || r.u8() != 0x04)
        return false;
    readNames (r);
    r.skip (2);
    out.reset (r.text (17));
    readProgramBody (r, out, false, soundIndex);
    return r.ok;
}

juce::MemoryBlock writePgm (const Program& p, const std::function<juce::String (int)>& soundName,
                            const SliderSettings& slider)
{
    // the sounds the program plays, in the order of their first use
    std::vector<int> used;
    for (const auto& n : p.notes)
        if (n.sampleIndex >= 0 && std::find (used.begin(), used.end(), n.sampleIndex.load()) == used.end())
            used.push_back (n.sampleIndex);
    Writer w;
    w.bytes ({ 0x07, 0x04 });
    w.u16 ((int) used.size());
    for (int i : used)
        w.name (soundName (i));
    w.bytes ({ 0x1e, 0x00 });
    w.name (p.name);
    writeProgramBody (w, p, false, [&used] (int i)
    {
        const auto it = std::find (used.begin(), used.end(), i);
        return it == used.end() ? -1 : (int) (it - used.begin());
    }, slider, 0x19);
    return w.block();
}

// ================================================================ APS
juce::StringArray apsSoundNames (const juce::MemoryBlock& data)
{
    Reader r (data);
    if (r.u8() != 0x0a || r.u8() != 0x05)
        return {};
    return readNames (r);
}

bool readAps (const juce::MemoryBlock& data, Sampler& sampler, const std::vector<int>& soundIndex, ApsSettings& settings)
{
    Reader r (data);
    if (r.u8() != 0x0a || r.u8() != 0x05)
        return false;
    readNames (r);
    r.skip (2);
    r.text (17);                                     // the APS file's name
    settings.padToInternal = (r.u8() & 1) != 0;
    r.u8();                                          // pad assign (programs keep their own)
    const int src = r.u8();
    sampler.stereoMixSourceDrum = (src & 1) != 0;
    sampler.indivFxSourceDrum = (src & 2) != 0;
    const int flags = r.u8();
    sampler.copyPgmMixToDrum = (flags & 1) != 0;
    sampler.recordMixChanges = (flags & 16) != 0;
    sampler.fxDrum = juce::jlimit (0, Sampler::numDrums - 1, r.u8());
    r.skip (2);                                      // master level
    r.skip (1);
    for (auto& n : sampler.masterPadNote)
    {
        const int v = r.u8();
        n = v >= firstDrumNote && v <= lastNote ? v : n.load();
    }
    r.skip (7);
    std::array<int, Sampler::numDrums> drumPgm {};
    for (int d = 0; d < Sampler::numDrums; ++d)
    {
        for (auto& n : sampler.drumMix[(size_t) d])
            readMixer (r, n);
        r.skip (2);
        auto& ds = sampler.drumSettings[(size_t) d];
        ds.receiveProgramChange = r.u8() != 0;
        ds.receiveVolume = r.u8() != 0;
        ds.midiVolume = juce::jlimit (0, 127, r.u8());
        drumPgm[(size_t) d] = r.u8();
        r.skip (2);
        r.skip (d < Sampler::numDrums - 1 ? 4 : 1);
    }
    if (! r.ok)
        return false;

    int count = 0;
    while (r.has (1))
    {
        const int index = r.u8();
        if (index >= Sampler::maxPrograms)
            break;
        r.skip (5);
        auto& p = sampler.getProgram (index);
        p.reset (r.text (17));
        readProgramBody (r, p, true, soundIndex);
        if (! r.ok)
            return false;
        count = juce::jmax (count, index + 1);
    }
    sampler.setNumPrograms (juce::jmax (1, count));
    for (int d = 0; d < Sampler::numDrums; ++d)
    {
        sampler.drumProgram (d) = juce::jlimit (0, sampler.getNumPrograms() - 1, drumPgm[(size_t) d]);
        sampler.markDrumMixCurrent (d);   // the drums keep the mixers in the file
    }
    return true;
}

juce::MemoryBlock writeAps (Sampler& sampler, const juce::String& name, const ApsSettings& settings)
{
    Writer w;
    w.bytes ({ 0x0a, 0x05 });
    const int numSounds = sampler.getNumSounds();
    w.u16 (numSounds);
    for (int i = 0; i < numSounds; ++i)
    {
        auto s = sampler.getSound (i);
        w.name (s != nullptr ? s->name : juce::String());
    }
    w.bytes ({ 0x18, 0x00 });
    w.name (name);
    w.u8 (0xfe | (settings.padToInternal ? 1 : 0));
    w.u8 (0xd2);
    w.u8 ((sampler.stereoMixSourceDrum ? 1 : 0) | (sampler.indivFxSourceDrum ? 2 : 0));
    w.u8 (0x60 | (sampler.copyPgmMixToDrum ? 1 : 0) | (sampler.recordMixChanges ? 16 : 0));
    w.u8 (sampler.fxDrum);
    w.bytes ({ 0x00, 0x00 });
    w.u8 (0x40);
    for (const auto& n : sampler.masterPadNote)
        w.u8 (noteToFile (n));
    w.bytes ({ 0x04, 0x00, 0x88, 0x01, 0x40, 0x00, 0x06 });
    for (int d = 0; d < Sampler::numDrums; ++d)
    {
        for (const auto& n : sampler.drumMix[(size_t) d])
            writeMixer (w, n);
        const auto& ds = sampler.drumSettings[(size_t) d];
        w.bytes ({ 0x00, 0x00 });
        w.u8 (ds.receiveProgramChange ? 1 : 0);
        w.u8 (ds.receiveVolume ? 1 : 0);
        w.u8 (ds.midiVolume);
        w.u8 (sampler.drumProgram (d));
        w.u8 (ds.receiveProgramChange ? 1 : 0);
        w.u8 (ds.receiveVolume ? 1 : 0);
        if (d < Sampler::numDrums - 1) w.bytes ({ 0x7f, 0x40, 0x00, 0x06 });
        else                           w.u8 (0x7f);
    }
    for (int p = 0; p < sampler.getNumPrograms(); ++p)
    {
        w.u8 (p);
        w.bytes ({ 0x00, 0x07, 0x04, 0x1e, 0x00 });
        const auto& pg = sampler.getProgram (p);
        w.name (pg.name);
        writeProgramBody (w, pg, true, [] (int i) { return i; }, {}, 0x1a);
    }
    w.bytes ({ 0xff, 0xff });
    return w.block();
}

// ================================================================ MID
juce::MemoryBlock writeMid (const Sequence& s)
{
    constexpr int ppq = 96;
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    const double end = (double) s.lengthTicks();

    // track 1: the sequence (name, loop, tempo, time signature)
    {
        juce::MidiMessageSequence t;
        t.addEvent (juce::MidiMessage::textMetaEvent (3, "MPC2000XL 1.00  " + akaiName (s.name)), 0);
        t.addEvent (juce::MidiMessage::textMetaEvent (1, juce::String ("LOOP=") + (s.loop ? "ON " : "OFF")
                                                           + " START=000 END=END TEMPO=ON "), 0);
        t.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / juce::jmax (1.0, s.tempo))), 0);
        t.addEvent (juce::MidiMessage::timeSignatureMetaEvent (s.numOf (0), s.denOf (0)), 0);
        // the bars with another time signature, and the tempo change events
        for (int b = 1; b < s.bars; ++b)
            if (s.numOf (b) != s.numOf (b - 1) || s.denOf (b) != s.denOf (b - 1))
                t.addEvent (juce::MidiMessage::timeSignatureMetaEvent (s.numOf (b), s.denOf (b)), (double) s.barStart (b));
        if (s.tempoChangeOn)
            for (const auto& c : s.tempoChanges)
                t.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60000000.0 / juce::jmax (1.0, s.tempo * c.ratio / 1000.0))),
                            (double) c.tick);
        t.sort();
        t.addEvent (juce::MidiMessage::endOfTrack(), end);
        mf.addTrack (t);
    }
    for (int ti = 0; ti < (int) s.tracks.size(); ++ti)
    {
        const auto& tr = s.tracks[(size_t) ti];
        if (! tr.used && tr.events.empty() && tr.midiEvents.empty())
            continue;
        const int channel = (tr.midiOut > 0 ? (tr.midiOut - 1) % 16 : tr.drum) + 1;
        const int device = tr.midiOut > 0 ? (tr.midiOut - 1) & 31 : 0;
        const int flags = (tr.on ? 0x80 : 0) | 0x40 | (tr.midiOut > 0 ? 0x20 | device : 0);
        const int status = (tr.used ? 1 : 0) | (tr.on ? 2 : 0);
        auto hex = [] (int v) { return juce::String::toHexString (v & 255).paddedLeft ('0', 2).toUpperCase(); };
        juce::MidiMessageSequence t;
        t.addEvent (juce::MidiMessage::textMetaEvent (4, "        "), 0);
        t.addEvent (juce::MidiMessage::textMetaEvent (1, "TRACK DATA:" + hex (ti) + hex (flags) + "006403  "
                                                           + hex (tr.midiOut) + hex (tr.drum + 1) + hex (status) + "   "), 0);
        t.addEvent (juce::MidiMessage::textMetaEvent (3, akaiName (tr.name.isNotEmpty() ? tr.name
                                                                                         : "Track-" + juce::String (ti + 1).paddedLeft ('0', 2))), 0);
        for (const auto& e : tr.events)
        {
            const double at = (double) e.tick;
            if (! (e.varType == (int) VarType::tuning && e.tune == 0))
                // the note variation: a note off of note 0..3 (the parameter) just before the note
                t.addEvent (juce::MidiMessage::noteOff (channel, e.varType & 3, (juce::uint8) variationToFile (e.varType, e.tune)), at);
            t.addEvent (juce::MidiMessage::noteOn (channel, e.note, (juce::uint8) juce::jlimit (1, 127, e.velocity)), at);
            t.addEvent (juce::MidiMessage::noteOn (channel, e.note, (juce::uint8) 0), at + juce::jmax (1, e.duration));
        }
        for (const auto& e : tr.midiEvents)
            t.addEvent (e.toMessage (channel), (double) e.tick);
        t.addEvent (juce::MidiMessage::endOfTrack(), juce::jmax (end, t.getEndTime()));
        t.sort();
        mf.addTrack (t);
    }
    juce::MemoryOutputStream out;
    mf.writeTo (out, 1);
    return out.getMemoryBlock();
}

bool readMid (const juce::MemoryBlock& data, Sequence& out)
{
    juce::MemoryInputStream in (data, false);
    juce::MidiFile mf;
    if (! mf.readFrom (in) || mf.getNumTracks() == 0)
        return false;
    const int format = mf.getTimeFormat();
    if (format <= 0)
        return false;                                  // SMPTE time: not a sequencer file
    auto toTicks = [format] (double t) { return (int64_t) std::llround (t * 96.0 / format); };

    out = Sequence();
    out.used = true;
    out.name = "Sequence";
    int64_t lastTick = 0;
    bool tempoSet = false, tsigSet = false;
    std::vector<std::pair<int64_t, double>> tempoEvents;
    std::vector<std::pair<int64_t, std::pair<int, int>>> tsigEvents;
    int nextTrack = 0;

    for (int ti = 0; ti < mf.getNumTracks(); ++ti)
    {
        const auto& src = *mf.getTrack (ti);
        juce::String trackName;
        int trackFlags = -1, trackStatus = -1, trackDrum = -1, trackOut = -1;
        // MPC tracks know their number; other files fill the tracks in order (by channel for one-track files)
        std::map<int, Track> byChannel;
        int fixedIndex = -1;
        Variation pendingVar;

        for (int i = 0; i < src.getNumEvents(); ++i)
        {
            const auto& m = src.getEventPointer (i)->message;
            const int64_t tick = toTicks (m.getTimeStamp());
            if (m.isEndOfTrackMetaEvent())
                lastTick = juce::jmax (lastTick, tick);
            if (m.isTextMetaEvent())
            {
                const auto text = m.getTextFromTextMetaEvent();
                const int type = m.getMetaEventType();
                if (type == 3 && text.startsWith ("MPC2000XL"))
                    out.name = text.substring (16).trimEnd();
                else if (type == 3)
                    trackName = text.trimEnd();
                else if (type == 1 && text.startsWith ("LOOP="))
                    out.loop = text.startsWith ("LOOP=ON");
                else if (type == 1 && text.startsWith ("TRACK DATA:") && text.length() >= 13)
                {
                    const auto payload = text.substring (11);
                    fixedIndex = payload.substring (0, 2).getHexValue32();
                    trackFlags = payload.substring (2, 4).getHexValue32();
                    if (payload.length() >= 18)
                    {
                        trackOut = payload.substring (12, 14).getHexValue32();
                        trackDrum = payload.substring (14, 16).getHexValue32() - 1;
                        trackStatus = payload.substring (16, 18).getHexValue32();
                    }
                }
            }
            else if (m.isTempoMetaEvent())
            {
                const double bpm = juce::jlimit (30.0, 300.0, 60.0 / juce::jmax (1.0e-6, m.getTempoSecondsPerQuarterNote()));
                if (! tempoSet || tick == 0)
                    out.tempo = bpm;
                else
                    tempoEvents.push_back ({ tick, bpm });
                tempoSet = true;
            }
            else if (m.isTimeSignatureMetaEvent())
            {
                int n = 4, d = 4;
                m.getTimeSignatureInfo (n, d);
                n = juce::jlimit (1, 32, n);
                d = juce::jlimit (1, 32, d);
                if (! tsigSet || tick == 0) { out.tsigNum = n; out.tsigDen = d; }
                else tsigEvents.push_back ({ tick, { n, d } });
                tsigSet = true;
            }
            else if (m.isNoteOff() && ! m.isNoteOn() && m.getNoteNumber() < 4 && m.getRawDataSize() >= 3)
            {
                // MPC note variation in front of a note
                const int type = m.getNoteNumber();
                pendingVar = { type, variationFromFile (type, m.getRawData()[2]) };
            }
            else if (MidiEvent me; ! m.isNoteOnOrOff() && MidiEvent::fromMessage (m, me))
            {
                me.tick = tick;
                byChannel[fixedIndex >= 0 ? 0 : m.getChannel()].insertMidi (me);
                lastTick = juce::jmax (lastTick, tick);
            }
            else if (m.isNoteOn())
            {
                NoteEvent e;
                e.tick = tick;
                e.note = m.getNoteNumber();
                e.velocity = juce::jlimit (1, 127, (int) m.getVelocity());
                e.duration = 24;
                const int off = src.getIndexOfMatchingKeyUp (i);
                if (off >= 0)
                    e.duration = (int) juce::jmax ((int64_t) 1, toTicks (src.getEventPointer (off)->message.getTimeStamp()) - tick);
                e.varType = pendingVar.type;
                e.tune = pendingVar.value;
                pendingVar = {};
                auto& tr = byChannel[fixedIndex >= 0 ? 0 : m.getChannel()];
                tr.insert (e);
                lastTick = juce::jmax (lastTick, tick + e.duration);
            }
        }
        for (auto& [ch, tr] : byChannel)
        {
            int index = fixedIndex >= 0 && byChannel.size() == 1 ? fixedIndex : nextTrack;
            while (fixedIndex < 0 && index < 64 && out.tracks[(size_t) index].used)
                ++index;
            if (index >= 64)
                break;
            auto& dst = out.tracks[(size_t) index];
            dst.events = std::move (tr.events);
            dst.midiEvents = std::move (tr.midiEvents);
            dst.used = true;
            dst.name = trackName.isNotEmpty() ? trackName : "Track-" + juce::String (index + 1).paddedLeft ('0', 2);
            if (trackFlags >= 0)
                dst.on = (trackFlags & 0x80) != 0;
            if (trackStatus >= 0)
                dst.on = (trackStatus & 2) != 0;
            if (trackDrum >= 0 && trackDrum < 4)
                dst.drum = trackDrum;
            if (trackOut >= 0)
                dst.midiOut = juce::jlimit (0, 32, trackOut);
            nextTrack = index + 1;
        }
        // MPC files list their used tracks even without notes
        if (byChannel.empty() && fixedIndex >= 0 && fixedIndex < 64 && trackStatus >= 0 && (trackStatus & 1) != 0)
        {
            auto& dst = out.tracks[(size_t) fixedIndex];
            dst.used = true;
            dst.name = trackName;
            dst.on = (trackStatus & 2) != 0;
            if (trackDrum >= 0 && trackDrum < 4) dst.drum = trackDrum;
            if (trackOut >= 0) dst.midiOut = juce::jlimit (0, 32, trackOut);
        }
    }
    // later time signatures start at a bar: every bar from there on gets it
    std::sort (tsigEvents.begin(), tsigEvents.end());
    out.bars = 999;
    for (const auto& [tick, sig] : tsigEvents)
    {
        const int bar = out.barAt (tick);
        const int last = out.barAt (juce::jmax (lastTick, tick) + 1) + 1;
        out.changeTsig (bar, juce::jmin (998, last), sig.first, sig.second);
    }
    out.bars = (int) juce::jlimit (1, 999, out.barAt (juce::jmax<int64_t> (0, lastTick - 1)) + 1);
    if ((int) out.barTsig.size() > out.bars) out.barTsig.resize ((size_t) out.bars);
    if (out.hasBarTsig()) out.changeTsig (0, 0, out.numOf (0), out.denOf (0));   // all alike again: one signature
    for (const auto& [tick, bpm] : tempoEvents)
        out.tempoChanges.push_back ({ tick, juce::jlimit (1, 9999, (int) std::lround (bpm / out.tempo * 1000.0)) });
    out.sortTempoChanges();
    return true;
}

// ================================================================ ALL
bool readAllSongs (const juce::MemoryBlock& data, std::array<Song, 20>& out, const juce::String& defaultName)
{
    static const char magic[] = "MPC2KXL ALL 1.00";
    constexpr size_t songsStart = 2064 + 99 * 18;
    constexpr size_t songSize = 528;
    if (data.getSize() < songsStart + 20 * songSize || std::memcmp (data.getData(), magic, 16) != 0)
        return false;
    Reader r (data);
    for (int i = 0; i < 20; ++i)
    {
        // name 16, 250 steps (sequence, repeats; 0xff = end), 2 bytes, used, loop first / last step, loop on
        const size_t base = songsStart + (size_t) i * songSize;
        auto& sg = out[(size_t) i];
        sg = Song();
        r.pos = base;
        sg.name = r.text (16).trimEnd();
        for (int k = 0; k < Song::maxSteps; ++k)
        {
            const int seq = r.u8(), reps = r.u8();
            if (seq == 0xff)
                break;
            sg.steps.push_back ({ juce::jlimit (0, 98, seq), juce::jlimit (1, 99, reps) });
        }
        r.pos = base + 16 + 500 + 2;
        sg.used = (r.u8() & 1) != 0;
        sg.firstLoopStep = r.u8();
        sg.lastLoopStep = r.u8();
        sg.loop = (r.u8() & 1) != 0;
        const int last = juce::jmax (0, (int) sg.steps.size() - 1);
        sg.lastLoopStep = juce::jlimit (0, last, sg.lastLoopStep);
        sg.firstLoopStep = juce::jlimit (0, sg.lastLoopStep, sg.firstLoopStep);
        if (! sg.used)
            sg.name = defaultName + juce::String (i + 1).paddedLeft ('0', 2);
    }
    return true;
}

bool readAll (const juce::MemoryBlock& data, std::array<Sequence, 99>& out)
{
    static const char magic[] = "MPC2KXL ALL 1.00";
    if (data.getSize() < 16 || std::memcmp (data.getData(), magic, 16) != 0)
        return false;
    // header 2064 bytes, 99 sequence names (18 bytes), 20 songs (528 bytes), then the used sequences
    constexpr size_t sequencesStart = 2064 + 99 * 18 + 20 * 528;
    constexpr size_t eventsOffset = 10240;
    Reader r (data);
    r.pos = sequencesStart;
    for (auto& s : out)
        s = Sequence();

    while (r.has (eventsOffset))
    {
        const size_t base = r.pos;
        if (r.p[base] == 0xff)          // padding after the last event of a sequence
        {
            r.skip (8);
            continue;
        }
        const auto name = r.text (16);
        r.u16();
        const int index = r.u8();
        if (index < 1 || index > 99)
            return false;
        auto& s = out[(size_t) index - 1];
        s.used = true;
        s.name = name;
        r.pos = base + 22;
        s.tempo = juce::jlimit (30.0, 300.0, r.u16() / 10.0);
        r.pos = base + 26;
        s.bars = juce::jlimit (1, 999, r.u16());
        r.pos = base + 52;
        s.loop = (r.u8() & 1) != 0;
        // tracks
        for (int t = 0; t < 64; ++t)
        {
            auto& tr = s.tracks[(size_t) t];
            r.pos = base + 384 + (size_t) t * 16;
            tr.name = r.text (16);
            r.pos = base + 1408 + (size_t) t; tr.midiOut = juce::jlimit (0, 32, r.u8());
            r.pos = base + 1472 + (size_t) t; const int bus = r.u8(); tr.drum = bus >= 1 && bus <= 4 ? bus - 1 : 0;
            r.pos = base + 1536 + (size_t) t; tr.programChange = juce::jlimit (0, 128, r.u8());
            r.pos = base + 1600 + (size_t) t; tr.veloRatio = juce::jlimit (1, 200, r.u8());
            r.pos = base + 1664 + (size_t) t; const int st = r.u8();
            tr.used = (st & 1) != 0;
            tr.on = (st & 2) != 0;
        }
        // time signature of each bar (beat length and where the bar ends)
        {
            std::vector<std::pair<int, int>> sigs;
            int prevEnd = 0;
            for (int b = 0; b < s.bars && b < 999; ++b)
            {
                r.pos = base + 5379 + (size_t) b * 4;
                if (! r.has (4)) break;
                const int tpb = r.u8();
                const int barEnd = r.u8() | (r.u8() << 8) | (r.u8() << 16);
                int num = 4, den = 4;
                if (! tsigFromBar (tpb, barEnd - prevEnd, num, den)) break;
                sigs.push_back ({ num, den });
                prevEnd = barEnd;
            }
            if (! sigs.empty())
            {
                s.tsigNum = sigs[0].first; s.tsigDen = sigs[0].second;
                for (int b = 1; b < (int) sigs.size(); ++b)
                    if (sigs[(size_t) b] != sigs[0])
                        s.changeTsig (b, b, sigs[(size_t) b].first, sigs[(size_t) b].second);
            }
        }

        // events, 8 bytes each (a system exclusive one is longer), up to the end mark
        r.pos = base + eventsOffset;
        while (r.has (8))
        {
            const size_t e = r.pos;
            const uint32_t v = (uint32_t) r.p[e] | (uint32_t) r.p[e + 1] << 8 | (uint32_t) r.p[e + 2] << 16 | (uint32_t) r.p[e + 3] << 24;
            const int tick = (int) (v & 0xfffff);
            if (tick == 0xfffff)
            {
                r.pos = e + 8;
                break;
            }
            const int id = r.p[e + 4];
            if (id == 0xf0)
            {
                const size_t len = (size_t) r.p[e + 5] | (size_t) r.p[e + 6] << 8 | (size_t) r.p[e + 7] << 16;
                r.skip (8 + len + (8 - len % 8) % 8 + 8);
                continue;
            }
            if (id < 128)
            {
                const int track = (int) ((v >> 24) & 0x3f);
                const int duration = (int) (((v >> 20) & 0xf) << 10 | (v >> 30) << 8 | r.p[e + 5]);
                const int b6 = r.p[e + 6], b7 = r.p[e + 7];
                NoteEvent n;
                n.tick = tick;
                n.note = id;
                n.velocity = juce::jlimit (1, 127, b6 & 0x7f);
                n.duration = juce::jmax (1, duration);
                n.varType = ((b6 >> 7) << 1) | (b7 >> 7);
                n.tune = variationFromFile (n.varType, b7 & 0x7f);
                auto& tr = s.tracks[(size_t) track];
                tr.insert (n);
                tr.used = true;
            }
            r.skip (8);
        }
        if (! r.ok)
            return false;
    }
    return true;
}

// ---------------------------------------------------------------- ALL writing
namespace
{
struct AllWriter
{
    std::vector<uint8_t> b;
    explicit AllWriter (size_t size, uint8_t fill = 0) : b (size, fill) {}
    void u8 (size_t at, int v) { b[at] = (uint8_t) v; }
    void u16 (size_t at, int v) { b[at] = (uint8_t) (v & 0xff); b[at + 1] = (uint8_t) ((v >> 8) & 0xff); }
    void u24 (size_t at, int v) { u16 (at, v); b[at + 2] = (uint8_t) ((v >> 16) & 0xff); }
    void u32 (size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) b[at + (size_t) i] = (uint8_t) ((v >> (8 * i)) & 0xff); }
    void text (size_t at, const juce::String& t, size_t len)
    {
        const auto s = t.toStdString();
        for (size_t i = 0; i < len; ++i)
            b[at + i] = (uint8_t) (i < s.size() && (unsigned char) s[i] < 128 ? s[i] : ' ');
    }
};

// one note as an 8-byte ALL event
void putNote (std::vector<uint8_t>& out, const NoteEvent& e, int track)
{
    const int dur = juce::jlimit (1, 16383, e.duration);
    const uint32_t word = ((uint32_t) e.tick & 0xfffff) | ((uint32_t) ((dur >> 10) & 0xf) << 20)
                        | ((uint32_t) (track & 0x3f) << 24) | ((uint32_t) ((dur >> 8) & 3) << 30);
    for (int i = 0; i < 4; ++i)
        out.push_back ((uint8_t) ((word >> (8 * i)) & 0xff));
    out.push_back ((uint8_t) juce::jlimit (0, 127, e.note));
    out.push_back ((uint8_t) (dur & 0xff));
    const int type = e.varType & 3;
    out.push_back ((uint8_t) (juce::jlimit (1, 127, e.velocity) | (((type >> 1) & 1) << 7)));
    out.push_back ((uint8_t) (variationToFile (type, e.tune) | ((type & 1) << 7)));
}

constexpr size_t allHeaderSize = 2064;
constexpr size_t seqHeaderSize = 10240;

std::vector<uint8_t> sequenceChunk (const Sequence& s, int number, const std::array<juce::String, 32>& devices,
                                    int& noteSegments)
{
    // events of all tracks, by time
    struct Ev { int64_t tick; int track; const NoteEvent* e; };
    std::vector<Ev> evs;
    const auto len = s.lengthTicks();
    for (int t = 0; t < 64; ++t)
        for (const auto& e : s.tracks[(size_t) t].events)
            if (e.tick >= 0 && e.tick < len)
                evs.push_back ({ e.tick, t, &e });
    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.tick < b.tick; });
    noteSegments = (int) evs.size();

    std::vector<uint8_t> events;
    for (const auto& ev : evs)
        putNote (events, *ev.e, ev.track);
    for (int i = 0; i < 8; ++i)
        events.push_back (0xff);               // end of the events
    while (events.size() % 16 != 0)
        events.push_back (0xff);               // the chunk ends on a 16-byte boundary

    AllWriter w (seqHeaderSize);
    w.text (0, s.name, 16);
    const int half = (noteSegments & ~1) / 2;
    w.u16 (16, 1 + half);
    w.u8 (18, number);
    w.u8 (19, 1); w.u8 (20, 1);
    w.u16 (22, juce::roundToInt (s.tempo * 10.0));
    w.u8 (24, 4); w.u8 (25, 4);
    w.u16 (26, s.bars);
    const int last = (int) len;
    w.u24 (28, last);
    w.u24 (64, last);
    const auto big = (uint32_t) ((double) last * 5208.333333333333);
    w.u32 (32, 10000000); w.u32 (36, 10000000); w.u32 (40, big); w.u32 (44, big);
    w.u16 (48, 0);                              // loop from the first bar
    w.u16 (50, 0xffff);                         // to the end
    w.u8 (52, s.loop ? 1 : 0);
    w.u8 (59, 40); w.u8 (61, 128);
    w.text (120, "", 8);
    for (int i = 0; i < 32; ++i)
        w.text (128 + (size_t) i * 8, devices[(size_t) i], 8);
    for (int t = 0; t < 64; ++t)
    {
        const auto& tr = s.tracks[(size_t) t];
        w.text (384 + (size_t) t * 16, tr.name.isNotEmpty() ? tr.name : "Track-" + juce::String (t + 1).paddedLeft ('0', 2), 16);
        w.u8 (1408 + (size_t) t, tr.midiOut);
        w.u8 (1472 + (size_t) t, tr.drum + 1);
        w.u8 (1536 + (size_t) t, tr.programChange);
        w.u8 (1600 + (size_t) t, tr.veloRatio);
        w.u8 (1664 + (size_t) t, (tr.used ? 1 : 0) | (tr.on ? 2 : 0) | (tr.programChange > 0 ? 4 : 0));
    }
    w.u16 (1792, 1000); w.u16 (1806, 1000);
    w.u16 (1808, last % 65535); w.u8 (1810, last / 65536);
    w.u32 (1812, 10000000); w.u32 (1816, big);
    // bars: beat length and the end of each bar
    // (each bar its own: Change Tsig)
    for (int i = 0; i < s.bars && i < 999; ++i)
    {
        w.u8 (5379 + (size_t) i * 4, s.beatTicks (i));
        w.u24 (5380 + (size_t) i * 4, (int) s.barStart (i + 1));
    }
    w.u8 (5379 + (size_t) juce::jmin (s.bars, 998) * 4, s.beatTicks (juce::jmax (0, s.bars - 1)));

    auto out = std::move (w.b);
    out.insert (out.end(), events.begin(), events.end());
    return out;
}
} // namespace

juce::MemoryBlock writeAll (const Sequencer& sq)
{
    AllWriter h (allHeaderSize + 99 * 18 + 20 * 528);
    static const char magic[] = "MPC2KXL ALL 1.00";
    for (int i = 0; i < 16; ++i)
        h.u8 ((size_t) i, magic[i]);

    // defaults for new sequences (at 16)
    const size_t d = 16;
    h.text (d, "Sequence", 16);
    h.u8 (d + 16, 1); h.u8 (d + 19, 1); h.u8 (d + 20, 1);
    h.u16 (d + 22, 1200);
    h.u8 (d + 24, 4); h.u8 (d + 25, 4);
    h.u16 (d + 26, 2);
    for (int i = 0; i < 4; ++i)
        h.u32 (d + 32 + (size_t) i * 4, 2000000);
    h.u8 (d + 50, 0xff); h.u8 (d + 51, 0xff); h.u8 (d + 52, 1);
    h.text (d + 108, "", 8);
    h.text (d + 120, "", 8);
    for (int i = 0; i < 32; ++i)
        h.text (d + 128 + (size_t) i * 8, sq.deviceNames[(size_t) i], 8);
    for (int t = 0; t < 64; ++t)
    {
        h.text (d + 384 + (size_t) t * 16, "Track-" + juce::String (t + 1).paddedLeft ('0', 2), 16);
        h.u8 (d + 1472 + (size_t) t, 1);
        h.u8 (d + 1600 + (size_t) t, 100);
        h.u8 (d + 1664 + (size_t) t, 2);
    }

    // sequencer (at 1808)
    h.u8 (1808, sq.currentSeq);
    h.u8 (1810, sq.currentTrack);
    h.u16 (1812, juce::roundToInt (sq.masterTempoValue * 10.0));
    h.u8 (1814, sq.masterTempo ? 0 : 1);
    h.u8 (1815, sq.timingIndex);
    h.u8 (1817, sq.secondSeqOn ? 1 : 0);
    h.u8 (1818, sq.secondSeq);
    h.u8 (1820, 12);
    // count / metronome (at 1829)
    h.u8 (1829, sq.count ? 1 : 0);
    h.u8 (1830, sq.countInMode);
    h.u8 (1831, sq.clickVolume.load());
    h.u8 (1832, sq.clickRate);
    h.u8 (1833, sq.clickInPlay ? 1 : 0);
    h.u8 (1834, sq.clickInRec ? 1 : 0);
    h.u8 (1836, sq.waitForKey ? 1 : 0);
    h.u8 (1837, sq.clickSource.load());
    h.u8 (1838, sq.clickAccentPad);
    h.u8 (1839, sq.clickNormalPad);
    h.u8 (1840, sq.clickAccentVelo.load()); h.u8 (1841, sq.clickNormalVelo.load());
    // MIDI output and input (1842, 1843)
    h.u8 (1842, sq.softThru.load());
    h.u8 (1843, sq.receiveCh.load() + 1);
    h.u8 (1844, sq.sustainToDuration.load() ? 1 : 0);
    h.u8 (1845, sq.midiFilter.load() ? 1 : 0);
    for (int i = 0; i < 34; ++i)
        h.u8 (1848 + (size_t) i, i);
    for (int i = 0; i < 6; ++i)
        h.u8 (1882 + (size_t) i, sq.filterPass[(size_t) i].load() ? 1 : 0);
    for (int c = 0; c < 128; ++c)
        if (sq.filterPass[(size_t) (6 + c)].load())
            h.b[1888 + (size_t) c / 8] |= (uint8_t) (1u << (c % 8));
    // MIDI sync (1904)
    h.u8 (1904, sq.syncInMode.load());
    h.u8 (1905, sq.syncOutMode.load());
    h.u8 (1906, sq.shiftEarlyMs.load());
    h.u8 (1907, sq.sendMmc.load() ? 1 : 0);
    h.u8 (1908, sq.frameRate.load());
    h.u8 (1909, sq.syncInPort.load());
    h.u8 (1910, sq.syncOutPorts.load());
    h.text (1911, sq.defaultSongName, 16);
    // misc (1969): tap averaging, MMC in, MIDI switches
    h.u8 (1969, juce::jlimit (0, 2, sq.tapAveraging - 2));
    h.u8 (1970, sq.receiveMmc.load() ? 1 : 0);
    for (int i = 0; i < 4; ++i)
    {
        const int c = sq.midiSwCtrl[(size_t) i].load();
        h.u8 (1971 + (size_t) i * 2, c < 0 ? 0xff : c);
        h.u8 (1972 + (size_t) i * 2, sq.midiSwFunction[(size_t) i].load());
    }
    h.u8 (1982, 1);
    h.u8 (1984, 100);
    h.u8 (1985, sq.progChangeToSeq.load() ? 1 : 0);

    // sequence chunks first: their sizes go into the list of names
    std::vector<uint8_t> body;
    for (int i = 0; i < 99; ++i)
    {
        const auto& s = sq.sequences[(size_t) i];
        const size_t m = allHeaderSize + (size_t) i * 18;
        h.text (m, s.used ? s.name : juce::String ("(Unused)"), 16);
        if (! s.used)
            continue;
        int segments = 0;
        const auto chunk = sequenceChunk (s, i + 1, sq.deviceNames, segments);
        h.u16 (m + 16, 641 + (segments & ~1) / 2);
        body.insert (body.end(), chunk.begin(), chunk.end());
    }

    // songs
    for (int i = 0; i < 20; ++i)
    {
        const auto& sg = sq.songs[(size_t) i];
        const size_t base = allHeaderSize + 99 * 18 + (size_t) i * 528;
        h.text (base, sg.name, 16);
        for (int k = 0; k < Song::maxSteps; ++k)
        {
            const bool has = sg.used && k < (int) sg.steps.size();
            h.u8 (base + 16 + (size_t) k * 2, has ? sg.steps[(size_t) k].seq : 0xff);
            h.u8 (base + 17 + (size_t) k * 2, has ? sg.steps[(size_t) k].reps : 0xff);
        }
        h.u8 (base + 516, 0xff); h.u8 (base + 517, 0xff);
        h.u8 (base + 518, sg.used ? 1 : 0);
        h.u8 (base + 519, sg.firstLoopStep);
        h.u8 (base + 520, sg.lastLoopStep);
        h.u8 (base + 521, sg.loop ? 1 : 0);
    }

    juce::MemoryBlock mb (h.b.data(), h.b.size());
    mb.append (body.data(), body.size());
    return mb;
}

} // namespace rks::mpcfile
