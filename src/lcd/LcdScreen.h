#pragma once

#include <juce_graphics/juce_graphics.h>
#include <array>
#include <bitset>

namespace rks
{

// 248 x 60 dot-matrix LCD frame buffer, as on the MPC2000XL.
class LcdScreen
{
public:
    static constexpr int width = 248;
    static constexpr int height = 60;
    static constexpr int charW = 6;
    static constexpr int lineH = 10;

    void clear();
    void set (int x, int y, bool on);
    bool get (int x, int y) const;

    // Draws text with the 6x10 font. x,y in dots (top-left).
    void text (int x, int y, const juce::String& s, bool inverted = false);
    // Text on a character grid (col 0..41, row 0..5)
    void textAt (int col, int row, const juce::String& s, bool inverted = false)
    { text (col * charW, row * lineH, s, inverted); }

    void fillRect (int x, int y, int w, int h, bool on);
    void invertRect (int x, int y, int w, int h);
    void rect (int x, int y, int w, int h);
    void hline (int x0, int x1, int y);
    void vline (int x, int y0, int y1);

    // Renders the dots into `img` (ARGB, transparent where off) at `dotPx` pixels per dot.
    // `contrast` 0..1 (OTHER > Contrast; 0.5 = normal)
    juce::Image render (int dotPx, float contrast = 0.5f) const;

    uint32_t getVersion() const noexcept { return version; }

private:
    std::array<std::bitset<width>, height> px;
    uint32_t version = 1;
};

} // namespace rks
