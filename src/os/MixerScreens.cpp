#include "MixerScreens.h"
#include "Machine.h"

namespace rks
{

MixerState MixerScreenBase::state;

namespace
{
constexpr int lastNote = firstDrumNote + numDrumNotes - 1;
const juce::StringArray tabNames { "STEREO", "INDIV", "FXsend", "SETUP", "FXedit" };
const juce::StringArray setNames { "MULTI FX1", "MULTI FX2", "REVERB 1", "REVERB 2" };
const juce::StringArray moduleNames { "DIST", "FILT", "MOD", "ECHO", "REV", "MIX" };
const juce::StringArray moduleTitles { "Distortion/Ringmod", "4-Band Filter", "Modulation", "Delay/Echo",
                                       "Reverb", "Effect Mixer" };
const juce::StringArray pathNames { "--", "M1", "M2", "R1", "R2" };
const juce::StringArray onOff { "OFF", "ON" };
const int moduleOnParam[6] = { fxDistOn, fxFiltOn, fxModOn, fxEchoOn, fxRevOn, fxMixOn };

juce::String padName (int pad)
{
    if (pad < 0)
        return "---";
    return juce::String::charToString ((juce::juce_wchar) ('A' + pad / 16)) + juce::String (pad % 16 + 1).paddedLeft ('0', 2);
}

juce::String outName (int o)
{
    if (o <= 0) return "-";
    if (o <= 8) return juce::String (o);
    const int p = o - 8;
    return juce::String (2 * p - 1) + juce::String (2 * p);
}

juce::String signedText (int v, int width)
{
    return (v > 0 ? "+" + juce::String (v) : juce::String (v)).paddedLeft (' ', width);
}

juce::String masterText (int db)
{
    if (db <= Sampler::masterLevelOff) return "-inf";
    return signedText (db, 3) + "dB";
}

bool isReverbSet (int set) { return set >= 2; }
} // namespace

// ============================================================== base
void MixerScreenBase::showPage (Machine& m, int p)
{
    state.page = juce::jlimit (0, 4, p);
    switch (state.page)
    {
        case 3: m.showScreen (std::make_unique<MixerSetupScreen> (m)); break;
        case 4: m.showScreen (std::make_unique<FxEditScreen> (m)); break;
        default: m.showScreen (std::make_unique<MixerStripScreen> (m, state.page)); break;
    }
}

int MixerScreenBase::pgmIndex() const
{
    auto& s = machine.sampler;
    return juce::jlimit (0, s.getNumPrograms() - 1, s.drumProgram (state.drum).load());
}

Program& MixerScreenBase::pgm() const { return machine.sampler.getProgram (pgmIndex()); }

int MixerScreenBase::noteForChannel (int ch) const
{
    return pgm().padNote[(size_t) (machine.padBank * 16 + juce::jlimit (0, 15, ch))];
}

NoteParams& MixerScreenBase::stereoParams (int ch) const { return machine.sampler.stereoMix (state.drum, noteForChannel (ch)); }
NoteParams& MixerScreenBase::indivParams (int ch) const { return machine.sampler.indivFxMix (state.drum, noteForChannel (ch)); }

void MixerScreenBase::tabs (LcdScreen& lcd, const juce::String& f6)
{
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { tabNames[0], tabNames[1], tabNames[2], tabNames[3], tabNames[4], f6 });
    const int x0 = page * 41 + 1;
    lcd.fillRect (x0, 50, 40, 10, false);
    lcd.rect (x0, 50, 40, 10);
    lcd.text (x0 + (40 - tabNames[page].length() * LcdScreen::charW) / 2, 50, tabNames[page]);
}

void MixerScreenBase::onFunction (int f)
{
    if (f >= 1 && f <= 5)
    {
        if (f - 1 == page)
            machine.showScreen (std::make_unique<MixerSelectDrumScreen> (machine));
        else
            showPage (machine, f - 1);
    }
}

