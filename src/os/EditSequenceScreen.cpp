#include "EditSequenceScreen.h"
#include "Machine.h"

namespace rks
{

namespace
{
juce::String two (int v) { return juce::String (v).paddedLeft ('0', 2); }
juce::String barPos (int bar) { return juce::String (bar + 1).paddedLeft ('0', 3) + ".01.00"; }
const char* const editNames[] = { "COPY", "DURATION", "VELOCITY", "TRANSPOSE" };
const char* const modeNames[] = { "ADD VALUE", "SUB VALUE", "MULT VAL%", "SET TO VAL" };

void sortEvents (Track& t)
{
    std::stable_sort (t.events.begin(), t.events.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.tick < b.tick; });
}
} // namespace

EditSequenceScreen::EditSequenceScreen (Machine& m) : FieldScreen (m)
{
    auto& q = machine.sequencer;
    srcSeq = dstSeq = barsFrom = barsTo = moveSeq = q.currentSeq;
    srcTrack = dstTrack = q.currentTrack;
    toBar = machine.seq().bars;
    lastBar = 1;
    rebuild();
}

juce::String EditSequenceScreen::noteText (int note)
{
    return note < 0 ? juce::String ("ALL") : machine.noteLabel (note);
}

bool EditSequenceScreen::capturesPads() const
{
    return page == Page::events && focus == notesField;
}

void EditSequenceScreen::onPad (int, int note, int)
{
    if (capturesPads())
    {
        noteFilter = note;
        machine.requestRedraw();
    }
}

