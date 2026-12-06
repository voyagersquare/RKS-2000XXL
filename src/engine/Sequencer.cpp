#include "Sequencer.h"

#include <cmath>
#include <map>

namespace rks
{

const juce::StringArray Sequencer::punchModeNames { "PUNCH IN ONLY", "PUNCH OUT ONLY", "PUNCH IN OUT" };

bool Sequencer::punchAllows (int64_t t) const
{
    if (! autoPunch)
        return true;
    switch (punchMode)
    {
        case 0:  return t >= punchIn;
        case 1:  return t < punchOut;
        default: return t >= punchIn && t < punchOut;
    }
}

void Sequencer::fixTranspose()
{
    // (caller holds `lock`) MIDI tracks only: drum tracks keep their notes
    auto& sq = seq();
    const int64_t a = sq.barStart (transposeBarFrom);
    const int64_t b = sq.barStart (transposeBarTo + 1);
    for (int ti = 0; ti < 64; ++ti)
    {
        auto& tr = sq.tracks[(size_t) ti];
        if ((transposeTrack >= 0 && ti != transposeTrack) || tr.midiOut <= 0)
            continue;
        for (auto& e : tr.events)
            if (e.tick >= a && e.tick < b)
                e.note = juce::jlimit (0, 127, e.note + transposeAmount);
    }
    transposeAmount = 0;
}

const juce::StringArray Sequencer::syncModeNames { "OFF", "MIDI CLOCK", "TIME CODE" };
const juce::StringArray Sequencer::frameRateNames { "24", "25", "30D", "30" };
const juce::StringArray Sequencer::softThruNames { "OFF", "AS TRACK", "OMNI-A", "OMNI-B", "OMNI-AB" };

const juce::StringArray Sequencer::filterTypeNames = []
{
    juce::StringArray t { "NOTES", "PITCH BEND", "PROG CHANGE", "CH PRESSURE", "POLY PRESS", "EXCLUSIVE" };
    std::map<int, const char*> cc { { 0, "BANK SEL MSB" }, { 1, "MOD WHEEL" }, { 2, "BREATH CONT" }, { 4, "FOOT CONTROL" },
        { 5, "PORTA TIME" }, { 6, "DATA ENTRY" }, { 7, "MAIN VOLUME" }, { 8, "BALANCE" }, { 10, "PAN" },
        { 11, "EXPRESSION" }, { 12, "EFFECT 1" }, { 13, "EFFECT 2" }, { 16, "GEN.PUR. 1" }, { 17, "GEN.PUR. 2" },
        { 18, "GEN.PUR. 3" }, { 19, "GEN.PUR. 4" }, { 32, "BANK SEL LSB" }, { 64, "SUSTAIN" }, { 65, "PORTAMENTO" },
        { 66, "SOSTENUTO" }, { 67, "SOFT PEDAL" }, { 91, "REVERB DEPTH" }, { 93, "CHORUS DEPTH" },
        { 120, "ALL SOUND OFF" }, { 121, "RESET CTRL" }, { 122, "LOCAL ON/OFF" }, { 123, "ALL NOTES OFF" },
        { 124, "OMNI OFF" }, { 125, "OMNI ON" }, { 126, "MONO ON" }, { 127, "POLY ON" } };
    for (int i = 0; i < 128; ++i)
        t.add (juce::String (i).paddedLeft (' ', 3) + "-" + (cc.count (i) != 0 ? juce::String (cc[i]) : juce::String (i).paddedLeft (' ', 6)));
    return t;
}();

const juce::StringArray Sequencer::midiSwFunctionNames = []
{
    juce::StringArray t { "PLAY STRT", "PLAY", "STOP", "REC+PLAY", "ODUB+PLAY", "REC/PUNCH", "ODUB/PNCH", "TAP",
                          "PAD BNK A", "PAD BNK B", "PAD BNK C", "PAD BNK D" };
    for (int i = 1; i <= 16; ++i) t.add (" PAD  " + juce::String (i).paddedLeft (' ', 2));
    for (int i = 1; i <= 6; ++i) t.add ("   F" + juce::String (i));
    return t;
}();

const juce::StringArray Sequencer::timingNames { "OFF", "1/8", "1/8(3)", "1/16", "1/16(3)", "1/32", "1/32(3)" };

int Sequencer::timingTicks (int index)
{
    static constexpr int ticks[] = { 1, 48, 32, 24, 16, 12, 8 };
    return ticks[juce::jlimit (0, 6, index)];
}

int64_t Sequencer::correctTick (int64_t tick, int timingIndex, int swingPercent, int shiftTicks)
{
    const int grid = timingTicks (timingIndex);
    int64_t k = (tick + grid / 2) / grid;
    int64_t q = k * grid;
    // swing: the 2nd step of each pair moves later (50 % = straight, 66 % = triplet feel)
    if ((timingIndex == 1 || timingIndex == 3) && swingPercent != 50 && (k % 2) == 1)
        q = (k - 1) * grid + (int64_t) std::llround (2.0 * grid * swingPercent / 100.0);
    return juce::jmax<int64_t> (0, q + shiftTicks);
}

void Sequencer::applyUserDefaults()
{
    const auto& d = userDefaults;
    for (auto& s : sequences)
    {
        if (s.used)
            continue;
        s.tempo = d.tempo; s.tsigNum = d.tsigNum; s.tsigDen = d.tsigDen; s.loop = d.loop; s.bars = d.bars;
        for (auto& t : s.tracks)
        {
            t.drum = d.tracks[0].drum; t.midiOut = d.tracks[0].midiOut;
            t.veloRatio = d.tracks[0].veloRatio; t.programChange = d.tracks[0].programChange;
        }
    }
}

Sequence Sequencer::blankSequence (int index)
{
    Sequence sq;
    sq.name = "Sequence" + juce::String (index + 1).paddedLeft ('0', 2);
    for (int k = 0; k < (int) sq.tracks.size(); ++k)
        sq.tracks[(size_t) k].name = "Track-" + juce::String (k + 1).paddedLeft ('0', 2);
    return sq;
}

Song Sequencer::blankSong (int index, const juce::String& defaultName)
{
    Song sg;
    sg.name = defaultName + juce::String (index + 1).paddedLeft ('0', 2);
    return sg;
}

const juce::StringArray Sequencer::convertTrackStatusNames { "REFERENCED TO 1ST SQ", "OFF TRACKS IGNORED", "MERGED ON MIDI CH." };

Sequence Sequencer::songToSequence (const Song& sg, const std::array<Sequence, 99>& seqs, int trackStatus)
{
    Sequence out = blankSequence (0);
    out.name = sg.name;
    out.loop = false;
    const Sequence* first = nullptr;
    std::array<bool, 64> settingsTaken {};
    std::vector<std::pair<int, int>> mergeKeys;   // (midiOut, drum) of each merged track
    int64_t offset = 0;
    std::vector<std::pair<int, int>> barSigs;

    for (const auto& st : sg.steps)
    {
        const auto& sq = seqs[(size_t) juce::jlimit (0, 98, st.seq)];
        if (! sq.used)
            continue;
        if (first == nullptr)
        {
            first = &sq;
            out.tempo = sq.tempo;
            out.tsigNum = sq.tsigNum;
            out.tsigDen = sq.tsigDen;
        }
        const auto len = sq.lengthTicks();
        for (int r = 0; r < juce::jmax (1, st.reps); ++r)
        {
            for (int b = 0; b < sq.bars; ++b)
                barSigs.push_back ({ sq.numOf (b), sq.denOf (b) });
            for (const auto& c : sq.tempoChanges)
                if (c.tick < len)
                    out.tempoChanges.push_back ({ c.tick + offset, (int) std::lround (c.ratio * sq.tempo / juce::jmax (1.0, out.tempo)) });
            for (int t = 0; t < 64; ++t)
            {
                const auto& src = sq.tracks[(size_t) t];
                if (! src.used && src.events.empty() && src.midiEvents.empty())
                    continue;
                if (trackStatus == 1 && ! src.on)
                    continue;
                int dest = t;
                if (trackStatus == 2)
                {
                    const std::pair<int, int> key { src.midiOut, src.midiOut == 0 ? src.drum : -1 };
                    auto it = std::find (mergeKeys.begin(), mergeKeys.end(), key);
                    if (it == mergeKeys.end())
                    {
                        if (mergeKeys.size() >= 64)
                            continue;
                        mergeKeys.push_back (key);
                        it = mergeKeys.end() - 1;
                    }
                    dest = (int) (it - mergeKeys.begin());
                }
                auto& d = out.tracks[(size_t) dest];
                if (! settingsTaken[(size_t) dest])
                {
                    // the track settings of the first sequence that has this track
                    const auto& ref = (trackStatus == 2 || first == nullptr) ? src : first->tracks[(size_t) t];
                    d.name = ref.name; d.on = trackStatus == 1 ? true : ref.on; d.drum = ref.drum;
                    d.midiOut = ref.midiOut; d.veloRatio = ref.veloRatio; d.programChange = ref.programChange;
                    settingsTaken[(size_t) dest] = true;
                }
                d.used = true;
                for (const auto& e : src.events)
                    if (e.tick < len)
                    {
                        auto c = e;
                        c.tick += offset;
                        c.pass = -1;
                        d.events.push_back (c);
                    }
                for (const auto& e : src.midiEvents)
                    if (e.tick < len) { auto c = e; c.tick += offset; c.pass = -1; d.midiEvents.push_back (c); }
                for (const auto& e : src.mixEvents)
                    if (e.tick < len) { auto c = e; c.tick += offset; c.pass = -1; d.mixEvents.push_back (c); }
            }
            offset += len;
        }
    }
    for (auto& t : out.tracks)
    {
        std::stable_sort (t.events.begin(), t.events.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.tick < b.tick; });
        std::stable_sort (t.midiEvents.begin(), t.midiEvents.end(), [] (const MidiEvent& a, const MidiEvent& b) { return a.tick < b.tick; });
        std::stable_sort (t.mixEvents.begin(), t.mixEvents.end(), [] (const MixEvent& a, const MixEvent& b) { return a.tick < b.tick; });
    }
    out.bars = juce::jlimit (1, 999, (int) barSigs.size());
    for (int b = 0; b < out.bars; ++b)
        out.changeTsig (b, b, barSigs[(size_t) b].first, barSigs[(size_t) b].second);
    out.used = first != nullptr;
    return out;
}