// ============================================================== DRUM 1-4
void MixerSelectDrumScreen::draw (LcdScreen& lcd)
{
    lcd.clear();
    lcd.fillRect (0, 0, 248, 10, true);
    lcd.text ((248 - 19 * LcdScreen::charW) / 2, 0, "Select drum to mix:", true);
    auto& s = machine.sampler;
    for (int d = 0; d < Sampler::numDrums; ++d)
    {
        const int p = juce::jlimit (0, s.getNumPrograms() - 1, s.drumProgram (d).load());
        lcd.text (12, 10 + d * 10, "DRUM" + juce::String (d + 1) + ": Pgm" + juce::String (p + 1).paddedLeft (' ', 3)
                                     + "-" + s.getProgram (p).name);
    }
    for (int i = 0; i < 4; ++i)
    {
        const int x0 = i * 41 + 1;
        lcd.fillRect (x0, 50, 40, 10, true);
        lcd.text (x0 + 5, 50, "DRUM" + juce::String (i + 1), true);
    }
}

void MixerSelectDrumScreen::onFunction (int f)
{
    if (f < 1 || f > 4)
        return;
    MixerScreenBase::state.drum = f - 1;
    MixerScreenBase::showPage (machine, MixerScreenBase::state.page);
}

// ============================================================== STEREO / INDIV / FXsend
MixerStripScreen::MixerStripScreen (Machine& m, int p) : MixerScreenBase (m)
{
    page = p;
}

int MixerStripScreen::value (int ch, int row) const
{
    const auto& sp = stereoParams (ch);
    const auto& ip = indivParams (ch);
    switch (page)
    {
        case 0: return row == 0 ? sp.level.load() : sp.pan.load();
        case 1: return row == 0 ? (ip.followStereo ? sp.level.load() : ip.indivLevel.load()) : ip.indivOut.load();
        default: return row == 0 ? ip.fxLevel.load() : ip.fxPath.load();
    }
}

void MixerStripScreen::change (int ch, int row, int steps)
{
    auto& sp = stereoParams (ch);
    auto& ip = indivParams (ch);
    auto add = [steps] (std::atomic<int>& a, int lo, int hi) { a = juce::jlimit (lo, hi, a.load() + steps); };
    switch (page)
    {
        case 0:
            if (row == 0) add (sp.level, 0, 100); else add (sp.pan, -50, 50);
            if (machine.sampler.recordMixChanges.load())
                machine.sequencer.recordMixChange (noteForChannel (ch), row, row == 0 ? sp.level.load() : sp.pan.load());
            break;
        case 1:
            if (row == 0)
            {
                if (ip.followStereo) add (sp.level, 0, 100);
                else add (ip.indivLevel, 0, 100);
            }
            else add (ip.indivOut, 0, 12);
            break;
        default: if (row == 0) add (ip.fxLevel, 0, 100); else add (ip.fxPath, 0, 4); break;
    }
}

juce::String MixerStripScreen::rowText (int ch) const
{
    const int v = value (ch, 1);
    switch (page)
    {
        case 0: return fxPanText (v);
        case 1: return outName (v);
        default: return pathNames[v];
    }
}

void MixerStripScreen::draw (LcdScreen& lcd)
{
    lcd.clear();
    auto& S = state;
    const int ch = S.channel;
    const int note = noteForChannel (ch);
    // the selected channel's values on the top line
    juce::String top = padName (machine.padBank * 16 + ch) + " " + juce::String (note) + " ";
    if (page == 0)
        top << "Lev:" << juce::String (value (ch, 0)).paddedLeft (' ', 3) << " Pan:" << fxPanText (value (ch, 1));
    else if (page == 1)
        top << "Out:" << outName (value (ch, 1)).paddedRight (' ', 2) << " Lev:" << juce::String (value (ch, 0)).paddedLeft (' ', 3)
            << (indivParams (ch).followStereo ? "(St)" : "");
    else
        top << "Fx:" << pathNames[value (ch, 1)] << " Lev:" << juce::String (value (ch, 0)).paddedLeft (' ', 3);
    lcd.text (0, 0, top);
    lcd.text (248 - 5 * LcdScreen::charW, 0, "Drum" + juce::String (S.drum + 1));
    lcd.hline (0, 247, 10);

    for (int c = 0; c < 16; ++c)
    {
        const int x0 = 4 + c * 15;
        const int lev = value (c, 0);
        const int h = lev * 25 / 100;
        // bar
        lcd.rect (x0 + 4, 13, 7, 26);
        if (h > 0)
            lcd.fillRect (x0 + 5, 38 - h, 5, h, true);
        // pan / output / path
        if (page == 0)
        {
            const int pan = value (c, 1);
            lcd.hline (x0 + 2, x0 + 12, 45);
            const int px = x0 + 7 + pan * 5 / 50;
            lcd.vline (px, 42, 48);
            lcd.vline (x0 + 7, 44, 46);
        }
        else
        {
            const auto t = rowText (c);
            lcd.text (x0 + (15 - t.length() * LcdScreen::charW) / 2 + 1, 40, t);
        }
        const bool sel = c == ch || S.allChannels || S.selected[(size_t) c];
        if (sel)
        {
            if (S.row == 0)
            {
                lcd.rect (x0 + 1, 11, 13, 30);
                lcd.rect (x0 + 2, 12, 11, 28);
            }
            else
                lcd.invertRect (x0 + 1, 40, 14, 10);
        }
    }
    tabs (lcd, S.allChannels ? "ALL ON" : "ALL CH");
}