void EditSequenceScreen::rebuild()
{
    fields.clear();
    notesField = -1;
    auto& M = machine;
    auto seqWheel = [] (int& v) { return [&v] (int d) { v = juce::jlimit (0, 98, v + d); }; };
    auto trackWheel = [] (int& v) { return [&v] (int d) { v = juce::jlimit (0, 63, v + d); }; };
    auto num = [] (int& v, int lo, int hi) { return [&v, lo, hi] (int d) { v = juce::jlimit (lo, hi, v + d); }; };

    if (page == Page::events)
    {
        fields.push_back ({ "Edit:", 1, 0, 9, [this] { return juce::String (editNames[(int) edit]); },
                            [this] (int d) { edit = (EventEdit) juce::jlimit (0, 3, (int) edit + d); rebuild(); }, {} });
        fields.push_back ({ "Time:", 1, 10, 0, {}, {}, {}, false });
        fields.push_back ({ "", 1, 20, 9, [this] { return barPos (fromBar); },
                            [this, &M] (int d) { fromBar = juce::jlimit (0, 998, fromBar + d); toBar = juce::jmax (toBar, fromBar + 1); }, {} });
        fields.push_back ({ "-", 55, 20, 9, [this] { return barPos (toBar); },
                            [this] (int d) { toBar = juce::jlimit (fromBar + 1, 999, toBar + d); }, {} });
        fields.push_back ({ "Notes:", 1, 30, 0, {}, {}, {}, false });
        notesField = (int) fields.size();
        fields.push_back ({ "", 1, 40, 7, [this] { return noteText (noteFilter); },
                            [this] (int d) {
                                int v = noteFilter < 0 ? firstDrumNote - 1 : noteFilter;
                                v = juce::jlimit (firstDrumNote - 1, firstDrumNote + numDrumNotes - 1, v + d);
                                noteFilter = v < firstDrumNote ? -1 : v;
                            }, {} });

        const int rx = 124;
        if (edit == EventEdit::copy)
        {
            fields.push_back ({ "From sq:", rx, 0, 2, [this] { return two (srcSeq + 1); }, seqWheel (srcSeq), {} });
            fields.push_back ({ "Tr:", rx + 72, 0, 2, [this] { return two (srcTrack + 1); }, trackWheel (srcTrack), {} });
            fields.push_back ({ "To   sq:", rx, 10, 2, [this] { return two (dstSeq + 1); }, seqWheel (dstSeq), {} });
            fields.push_back ({ "Tr:", rx + 72, 10, 2, [this] { return two (dstTrack + 1); }, trackWheel (dstTrack), {} });
            fields.push_back ({ "Mode:", rx, 20, 7, [this] { return juce::String (merge ? "MERGE" : "REPLACE"); },
                                [this] (int d) { merge = d > 0; }, {} });
            fields.push_back ({ "Start:", rx, 30, 9, [this] { return barPos (startBar); }, num (startBar, 0, 998), {} });
            fields.push_back ({ "Copies:", rx, 40, 3, [this] { return juce::String (copies).paddedLeft (' ', 3); },
                                num (copies, 1, 999), [this] (int v) { copies = juce::jlimit (1, 999, v); } });
        }
        else if (edit == EventEdit::transpose)
        {
            fields.push_back ({ "Edit sq:", rx, 0, 2, [this] { return two (srcSeq + 1); }, seqWheel (srcSeq), {} });
            fields.push_back ({ "Tr:", rx + 72, 0, 2, [this] { return two (srcTrack + 1); }, trackWheel (srcTrack), {} });
            fields.push_back ({ "Amount:", rx, 20, 3, [this] { return juce::String (transpose).paddedLeft (' ', 3); }, num (transpose, -24, 24), {} });
            fields.push_back ({ "(Except drum track)", rx, 40, 0, {}, {}, {}, false });
        }
        else
        {
            fields.push_back ({ "Edit sq:", rx, 0, 2, [this] { return two (srcSeq + 1); }, seqWheel (srcSeq), {} });
            fields.push_back ({ "Tr:", rx + 72, 0, 2, [this] { return two (srcTrack + 1); }, trackWheel (srcTrack), {} });
            fields.push_back ({ "Mode:", rx, 20, 10, [this] { return juce::String (modeNames[valueMode]); }, num (valueMode, 0, 3), {} });
            fields.push_back ({ "Value:", rx, 30, 3, [this] { return juce::String (value).paddedLeft (' ', 3); },
                                num (value, 1, edit == EventEdit::duration ? 9999 : 200),
                                [this] (int v) { value = juce::jlimit (1, 9999, v); } });
        }
    }
    else if (page == Page::bars)
    {
        fields.push_back ({ "From Sq:", 1, 0, 2, [this] { return two (barsFrom + 1); }, seqWheel (barsFrom), {} });
        fields.push_back ({ "To Sq:", 130, 0, 2, [this] { return two (barsTo + 1); }, seqWheel (barsTo), {} });
        fields.push_back ({ "First bar:", 1, 20, 3, [this] { return juce::String (firstBar).paddedLeft (' ', 3); },
                            [this] (int d) { firstBar = juce::jlimit (1, 999, firstBar + d); lastBar = juce::jmax (lastBar, firstBar); },
                            [this] (int v) { firstBar = juce::jlimit (1, 999, v); lastBar = juce::jmax (lastBar, firstBar); } });
        fields.push_back ({ "After bar:", 130, 20, 3, [this] { return juce::String (afterBar).paddedLeft (' ', 3); },
                            num (afterBar, 0, 999), [this] (int v) { afterBar = juce::jlimit (0, 999, v); } });
        fields.push_back ({ "Last bar: ", 1, 30, 3, [this] { return juce::String (lastBar).paddedLeft (' ', 3); },
                            [this] (int d) { lastBar = juce::jlimit (firstBar, 999, lastBar + d); },
                            [this] (int v) { lastBar = juce::jlimit (firstBar, 999, v); } });
        fields.push_back ({ "Copies:   ", 130, 30, 3, [this] { return juce::String (barCopies).paddedLeft (' ', 3); },
                            num (barCopies, 1, 999), [this] (int v) { barCopies = juce::jlimit (1, 999, v); } });
    }
    else if (page == Page::trMove)
    {
        fields.push_back ({ "Sq:", 1, 0, 16, [this, &M] {
                                const auto& s = M.sequencer.sequences[(size_t) moveSeq];
                                return two (moveSeq + 1) + "-" + (s.used ? s.name : juce::String ("(Unused)")); },
                            [this] (int d) { if (movingTrack < 0) moveSeq = juce::jlimit (0, 98, moveSeq + d); }, {} });
        fields.push_back ({ "Tr:", 124, 20, 16, [this, &M] {
                                const auto& t = M.sequencer.sequences[(size_t) moveSeq].tracks[(size_t) moveCursor];
                                return two (moveCursor + 1) + "-" + (t.used ? t.name : juce::String ("(Unused)")); },
                            num (moveCursor, 0, 63), {} });
        focus = 1;
    }
    else // user defaults
    {
        auto& d = M.sequencer.userDefaults;
        fields.push_back ({ "Main screen user defaults", 1, 0, 0, {}, {}, {}, false });
        fields.push_back ({ juce::String::charToString ((juce::juce_wchar) 0x2669) + ":", 4, 10, 5,
                            [&d] { return juce::String (d.tempo, 1).paddedLeft (' ', 5); },
                            [&d] (int v) { d.tempo = juce::jlimit (30.0, 300.0, d.tempo + v * 0.1); },
                            [&d] (int v) { d.tempo = juce::jlimit (30.0, 300.0, v / 10.0); } });
        fields.push_back ({ "Tsig:", 150, 10, 5,
                            [&d] { return juce::String (d.tsigNum).paddedLeft (' ', 2) + "/" + juce::String (d.tsigDen).paddedLeft (' ', 2); },
                            [&d] (int v) { d.tsigNum = juce::jlimit (1, 32, d.tsigNum + v); }, {} });
        fields.push_back ({ "Loop:", 4, 20, 3, [&d] { return juce::String (d.loop ? " ON" : "OFF"); },
                            [&d] (int v) { d.loop = v > 0; }, {} });
        fields.push_back ({ "Bars:", 150, 20, 3, [&d] { return juce::String (d.bars).paddedLeft (' ', 3); },
                            [&d] (int v) { d.bars = juce::jlimit (1, 999, d.bars + v); },
                            [&d] (int v) { d.bars = juce::jlimit (1, 999, v); } });
        auto& t = d.tracks[0];
        fields.push_back ({ "Pgm:", 4, 30, 3, [&t] { return t.programChange == 0 ? juce::String ("OFF") : juce::String (t.programChange).paddedLeft (' ', 3); },
                            [&t] (int v) { t.programChange = juce::jlimit (0, 128, t.programChange + v); }, {} });
        fields.push_back ({ "S:", 4, 40, 5, [&t] { return "DRUM" + juce::String (t.drum + 1); },
                            [&t] (int v) { t.drum = juce::jlimit (0, 3, t.drum + v); }, {} });
        fields.push_back ({ ":", 46, 40, 3, [&t] {
                                const int c = t.midiOut;
                                return c == 0 ? juce::String ("OFF") : juce::String ((c - 1) % 16 + 1).paddedLeft (' ', 2) + (c > 16 ? "B" : "A"); },
                            [&t] (int v) { t.midiOut = juce::jlimit (0, 32, t.midiOut + v); }, {} });
        fields.push_back ({ "Velo%:", 150, 40, 3, [&t] { return juce::String (t.veloRatio).paddedLeft (' ', 3); },
                            [&t] (int v) { t.veloRatio = juce::jlimit (1, 200, t.veloRatio + v); }, {} });
        focus = 1;
    }

    focus = juce::jlimit (0, (int) fields.size() - 1, focus);
    while (focus < (int) fields.size() - 1 && ! fields[(size_t) focus].selectable)
        ++focus;
}

