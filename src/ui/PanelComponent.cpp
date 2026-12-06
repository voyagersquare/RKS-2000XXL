#include "PanelComponent.h"
#include "PhysicalKeys.h"

#include <BinaryData.h>

namespace rks
{
namespace
{
constexpr float wheelStepAngle = juce::MathConstants<float>::twoPi / 36.0f; // 10 degrees per DATA step

using namespace physkeys;

struct PadKey { int pad; int scanCode; };
// computer keyboard -> pads by physical key position, laid out like the 4x4 pad grid:
//   1 2 3 4  -> PAD 13-16        (same keys on Croatian and English keyboards;
//   Q W E R  -> PAD 9-12          the bottom-left key is Y on a Croatian keyboard
//   A S D F  -> PAD 5-8           and Z on an English one)
//   Y X C V  -> PAD 1-4
constexpr PadKey padKeys[] = {
    { 12, k1 }, { 13, k2 }, { 14, k3 }, { 15, k4 },
    { 8, kQ },  { 9, kW },  { 10, kE }, { 11, kR },
    { 4, kA },  { 5, kS },  { 6, kD },  { 7, kF },
    { 0, kZ },  { 1, kX },  { 2, kC },  { 3, kV } };

// keys right of the letters (Croatian letters on a Croatian keyboard)
struct FnKey { int scanCode; const char* id; };
constexpr FnKey fnKeys[] = {
    { kLeftBracket,  "BANK_PREV" },   // Š
    { kRightBracket, "BANK_NEXT" },   // Đ
    { kSemicolon,    "FULL_LEVEL" },  // Č
    { kApostrophe,   "16_LEVELS" },   // Ć
    { kBackslash,    "UNDO_SEQ" } };  // Ž

bool isOurKey (int sc)
{
    for (const auto& pk : padKeys) if (pk.scanCode == sc) return true;
    for (const auto& fk : fnKeys)  if (fk.scanCode == sc) return true;
    return sc == kN;
}
} // namespace

PanelComponent::PanelComponent (Machine& m) : machine (m)
{
    layout = Layout::fromJson (juce::String::fromUTF8 (BinaryData::layout_json, BinaryData::layout_jsonSize));
    panelImage = juce::ImageCache::getFromMemory (BinaryData::panel_png, BinaryData::panel_pngSize);
    sliderCapImage = juce::ImageCache::getFromMemory (BinaryData::slider_cap_png, BinaryData::slider_cap_pngSize);

    setWantsKeyboardFocus (true);
    setOpaque (true);
    machine.setMainVolume (knobValues["MAIN_VOLUME"]);
    machine.setRecGain (knobValues["REC_GAIN"]);
    machine.setNoteVariation (sliderValue);
    startTimerHz (30);
    juce::Component::SafePointer<PanelComponent> safe (this);
    physkeys::watchNumericKeypad ([safe] (int digit, bool shift) { return safe != nullptr && safe->keypadDigit (digit, shift); });
}

PanelComponent::~PanelComponent()
{
    physkeys::stopWatchingNumericKeypad();
}

bool PanelComponent::keypadDigit (int digit, bool shift)
{
    // only while the panel has the keyboard (not in the settings dialogs) and no name is typed
    if (! hasKeyboardFocus (true) || machine.wantsTextInput())
        return false;
    if (digit < 0)
        return true;    // key up / auto-repeat of a keypad key: nothing to do
    const auto id = "NUM" + juce::String (digit);
    const bool addShift = shift && ! machine.isShiftHeld();
    if (addShift)
        machine.buttonDown ("SHIFT");    // SHIFT + numeric key = mode key (TRIM, PROGRAM, MIXER ...)
    pressedButtons.insert (id);
    machine.buttonDown (id);
    machine.buttonUp (id);
    if (addShift)
        machine.buttonUp ("SHIFT");
    repaint();
    juce::Component::SafePointer<PanelComponent> safe (this);
    juce::Timer::callAfterDelay (120, [safe, id] { if (safe) { safe->pressedButtons.erase (id); safe->repaint(); } });
    return true;
}

juce::Point<float> PanelComponent::toPanel (juce::Point<float> p) const
{
    return { p.x * layout.width / (float) getWidth(), p.y * layout.height / (float) getHeight() };
}

void PanelComponent::timerCallback()
{
    const auto& lcd = machine.getLcd();
    if (lcd.getVersion() != lcdVersion || machine.lcdContrast != lcdContrastShown)
    {
        lcdVersion = lcd.getVersion();
        lcdContrastShown = machine.lcdContrast;
        lcdImage = lcd.render (4, machine.lcdContrast / 20.0f);
        const auto sx = (float) getWidth() / layout.width, sy = (float) getHeight() / layout.height;
        repaint (layout.lcdActive.expanded (4).transformedBy (juce::AffineTransform::scale (sx, sy)).getSmallestIntegerContainer());
    }
    // LEDs follow the transport and blink while armed / counting in
    std::vector<bool> leds;
    for (const auto& b : layout.buttons)
        if (b.led.has_value())
            leds.push_back (machine.led (b.id));
    if (leds != lastLeds)
    {
        lastLeds = leds;
        repaint();
    }
    updatePadLights();
    machine.pollDumps();
}

juce::Rectangle<int> PanelComponent::padBounds (int pad) const
{
    const auto sx = (float) getWidth() / layout.width, sy = (float) getHeight() / layout.height;
    for (const auto& p : layout.pads)
        if (p.number - 1 == pad)
            return p.r.expanded (6.0f).transformedBy (juce::AffineTransform::scale (sx, sy)).getSmallestIntegerContainer();
    return {};
}

void PanelComponent::updatePadLights()
{
    auto& sampler = machine.sampler;
    int program = -1;
    {
        // the pads show the program of the current track's drum
        const juce::SpinLock::ScopedTryLockType tl (machine.sequencer.lock);
        if (! tl.isLocked())
            return;
        program = sampler.drumProgram (machine.sequencer.track().drum).load();
    }
    const int bank = machine.padBank;
    auto& pgm = sampler.getProgram (program);
    const bool reset = bank != padLightsBank || program != padLightsProgram;
    padLightsBank = bank;
    padLightsProgram = program;
    const double now = juce::Time::getMillisecondCounterHiRes();

    for (int i = 0; i < 16; ++i)
    {
        const int note = pgm.padNote[(size_t) (bank * 16 + i)].load();
        uint32_t hits = 0;
        for (int d = 0; d < Sampler::numDrums; ++d)
            if (sampler.drumProgram (d).load() == program)
                hits += sampler.noteHitCount (d, note);
        const bool hit = hits != padHitsSeen[(size_t) i];
        padHitsSeen[(size_t) i] = hits;
        if (reset)
        {
            if (padFlashStart[(size_t) i] > 0) repaint (padBounds (i));
            padFlashStart[(size_t) i] = 0;
            continue;
        }
        if (hit)
        {
            padFlashStart[(size_t) i] = now;
            repaint (padBounds (i));
        }
        else if (padFlashStart[(size_t) i] > 0)
        {
            if (now - padFlashStart[(size_t) i] > padFlashMs)
                padFlashStart[(size_t) i] = 0;
            repaint (padBounds (i)); // fading (or the last repaint to dark)
        }
    }
}

// ------------------------------------------------------------------ painting
void PanelComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1c1e));
    g.addTransform (juce::AffineTransform::scale ((float) getWidth() / layout.width, (float) getHeight() / layout.height));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (panelImage, { 0, 0, layout.width, layout.height });

    // LCD
    g.setOpacity (1.0f);
    if (lcdImage.isValid())
        g.drawImage (lcdImage, layout.lcdActive);

    // pressed keys: pushed in (darker) — the render shows them up
    for (const auto& b : layout.buttons)
    {
        if (pressedButtons.count (b.id) != 0 || machine.isLatched (b.id))
        {
            g.setColour (juce::Colours::black.withAlpha (0.30f));
            g.fillRoundedRectangle (b.r.expanded (1.0f), 4.0f);
        }
        if (b.led.has_value() && machine.led (b.id))
            drawLed (g, *b.led, b.id.startsWith ("BANK_") ? juce::Colour (0xff6dff4a) : juce::Colour (0xffff3a22));
    }

    const double now = juce::Time::getMillisecondCounterHiRes();
    for (const auto& p : layout.pads)
    {
        const int i = p.number - 1;
        const bool held = pressedPads.count (i) != 0;
        if (held)
        {
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            g.fillRoundedRectangle (p.r.reduced (1.0f), 8.0f);
        }
        // lit pad: a warm glow while its note plays, fading out
        float light = 0.0f;
        if (juce::isPositiveAndBelow (i, 16) && padFlashStart[(size_t) i] > 0)
            light = (float) juce::jlimit (0.0, 1.0, 1.0 - (now - padFlashStart[(size_t) i]) / padFlashMs);
        if (held)
            light = juce::jmax (light, 0.75f);
        if (light > 0.0f)
        {
            const auto col = juce::Colour (0xffff6a1a);
            const auto r = p.r.reduced (3.0f);
            juce::ColourGradient glow (col.withAlpha (0.70f * light), r.getCentre(),
                                       col.withAlpha (0.30f * light), r.getTopLeft(), true);
            g.setGradientFill (glow);
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (col.brighter (0.4f).withAlpha (0.85f * light));
            g.drawRoundedRectangle (r, 7.0f, 2.0f);
        }
    }

    for (const auto& k : layout.knobs)
        drawKnob (g, k, knobValues[k.id]);

    drawWheel (g);
    drawSlider (g);

    // SHIFT held: a subtle hint on the key
    if (machine.isShiftHeld())
        for (const auto& b : layout.buttons)
            if (b.id == "SHIFT")
            {
                g.setColour (juce::Colours::black.withAlpha (0.30f));
                g.fillRoundedRectangle (b.r.expanded (1.0f), 4.0f);
            }
}

