#include "StepEditScreen.h"
#include "Machine.h"

namespace rks
{

std::optional<NoteEvent> StepEditScreen::clipboard;

namespace
{
constexpr int rowsShown = 4;
// field x positions (dots) on an event row: label + value width (characters)
struct Col { int x; const char* label; int width; };
constexpr Col cols[4] = { { 6, "N:", 6 }, { 60, "Tun:", 4 }, { 114, "D:", 4 }, { 156, "V:", 3 } };
} // namespace

StepEditScreen::StepEditScreen (Machine& m) : Screen (m)
{
    machine.takeUndoSnapshot(); // UNDO SEQ undoes the step editing
}

int64_t StepEditScreen::now() const { return machine.sequencer.getTick(); }

int StepEditScreen::grid() const { return Sequencer::timingTicks (machine.sequencer.timingIndex); }

void StepEditScreen::moveNow (int64_t t)
{
    if (machine.sequencer.isPlaying())
        return;
    machine.sequencer.locate (juce::jlimit<int64_t> (0, machine.seq().lengthTicks() - 1, t));
    first = 0;
    row = juce::jmin (row, 1);
}

std::vector<int> StepEditScreen::eventsHere()
{
    std::vector<int> r;
    const auto& ev = machine.track().events;
    const auto t = now();
    for (int i = 0; i < (int) ev.size(); ++i)
        if (ev[(size_t) i].tick == t)
            r.push_back (i);
    return r;
}

NoteEvent* StepEditScreen::selected()
{
    if (row == 0)
        return nullptr;
    const auto here = eventsHere();
    const int i = first + row - 1;
    return juce::isPositiveAndBelow (i, (int) here.size()) ? &machine.track().events[(size_t) here[(size_t) i]] : nullptr;
}

std::vector<int> StepEditScreen::midiHere()
{
    std::vector<int> r;
    if (viewNotesOnly)
        return r;
    const auto& ev = machine.track().midiEvents;
    const auto t = now();
    for (int i = 0; i < (int) ev.size(); ++i)
        if (ev[(size_t) i].tick == t)
            r.push_back (i);
    return r;
}

MidiEvent* StepEditScreen::selectedMidi()
{
    if (row == 0)
        return nullptr;
    const auto here = midiHere();
    const int i = first + row - 1 - (int) eventsHere().size();
    return juce::isPositiveAndBelow (i, (int) here.size()) ? &machine.track().midiEvents[(size_t) here[(size_t) i]] : nullptr;
}

int StepEditScreen::itemCount() { return (int) (eventsHere().size() + midiHere().size()); }

namespace
{
const char* midiTypeNames[] { "PITCH BEND:", "CONTROL:", "PROG CHANGE:", "CH PRESSURE:", "POLY PRESS N:" };
bool hasSecondValue (const MidiEvent& e) { return e.type == MidiEvent::control || e.type == MidiEvent::polyPressure; }
}

int StepEditScreen::maxCol()
{
    if (row == 0) return 1;
    if (auto* m = selectedMidi()) return hasSecondValue (*m) ? 1 : 0;
    return 3;
}

void StepEditScreen::draw (LcdScreen& lcd)
{
    auto& M = machine;
    lcd.clear();
    lcd.text (1, 0, "View:");
    lcd.text (31, 0, juce::String (viewNotesOnly ? "NOTES" : "ALL EVENTS").paddedRight (' ', 10), row == 0 && col == 0);
    lcd.text (168, 0, "Now:");
    lcd.text (192, 0, M.sequencer.positionString(), row == 0 && col == 1);
    lcd.hline (0, 247, 9);

    const auto notesHere = eventsHere();
    const auto midi = midiHere();
    std::vector<int> here (notesHere);
    here.resize (notesHere.size() + midi.size(), -1);
    first = juce::jlimit (0, juce::jmax (0, (int) here.size() - 1), first);
    for (int r = 0; r < rowsShown; ++r)
    {
        const int i = first + r;
        const int y = 10 + r * 10;
        if (i >= (int) here.size())
        {
            if (i == (int) here.size() && here.empty())
                lcd.text (6, y, "(no events)");
            break;
        }
        lcd.text (0, y, ">");
        if (i >= (int) notesHere.size())
        {
            // pitch bend, controller, program change, pressure
            const auto& me = M.track().midiEvents[(size_t) midi[(size_t) (i - (int) notesHere.size())]];
            const juce::String label (midiTypeNames[juce::jlimit (0, 4, me.type)]);
            lcd.text (6, y, label);
            const int vx = 6 + label.length() * LcdScreen::charW;
            const auto v1 = me.type == MidiEvent::pitchBend ? juce::String (me.data1 - 8192).paddedLeft (' ', 6)
                                                            : juce::String (me.data1).paddedLeft (' ', 3);
            lcd.text (vx, y, v1, row == r + 1 && col == 0);
            if (hasSecondValue (me))
            {
                const int x2 = vx + (v1.length() + 1) * LcdScreen::charW;
                lcd.text (x2, y, me.type == MidiEvent::control ? "VAL:" : "V:");
                lcd.text (x2 + (me.type == MidiEvent::control ? 4 : 2) * LcdScreen::charW, y,
                          juce::String (me.data2).paddedLeft (' ', 3), row == r + 1 && col == 1);
            }
            continue;
        }
        const auto& e = M.track().events[(size_t) here[(size_t) i]];
        const juce::String values[4] = { M.noteLabel (e.note),
                                         juce::String (e.tune).paddedLeft (' ', 4),
                                         juce::String (juce::jmax (1, e.duration)).paddedLeft (' ', 4),
                                         juce::String (e.velocity).paddedLeft (' ', 3) };
        static const char* varLabels[4] = { "Tun:", "Dcy:", "Atk:", "Fil:" }; // note variation type
        for (int c = 0; c < 4; ++c)
        {
            lcd.text (cols[c].x, y, c == 1 ? varLabels[e.varType & 3] : cols[c].label);
            const int vx = cols[c].x + (int) strlen (cols[c].label) * LcdScreen::charW;
            lcd.text (vx, y, values[c].paddedRight (' ', cols[c].width), row == r + 1 && col == c);
        }
    }

    lcd.fillRect (0, 50, 248, 10, false);
    const char* keys[6] = { "TC", "COPY", "DELETE", "INSERT", "PASTE", "PLAY" };
    for (int i = 0; i < 6; ++i)
    {
        const int x0 = i * 41 + 1;
        lcd.fillRect (x0, 50, 40, 10, true);
        const juce::String t (keys[i]);
        lcd.text (x0 + (40 - t.length() * LcdScreen::charW) / 2, 50, t, true);
    }
}

void StepEditScreen::onCursor (int dx, int dy)
{
    const int count = itemCount();
    if (dy != 0)
    {
        int r = row + dy;
        if (r > rowsShown && first + rowsShown < count) { ++first; r = rowsShown; }   // scroll down
        if (r < 1 && row >= 1 && first > 0) { --first; r = 1; }                      // scroll up
        row = juce::jlimit (0, juce::jmin (rowsShown, count - first), r);
        col = row == 0 ? 1 : juce::jlimit (0, maxCol(), col);
    }
    if (dx != 0)
        col = juce::jlimit (0, maxCol(), col + dx);
    machine.requestRedraw();
}

void StepEditScreen::onWheel (int steps)
{
    auto& M = machine;
    if (row == 0)
    {
        if (col == 0) viewNotesOnly = steps > 0 ? 1 : 0;
        else if (M.isShiftHeld())
        {
            const auto& sq = M.seq();
            moveNow (sq.barStart (juce::jmax (0, sq.barAt (now()) + steps)));
        }
        else moveNow (now() + (int64_t) steps * grid());
    }
    else if (auto* me = selectedMidi())
    {
        if (col == 0)
            me->data1 = me->type == MidiEvent::pitchBend ? juce::jlimit (0, 16383, me->data1 + steps * (M.isShiftHeld() ? 128 : 1))
                                                         : juce::jlimit (0, 127, me->data1 + steps);
        else
            me->data2 = juce::jlimit (0, 127, me->data2 + steps);
    }
    else if (auto* e = selected())
    {
        switch (col)
        {
            case 0: e->note = juce::jlimit (firstDrumNote, firstDrumNote + numDrumNotes - 1, e->note + steps); break;
            case 1:
                if (M.isShiftHeld())
                {
                    // SHIFT: the parameter (TUNING / DECAY / ATTACK / FILTER)
                    e->varType = juce::jlimit (0, 3, e->varType + steps);
                    e->tune = juce::jlimit (varMin (e->varType), varMax (e->varType), e->varType == (int) VarType::decay ? 5 : 0);
                }
                else
                    e->tune = juce::jlimit (varMin (e->varType), varMax (e->varType), e->tune + steps);
                break;
            case 2: e->duration = juce::jlimit (1, 9999, juce::jmax (1, e->duration) + steps * (M.isShiftHeld() ? 24 : 1)); break;
            case 3: e->velocity = juce::jlimit (1, 127, e->velocity + steps); break;
            default: break;
        }
    }
    M.requestRedraw();
}

void StepEditScreen::onFunction (int f)
{
    auto& M = machine;
    auto& tr = M.track();
    auto* e = selected();
    switch (f)
    {
        case 1: // TC: the selected event (or all at Now:) to the Timing grid
        {
            auto& q = M.sequencer;
            std::vector<NoteEvent*> targets;
            if (e != nullptr) targets.push_back (e);
            else if (selectedMidi() == nullptr) for (int i : eventsHere()) targets.push_back (&tr.events[(size_t) i]);
            for (auto* t : targets)
                t->tick = juce::jlimit<int64_t> (0, M.seq().lengthTicks() - 1,
                                                 Sequencer::correctTick (t->tick, q.timingIndex, q.swing, q.shiftTicks()));
            if (auto* me = selectedMidi())
            {
                me->tick = juce::jlimit<int64_t> (0, M.seq().lengthTicks() - 1,
                                                  Sequencer::correctTick (me->tick, q.timingIndex, q.swing, q.shiftTicks()));
                std::stable_sort (tr.midiEvents.begin(), tr.midiEvents.end(), [] (const MidiEvent& a, const MidiEvent& b) { return a.tick < b.tick; });
            }
            std::stable_sort (tr.events.begin(), tr.events.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.tick < b.tick; });
            row = 0;
            break;
        }
        case 2: if (e != nullptr) clipboard = *e; break;
        case 3:
            if (e != nullptr)
                tr.events.erase (tr.events.begin() + (e - tr.events.data()));
            else if (auto* me = selectedMidi())
                tr.midiEvents.erase (tr.midiEvents.begin() + (me - tr.midiEvents.data()));
            row = juce::jmax (0, juce::jmin (row, itemCount() - first));
            break;
        case 4: // INSERT: a new note at Now: (the last pad hit)
        {
            auto& pgm = M.sampler.getProgram (M.sampler.drumProgram (tr.drum));
            NoteEvent ne;
            ne.tick = now();
            ne.note = pgm.padNote[(size_t) juce::jlimit (0, numPads - 1, M.lastPadIndex)];
            ne.velocity = 127;
            ne.duration = juce::jmax (1, grid());
            tr.used = true;
            M.seq().used = true;
            tr.insert (ne);
            row = juce::jmin (rowsShown, (int) eventsHere().size() - first);
            col = 0;
            break;
        }
        case 5:
            if (clipboard.has_value())
            {
                auto ne = *clipboard;
                ne.tick = now();
                tr.used = true;
                M.seq().used = true;
                tr.insert (ne);
            }
            break;
        case 6: // PLAY: what is at Now:
            for (int i : eventsHere())
            {
                const auto& ev = tr.events[(size_t) i];
                M.auditionNote (ev.note, ev.velocity, juce::jlimit (60, 2000, (int) (ev.duration * 60000.0 / (M.tempo() * Sequencer::ppq))),
                               Variation { ev.varType, ev.tune });
            }
            break;
        default: break;
    }
    M.requestRedraw();
}