void EditSequenceScreen::onWheel (int steps)
{
    FieldScreen::onWheel (steps);
    if (page == Page::user)
        machine.sequencer.applyUserDefaults(); // unused sequences start with these settings
}

void EditSequenceScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    auto& M = machine;
    if (page == Page::events || page == Page::bars)
        lcd.vline (121, 0, 49);
    if (page == Page::bars)
    {
        lcd.text (1, 10, "COPY");
    }
    if (page == Page::trMove)
    {
        lcd.hline (0, 247, 9);
        const auto& s = M.sequencer.sequences[(size_t) moveSeq];
        auto name = [&s] (int t) { const auto& tr = s.tracks[(size_t) t]; return "Tr:" + two (t + 1) + "-" + (tr.used ? tr.name : juce::String ("(Unused)")); };
        if (movingTrack < 0)
        {
            lcd.text (1, 20, "Select track");
            lcd.text (1, 30, "to move.");
        }
        else
            lcd.text (1, 20, name (movingTrack).substring (0, 20), true);
        if (moveCursor > 0) lcd.text (124, 10, name (moveCursor - 1));
        if (moveCursor < 63) lcd.text (124, 30, name (moveCursor + 1));
    }

    lcd.fillRect (0, 50, 248, 10, false);
    if (page == Page::trMove && movingTrack >= 0)
        drawSoftKeys (lcd, { "", "", "", "CANCEL", "", "INSERT" });
    else
        drawSoftKeys (lcd, { "EVENTS", "BARS", "TrMOVE", "", "USER", page == Page::trMove ? "SELECT" : (page == Page::user ? "" : "DO IT") });

    // the active page's key is shown framed
    const int active = page == Page::events ? 0 : page == Page::bars ? 1 : page == Page::trMove ? 2 : 4;
    if (! (page == Page::trMove && movingTrack >= 0))
    {
        const int x0 = active * 41 + 1;
        const juce::String names[] = { "EVENTS", "BARS", "TrMOVE", "", "USER" };
        lcd.fillRect (x0, 50, 40, 10, false);
        lcd.rect (x0, 50, 40, 10);
        lcd.text (x0 + (40 - names[active].length() * LcdScreen::charW) / 2, 50, names[active]);
    }
}