void PanelComponent::drawLed (juce::Graphics& g, juce::Point<float> c, juce::Colour col) const
{
    juce::ColourGradient glow (col.withAlpha (0.65f), c, col.withAlpha (0.0f), c.translated (11.0f, 0.0f), true);
    g.setGradientFill (glow);
    g.fillEllipse (juce::Rectangle<float> (22.0f, 22.0f).withCentre (c));
    g.setColour (col.brighter (0.6f));
    g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (c));
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.fillEllipse (juce::Rectangle<float> (2.0f, 2.0f).withCentre (c.translated (-0.8f, -0.8f)));
}

void PanelComponent::drawKnob (juce::Graphics& g, const Layout::Knob& k, float value) const
{
    const float a = juce::degreesToRadians (-135.0f + 270.0f * value);
    const auto dir = juce::Point<float> (std::sin (a), -std::cos (a));
    const float capR = k.r * 0.62f;
    const auto p0 = k.c + dir * (capR * 0.15f);
    const auto p1 = k.c + dir * (capR * 0.92f);
    g.setColour (juce::Colour (0xff222222).withAlpha (0.85f));
    g.drawLine ({ p0, p1 }, 3.0f);
}

void PanelComponent::drawWheel (juce::Graphics& g) const
{
    // the finger dimple, rotating with the wheel
    const float rr = layout.wheelRadius * 0.55f;
    const auto c = layout.wheelCentre + juce::Point<float> (std::cos (wheelAngle), std::sin (wheelAngle)) * rr;
    const float r = 12.0f;
    juce::ColourGradient dimple (juce::Colour (0xff05080c), c.translated (-3.0f, -3.0f),
                                 juce::Colour (0xff3a4656), c.translated (r, r), true);
    g.setGradientFill (dimple);
    g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c));
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (c), 1.0f);
}

