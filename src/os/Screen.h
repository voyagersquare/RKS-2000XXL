#pragma once

#include "lcd/LcdScreen.h"

#include <functional>
#include <vector>

namespace rks
{

class Machine;

// A page of the LCD user interface. Receives the panel controls while it is shown.
class Screen
{
public:
    explicit Screen (Machine& m) : machine (m) {}
    virtual ~Screen() = default;

    virtual void draw (LcdScreen& lcd) = 0;
    virtual void onWheel (int /*steps*/) {}
    virtual void onCursor (int /*dx*/, int /*dy*/) {}
    virtual void onFunction (int /*f 1..6*/) {}
    virtual void onOpenWindow() {}
    virtual void onDigit (int /*0..9*/) {}
    virtual void onEnter() {}
    virtual void onPad (int /*padIndex 0..63*/, int /*note*/, int /*velocity*/) {}
    virtual void onPadUp (int /*padIndex 0..63*/) {}
    // a panel key, before the Machine's own handling; return true to consume it
    virtual bool onButton (const juce::String& /*id*/) { return false; }
    // naming screens: typed characters from the computer keyboard
    virtual bool wantsText() const { return false; }
    virtual void onText (juce::juce_wchar) {}
    virtual void onBackspace() {}
    // true: pads enter data (letters) instead of playing sounds
    virtual bool capturesPads() const { return false; }
    // live screens (meters...): redrawn on every frame, tick() runs before each redraw
    virtual bool animates() const { return false; }
    virtual void tick() {}
    // SHIFT + NOTE VARIATION slider (TRIM: sets St:, End: ...); true = used
    virtual bool onNoteVariationSlider (float /*v01*/) { return false; }
    // the drum the pads play while this screen is shown (-1 = the current track's)
    virtual int padDrum() const { return parent != nullptr ? parent->padDrum() : -1; }
    // SONG mode: PLAY / PLAY START play the current song while this screen is shown
    virtual bool playsSong() const { return parent != nullptr && parent->playsSong(); }

    // a window opened over another screen draws that screen first
    Screen* parent = nullptr;

protected:
    Machine& machine;
};

// Helper for screens made of data fields that the cursor moves between and the
// DATA wheel edits (most MPC screens work like this).
class FieldScreen : public Screen
{
public:
    using Screen::Screen;

    struct Field
    {
        juce::String label;               // printed before the value, e.g. "Sq:"
        int x = 0, y = 0;                 // label position in dots
        int width = 4;                    // value width in characters (highlight box)
        std::function<juce::String()> text;
        std::function<void (int)> wheel;  // DATA wheel steps
        std::function<void (int)> numeric;// value typed with the numeric keys (+ENTER); empty = not numeric
        bool selectable = true;

        int valueX() const { return x + label.length() * LcdScreen::charW; }
    };

    void draw (LcdScreen& lcd) override;
    void onWheel (int steps) override;
    void onCursor (int dx, int dy) override;
    void onDigit (int d) override;
    void onEnter() override;
    // digits typed into a numeric field take effect (before a function key acts on the value)
    void commitTyped();

protected:
    // drawn before the fields (frames, static text)
    virtual void drawBackground (LcdScreen&) {}
    // soft key labels on the bottom line (empty string = no key)
    void drawSoftKeys (LcdScreen& lcd, const std::array<juce::String, 6>& labels);

    std::vector<Field> fields;
    int focus = 0;
    juce::String typed; // digits typed so far
};

// A window with a title bar over the screen below: fields, text lines under them and
// soft keys. F3 / F4 (CANCEL or CLOSE) / F5 (DO IT) call the handlers that are set.
class WindowScreen : public FieldScreen
{
public:
    WindowScreen (Machine& m, juce::String t) : FieldScreen (m), title (std::move (t)) {}
    using FieldScreen::fields;
    using FieldScreen::focus;
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onPad (int padIndex, int note, int velocity) override;
    bool capturesPads() const override;

    std::array<juce::String, 6> keys { "", "", "", "CANCEL", "DO IT", "" };
    juce::StringArray lines;     // text under the fields
    int fieldRows = 0;
    std::vector<int> separators; // dotted lines across the window at these heights
    std::function<void()> doIt, onF2, onF3, onCancel;
    // the field (index) whose value is a name: pads open the Name window for it
    // (-1 = none, -2 = every field)
    int nameField = -1;
    std::function<void()> editName;

protected:
    void drawBackground (LcdScreen& lcd) override;
    void cancel();
    juce::String title;
};

} // namespace rks
