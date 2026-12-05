#pragma once

#include <juce_graphics/juce_graphics.h>
#include <optional>
#include <vector>

namespace rks
{

// Positions of all panel controls, read from design/layout.json (the same file the
// Blender model is built from), in reference pixels (1458 x 1111).
struct Layout
{
    struct Button
    {
        juce::String id;
        juce::Rectangle<float> r;
        std::optional<juce::Point<float>> led;
    };
    struct Pad
    {
        int number = 1; // PAD 1..16
        juce::Rectangle<float> r;
    };
    struct Knob
    {
        juce::String id;
        juce::Point<float> c;
        float r = 0;
    };

    float width = 1458, height = 1111;
    juce::Rectangle<float> lcdActive;
    std::vector<Button> buttons;
    std::vector<Pad> pads;
    std::vector<Knob> knobs;
    juce::Point<float> wheelCentre;
    float wheelRadius = 96;
    float sliderX = 0, sliderTop = 0, sliderBottom = 0, capW = 0, capH = 0;

    static Layout fromJson (const juce::String& json);
};

} // namespace rks