void MixerStripScreen::onWheel (int steps)
{
    auto& S = state;
    for (int c = 0; c < 16; ++c)
        if (c == S.channel || S.allChannels || S.selected[(size_t) c])
            change (c, S.row, steps);
    machine.requestRedraw();
}

void MixerStripScreen::onCursor (int dx, int dy)
{
    auto& S = state;
    if (dy != 0)
        S.row = dy > 0 ? 1 : 0;
    if (dx != 0)
    {
        S.channel = juce::jlimit (0, 15, S.channel + dx);
        S.selected.reset();
    }
    machine.requestRedraw();
}

void MixerStripScreen::onFunction (int f)
{
    if (f == 6)
    {
        state.allChannels = ! state.allChannels;
        machine.requestRedraw();
        return;
    }
    MixerScreenBase::onFunction (f);
}

void MixerStripScreen::onPad (int padIndex, int, int)
{
    auto& S = state;
    const int c = padIndex % 16;
    if (machine.isShiftHeld())
        S.selected.flip ((size_t) c);   // SHIFT + pads: several channels
    else
    {
        S.selected.reset();
        S.channel = c;
    }
    machine.requestRedraw();
}

void MixerStripScreen::onOpenWindow()
{
    machine.openWindow (std::make_unique<ChannelSettingsScreen> (machine));
}

// ============================================================== SETUP
MixerSetupScreen::MixerSetupScreen (Machine& m) : MixerScreenBase (m)
{
    page = 3;
    auto& s = machine.sampler;
    auto boolField = [] (const juce::String& label, int x, int y, std::atomic<bool>& a, juce::StringArray names)
    {
        Field f;
        f.label = label; f.x = x; f.y = y; f.width = 7;
        f.text = [&a, names] { return names[a ? 1 : 0]; };
        f.wheel = [&a] (int st) { a = st > 0; };
        return f;
    };
    fields.push_back (boolField ("Stereo mix source:", 6, 0, s.stereoMixSourceDrum, { "PROGRAM", "DRUM" }));
    fields.push_back (boolField ("Indiv/fx source:", 18, 10, s.indivFxSourceDrum, { "PROGRAM", "DRUM" }));
    fields.push_back (boolField ("Copy pgm mix to drum:", 0, 20, s.copyPgmMixToDrum, { "NO", "YES" }));
    fields.push_back (boolField ("Record mix changes:", 12, 30, s.recordMixChanges, { "NO", "YES" }));

    Field fd;
    fd.label = "FX drum:"; fd.x = 168; fd.y = 20; fd.width = 1;
    fd.text = [&s] { return juce::String (s.fxDrum.load() + 1); };
    fd.wheel = [&s] (int st) { s.fxDrum = juce::jlimit (0, Sampler::numDrums - 1, s.fxDrum.load() + st); };
    fd.numeric = [&s] (int v) { if (v >= 1 && v <= Sampler::numDrums) s.fxDrum = v - 1; };
    fields.push_back (fd);

    Field ml;
    ml.label = "Master level:"; ml.x = 30; ml.y = 40; ml.width = 6;
    ml.text = [&s] { return masterText (s.masterLevelDb.load()); };
    ml.wheel = [&s] (int st) { s.masterLevelDb = juce::jlimit (Sampler::masterLevelOff, 6, s.masterLevelDb.load() + st); };
    fields.push_back (ml);
}

void MixerSetupScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    tabs (lcd, "");
}

// ============================================================== FXedit
FxEditScreen::FxEditScreen (Machine& m) : MixerScreenBase (m)
{
    page = 4;
}

void FxEditScreen::draw (LcdScreen& lcd)
{
    lcd.clear();
    auto& S = state;
    auto& fx = pgm().fx[(size_t) S.fxSet];
    lcd.text (0, 0, "Drum:" + juce::String (S.drum + 1) + " Pgm:" + juce::String (pgmIndex() + 1).paddedLeft (' ', 2)
                        + "-" + pgm().name);
    lcd.text (0, 10, "Edit:");
    lcd.text (5 * LcdScreen::charW, 10, setNames[S.fxSet].paddedRight (' ', 9), onEditField);
    if (machine.sampler.fxDrum.load() != S.drum)
        lcd.text (126, 10, "(FX drum:" + juce::String (machine.sampler.fxDrum.load() + 1) + ")");

    // the chain: DIST - FILT - MOD - ECHO - REV, then the mixer
    const bool rev = isReverbSet (S.fxSet);
    const int y = 24;
    for (int i = 0; i < 6; ++i)
    {
        if (rev && i < 4)
            continue;
        const int x = 2 + i * 41;
        const bool on = fx.get (moduleOnParam[i]) != 0;
        lcd.rect (x, y, 34, 12);
        if (on)
            lcd.fillRect (x + 1, y + 1, 32, 10, true);
        const auto& t = moduleNames[i];
        lcd.text (x + (34 - t.length() * LcdScreen::charW) / 2, y + 1, t, on);
        if (i < 5 && ! (rev && i < 4))
            lcd.hline (x + 34, x + 40, y + 6);
        if (! onEditField && S.fxModule == i)
        {
            lcd.hline (x, x + 33, y + 14);
            lcd.hline (x, x + 33, y + 15);
        }
    }
    if (! rev)
    {
        const juce::StringArray patches { "MOD/ECHO>REV", "REV>MOD/ECHO", "MOD/ECHO+REV" };
        lcd.text (0, 40, "Patch:" + patches[fx.get (fxPatch)]);
    }
    else
    {
        const juce::StringArray inputs { "OWN SEND", "M SEND", "M DIST/FILT", "M MOD/ECHO", "M REVERB" };
        lcd.text (0, 40, "Input:" + inputs[fx.get (fxRevInput)]);
    }
    tabs (lcd, "ON/OFF");
}

void FxEditScreen::onCursor (int dx, int dy)
{
    auto& S = state;
    if (dy != 0)
        onEditField = dy < 0;
    else if (dx != 0 && ! onEditField)
    {
        const int lo = isReverbSet (S.fxSet) ? 4 : 0;
        S.fxModule = juce::jlimit (lo, 5, S.fxModule + dx);
    }
    machine.requestRedraw();
}

void FxEditScreen::onWheel (int steps)
{
    auto& S = state;
    if (onEditField)
    {
        S.fxSet = juce::jlimit (0, numFxSets - 1, S.fxSet + steps);
        if (isReverbSet (S.fxSet))
            S.fxModule = juce::jmax (4, S.fxModule);
    }
    else
        toggle();
    machine.requestRedraw();
}

void FxEditScreen::toggle()
{
    auto& fx = pgm().fx[(size_t) state.fxSet];
    const int p = moduleOnParam[state.fxModule];
    fx.set (p, fx.get (p) ? 0 : 1);
}

void FxEditScreen::onFunction (int f)
{
    if (f == 6)
    {
        if (! onEditField)
            toggle();
        machine.requestRedraw();
        return;
    }
    MixerScreenBase::onFunction (f);
}

void FxEditScreen::onOpenWindow()
{
    machine.openWindow (std::make_unique<EffectWindowScreen> (machine, state.fxSet, state.fxModule));
}

// ============================================================== windows
MixerWindow::MixerWindow (Machine& m, juce::String t) : MixerScreenBase (m), title (std::move (t)) {}

