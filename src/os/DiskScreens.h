#pragma once

#include "Screen.h"

#include <juce_core/juce_core.h>

namespace rks
{

// The disk: a folder on the PC holds what the MPC2000XL keeps on its floppy / hard disk
// (.SND .PGM .APS .MID .ALL, and .WAV). LOAD = SHIFT + 3, SAVE = SHIFT + ENTER.
namespace disk
{
juce::File root();                    // the disk folder (Documents/RKS-2000XXL/DISK by default)
void setRoot (const juce::File& folder);
juce::File currentDirectory();
}

class LoadScreen : public FieldScreen
{
public:
    explicit LoadScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onOpenWindow() override;

    static juce::String message;      // the result of the last load / save, shown on the screen

private:
    void refresh();
    void open();                      // a folder: go in; a file: its LOAD window
    juce::Array<juce::File> entries;  // ".." first, then folders, then files
};

class SaveScreen : public FieldScreen
{
public:
    explicit SaveScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onPad (int padIndex, int note, int velocity) override;
    bool capturesPads() const override { return focus == 2; }

private:
    juce::String defaultName() const;
    void save (bool overwrite);
    juce::String name;
    int lastType = -1, lastItem = -1;
};

} // namespace rks
