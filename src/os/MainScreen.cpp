#include "MainScreen.h"
#include "Machine.h"
#include "NameScreen.h"
#include "SequencerScreens.h"
#include "StepEditScreen.h"
#include "EditSequenceScreen.h"
#include "MidiSyncScreens.h"
#include "SeqWindows.h"

namespace rks
{

static juce::String two (int v) { return juce::String (v).paddedLeft ('0', 2); }

MainScreen::MainScreen (Machine& m) : FieldScreen (m)
{
    auto& M = machine;

    // ---- line 1
    fields.push_back ({ "Sq:", 1, 0, 16,
        [&M] { auto& s = M.seq(); return two (M.sequencer.currentSeq + 1) + "-" + (s.used ? s.name : juce::String ("(Unused)")); },
        [&M] (int d) { M.selectSequence (juce::jlimit (0, 98, M.sequencer.currentSeq + d)); },
        [&M] (int v) { M.selectSequence (juce::jlimit (1, 99, v) - 1); } });

    fields.push_back ({ "Now:", 168, 0, 9,
        [&M] { return M.sequencer.positionString(); },
        [&M] (int d) {
            const auto& sq = M.seq();
            const auto t = sq.barStart (juce::jmax (0, sq.barAt (M.sequencer.getTick()) + d));
            M.sequencer.locate (juce::jlimit<int64_t> (0, sq.lengthTicks(), t));
        },
        {} });

    // ---- line 2 (inside the frame)
    fields.push_back ({ juce::String::charToString ((juce::juce_wchar) 0x2669) + ":", 4, 10, 5,
        [&M] { return juce::String (M.tempo(), 1).paddedLeft (' ', 5); },
        [&M] (int d) { M.setTempo (M.tempo() + d * (M.isShiftHeld() ? 1.0 : 0.1)); },
        [&M] (int v) { M.setTempo (v / 10.0); } });

    fields.push_back ({ "", 46, 10, 5,
        [&M] { return juce::String (M.sequencer.masterTempo ? "(MAS)" : "(SEQ)"); },
        [&M] (int) { M.sequencer.masterTempo = ! M.sequencer.masterTempo; },
        {} });

    fields.push_back ({ "Timing:", 96, 10, 7,
        [&M] { return Sequencer::timingNames[M.sequencer.timingIndex]; },
        [&M] (int d) { M.sequencer.timingIndex = juce::jlimit (0, Sequencer::timingNames.size() - 1, M.sequencer.timingIndex + d); },
        {} });

    fields.push_back ({ "Tsig:", 186, 10, 5,
        [&M] {
            // the time signature of the bar the sequencer is in (each bar can have its own)
            const auto& sq = M.seq();
            const int bar = juce::jmin (sq.barAt (M.sequencer.getTick()), juce::jmax (0, sq.bars - 1));
            return juce::String (sq.numOf (bar)).paddedLeft (' ', 2) + "/" + juce::String (sq.denOf (bar)).paddedLeft (' ', 2);
        },
        [] (int) {},   // changed in the Change Tsig window (OPEN WINDOW)
        {} });

    // ---- line 3
    fields.push_back ({ "Count:", 4, 20, 3,
        [&M] { return juce::String (M.sequencer.count ? " ON" : "OFF"); },
        [&M] (int d) { M.sequencer.count = d > 0; },
        {} });

    fields.push_back ({ "Loop:", 118, 20, 3,
        [&M] { return juce::String (M.seq().loop ? " ON" : "OFF"); },
        [&M] (int d) { M.seq().loop = d > 0; },
        {} });

    fields.push_back ({ "Bars:", 186, 20, 3,
        [&M] { return juce::String (M.seq().bars).paddedLeft (' ', 3); },
        [&M] (int d) { M.seq().bars = juce::jlimit (1, 999, M.seq().bars + d); },
        [&M] (int v) { M.seq().bars = juce::jlimit (1, 999, v); } });

    // ---- line 4
    fields.push_back ({ "Tr:", 2, 30, 16,
        [&M] { auto& t = M.track(); return two (M.sequencer.currentTrack + 1) + "-" + (t.used ? t.name : juce::String ("(Unused)")); },
        [&M] (int d) { M.sequencer.currentTrack = juce::jlimit (0, 63, M.sequencer.currentTrack + d); },
        [&M] (int v) { M.sequencer.currentTrack = juce::jlimit (1, 64, v) - 1; } });

    fields.push_back ({ "ON:", 137, 30, 3,
        [&M] { return juce::String (M.track().on ? "YES" : " NO"); },
        [&M] (int d) { M.track().on = d > 0; },
        {} });

    fields.push_back ({ "Pgm:", 190, 30, 3,
        [&M] { auto v = M.track().programChange; return v == 0 ? juce::String ("OFF") : juce::String (v).paddedLeft (' ', 3); },
        [&M] (int d) { M.track().programChange = juce::jlimit (0, 128, M.track().programChange + d); },
        [&M] (int v) { M.track().programChange = juce::jlimit (0, 128, v); } });

    // ---- line 5
    fields.push_back ({ "S:", 8, 40, 5,
        [&M] { return "DRUM" + juce::String (M.track().drum + 1); },
        [&M] (int d) { M.track().drum = juce::jlimit (0, 3, M.track().drum + d); },
        {} });

    fields.push_back ({ ":", 50, 40, 3,
        [&M] {
            const int c = M.track().midiOut;
            return c == 0 ? juce::String ("OFF") : juce::String ((c - 1) % 16 + 1).paddedLeft (' ', 2) + (c > 16 ? "B" : "A");
        },
        [&M] (int d) { M.track().midiOut = juce::jlimit (0, 32, M.track().midiOut + d); },
        {} });

    Field pgmName;
    pgmName.x = 80; pgmName.y = 40; pgmName.width = 16; pgmName.selectable = false;
    pgmName.text = [&M] {
        // a track that plays a MIDI device shows the device's name (MIDI Output window)
        const int out = M.track().midiOut;
        if (out > 0 && M.sequencer.deviceNames[(size_t) out - 1].isNotEmpty())
            return M.sequencer.deviceNames[(size_t) out - 1];
        const int p = M.sampler.drumProgram (M.track().drum).load();
        return M.sampler.getProgram (p).name;
    };
    fields.push_back (pgmName);

    fields.push_back ({ "Velo%:", 178, 40, 3,
        [&M] { return juce::String (M.track().veloRatio).paddedLeft (' ', 3); },
        [&M] (int d) { M.track().veloRatio = juce::jlimit (1, 200, M.track().veloRatio + d); },
        [&M] (int v) { M.track().veloRatio = juce::jlimit (1, 200, v); } });
}

void MainScreen::drawBackground (LcdScreen&) {}

void MainScreen::drawFrame (LcdScreen& lcd)
{
    // frame around the sequence settings and the track settings
    lcd.hline (0, 247, 9);
    lcd.hline (0, 247, 29);
    lcd.hline (0, 247, 49);
    lcd.vline (0, 9, 49);
    lcd.vline (247, 9, 49);
}

void MainScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    drawFrame (lcd); // after the text, so the blank parts of the glyph cells do not erase the lines
    auto& q = machine.sequencer;
    const bool muted = ! machine.track().on, solo = q.soloTrack >= 0;
    if (q.nextSeq >= 0)
    {
        // a queued sequence replaces STEP / EDIT
        drawSoftKeys (lcd, { "", "", "TrMUTE", "SOLO", "Tr -", "Tr +" });
        lcd.fillRect (0, 50, 82, 10, false);
        lcd.text (1, 50, "Next Sq:" + juce::String (q.nextSeq + 1).paddedLeft (' ', 2));
    }
    else
        drawSoftKeys (lcd, { "STEP", "EDIT", "TrMUTE", "SOLO", "Tr -", "Tr +" });
    // active TrMUTE / SOLO keys are shown framed instead of filled
    if (muted) { lcd.fillRect (83, 50, 40, 10, false); lcd.rect (83, 50, 40, 10); lcd.text (85, 50, "TrMUTE"); }
    if (solo)  { lcd.fillRect (124, 50, 40, 10, false); lcd.rect (124, 50, 40, 10); lcd.text (132, 50, "SOLO"); }
    // MISC > PUNCH turned on: the bottom line says so, F6 turns it off
    if (q.autoPunch)
    {
        lcd.fillRect (0, 50, 248, 10, false);
        lcd.text (8, 50, "Auto punch function is active!!");
        lcd.rect (206, 50, 40, 10);
        lcd.text (217, 50, "OFF");
    }
    // MISC > 2ndSEQ on: "2nd" next to the sequence
    if (q.secondSeqOn)
        lcd.text (140, 0, "2nd", true);
}

