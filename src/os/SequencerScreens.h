#pragma once

#include "Screen.h"

namespace rks
{

// Shared look of the pad grid screens: Sq / Now on top, then 4 x 4 names laid out like
// the pads (top row = PAD 13-16), with a label column on the left.
class PadGridScreen : public Screen
{
public:
    using Screen::Screen;
    bool capturesPads() const override { return true; }

protected:
    void drawHeader (LcdScreen& lcd);
    // cell (0..15 = PAD 1..16): text and whether it is shown highlighted
    void drawGrid (LcdScreen& lcd, const juce::String (&labels)[4],
                   const std::function<std::pair<juce::String, bool> (int pad)>& cell);
    void drawKeys (LcdScreen& lcd, const std::array<juce::String, 6>& keys);
};

// TRACK MUTE key: pads turn the tracks of the selected PAD BANK on and off;
// SOLO [F6], then a pad: only that track plays (F6 again cancels).
class TrackMuteScreen : public PadGridScreen
{
public:
    using PadGridScreen::PadGridScreen;
    void draw (LcdScreen& lcd) override;
    void onPad (int padIndex, int note, int velocity) override;
    void onFunction (int f) override;
    bool animates() const override { return true; } // Now: and the bank follow the panel

private:
    bool soloArmed = false;
};

// NEXT SEQ key: the sequence that plays when the current one ends.
class NextSeqScreen : public FieldScreen
{
public:
    explicit NextSeqScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    bool animates() const override { return true; }
};

// NEXT SEQ, PAD [F6]: sequences 1-64 on the pads (bank A = 1-16 ...).
class NextSeqPadScreen : public PadGridScreen
{
public:
    using PadGridScreen::PadGridScreen;
    void draw (LcdScreen& lcd) override;
    void onPad (int padIndex, int note, int velocity) override;
    void onFunction (int f) override;
    bool animates() const override { return true; }
};

// Timing Correct window (OPEN WINDOW on Timing:): Note value, Swing%, Shift timing and
// amount apply to real-time recording; DO IT corrects the notes of the current track
// in the bar range, all notes or the one chosen by hitting a pad.
class TimingCorrectScreen : public FieldScreen
{
public:
    explicit TimingCorrectScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onPad (int padIndex, int note, int velocity) override;
    bool capturesPads() const override { return focus == notesField; }

private:
    void drawBackground (LcdScreen& lcd) override;
    int fromBar = 0, toBar = 1;   // range [fromBar, toBar) in bars
    int noteFilter = -1;          // -1 = ALL
    int notesField = 0;
};

} // namespace rks
