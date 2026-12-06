#include "TrimScreens.h"
#include "Machine.h"
#include "NameScreen.h"
#include "engine/SoundEdit.h"

namespace rks
{

TrimState TrimScreenBase::state;

namespace
{
const juce::StringArray playXNames { "ALL", "ZONE", "BEFOR ST", "BEFOR TO", "AFTR END" };

int endOf (const Sample& s) { return s.end > 0 ? s.end : s.numFrames(); }

// loop_1 -> loop_2, KICK -> KICK1
juce::String nextName (const juce::String& n)
{
    int i = n.length();
    while (i > 0 && juce::CharacterFunctions::isDigit (n[i - 1]))
        --i;
    if (i == n.length())
        return (n.substring (0, 15) + "1");
    const auto num = juce::String (n.substring (i).getIntValue() + 1);
    return n.substring (0, juce::jmin (i, 16 - num.length())) + num;
}

juce::String baseName (const juce::String& n, const char* suffix)
{
    return n.substring (0, 14).paddedRight ('_', 14) + suffix;
}

void centreText (LcdScreen& lcd, int y, const juce::String& t, int x0 = 0, int w = 248)
{
    lcd.text (x0 + (w - t.length() * LcdScreen::charW) / 2, y, t);
}

// St / End / To / loop End with Smpl Lngth (Loop Lngth) VARI or FIX
void setStart (Sample& s, int v, bool fix)
{
    const int end = endOf (s);
    if (fix)
    {
        const int len = end - s.start;
        s.start = juce::jlimit (0, s.numFrames() - len, v);
        s.end = s.start + len;
    }
    else
        s.start = juce::jlimit (0, end - 1, v);
}

void setEnd (Sample& s, int v, bool fix)
{
    if (fix)
    {
        const int len = endOf (s) - s.start;
        s.end = juce::jlimit (len, s.numFrames(), v);
        s.start = s.end - len;
    }
    else
        s.end = juce::jlimit (s.start + 1, s.numFrames(), v);
}

void setLoopTo (Sample& s, int v, bool fix)
{
    if (fix)
    {
        const int len = endOf (s) - s.loopTo;
        s.loopTo = juce::jlimit (0, s.numFrames() - len, v);
        s.end = s.loopTo + len;
    }
    else
        s.loopTo = juce::jlimit (0, endOf (s) - 1, v);
}

void setLoopEnd (Sample& s, int v, bool fix)
{
    if (fix)
    {
        const int len = endOf (s) - s.loopTo;
        s.end = juce::jlimit (len, s.numFrames(), v);
        s.loopTo = s.end - len;
    }
    else
        s.end = juce::jlimit (s.loopTo + 1, s.numFrames(), v);
}

juce::String sizeText (const Sample& s)
{
    return juce::String ((s.numFrames() * s.data.getNumChannels() * 2 + 1023) / 1024) + "kbytes";
}
} // namespace

// ============================================================== base
void TrimScreenBase::showPage (Machine& m, int p)
{
    state.page = juce::jlimit (0, 3, p);
    switch (state.page)
    {
        case 1: m.showScreen (std::make_unique<LoopScreen> (m)); break;
        case 2: m.showScreen (std::make_unique<ZoneScreen> (m)); break;
        case 3: m.showScreen (std::make_unique<SoundParamsScreen> (m)); break;
        default: m.showScreen (std::make_unique<TrimScreen> (m)); break;
    }
}

SamplePtr TrimScreenBase::sound() const
{
    const int n = machine.sampler.getNumSounds();
    state.sound = juce::jlimit (0, juce::jmax (0, n - 1), state.sound);
    return machine.sampler.getSound (state.sound);
}

void TrimScreenBase::edit (const std::function<void (Sample&)>& fn)
{
    machine.sampler.editSound (state.sound, fn);
}

void TrimScreenBase::ensureZones()
{
    auto s = sound();
    if (s == nullptr)
        return;
    const void* d = s->data.getReadPointer (0);
    if (state.zonesForSound != state.sound || state.zonesForData != d || (int) state.zones.size() != state.zoneCount)
    {
        state.zones = soundedit::equalZones (*s, state.zoneCount);
        state.zonesForSound = state.sound;
        state.zonesForData = d;
    }
    state.zone = juce::jlimit (0, (int) state.zones.size() - 1, state.zone);
}

std::pair<int, int> TrimScreenBase::section() const
{
    auto s = sound();
    if (s == nullptr)
        return { 0, 0 };
    if (state.page == 2)
    {
        const_cast<TrimScreenBase*> (this)->ensureZones();
        return state.zones[(size_t) state.zone];
    }
    return { s->start, endOf (*s) };
}

void TrimScreenBase::playX()
{
    auto s = sound();
    if (s == nullptr)
        return;
    auto p = withNewSettings (s);
    p->loop = false;
    switch (state.playX)
    {
        case 0: p->start = 0; p->end = s->numFrames(); break;
        case 1: { ensureZones(); const auto z = state.zones[(size_t) state.zone]; p->start = z.first; p->end = z.second; break; }
        case 2: p->start = 0; p->end = s->start; break;
        case 3: p->start = 0; p->end = s->loopTo; break;
        case 4: p->start = endOf (*s); p->end = s->numFrames(); break;
        default: break;
    }
    if (p->end - p->start >= 2)
        machine.sampler.preview (p);
}

void TrimScreenBase::stepSound (int steps)
{
    auto& smp = machine.sampler;
    const int n = smp.getNumSounds();
    if (n == 0)
        return;
    std::vector<int> order ((size_t) n);
    for (int i = 0; i < n; ++i) order[(size_t) i] = i;
    if (state.sortMode != 0)
    {
        std::vector<SamplePtr> snd;
        for (int i = 0; i < n; ++i) snd.push_back (smp.getSound (i));
        std::stable_sort (order.begin(), order.end(), [&] (int a, int b)
        {
            const auto& x = *snd[(size_t) a];
            const auto& y = *snd[(size_t) b];
            if (state.sortMode == 1)
                return x.numFrames() * x.data.getNumChannels() < y.numFrames() * y.data.getNumChannels();
            return x.name.compareIgnoreCase (y.name) < 0;
        });
    }
    const int pos = (int) (std::find (order.begin(), order.end(), state.sound) - order.begin());
    state.sound = order[(size_t) juce::jlimit (0, n - 1, pos + steps)];
}

FieldScreen::Field TrimScreenBase::soundField (int x, int y, int width)
{
    Field f;
    f.label = "Snd:"; f.x = x; f.y = y; f.width = width;
    f.text = [this]
    {
        auto s = sound();
        return s == nullptr ? juce::String ("(no sound)") : s->name.paddedRight (' ', 16) + (s->isStereo() ? " (ST)" : "");
    };
    f.wheel = [this] (int st) { stepSound (st); };
    return f;
}

FieldScreen::Field TrimScreenBase::playXField (int x, int y)
{
    Field f;
    f.label = "PLAY X:"; f.x = x; f.y = y; f.width = 8;
    f.text = [] { return playXNames[state.playX]; };
    f.wheel = [] (int st) { state.playX = juce::jlimit (0, playXNames.size() - 1, state.playX + st); };
    return f;
}

FieldScreen::Field TrimScreenBase::frameField (const juce::String& label, int x, int y,
                                               std::function<int (const Sample&)> get, std::function<void (Sample&, int)> set)
{
    Field f;
    f.label = label; f.x = x; f.y = y; f.width = 8;
    f.text = [this, get] { auto s = sound(); return s == nullptr ? juce::String() : juce::String (get (*s)).paddedLeft (' ', 8); };
    f.wheel = [this, get, set] (int st)
    {
        auto s = sound();
        if (s == nullptr) return;
        // coarse steps (a dot of the wave); SHIFT: one frame
        const int step = machine.isShiftHeld() ? 1 : juce::jmax (1, s->numFrames() / 496);
        const int v = get (*s) + st * step;
        edit ([&] (Sample& smp) { set (smp, v); });
    };
    f.numeric = [this, set] (int v) { if (sound() != nullptr) edit ([&] (Sample& smp) { set (smp, v); }); };
    return f;
}

bool TrimScreenBase::onNoteVariationSlider (float v01)
{
    auto s = sound();
    if (s == nullptr || std::find (frameFields.begin(), frameFields.end(), focus) == frameFields.end())
        return false;
    typed.clear();
    if (auto& n = fields[(size_t) focus].numeric)
        n ((int) std::lround (v01 * s->numFrames()));
    return true;
}

void TrimScreenBase::drawWave (LcdScreen& lcd, int x, int y, int w, int h, int from, int to, int selA, int selB, int marker)
{
    auto s = sound();
    if (s == nullptr || to <= from)
        return;
    const int ch = (state.view == 1 && s->isStereo()) ? 1 : 0;
    const float* d = s->data.getReadPointer (ch);
    const int n = s->numFrames();
    const int mid = y + h / 2;
    for (int col = 0; col < w; ++col)
    {
        const int a = from + (int) ((int64_t) (to - from) * col / w);
        const int b = juce::jmax (a + 1, from + (int) ((int64_t) (to - from) * (col + 1) / w));
        float lo = 0.0f, hi = 0.0f;
        const int stride = juce::jmax (1, (b - a) / 256);
        bool any = false;
        for (int i = a; i < b; i += stride)
            if (i >= 0 && i < n)
            {
                lo = juce::jmin (lo, d[i]);
                hi = juce::jmax (hi, d[i]);
                any = true;
            }
        if (any)
        {
            const int y0 = juce::jlimit (y, y + h - 1, mid - (int) std::lround (hi * (h / 2)));
            const int y1 = juce::jlimit (y, y + h - 1, mid - (int) std::lround (lo * (h / 2)));
            lcd.vline (x + col, y0, y1);
        }
        if (b > selA && a < selB)
            lcd.invertRect (x + col, y, 1, h);
        if (marker >= a && marker < b)
            for (int yy = y; yy < y + h; yy += 2)
                lcd.set (x + col, yy, ! lcd.get (x + col, yy));
    }
}

void TrimScreenBase::drawWindowFrame (LcdScreen& lcd, const juce::String& title, int x, int w)
{
    lcd.fillRect (x, 0, w, 50, false);
    lcd.rect (x, 0, w, 50);
    lcd.fillRect (x, 0, w, 9, true);
    lcd.text (x + (w - title.length() * LcdScreen::charW) / 2, 0, title, true);
}

void TrimScreenBase::drawCommon (LcdScreen& lcd, const std::array<juce::String, 6>& keys)
{
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, keys);
    if (juce::isPositiveAndBelow (page, 4))
    {
        const int x0 = page * 41 + 1;
        lcd.fillRect (x0, 50, 40, 10, false);
        lcd.rect (x0, 50, 40, 10);
        lcd.text (x0 + (40 - keys[(size_t) page].length() * LcdScreen::charW) / 2, 50, keys[(size_t) page]);
    }
    if (juce::Time::getMillisecondCounterHiRes() - state.sortShownAt < 1500.0)
    {
        const juce::String t = juce::String ("Sound sort: ") + (state.sortMode == 0 ? "MEMORY" : state.sortMode == 1 ? "SIZE" : "NAME");
        const int w = t.length() * LcdScreen::charW + 12;
        lcd.fillRect ((248 - w) / 2, 18, w, 14, false);
        lcd.rect ((248 - w) / 2, 18, w, 14);
        centreText (lcd, 20, t);
    }
}