void StepEditScreen::onOpenWindow()
{
    machine.openWindow (std::make_unique<StepOptionsScreen> (machine));
}

void StepEditScreen::onPad (int padIndex, int note, int velocity)
{
    // step input: the note goes in at Now:
    auto& M = machine;
    if (M.sequencer.isPlaying())
        return;
    auto& tr = M.track();
    NoteEvent ne;
    ne.tick = now();
    ne.note = note;
    ne.velocity = juce::jlimit (1, 127, velocity);
    ne.duration = M.sequencer.durationAsPlayed ? 1
                                              : juce::jmax (1, grid() * M.sequencer.durationTcPercent / 100);
    tr.used = true;
    M.seq().used = true;
    tr.insert (ne);
    held[padIndex] = { ne.tick, juce::Time::getMillisecondCounterHiRes(), (int) ne.tick, note };
    row = 0;
}

void StepEditScreen::onPadUp (int padIndex)
{
    auto it = held.find (padIndex);
    if (it == held.end())
        return;
    auto& M = machine;
    const auto h = it->second;
    held.erase (it);

    if (M.sequencer.durationAsPlayed)
    {
        // as long as the pad was held, at the sequence tempo
        const double ms = juce::Time::getMillisecondCounterHiRes() - h.startMs;
        const int ticks = juce::jlimit (1, 9999, (int) std::lround (ms / 60000.0 * M.tempo() * Sequencer::ppq));
        for (auto& e : M.track().events)
            if (e.tick == h.tick && e.note == h.note && e.duration == 1)
            {
                e.duration = ticks;
                break;
            }
    }
    if (M.sequencer.autoStepIncrement && held.empty())
        moveNow (now() + grid());
    M.requestRedraw();
}

