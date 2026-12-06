#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>
#include <algorithm>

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

// MIXER change recorded with "Record mix changes: YES" (STEREO MIX level / pan of a drum note)
struct MixEvent
{
    int64_t tick = 0;
    int note = 37;
    int param = 0;   // 0 = level (0..100), 1 = pan (-50..50)
    int value = 0;
    int pass = -1;
};

// other MIDI events of a track (recorded from MIDI IN, played to the track's MIDI OUT)
struct MidiEvent
{
    enum Type { pitchBend = 0, control = 1, program = 2, chPressure = 3, polyPressure = 4 };
    int64_t tick = 0;
    int type = control;
    int data1 = 0;   // pitch bend: 0..16383; control: number; program: 0..127; poly pressure: note; channel pressure: value
    int data2 = 0;   // control: value; poly pressure: value
    int pass = -1;

    juce::MidiMessage toMessage (int channel) const
    {
        switch (type)
        {
            case pitchBend:    return juce::MidiMessage::pitchWheel (channel, juce::jlimit (0, 16383, data1));
            case program:      return juce::MidiMessage::programChange (channel, juce::jlimit (0, 127, data1));
            case chPressure:   return juce::MidiMessage::channelPressureChange (channel, juce::jlimit (0, 127, data1));
            case polyPressure: return juce::MidiMessage::aftertouchChange (channel, juce::jlimit (0, 127, data1), juce::jlimit (0, 127, data2));
            default:           return juce::MidiMessage::controllerEvent (channel, juce::jlimit (0, 127, data1), juce::jlimit (0, 127, data2));
        }
    }
    // false for messages a track does not hold (notes, system messages)
    static bool fromMessage (const juce::MidiMessage& m, MidiEvent& e)
    {
        if (m.isPitchWheel())             { e.type = pitchBend; e.data1 = m.getPitchWheelValue(); e.data2 = 0; }
        else if (m.isController())        { e.type = control; e.data1 = m.getControllerNumber(); e.data2 = m.getControllerValue(); }
        else if (m.isProgramChange())     { e.type = program; e.data1 = m.getProgramChangeNumber(); e.data2 = 0; }
        else if (m.isChannelPressure())   { e.type = chPressure; e.data1 = m.getChannelPressureValue(); e.data2 = 0; }
        else if (m.isAftertouch())        { e.type = polyPressure; e.data1 = m.getNoteNumber(); e.data2 = m.getAfterTouchValue(); }
        else return false;
        return true;
    }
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
    std::vector<MixEvent> mixEvents; // sorted by tick
    std::vector<MidiEvent> midiEvents; // sorted by tick

    void insertMix (const MixEvent& e)
    {
        auto it = std::upper_bound (mixEvents.begin(), mixEvents.end(), e.tick,
                                    [] (int64_t t, const MixEvent& x) { return t < x.tick; });
        mixEvents.insert (it, e);
    }

    void insertMidi (const MidiEvent& e)
    {
        auto it = std::upper_bound (midiEvents.begin(), midiEvents.end(), e.tick,
                                    [] (int64_t t, const MidiEvent& x) { return t < x.tick; });
        midiEvents.insert (it, e);
    }

    void insert (const NoteEvent& e)
    {
        auto it = std::upper_bound (events.begin(), events.end(), e.tick,
                                    [] (int64_t t, const NoteEvent& x) { return t < x.tick; });
        events.insert (it, e);
    }
};

// TEMPO CHANGE event: from this tick on, the tempo is the sequence's tempo x ratio
struct TempoChange
{
    int64_t tick = 0;
    int ratio = 1000;   // 0.1 % steps (1000 = 100.0 %)
};

struct Sequence
{
    juce::String name;
    bool used = false;
    double tempo = 120.0;
    int bars = 2;
    bool loop = true;
    int tsigNum = 4, tsigDen = 4;      // the time signature of bars without their own
    // bars with their own time signature (Change Tsig): index = bar, {num, den}; may be shorter than `bars`
    std::vector<std::pair<int, int>> barTsig;
    std::vector<TempoChange> tempoChanges;   // sorted by tick
    bool tempoChangeOn = true;
    std::array<Track, 64> tracks;

    int numOf (int bar) const { return bar >= 0 && bar < (int) barTsig.size() ? barTsig[(size_t) bar].first : tsigNum; }
    int denOf (int bar) const { return bar >= 0 && bar < (int) barTsig.size() ? barTsig[(size_t) bar].second : tsigDen; }
    int barTicks (int bar) const { return 96 * 4 * numOf (bar) / juce::jmax (1, denOf (bar)); }
    int beatTicks (int bar) const { return 96 * 4 / juce::jmax (1, denOf (bar)); }
    bool hasBarTsig() const { return ! barTsig.empty(); }

    // start of a bar (bar may be == bars: the end)
    int64_t barStart (int bar) const
    {
        if (barTsig.empty())
            return (int64_t) ticksPerBar() * bar;
        int64_t t = 0;
        for (int b = 0; b < bar; ++b)
            t += barTicks (b);
        return t;
    }
    // the bar a tick is in (past the end: counted on with the last bar's length)
    int barAt (int64_t tick) const
    {
        if (barTsig.empty())
            return (int) (tick / juce::jmax (1, ticksPerBar()));
        int64_t t = 0;
        int b = 0;
        while (b < 9999)
        {
            const int len = barTicks (b);
            if (tick < t + len)
                return b;
            t += len;
            ++b;
        }
        return b;
    }

