#include "Sequencer.h"

#include <cmath>

namespace rks
{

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
            for (int t = 0; t < 64; ++t)
            {
                const auto& src = sq.tracks[(size_t) t];
                if (! src.used && src.events.empty())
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
            }
            offset += len;
        }
    }
    for (auto& t : out.tracks)
        std::stable_sort (t.events.begin(), t.events.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.tick < b.tick; });
    const int tpb = out.ticksPerBar();
    out.bars = juce::jlimit (1, 999, (int) ((offset + tpb - 1) / tpb));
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
    const bool counting = mode != RecMode::none && count && countIn;
    countInLeft.store (counting ? seq().ticksPerBar() : 0);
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
    const int tpb = seq().ticksPerBar();
    const int beatTicks = ppq * 4 / juce::jmax (1, seq().tsigDen);
    const int64_t t = tick.load();
    const int64_t bar = t / tpb, inBar = t % tpb;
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

void Sequencer::handleLive (const juce::MidiMessage& m, int samplePos, Sequence& sq)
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
        emitToTrackOut (tr, m, samplePos);
        if (recording && ! eraseHeld.load())
            recordNoteOn (sq, note, m.getVelocity(), v);
    }
    else if (m.isNoteOff())
    {
        if (padToInternal.load())
            outBuf.addEvent (juce::MidiMessage::noteOff (ch, m.getNoteNumber()), samplePos);
        emitToTrackOut (tr, m, samplePos);
        recordNoteOff (sq, m.getNoteNumber());
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        for (int c = 1; c <= 4; ++c)
            outBuf.addEvent (juce::MidiMessage::allNotesOff (c), samplePos);
    else
        outBuf.addEvent (m, samplePos);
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

    const int beatTicks = ppq * 4 / juce::jmax (1, sq.tsigDen);
    if (count && t % beatTicks == 0)
    {
        clickPos = 0;
        clickFreq = (t % sq.ticksPerBar() == 0) ? 1500.0f : 1000.0f;
    }

    const auto mode = getRecMode();
    auto& cur = sq.tracks[(size_t) currentTrack];

    // REC replaces what is already on the track (like a tape recorder);
    // ERASE + pads removes those pads' notes as the sequence passes them.
    if (mode == RecMode::rec || (mode != RecMode::none && eraseHeld.load()))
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
    }

    // playback
    for (int ti = 0; ti < (int) sq.tracks.size(); ++ti)
    {
        auto& tr = sq.tracks[(size_t) ti];
        if (! tr.used || ! tr.on || tr.events.empty() || (soloTrack >= 0 && ti != soloTrack))
            continue;
        auto it = std::lower_bound (tr.events.begin(), tr.events.end(), t,
                                    [] (const NoteEvent& e, int64_t v) { return e.tick < v; });
        for (; it != tr.events.end() && it->tick == t; ++it)
        {
            if (it->pass >= pass && ti == currentTrack && mode != RecMode::none)
                continue; // just recorded in this pass: it was already heard live
            const int vel = juce::jlimit (1, 127, it->velocity * tr.veloRatio / 100);
            const int64_t off = t + juce::jmax (1, it->duration < 0 ? 24 : it->duration);
            Variation v { it->varType, it->tune };
            if (nvAfter.load() && it->note == nvNote.load())
            {
                // AFTER: the slider changes the assigned note of the sequence (and overdub records it)
                v = sliderVariation();
                if (mode == RecMode::overdub && ti == currentTrack && countInLeft.load() <= 0)
                {
                    it->varType = v.type;
                    it->tune = v.value;
                }
            }
            noteOnOut (tr.drum + 1, it->note, vel, v, samplePos);
            addOff (off, it->note, tr.drum + 1);
            if (tr.midiOut > 0)
            {
                const int ch = (tr.midiOut - 1) % 16 + 1, port = tr.midiOut > 16 ? 2 : 1;
                emit (port, juce::MidiMessage::noteOn (ch, it->note, (juce::uint8) vel), samplePos);
                addOff (off, it->note, ch, port);
            }
        }
    }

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
                if (mode != RecMode::none && countInLeft.load() <= 0 && ! eraseHeld.load())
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

