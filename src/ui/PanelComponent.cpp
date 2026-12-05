#include "PanelComponent.h"

#include <BinaryData.h>

namespace rks
{
namespace
{
constexpr float wheelStepAngle = juce::MathConstants<float>::twoPi / 36.0f; // 10 degrees per DATA step

struct PadKey { int pad; char key; };
// computer keyboard -> pads, laid out like the 4x4 pad grid
constexpr PadKey padKeys[] = {
    { 12, '1' }, { 13, '2' }, { 14, '3' }, { 15, '4' },
    { 8, 'q' },  { 9, 'w' },  { 10, 'e' }, { 11, 'r' },
    { 4, 'a' },  { 5, 's' },  { 6, 'd' },  { 7, 'f' },
    { 0, 'z' },  { 1, 'x' },  { 2, 'c' },  { 3, 'v' } };

bool keyDown (char c)
{
    return juce::KeyPress::isKeyCurrentlyDown (c)
        || juce::KeyPress::isKeyCurrentlyDown (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) c));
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
    machine.setNoteVariation (sliderValue);
    startTimerHz (30);
}

PanelComponent::~PanelComponent() = default;

juce::Point<float> PanelComponent::toPanel (juce::Point<float> p) const
{
    return { p.x * layout.width / (float) getWidth(), p.y * layout.height / (float) getHeight() };
}

void PanelComponent::timerCallback()
{
    const auto& lcd = machine.getLcd();
    if (lcd.getVersion() != lcdVersion)
    {
        lcdVersion = lcd.getVersion();
        lcdImage = lcd.render (4);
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

    for (const auto& p : layout.pads)
        if (pressedPads.count (p.number - 1) != 0)
        {
            g.setColour (juce::Colours::black.withAlpha (0.28f));
            g.fillRoundedRectangle (p.r.reduced (1.0f), 8.0f);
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
    // drop shadow (light comes from the upper left)
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (capRect.translated (6.0f, 7.0f).expanded (1.0f), 5.0f);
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
        if (onContextMenu)
            onContextMenu (e);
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
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) return true; // ERASE (held)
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

    const auto ch = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
    if (ch == 'n')
        return true; // NOTE REPEAT (held), handled in keyStateChanged
    for (const auto& pk : padKeys)
        if (ch == (juce::juce_wchar) pk.key)
            return true; // handled in keyStateChanged (needs key up as well)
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
    holdKey (keyDown ('n'), repeatKeyDown, "TAP_TEMPO");
    holdKey (juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::deleteKey)
                 || juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::backspaceKey), eraseKeyDown, "ERASE_KEY");

    for (const auto& pk : padKeys)
    {
        const bool down = keyDown (pk.key);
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
