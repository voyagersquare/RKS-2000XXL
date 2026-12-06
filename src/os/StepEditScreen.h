#pragma once

#include "Screen.h"
#include "engine/SequenceData.h"

#include <map>
#include <optional>

namespace rks
{

// STEP EDIT (main screen F1): the events of the current track at the Now: position,
// four at a time. Pads (or a MIDI keyboard) enter notes at Now:, which then moves on by
// the Timing value (Auto step increment). OPEN WINDOW opens the Step Edit Options.
//
//   View:ALL EVENTS                  Now:001.01.00
//   >N:38/A06 Tun:   0 D:  24 V:100
//   ...
//   [TC][COPY][DELETE][INSERT][PASTE][PLAY]
class StepEditScreen : public Screen
{
public:
    explicit StepEditScreen (Machine& m);

    void draw (LcdScreen& lcd) override;
    void onWheel (int steps) override;
    void onCursor (int dx, int dy) override;
    void onFunction (int f) override;
    void onOpenWindow() override;
    void onPad (int padIndex, int note, int velocity) override;
    void onPadUp (int padIndex) override;
    bool animates() const override { return true; } // Now: follows STEP / BAR keys

private:
    std::vector<int> eventsHere();          // indices into the track's events at Now:
    NoteEvent* selected();                  // the note of the selected row, if any
    std::vector<int> midiHere();            // indices into the track's other MIDI events at Now: (View: ALL EVENTS)
    MidiEvent* selectedMidi();              // the MIDI event of the selected row, if any
    int itemCount();                        // rows: the notes, then the other MIDI events
    int maxCol();                           // the last column of the selected row
    int64_t now() const;
    int grid() const;
    void moveNow (int64_t t);

    int row = 0;      // 0 = View / Now line, 1..4 = event rows
    int col = 1;      // row 0: 0 View, 1 Now; event rows: 0 N, 1 Tun, 2 D, 3 V
    int first = 0;    // first event shown (scrolling)
    int viewNotesOnly = 0; // 0 = ALL EVENTS, 1 = NOTES

    struct Held { int64_t tick; double startMs; int eventTick; int note; };
    std::map<int, Held> held;               // pad -> note being step-entered
    static std::optional<NoteEvent> clipboard;
};

// Step Edit Options window
class StepOptionsScreen : public FieldScreen
{
public:
    explicit StepOptionsScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;

private:
    void drawBackground (LcdScreen& lcd) override;
};

} // namespace rks
