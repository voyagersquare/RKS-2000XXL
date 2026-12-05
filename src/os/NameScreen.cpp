#include "NameScreen.h"
#include "Machine.h"

namespace rks
{

juce::String NameScreen::clipboard;

namespace
{
const juce::String charset = juce::String::fromUTF8 (
    " ABCDEFGHIJKLMNOPQRSTUVWXYZ\xc4\x8c\xc4\x86\xc4\x90\xc5\xa0\xc5\xbd"      // Č Ć Đ Š Ž
    "abcdefghijklmnopqrstuvwxyz\xc4\x8d\xc4\x87\xc4\x91\xc5\xa1\xc5\xbe"       // č ć đ š ž
    "0123456789-_#&!()+.,'");

// letters printed on the pads (PAD 1 .. PAD 16)
const char* const padLetters[16] = { "AB", "CD", "EF", "GH", "IJ", "KL", "MN", "OP",
                                     "QR", "ST", "UV", "WX", "YZ", "&#", "-!", "()" };
} // namespace

NameScreen::NameScreen (Machine& m, juce::String initialName, int maxLength, std::function<void (const juce::String&)> onDone)
    : Screen (m), done (std::move (onDone))
{
    initialName = initialName.paddedRight (' ', maxLength).substring (0, maxLength);
    for (auto c : initialName)
        chars.add (c);
}

void NameScreen::draw (LcdScreen& lcd)
{
    if (parent != nullptr)
        parent->draw (lcd);

    // window
    const int x = 14, y = 9, w = 220, h = 41;
    lcd.fillRect (x, y, w, h, false);
    lcd.rect (x, y, w, h);
    lcd.fillRect (x, y, w, 10, true);
    lcd.text (x + 3, y, "Name", true);

    lcd.text (x + 4, y + 12, "New name:");
    for (int i = 0; i < chars.size(); ++i)
        lcd.text (x + 4 + (9 + i) * LcdScreen::charW, y + 12, juce::String::charToString (chars[i]), i == cursor);

    lcd.text (x + 4, y + 26, juce::String ("Press PADs or use DATA knob.") + (lowerCase ? " a" : " A"));

    // soft keys
    lcd.fillRect (0, 50, 248, 10, false);
    const char* keys[6] = { "", "COPY", "PASTE", "CANCEL", "ENTER", "" };
    for (int i = 0; i < 6; ++i)
        if (*keys[i] != 0)
        {
            const int kx = i * 41 + 1;
            lcd.fillRect (kx, 50, 40, 10, true);
            const juce::String t (keys[i]);
            lcd.text (kx + (40 - t.length() * LcdScreen::charW) / 2, 50, t, true);
        }
}

void NameScreen::put (juce::juce_wchar c, bool advance)
{
    if (! juce::isPositiveAndBelow (cursor, chars.size()))
        return;
    chars.set (cursor, c);
    if (advance && cursor < chars.size() - 1)
        ++cursor;
}

void NameScreen::onWheel (int steps)
{
    lastPad = -1;
    int idx = charset.indexOfChar (chars[cursor]);
    if (idx < 0) idx = 0;
    idx = (idx + steps) % charset.length();
    if (idx < 0) idx += charset.length();
    put (charset[idx], false);
}

void NameScreen::onCursor (int dx, int)
{
    lastPad = -1;
    cursor = juce::jlimit (0, chars.size() - 1, cursor + dx);
}

void NameScreen::onPad (int padIndex, int, int)
{
    const int p = padIndex % 16;
    const juce::String pair (padLetters[p]);
    auto letter = [&] (int k)
    {
        auto c = pair[k];
        return lowerCase ? juce::CharacterFunctions::toLowerCase (c) : c;
    };

    if (p == lastPad && cursor > 0)
    {
        // same pad again: the other letter of the pair, in the same place
        const auto prev = chars[cursor - 1];
        const bool wasFirst = juce::CharacterFunctions::toUpperCase (prev) == juce::CharacterFunctions::toUpperCase (pair[0]);
        chars.set (cursor - 1, letter (wasFirst ? 1 : 0));
        return;
    }
    lastPad = p;
    put (letter (0), true);
}

bool NameScreen::onButton (const juce::String& id)
{
    if (id == "16_LEVELS") { lastPad = -1; put (' ', true); return true; }
    if (id == "FULL_LEVEL") { lowerCase = ! lowerCase; return true; }
    if (id == "MAIN_SCREEN") return false; // leaves without saving
    if (id.startsWith ("NUM")) { lastPad = -1; put (id.getLastCharacter(), true); return true; }
    return false;
}

void NameScreen::onText (juce::juce_wchar c)
{
    lastPad = -1;
    put (c, true);
}

void NameScreen::onBackspace()
{
    lastPad = -1;
    if (cursor == 0)
        return;
    --cursor;
    chars.remove (cursor);
    chars.add (' ');
}

void NameScreen::onFunction (int f)
{
    juce::String current;
    for (auto c : chars) current += juce::String::charToString (c);

    switch (f)
    {
        case 2: clipboard = current.trimEnd(); break;
        case 3:
            for (int i = 0; i < chars.size(); ++i)
                chars.set (i, i < clipboard.length() ? clipboard[i] : ' ');
            break;
        case 4: machine.closeWindow(); break;
        case 5: confirm(); break;
        default: break;
    }
}

void NameScreen::confirm()
{
    juce::String name;
    for (auto c : chars) name += juce::String::charToString (c);
    name = name.trimEnd();
    auto cb = done;
    machine.closeWindow();
    if (cb && name.isNotEmpty())
        cb (name);
}

} // namespace rks