void PanelComponent::drawSlider (juce::Graphics& g) const
{
    const float y = layout.sliderBottom - sliderValue * (layout.sliderBottom - layout.sliderTop);
    const auto capRect = juce::Rectangle<float> (layout.capW, layout.capH).withCentre ({ layout.sliderX, y });
    // drop shadow (light comes from the lower left, low: the shadow falls up and to the right)
    g.setColour (juce::Colours::black.withAlpha (0.38f));
    g.fillRoundedRectangle (capRect.translated (9.0f, -8.0f).expanded (1.0f), 5.0f);
    const auto imgRect = juce::Rectangle<float> (layout.capW + 40.0f, layout.capH + 40.0f).withCentre (capRect.getCentre());
    g.setOpacity (1.0f); // drawImage uses the current colour's alpha
    g.drawImage (sliderCapImage, imgRect);
}

// ------------------------------------------------------------------ hit testing
const Layout::Button* PanelComponent::buttonAt (juce::Point<float> p) const
{
    for (const auto& b : layout.buttons)
        if (b.r.expanded (3.0f).contains (p))
            return &b;
    return nullptr;
}

int PanelComponent::padAt (juce::Point<float> p) const
{
    for (const auto& pad : layout.pads)
        if (pad.r.contains (p))
            return pad.number - 1;
    return -1;
}

