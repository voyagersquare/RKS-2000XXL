#pragma once

#include "Screen.h"

namespace rks
{

// The Name window, common to all naming fields (sequence, track, program, sound...):
// letters from the DATA wheel, from the pads (the letters printed at the top right of
// each pad: PAD 1 once = A, again = B), 16 LEVELS = space, FULL LEVEL = upper/lower case,
// COPY / PASTE / CANCEL / ENTER on F2..F5. The computer keyboard types directly.
class NameScreen : public Screen
{
public:
    NameScreen (Machine& m, juce::String initialName, int maxLength, std::function<void (const juce::String&)> onDone);

    void draw (LcdScreen& lcd) override;
    void onWheel (int steps) override;
    void onCursor (int dx, int dy) override;
    void onFunction (int f) override;
    void onEnter() override { confirm(); }
    void onPad (int padIndex, int note, int velocity) override;
    bool onButton (const juce::String& id) override;
    bool wantsText() const override { return true; }
    void onText (juce::juce_wchar c) override;
    void onBackspace() override;
    bool capturesPads() const override { return true; }

private:
    void put (juce::juce_wchar c, bool advance);
    void confirm();

    juce::Array<juce::juce_wchar> chars; // fixed length, padded with spaces
    int cursor = 0;
    int lastPad = -1;
    bool lowerCase = false;
    std::function<void (const juce::String&)> done;
    static juce::String clipboard;
};

} // namespace rks