void TrimScreenBase::onFunction (int f)
{
    if (f >= 1 && f <= 4)
    {
        if (f - 1 == page)
        {
            state.sortMode = (state.sortMode + 1) % 3;   // the same key again: sound order
            state.sortShownAt = juce::Time::getMillisecondCounterHiRes();
        }
        else
            showPage (machine, f - 1);
    }
    else if (f == 5 && page != 3 && sound() != nullptr)
        machine.openWindow (std::make_unique<EditSoundScreen> (machine, page == 2));
    else if (f == 6)
        playX();
}

// ============================================================== TRIM
TrimScreen::TrimScreen (Machine& m) : TrimScreenBase (m)
{
    page = 0;
    fields.push_back (soundField (0, 0, 21));
    fields.push_back (playXField (150, 0));
    addFrameField (frameField ("St:", 8, 10, [] (const Sample& s) { return s.start; },
                               [] (Sample& s, int v) { setStart (s, v, state.fixLength); }));
    addFrameField (frameField ("End:", 98, 10, [] (const Sample& s) { return endOf (s); },
                               [] (Sample& s, int v) { setEnd (s, v, state.fixLength); }));
    Field view;
    view.label = "View:"; view.x = 186; view.y = 10; view.width = 5;
    view.text = [this] { auto s = sound(); return (s != nullptr && s->isStereo()) ? juce::String (state.view == 0 ? "LEFT" : "RIGHT") : juce::String(); };
    view.wheel = [] (int st) { state.view = st > 0 ? 1 : 0; };
    fields.push_back (view);
}

void TrimScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    if (auto s = sound())
        drawWave (lcd, 0, 20, 248, 29, 0, s->numFrames(), s->start, endOf (*s));
    drawCommon (lcd, { "TRIM", "LOOP", "ZONE", "PARAMS", "EDIT", "PLAY X" });
}

void TrimScreen::onOpenWindow()
{
    if (sound() == nullptr) return;
    if (focus == 0) machine.openWindow (std::make_unique<SoundWindowScreen> (machine));
    else if (focus == 2) machine.openWindow (std::make_unique<TrimFineScreen> (machine, TrimFineScreen::Kind::start));
    else if (focus == 3) machine.openWindow (std::make_unique<TrimFineScreen> (machine, TrimFineScreen::Kind::end));
}

// ============================================================== LOOP
LoopScreen::LoopScreen (Machine& m) : TrimScreenBase (m)
{
    page = 1;
    fields.push_back (soundField (0, 0, 21));
    fields.push_back (playXField (150, 0));
    addFrameField (frameField ("To:", 8, 10, [] (const Sample& s) { return s.loopTo; },
                               [] (Sample& s, int v) { setLoopTo (s, v, state.fixLoopLength); }));
    Field which;
    which.x = 80; which.y = 10; which.width = 6;
    which.text = [] { return juce::String (state.loopShowsEnd ? "End:" : "Lngth:"); };
    which.wheel = [] (int st) { state.loopShowsEnd = st > 0; };
    fields.push_back (which);
    addFrameField (frameField ("", 116, 10,
                               [] (const Sample& s) { return state.loopShowsEnd ? endOf (s) : endOf (s) - s.loopTo; },
                               [] (Sample& s, int v) { setLoopEnd (s, state.loopShowsEnd ? v : s.loopTo + v, false); }));
    Field loop;
    loop.label = "Loop:"; loop.x = 186; loop.y = 10; loop.width = 3;
    loop.text = [this] { auto s = sound(); return s == nullptr ? juce::String() : juce::String (s->loop ? "ON" : "OFF"); };
    loop.wheel = [this] (int st) { edit ([st] (Sample& s) { s.loop = st > 0; }); };
    fields.push_back (loop);
}

void LoopScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    if (auto s = sound())
        drawWave (lcd, 0, 20, 248, 29, 0, s->numFrames(), s->loopTo, endOf (*s));
    drawCommon (lcd, { "TRIM", "LOOP", "ZONE", "PARAMS", "EDIT", "PLAY X" });
}

void LoopScreen::onOpenWindow()
{
    if (sound() == nullptr) return;
    if (focus == 0) machine.openWindow (std::make_unique<SoundWindowScreen> (machine));
    else if (focus == 2) machine.openWindow (std::make_unique<TrimFineScreen> (machine, TrimFineScreen::Kind::loopTo));
    else if (focus == 3 || focus == 4) machine.openWindow (std::make_unique<TrimFineScreen> (machine, TrimFineScreen::Kind::loopEnd));
}

// ============================================================== ZONE
namespace
{
void setZoneStart (int v)
{
    auto& z = TrimScreenBase::state.zones;
    const int i = TrimScreenBase::state.zone;
    const int lo = i > 0 ? z[(size_t) i - 1].first + 1 : 0;
    z[(size_t) i].first = juce::jlimit (lo, z[(size_t) i].second - 1, v);
    if (i > 0) z[(size_t) i - 1].second = z[(size_t) i].first;   // the previous zone ends here
}

void setZoneEnd (int v, int numFrames)
{
    auto& z = TrimScreenBase::state.zones;
    const int i = TrimScreenBase::state.zone;
    const int hi = i + 1 < (int) z.size() ? z[(size_t) i + 1].second - 1 : numFrames;
    z[(size_t) i].second = juce::jlimit (z[(size_t) i].first + 1, hi, v);
    if (i + 1 < (int) z.size()) z[(size_t) i + 1].first = z[(size_t) i].second; // the next starts here
}
} // namespace

ZoneScreen::ZoneScreen (Machine& m) : TrimScreenBase (m)
{
    page = 2;
    fields.push_back (soundField (0, 0, 21));
    fields.push_back (playXField (150, 0));
    for (int i = 0; i < 2; ++i)
    {
        Field f;
        f.label = i == 0 ? "St:" : "End:"; f.x = i == 0 ? 8 : 98; f.y = 10; f.width = 8;
        f.text = [this, i]
        {
            if (sound() == nullptr) return juce::String();
            ensureZones();
            const auto z = state.zones[(size_t) state.zone];
            return juce::String (i == 0 ? z.first : z.second).paddedLeft (' ', 8);
        };
        f.numeric = [this, i] (int v)
        {
            auto s = sound();
            if (s == nullptr) return;
            ensureZones();
            if (i == 0) setZoneStart (v); else setZoneEnd (v, s->numFrames());
        };
        f.wheel = [this, i] (int st)
        {
            auto s = sound();
            if (s == nullptr) return;
            ensureZones();
            const auto z = state.zones[(size_t) state.zone];
            const int step = machine.isShiftHeld() ? 1 : juce::jmax (1, s->numFrames() / 496);
            if (i == 0) setZoneStart (z.first + st * step); else setZoneEnd (z.second + st * step, s->numFrames());
        };
        addFrameField (f);
    }
    Field zone;
    zone.label = "Zone:"; zone.x = 190; zone.y = 10; zone.width = 2;
    zone.text = [] { return juce::String (state.zone + 1).paddedLeft (' ', 2); };
    zone.wheel = [this] (int st) { ensureZones(); state.zone = juce::jlimit (0, state.zoneCount - 1, state.zone + st); };
    fields.push_back (zone);
}

void ZoneScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    if (auto s = sound())
    {
        ensureZones();
        const auto z = state.zones[(size_t) state.zone];
        drawWave (lcd, 0, 20, 248, 29, 0, s->numFrames(), z.first, z.second);
        for (size_t k = 1; k < state.zones.size(); ++k) // zone borders: dotted lines through the wave
        {
            const int col = juce::jlimit (0, 247, (int) ((int64_t) state.zones[k].first * 248 / juce::jmax (1, s->numFrames())));
            for (int y = 20; y < 49; y += 2)
                lcd.set (col, y, ! lcd.get (col, y));
        }
    }
    drawCommon (lcd, { "TRIM", "LOOP", "ZONE", "PARAMS", "EDIT", "PLAY X" });
}

