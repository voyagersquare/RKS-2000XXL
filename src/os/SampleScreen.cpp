#include "SampleScreen.h"
#include "Machine.h"
#include "NameScreen.h"

namespace rks
{

namespace
{
constexpr int meterX = 42, meterW = 200;      // bar area on the LCD
constexpr float meterFloorDb = -64.0f;

int dbToX (float db)
{
    const float v = juce::jlimit (0.0f, 1.0f, (db - meterFloorDb) / -meterFloorDb);
    return meterX + (int) std::round (v * (meterW - 1));
}

double maxTime (Recorder::Mode m) { return m == Recorder::Mode::stereo ? 189.2 : 378.6; } // 32 MB, as a fully expanded unit
} // namespace

SampleScreen::SampleScreen (Machine& m) : FieldScreen (m), rec (m.recorder)
{
    using Source = Recorder::Source;
    using Mode = Recorder::Mode;
    auto& R = rec;

    fields.push_back ({ "Input:", 2, 0, 7,
        [&R] { static const char* n[] = { "ANALOG", "DIGITAL", "PC MIX" }; return juce::String (n[R.source.load()]); },
        [&R] (int d) {
            if (R.getState() != Recorder::State::idle) return;
            const int count = Recorder::pcMixAvailable() ? 3 : 2;
            R.setSource ((Source) juce::jlimit (0, count - 1, R.source.load() + d));
        },
        {} });

    fields.push_back ({ "Mode:", 86, 0, 6,
        [&R] { static const char* n[] = { "STEREO", "MONO L", "MONO R" }; return juce::String (n[R.mode.load()]); },
        [&R] (int d) {
            if (R.getState() != Recorder::State::idle) return;
            R.mode = juce::jlimit (0, 2, R.mode.load() + d);
            R.timeSeconds = juce::jmin (R.timeSeconds, maxTime ((Mode) R.mode.load()));
        },
        {} });

    fields.push_back ({ "Monitor:", 170, 0, 3,
        [&R] { return juce::String ((R.source.load() == (int) Source::pcMix || ! R.monitor.load()) ? "OFF" : "L/R"); },
        [&R] (int d) { R.monitor = d > 0; },
        {} });

    fields.push_back ({ "Threshold:", 2, 10, 3,
        [&R] { return juce::String (R.thresholdDb).paddedLeft (' ', 3); },
        [&R] (int d) { R.thresholdDb = juce::jlimit (-64, 0, R.thresholdDb + d); },
        [&R] (int v) { R.thresholdDb = juce::jlimit (-64, 0, -std::abs (v)); } });

    fields.push_back ({ "Time:", 86, 10, 5,
        [&R] { return juce::String (R.timeSeconds, 1).paddedLeft (' ', 5); },
        [&R, &m] (int d) {
            const double step = m.isShiftHeld() ? 1.0 : 0.1;
            R.timeSeconds = juce::jlimit (0.1, maxTime ((Mode) R.mode.load()), std::round ((R.timeSeconds + d * step) * 10.0) / 10.0);
        },
        [&R] (int v) { R.timeSeconds = juce::jlimit (0.1, maxTime ((Mode) R.mode.load()), v / 10.0); } });

    fields.push_back ({ "Pre-rec:", 158, 10, 3,
        [&R] { return juce::String (R.prerecMs).paddedLeft (' ', 3); },
        [&R] (int d) { R.prerecMs = juce::jlimit (0, 100, R.prerecMs + d); },
        [&R] (int v) { R.prerecMs = juce::jlimit (0, 100, v); } });

    rec.setScreenActive (true);
}

SampleScreen::~SampleScreen()
{
    rec.cancel();
    rec.setScreenActive (false);
}

void SampleScreen::tick()
{
    // the recording has finished: KEEP or RETRY
    if (rec.getState() == Recorder::State::finished)
        if (auto s = rec.takeResult())
            machine.openWindow (std::make_unique<KeepRetryScreen> (machine, std::move (*s)));
}

void SampleScreen::drawMeter (LcdScreen& lcd, int y, const char* label, int channel)
{
    const float lin = rec.readLevel (channel);
    const float db = lin > 0.0f ? juce::Decibels::gainToDecibels (lin) : -100.0f;
    shownDb[channel] = juce::jmax (db, shownDb[channel] - 2.0f); // meter falls back slowly
    peakDb[channel] = juce::jmax (peakDb[channel], db);

    lcd.text (2, y, label);
    // scale: a dot every 8 dB, the bar, the threshold mark, the peak hold
    for (int d = 0; d >= (int) meterFloorDb; d -= 8)
        lcd.set (dbToX ((float) d), y + 9, true);
    if (shownDb[channel] > meterFloorDb)
        lcd.fillRect (meterX, y + 2, dbToX (shownDb[channel]) - meterX + 1, 5, true);
    if (peakDb[channel] > meterFloorDb)
        lcd.vline (dbToX (peakDb[channel]), y + 1, y + 7);
    if (rec.thresholdDb > -64)
    {
        const int tx = dbToX ((float) rec.thresholdDb);
        const bool onBar = lcd.get (tx, y + 4);
        for (int yy = y; yy <= y + 8; ++yy)
            lcd.set (tx, yy, ! onBar || yy < y + 2 || yy > y + 6); // a gap in the bar when it is under the bar
    }
}

void SampleScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.text (86 + 10 * LcdScreen::charW, 10, "s");
    lcd.text (158 + 11 * LcdScreen::charW, 10, "ms");
    lcd.text (2, 20, "LEVEL METER");
    lcd.text (meterX + meterW - 3 * LcdScreen::charW, 20, "0dB");
    drawMeter (lcd, 29, "LEFT :", 0);
    drawMeter (lcd, 39, "RIGHT:", 1);

