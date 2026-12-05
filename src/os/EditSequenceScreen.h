#pragma once

#include "Screen.h"

namespace rks
{

// EDIT (main screen F2) with its pages on the soft keys:
//   EVENTS [F1]  Edit: COPY / DURATION / VELOCITY / TRANSPOSE of events in a time range,
//                all notes or one pad (hit the pad), DO IT [F6]
//   BARS   [F2]  copy bars of a sequence into a sequence (inserted, pushing the rest back)
//   TrMOVE [F3]  move a track to another place in the sequence (SELECT, then INSERT)
//   USER   [F5]  main screen settings given to new sequences
class EditSequenceScreen : public FieldScreen
{
public:
    explicit EditSequenceScreen (Machine& m);

    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onPad (int padIndex, int note, int velocity) override;
    bool capturesPads() const override;
    void onWheel (int steps) override;

private:
    enum class Page { events, bars, trMove, user };
    enum class EventEdit { copy, duration, velocity, transpose };

    void rebuild();
    void doEvents();
    void doBars();
    juce::String noteText (int note);

    Page page = Page::events;
    EventEdit edit = EventEdit::copy;

    // EVENTS
    int fromBar = 0, toBar = 1, noteFilter = -1;
    int srcSeq = 0, srcTrack = 0, dstSeq = 0, dstTrack = 0;
    bool merge = false;
    int startBar = 0, copies = 1;
    int valueMode = 0, value = 1;   // ADD, SUB, MULT%, SET
    int transpose = 0;
    int notesField = -1;

    // BARS
    int barsFrom = 0, firstBar = 1, lastBar = 1, barsTo = 0, afterBar = 0, barCopies = 1;

    // TrMOVE
    int moveSeq = 0, moveCursor = 0, movingTrack = -1;
};

} // namespace rks
