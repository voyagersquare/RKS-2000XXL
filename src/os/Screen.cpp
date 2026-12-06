#include "Screen.h"
#include "Machine.h"

namespace rks
{

void FieldScreen::draw (LcdScreen& lcd)
{
    // a window draws the screen below it first
    if (parent != nullptr)
        parent->draw (lcd);
    else
        lcd.clear();
    drawBackground (lcd);
    for (int i = 0; i < (int) fields.size(); ++i)
    {
        const auto& f = fields[(size_t) i];
        if (f.label.isNotEmpty())
            lcd.text (f.x, f.y, f.label);
        const bool focused = (i == focus) && f.selectable;
        juce::String v = (focused && typed.isNotEmpty()) ? typed : (f.text ? f.text() : juce::String());
        v = v.paddedRight (' ', f.width).substring (0, f.width);
        lcd.text (f.valueX(), f.y, v, focused);
    }
}

void FieldScreen::onWheel (int steps)
{
    typed.clear();
    if (juce::isPositiveAndBelow (focus, (int) fields.size()))
        if (auto& w = fields[(size_t) focus].wheel)
            w (steps);
    machine.requestRedraw();
}

void FieldScreen::onCursor (int dx, int dy)
{
    typed.clear();
    if (fields.empty())
        return;

    const auto& cur = fields[(size_t) focus];
    int best = focus;

    if (dy != 0)
    {
        // nearest selectable field on the next row in that direction, closest in x
        int bestRowDist = 1 << 20, bestXDist = 1 << 20;
        for (int i = 0; i < (int) fields.size(); ++i)
        {
            const auto& f = fields[(size_t) i];
            if (! f.selectable || f.y == cur.y || (f.y - cur.y) * dy < 0)
                continue;
            const int rd = std::abs (f.y - cur.y);
            const int xd = std::abs (f.valueX() - cur.valueX());
            if (rd < bestRowDist || (rd == bestRowDist && xd < bestXDist))
            {
                best = i; bestRowDist = rd; bestXDist = xd;
            }
        }
    }
    else if (dx != 0)
    {
        // next selectable field in reading order
        for (int i = focus + dx; i >= 0 && i < (int) fields.size(); i += dx)
            if (fields[(size_t) i].selectable) { best = i; break; }
    }
    focus = best;
    machine.requestRedraw();
}

void FieldScreen::onDigit (int d)
{
    if (! juce::isPositiveAndBelow (focus, (int) fields.size()) || ! fields[(size_t) focus].numeric)
        return;
    if (typed.length() < 6)
        typed << d;
    machine.requestRedraw();
}

void FieldScreen::onEnter()
{
    if (typed.isNotEmpty() && juce::isPositiveAndBelow (focus, (int) fields.size()))
        if (auto& n = fields[(size_t) focus].numeric)
            n (typed.getIntValue());
    typed.clear();
    machine.requestRedraw();
}

void FieldScreen::commitTyped()
{
    if (typed.isNotEmpty() && juce::isPositiveAndBelow (focus, (int) fields.size()))
        if (auto& n = fields[(size_t) focus].numeric)
            n (typed.getIntValue());
    typed.clear();
}

void FieldScreen::drawSoftKeys (LcdScreen& lcd, const std::array<juce::String, 6>& labels)
{
    // six boxes on the bottom line, one above each F key
    const int y = 50;
    for (int i = 0; i < 6; ++i)
    {
        if (labels[(size_t) i].isEmpty())
            continue;
        const int x0 = i * 41 + 1;
        const int w = 40;
        lcd.fillRect (x0, y, w, 10, true);
        const auto& t = labels[(size_t) i];
        const int tx = x0 + (w - t.length() * LcdScreen::charW) / 2;
        lcd.text (tx, y, t, true);
    }
}

void WindowScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    for (int i = 0; i < lines.size(); ++i)
        lcd.text (6, 10 + 10 * (fieldRows + i), lines[i]);
    for (const int y : separators)
        for (int x = 8; x < 240; x += 2)
            lcd.set (x, y, true);
    lcd.vline (0, 0, 49);
    lcd.vline (247, 0, 49);
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, keys);
}

void WindowScreen::drawBackground (LcdScreen& lcd)
{
    lcd.fillRect (0, 0, 248, 50, false);
    lcd.fillRect (0, 0, 248, 9, true);
    lcd.text ((248 - title.length() * LcdScreen::charW) / 2, 0, title, true);
}

void WindowScreen::onFunction (int f)
{
    if (f == 2 && keys[1].isNotEmpty() && onF2) onF2();
    else if (f == 3 && keys[2].isNotEmpty() && onF3) onF3();
    else if (f == 4 && keys[3].isNotEmpty()) cancel();
    else if (f == 5 && keys[4].isNotEmpty() && doIt) doIt();
}

bool WindowScreen::capturesPads() const
{
    return editName != nullptr && (nameField == -2 || (nameField >= 0 && focus == nameField));
}

void WindowScreen::onPad (int, int, int)
{
    if (capturesPads())
        editName();
}

void WindowScreen::cancel()
{
    if (onCancel) onCancel();
    machine.closeWindow();
}

} // namespace rks