void Sequencer::selectSongStep (int step)
{
    // (caller holds `lock`, transport stopped)
    const auto& sg = song();
    songStep = juce::jlimit (0, (int) sg.steps.size(), step);   // == size: "(end of song)"
    songRep = 0;
    if (songStep < (int) sg.steps.size())
        currentSeq = juce::jlimit (0, 98, sg.steps[(size_t) songStep].seq);
    locate (0);
}

int Sequencer::songBarsBefore() const
{
    const auto& sg = songs[(size_t) currentSong];
    int bars = 0;
    for (int i = 0; i < juce::jmin (songStep, (int) sg.steps.size()); ++i)
    {
        const auto& st = sg.steps[(size_t) i];
        const auto& sq = sequences[(size_t) juce::jlimit (0, 98, st.seq)];
        if (sq.used)
            bars += sq.bars * st.reps;
    }
    return bars + songRep * sequences[(size_t) currentSeq].bars;
}

void Sequencer::recordMixChange (int note, int param, int value)
{
    if (! playing.load() || getRecMode() == RecMode::none || countInLeft.load() > 0)
        return;
    const int64_t t = tick.load();
    if (! punchAllows (t))
        return;
    auto& sq = sequences[(size_t) currentSeq];
    auto& tr = sq.tracks[(size_t) currentTrack];
    // one value per note and parameter at a tick
    tr.mixEvents.erase (std::remove_if (tr.mixEvents.begin(), tr.mixEvents.end(),
                                        [&] (const MixEvent& e) { return e.tick == t && e.note == note && e.param == param; }),
                        tr.mixEvents.end());
    tr.insertMix ({ t, note, param, value, pass });
    tr.used = sq.used = true;
}

void Sequencer::locateSongBar (int bar)
{
    const auto& sg = song();
    bar = juce::jmax (0, bar);
    for (int i = 0; i < (int) sg.steps.size(); ++i)
    {
        const auto& st = sg.steps[(size_t) i];
        const auto& sq = sequences[(size_t) juce::jlimit (0, 98, st.seq)];
        if (! sq.used)
            continue;
        const int stepBars = sq.bars * st.reps;
        if (bar < stepBars || i == (int) sg.steps.size() - 1)
        {
            selectSongStep (i);
            const int in = juce::jmin (bar, stepBars - 1);
            songRep = juce::jlimit (0, st.reps - 1, in / juce::jmax (1, sq.bars));
            locate (sq.barStart (in - songRep * sq.bars));
            return;
        }
        bar -= stepBars;
    }
}