// ------------------------------------------------------------------ mouse
void PanelComponent::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (e.mods.isPopupMenu())
    {
        // only a pad has a right-click action: choose the sound it plays
        if (const int pad = padAt (toPanel (e)); pad >= 0 && onPadRightClick)
            onPadRightClick (pad);
        return;
    }

    const auto p = toPanel (e);
    drag = Drag::none;

    for (const auto& k : layout.knobs)
        if (p.getDistanceFrom (k.c) <= k.r + 4.0f)
        {
            drag = Drag::knob;
            dragId = k.id;
            dragStartValue = knobValues[k.id];
            dragStartY = p.y;
            return;
        }

    if (p.getDistanceFrom (layout.wheelCentre) <= layout.wheelRadius)
    {
        drag = Drag::wheel;
        wheelLastAngle = std::atan2 (p.y - layout.wheelCentre.y, p.x - layout.wheelCentre.x);
        wheelAccum = 0;
        return;
    }

    const float sy = layout.sliderBottom - sliderValue * (layout.sliderBottom - layout.sliderTop);
    if (std::abs (p.x - layout.sliderX) < layout.capW / 2 && p.y > layout.sliderTop - 20 && p.y < layout.sliderBottom + 20)
    {
        drag = Drag::slider;
        dragStartValue = sliderValue;
        dragStartY = p.y;
        if (std::abs (p.y - sy) > layout.capH / 2) // clicked the track: jump there
        {
            sliderValue = juce::jlimit (0.0f, 1.0f, (layout.sliderBottom - p.y) / (layout.sliderBottom - layout.sliderTop));
            dragStartValue = sliderValue;
            machine.setNoteVariation (sliderValue);
            repaint();
        }
        return;
    }

    if (const int pad = padAt (p); pad >= 0)
    {
        // velocity from where the pad is hit: centre = hard, edges = softer
        const auto& r = layout.pads[0].r;
        juce::Rectangle<float> padRect;
        for (const auto& pp : layout.pads)
            if (pp.number - 1 == pad) padRect = pp.r;
        const float d = p.getDistanceFrom (padRect.getCentre()) / (r.getWidth() * 0.5f * 1.4142f);
        const int velocity = juce::jlimit (1, 127, (int) std::round (127.0f - 90.0f * d));
        drag = Drag::pad;
        dragPad = pad;
        pressedPads.insert (pad);
        machine.padDown (pad, velocity);
        repaint();
        return;
    }

    if (const auto* b = buttonAt (p))
    {
        drag = Drag::button;
        dragId = b->id;
        pressedButtons.insert (b->id);
        machine.buttonDown (b->id);
        repaint();
    }
}