void ZoneScreen::onOpenWindow()
{
    if (sound() == nullptr) return;
    if (focus == 0) machine.openWindow (std::make_unique<SoundWindowScreen> (machine));
    else if (focus == 2) machine.openWindow (std::make_unique<TrimFineScreen> (machine, TrimFineScreen::Kind::zoneStart));
    else if (focus == 3) machine.openWindow (std::make_unique<TrimFineScreen> (machine, TrimFineScreen::Kind::zoneEnd));
    else if (focus == 4) machine.openWindow (std::make_unique<SoundOpScreen> (machine, SoundOpScreen::Kind::zones));
}

// ============================================================== PARAMS
SoundParamsScreen::SoundParamsScreen (Machine& m) : TrimScreenBase (m)
{
    page = 3;
    fields.push_back (soundField (0, 0, 21));
    auto num = [this] (const char* label, int x, int y, int w, int lo, int hi, int Sample::* member)
    {
        Field f;
        f.label = label; f.x = x; f.y = y; f.width = w;
        f.text = [this, w, member] { auto s = sound(); return s == nullptr ? juce::String() : juce::String ((*s).*member).paddedLeft (' ', w); };
        f.wheel = [this, lo, hi, member] (int st) { edit ([=] (Sample& s) { s.*member = juce::jlimit (lo, hi, s.*member + st); }); };
        f.numeric = [this, lo, hi, member] (int v) { edit ([=] (Sample& s) { s.*member = juce::jlimit (lo, hi, v); }); };
        return f;
    };
    fields.push_back (num ("Level:", 0, 10, 3, 0, 200, &Sample::level));
    fields.push_back (num ("Tune:", 0, 30, 4, -120, 120, &Sample::tune));
    fields.push_back (num ("Beat:", 114, 10, 2, 1, 32, &Sample::beats));
    auto tempo = [this] (const char* label, int y, bool tuned)
    {
        Field f;
        f.label = label; f.x = 114; f.y = y; f.width = 5; f.selectable = false;
        f.text = [this, tuned]
        {
            auto s = sound();
            if (s == nullptr) return juce::String();
            const double t = tuned ? soundedit::tunedTempo (*s) : soundedit::sampleTempo (*s);
            return t > 0.0 && t < 1000.0 ? juce::String (t, 1).paddedLeft (' ', 5) : juce::String ("---.-");
        };
        return f;
    };
    fields.push_back (tempo ("Sample tempo=", 20, false));
    fields.push_back (tempo ("New tempo=", 30, true));
}

void SoundParamsScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.text (60, 10, "BEAT");
    lcd.text (60, 20, "LOOP");
    lcd.text (60, 30, "FUNC.");
    lcd.vline (56, 10, 40);
    drawCommon (lcd, { "TRIM", "LOOP", "ZONE", "PARAMS", "", "PLAY X" });
}

void SoundParamsScreen::onOpenWindow()
{
    if (focus == 0 && sound() != nullptr)
        machine.openWindow (std::make_unique<SoundWindowScreen> (machine));
}

// ============================================================== fine windows
TrimFineScreen::TrimFineScreen (Machine& m, Kind k) : TrimScreenBase (m), kind (k)
{
    page = -1;
    const bool loopKind = k == Kind::loopTo || k == Kind::loopEnd;
    const bool zoneKind = k == Kind::zoneStart || k == Kind::zoneEnd;
    Field p;
    p.label = (k == Kind::start || k == Kind::zoneStart) ? "Start:" : (k == Kind::loopTo ? "To:" : "End:");
    p.x = 4; p.y = 10; p.width = 8;
    p.text = [this] { return juce::String (point()).paddedLeft (' ', 8); };
    p.numeric = [this] (int v) { setPoint (v); };
    addFrameField (p);

    Field len;
    len.label = loopKind ? "Lngth:" : "Lngth=";
    len.x = 4; len.y = 20; len.width = 8; len.selectable = loopKind;
    len.text = [this, loopKind, zoneKind]
    {
        auto s = sound();
        if (s == nullptr) return juce::String();
        if (zoneKind) { ensureZones(); const auto z = state.zones[(size_t) state.zone]; return juce::String (z.second - z.first).paddedLeft (' ', 8); }
        return juce::String (loopKind ? endOf (*s) - s->loopTo : endOf (*s) - s->start).paddedLeft (' ', 8);
    };
    if (loopKind)
    {
        len.wheel = [this] (int st)
        {
            auto s = sound();
            if (s == nullptr) return;
            const int v = endOf (*s) - s->loopTo + st * framesPerColumn();
            edit ([v] (Sample& x) { setLoopEnd (x, x.loopTo + v, false); });
        };
        len.numeric = [this] (int v) { edit ([v] (Sample& x) { setLoopEnd (x, x.loopTo + v, false); }); };
    }
    fields.push_back (len);

    if (! zoneKind)
    {
        Field fix;
        fix.label = loopKind ? "Loop Lngth:" : "Smpl Lngth:";
        fix.x = 4; fix.y = 30; fix.width = 4;
        fix.text = [loopKind] { return juce::String ((loopKind ? state.fixLoopLength : state.fixLength) ? "FIX" : "VARI"); };
        fix.wheel = [loopKind] (int st) { (loopKind ? state.fixLoopLength : state.fixLength) = st > 0; };
        fields.push_back (fix);
    }
    fields.push_back (playXField (4, 40));
}

int TrimFineScreen::framesPerColumn() const
{
    auto s = sound();
    if (s == nullptr) return 1;
    return juce::jmax (1, (s->numFrames() / 124) >> juce::jlimit (0, 20, state.zoom));
}

int TrimFineScreen::point() const
{
    auto s = sound();
    if (s == nullptr) return 0;
    switch (kind)
    {
        case Kind::start: return s->start;
        case Kind::end: return endOf (*s);
        case Kind::loopTo: return s->loopTo;
        case Kind::loopEnd: return endOf (*s);
        case Kind::zoneStart:
        case Kind::zoneEnd:
        {
            const_cast<TrimFineScreen*> (this)->ensureZones();
            const auto z = state.zones[(size_t) state.zone];
            return kind == Kind::zoneStart ? z.first : z.second;
        }
    }
    return 0;
}

void TrimFineScreen::setPoint (int v)
{
    auto s = sound();
    if (s == nullptr) return;
    switch (kind)
    {
        case Kind::start: edit ([v] (Sample& x) { setStart (x, v, state.fixLength); }); break;
        case Kind::end: edit ([v] (Sample& x) { setEnd (x, v, state.fixLength); }); break;
        case Kind::loopTo: edit ([v] (Sample& x) { setLoopTo (x, v, state.fixLoopLength); }); break;
        case Kind::loopEnd: edit ([v] (Sample& x) { setLoopEnd (x, v, state.fixLoopLength); }); break;
        case Kind::zoneStart: ensureZones(); setZoneStart (v); break;
        case Kind::zoneEnd: ensureZones(); setZoneEnd (v, s->numFrames()); break;
    }
}