// ------------------------------------------------------------------ options
StepOptionsScreen::StepOptionsScreen (Machine& m) : FieldScreen (m)
{
    auto& q = machine.sequencer;
    fields.push_back ({ "Auto step increment:", 16, 12, 3,
        [&q] { return juce::String (q.autoStepIncrement ? "YES" : " NO"); },
        [&q] (int d) { q.autoStepIncrement = d > 0; },
        {} });
    fields.push_back ({ "Duration of recorded notes:", 16, 22, 0, {}, {}, {}, false });
    fields.push_back ({ "", 28, 32, 9,
        [&q] { return juce::String (q.durationAsPlayed ? "AS PLAYED" : "TC VALUE:"); },
        [&q] (int d) { q.durationAsPlayed = d < 0; },
        {} });
    fields.push_back ({ "", 88, 32, 4,
        [&q] { return q.durationAsPlayed ? juce::String() : juce::String (q.durationTcPercent).paddedLeft (' ', 3) + "%"; },
        [&q] (int d) { if (! q.durationAsPlayed) q.durationTcPercent = juce::jlimit (1, 100, q.durationTcPercent + d); },
        [&q] (int v) { q.durationTcPercent = juce::jlimit (1, 100, v); } });
}

void StepOptionsScreen::drawBackground (LcdScreen& lcd)
{
    lcd.fillRect (10, 0, 228, 50, false);
    lcd.rect (10, 0, 228, 50);
    lcd.fillRect (10, 0, 228, 9, true);
    lcd.text (10 + (228 - 17 * LcdScreen::charW) / 2, 0, "Step Edit Options", true);
}

void StepOptionsScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "", "", "", "CLOSE", "", "" });
}

void StepOptionsScreen::onFunction (int f)
{
    if (f == 4)
        machine.closeWindow();
}

} // namespace rks
