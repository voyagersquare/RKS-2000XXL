#pragma once

#include "Screen.h"
#include "engine/Program.h"

#include <bitset>

namespace rks
{

// MIXER mode (SHIFT + 7). First the DRUM 1-4 choice, then the pages on the soft keys:
//   STEREO [F1]  16 channels of the pad bank: stereo level (bars) and pan
//   INDIV  [F2]  individual output and its level
//   FXsend [F3]  effect send path (M1 M2 R1 R2) and send level
//   SETUP  [F4]  mix sources, Copy pgm mix to drum, FX drum, Master level
//   FXedit [F5]  the program's effects: modules on/off, OPEN WINDOW = the module's parameters
// Pressing the key of the page that is shown goes back to the DRUM 1-4 choice.
// The cursor keys / pads select the channel, SHIFT + pads select several, ALL CH [F6]
// changes all 16 at once; OPEN WINDOW shows all the settings of the channel.

struct MixerState
{
    int drum = 0;
    int page = 0;           // 0 STEREO, 1 INDIV, 2 FXsend, 3 SETUP, 4 FXedit
    int channel = 0;        // 0..15 in the pad bank
    int row = 0;            // 0 = level (bars), 1 = pan / output / path
    bool allChannels = false;
    std::bitset<16> selected;
    int fxSet = 0;          // FXedit Edit: MULTI FX1 .. REVERB 2
    int fxModule = 0;       // 0 DIST 1 FILT 2 MOD 3 ECHO 4 REV 5 MIXER
};

class MixerScreenBase : public FieldScreen
{
public:
    using FieldScreen::FieldScreen;
    int padDrum() const override { return state.drum; }
    void onFunction (int f) override;

    static MixerState state;
    static void showPage (Machine& m, int page);

protected:
    int pgmIndex() const;
    Program& pgm() const;
    int noteForChannel (int ch) const;
    NoteParams& stereoParams (int ch) const;
    NoteParams& indivParams (int ch) const;
    void tabs (LcdScreen& lcd, const juce::String& f6);

    int page = 0;
};

class MixerSelectDrumScreen : public Screen
{
public:
    using Screen::Screen;
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
};

// STEREO / INDIV / FXsend: 16 channel strips
class MixerStripScreen : public MixerScreenBase
{
public:
    MixerStripScreen (Machine& m, int page);
    void draw (LcdScreen& lcd) override;
    void onWheel (int steps) override;
    void onCursor (int dx, int dy) override;
    void onFunction (int f) override;
    void onPad (int padIndex, int note, int velocity) override;
    void onOpenWindow() override;
    void onDigit (int) override {}
    void onEnter() override {}

private:
    int value (int ch, int row) const;
    void change (int ch, int row, int steps);
    juce::String rowText (int ch) const;
};

class MixerSetupScreen : public MixerScreenBase
{
public:
    explicit MixerSetupScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
};

// FXedit: Edit: set, the modules of the set as boxes (inverted = ON)
class FxEditScreen : public MixerScreenBase
{
public:
    explicit FxEditScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onCursor (int dx, int dy) override;
    void onWheel (int steps) override;
    void onFunction (int f) override;
    void onOpenWindow() override;

private:
    bool onEditField = false;
    void toggle();
};

// ---- windows -------------------------------------------------------------

class MixerWindow : public MixerScreenBase
{
public:
    MixerWindow (Machine& m, juce::String title);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;

protected:
    void drawBackground (LcdScreen& lcd) override;
    virtual void doIt() {}
    juce::String title;
    std::array<juce::String, 6> keys { "", "", "", "CLOSE", "", "" };
};

// OPEN WINDOW on a strip page: everything about one channel
class ChannelSettingsScreen : public MixerWindow
{
public:
    explicit ChannelSettingsScreen (Machine& m);
    void onPad (int padIndex, int note, int velocity) override;
private:
    int note = 37;
};

// the parameters of one effect module (0..4) or the Effect Mixer (5)
class EffectWindowScreen : public MixerWindow
{
public:
    EffectWindowScreen (Machine& m, int set, int module);
    ~EffectWindowScreen() override;
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onWheel (int steps) override;

private:
    void rebuild();
    FxSettings& fx() const;
    int set, module, shownType = -1;
    bool solo = false, bypass = false;
};

class CopyEffectScreen : public MixerWindow
{
public:
    CopyEffectScreen (Machine& m, int set);
protected:
    void doIt() override;
private:
    int fromPgm = 0, fromSet = 0, toPgm = 0, toSet = 0;
};

} // namespace rks