void TrimFineScreen::onWheel (int steps)
{
    if (focus == 0)
    {
        typed.clear();
        setPoint (point() + steps * framesPerColumn());
        machine.requestRedraw();
    }
    else
        FieldScreen::onWheel (steps);
}

void TrimFineScreen::onCursor (int dx, int dy)
{
    // SHIFT + CURSOR LEFT / RIGHT: the point one frame at a time
    if (machine.isShiftHeld() && dx != 0)
    {
        setPoint (point() + dx);
        machine.requestRedraw();
        return;
    }
    FieldScreen::onCursor (dx, dy);
}

void TrimFineScreen::draw (LcdScreen& lcd)
{
    static const char* titles[] = { "Start fine", "End fine", "Loop To fine", "Loop End fine", "Zone start fine", "Zone end fine" };
    if (parent != nullptr) parent->draw (lcd);
    drawWindowFrame (lcd, titles[(int) kind]);
    // the fields (FieldScreen::draw would draw the parent again)
    for (int i = 0; i < (int) fields.size(); ++i)
    {
        const auto& f = fields[(size_t) i];
        lcd.text (f.x, f.y, f.label);
        const bool focused = i == focus && f.selectable;
        auto v = (focused && typed.isNotEmpty()) ? typed : f.text();
        lcd.text (f.valueX(), f.y, v.paddedRight (' ', f.width).substring (0, f.width), focused);
    }
    if (auto s = sound())
    {
        const int p = point(), fpc = framesPerColumn();
        const int from = p - 62 * fpc, to = p + 62 * fpc;
        int a = 0, b = 0;
        switch (kind)
        {
            case Kind::start: case Kind::end: a = s->start; b = endOf (*s); break;
            case Kind::loopTo: case Kind::loopEnd: a = s->loopTo; b = endOf (*s); break;
            default: { const auto z = state.zones[(size_t) state.zone]; a = z.first; b = z.second; break; }
        }
        lcd.vline (121, 10, 48);
        drawWave (lcd, 122, 10, 124, 39, from, to, a, b, p);
    }
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "", "ZOOM-", "ZOOM+", "CLOSE", "", "PLAY X" });
}

void TrimFineScreen::onFunction (int f)
{
    if (f == 2) state.zoom = juce::jmax (0, state.zoom - 1);
    else if (f == 3) state.zoom = juce::jmin (16, state.zoom + 1);
    else if (f == 4) machine.closeWindow();
    else if (f == 6) playX();
    machine.requestRedraw();
}

// ============================================================== EDIT
EditSoundScreen::EditSoundScreen (Machine& m, bool zone) : TrimScreenBase (m), fromZone (zone)
{
    page = -1;
    modes = { "DISCARD", "LOOP", "SECTION", "INSERT", "DELETE", "SILENCE", "REVERSE", "TIME" };
    if (fromZone)
        modes.add ("SLICE");
    if (auto s = sound())
        newName = nextName (s->name);
    rebuild();
}

void EditSoundScreen::rebuild()
{
    fields.clear();
    Field e;
    e.label = "Edit:"; e.x = 4; e.y = 10; e.width = 7;
    e.text = [this] { return modes[mode]; };
    e.wheel = [this] (int st)
    {
        const int m = juce::jlimit (0, modes.size() - 1, mode + st);
        if (m != mode) { mode = m; rebuild(); }
    };
    fields.push_back (e);

    auto nameF = [this] (int y)
    {
        Field f;
        f.label = "New name:"; f.x = 4; f.y = y; f.width = 16;
        f.text = [this] { return newName; };
        f.wheel = [this] (int) { onPad (0, 0, 0); };
        return f;
    };
    const auto m = modes[mode];
    if (m == "SECTION")
        fields.push_back (nameF (30));
    else if (m == "INSERT")
    {
        insertSound = juce::jlimit (0, juce::jmax (0, machine.sampler.getNumSounds() - 1), insertSound);
        Field f;
        f.label = "Insert snd:"; f.x = 4; f.y = 30; f.width = 16;
        f.text = [this] { auto s = machine.sampler.getSound (insertSound); return s != nullptr ? s->name : juce::String(); };
        f.wheel = [this] (int st) { insertSound = juce::jlimit (0, juce::jmax (0, machine.sampler.getNumSounds() - 1), insertSound + st); };
        fields.push_back (f);
    }
    else if (m == "TIME")
    {
        fields.push_back (nameF (20));
        Field r;
        r.label = "Ratio:"; r.x = 4; r.y = 30; r.width = 7;
        r.text = [this] { return juce::String (ratio / 100.0, 2).paddedLeft (' ', 6) + "%"; };
        r.wheel = [this] (int st) { ratio = juce::jlimit (5000, 20000, ratio + st * (machine.isShiftHeld() ? 1 : 100)); };
        r.numeric = [this] (int v) { ratio = juce::jlimit (5000, 20000, v); };
        fields.push_back (r);
        Field p;
        p.label = "Preset:"; p.x = 4; p.y = 40; p.width = 14;
        p.text = [this] { return soundedit::stretchPresetNames()[preset] + " " + juce::String::charToString ((juce::juce_wchar) ('A' + variant)); };
        p.wheel = [this] (int st)
        {
            const int i = juce::jlimit (0, 18 * 3 - 1, preset * 3 + variant + st);
            preset = i / 3; variant = i % 3;
        };
        fields.push_back (p);
        Field a;
        a.label = "Adjust:"; a.x = 160; a.y = 40; a.width = 3;
        a.text = [this] { return juce::String (adjust).paddedLeft (' ', 3); };
        a.wheel = [this] (int st) { adjust = juce::jlimit (-50, 50, adjust + st); };
        fields.push_back (a);
    }
    else if (m == "SLICE")
    {
        Field mg;
        mg.label = "End margin:"; mg.x = 4; mg.y = 30; mg.width = 4;
        mg.text = [this] { return juce::String (margin).paddedLeft (' ', 4); };
        mg.wheel = [this] (int st) { margin = juce::jlimit (0, 2000, margin + st); };
        mg.numeric = [this] (int v) { margin = juce::jlimit (0, 2000, v); };
        fields.push_back (mg);
        Field np;
        np.label = "Create new program:"; np.x = 4; np.y = 40; np.width = 3;
        np.text = [this] { return juce::String (newProgram ? "YES" : "NO"); };
        np.wheel = [this] (int st) { newProgram = st > 0; };
        fields.push_back (np);
    }
    focus = juce::jlimit (0, (int) fields.size() - 1, focus);
}