void PanelComponent::mouseDrag (const juce::MouseEvent& e)
{
    const auto p = toPanel (e);
    switch (drag)
    {
        case Drag::knob:
        {
            const float v = juce::jlimit (0.0f, 1.0f, dragStartValue + (dragStartY - p.y) / 150.0f);
            knobValues[dragId] = v;
            if (dragId == "MAIN_VOLUME") machine.setMainVolume (v);
            if (dragId == "REC_GAIN") machine.setRecGain (v);
            else machine.setRecGain (v);
            repaint();
            break;
        }
        case Drag::wheel:
        {
            const float a = std::atan2 (p.y - layout.wheelCentre.y, p.x - layout.wheelCentre.x);
            float da = a - wheelLastAngle;
            if (da > juce::MathConstants<float>::pi) da -= juce::MathConstants<float>::twoPi;
            if (da < -juce::MathConstants<float>::pi) da += juce::MathConstants<float>::twoPi;
            wheelLastAngle = a;
            wheelAngle += da;
            wheelAccum += da;
            int steps = 0;
            while (wheelAccum >= wheelStepAngle) { wheelAccum -= wheelStepAngle; ++steps; }
            while (wheelAccum <= -wheelStepAngle) { wheelAccum += wheelStepAngle; --steps; }
            if (steps != 0)
                machine.dataWheel (steps); // clockwise = increase
            repaint();
            break;
        }
        case Drag::slider:
        {
            sliderValue = juce::jlimit (0.0f, 1.0f, dragStartValue + (dragStartY - p.y) / (layout.sliderBottom - layout.sliderTop));
            machine.setNoteVariation (sliderValue);
            repaint();
            break;
        }
        case Drag::none: case Drag::button: case Drag::pad: break;
    }
}

void PanelComponent::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::button)
    {
        pressedButtons.erase (dragId);
        machine.buttonUp (dragId);
    }
    else if (drag == Drag::pad)
    {
        pressedPads.erase (dragPad);
        machine.padUp (dragPad);
    }
    drag = Drag::none;
    repaint();
}

void PanelComponent::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto p = toPanel (e);
    for (const auto& k : layout.knobs)
        if (p.getDistanceFrom (k.c) <= k.r + 4.0f)
        {
            const float v = juce::jlimit (0.0f, 1.0f, knobValues[k.id] + w.deltaY * 0.25f);
            knobValues[k.id] = v;
            if (k.id == "MAIN_VOLUME") machine.setMainVolume (v);
            if (k.id == "REC_GAIN") machine.setRecGain (v);
            else machine.setRecGain (v);
            repaint();
            return;
        }

    // anywhere else: the mouse wheel turns the DATA wheel
    wheelAccum += w.deltaY * 8.0f;
    int steps = 0;
    while (wheelAccum >= 1.0f) { wheelAccum -= 1.0f; ++steps; }
    while (wheelAccum <= -1.0f) { wheelAccum += 1.0f; --steps; }
    if (steps == 0 && std::abs (w.deltaY) > 0.0f && ! w.isSmooth)
        steps = w.deltaY > 0 ? 1 : -1;
    if (steps != 0)
    {
        wheelAngle += steps * wheelStepAngle;
        machine.dataWheel (steps);
        repaint();
    }
}

