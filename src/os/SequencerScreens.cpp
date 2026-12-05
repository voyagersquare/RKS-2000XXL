#include "SequencerScreens.h"
#include "Machine.h"

namespace rks
{

namespace
{
juce::String two (int v) { return juce::String (v).paddedLeft ('0', 2); }

juce::String seqLabel (Machine& M, int index)
{
    const auto& s = M.sequencer.sequences[(size_t) index];
    return two (index + 1) + "-" + (s.used ? s.name : juce::String ("(Unused)"));
}
} // namespace

// ------------------------------------------------------------------ pad grid
void PadGridScreen::drawHeader (LcdScreen& lcd)
{
    lcd.clear();
    lcd.text (1, 0, "Sq:" + seqLabel (machine, machine.sequencer.currentSeq).substring (0, 19));
    lcd.text (168, 0, "Now:" + machine.sequencer.positionString());
}

void PadGridScreen::drawGrid (LcdScreen& lcd, const juce::String (&labels)[4],
                              const std::function<std::pair<juce::String, bool> (int)>& cell)
{
    lcd.hline (0, 247, 9);
    for (int row = 0; row < 4; ++row)
    {
        const int y = 10 + row * 10;
        lcd.text (1, y, labels[row]);
        for (int col = 0; col < 4; ++col)
        {
            const int pad = (3 - row) * 4 + col; // top row = PAD 13-16
            const auto [text, lit] = cell (pad);
            lcd.text (38 + col * 52, y, text.paddedRight (' ', 8).substring (0, 8), lit);
        }
    }
}

void PadGridScreen::drawKeys (LcdScreen& lcd, const std::array<juce::String, 6>& keys)
{
    for (int i = 0; i < 6; ++i)
        if (keys[(size_t) i].isNotEmpty())
        {
            const int x0 = i * 41 + 1;
            lcd.fillRect (x0, 50, 40, 10, true);
            lcd.text (x0 + (40 - keys[(size_t) i].length() * LcdScreen::charW) / 2, 50, keys[(size_t) i], true);
        }
}

// ------------------------------------------------------------------ TRACK MUTE
void TrackMuteScreen::draw (LcdScreen& lcd)
{
    auto& M = machine;
    drawHeader (lcd);
    const int base = M.padBank * 16;
    const juce::String labels[4] = { "Tr:", two (base + 1) + "-" + two (base + 16), "BANK",
                                     juce::String::charToString ((juce::juce_wchar) ('A' + M.padBank)) };
    auto& sq = M.seq();
    drawGrid (lcd, labels, [&] (int pad) -> std::pair<juce::String, bool>
    {
        const int t = base + pad;
        const auto& tr = sq.tracks[(size_t) t];
        const bool audible = tr.on && (M.sequencer.soloTrack < 0 || M.sequencer.soloTrack == t);
        return { tr.used ? tr.name : juce::String ("(Unused)"), audible };
    });

    lcd.fillRect (0, 50, 248, 10, false);
    if (M.sequencer.soloTrack >= 0)
        lcd.text (1, 50, "SOLO is active");
    else if (soloArmed)
        lcd.text (1, 50, "Press a pad to SOLO");
    else
        lcd.text (1, 50, "Press pads to Track ON/OFF");
    drawKeys (lcd, { "", "", "", "", "", "SOLO" });
}

void TrackMuteScreen::onPad (int padIndex, int, int)
{
    auto& M = machine;
    const int t = juce::jlimit (0, 63, padIndex);
    if (soloArmed)
    {
        M.sequencer.soloTrack = t;
        soloArmed = false;
    }
    else
        M.seq().tracks[(size_t) t].on = ! M.seq().tracks[(size_t) t].on;
    M.requestRedraw();
}

void TrackMuteScreen::onFunction (int f)
{
    if (f != 6)
        return;
    // SOLO: pick the track with a pad; SOLO again cancels
    if (machine.sequencer.soloTrack >= 0 || soloArmed)
    {
        machine.sequencer.soloTrack = -1;
        soloArmed = false;
    }
    else
        soloArmed = true;
    machine.requestRedraw();
}

// ------------------------------------------------------------------ NEXT SEQ
NextSeqScreen::NextSeqScreen (Machine& m) : FieldScreen (m)
{
    auto& M = machine;
    fields.push_back ({ "Sq:", 1, 0, 16,
        [&M] { return seqLabel (M, M.sequencer.currentSeq); },
        [&M] (int d) { if (! M.sequencer.isPlaying()) M.selectSequence (juce::jlimit (0, 98, M.sequencer.currentSeq + d)); },
        [&M] (int v) { if (! M.sequencer.isPlaying()) M.selectSequence (juce::jlimit (1, 99, v) - 1); } });

    Field now;
    now.label = "Now:"; now.x = 168; now.y = 0; now.width = 9; now.selectable = false;
    now.text = [&M] { return M.sequencer.positionString(); };
    fields.push_back (now);

    Field tempo;
    tempo.label = juce::String::charToString ((juce::juce_wchar) 0x2669) + ":"; tempo.x = 4; tempo.y = 10;
    tempo.width = 10; tempo.selectable = false;
    tempo.text = [&M] { return juce::String (M.tempo(), 1).paddedLeft (' ', 5) + (M.sequencer.masterTempo ? "(MAS)" : "(SEQ)"); };
    fields.push_back (tempo);

    Field timing;
    timing.label = "Timing:"; timing.x = 96; timing.y = 10; timing.width = 7; timing.selectable = false;
    timing.text = [&M] { return Sequencer::timingNames[M.sequencer.timingIndex]; };
    fields.push_back (timing);

    // the next sequence: starting at the current one (= none)
    fields.push_back ({ "Next Sq:", 24, 30, 16,
        [&M] { return M.sequencer.nextSeq < 0 ? juce::String() : seqLabel (M, M.sequencer.nextSeq); },
        [&M] (int d) {
            auto& q = M.sequencer;
            const int from = q.nextSeq < 0 ? q.currentSeq : q.nextSeq;
            const int to = juce::jlimit (0, 98, from + d);
            q.nextSeq = to == q.currentSeq ? -1 : to;
        },
        [&M] (int v) {
            auto& q = M.sequencer;
            const int to = juce::jlimit (1, 99, v) - 1;
            q.nextSeq = to == q.currentSeq ? -1 : to;
        } });
    focus = 4;
}

void NextSeqScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.hline (0, 247, 9);
    lcd.hline (0, 247, 20);
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "", "", "", "SUDDEN", "CLEAR", "PAD" });
}

