#include "Layout.h"

namespace rks
{

static float num (const juce::var& v) { return (float) (double) v; }

Layout Layout::fromJson (const juce::String& json)
{
    Layout L;
    const auto root = juce::JSON::parse (json);
    L.width = num (root["width"]);
    L.height = num (root["height"]);

    const auto act = root["lcd"]["active"];
    L.lcdActive = juce::Rectangle<float>::leftTopRightBottom (num (act[0]), num (act[1]), num (act[2]), num (act[3]));

    if (auto* arr = root["buttons"].getArray())
        for (const auto& b : *arr)
        {
            Button btn;
            btn.id = b["id"].toString();
            const float x = num (b["x"]), y = num (b["y"]), w = num (b["w"]), h = num (b["h"]);
            btn.r = { x - w / 2, y - h / 2, w, h };
            if (b.hasProperty ("led"))
                btn.led = juce::Point<float> (num (b["led"][0]), num (b["led"][1]));
            L.buttons.push_back (btn);
        }

    const auto pads = root["pads"];
    const float pw = num (pads["size"][0]), ph = num (pads["size"][1]);
    const int padNo[4][4] = { { 13, 14, 15, 16 }, { 9, 10, 11, 12 }, { 5, 6, 7, 8 }, { 1, 2, 3, 4 } };
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
        {
            Pad p;
            p.number = padNo[r][c];
            const float x = num (pads["cols"][c]), y = num (pads["rows"][r]);
            p.r = { x - pw / 2, y - ph / 2, pw, ph };
            L.pads.push_back (p);
        }

    if (auto* arr = root["knobs"].getArray())
        for (const auto& k : *arr)
            L.knobs.push_back ({ k["id"].toString(), { num (k["x"]), num (k["y"]) }, num (k["r"]) });

    const auto w = root["wheel"];
    L.wheelCentre = { num (w["x"]), num (w["y"]) };
    L.wheelRadius = num (w["r"]);

    const auto s = root["slider"];
    L.sliderX = num (s["x"]);
    L.sliderTop = num (s["trackTop"]);
    L.sliderBottom = num (s["trackBottom"]);
    L.capW = num (s["capW"]);
    L.capH = num (s["capH"]);

    // the render reaches beyond the panel (rear edge, front edge, floppy disk): move everything
    // by the left / top margins and make the canvas that much bigger
    const auto c = root["canvas"];
    if (c.isObject())
    {
        const float dx = num (c["left"]), dy = num (c["top"]);
        L.width += dx + num (c["right"]);
        L.height += dy + num (c["bottom"]);
        L.lcdActive.translate (dx, dy);
        for (auto& b : L.buttons)
        {
            b.r.translate (dx, dy);
            if (b.led.has_value())
                b.led = *b.led + juce::Point<float> (dx, dy);
        }
        for (auto& p : L.pads)
            p.r.translate (dx, dy);
        for (auto& k : L.knobs)
            k.c += { dx, dy };
        L.wheelCentre += { dx, dy };
        L.sliderX += dx;
        L.sliderTop += dy;
        L.sliderBottom += dy;
    }
    return L;
}

} // namespace rks