void MixerWindow::drawBackground (LcdScreen& lcd)
{
    lcd.fillRect (0, 0, 248, 50, false);
    lcd.fillRect (0, 0, 248, 9, true);
    lcd.text ((248 - title.length() * LcdScreen::charW) / 2, 0, title, true);
}

void MixerWindow::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    // the frame's sides (the soft keys close it at the bottom)
    lcd.vline (0, 0, 49);
    lcd.vline (247, 0, 49);
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, keys);
}

void MixerWindow::onFunction (int f)
{
    if (f == 4 && keys[3].isNotEmpty())
        machine.closeWindow();
    else if (f == 5 && keys[4].isNotEmpty())
        doIt();
}

// ---- Channel Settings
ChannelSettingsScreen::ChannelSettingsScreen (Machine& m) : MixerWindow (m, "Channel Settings")
{
    note = noteForChannel (state.channel);
    auto& s = machine.sampler;
    auto sp = [this, &s]() -> NoteParams& { return s.stereoMix (state.drum, note); };
    auto ip = [this, &s]() -> NoteParams& { return s.indivFxMix (state.drum, note); };
    auto num = [] (const juce::String& label, int x, int y, int w, std::function<std::atomic<int>&()> a, int lo, int hi)
    {
        Field f;
        f.label = label; f.x = x; f.y = y; f.width = w;
        f.text = [a, w] { return juce::String (a().load()).paddedLeft (' ', w); };
        f.wheel = [a, lo, hi] (int st) { a() = juce::jlimit (lo, hi, a().load() + st); };
        f.numeric = [a, lo, hi] (int v) { a() = juce::jlimit (lo, hi, v); };
        return f;
    };

    Field n;
    n.label = "Note:"; n.x = 6; n.y = 10; n.width = 6;
    n.text = [this] { const int p = pgm().padForNote (note); return juce::String (note) + "/" + padName (p); };
    n.wheel = [this] (int st) { note = juce::jlimit (firstDrumNote, lastNote, note + st); };
    n.numeric = [this] (int v) { if (v >= firstDrumNote && v <= lastNote) note = v; };
    fields.push_back (n);

    fields.push_back (num ("Stereo lev:", 6, 20, 3, [sp]() -> std::atomic<int>& { return sp().level; }, 0, 100));
    Field pan;
    pan.label = "Pan:"; pan.x = 120; pan.y = 20; pan.width = 3;
    pan.text = [sp] { return fxPanText (sp().pan); };
    pan.wheel = [sp] (int st) { sp().pan = juce::jlimit (-50, 50, sp().pan.load() + st); };
    fields.push_back (pan);

    Field out;
    out.label = "Indiv out:"; out.x = 12; out.y = 30; out.width = 2;
    out.text = [ip] { return outName (ip().indivOut); };
    out.wheel = [ip] (int st) { ip().indivOut = juce::jlimit (0, 12, ip().indivOut.load() + st); };
    fields.push_back (out);
    fields.push_back (num ("Lev:", 120, 30, 3, [ip]() -> std::atomic<int>& { return ip().indivLevel; }, 0, 100));
    Field fol;
    fol.label = "Follow:"; fol.x = 168; fol.y = 30; fol.width = 3;
    fol.text = [ip] { return ip().followStereo ? juce::String ("YES") : juce::String ("NO"); };
    fol.wheel = [ip] (int st) { ip().followStereo = st > 0 ? 1 : 0; };
    fields.push_back (fol);

    Field path;
    path.label = "Fx path:"; path.x = 24; path.y = 40; path.width = 2;
    path.text = [ip] { return pathNames[ip().fxPath]; };
    path.wheel = [ip] (int st) { ip().fxPath = juce::jlimit (0, 4, ip().fxPath.load() + st); };
    fields.push_back (path);
    fields.push_back (num ("Lev:", 120, 40, 3, [ip]() -> std::atomic<int>& { return ip().fxLevel; }, 0, 100));
}

void ChannelSettingsScreen::onPad (int, int padNote, int)
{
    note = padNote;
    machine.requestRedraw();
}

// ---- effect module windows
EffectWindowScreen::EffectWindowScreen (Machine& m, int s, int mod)
    : MixerWindow (m, setNames[s] + ": " + moduleTitles[mod]), set (s), module (mod)
{
    keys = mod == 5 ? std::array<juce::String, 6> { "", "", "", "CLOSE", "COPY", "" }
                    : std::array<juce::String, 6> { "SOLO", "BYPASS", "", "CLOSE", "COPY", "MIXER" };
    rebuild();
}