void NextSeqScreen::onFunction (int f)
{
    auto& q = machine.sequencer;
    if (f == 4) q.suddenRequested = true;
    else if (f == 5) q.nextSeq = -1;
    else if (f == 6) { machine.openWindow (std::make_unique<NextSeqPadScreen> (machine)); return; }
    machine.requestRedraw();
}

// ------------------------------------------------------------------ NEXT SEQ pads
void NextSeqPadScreen::draw (LcdScreen& lcd)
{
    auto& M = machine;
    drawHeader (lcd);
    const int base = M.padBank * 16;
    const juce::String labels[4] = { "Sq:", two (base + 1) + "-" + two (base + 16), "BANK",
                                     juce::String::charToString ((juce::juce_wchar) ('A' + M.padBank)) };
    drawGrid (lcd, labels, [&] (int pad) -> std::pair<juce::String, bool>
    {
        const int i = base + pad;
        const auto& s = M.sequencer.sequences[(size_t) i];
        return { s.used ? s.name : juce::String ("(Unused)"), i == M.sequencer.nextSeq || i == M.sequencer.currentSeq };
    });
    lcd.fillRect (0, 50, 248, 10, false);
    if (M.sequencer.nextSeq >= 0)
        lcd.text (1, 50, seqLabel (M, M.sequencer.nextSeq).substring (0, 20));
    drawKeys (lcd, { "", "", "", "SUDDEN", "CLEAR", "CLOSE" });
}

void NextSeqPadScreen::onPad (int padIndex, int, int)
{
    auto& q = machine.sequencer;
    const int i = juce::jlimit (0, 63, padIndex);
    if (q.isPlaying())
        q.nextSeq = i == q.currentSeq ? -1 : i;
    else
        machine.selectSequence (i);
    machine.requestRedraw();
}

void NextSeqPadScreen::onFunction (int f)
{
    auto& q = machine.sequencer;
    if (f == 4) q.suddenRequested = true;
    else if (f == 5) q.nextSeq = -1;
    else if (f == 6) { machine.closeWindow(); return; }
    machine.requestRedraw();
}

