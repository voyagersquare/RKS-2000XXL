#include "MiscScreens.h"
#include "Machine.h"

namespace rks
{

static juce::String two (int v) { return juce::String (v).paddedLeft ('0', 2); }

static void dottedH (LcdScreen& lcd, int x0, int x1, int y)
{
    for (int x = x0; x <= x1; x += 2)
        lcd.set (x, y, true);
}

static FieldScreen::Field label (const juce::String& text, int x, int y)
{
    FieldScreen::Field f;
    f.label = text; f.x = x; f.y = y; f.width = 0; f.selectable = false;
    return f;
}

// the frame of the MISC pages: a tab with the first line, the box under it
static void drawTabFrame (LcdScreen& lcd, int tabWidth)
{
    lcd.hline (0, tabWidth, 0);
    lcd.vline (tabWidth, 0, 11);
    lcd.hline (tabWidth, 247, 11);
    dottedH (lcd, 0, tabWidth - 2, 11);
    lcd.vline (247, 11, 48);
    lcd.hline (0, 247, 48);
    lcd.vline (0, 0, 48);
}

// ================================================================== MISC
MiscScreen::MiscScreen (Machine& m, Page p) : FieldScreen (m), page (p)
{
    auto& q = machine.sequencer;
    switch (page)
    {
        case Page::punch:
        {
            Field mode;
            mode.label = "Auto punch:"; mode.x = 2; mode.y = 1; mode.width = 14;
            mode.text = [&q] { return Sequencer::punchModeNames[q.punchMode]; };
            mode.wheel = [&q] (int d) { q.punchMode = juce::jlimit (0, 2, q.punchMode + d); };
            fields.push_back (mode);
            // the range stays inside the sequence
            q.punchOut = juce::jlimit<int64_t> (0, q.seq().lengthTicks(), q.punchOut);
            q.punchIn = juce::jlimit<int64_t> (0, q.punchOut, q.punchIn);
            addTimeFields (q.punchIn, 50, 23, true);
            fields.push_back (label ("-", 122, 23));
            addTimeFields (q.punchOut, 134, 23, false);
            break;
        }
        case Page::trans:
        {
            Field tr;
            tr.label = "Tr:"; tr.x = 2; tr.y = 1; tr.width = 2;
            tr.text = [&q] { return two (q.transposeTrack + 1); };
            tr.wheel = [&q] (int d) { q.transposeTrack = juce::jlimit (-1, 63, q.transposeTrack + d); };
            tr.numeric = [&q] (int v) { q.transposeTrack = juce::jlimit (0, 64, v) - 1; };
            fields.push_back (tr);
            Field name;
            name.x = 32; name.y = 1; name.width = 17; name.selectable = false;
            name.text = [&q] { return q.transposeTrack < 0 ? juce::String() : "-" + q.seq().tracks[(size_t) q.transposeTrack].name; };
            fields.push_back (name);
            fields.push_back (label ("<Tr:00=ALL>", 166, 1));
            Field amount;
            amount.label = "Transpose amount:"; amount.x = 4; amount.y = 12; amount.width = 3;
            amount.text = [&q] { const int a = q.transposeAmount; return (a > 0 ? "+" : (a < 0 ? "-" : " ")) + juce::String (std::abs (a)).paddedLeft (' ', 2); };
            amount.wheel = [&q] (int d) { q.transposeAmount = juce::jlimit (-12, 12, q.transposeAmount + d); };
            fields.push_back (amount);
            fields.push_back (label ("<except drum tr>", 148, 12));
            fields.push_back (label ("Pressing FIX will change the note data", 8, 24));
            fields.push_back (label ("permanently!!", 8, 34));
            Field from;
            from.label = "Bar:"; from.x = 160; from.y = 36; from.width = 3;
            from.text = [&q] { return juce::String (q.transposeBarFrom + 1).paddedLeft ('0', 3); };
            from.wheel = [&q] (int d) { q.transposeBarFrom = juce::jlimit (0, q.seq().bars - 1, q.transposeBarFrom + d); q.transposeBarTo = juce::jmax (q.transposeBarTo, q.transposeBarFrom); };
            fields.push_back (from);
            Field to;
            to.label = "-"; to.x = 208; to.y = 36; to.width = 3;
            to.text = [&q] { return juce::String (q.transposeBarTo + 1).paddedLeft ('0', 3); };
            to.wheel = [&q] (int d) { q.transposeBarTo = juce::jlimit (q.transposeBarFrom, q.seq().bars - 1, q.transposeBarTo + d); };
            fields.push_back (to);
            break;
        }
        case Page::second:
        {
            Field sq;
            sq.label = "SQ:"; sq.x = 22; sq.y = 10; sq.width = 2;
            sq.text = [&q] { return two (q.secondSeq + 1); };
            sq.wheel = [&q] (int d) { q.secondSeq = juce::jlimit (0, 98, q.secondSeq + d); };
            sq.numeric = [&q] (int v) { q.secondSeq = juce::jlimit (1, 99, v) - 1; };
            fields.push_back (sq);
            Field name;
            name.x = 52; name.y = 10; name.width = 17; name.selectable = false;
            name.text = [&q] { const auto& s = q.sequences[(size_t) q.secondSeq]; return "-" + (s.used ? s.name : juce::String ("(Unused)")); };
            fields.push_back (name);
            fields.push_back (label ("This sequence will play simultaneously", 8, 27));
            fields.push_back (label ("with the active sequence or song.", 8, 36));
            break;
        }
    }
    focus = 0;
}

void MiscScreen::addTimeFields (int64_t& target, int x, int y, bool isIn)
{
    // bar . beat . clock, like Now: on the MAIN screen
    auto& q = machine.sequencer;
    auto visible = [&q, isIn] { return q.punchMode == 2 || (q.punchMode == 0) == isIn; };
    auto clampTime = [&q, &target, isIn]
    {
        target = juce::jlimit<int64_t> (0, q.seq().lengthTicks(), target);
        if (isIn) q.punchOut = juce::jmax (q.punchOut, q.punchIn);
        else      q.punchIn = juce::jmin (q.punchIn, q.punchOut);
    };
    for (int k = 0; k < 3; ++k)
    {
        Field f;
        f.label = k == 0 ? juce::String() : juce::String ("."); f.x = x + (k == 0 ? 0 : (k == 1 ? 18 : 36)); f.y = y;
        f.width = k == 0 ? 3 : 2;
        f.text = [&q, &target, k, visible]
        {
            if (! visible()) return juce::String();
            const auto& s = q.seq();
            const int beat = Sequencer::ppq * 4 / juce::jmax (1, s.tsigDen);
            const int64_t bar = target / s.ticksPerBar(), in = target % s.ticksPerBar();
            if (k == 0) return juce::String (bar + 1).paddedLeft ('0', 3);
            if (k == 1) return juce::String (in / beat + 1).paddedLeft ('0', 2);
            return juce::String (in % beat).paddedLeft ('0', 2);
        };
        f.wheel = [&q, &target, k, clampTime, visible] (int d)
        {
            if (! visible()) return;
            const auto& s = q.seq();
            const int beat = Sequencer::ppq * 4 / juce::jmax (1, s.tsigDen);
            target += (int64_t) d * (k == 0 ? s.ticksPerBar() : (k == 1 ? beat : 1));
            clampTime();
        };
        fields.push_back (f);
    }
    // the IN / OUT caption over the time
    fields.push_back (label (isIn ? "IN" : "OUT", x + 18, y - 10));
}

void MiscScreen::draw (LcdScreen& lcd)
{
    auto& q = machine.sequencer;
    FieldScreen::draw (lcd);
    juce::String f6;
    switch (page)
    {
        case Page::punch:
        {
            drawTabFrame (lcd, 154);
            // the range over the length of the sequence
            const double len = (double) juce::jmax<int64_t> (1, q.seq().lengthTicks());
            const int x0 = 30, w = 188, y = 38;
            lcd.rect (x0, y, w, 5);
            const bool showIn = q.punchMode != 1, showOut = q.punchMode != 0;
            const int a = x0 + (showIn ? (int) (w * q.punchIn / len) : 0);
            const int b = x0 + (showOut ? (int) (w * juce::jmin<double> (len, (double) q.punchOut) / len) : w);
            for (int xx = a; xx < b; ++xx)
                for (int yy = y + 1; yy < y + 4; ++yy)
                    if (((xx + yy) & 1) == 0) lcd.set (xx, yy, true);
            for (const int mx : { showIn ? a : -1, showOut ? b : -1 })
                if (mx >= 0)
                    for (int r = 0; r < 3; ++r)
                        lcd.hline (mx - 2 + r, mx + 2 - r, y - 4 + r);   // a small down arrow
            f6 = q.autoPunch ? "OFF" : "TurnON";
            break;
        }
        case Page::trans:
            drawTabFrame (lcd, 160);
            dottedH (lcd, 1, 246, 22);
            f6 = "FIX";
            break;
        case Page::second:
            lcd.rect (0, 0, 248, 49);
            dottedH (lcd, 1, 246, 24);
            f6 = q.secondSeqOn ? "OFF" : "TurnON";
            break;
    }
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "PUNCH", "TRANS", "2ndSEQ", "", "", f6 });
    const int p = (int) page, x0 = p * 41 + 1;
    const juce::String t = p == 0 ? "PUNCH" : (p == 1 ? "TRANS" : "2ndSEQ");
    lcd.fillRect (x0, 50, 40, 10, false);
    lcd.rect (x0, 50, 40, 10);
    lcd.text (x0 + (40 - t.length() * LcdScreen::charW) / 2, 50, t);
}

