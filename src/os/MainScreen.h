#pragma once

#include "Screen.h"

namespace rks
{

// The MAIN screen (sequence play/record screen):
//
//   Sq:01-Sequence01                 Now:001.01.00
//   ♩:120.0(MAS)    Timing:1/16     Tsig: 4/ 4
//   Count:OFF       Loop: ON        Bars:  2
//   Tr:01-Track01          ON:YES   Pgm:OFF
//    S:DRUM1:OFF NewPgm-A           Velo%:100
//   [STEP][EDIT][TrMUTE][SOLO][Tr -][Tr +]
class MainScreen : public FieldScreen
{
public:
    explicit MainScreen (Machine& m);

    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onOpenWindow() override;

private:
    void drawBackground (LcdScreen& lcd) override;
    void drawFrame (LcdScreen& lcd);
};

// Shown for modes that are not emulated yet.
class PlaceholderScreen : public Screen
{
public:
    PlaceholderScreen (Machine& m, juce::String title) : Screen (m), name (std::move (title)) {}
    void draw (LcdScreen& lcd) override;

private:
    juce::String name;
};

} // namespace rks