    // the time signature of bars from..to (inclusive) becomes num/den; notes keep their tick
    void changeTsig (int from, int to, int num, int den)
    {
        if (barTsig.empty() && from <= 0 && to >= bars - 1)
        {
            tsigNum = num; tsigDen = den;
            return;
        }
        while ((int) barTsig.size() < juce::jmax (bars, to + 1))
            barTsig.push_back ({ tsigNum, tsigDen });
        for (int b = juce::jmax (0, from); b <= to; ++b)
            barTsig[(size_t) b] = { num, den };
        // all bars alike again: one time signature
        bool same = true;
        for (int b = 1; b < bars; ++b)
            same = same && barTsig[(size_t) b] == barTsig[0];
        if (same)
        {
            tsigNum = barTsig[0].first; tsigDen = barTsig[0].second;
            barTsig.clear();
        }
    }

    // Change Tsig as the hardware does it: a bar that gets shorter loses the events past its new end,
    // and the bars after it move (earlier or later) with their events and tempo changes
    void applyTsig (int from, int to, int num, int den)
    {
        from = juce::jmax (0, from);
        to = juce::jmin (to, juce::jmax (0, bars - 1));
        if (to < from) return;
        for (int b = to; b >= from; --b)
        {
            const int64_t start = barStart (b), oldLen = barTicks (b);
            const int64_t newLen = 96 * 4 * num / juce::jmax (1, den);
            const int64_t delta = newLen - oldLen;
            if (delta == 0) continue;
            for (auto& t : tracks)
            {
                if (delta < 0)
                    t.events.erase (std::remove_if (t.events.begin(), t.events.end(),
                                                    [&] (const NoteEvent& e) { return e.tick >= start + newLen && e.tick < start + oldLen; }),
                                    t.events.end());
                for (auto& e : t.events)
                    if (e.tick >= start + oldLen) e.tick += delta;
                if (delta < 0)
                    t.mixEvents.erase (std::remove_if (t.mixEvents.begin(), t.mixEvents.end(),
                                                       [&] (const MixEvent& e) { return e.tick >= start + newLen && e.tick < start + oldLen; }),
                                       t.mixEvents.end());
                for (auto& e : t.mixEvents)
                    if (e.tick >= start + oldLen) e.tick += delta;
                if (delta < 0)
                    t.midiEvents.erase (std::remove_if (t.midiEvents.begin(), t.midiEvents.end(),
                                                        [&] (const MidiEvent& e) { return e.tick >= start + newLen && e.tick < start + oldLen; }),
                                        t.midiEvents.end());
                for (auto& e : t.midiEvents)
                    if (e.tick >= start + oldLen) e.tick += delta;
            }
            tempoChanges.erase (std::remove_if (tempoChanges.begin(), tempoChanges.end(),
                                                [&] (const TempoChange& c) { return delta < 0 && c.tick >= start + newLen && c.tick < start + oldLen; }),
                                tempoChanges.end());
            for (auto& c : tempoChanges)
                if (c.tick >= start + oldLen) c.tick += delta;
            changeTsig (b, b, num, den);
        }
    }

    void sortTempoChanges()
    {
        std::stable_sort (tempoChanges.begin(), tempoChanges.end(),
                          [] (const TempoChange& a, const TempoChange& b) { return a.tick < b.tick; });
    }

    // tempo at a tick (TEMPO CHANGE events applied when on)
    double tempoAt (int64_t tick) const
    {
        int ratio = 1000;
        if (tempoChangeOn)
            for (const auto& c : tempoChanges)
            {
                if (c.tick > tick) break;
                ratio = c.ratio;
            }
        return juce::jlimit (30.0, 300.0, tempo * ratio / 1000.0);
    }

    // tick -> bar / beat / clock (all from 0) and back
    void split (int64_t tick, int& bar, int& beat, int& clock) const
    {
        bar = barAt (tick);
        const int64_t in = tick - barStart (bar);
        const int bt = beatTicks (bar);
        beat = (int) (in / bt);
        clock = (int) (in % bt);
    }
    int64_t join (int bar, int beat, int clock) const
    {
        return barStart (juce::jmax (0, bar)) + (int64_t) beat * beatTicks (bar) + clock;
    }

    // bars [from, to) are inserted (count bars, at `at`) or removed: the per-bar signatures follow
    void insertBarSigs (int at, const std::vector<std::pair<int, int>>& sigs)
    {
        bool any = ! barTsig.empty();
        for (const auto& p : sigs) any = any || p != std::make_pair (tsigNum, tsigDen);
        if (! any) return;
        while ((int) barTsig.size() < juce::jmax (bars, at)) barTsig.push_back ({ tsigNum, tsigDen });
        barTsig.insert (barTsig.begin() + juce::jlimit (0, (int) barTsig.size(), at), sigs.begin(), sigs.end());
    }
    void eraseBarSigs (int from, int to)
    {
        if (barTsig.empty()) return;
        from = juce::jlimit (0, (int) barTsig.size(), from);
        to = juce::jlimit (from, (int) barTsig.size(), to);
        barTsig.erase (barTsig.begin() + from, barTsig.begin() + to);
    }
    std::vector<std::pair<int, int>> sigsOf (int from, int to) const
    {
        std::vector<std::pair<int, int>> v;
        for (int b = from; b < to; ++b) v.push_back ({ numOf (b), denOf (b) });
        return v;
    }

    int ticksPerBar() const { return 96 * 4 * tsigNum / juce::jmax (1, tsigDen); }
    int64_t lengthTicks() const
    {
        if (barTsig.empty())
            return (int64_t) ticksPerBar() * juce::jmax (1, bars);
        return barStart (juce::jmax (1, bars));
    }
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
