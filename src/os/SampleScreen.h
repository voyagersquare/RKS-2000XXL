#pragma once

#include "Screen.h"
#include "engine/Recorder.h"

namespace rks
{

// SAMPLE mode (SHIFT + 4):
//
//   Input:ANALOG   Mode:STEREO    Monitor:L/R
//   Threshold:-20  Time: 10.0s    Pre-rec:100ms
//   LEVEL METER
//   LEFT :|||||||||||||||||        :    !
//   RIGHT:|||||||||||||            :    !
//   [RESET PEAK]                       [RECORD]
//
// ANALOG = audio interface inputs 1/2, DIGITAL = inputs 3/4, PC MIX = the sound the PC is
// playing (Windows). RECORD waits for the threshold, START starts at once, STOP ends early;
// then the KEEP or RETRY window appears.
class SampleScreen : public FieldScreen
{
public:
    explicit SampleScreen (Machine& m);
    ~SampleScreen() override;

    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    bool animates() const override { return true; }
    void tick() override;

private:
    void drawMeter (LcdScreen& lcd, int y, const char* label, int channel);

    Recorder& rec;
    float shownDb[2] { -100.0f, -100.0f };
    float peakDb[2] { -100.0f, -100.0f };
};

// KEEP or RETRY window, after sampling.
class KeepRetryScreen : public Screen
{
public:
    KeepRetryScreen (Machine& m, Sample recorded);

    void draw (LcdScreen& lcd) override;
    void onWheel (int steps) override;
    void onCursor (int dx, int dy) override;
    void onFunction (int f) override;
    void onOpenWindow() override;
    void onPad (int padIndex, int note, int velocity) override;
    bool capturesPads() const override { return true; }

private:
    void openNameWindow();
    juce::String noteText() const;

    std::shared_ptr<Sample> sample;
    juce::String name;
    int note = 35;   // 34 = OFF
    int focus = 0;   // 0 = name, 1 = note
};

} // namespace rks