void MainScreen::onFunction (int f)
{
    if (machine.sequencer.autoPunch)
    {
        if (f == 6)
            machine.sequencer.autoPunch = false;
        machine.requestRedraw();
        return;
    }
    switch (f)
    {
        case 5: machine.sequencer.currentTrack = juce::jmax (0, machine.sequencer.currentTrack - 1); break;
        case 6: machine.sequencer.currentTrack = juce::jmin (63, machine.sequencer.currentTrack + 1); break;
        case 1: machine.showScreen (std::make_unique<StepEditScreen> (machine)); return;
        case 2: machine.showScreen (std::make_unique<EditSequenceScreen> (machine)); return;
        case 3: machine.track().on = ! machine.track().on; break;   // mute / unmute the current track
        case 4:                                                      // solo the current track
            machine.sequencer.soloTrack = machine.sequencer.soloTrack == machine.sequencer.currentTrack ? -1 : machine.sequencer.currentTrack;
            break;
        default: break;
    }
    machine.requestRedraw();
}

void MainScreen::onOpenWindow()
{
    auto& M = machine;
    if (focus == 6)
        M.openWindow (makeCountMetronomeWindow (M));
    else if (focus == 5)
        M.openWindow (makeChangeTsigWindow (M));
    else if (focus == 2 || focus == 3)
        M.openWindow (makeTempoChangeWindow (M));
    else if (focus == 4)
        M.openWindow (std::make_unique<TimingCorrectScreen> (M));
    else if (focus == 0)
        M.openWindow (std::make_unique<NameScreen> (M, M.seq().used ? M.seq().name : juce::String ("Sequence") + two (M.sequencer.currentSeq + 1), 16,
                                                    [&M] (const juce::String& n) { M.seq().name = n; M.seq().used = true; }));
    else if (focus == 12)
        M.openWindow (makeMidiInputWindow (M));
    else if (focus == 13)
        M.openWindow (makeMidiOutputWindow (M));
    else if (focus == 9)
        M.openWindow (std::make_unique<NameScreen> (M, M.track().used ? M.track().name : juce::String ("Track") + two (M.sequencer.currentTrack + 1), 16,
                                                    [&M] (const juce::String& n) { M.track().name = n; M.track().used = true; }));
}

void PlaceholderScreen::draw (LcdScreen& lcd)
{
    lcd.clear();
    lcd.fillRect (0, 0, 248, 10, true);
    lcd.text (2, 0, name, true);
    lcd.text (2, 20, "This page is not emulated yet.");
    lcd.text (2, 30, "Press MAIN SCREEN to return.");
}

} // namespace rks