bool EditSoundScreen::capturesPads() const
{
    return juce::isPositiveAndBelow (focus, (int) fields.size()) && fields[(size_t) focus].label == "New name:";
}

void EditSoundScreen::onPad (int, int, int)
{
    if (capturesPads())
        machine.openWindow (std::make_unique<NameScreen> (machine, newName, 16, [this] (const juce::String& n) { newName = n; }));
}

void EditSoundScreen::draw (LcdScreen& lcd)
{
    if (parent != nullptr) parent->draw (lcd);
    drawWindowFrame (lcd, "Edit");
    const auto m = modes[mode];
    juce::String l1, l2;
    if (m == "DISCARD")      { l1 = "DISCARD the sound outside"; l2 = "St-End. Press DO IT."; }
    else if (m == "LOOP")    { l1 = "LOOP FROM ST TO END:"; l2 = "DO IT sets the loop."; }
    else if (m == "SECTION") { l1 = "SECTION -> NEW SOUND"; }
    else if (m == "INSERT")  { l1 = "INSERT SOUND -> SECTION START"; }
    else if (m == "DELETE")  { l1 = "DELETE SECTION: DO IT"; l2 = "removes St-End."; }
    else if (m == "SILENCE") { l1 = "SILENCE SECTION: DO IT"; l2 = "silences St-End."; }
    else if (m == "REVERSE") { l1 = "REVERSE SECTION: DO IT"; l2 = "plays St-End backwards."; }
    else if (m == "SLICE")   { l1 = "SLICE SOUND: each zone"; }
    if (m == "TIME")
        lcd.text (100, 10, "TIME STRETCH");
    else
    {
        lcd.text (16, 20, l1);
        if (l2.isNotEmpty() && fields.size() == 1)
            lcd.text (16, 30, l2);
    }
    for (int i = 0; i < (int) fields.size(); ++i)
    {
        const auto& f = fields[(size_t) i];
        lcd.text (f.x, f.y, f.label);
        const bool focused = i == focus && f.selectable;
        auto v = (focused && typed.isNotEmpty()) ? typed : f.text();
        lcd.text (f.valueX(), f.y, v.paddedRight (' ', f.width).substring (0, f.width), focused);
    }
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "", m == "TIME" ? "BPM" : "", "", "CANCEL", "DO IT", "" });
}

void EditSoundScreen::onFunction (int f)
{
    if (f == 2 && modes[mode] == "TIME")
    {
        const auto sec = section();
        machine.openWindow (std::make_unique<BpmMatchScreen> (machine, ratio, sec.second - sec.first));
    }
    else if (f == 4)
        machine.closeWindow();
    else if (f == 5)
        doIt();
}

void EditSoundScreen::doIt()
{
    namespace se = soundedit;
    auto& smp = machine.sampler;
    auto s = sound();
    if (s == nullptr)
        return;
    const auto [st, end] = section();
    const int idx = state.sound;
    const auto m = modes[mode];
    auto addNew = [&] (Sample n, const juce::String& nm)
    {
        n.name = nm;
        const int i = smp.addSound (std::move (n));
        if (i >= 0) state.sound = i;
    };
    if (m == "DISCARD")      smp.setSound (idx, std::make_shared<const Sample> (se::discard (*s, st, end)));
    else if (m == "LOOP")    edit ([st = st] (Sample& x) { x.loopTo = st; x.loop = true; });
    else if (m == "SECTION") addNew (se::section (*s, st, end), newName);
    else if (m == "INSERT")
    {
        if (auto o = smp.getSound (insertSound))
            smp.setSound (idx, std::make_shared<const Sample> (se::insert (*s, *o, st)));
    }
    else if (m == "DELETE")  smp.setSound (idx, std::make_shared<const Sample> (se::deleteSection (*s, st, end)));
    else if (m == "SILENCE") smp.setSound (idx, std::make_shared<const Sample> (se::silence (*s, st, end)));
    else if (m == "REVERSE") smp.setSound (idx, std::make_shared<const Sample> (se::reverse (*s, st, end)));
    else if (m == "TIME")    addNew (se::timeStretch (*s, ratio / 100.0, preset, variant, adjust), newName);
    else if (m == "SLICE")
    {
        ensureZones();
        const int marginFrames = (int) (margin * 0.001 * s->sampleRate);
        auto slices = se::slice (*s, state.zones, marginFrames);
        std::vector<int> made;
        for (auto& sl : slices)
        {
            const int i = smp.addSound (std::move (sl));
            if (i >= 0) made.push_back (i);
        }
        if (newProgram && ! made.empty())
        {
            const int p = smp.addProgram (s->name.substring (0, 16));
            if (p >= 0)
            {
                auto& pg = smp.getProgram (p);
                for (size_t i = 0; i < made.size() && i < 16; ++i)
                    if (auto* np = pg.forNote (pg.padNote[i]))
                        np->sampleIndex = made[i];
                smp.drumProgram (machine.track().drum) = p;
            }
        }
    }
    showPage (machine, state.page);
}

// ---- B.P.M. Match
BpmMatchScreen::BpmMatchScreen (Machine& m, int& r, int sectionFrames) : TrimScreenBase (m), ratio (r), frames (sectionFrames)
{
    page = -1;
    auto s = sound();
    const double rate = s != nullptr ? s->sampleRate : 44100.0;
    if (s != nullptr) beat = s->beats;
    auto recompute = [this, rate]
    {
        if (frames > 0)
            sourceTempo = juce::jlimit (1, 9999, (int) std::lround (600.0 * beat * rate / frames));
    };
    recompute();
    newTempo = sourceTempo;
    Field b;
    b.label = "Beat:"; b.x = 40; b.y = 12; b.width = 2;
    b.text = [this] { return juce::String (beat).paddedLeft (' ', 2); };
    b.wheel = [this, recompute] (int st) { beat = juce::jlimit (1, 32, beat + st); recompute(); };
    fields.push_back (b);
    auto tempoF = [] (const char* label, int y, int& v)
    {
        Field f;
        f.label = label; f.x = 40; f.y = y; f.width = 5;
        f.text = [&v] { return juce::String (v / 10.0, 1).paddedLeft (' ', 5); };
        f.wheel = [&v] (int st) { v = juce::jlimit (300, 3000, v + st); };
        f.numeric = [&v] (int x) { v = juce::jlimit (300, 3000, x); };
        return f;
    };
    fields.push_back (tempoF ("Source tempo:", 22, sourceTempo));
    fields.push_back (tempoF ("New tempo:   ", 32, newTempo));
}