void EditSequenceScreen::onFunction (int f)
{
    auto& M = machine;
    if (page == Page::trMove && movingTrack >= 0)
    {
        if (f == 4) movingTrack = -1;
        else if (f == 6)
        {
            // INSERT: the selected track goes to the cursor position, the others move up/down
            auto& tracks = M.sequencer.sequences[(size_t) moveSeq].tracks;
            if (moveSeq == M.sequencer.currentSeq) M.takeUndoSnapshot();
            if (movingTrack < moveCursor)
                std::rotate (tracks.begin() + movingTrack, tracks.begin() + movingTrack + 1, tracks.begin() + moveCursor + 1);
            else if (movingTrack > moveCursor)
                std::rotate (tracks.begin() + moveCursor, tracks.begin() + movingTrack, tracks.begin() + movingTrack + 1);
            movingTrack = -1;
        }
        M.requestRedraw();
        return;
    }

    switch (f)
    {
        case 1: page = Page::events; focus = 0; rebuild(); break;
        case 2: page = Page::bars; focus = 0; rebuild(); break;
        case 3: page = Page::trMove; rebuild(); break;
        case 5: page = Page::user; rebuild(); break;
        case 6:
            if (page == Page::events) doEvents();
            else if (page == Page::bars) doBars();
            else if (page == Page::trMove) movingTrack = moveCursor;
            break;
        default: break;
    }
    M.requestRedraw();
}

namespace
{
// the other events of a track (MIDI, mixer changes) follow the notes when they are copied / moved
template <typename E>
void sortByTick (std::vector<E>& v)
{
    std::stable_sort (v.begin(), v.end(), [] (const E& a, const E& b) { return a.tick < b.tick; });
}

template <typename E>
std::vector<E> pickRange (const std::vector<E>& v, int64_t from, int64_t to)
{
    std::vector<E> r;
    for (const auto& e : v)
        if (e.tick >= from && e.tick < to) r.push_back (e);
    return r;
}

template <typename E>
void placeCopies (std::vector<E>& dst, const std::vector<E>& picked, int64_t from, int64_t start, int64_t len, int copies)
{
    for (int c = 0; c < copies; ++c)
        for (auto e : picked)
        {
            e.tick = e.tick - from + start + c * len;
            e.pass = -1;
            dst.push_back (e);
        }
    sortByTick (dst);
}

template <typename E>
void eraseRange (std::vector<E>& v, int64_t from, int64_t to)
{
    v.erase (std::remove_if (v.begin(), v.end(), [&] (const E& e) { return e.tick >= from && e.tick < to; }), v.end());
}

template <typename E>
void shiftFrom (std::vector<E>& v, int64_t at, int64_t by)
{
    for (auto& e : v)
        if (e.tick >= at) e.tick += by;
}
} // namespace