// ------------------------------------------------------------------ keyboard
bool PanelComponent::keyPressed (const juce::KeyPress& key)
{
    auto press = [this] (const juce::String& id)
    {
        pressedButtons.insert (id);
        machine.buttonDown (id);
        machine.buttonUp (id);
        repaint();
        juce::Component::SafePointer<PanelComponent> safe (this);
        juce::Timer::callAfterDelay (120, [safe, id] { if (safe) { safe->pressedButtons.erase (id); safe->repaint(); } });
        return true;
    };

    const int code = key.getKeyCode();

    if (key.getModifiers().isCtrlDown() || key.getModifiers().isAltDown() || code == juce::KeyPress::F12Key)
        return onShortcut != nullptr && onShortcut (key);

    // naming (sequence / track names): type with the computer keyboard, Croatian letters too
    if (machine.wantsTextInput())
    {
        const auto c = key.getTextCharacter();
        if (c >= 32 && c != 127 && ! key.getModifiers().isCtrlDown() && code != juce::KeyPress::tabKey)
        {
            machine.textInput (c);
            repaint();
            return true;
        }
    }

    if (code == juce::KeyPress::leftKey)   return press ("CURSOR_LEFT");
    if (code == juce::KeyPress::rightKey)  return press ("CURSOR_RIGHT");
    if (code == juce::KeyPress::upKey)     return press ("CURSOR_UP");
    if (code == juce::KeyPress::downKey)   return press ("CURSOR_DOWN");
    if (code == juce::KeyPress::returnKey) return press ("ENTER");
    if (code == juce::KeyPress::escapeKey) return press ("MAIN_SCREEN");
    if (code == juce::KeyPress::spaceKey)  return key.getModifiers().isAnyModifierKeyDown() ? true
                                                  : press (machine.sequencer.isPlaying() ? "STOP" : "PLAY");
    if (code == juce::KeyPress::F9Key)     return press ("REC");
    if (code == juce::KeyPress::F10Key)    return press ("OVERDUB");
    if (code == juce::KeyPress::F11Key)    return press ("UNDO_SEQ");
    if (code == juce::KeyPress::deleteKey) return true; // ERASE (held), handled in keyStateChanged
    if (code == juce::KeyPress::backspaceKey)
    {
        if (machine.wantsTextInput()) { machine.textBackspace(); repaint(); }
        return true;                                    // outside of naming: ERASE (held)
    }
    if (code == juce::KeyPress::homeKey)   return press ("PLAY_START");
    if (code == juce::KeyPress::tabKey)    return press ("OPEN_WINDOW");
    if (code == juce::KeyPress::pageUpKey || key.getTextCharacter() == '+')   { machine.dataWheel (1);  wheelAngle += wheelStepAngle; repaint(); return true; }
    if (code == juce::KeyPress::pageDownKey || key.getTextCharacter() == '-') { machine.dataWheel (-1); wheelAngle -= wheelStepAngle; repaint(); return true; }
    for (int i = 0; i < 6; ++i)
        if (code == juce::KeyPress::F1Key + i)
            return press ("F" + juce::String (i + 1));
    for (int i = 0; i < 10; ++i)
        if (code == juce::KeyPress::numberPad0 + i)
            return press ("NUM" + juce::String (i));

    // pads, N and the Š Đ Č Ć Ž keys are handled in keyStateChanged (they need key up too)
    for (int sc : { (int) k1, (int) k2, (int) k3, (int) k4, (int) kQ, (int) kW, (int) kE, (int) kR,
                    (int) kA, (int) kS, (int) kD, (int) kF, (int) kZ, (int) kX, (int) kC, (int) kV,
                    (int) kN, (int) kLeftBracket, (int) kRightBracket, (int) kSemicolon,
                    (int) kApostrophe, (int) kBackslash })
        if (isOurKey (sc) && physkeys::isDown (sc))
            return true;
    return false;
}