void BpmMatchScreen::draw (LcdScreen& lcd)
{
    if (parent != nullptr) parent->draw (lcd);
    drawWindowFrame (lcd, "B.P.M. Match", 20, 208);
    for (int i = 0; i < (int) fields.size(); ++i)
    {
        const auto& f = fields[(size_t) i];
        lcd.text (f.x, f.y, f.label);
        const bool focused = i == focus;
        auto v = (focused && typed.isNotEmpty()) ? typed : f.text();
        lcd.text (f.valueX(), f.y, v.paddedRight (' ', f.width).substring (0, f.width), focused);
    }
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "", "", "", "CLOSE", "DO IT", "" });
}

void BpmMatchScreen::onFunction (int f)
{
    if (f == 4)
        machine.closeWindow();
    else if (f == 5)
    {
        // slower new tempo = longer sound
        ratio = juce::jlimit (5000, 20000, (int) std::lround (10000.0 * sourceTempo / juce::jmax (1, newTempo)));
        machine.closeWindow();
    }
}

// ============================================================== Sound window
SoundWindowScreen::SoundWindowScreen (Machine& m) : TrimScreenBase (m)
{
    page = -1;
    Field n;
    n.label = "Sound name:"; n.x = 16; n.y = 12; n.width = 16;
    n.text = [this] { auto s = sound(); return s != nullptr ? s->name : juce::String(); };
    n.wheel = [this] (int) { onPad (0, 0, 0); };
    fields.push_back (n);
}

void SoundWindowScreen::onPad (int, int, int)
{
    auto s = sound();
    if (focus != 0 || s == nullptr)
        return;
    auto& M = machine;
    const int idx = state.sound;
    M.openWindow (std::make_unique<NameScreen> (M, s->name, 16, [&M, idx] (const juce::String& nm)
    {
        M.sampler.editSound (idx, [nm] (Sample& x) { x.name = nm; });
    }));
}

void SoundWindowScreen::draw (LcdScreen& lcd)
{
    if (parent != nullptr) parent->draw (lcd);
    drawWindowFrame (lcd, "Sound", 10, 228);
    const auto& f = fields[0];
    lcd.text (f.x, f.y, f.label);
    lcd.text (f.valueX(), f.y, f.text().paddedRight (' ', 16), true);
    if (auto s = sound())
    {
        lcd.text (16, 25, "<Sound spec.>");
        lcd.text (120, 25, "Rate: " + juce::String ((int) s->sampleRate) + "Hz");
        lcd.text (16, 36, juce::String ("Type:") + (s->isStereo() ? "STEREO" : "MONO"));
        lcd.text (120, 36, "Size:" + sizeText (*s).paddedLeft (' ', 10));
    }
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "", "DELETE", "CONVRT", "CLOSE", "COPY", "" });
}

void SoundWindowScreen::onFunction (int f)
{
    using K = SoundOpScreen::Kind;
    if (f == 2) machine.openWindow (std::make_unique<SoundOpScreen> (machine, K::del));
    else if (f == 3) machine.openWindow (std::make_unique<SoundOpScreen> (machine, K::convert));
    else if (f == 4) machine.closeWindow();
    else if (f == 5) machine.openWindow (std::make_unique<SoundOpScreen> (machine, K::copy));
}

// ============================================================== sound operations
SoundOpScreen::SoundOpScreen (Machine& m, Kind k) : TrimScreenBase (m), kind (k)
{
    page = -1;
    auto& smp = machine.sampler;
    target = state.sound;
    auto s = sound();
    const juce::String nm = s != nullptr ? s->name : juce::String();
    auto soundSel = [this, &smp] (const char* label, int x, int y, int* v)
    {
        Field f;
        f.label = label; f.x = x; f.y = y; f.width = 16;
        f.text = [&smp, v] { auto snd = smp.getSound (*v); return snd != nullptr ? snd->name : juce::String(); };
        f.wheel = [&smp, v] (int st) { *v = juce::jlimit (0, juce::jmax (0, smp.getNumSounds() - 1), *v + st); };
        return f;
    };
    auto fixedText = [] (const char* label, int x, int y, juce::String t)
    {
        Field f;
        f.label = label; f.x = x; f.y = y; f.width = 16; f.selectable = false;
        f.text = [t] { return t; };
        return f;
    };
    auto nameF = [this] (const char* label, int x, int y, juce::String& dest)
    {
        Field f;
        f.label = label; f.x = x; f.y = y; f.width = 16;
        f.text = [&dest] { return dest; };
        f.wheel = [this, &dest] (int) { nameWindow (dest); };
        nameRefs.resize (fields.size() + 1, nullptr);
        nameRefs[fields.size()] = &dest;
        return f;
    };

    switch (k)
    {
        case Kind::del:
            fields.push_back (soundSel ("Snd:", 40, 12, &target));
            break;
        case Kind::delAll:
            break;
        case Kind::copy:
            name1 = nextName (nm);
            fields.push_back (soundSel ("Snd:", 30, 12, &target));
            fields.push_back (nameF ("New name:", 30, 34, name1));
            break;
        case Kind::convert:
        {
            Field c;
            c.label = "Convert:"; c.x = 30; c.y = 22; c.width = 14;
            c.text = [this] { auto snd = sound(); const bool st = snd != nullptr && snd->isStereo();
                              return convertMode == 1 ? juce::String ("RE-SAMPLE") : juce::String (st ? "STEREO TO MONO" : "MONO TO STEREO"); };
            c.wheel = [this] (int st) { convertMode = st > 0 ? 1 : 0; };
            fields.push_back (c);
            break;
        }
        case Kind::stereoToMono:
            name1 = baseName (nm, "-L");
            name2 = baseName (nm, "-R");
            fields.push_back (fixedText ("Stereo source:", 12, 12, nm));
            fields.push_back (nameF ("New L name:", 12, 24, name1));
            fields.push_back (nameF ("New R name:", 12, 34, name2));
            break;
        case Kind::monoToStereo:
            name1 = baseName (nm, "-S");
            other = target;
            fields.push_back (fixedText ("L source:", 12, 12, nm));
            fields.push_back (soundSel ("R source:", 12, 22, &other));
            fields.push_back (nameF ("New ST name:", 12, 34, name1));
            break;
        case Kind::resample:
        {
            name1 = nextName (nm);
            newRate = s != nullptr ? (int) s->sampleRate : 44100;
            Field fs;
            fs.label = "New Fs:"; fs.x = 12; fs.y = 12; fs.width = 7;
            fs.text = [this] { return juce::String (newRate) + "Hz"; };
            fs.wheel = [this] (int st) { newRate = juce::jlimit (4000, 96000, newRate + st * 100); };
            fs.numeric = [this] (int v) { newRate = juce::jlimit (4000, 96000, v); };
            fields.push_back (fs);
            Field q;
            q.label = "Quality:"; q.x = 130; q.y = 12; q.width = 4;
            q.text = [this] { return juce::StringArray { "LOW", "MED", "HIGH" }[quality]; };
            q.wheel = [this] (int st) { quality = juce::jlimit (0, 2, quality + st); };
            fields.push_back (q);
            Field b;
            b.label = "New Bit:"; b.x = 12; b.y = 22; b.width = 5;
            b.text = [this] { return juce::String (bits) + "bit"; };
            b.wheel = [this] (int st) { bits = juce::jlimit (8, 16, bits + st); };
            fields.push_back (b);
            fields.push_back (nameF ("New name:", 12, 34, name1));
            break;
        }
        case Kind::zones:
        {
            zoneCount = state.zoneCount;
            Field z;
            z.label = "Number of zones:"; z.x = 30; z.y = 12; z.width = 2;
            z.text = [this] { return juce::String (zoneCount).paddedLeft (' ', 2); };
            z.wheel = [this] (int st) { zoneCount = juce::jlimit (1, 16, zoneCount + st); };
            z.numeric = [this] (int v) { zoneCount = juce::jlimit (1, 16, v); };
            fields.push_back (z);
            break;
        }
    }
    nameRefs.resize (fields.size(), nullptr);
}