void Sequencer::process (juce::MidiBuffer& midi, int n)
{
    clickBufLen = juce::jmin (n, clickBuf.getNumSamples());
    clickBuf.clear (0, 0, clickBufLen);
    outBuf.clear();
    portBuf[0].clear();
    portBuf[1].clear();

    const juce::SpinLock::ScopedLockType sl (lock);
    Sequence* sp = &sequences[(size_t) currentSeq];
    auto switchToNext = [&] (int samplePos)
    {
        flushOffs (samplePos);
        finishHeldRecordings (*sp);
        currentSeq = nextSeq;
        nextSeq = -1;
        sp = &sequences[(size_t) currentSeq];
        ++pass;
    };

    if (const auto loc = pendingLocate.exchange (-1); loc >= 0)
    {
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
        playing.store (false);
        flushOffs (0);
        finishHeldRecordings (*sp);
        ++pass;
        if (tick.load() >= sp->lengthTicks())
            tick.store (0);
    }

    const double ticksPerSample = tempo() / 60.0 * ppq / rate;
    int64_t t = tick.load();
    auto liveIt = midi.cbegin();
    const auto liveEnd = midi.cend();

    for (int i = 0; i < n; ++i)
    {
        while (liveIt != liveEnd && (*liveIt).samplePosition <= i)
        {
            handleLive ((*liveIt).getMessage(), i, *sp);
            ++liveIt;
        }

        if (playing.load (std::memory_order_relaxed))
        {
            if (startFresh.exchange (false))
            {
                ++pass;
                tickFrac = 0.0;
                if (countInLeft.load() > 0)
                {
                    clickPos = 0;
                    clickFreq = 1500.0f;
                }
                else
                    onTick (*sp, t, i);
            }

            tickFrac += ticksPerSample;
            while (tickFrac >= 1.0)
            {
                tickFrac -= 1.0;

                if (int left = countInLeft.load(); left > 0)
                {
                    // one bar count-in: clicks only, the position does not move
                    --left;
                    countInLeft.store (left);
                    const int beatTicks = ppq * 4 / juce::jmax (1, sp->tsigDen);
                    const int done = sp->ticksPerBar() - left;
                    if (left > 0 && done % beatTicks == 0)
                    {
                        clickPos = 0;
                        clickFreq = 1000.0f;
                    }
                    if (left == 0)
                        onTick (*sp, t, i);
                    continue;
                }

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
                            playing.store (false); // the song has ended
                            t = 0;
                            tick.store (t);
                            break;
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
                        playing.store (false);
                        flushOffs (i);
                        t = 0;
                        break;
                    }
                }
                tick.store (t);
                onTick (*sp, t, i);
            }
        }

        if (clickPos >= 0 && i < clickBufLen)
        {
            const float env = std::exp (-clickPos / (float) (rate * 0.008));
            clickBuf.setSample (0, i, std::sin (juce::MathConstants<float>::twoPi * clickFreq * clickPos / (float) rate) * env * 0.5f);
            if (++clickPos > rate * 0.05)
                clickPos = -1;
        }
    }

    for (; liveIt != liveEnd; ++liveIt)
        handleLive ((*liveIt).getMessage(), juce::jmax (0, n - 1), *sp);

    tick.store (t);
    midi.swapWith (outBuf);
}

void Sequencer::addClick (juce::AudioBuffer<float>& out)
{
    const int n = juce::jmin (clickBufLen, out.getNumSamples());
    for (int c = 0; c < out.getNumChannels(); ++c)
        out.addFrom (c, 0, clickBuf, 0, 0, n);
}

} // namespace rks