void EditSequenceScreen::doEvents()
{
    auto& M = machine;
    auto& seqs = M.sequencer.sequences;
    auto& src = seqs[(size_t) srcSeq];
    const int64_t from = src.barStart (fromBar), to = src.barStart (toBar);
    auto inRange = [&] (const NoteEvent& e) { return e.tick >= from && e.tick < to && (noteFilter < 0 || e.note == noteFilter); };

    if (srcSeq == M.sequencer.currentSeq || dstSeq == M.sequencer.currentSeq)
        M.takeUndoSnapshot();

    if (edit == EventEdit::copy)
    {
        std::vector<NoteEvent> picked;
        for (const auto& e : src.tracks[(size_t) srcTrack].events)
            if (inRange (e)) picked.push_back (e);

        auto& dst = seqs[(size_t) dstSeq];
        auto& dt = dst.tracks[(size_t) dstTrack];
        const int64_t len = to - from;
        const int64_t start = dst.barStart (startBar);
        const int64_t end = start + len * copies;
        if (! merge)
            dt.events.erase (std::remove_if (dt.events.begin(), dt.events.end(),
                                             [&] (const NoteEvent& e) { return e.tick >= start && e.tick < end && (noteFilter < 0 || e.note == noteFilter); }),
                             dt.events.end());
        for (int c = 0; c < copies; ++c)
            for (auto e : picked)
            {
                e.tick = e.tick - from + start + c * len;
                e.pass = -1;
                dt.events.push_back (e);
            }
        sortEvents (dt);
        // with Notes: ALL the other MIDI events and mixer changes go along
        bool others = false;
        if (noteFilter < 0)
        {
            const auto& st = src.tracks[(size_t) srcTrack];
            const auto midi = pickRange (st.midiEvents, from, to);
            const auto mix = pickRange (st.mixEvents, from, to);
            if (! merge) { eraseRange (dt.midiEvents, start, end); eraseRange (dt.mixEvents, start, end); }
            placeCopies (dt.midiEvents, midi, from, start, len, copies);
            placeCopies (dt.mixEvents, mix, from, start, len, copies);
            others = ! midi.empty() || ! mix.empty();
        }
        if (! picked.empty() || others)
        {
            dt.used = dst.used = true;
            dst.bars = juce::jmin (999, juce::jmax (dst.bars, dst.barAt (end - 1) + 1));
        }
        return;
    }

    auto& tr = src.tracks[(size_t) srcTrack];
    for (auto& e : tr.events)
    {
        if (! inRange (e))
            continue;
        if (edit == EventEdit::transpose)
            continue; // all tracks here are drum tracks, which are not transposed
        int& v = edit == EventEdit::duration ? e.duration : e.velocity;
        const int hi = edit == EventEdit::duration ? 9999 : 127;
        switch (valueMode)
        {
            case 0: v += value; break;
            case 1: v -= value; break;
            case 2: v = (int) std::lround (v * value / 100.0); break;
            default: v = value; break;
        }
        v = juce::jlimit (1, hi, v);
    }
}

void EditSequenceScreen::doBars()
{
    auto& M = machine;
    auto& seqs = M.sequencer.sequences;
    auto& src = seqs[(size_t) barsFrom];
    auto& dst = seqs[(size_t) barsTo];
    if (barsTo == M.sequencer.currentSeq)
        M.takeUndoSnapshot();

    // the copied bars keep their own time signatures (they are inserted with them)
    const int64_t from = src.barStart (firstBar - 1), to = src.barStart (lastBar);
    const int nBars = lastBar - firstBar + 1;
    const int at = juce::jmin (afterBar, dst.bars);
    const int64_t insertAt = dst.barStart (at);
    const int64_t chunk = to - from;
    const int64_t insertLen = chunk * barCopies;
    const auto sigs = src.sigsOf (firstBar - 1, lastBar);

    // collect first: source and destination may be the same sequence
    std::array<std::vector<NoteEvent>, 64> picked;
    std::array<std::vector<MidiEvent>, 64> pickedMidi;
    std::array<std::vector<MixEvent>, 64> pickedMix;
    for (int t = 0; t < 64; ++t)
    {
        for (const auto& e : src.tracks[(size_t) t].events)
            if (e.tick >= from && e.tick < to)
                picked[(size_t) t].push_back (e);
        pickedMidi[(size_t) t] = pickRange (src.tracks[(size_t) t].midiEvents, from, to);
        pickedMix[(size_t) t] = pickRange (src.tracks[(size_t) t].mixEvents, from, to);
    }

    for (int t = 0; t < 64; ++t)
    {
        auto& dt = dst.tracks[(size_t) t];
        for (auto& e : dt.events)
            if (e.tick >= insertAt)
                e.tick += insertLen;
        shiftFrom (dt.midiEvents, insertAt, insertLen);
        shiftFrom (dt.mixEvents, insertAt, insertLen);
        placeCopies (dt.midiEvents, pickedMidi[(size_t) t], from, insertAt, chunk, barCopies);
        placeCopies (dt.mixEvents, pickedMix[(size_t) t], from, insertAt, chunk, barCopies);
        for (int c = 0; c < barCopies; ++c)
            for (auto e : picked[(size_t) t])
            {
                e.tick = insertAt + (e.tick - from) + (int64_t) c * chunk;
                e.pass = -1;
                dt.events.push_back (e);
            }
        sortEvents (dt);
        if (! picked[(size_t) t].empty())
        {
            dt.used = true;
            if (! src.tracks[(size_t) t].name.isEmpty() && ! dst.used) dt.name = src.tracks[(size_t) t].name;
        }
    }
    for (int c = 0; c < barCopies; ++c)
        dst.insertBarSigs (at, sigs);
    dst.bars = juce::jmin (999, dst.bars + nBars * barCopies);
    if ((int) dst.barTsig.size() > dst.bars) dst.barTsig.resize ((size_t) dst.bars);
    dst.used = true;
}

} // namespace rks