bool Sequencer::advanceSong()
{
    const auto& sg = song();
    const int n = (int) sg.steps.size();
    if (! juce::isPositiveAndBelow (songStep, n))
        return false;
    if (++songRep < sg.steps[(size_t) songStep].reps)
        return true;                       // the same step again
    songRep = 0;
    int step = songStep;
    for (int guard = 0; guard <= n; ++guard)
    {
        if (sg.loop && step == juce::jlimit (0, n - 1, sg.lastLoopStep))
            step = juce::jlimit (0, n - 1, sg.firstLoopStep);
        else if (++step >= n)
            return false;                  // end of song
        const int sq = juce::jlimit (0, 98, sg.steps[(size_t) step].seq);
        if (sequences[(size_t) sq].used)   // steps with an unused sequence are skipped
        {
            songStep = step;
            currentSeq = sq;
            return true;
        }
    }
    return false;
}

Sequencer::Sequencer()
{
    for (int i = 0; i < (int) sequences.size(); ++i)
        sequences[(size_t) i] = blankSequence (i);
    for (int i = 0; i < numSongs; ++i)
        songs[(size_t) i] = blankSong (i);
    for (auto& f : filterPass) f = true;
    for (auto& c : midiSwCtrl) c = -1;
    for (int i = 0; i < 4; ++i) midiSwFunction[(size_t) i] = i == 0 ? 0 : (i == 1 ? 2 : (i == 2 ? 3 : 7));
    for (auto& h : heldPadNote) h = -1;
    for (auto& v : heldPadVelocity) v = 100;
    recStart.fill (-1);
    offs.reserve (512);
}

void Sequencer::prepare (double sampleRate, int maxBlockSize)
{
    rate = sampleRate;
    clickBuf.setSize (1, juce::jmax (maxBlockSize, 4096) * 2);
    outBuf.ensureSize (8192);
    portBuf[0].ensureSize (4096);
    portBuf[1].ensureSize (4096);
}

// ------------------------------------------------------------------ transport
void Sequencer::play (bool fromStart, RecMode mode)
{
    if (playing.load())
    {
        setRecMode (mode == RecMode::none ? getRecMode() : mode);
        return;
    }
    if (fromStart)
        pendingLocate.store (0);
    recMode.store ((int) mode);
    // (caller holds `lock`)
    const bool counting = count && (mode != RecMode::none ? countInMode >= 1 : (countInMode == 2 && fromStart));
    countInLeft.store (counting ? countInLength() : 0);
    if (mode != RecMode::none)
    {
        seq().used = true;
        track().events.reserve (track().events.size() + 4096); // no allocation while recording
    }
    startFresh.store (true);
    playing.store (true);
}

void Sequencer::stop()
{
    if (playing.load())
        stopRequested.store (true);
    recMode.store (0);
    countInLeft.store (0);
}

juce::String Sequencer::positionString()
{
    // (caller holds `lock`)
    const auto& sq = seq();
    const int64_t t = tick.load();
    const int bar = sq.barAt (t);
    const int beatTicks = sq.beatTicks (bar);
    const int64_t inBar = t - sq.barStart (bar);
    return juce::String (bar + 1).paddedLeft ('0', 3) + "." + juce::String (inBar / beatTicks + 1).paddedLeft ('0', 2)
         + "." + juce::String (inBar % beatTicks).paddedLeft ('0', 2);
}

// ------------------------------------------------------------------ audio thread
void Sequencer::addOff (int64_t offTick, int note, int channel, int port)
{
    if (offs.size() < offs.capacity())
        offs.push_back ({ offTick, note, channel, port });
}

void Sequencer::emit (int port, const juce::MidiMessage& m, int samplePos)
{
    (port == 0 ? outBuf : portBuf[(port - 1) & 1]).addEvent (m, samplePos);
}

void Sequencer::emitToTrackOut (const Track& tr, const juce::MidiMessage& m, int samplePos)
{
    // MIDI OUT: channel 1..16 = port A, 17..32 = port B
    if (tr.midiOut <= 0)
        return;
    auto out = m;
    out.setChannel ((tr.midiOut - 1) % 16 + 1);
    portBuf[tr.midiOut > 16 ? 1 : 0].addEvent (out, samplePos);
    outActivity.fetch_or (uint64_t (1) << (tr.midiOut - 1));
}

void Sequencer::flushOffs (int samplePos)
{
    for (const auto& o : offs)
        emit (o.port, juce::MidiMessage::noteOff (o.channel, o.note), samplePos);
    offs.clear();
}

void Sequencer::finishHeldRecordings (Sequence& sq)
{
    auto& tr = sq.tracks[(size_t) currentTrack];
    for (auto& e : tr.events)
        if (e.duration < 0)
            e.duration = 24;
    recStart.fill (-1);
}

void Sequencer::noteOnOut (int channel, int note, int velocity, Variation v, int samplePos)
{
    if (! v.isNeutral())
    {
        int hi = 0, lo = 0;
        encodeVariation (v, hi, lo);
        outBuf.addEvent (juce::MidiMessage::controllerEvent (channel, varCcHigh, hi), samplePos);
        outBuf.addEvent (juce::MidiMessage::controllerEvent (channel, varCcLow, lo), samplePos);
    }
    outBuf.addEvent (juce::MidiMessage::noteOn (channel, note, (juce::uint8) juce::jlimit (1, 127, velocity)), samplePos);
}

void Sequencer::recordNoteOn (Sequence& sq, int note, int velocity, Variation v)
{
    if (! punchAllows (tick.load()))
        return;                         // outside the auto punch range
    const int64_t len = sq.lengthTicks();
    const int64_t raw = tick.load() + (tickFrac >= 0.5 ? 1 : 0);
    int64_t q = correctTick (raw, timingIndex, swing, shiftTicks());
    int notePass = pass;
    if (q >= len)
    {
        if (sq.loop) { q -= len; ++notePass; } // belongs to the start of the next pass
        else q = len - 1;
    }
    auto& tr = sq.tracks[(size_t) currentTrack];
    tr.used = true;
    NoteEvent e { q, note, juce::jlimit (1, 127, velocity), -1, notePass };
    e.tune = v.value;
    e.varType = v.type;
    tr.insert (e);
    recStart[(size_t) note] = raw;
}

void Sequencer::recordNoteOff (Sequence& sq, int note)
{
    const auto start = recStart[(size_t) note];
    if (start < 0)
        return;
    recStart[(size_t) note] = -1;
    const int64_t now = tick.load();
    auto& tr = sq.tracks[(size_t) currentTrack];
    for (auto it = tr.events.rbegin(); it != tr.events.rend(); ++it)
        if (it->note == note && it->duration < 0)
        {
            int64_t d = now - start;
            if (d <= 0) d += sq.lengthTicks(); // released after the loop wrapped
            it->duration = (int) juce::jlimit<int64_t> (1, 96 * 64, d);
            break;
        }
}