    lcd.fillRect (0, 50, 248, 10, false);
    switch (rec.getState())
    {
        case Recorder::State::waiting:
            lcd.text (2, 50, "Waiting for input signal...");
            drawSoftKeys (lcd, { "", "", "", "", "CANCEL", "START" });
            break;
        case Recorder::State::recording:
            lcd.text (2, 50, "Recording...");
            drawSoftKeys (lcd, { "", "", "", "", "CANCEL", "STOP" });
            break;
        default:
            // RESET PEAK is wider than one box: it covers F1 and F2
            lcd.fillRect (1, 50, 81, 10, true);
            lcd.text (1 + (81 - 10 * LcdScreen::charW) / 2, 50, "RESET PEAK", true);
            drawSoftKeys (lcd, { "", "", "", "", "", "RECORD" });
            break;
    }
    if (rec.source.load() == (int) Recorder::Source::pcMix && rec.pcMixError().isNotEmpty())
        lcd.text (2, 20, ("PC MIX: " + rec.pcMixError()).substring (0, 40).paddedRight (' ', 40));
}

void SampleScreen::onFunction (int f)
{
    const auto st = rec.getState();
    if (st == Recorder::State::idle)
    {
        if (f == 1 || f == 2) { peakDb[0] = peakDb[1] = -100.0f; }
        else if (f == 6)       rec.arm();
    }
    else if (st == Recorder::State::waiting || st == Recorder::State::recording)
    {
        if (f == 5) rec.cancel();
        else if (f == 6) { if (st == Recorder::State::waiting) rec.startNow(); else rec.stopNow(); }
    }
    machine.requestRedraw();
}

// ------------------------------------------------------------------ KEEP or RETRY
KeepRetryScreen::KeepRetryScreen (Machine& m, Sample recorded) : Screen (m)
{
    name = "sound" + juce::String (m.sampler.getNumSounds() + 1);
    recorded.name = name;
    sample = std::make_shared<Sample> (std::move (recorded));
    // the note of the last pad hit, like the real unit
    auto& pgm = m.sampler.getProgram (m.sampler.drumProgram (m.track().drum));
    note = pgm.padNote[(size_t) juce::jlimit (0, numPads - 1, m.lastPadIndex)];
}