void MiscScreen::onFunction (int f)
{
    auto& q = machine.sequencer;
    if (f >= 1 && f <= 3)
    {
        machine.showScreen (std::make_unique<MiscScreen> (machine, (Page) (f - 1)));
        return;
    }
    if (f != 6)
        return;
    switch (page)
    {
        case Page::punch:  q.autoPunch = ! q.autoPunch; break;
        case Page::trans:  if (! q.isPlaying()) q.fixTranspose(); break;
        case Page::second: q.secondSeqOn = ! q.secondSeqOn; break;
    }
    machine.requestRedraw();
}

// ================================================================== OTHER
OtherScreen::OtherScreen (Machine& m, Page p) : FieldScreen (m), page (p)
{
    auto& M = machine;
    if (page == Page::others)
    {
        Field tap;
        tap.label = "Tap averaging:"; tap.x = 16; tap.y = 6; tap.width = 1;
        tap.text = [&M] { return juce::String (M.sequencer.tapAveraging); };
        tap.wheel = [&M] (int d) { M.sequencer.tapAveraging = juce::jlimit (2, 4, M.sequencer.tapAveraging + d); };
        tap.numeric = [&M] (int v) { M.sequencer.tapAveraging = juce::jlimit (2, 4, v); };
        fields.push_back (tap);
        Field contrast;
        contrast.label = "Contrast:"; contrast.x = 16; contrast.y = 26; contrast.width = 2;
        contrast.text = [&M] { return juce::String (M.lcdContrast).paddedLeft (' ', 2); };
        contrast.wheel = [&M] (int d) { M.lcdContrast = juce::jlimit (0, 20, M.lcdContrast + d); };
        contrast.numeric = [&M] (int v) { M.lcdContrast = juce::jlimit (0, 20, v); };
        fields.push_back (contrast);
    }
}

void OtherScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    juce::String f6;
    switch (page)
    {
        case Page::others:
            lcd.rect (0, 0, 248, 49);
            dottedH (lcd, 1, 246, 18);
            break;
        case Page::init:
            lcd.rect (0, 0, 248, 49);
            lcd.text (12, 10, "Initialize ALL PARAMETERS");
            lcd.text (12, 30, "Pressing DO IT will initialize!!");
            f6 = "DO IT";
            break;
        case Page::ver:
        {
            lcd.rect (0, 0, 248, 49);
            const juce::String a = "RKS-2000XXL";
            const juce::String b = juce::String ("Operating system:") + JUCE_APPLICATION_VERSION_STRING;
            const juce::String c = juce::String (__DATE__);
            lcd.text ((248 - a.length() * LcdScreen::charW) / 2, 8, a);
            lcd.text ((248 - b.length() * LcdScreen::charW) / 2, 20, b);
            lcd.text ((248 - c.length() * LcdScreen::charW) / 2, 30, c);
            break;
        }
    }
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "OTHERS", "INIT", "VER.", "", "", f6 });
    const int p = (int) page, x0 = p * 41 + 1;
    const juce::String t = p == 0 ? "OTHERS" : (p == 1 ? "INIT" : "VER.");
    lcd.fillRect (x0, 50, 40, 10, false);
    lcd.rect (x0, 50, 40, 10);
    lcd.text (x0 + (40 - t.length() * LcdScreen::charW) / 2, 50, t);
}

void OtherScreen::onFunction (int f)
{
    if (f >= 1 && f <= 3)
        machine.showScreen (std::make_unique<OtherScreen> (machine, (Page) (f - 1)));
    else if (f == 6 && page == Page::init)
    {
        machine.initAllParameters();
        machine.showScreen (std::make_unique<OtherScreen> (machine, Page::others));
    }
}

} // namespace rks