EffectWindowScreen::~EffectWindowScreen()
{
    auto& e = machine.sampler.effects;
    if (solo) { e.soloSet = -1; e.soloModule = -1; }
    if (bypass) { e.bypassSet = -1; e.bypassModule = -1; }
}

FxSettings& EffectWindowScreen::fx() const { return pgm().fx[(size_t) set]; }

void EffectWindowScreen::rebuild()
{
    fields.clear();
    focus = juce::jmax (0, focus);
    auto P = [this] (const juce::String& label, int x, int y, int w, int p, std::function<juce::String (int)> fmt)
    {
        Field f;
        f.label = label; f.x = x; f.y = y; f.width = w;
        f.text = [this, p, fmt, w]
        {
            const auto t = fmt (fx().get (p));
            // names to the left, numbers to the right
            return juce::CharacterFunctions::isLetter (t[0]) ? t.paddedRight (' ', w) : t.paddedLeft (' ', w);
        };
        const auto& info = fxParamInfo (p);
        const int step = info.max - info.min > 1000 ? 10 : 1;
        f.wheel = [this, p, step] (int st) { fx().set (p, fx().get (p) + st * step); };
        f.numeric = [this, p] (int v) { fx().set (p, v); };
        fields.push_back (f);
    };
    auto plain = [] (int v) { return juce::String (v); };
    auto sgn = [] (int v) { return v > 0 ? "+" + juce::String (v) : juce::String (v); };
    auto freq = [] (int v) { return fxFrequencyText (v); };
    auto pan = [] (int v) { return fxPanText (v); };
    auto ms = [] (int v) { return juce::String (v) + "ms"; };
    auto hz10 = [] (int v) { return juce::String (v / 10.0, 1); };
    auto names = [] (juce::StringArray n) { return [n] (int v) { return n[v]; }; };
    constexpr int cw = LcdScreen::charW;
    const int r1 = 10, r2 = 20, r3 = 30, r4 = 40;

    switch (module)
    {
        case 0:
            P ("Gain:", 6, r1, 2, fxDistGain, plain);
            P ("Level:", 90, r1, 2, fxDistLevel, plain);
            P ("Ring mod freq:", 6, r2, 6, fxRingFreq, [] (int v) { return juce::String (v) + "Hz"; });
            P ("Depth:", 6 + 22 * cw, r2, 3, fxRingDepth, plain);
            break;
        case 1:
            P ("High:", 6, r1, 6, fxHighFreq, freq);
            P ("", 6 + 12 * cw, r1, 3, fxHighGain, sgn);
            P ("Low:", 6 + 22 * cw, r1, 6, fxLowFreq, freq);
            P ("", 6 + 33 * cw, r1, 3, fxLowGain, sgn);
            P ("Mid1:", 6, r2, 6, fxMid1Freq, freq);
            P ("", 6 + 12 * cw, r2, 3, fxMid1Gain, sgn);
            P ("Q:", 6 + 16 * cw, r2, 2, fxMid1Q, plain);
            P ("Fm:", 6 + 21 * cw, r2, 4, fxMid1ModSpeed, hz10);
            P ("Dp:", 6 + 29 * cw, r2, 2, fxMid1ModDepth, plain);
            P ("Mid2:", 6, r3, 6, fxMid2Freq, freq);
            P ("", 6 + 12 * cw, r3, 3, fxMid2Gain, sgn);
            P ("Q:", 6 + 16 * cw, r3, 2, fxMid2Q, plain);
            P ("Fm:", 6 + 21 * cw, r3, 4, fxMid2ModSpeed, hz10);
            P ("Dp:", 6 + 29 * cw, r3, 2, fxMid2ModDepth, plain);
            break;
        case 2:
        {
            shownType = fx().get (fxModType);
            P ("Type:", 6, r1, 13, fxModType, names ({ "PHASE SHIFT", "FLANGE", "CHORUS", "ROTARY SPKR", "FMOD/AUTOPAN",
                                                       "PITCH SHIFT", "PITCH+FB" }));
            switch ((ModType) shownType)
            {
                case ModType::rotary:
                    P ("Slow:", 6, r2, 4, fxRotSpeed1, hz10);
                    P ("Fast:", 80, r2, 4, fxRotSpeed2, hz10);
                    P ("Accel:", 156, r2, 4, fxRotAccel, hz10);
                    P ("Speed switch ctrl:", 6, r3, 3, fxRotCtrl, plain);
                    P ("Depth:", 6, r4, 2, fxModDepth, plain);
                    break;
                case ModType::fmodAutopan:
                    P ("Fmod spd:", 6, r2, 4, fxModSpeed, hz10);
                    P ("Dp:", 104, r2, 2, fxModDepth, plain);
                    P ("Fb:", 140, r2, 3, fxModFeedback, sgn);
                    P ("Autopan spd:", 6, r3, 4, fxApSpeed, hz10);
                    P ("Dp:", 122, r3, 2, fxApDepth, plain);
                    P ("Mode:", 6, r4, 9, fxApMode, names ({ "L<>R", "L<>R+FADE", "R<>L+FADE", "TREMOLO" }));
                    break;
                case ModType::pitchShift:
                    P ("Pitch L:", 6, r2, 5, fxPitchL, sgn);
                    P ("R:", 100, r2, 5, fxPitchR, sgn);
                    break;
                case ModType::pitchFeedback:
                    P ("Pitch L:", 6, r2, 5, fxPitchL, sgn);
                    P ("R:", 100, r2, 5, fxPitchR, sgn);
                    P ("Delay L:", 6, r3, 5, fxPitchDlyL, ms);
                    P ("R:", 100, r3, 5, fxPitchDlyR, ms);
                    P ("Feedback L:", 6, r4, 2, fxPitchFbL, plain);
                    P ("R:", 100, r4, 2, fxPitchFbR, plain);
                    break;
                default:
                    P ("Speed:", 6, r2, 4, fxModSpeed, hz10);
                    P ("Depth:", 90, r2, 2, fxModDepth, plain);
                    P ("Feedback:", 6, r3, 3, fxModFeedback, sgn);
                    break;
            }
            break;
        }
        case 3:
            P ("Type:", 6, r1, 9, fxEchoType, names ({ "MONO L", "MONO L+R", "X-OVER", "STEREO" }));
            P ("Delay L:", 6, r2, 5, fxEchoDlyL, ms);
            P ("R:", 120, r2, 5, fxEchoDlyR, ms);
            P ("Fdbk L:", 6, r3, 2, fxEchoFbL, plain);
            P ("R:", 120, r3, 2, fxEchoFbR, plain);
            P ("Damp L:", 6, r4, 6, fxEchoHfL, freq);
            P ("R:", 96, r4, 6, fxEchoHfR, freq);
            P ("Ofs:", 168, r4, 4, fxEchoOffset, sgn);
            break;
        case 4:
            P ("Type:", 6, r1, 10, fxRevType, names ({ "LARGE HALL", "SMALL HALL", "LARGE ROOM", "SMALL ROOM",
                                                       "GATED 1", "GATED 2", "REVERSE" }));
            P ("Pre-delay:", 108, r1, 5, fxRevPredelay, ms);
            P ("Time:", 6, r2, 2, fxRevTime, plain);
            P ("Diffuse:", 60, r2, 2, fxRevDiffuse, plain);
            P ("Near:", 132, r2, 2, fxRevNear, plain);
            P ("Low damp:", 6, r3, 6, fxRevLf, freq);
            P ("High damp:", 114, r3, 6, fxRevHf, freq);
            if (isReverbSet (set))
                P ("Input:", 6, r4, 11, fxRevInput, names ({ "OWN SEND", "M SEND", "M DIST/FILT", "M MOD/ECHO", "M REVERB" }));
            break;
        default:
            if (! isReverbSet (set))
            {
                P ("Direct sig:", 6, r1, 3, fxDirect, names (onOff));
                P ("Patch:", 108, r1, 12, fxPatch, names ({ "MOD/ECHO>REV", "REV>MOD/ECHO", "MOD/ECHO+REV" }));
                P ("Dist/filt  lev:", 6, r2, 2, fxDistLev, plain);
                P ("pan:", 126, r2, 3, fxDistPan, pan);
                P ("Mod/echo   lev:", 6, r3, 2, fxModLev, plain);
                P ("pan:", 126, r3, 3, fxModPan, pan);
                P ("wid:", 180, r3, 2, fxModWid, plain);
                P ("Reverb     lev:", 6, r4, 2, fxRevLev, plain);
                P ("pan:", 126, r4, 3, fxRevPan, pan);
                P ("Out:", 180, r4, 3, fxOutput, names ({ "L/R", "1/2", "3/4", "5/6", "7/8" }));
            }
            else
            {
                P ("Direct sig:", 6, r1, 3, fxDirect, names (onOff));
                P ("Reverb lev:", 6, r2, 2, fxRevLev, plain);
                P ("pan:", 120, r2, 3, fxRevPan, pan);
            }
            break;
    }
    focus = juce::jlimit (0, juce::jmax (0, (int) fields.size() - 1), focus);
}

