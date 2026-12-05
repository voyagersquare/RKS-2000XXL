#pragma once

#include "Screen.h"
#include "engine/Program.h"

namespace rks
{

// PROGRAM mode (SHIFT + 6). First the DRUM 1-4 choice, then the pages on the soft keys:
//   ASSIGN [F1]  pads -> notes, note -> sound, Mode: NORMAL / SIMULT / VEL SW / DCY SW
//   PARAMS [F2]  envelope, filter, tune, voice overlap (+ their OPEN WINDOW windows)
//   DRUM   [F3]  MIDI settings of the sampler's drum
//   PURGE  [F4]  removes the sounds no program uses
//   AUTO   [F5]  auto chromatic assignment (window)
//   PLAY   [F6]  plays the selected note at full velocity
// Pressing the key of the page that is shown goes back to the DRUM 1-4 choice.

// what the program pages share
struct ProgramState
{
    int drum = 0;     // DRUM1..4 being edited
    int pad = 0;      // Pad: 0..63
    int note = 37;    // Note: 35..98
    int page = 0;     // last page (0 ASSIGN, 1 PARAMS, 2 DRUM)
};

class ProgramScreenBase : public FieldScreen
{
public:
    using FieldScreen::FieldScreen;
    int padDrum() const override { return state.drum; }
    void onFunction (int f) override;

    static ProgramState state;
    static void showPage (Machine& m, int page);

protected:
    int pgmIndex() const;
    Program& pgm() const;
    NoteParams& params() const;
    juce::String noteText (int note) const;      // "60/C05", "--/OFF"
    juce::String soundOf (int note) const;       // sound name of a note in this program
    juce::String soundName (int index) const;    // "OFF" or the name
    juce::String pgmText() const;                // " 1-NewPgm-A"
    void wheelProgram (int steps);
    void playNote (int note);
    void standardKeys (LcdScreen& lcd, int page);

    // field builders
    Field number (const juce::String& label, int x, int y, int width, std::function<int()> get,
                  std::function<void (int)> set, int lo, int hi);
    Field param (const juce::String& label, int x, int y, int width, std::atomic<int> NoteParams::* f, int lo, int hi);
    Field choice (const juce::String& label, int x, int y, int width, std::function<int()> get,
                  std::function<void (int)> set, juce::StringArray names);
    Field noteField (const juce::String& label, int x, int y, std::function<int()> get,
                     std::function<void (int)> set, bool allowOff);

    int page = -1;
};

class SelectDrumScreen : public Screen
{
public:
    using Screen::Screen;
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
};

class ProgramAssignScreen : public ProgramScreenBase
{
public:
    explicit ProgramAssignScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onPad (int padIndex, int note, int velocity) override;
    void onOpenWindow() override;
    void onWheel (int steps) override;

private:
    void rebuild();
    int shownMode = -1;
};

class ProgramParamsScreen : public ProgramScreenBase
{
public:
    explicit ProgramParamsScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onPad (int padIndex, int note, int velocity) override;
    void onOpenWindow() override;
};

class DrumSettingsScreen : public ProgramScreenBase
{
public:
    explicit DrumSettingsScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onOpenWindow() override;
};

class PurgeScreen : public ProgramScreenBase
{
public:
    explicit PurgeScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
};

// ---- windows -------------------------------------------------------------

// a framed window with a title over the screen below; CLOSE / DO IT / PLAY keys by subclass
class ProgramWindow : public ProgramScreenBase
{
public:
    ProgramWindow (Machine& m, juce::String title, int x = 10, int w = 228);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    bool animates() const override { return showsVelocity; }

protected:
    void drawBackground (LcdScreen& lcd) override;
    virtual void doIt() {}
    juce::String title;
    int wx, ww;
    std::array<juce::String, 6> keys { "", "", "", "CLOSE", "", "" };
    bool showsVelocity = false; // "Velo:" field showing the last hit
};

class ProgramWindowScreen : public ProgramWindow     // Program name, MIDI program change
{
public:
    explicit ProgramWindowScreen (Machine& m);
    void onFunction (int f) override;
    void onPad (int, int, int) override;
    bool capturesPads() const override { return true; }
};

class DeleteProgramScreen : public ProgramWindow
{
public:
    explicit DeleteProgramScreen (Machine& m);
    void onFunction (int f) override;
    void draw (LcdScreen& lcd) override;
private:
    int target = 0;
};

class DeleteAllProgramsScreen : public ProgramWindow
{
public:
    explicit DeleteAllProgramsScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
protected:
    void doIt() override;
};

class NewProgramScreen : public ProgramWindow
{
public:
    explicit NewProgramScreen (Machine& m);
    void onPad (int, int, int) override;
    bool capturesPads() const override { return true; }
protected:
    void doIt() override;
private:
    juce::String name;
    int pgmChange = 1;
};

class CopyProgramScreen : public ProgramWindow
{
public:
    explicit CopyProgramScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
protected:
    void doIt() override;
private:
    int from = 0, to = 0;
};

class AssignmentViewScreen : public ProgramWindow    // the notes of a pad bank
{
public:
    explicit AssignmentViewScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onCursor (int dx, int dy) override;
    void onPad (int padIndex, int note, int velocity) override;
    void onWheel (int steps) override;
};

class InitPadAssignScreen : public ProgramWindow
{
public:
    explicit InitPadAssignScreen (Machine& m);
protected:
    void doIt() override;
private:
    int master = 0;
};

class CopyNoteParamsScreen : public ProgramWindow
{
public:
    explicit CopyNoteParamsScreen (Machine& m);
protected:
    void doIt() override;
private:
    int fromPgm = 0, fromNote = 37, toPgm = 0, toNote = 37;
};

// Velo >> envelope / Velo/Env >> filter / Velo >> pitch / Mute assign
class NoteParamWindow : public ProgramWindow
{
public:
    enum class Kind { envelope, filter, pitch, mute };
    NoteParamWindow (Machine& m, Kind k);
    void onPad (int padIndex, int note, int velocity) override;
private:
    Kind kind;
};

class AutoChromaticScreen : public ProgramWindow
{
public:
    explicit AutoChromaticScreen (Machine& m);
    void onPad (int padIndex, int note, int velocity) override;
protected:
    void doIt() override;
private:
    int source = 37, originalKey = 60, tune = 0;
    juce::String name;
};

// SHIFT + AFTER: what the NOTE VARIATION slider changes
class NoteVariationAssignScreen : public FieldScreen
{
public:
    explicit NoteVariationAssignScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onPad (int padIndex, int note, int velocity) override;
};

// 16 LEVELS key: what the 16 pads play
class SixteenLevelsScreen : public FieldScreen
{
public:
    explicit SixteenLevelsScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onPad (int padIndex, int note, int velocity) override;
protected:
    void drawBackground (LcdScreen& lcd) override;
};

} // namespace rks
