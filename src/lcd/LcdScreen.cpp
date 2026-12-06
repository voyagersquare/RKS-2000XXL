#include "LcdScreen.h"
#include "LcdFont.h"

namespace rks
{

void LcdScreen::clear()
{
    for (auto& row : px)
        row.reset();
    ++version;
}

void LcdScreen::set (int x, int y, bool on)
{
    if (x < 0 || y < 0 || x >= width || y >= height)
        return;
    px[(size_t) y][(size_t) x] = on;
    ++version;
}

bool LcdScreen::get (int x, int y) const
{
    if (x < 0 || y < 0 || x >= width || y >= height)
        return false;
    return px[(size_t) y][(size_t) x];
}

void LcdScreen::text (int x, int y, const juce::String& s, bool inverted)
{
    int cx = x;
    for (auto ch : s)
    {
        // special glyphs used by the MPC screens
        static constexpr uint8_t quarterNote[lcdfont::glyphH] { 0x00, 0x04, 0x04, 0x04, 0x04, 0x1c, 0x3c, 0x18, 0x00, 0x00 };
        int code = (int) ch;
        const uint8_t* g = nullptr;
        if (code == 0x2669)
            g = quarterNote;
        for (const auto& e : lcdfont::extraGlyphs) // Č Ć Ž Đ Š č ć ž đ š
            if ((int) e.code == code)
                g = e.rows;
        if (g == nullptr)
        {
            if (code < lcdfont::firstChar || code >= lcdfont::firstChar + lcdfont::numChars)
                code = '?';
            g = lcdfont::glyphs[code - lcdfont::firstChar];
        }
        for (int gy = 0; gy < lcdfont::glyphH; ++gy)
            for (int gx = 0; gx < lcdfont::glyphW; ++gx)
            {
                const bool bit = (g[gy] >> (lcdfont::glyphW - 1 - gx)) & 1;
                set (cx + gx, y + gy, bit != inverted);
            }
        cx += charW;
    }
}

void LcdScreen::fillRect (int x, int y, int w, int h, bool on)
{
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            set (xx, yy, on);
}

void LcdScreen::invertRect (int x, int y, int w, int h)
{
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            set (xx, yy, ! get (xx, yy));
}

void LcdScreen::rect (int x, int y, int w, int h)
{
    hline (x, x + w - 1, y);
    hline (x, x + w - 1, y + h - 1);
    vline (x, y, y + h - 1);
    vline (x + w - 1, y, y + h - 1);
}

void LcdScreen::hline (int x0, int x1, int y)
{
    for (int x = x0; x <= x1; ++x)
        set (x, y, true);
}

void LcdScreen::vline (int x, int y0, int y1)
{
    for (int y = y0; y <= y1; ++y)
        set (x, y, true);
}

juce::Image LcdScreen::render (int dotPx, float contrast) const
{
    juce::Image img (juce::Image::ARGB, width * dotPx, height * dotPx, true);
    juce::Graphics g (img);
    contrast = juce::jlimit (0.0f, 1.0f, contrast);
    // dark dots on the yellow-green backlight; less contrast = paler dots and stronger "ghost" dots
    const auto on = juce::Colour (0xff1b2309).interpolatedWith (juce::Colour (0xff7d8f35), 0.65f * (1.0f - contrast));
    const auto off = juce::Colour (0x1b2309).withAlpha (0.03f + 0.10f * (1.0f - contrast));
    const float gap = juce::jmax (0.5f, dotPx * 0.12f);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            g.setColour (px[(size_t) y][(size_t) x] ? on : off);
            g.fillRect ((float) (x * dotPx), (float) (y * dotPx), dotPx - gap, dotPx - gap);
        }
    return img;
}

} // namespace rks
