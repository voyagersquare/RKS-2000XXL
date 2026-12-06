#pragma once

#include "Screen.h"

namespace rks
{

// MIDI/SYNC mode (SHIFT + 9): SYNC [F1] (MIDI clock / time code / MMC in and out) and
// MIDIsw [F3] (4 MIDI controllers used as foot switches).
class MidiSyncScreenBase : public FieldScreen
{
public:
    using FieldScreen::FieldScreen;
    void onFunction (int f) override;

protected:
    void drawTabs (LcdScreen& lcd, int page);
};

class SyncScreen : public MidiSyncScreenBase
{
public:
    explicit SyncScreen (Machine& m);
    void draw (LcdScreen& lcd) override;

private:
    int fInExtra = 0, fOutExtra = 0;
};

// DUMP [F2]: a sequence, or all sequences and songs, to another unit as system exclusive (F5 DO IT);
// dumps that come in are loaded when "Receive dumps" is ON
class DumpScreen : public MidiSyncScreenBase
{
public:
    explicit DumpScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    bool animates() const override { return true; }   // the sending count goes down

private:
    int kind = 0, seq = 0, port = 0;
};

class MidiSwScreen : public MidiSyncScreenBase
{
public:
    explicit MidiSwScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
};

// MAIN screen windows: OPEN WINDOW on S: (MIDI Input) and on the MIDI channel (MIDI Output)
std::unique_ptr<Screen> makeMidiInputWindow (Machine& m);
std::unique_ptr<Screen> makeMidiOutputWindow (Machine& m);

} // namespace rks