void SoundOpScreen::nameWindow (juce::String& t)
{
    machine.openWindow (std::make_unique<NameScreen> (machine, t, 16, [&t] (const juce::String& n) { t = n; }));
}

bool SoundOpScreen::capturesPads() const
{
    return juce::isPositiveAndBelow (focus, (int) nameRefs.size()) && nameRefs[(size_t) focus] != nullptr;
}

void SoundOpScreen::onPad (int, int, int)
{
    if (capturesPads())
        nameWindow (*nameRefs[(size_t) focus]);
}

void SoundOpScreen::draw (LcdScreen& lcd)
{
    static const char* titles[] = { "Delete Sound", "Delete ALL Sounds", "Copy Sound", "Convert Sound",
                                    "STEREO TO MONO", "MONO TO STEREO", "Re-sample", "Number of Zones" };
    if (parent != nullptr) parent->draw (lcd);
    drawWindowFrame (lcd, titles[(int) kind], 10, 228);
    for (int i = 0; i < (int) fields.size(); ++i)
    {
        const auto& f = fields[(size_t) i];
        lcd.text (f.x, f.y, f.label);
        const bool focused = i == focus && f.selectable;
        auto v = (focused && typed.isNotEmpty()) ? typed : f.text();
        lcd.text (f.valueX(), f.y, v.paddedRight (' ', f.width).substring (0, f.width), focused);
    }
    std::array<juce::String, 6> keys { "", "", "", "CANCEL", "DO IT", "" };
    switch (kind)
    {
        case Kind::del:
            centreText (lcd, 24, "Pressing DO IT will erase");
            centreText (lcd, 34, "this sound !!");
            keys = { "", "", "ALL", "CLOSE", "DO IT", "" };
            break;
        case Kind::delAll:
            centreText (lcd, 18, "Pressing DO IT will erase");
            centreText (lcd, 28, "ALL sounds!!");
            break;
        case Kind::copy:
            lcd.text (60, 23, "| COPY");
            break;
        case Kind::convert:
            keys = { "", "", "", "CANCEL", "NEXT", "" };
            break;
        case Kind::zones:
            centreText (lcd, 24, "Pressing DO IT will reset");
            centreText (lcd, 34, "St/End values.");
            keys = { "", "", "", "CLOSE", "DO IT", "" };
            break;
        default:
            break;
    }
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, keys);
}

void SoundOpScreen::onFunction (int f)
{
    if (f == 3 && kind == Kind::del)
        machine.openWindow (std::make_unique<SoundOpScreen> (machine, Kind::delAll));
    else if (f == 4)
        machine.closeWindow();
    else if (f == 5)
        doIt();
}

void SoundOpScreen::doIt()
{
    namespace se = soundedit;
    auto& smp = machine.sampler;
    auto s = sound();
    switch (kind)
    {
        case Kind::del:
            smp.deleteSound (target);
            break;
        case Kind::delAll:
            smp.deleteAllSounds();
            break;
        case Kind::copy:
            if (auto src = smp.getSound (target))
            {
                Sample c = *src;   // its own copy of the audio
                c.audioOwner.reset();
                c.name = name1;
                const int i = smp.addSound (std::move (c));
                if (i >= 0) state.sound = i;
            }
            break;
        case Kind::convert:
            if (s == nullptr) return;
            machine.openWindow (std::make_unique<SoundOpScreen> (machine, convertMode == 1 ? Kind::resample
                                                                 : (s->isStereo() ? Kind::stereoToMono : Kind::monoToStereo)));
            return;
        case Kind::stereoToMono:
            if (s != nullptr)
            {
                auto [l, r] = se::stereoToMono (*s);
                l.name = name1;
                r.name = name2;
                smp.addSound (std::move (l));
                smp.addSound (std::move (r));
            }
            break;
        case Kind::monoToStereo:
            if (auto rs = smp.getSound (other); s != nullptr && rs != nullptr)
            {
                auto st = se::monoToStereo (*s, *rs);
                st.name = name1;
                const int i = smp.addSound (std::move (st));
                if (i >= 0) state.sound = i;
            }
            break;
        case Kind::resample:
            if (s != nullptr)
            {
                auto n = se::resample (*s, newRate, quality, bits);
                n.name = name1;
                const int i = smp.addSound (std::move (n));
                if (i >= 0) state.sound = i;
            }
            break;
        case Kind::zones:
            if (s != nullptr)
            {
                state.zoneCount = zoneCount;
                state.zones = se::equalZones (*s, zoneCount);
                state.zone = 0;
                state.zonesForSound = state.sound;
                state.zonesForData = s->data.getReadPointer (0);
            }
            machine.closeWindow();
            return;
    }
    showPage (machine, state.page);
}

} // namespace rks
