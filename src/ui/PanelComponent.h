#pragma once

#include "Layout.h"
#include "os/Machine.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <set>

namespace rks
{

// The front panel: the Blender render as background, plus everything that moves or
// lights up (pressed keys, LEDs, LCD, knob pointers, DATA wheel, slider cap).
class PanelComponent : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       private juce::Timer
{
public:
    explicit PanelComponent (Machine& machine);
    ~PanelComponent() override;

    void paint (juce::Graphics&) override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void modifierKeysChanged (const juce::ModifierKeys&) override;
    void focusLost (FocusChangeType) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    // Ctrl / Alt key combinations (File menu shortcuts); return true when used
    std::function<bool (const juce::KeyPress&)> onShortcut;
    // right click on a pad (0..15 of the current bank): choose a sound for it
    std::function<void (int pad)> onPadRightClick;
    // load a sound file onto pad 0..15 of the current bank
    std::function<void (const juce::File&, int pad)> onLoadSampleToPad;

    float getAspectRatio() const { return layout.width / layout.height; }

private:
    void timerCallback() override;
    bool keypadDigit (int digit, bool shift);   // numeric keypad (SHIFT + digit = mode key)
    juce::Point<float> toPanel (juce::Point<float> p) const;
    juce::Point<float> toPanel (const juce::MouseEvent& e) const { return toPanel (e.position); }
    const Layout::Button* buttonAt (juce::Point<float> p) const;
    int padAt (juce::Point<float> p) const; // 0..15 or -1
    void drawLed (juce::Graphics&, juce::Point<float> c, juce::Colour) const;
    void drawKnob (juce::Graphics&, const Layout::Knob&, float value) const;
    void drawWheel (juce::Graphics&) const;
    void drawSlider (juce::Graphics&) const;

    Machine& machine;
    Layout layout;
    juce::Image panelImage, sliderCapImage, lcdImage;
    uint32_t lcdVersion = 0;
    int lcdContrastShown = -1;

    // interaction state
    enum class Drag { none, button, pad, knob, wheel, slider } drag = Drag::none;
    juce::String dragId;
    int dragPad = -1;
    float dragStartValue = 0, dragStartY = 0, wheelLastAngle = 0, wheelAccum = 0;

    std::set<juce::String> pressedButtons;
    std::set<int> pressedPads;
    std::map<juce::String, float> knobValues { { "REC_GAIN", 0.5f }, { "MAIN_VOLUME", 0.75f } };
    float wheelAngle = 0;         // radians
    float sliderValue = 0.5f;     // 0 (bottom) .. 1 (top)
    std::map<int, bool> padKeysDown;
    bool shiftKeyDown = false;
    std::vector<bool> lastLeds;
    bool repeatKeyDown = false, eraseKeyDown = false;
    std::map<int, bool> fnKeysDown;

    // pads light up when their note plays (pads, MIDI in and sequence playback)
    void updatePadLights();
    juce::Rectangle<int> padBounds (int pad) const;
    std::array<uint32_t, 16> padHitsSeen {};
    std::array<double, 16> padFlashStart {};   // ms, 0 = dark
    int padLightsBank = -1, padLightsProgram = -1;
    static constexpr double padFlashMs = 220.0;
};

} // namespace rks