// ------------------------------------------------------------------ Timing Correct
TimingCorrectScreen::TimingCorrectScreen (Machine& m) : FieldScreen (m)
{
    auto& M = machine;
    auto& q = M.sequencer;
    toBar = M.seq().bars;
    auto swingOn = [&q] { return q.timingIndex == 1 || q.timingIndex == 3; };
    auto maxShift = [&q] { return Sequencer::timingTicks (q.timingIndex) / 2; };

    fields.push_back ({ "Note value:", 10, 10, 7,
        [&q] { return Sequencer::timingNames[q.timingIndex]; },
        [&q, maxShift] (int d) {
            q.timingIndex = juce::jlimit (0, Sequencer::timingNames.size() - 1, q.timingIndex + d);
            q.shiftAmount = juce::jlimit (0, maxShift(), q.shiftAmount);
        },
        {} });
    fields.push_back ({ "Swing%:", 150, 10, 2,
        [&q, swingOn] { return swingOn() ? juce::String (q.swing) : juce::String ("--"); },
        [&q, swingOn] (int d) { if (swingOn()) q.swing = juce::jlimit (50, 75, q.swing + d); },
        [&q] (int v) { q.swing = juce::jlimit (50, 75, v); } });
    fields.push_back ({ "Shift timing:", 10, 20, 7,
        [&q] { return juce::String (q.shiftEarlier ? "EARLIER" : "LATER"); },
        [&q] (int d) { q.shiftEarlier = d < 0; },
        {} });
    fields.push_back ({ "amount:", 150, 20, 2,
        [&q] { return juce::String (q.shiftAmount).paddedLeft (' ', 2); },
        [&q, maxShift] (int d) { q.shiftAmount = juce::jlimit (0, maxShift(), q.shiftAmount + d); },
        [&q, maxShift] (int v) { q.shiftAmount = juce::jlimit (0, maxShift(), v); } });

    auto barText = [] (int bar) { return juce::String (bar + 1).paddedLeft ('0', 3) + ".01.00"; };
    fields.push_back ({ "Time:", 10, 30, 9,
        [this, barText] { return barText (fromBar); },
        [this, &M] (int d) { fromBar = juce::jlimit (0, M.seq().bars - 1, fromBar + d); toBar = juce::jmax (toBar, fromBar + 1); },
        {} });
    fields.push_back ({ "-", 94, 30, 9,
        [this, barText] { return barText (toBar); },
        [this, &M] (int d) { toBar = juce::jlimit (fromBar + 1, M.seq().bars, toBar + d); },
        {} });
    notesField = (int) fields.size();
    fields.push_back ({ "Notes:", 10, 40, 7,
        [this, &M] {
            if (noteFilter < 0) return juce::String ("ALL");
            auto& pgm = M.sampler.getProgram (M.sampler.drumProgram (M.track().drum));
            for (int i = 0; i < numPads; ++i)
                if (pgm.padNote[(size_t) i] == noteFilter)
                    return juce::String (noteFilter) + "/" + juce::String::charToString ((juce::juce_wchar) ('A' + i / 16))
                           + juce::String (i % 16 + 1).paddedLeft ('0', 2);
            return juce::String (noteFilter);
        },
        [this] (int d) {
            int v = noteFilter < 0 ? firstDrumNote - 1 : noteFilter;
            v = juce::jlimit (firstDrumNote - 1, firstDrumNote + numDrumNotes - 1, v + d);
            noteFilter = v < firstDrumNote ? -1 : v;
        },
        {} });
}

void TimingCorrectScreen::drawBackground (LcdScreen& lcd)
{
    lcd.fillRect (0, 0, 248, 50, false);
    lcd.rect (0, 0, 248, 50);
    lcd.fillRect (0, 0, 248, 9, true);
    lcd.text ((248 - 14 * LcdScreen::charW) / 2, 0, "Timing Correct", true);
    lcd.text (88 + 9 * LcdScreen::charW + 2, 40, "(HIT pad)");
}

void TimingCorrectScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "", "", "", "CLOSE", "DO IT", "" });
}

void TimingCorrectScreen::onPad (int, int note, int)
{
    noteFilter = note;
    machine.requestRedraw();
}

void TimingCorrectScreen::onFunction (int f)
{
    auto& M = machine;
    if (f == 4) { M.closeWindow(); return; }
    if (f != 5)
        return;

    // DO IT: correct the current track's notes in the range
    M.takeUndoSnapshot();
    auto& q = M.sequencer;
    auto& sq = M.seq();
    auto& tr = M.track();
    const int64_t from = (int64_t) fromBar * sq.ticksPerBar(), to = (int64_t) toBar * sq.ticksPerBar();
    const int64_t len = sq.lengthTicks();
    for (auto& e : tr.events)
        if (e.tick >= from && e.tick < to && (noteFilter < 0 || e.note == noteFilter))
            e.tick = juce::jlimit<int64_t> (0, len - 1, Sequencer::correctTick (e.tick, q.timingIndex, q.swing, q.shiftTicks()));
    std::stable_sort (tr.events.begin(), tr.events.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.tick < b.tick; });
    M.closeWindow();
}

} // namespace rks