void EffectWindowScreen::draw (LcdScreen& lcd)
{
    MixerWindow::draw (lcd);
    if (module == 2 && (ModType) fx().get (fxModType) == ModType::pitchShift)
        lcd.text (6, 30, "(cents)");
    // SOLO / BYPASS shown pressed
    if (solo) lcd.invertRect (1, 50, 40, 10);
    if (bypass) lcd.invertRect (42, 50, 40, 10);
}

void EffectWindowScreen::onWheel (int steps)
{
    MixerWindow::onWheel (steps);
    if (module == 2 && fx().get (fxModType) != shownType)
        rebuild();
}

void EffectWindowScreen::onFunction (int f)
{
    auto& e = machine.sampler.effects;
    if (module < 5 && f == 1)
    {
        solo = ! solo;
        e.soloSet = solo ? set : -1;
        e.soloModule = solo ? module : -1;
        machine.requestRedraw();
    }
    else if (module < 5 && f == 2)
    {
        bypass = ! bypass;
        e.bypassSet = bypass ? set : -1;
        e.bypassModule = bypass ? module : -1;
        machine.requestRedraw();
    }
    else if (f == 5)
        machine.openWindow (std::make_unique<CopyEffectScreen> (machine, set));
    else if (module < 5 && f == 6)
    {
        const int s = set;
        auto& M = machine;
        M.closeWindow();
        M.openWindow (std::make_unique<EffectWindowScreen> (M, s, 5));
    }
    else
        MixerWindow::onFunction (f);
}