void Sequencer::handleLive (const juce::MidiMessage& m, int samplePos, Sequence& sq, bool toTrackOut, bool recordOff)
{
    const auto& tr = sq.tracks[(size_t) currentTrack];
    const int od = liveDrumOverride.load();
    const int ch = (od >= 0 ? od : tr.drum) + 1; // pads / keyboards play the current track's drum
    const bool recording = playing.load() && getRecMode() != RecMode::none && countInLeft.load() <= 0;

    if (m.isController())
    {
        const int cc = m.getControllerNumber(), val = m.getControllerValue();
        if (cc == varCcHigh) { liveVarHigh = val; return; }
        if (cc == varCcLow) { liveVar = decodeVariation (liveVarHigh, val); liveVarSet = true; return; }
        if (cc == nvCtrl.load()) { nvSlider = val / 127.0f; return; } // external NOTE VARIATION slider
    }

    if (m.isNoteOn())
    {
        const int note = m.getNoteNumber();
        // the note variation: sent with the note (16 LEVELS), or the slider for its assigned note
        const auto v = liveVarSet ? liveVar : (note == nvNote.load() ? sliderVariation() : Variation {});
        liveVarSet = false;
        if (padToInternal.load())
            noteOnOut (ch, note, m.getVelocity(), v, samplePos);
        if (toTrackOut)
            emitToTrackOut (tr, m, samplePos);
        if (recording && ! eraseHeld.load())
            recordNoteOn (sq, note, m.getVelocity(), v);
    }
    else if (m.isNoteOff())
    {
        if (padToInternal.load())
            outBuf.addEvent (juce::MidiMessage::noteOff (ch, m.getNoteNumber()), samplePos);
        if (toTrackOut)
            emitToTrackOut (tr, m, samplePos);
        if (recordOff)
            recordNoteOff (sq, m.getNoteNumber());
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        for (int c = 1; c <= 4; ++c)
            outBuf.addEvent (juce::MidiMessage::allNotesOff (c), samplePos);
    else
        outBuf.addEvent (m, samplePos);
}

void Sequencer::playTracks (Sequence& sq, int64_t t, int samplePos, bool second)
{
    const auto mode = getRecMode();
    for (int ti = 0; ti < (int) sq.tracks.size(); ++ti)
    {
        auto& tr = sq.tracks[(size_t) ti];
        // recorded mixer changes (level / pan) are applied as the sequence passes them
        if (! tr.mixEvents.empty() && tr.used && onMixEvent)
        {
            auto mi = std::lower_bound (tr.mixEvents.begin(), tr.mixEvents.end(), t,
                                        [] (const MixEvent& e, int64_t v) { return e.tick < v; });
            for (; mi != tr.mixEvents.end() && mi->tick == t; ++mi)
                if (second || mi->pass < pass || ti != currentTrack || mode == RecMode::none)
                    onMixEvent (tr.drum, mi->note, mi->param, mi->value);
        }
        if (! tr.used || ! tr.on || (! second && soloTrack >= 0 && ti != soloTrack))
            continue;
        // pitch bend, controllers, program changes, pressure: to the track's MIDI OUT
        if (! tr.midiEvents.empty() && tr.midiOut > 0)
        {
            auto mi = std::lower_bound (tr.midiEvents.begin(), tr.midiEvents.end(), t,
                                        [] (const MidiEvent& e, int64_t v) { return e.tick < v; });
            for (; mi != tr.midiEvents.end() && mi->tick == t; ++mi)
                if (second || mi->pass < pass || ti != currentTrack || mode == RecMode::none)
                    emitToTrackOut (tr, mi->toMessage (1), samplePos);
        }
        if (tr.events.empty())
            continue;
        auto it = std::lower_bound (tr.events.begin(), tr.events.end(), t,
                                    [] (const NoteEvent& e, int64_t v) { return e.tick < v; });
        for (; it != tr.events.end() && it->tick == t; ++it)
        {
            if (! second && it->pass >= pass && ti == currentTrack && mode != RecMode::none)
                continue; // just recorded in this pass: it was already heard live
            const int vel = juce::jlimit (1, 127, it->velocity * tr.veloRatio / 100);
            const int64_t off = t + juce::jmax (1, it->duration < 0 ? 24 : it->duration);
            Variation v { it->varType, it->tune };
            if (! second && nvAfter.load() && it->note == nvNote.load())
            {
                // AFTER: the slider changes the assigned note of the sequence (and overdub records it)
                v = sliderVariation();
                if (mode == RecMode::overdub && ti == currentTrack && countInLeft.load() <= 0)
                {
                    it->varType = v.type;
                    it->tune = v.value;
                }
            }
            // the note-offs of the 2nd sequence are counted on the active sequence's clock
            const int64_t offAt = second ? tick.load() + (off - t) : off;
            noteOnOut (tr.drum + 1, it->note, vel, v, samplePos);
            addOff (offAt, it->note, tr.drum + 1);
            if (tr.midiOut > 0)
            {
                // TRANS: MIDI tracks play transposed
                const int note = (transposeTrack < 0 || transposeTrack == ti) && ! second
                                     ? juce::jlimit (0, 127, it->note + transposeAmount) : it->note;
                const int ch = (tr.midiOut - 1) % 16 + 1, port = tr.midiOut > 16 ? 2 : 1;
                emit (port, juce::MidiMessage::noteOn (ch, note, (juce::uint8) vel), samplePos);
                addOff (offAt, note, ch, port);
                outActivity.fetch_or (uint64_t (1) << (tr.midiOut - 1));
            }
        }
    }
}

void Sequencer::onTick (Sequence& sq, int64_t t, int samplePos)
{
    // note offs that are due
    for (size_t i = 0; i < offs.size();)
    {
        if (offs[i].tick <= t)
        {
            emit (offs[i].port, juce::MidiMessage::noteOff (offs[i].channel, offs[i].note), samplePos);
            offs[i] = offs.back();
            offs.pop_back();
        }
        else
            ++i;
    }

    const auto mode = getRecMode();
    if (count && (mode != RecMode::none ? clickInRec : clickInPlay))
    {
        const int64_t barStart = sq.barStart (sq.barAt (t));
        if ((t - barStart) % clickRateTicks (clickRate) == 0)
            triggerClick (t == barStart, t, samplePos);
    }

    auto& cur = sq.tracks[(size_t) currentTrack];

    // REC replaces what is already on the track (like a tape recorder);
    // ERASE + pads removes those pads' notes as the sequence passes them.
    if ((mode == RecMode::rec || (mode != RecMode::none && eraseHeld.load())) && punchAllows (t))
    {
        auto first = std::lower_bound (cur.events.begin(), cur.events.end(), t,
                                       [] (const NoteEvent& e, int64_t v) { return e.tick < v; });
        auto last = first;
        while (last != cur.events.end() && last->tick == t)
            ++last;
        auto newEnd = std::remove_if (first, last, [&] (const NoteEvent& e)
        {
            if (mode == RecMode::rec && ! eraseHeld.load())
                return e.pass < pass; // keep what this pass recorded
            for (const auto& h : heldPadNote)
                if (h.load() == e.note)
                    return true;
            return false;
        });
        cur.events.erase (newEnd, last);
        if (mode == RecMode::rec && ! eraseHeld.load())
            cur.midiEvents.erase (std::remove_if (cur.midiEvents.begin(), cur.midiEvents.end(),
                                                  [&] (const MidiEvent& e) { return e.tick == t && e.pass < pass; }),
                                  cur.midiEvents.end());
        if (mode == RecMode::rec && ! eraseHeld.load())
            cur.mixEvents.erase (std::remove_if (cur.mixEvents.begin(), cur.mixEvents.end(),
                                                 [&] (const MixEvent& e) { return e.tick == t && e.pass < pass; }),
                                 cur.mixEvents.end());
    }

    // playback
    playTracks (sq, t, samplePos, false);
    if (secondSeqOn && juce::isPositiveAndBelow (secondSeq, 99) && &sequences[(size_t) secondSeq] != &sq)
        playTracks (sequences[(size_t) secondSeq], tick2, samplePos, true);

    // NOTE REPEAT: held pads retrigger on the Timing grid
    if (noteRepeat.load())
    {
        const int grid = juce::jmax (timingTicks (timingIndex), 6);
        if (t % grid == 0)
            for (int p = 0; p < 16; ++p)
            {
                const int note = heldPadNote[(size_t) p].load();
                if (note < 0)
                    continue;
                const int vel = heldPadVelocity[(size_t) p].load();
                const auto v = note == nvNote.load() ? sliderVariation() : Variation {};
                noteOnOut (cur.drum + 1, note, vel, v, samplePos);
                addOff (t + grid / 2, note, cur.drum + 1);
                if (mode != RecMode::none && countInLeft.load() <= 0 && ! eraseHeld.load() && punchAllows (t))
                {
                    cur.used = true;
                    NoteEvent e { t, note, vel, grid / 2, pass };
                    e.tune = v.value;
                    e.varType = v.type;
                    cur.insert (e);
                }
            }
    }
}

// ------------------------------------------------------------------ MIDI IN / sync
void Sequencer::handleExternal (const juce::MidiMessage& m, int samplePos, Sequence& sq)
{
    const int ch = m.getChannel();
    if (ch == 0)
    {
        if (m.isSysEx() && sysexdump::Receiver::isDump (m))
        {
            if (dumpReceive.load() && dumpReceiver.add (m))
                receivedDumps.push_back ({ dumpReceiver.kind, { dumpReceiver.index, dumpReceiver.data } });
            return;
        }
        if (m.isSysEx() && ! (midiFilter.load() && ! filterPass[5].load()))
        {
            const int thru = softThru.load();
            if (thru >= 2)
            {
                if (thru != 3) portBuf[0].addEvent (m, samplePos);
                if (thru != 2) portBuf[1].addEvent (m, samplePos);
            }
        }
        return;   // other system messages are handled by the sync code
    }
    inActivity.fetch_or (1u << (ch - 1));
    const int rc = receiveCh.load();
    if (rc >= 0 && ch != rc + 1)
        return;

    int type = -1;
    if (m.isNoteOnOrOff()) type = 0;
    else if (m.isPitchWheel()) type = 1;
    else if (m.isProgramChange()) type = 2;
    else if (m.isChannelPressure()) type = 3;
    else if (m.isAftertouch()) type = 4;
    else if (m.isController()) type = 6 + m.getControllerNumber();
    if (midiFilter.load() && type >= 0 && ! filterPass[(size_t) type].load())
        return;

    // soft thru: AS TRACK = to the current track's MIDI channel (notes go with the live notes below)
    const int thru = softThru.load();
    const auto& tr = sq.tracks[(size_t) currentTrack];
    if (thru == 1 && ! m.isNoteOnOrOff())
        emitToTrackOut (tr, m, samplePos);
    else if (thru >= 2)
    {
        if (thru != 3) { portBuf[0].addEvent (m, samplePos); outActivity.fetch_or (uint64_t (1) << (ch - 1)); }
        if (thru != 2) { portBuf[1].addEvent (m, samplePos); outActivity.fetch_or (uint64_t (1) << (ch + 15)); }
    }

    // recording: the other MIDI messages go onto the current track (like the notes)
    auto recordEvent = [&]
    {
        MidiEvent e;
        if (! MidiEvent::fromMessage (m, e) || ! playing.load() || getRecMode() == RecMode::none
            || countInLeft.load() > 0 || eraseHeld.load())
            return;
        const int64_t t = tick.load();
        if (! punchAllows (t))
            return;
        e.tick = t;
        e.pass = pass;
        auto& cur = sq.tracks[(size_t) currentTrack];
        cur.insertMidi (e);
        cur.used = sq.used = true;
    };

    if (m.isProgramChange() && progChangeToSeq.load())
    {
        // program change n selects sequence n (queued as the next one while playing)
        const int idx = juce::jlimit (0, 98, m.getProgramChangeNumber());
        if (playing.load())
            nextSeq = idx == currentSeq ? -1 : idx;
        else if (! songMode)
        {
            currentSeq = idx;
            pendingLocate.store (0);
        }
        return;
    }
    if (m.isSustainPedalOn() || m.isSustainPedalOff())
    {
        if (! sustainToDuration.load())
        {
            recordEvent();   // recorded as a controller
            return;
        }
        sustainDown = m.isSustainPedalOn();
        if (! sustainDown)
            for (int n = 0; n < 128; ++n)
                if (sustained[(size_t) n])
                {
                    sustained[(size_t) n] = false;
                    recordNoteOff (sq, n);    // the held notes end when the pedal is released
                }
        return;
    }
    // (an external NOTE VARIATION slider moves the slider and is not recorded)
    if (! m.isNoteOnOrOff() && ! (m.isController() && m.getControllerNumber() == nvCtrl.load()))
        recordEvent();
    if (m.isNoteOn())
        sustained[(size_t) m.getNoteNumber()] = false;
    const bool deferOff = m.isNoteOff() && sustainDown && sustainToDuration.load();
    if (deferOff)
        sustained[(size_t) m.getNoteNumber()] = true;
    handleLive (m, samplePos, sq, thru == 1, ! deferOff);
}

void Sequencer::emitSync (const juce::MidiMessage& m, int samplePos)
{
    const int ports = syncOutPorts.load();
    if (ports != 1) portBuf[0].addEvent (m, samplePos);
    if (ports != 0) portBuf[1].addEvent (m, samplePos);
}

juce::MidiMessage Sequencer::mmc (int command) const
{
    const juce::uint8 d[] { 0x7f, 0x7f, 0x06, (juce::uint8) command };
    return juce::MidiMessage::createSysExMessage (d, 4);
}

double Sequencer::secondsAt (int64_t t) const
{
    return (double) t * 60.0 / (juce::jmax (1.0, tempo()) * ppq);
}

static double framesPerSecond (int rateIndex)
{
    static constexpr double fps[] { 24.0, 25.0, 29.97, 30.0 };
    return fps[juce::jlimit (0, 3, rateIndex)];
}

void Sequencer::fullFrameTime (double seconds, int& h, int& m, int& s, int& f) const
{
    const double fps = framesPerSecond (frameRate.load());
    const auto whole = (int64_t) std::floor (seconds);
    h = (int) (whole / 3600) % 24;
    m = (int) (whole / 60) % 60;
    s = (int) (whole % 60);
    f = juce::jlimit (0, (int) std::ceil (fps) - 1, (int) ((seconds - (double) whole) * fps));
}

void Sequencer::sendQuarterFrame (int samplePos)
{
    // MTC: 8 quarter frames carry h:m:s:f of the frame where the cycle started
    const int p = mtcOutPiece;
    int v = 0;
    switch (p)
    {
        case 0: v = mtcOutTime[3] & 0xf; break;
        case 1: v = mtcOutTime[3] >> 4; break;
        case 2: v = mtcOutTime[2] & 0xf; break;
        case 3: v = mtcOutTime[2] >> 4; break;
        case 4: v = mtcOutTime[1] & 0xf; break;
        case 5: v = mtcOutTime[1] >> 4; break;
        case 6: v = mtcOutTime[0] & 0xf; break;
        default: v = ((mtcOutTime[0] >> 4) & 1) | (juce::jlimit (0, 3, frameRate.load()) << 1); break;
    }
    emitSync (juce::MidiMessage::quarterFrame (p, v), samplePos);
    mtcOutPiece = (p + 1) & 7;
}

void Sequencer::process (juce::MidiBuffer& midi, int n, const juce::MidiBuffer* external)
{
    clickBufLen = juce::jmin (n, clickBuf.getNumSamples());
    clickBuf.clear (0, 0, clickBufLen);
    outBuf.clear();
    portBuf[0].clear();
    portBuf[1].clear();

    const juce::SpinLock::ScopedLockType sl (lock);

    // DUMP: a few system exclusive messages per block, so the MIDI port keeps up
    for (int k = 0; k < 4 && sysexSent < sysexOut.size(); ++k, ++sysexSent)
    {
        const auto& [ports, m] = sysexOut[sysexSent];
        if (ports & 1) portBuf[0].addEvent (m, 0);
        if (ports & 2) portBuf[1].addEvent (m, 0);
    }
    if (sysexSent > 0 && sysexSent == sysexOut.size())
    {
        sysexOut.clear();
        sysexSent = 0;
    }

    Sequence* sp = &sequences[(size_t) currentSeq];
    const bool clockOut = syncOutMode.load() == syncMidiClock;
    const bool mtcOut = syncOutMode.load() == syncTimeCode;
    const bool clockIn = syncInMode.load() == syncMidiClock;
    const bool mtcIn = syncInMode.load() == syncTimeCode;

    auto switchToNext = [&] (int samplePos)
    {
        flushOffs (samplePos);
        finishHeldRecordings (*sp);
        currentSeq = nextSeq;
        nextSeq = -1;
        sp = &sequences[(size_t) currentSeq];
        ++pass;
    };
    // stopped (STOP, end of sequence / song, external stop): the sync outputs say so
    auto stopped = [&] (int samplePos)
    {
        playing.store (false);
        flushOffs (samplePos);
        if (clockOut) emitSync (juce::MidiMessage::midiStop(), samplePos);
        if (sendMmc.load()) emitSync (mmc (0x01), samplePos);
    };

    if (panicRequested.exchange (false))
    {
        for (int p = 0; p < 2; ++p)
            for (int c = 1; c <= 16; ++c)
            {
                portBuf[p].addEvent (juce::MidiMessage::allSoundOff (c), 0);
                portBuf[p].addEvent (juce::MidiMessage::allNotesOff (c), 0);
            }
        for (int c = 1; c <= 4; ++c)
            outBuf.addEvent (juce::MidiMessage::allNotesOff (c), 0);
    }

    if (const auto loc = pendingLocate.exchange (-1); loc >= 0)
    {
        sp = &sequences[(size_t) currentSeq];
        tick.store (juce::jlimit<int64_t> (0, sp->lengthTicks(), loc));
        tickFrac = 0.0;
        flushOffs (0);
    }

    if (suddenRequested.exchange (false) && nextSeq >= 0 && playing.load())
    {
        switchToNext (0);
        tick.store (0);
        tickFrac = 0.0;
        startFresh.store (true); // the first tick of the new sequence plays at once
    }

    if (stopRequested.exchange (false))
    {
        const bool was = playing.load();
        playing.store (false);
        flushOffs (0);
        finishHeldRecordings (*sp);
        ++pass;
        if (tick.load() >= sp->lengthTicks())
            tick.store (0);
        if (was)
        {
            if (clockOut) emitSync (juce::MidiMessage::midiStop(), 0);
            if (sendMmc.load()) emitSync (mmc (0x01), 0);
        }
    }

    // time code in: no quarter frames for a while = the master has stopped
    if (mtcIn && playing.load() && lastMtcAt >= 0 && samplesDone - lastMtcAt > (int64_t) (rate * 0.25))
    {
        stopped (0);
        lastMtcAt = -1;
    }

    const double ticksPerSample = tempo() / 60.0 * ppq / rate;
    const double qfSamples = rate / (framesPerSecond (frameRate.load()) * 4.0);
    int64_t t = tick.load();
    auto liveIt = midi.cbegin();
    const auto liveEnd = midi.cend();
    juce::MidiBuffer noExternal;
    const auto& ext = external != nullptr ? *external : noExternal;
    auto extIt = ext.cbegin();
    const auto extEnd = ext.cend();

    // one tick forward; false = the transport stopped
    auto advance = [&] (int i) -> bool
    {
        ++t;
        if (t >= sp->lengthTicks())
        {
            if (songMode && getRecMode() == RecMode::none)
            {
                flushOffs (i);
                if (advanceSong())
                {
                    sp = &sequences[(size_t) currentSeq];
                    ++pass;
                    t = 0;
                }
                else
                {
                    stopped (i); // the song has ended
                    t = 0;
                    tick.store (t);
                    return false;
                }
            }
            else if (nextSeq >= 0 && getRecMode() == RecMode::none)
            {
                switchToNext (i); // NEXT SEQ: the next sequence starts where this one ends
                t = 0;
            }
            else if (sp->loop)
            {
                t = 0;
                ++pass;
                if (getRecMode() == RecMode::rec)
                    setRecMode (RecMode::overdub); // after the first pass REC becomes OVERDUB
            }
            else if (getRecMode() != RecMode::none)
            {
                ++sp->bars; // recording past the end adds bars
            }
            else
            {
                stopped (i);
                t = 0;
                tick.store (t);
                return false;
            }
        }
        tick.store (t);
        if (secondSeqOn && ++tick2 >= sequences[(size_t) juce::jlimit (0, 98, secondSeq)].lengthTicks())
            tick2 = 0;      // the 2nd sequence loops on its own length
        onTick (*sp, t, i);
        if (clockOut && t % (ppq / 24) == 0)
            emitSync (juce::MidiMessage::midiClock(), i);
        return true;
    };

    // an external START / CONTINUE / time code: play from `from`
    auto externalStart = [&] (int64_t from)
    {
        flushOffs (0);
        t = juce::jlimit<int64_t> (0, sp->lengthTicks(), from);
        tick.store (t);
        tickFrac = 0.0;
        recMode.store (slaveRecMode.exchange (0));
        if (getRecMode() != RecMode::none)
            sp->used = true;
        countInLeft.store (0);
        startFresh.store (true);
        playing.store (true);
    };

    auto locateTo = [&] (int64_t to)
    {
        flushOffs (0);
        t = juce::jlimit<int64_t> (0, sp->lengthTicks(), to);
        tick.store (t);
        tickFrac = 0.0;
    };

    auto ticksFromTime = [&] (double seconds)
    {
        return (int64_t) std::llround (seconds * juce::jmax (1.0, tempo()) / 60.0 * ppq);
    };

    // clock, start / stop, song position, time code and MMC from MIDI IN; true = handled
    auto handleSync = [&] (const juce::MidiMessage& m, int i) -> bool
    {
        if (m.isMidiClock())
        {
            if (clockIn && playing.load())
            {
                if (clockStartPending)
                {
                    clockStartPending = false;     // the first clock is the starting position
                    // Shift early: the sequence runs this many milliseconds ahead of the master
                    // (at the sequence's tempo), so the sounds come out in time with it
                    const auto lead = ticksFromTime (shiftEarlyMs.load() / 1000.0);
                    for (int64_t k = 0; k < lead; ++k)
                        if (! advance (i))
                            break;
                }
                else
                    for (int k = 0; k < ppq / 24; ++k)
                        if (! advance (i))
                            break;
            }
            return true;
        }
        if (m.isMidiStart() || m.isMidiContinue())
        {
            if (clockIn)
            {
                externalStart (m.isMidiStart() ? 0 : t);
                clockStartPending = true;
            }
            return true;
        }
        if (m.isMidiStop())
        {
            if (clockIn && playing.load())
                stopped (i);
            return true;
        }
        if (m.isSongPositionPointer())
        {
            if (clockIn && ! playing.load())
                locateTo ((int64_t) m.getSongPositionPointerMidiBeat() * (ppq / 4));
            return true;
        }
        if (m.isQuarterFrame())
        {
            if (mtcIn)
            {
                const int piece = m.getQuarterFrameSequenceNumber();
                mtcInPieces[piece] = m.getQuarterFrameValue();
                mtcInMask |= 1 << piece;
                lastMtcAt = samplesDone + i;
                if (piece == 7 && mtcInMask == 0xff)
                {
                    mtcInMask = 0;
                    const int f = mtcInPieces[0] | (mtcInPieces[1] << 4);
                    const int s = mtcInPieces[2] | (mtcInPieces[3] << 4);
                    const int mi = mtcInPieces[4] | (mtcInPieces[5] << 4);
                    const int h = mtcInPieces[6] | ((mtcInPieces[7] & 1) << 4);
                    const double fps = framesPerSecond ((mtcInPieces[7] >> 1) & 3);
                    // the cycle took two frames to arrive
                    const auto target = ticksFromTime (h * 3600.0 + mi * 60.0 + s + (f + 2) / fps);
                    if (! playing.load())
                        externalStart (target);
                    else if (std::abs (target - t) > ppq / 4)
                        locateTo (target);      // chase: follow the master when it jumps
                }
            }
            return true;
        }
        if (m.isFullFrame())
        {
            if (mtcIn && ! playing.load())
            {
                int h = 0, mi = 0, s = 0, f = 0;
                juce::MidiMessage::SmpteTimecodeType type {};
                m.getFullFrameParameters (h, mi, s, f, type);
                locateTo (ticksFromTime (h * 3600.0 + mi * 60.0 + s + f / framesPerSecond ((int) type)));
            }
            return true;
        }
        if (m.isSysEx() && m.getSysExDataSize() >= 4)
        {
            const auto* d = m.getSysExData();
            if (d[0] == 0x7f && d[2] == 0x06)   // MMC
            {
                if (receiveMmc.load())
                {
                    switch (d[3])
                    {
                        case 0x01: if (playing.load()) stopped (i); break;
                        case 0x02: case 0x03: if (! playing.load()) externalStart (t); break;
                        case 0x05: if (! playing.load()) locateTo (0); break;
                        case 0x44:
                            if (m.getSysExDataSize() >= 10 && ! playing.load())
                                locateTo (ticksFromTime ((d[6] & 0x1f) * 3600.0 + d[7] * 60.0 + d[8]
                                                         + d[9] / framesPerSecond ((d[6] >> 5) & 3)));
                            break;
                        default: break;
                    }
                }
                return true;
            }
        }
        return false;
    };

    for (int i = 0; i < n; ++i)
    {
        while (liveIt != liveEnd && (*liveIt).samplePosition <= i)
        {
            handleLive ((*liveIt).getMessage(), i, *sp);
            ++liveIt;
        }
        while (extIt != extEnd && (*extIt).samplePosition <= i)
        {
            const auto m = (*extIt).getMessage();
            if (! handleSync (m, i))
                handleExternal (m, i, *sp);
            ++extIt;
        }

        if (playing.load (std::memory_order_relaxed))
        {
            if (startFresh.exchange (false))
            {
                ++pass;
                tickFrac = 0.0;
                tick2 = t % juce::jmax<int64_t> (1, sequences[(size_t) juce::jlimit (0, 98, secondSeq)].lengthTicks());
                if (countInLeft.load() > 0)
                    triggerClick (true, t, i);
                else
                {
                    // the sync outputs start with the sequence
                    if (clockOut)
                    {
                        if (t == 0)
                            emitSync (juce::MidiMessage::midiStart(), i);
                        else
                        {
                            emitSync (juce::MidiMessage::songPositionPointer ((int) (t / (ppq / 4))), i);
                            emitSync (juce::MidiMessage::midiContinue(), i);
                        }
                    }
                    if (sendMmc.load())
                    {
                        if (t != 0)
                        {
                            int h = 0, mi = 0, s = 0, f = 0;
                            fullFrameTime (secondsAt (t), h, mi, s, f);
                            const juce::uint8 d[] { 0x7f, 0x7f, 0x06, 0x44, 0x06, 0x01,
                                                    (juce::uint8) (h | (juce::jlimit (0, 3, frameRate.load()) << 5)),
                                                    (juce::uint8) mi, (juce::uint8) s, (juce::uint8) f, 0 };
                            emitSync (juce::MidiMessage::createSysExMessage (d, 11), i);
                        }
                        emitSync (mmc (t == 0 ? 0x02 : 0x03), i);
                    }
                    if (mtcOut)
                    {
                        int h = 0, mi = 0, s = 0, f = 0;
                        fullFrameTime (secondsAt (t), h, mi, s, f);
                        emitSync (juce::MidiMessage::fullFrame (h, mi, s, f, (juce::MidiMessage::SmpteTimecodeType) juce::jlimit (0, 3, frameRate.load())), i);
                        mtcOutPiece = 0;
                        mtcOutAcc = qfSamples;     // the first quarter frame now
                    }
                    onTick (*sp, t, i);
                    if (clockOut && t % (ppq / 24) == 0)
                        emitSync (juce::MidiMessage::midiClock(), i);
                }
            }

            if (mtcOut && countInLeft.load() <= 0)
            {
                mtcOutAcc += 1.0;
                if (mtcOutAcc >= qfSamples)
                {
                    mtcOutAcc -= qfSamples;
                    if (mtcOutPiece == 0)
                        fullFrameTime (secondsAt (t), mtcOutTime[0], mtcOutTime[1], mtcOutTime[2], mtcOutTime[3]);
                    sendQuarterFrame (i);
                }
            }

            // MIDI clock in: the clocks move the position, not the tempo
            if (! clockIn)
            {
                tickFrac += ticksPerSample;
                while (tickFrac >= 1.0)
                {
                    tickFrac -= 1.0;

                    if (int left = countInLeft.load(); left > 0)
                    {
                        // one bar count-in: clicks only, the position does not move
                        --left;
                        countInLeft.store (left);
                        const int done = countInLength() - left;
                        if (left > 0 && done % clickRateTicks (clickRate) == 0)
                            triggerClick (false, t, i);
                        if (left == 0)
                            onTick (*sp, t, i);
                        continue;
                    }

                    if (! advance (i))
                        break;
                }
            }
        }

        if (clickPos >= 0 && i < clickBufLen)
        {
            const float env = std::exp (-clickPos / (float) (rate * 0.008));
            clickBuf.setSample (0, i, std::sin (juce::MathConstants<float>::twoPi * clickFreq * clickPos / (float) rate) * env * 0.5f * clickGain);
            if (++clickPos > rate * 0.05)
                clickPos = -1;
        }
    }

    for (; liveIt != liveEnd; ++liveIt)
        handleLive ((*liveIt).getMessage(), juce::jmax (0, n - 1), *sp);
    for (; extIt != extEnd; ++extIt)
        if (! handleSync ((*extIt).getMessage(), juce::jmax (0, n - 1)))
            handleExternal ((*extIt).getMessage(), juce::jmax (0, n - 1), *sp);

    samplesDone += n;
    tick.store (t);
    midi.swapWith (outBuf);
}

const juce::StringArray Sequencer::clickRateNames { "1/4", "1/4(3)", "1/8", "1/8(3)", "1/16", "1/16(3)", "1/32", "1/32(3)" };

int Sequencer::clickRateTicks (int index)
{
    static const int ticks[] { 96, 64, 48, 32, 24, 16, 12, 8 };
    return ticks[juce::jlimit (0, 7, index)];
}

int Sequencer::countInLength() const
{
    // one bar: the bar where playing starts
    const auto& sq = sequences[(size_t) currentSeq];
    return sq.barTicks (sq.barAt (tick.load()));
}

void Sequencer::triggerClick (bool accent, int64_t t, int samplePos)
{
    const float vol = (float) juce::jlimit (0, 100, clickVolume.load()) / 100.0f;
    const int src = clickSource.load();
    if (src <= 0)
    {
        clickPos = 0;
        clickFreq = accent ? 1500.0f : 1000.0f;
        clickGain = vol;
        return;
    }
    // DRUM1..4: the click plays the accent / normal pad's note on that drum
    const int note = juce::jlimit (0, 127, (accent ? clickAccentNote : clickNormalNote).load());
    const int velo = juce::jlimit (1, 127, juce::roundToInt ((float) (accent ? clickAccentVelo : clickNormalVelo).load() * vol));
    const int channel = juce::jlimit (1, 4, src);
    emit (0, juce::MidiMessage::noteOn (channel, note, (juce::uint8) velo), samplePos);
    addOff (t + 12, note, channel, 0);
}

void Sequencer::addClick (juce::AudioBuffer<float>& out)
{
    const int n = juce::jmin (clickBufLen, out.getNumSamples());
    for (int c = 0; c < out.getNumChannels(); ++c)
        out.addFrom (c, 0, clickBuf, 0, 0, n);
}

} // namespace rks