bool PanelComponent::keyStateChanged (bool)
{
    bool handled = false;

    // held keys: N = TAP TEMPO / NOTE REPEAT, Delete or Backspace = ERASE
    auto holdKey = [&] (bool down, bool& was, const juce::String& id)
    {
        if (down == was)
            return;
        was = down;
        handled = true;
        if (down) { pressedButtons.insert (id == "ERASE_KEY" ? "ERASE" : id); machine.buttonDown (id); }
        else      { pressedButtons.erase (id == "ERASE_KEY" ? "ERASE" : id); machine.buttonUp (id); }
        repaint();
    };
    // while a name is being typed, letter keys type letters instead of playing pads;
    // Ctrl / Alt combinations are shortcuts, not pads either
    const auto mods = juce::ModifierKeys::getCurrentModifiersRealtime();
    const bool typing = machine.wantsTextInput() || mods.isCtrlDown() || mods.isAltDown();

    holdKey (! typing && physkeys::isDown (kN), repeatKeyDown, "TAP_TEMPO");
    holdKey (juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::deleteKey)
                 || (! typing && juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::backspaceKey)), eraseKeyDown, "ERASE_KEY");

    // Š Đ Č Ć Ž: one press = one button press
    for (const auto& fk : fnKeys)
    {
        const bool down = ! typing && physkeys::isDown (fk.scanCode);
        bool& was = fnKeysDown[fk.scanCode];
        if (down == was)
            continue;
        was = down;
        handled = true;
        if (! down)
            continue;
        juce::String id (fk.id);
        if (id == "BANK_PREV" || id == "BANK_NEXT")
        {
            const int bank = juce::jlimit (0, 3, machine.padBank + (id == "BANK_NEXT" ? 1 : -1));
            id = "BANK_" + juce::String::charToString ((juce::juce_wchar) ('A' + bank));
        }
        pressedButtons.insert (id);
        machine.buttonDown (id);
        machine.buttonUp (id);
        juce::Component::SafePointer<PanelComponent> safe (this);
        juce::Timer::callAfterDelay (120, [safe, id] { if (safe) { safe->pressedButtons.erase (id); safe->repaint(); } });
        repaint();
    }

    for (const auto& pk : padKeys)
    {
        const bool down = ! typing && physkeys::isDown (pk.scanCode);
        bool& was = padKeysDown[pk.pad];
        if (down != was)
        {
            was = down;
            handled = true;
            if (down)
            {
                pressedPads.insert (pk.pad);
                machine.padDown (pk.pad, 100);
            }
            else
            {
                pressedPads.erase (pk.pad);
                machine.padUp (pk.pad);
            }
            repaint();
        }
    }
    return handled;
}

void PanelComponent::focusLost (FocusChangeType)
{
    // release everything that was held on the computer keyboard
    for (auto& [pad, down] : padKeysDown)
        if (down) { down = false; pressedPads.erase (pad); machine.padUp (pad); }
    if (repeatKeyDown) { repeatKeyDown = false; pressedButtons.erase ("TAP_TEMPO"); machine.buttonUp ("TAP_TEMPO"); }
    if (eraseKeyDown)  { eraseKeyDown = false; pressedButtons.erase ("ERASE"); machine.buttonUp ("ERASE_KEY"); }
    for (auto& [sc, down] : fnKeysDown) down = false;
    repaint();
}

void PanelComponent::modifierKeysChanged (const juce::ModifierKeys& mods)
{
    if (mods.isShiftDown() != shiftKeyDown)
    {
        shiftKeyDown = mods.isShiftDown();
        if (shiftKeyDown) machine.buttonDown ("SHIFT");
        else machine.buttonUp ("SHIFT");
        repaint();
    }
}

// ------------------------------------------------------------------ drag & drop of sound files
bool PanelComponent::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".aif") || f.endsWithIgnoreCase (".aiff")
            || f.endsWithIgnoreCase (".flac"))
            return true;
    return false;
}

void PanelComponent::filesDropped (const juce::StringArray& files, int x, int y)
{
    int pad = padAt (toPanel (juce::Point<float> ((float) x, (float) y)));
    if (pad < 0)
        pad = 0;
    // several files dropped on a pad fill the following pads too
    for (const auto& f : files)
    {
        if (pad > 15)
            break;
        if (onLoadSampleToPad)
            onLoadSampleToPad (juce::File (f), pad++);
    }
}

} // namespace rks