// ---- Copy Effect Settings
CopyEffectScreen::CopyEffectScreen (Machine& m, int s) : MixerWindow (m, "Copy Effect Settings")
{
    keys = { "", "", "", "CANCEL", "DO IT", "" };
    fromPgm = toPgm = pgmIndex();
    fromSet = toSet = s;
    auto& smp = machine.sampler;
    auto pgmField = [this, &smp] (const juce::String& label, int y, int& v)
    {
        Field f;
        f.label = label; f.x = 12; f.y = y; f.width = 19;
        f.text = [&v, &smp] { return juce::String (v + 1).paddedLeft (' ', 2) + "-" + smp.getProgram (v).name; };
        f.wheel = [&v, &smp] (int st) { v = juce::jlimit (0, smp.getNumPrograms() - 1, v + st); };
        return f;
    };
    auto setField = [] (int y, int& v)
    {
        Field f;
        f.label = "Effect:"; f.x = 30; f.y = y; f.width = 9;
        f.text = [&v] { return setNames[v]; };
        f.wheel = [&v] (int st) { v = juce::jlimit (0, numFxSets - 1, v + st); };
        return f;
    };
    fields.push_back (pgmField ("From pgm:", 10, fromPgm));
    fields.push_back (setField (20, fromSet));
    fields.push_back (pgmField ("  To pgm:", 30, toPgm));
    fields.push_back (setField (40, toSet));
}

void CopyEffectScreen::doIt()
{
    auto& s = machine.sampler;
    if (fromPgm != toPgm || fromSet != toSet)
        s.getProgram (toPgm).fx[(size_t) toSet].copyFrom (s.getProgram (fromPgm).fx[(size_t) fromSet]);
    machine.closeWindow();
}

} // namespace rks