juce::String KeepRetryScreen::noteText() const
{
    if (note < firstDrumNote)
        return "OFF";
    auto& pgm = machine.sampler.getProgram (machine.sampler.drumProgram (machine.track().drum));
    juce::String pad = "---";
    for (int i = 0; i < numPads; ++i)
        if (pgm.padNote[(size_t) i] == note)
        {
            pad = juce::String::charToString ((juce::juce_wchar) ('A' + i / 16)) + juce::String (i % 16 + 1).paddedLeft ('0', 2);
            break;
        }
    return juce::String (note) + "/" + pad;
}

void KeepRetryScreen::draw (LcdScreen& lcd)
{
    if (parent != nullptr)
        parent->draw (lcd);

    const int x = 20, y = 8, w = 208, h = 42;
    lcd.fillRect (x, y, w, h, false);
    lcd.rect (x, y, w, h);
    lcd.fillRect (x, y, w, 10, true);
    lcd.text (x + (w - 13 * LcdScreen::charW) / 2, y, "KEEP or RETRY", true);

    lcd.text (x + 6, y + 14, "Name for new sound:");
    lcd.text (x + 6 + 19 * LcdScreen::charW, y + 14, name.paddedRight (' ', 13).substring (0, 13), focus == 0);
    lcd.text (x + 6, y + 26, "Assign to note:");
    lcd.text (x + 6 + 15 * LcdScreen::charW, y + 26, noteText().paddedRight (' ', 6), focus == 1);

    lcd.fillRect (0, 50, 248, 10, false);
    const char* keys[6] = { "", "RETRY", "", "PLAY", "KEEP", "" };
    for (int i = 0; i < 6; ++i)
        if (*keys[i] != 0)
        {
            const int kx = i * 41 + 1;
            lcd.fillRect (kx, 50, 40, 10, true);
            const juce::String t (keys[i]);
            lcd.text (kx + (40 - t.length() * LcdScreen::charW) / 2, 50, t, true);
        }
}

void KeepRetryScreen::openNameWindow()
{
    auto* self = this;
    machine.openWindow (std::make_unique<NameScreen> (machine, name, 16,
                                                      [self] (const juce::String& n) { self->name = n; }));
}

void KeepRetryScreen::onWheel (int steps)
{
    if (focus == 0)
        openNameWindow();
    else
        note = juce::jlimit (firstDrumNote - 1, firstDrumNote + numDrumNotes - 1, note + steps);
    machine.requestRedraw();
}

void KeepRetryScreen::onCursor (int dx, int dy)
{
    if (dy != 0 || dx != 0)
        focus = juce::jlimit (0, 1, focus + (dy != 0 ? dy : dx));
    machine.requestRedraw();
}

void KeepRetryScreen::onOpenWindow()
{
    if (focus == 0)
        openNameWindow();
}

void KeepRetryScreen::onPad (int, int padNote, int)
{
    if (focus == 0)
        openNameWindow();
    else
        note = padNote;
    machine.requestRedraw();
}

void KeepRetryScreen::onFunction (int f)
{
    auto& M = machine;
    if (f == 4)
    {
        M.sampler.preview (sample);
        return;
    }
    if (f == 2)
    {
        M.sampler.stopPreview();
        M.closeWindow();
        return;
    }
    if (f == 5)
    {
        M.sampler.stopPreview();
        Sample s = *sample;
        s.name = name;
        const int idx = M.sampler.addSound (std::move (s));
        if (idx >= 0 && note >= firstDrumNote)
        {
            auto& pgm = M.sampler.getProgram (M.sampler.drumProgram (M.track().drum));
            if (auto* np = pgm.forNote (note))
                np->sampleIndex = idx;
        }
        M.closeWindow();
    }
}

} // namespace rks
