#include "ProgramScreens.h"
#include "Machine.h"
#include "NameScreen.h"
#include "TrimScreens.h"
#include "engine/SoundEdit.h"

namespace rks
{

ProgramState ProgramScreenBase::state;

namespace
{
constexpr int lastNote = firstDrumNote + numDrumNotes - 1;
const juce::StringArray varNames { "TUNING", "DECAY", "ATTACK", "FILTER" };

juce::String two (int v) { return juce::String (v).paddedLeft ('0', 2); }

juce::String padName (int pad)
{
    if (pad < 0)
        return "---";
    return juce::String::charToString ((juce::juce_wchar) ('A' + pad / 16)) + two (pad % 16 + 1);
}

// "60/C05" in a program, "--/OFF" for no note
juce::String noteIn (const Program& pg, int note)
{
    if (note < firstDrumNote)
        return "--/OFF";
    return juce::String (note) + "/" + padName (pg.padForNote (note));
}

juce::String soundNameIn (Sampler& s, int index)
{
    auto snd = s.getSound (index);
    return snd != nullptr ? snd->name : juce::String ("OFF");
}

juce::String soundOfNote (Sampler& s, Program& pg, int note)
{
    auto* np = pg.forNote (note);
    return np != nullptr ? soundNameIn (s, np->sampleIndex) : juce::String ("OFF");
}

juce::String newProgramName (Sampler& s)
{
    return "NewPgm-" + juce::String::charToString ((juce::juce_wchar) ('A' + juce::jmin (25, s.getNumPrograms())));
}
} // namespace

// ============================================================== base
void ProgramScreenBase::showPage (Machine& m, int p)
{
    switch (p)
    {
        case 1: state.page = 1; m.showScreen (std::make_unique<ProgramParamsScreen> (m)); break;
        case 2: state.page = 2; m.showScreen (std::make_unique<DrumSettingsScreen> (m)); break;
        case 3: m.showScreen (std::make_unique<PurgeScreen> (m)); break;
        default: state.page = 0; m.showScreen (std::make_unique<ProgramAssignScreen> (m)); break;
    }
}

int ProgramScreenBase::pgmIndex() const
{
    auto& s = machine.sampler;
    return juce::jlimit (0, s.getNumPrograms() - 1, s.drumProgram (state.drum).load());
}

Program& ProgramScreenBase::pgm() const { return machine.sampler.getProgram (pgmIndex()); }

NoteParams& ProgramScreenBase::params() const
{
    return *pgm().forNote (juce::jlimit (firstDrumNote, lastNote, state.note));
}

juce::String ProgramScreenBase::noteText (int note) const { return noteIn (pgm(), note); }
juce::String ProgramScreenBase::soundOf (int note) const { return soundOfNote (machine.sampler, pgm(), note); }
juce::String ProgramScreenBase::soundName (int index) const { return soundNameIn (machine.sampler, index); }

juce::String ProgramScreenBase::pgmText() const
{
    return juce::String (pgmIndex() + 1).paddedLeft (' ', 2) + "-" + pgm().name;
}

void ProgramScreenBase::wheelProgram (int steps)
{
    auto& s = machine.sampler;
    s.drumProgram (state.drum) = juce::jlimit (0, s.getNumPrograms() - 1, pgmIndex() + steps);
}

void ProgramScreenBase::playNote (int note)
{
    if (note >= firstDrumNote)
        machine.auditionNote (note, 127, 600);
}

void ProgramScreenBase::standardKeys (LcdScreen& lcd, int p)
{
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "ASSIGN", "PARAMS", "DRUM", "PURGE", "AUTO", "PLAY" });
    if (juce::isPositiveAndBelow (p, 4))
    {
        // the page shown: an open tab
        const int x0 = p * 41 + 1;
        lcd.fillRect (x0, 50, 40, 10, false);
        lcd.rect (x0, 50, 40, 10);
        const juce::String t = juce::StringArray { "ASSIGN", "PARAMS", "DRUM", "PURGE" }[p];
        lcd.text (x0 + (40 - t.length() * LcdScreen::charW) / 2, 50, t);
    }
}

void ProgramScreenBase::onFunction (int f)
{
    if (f >= 1 && f <= 4)
    {
        if (f - 1 == page)
            machine.showScreen (std::make_unique<SelectDrumScreen> (machine)); // DRUM 1-4 again
        else
            showPage (machine, f - 1);
    }
    else if (f == 5)
        machine.openWindow (std::make_unique<AutoChromaticScreen> (machine));
    else if (f == 6)
        playNote (state.note);
}

FieldScreen::Field ProgramScreenBase::number (const juce::String& label, int x, int y, int width,
                                              std::function<int()> get, std::function<void (int)> set, int lo, int hi)
{
    Field f;
    f.label = label; f.x = x; f.y = y; f.width = width;
    f.text = [get, width] { return juce::String (get()).paddedLeft (' ', width); };
    f.wheel = [get, set, lo, hi] (int s) { set (juce::jlimit (lo, hi, get() + s)); };
    f.numeric = [set, lo, hi] (int v) { set (juce::jlimit (lo, hi, v)); };
    return f;
}

FieldScreen::Field ProgramScreenBase::param (const juce::String& label, int x, int y, int width,
                                             std::atomic<int> NoteParams::* p, int lo, int hi)
{
    return number (label, x, y, width, [this, p] { return (params().*p).load(); },
                   [this, p] (int v) { (params().*p) = v; }, lo, hi);
}

FieldScreen::Field ProgramScreenBase::choice (const juce::String& label, int x, int y, int width,
                                              std::function<int()> get, std::function<void (int)> set, juce::StringArray names)
{
    Field f;
    f.label = label; f.x = x; f.y = y; f.width = width;
    f.text = [get, names] { return names[get()]; };
    f.wheel = [get, set, n = names.size()] (int s) { set (juce::jlimit (0, n - 1, get() + s)); };
    return f;
}

FieldScreen::Field ProgramScreenBase::noteField (const juce::String& label, int x, int y, std::function<int()> get,
                                                 std::function<void (int)> set, bool allowOff)
{
    Field f;
    f.label = label; f.x = x; f.y = y; f.width = 6;
    f.text = [this, get] { return noteText (get()); };
    f.wheel = [get, set, allowOff] (int s) { set (juce::jlimit (allowOff ? noteOff_ : firstDrumNote, lastNote, get() + s)); };
    f.numeric = [set, allowOff] (int v) { if (v >= firstDrumNote || (allowOff && v == noteOff_)) set (juce::jmin (lastNote, v)); };
    return f;
}

// ============================================================== DRUM 1-4
void SelectDrumScreen::draw (LcdScreen& lcd)
{
    lcd.clear();
    lcd.fillRect (0, 0, 248, 10, true);
    lcd.text ((248 - 20 * LcdScreen::charW) / 2, 0, "Select drum to edit:", true);
    auto& s = machine.sampler;
    for (int d = 0; d < Sampler::numDrums; ++d)
    {
        const int p = juce::jlimit (0, s.getNumPrograms() - 1, s.drumProgram (d).load());
        lcd.text (12, 10 + d * 10, "DRUM" + juce::String (d + 1) + ": Pgm" + juce::String (p + 1).paddedLeft (' ', 3)
                                     + "-" + s.getProgram (p).name);
    }
    lcd.fillRect (0, 50, 248, 10, false);
    for (int i = 0; i < 4; ++i)
    {
        const int x0 = i * 41 + 1;
        lcd.fillRect (x0, 50, 40, 10, true);
        lcd.text (x0 + 5, 50, "DRUM" + juce::String (i + 1), true);
    }
}

void SelectDrumScreen::onFunction (int f)
{
    if (f < 1 || f > 4)
        return;
    ProgramScreenBase::state.drum = f - 1;
    ProgramScreenBase::showPage (machine, ProgramScreenBase::state.page);
}

// ============================================================== ASSIGN
ProgramAssignScreen::ProgramAssignScreen (Machine& m) : ProgramScreenBase (m)
{
    page = 0;
    rebuild();
}

void ProgramAssignScreen::rebuild()
{
    const int keep = focus;
    fields.clear();
    auto& s = machine.sampler;

    Field pg;
    pg.label = "Pgm:"; pg.x = 6; pg.y = 0; pg.width = 19;
    pg.text = [this] { return pgmText(); };
    pg.wheel = [this] (int st) { wheelProgram (st); };
    fields.push_back (pg);

    Field pad;
    pad.label = "Pad:"; pad.x = 6; pad.y = 10; pad.width = 3;
    pad.text = [] { return padName (state.pad); };
    pad.wheel = [this] (int st) { state.pad = juce::jlimit (0, numPads - 1, state.pad + st); state.note = pgm().padNote[(size_t) state.pad]; };
    fields.push_back (pad);

    fields.push_back (number ("=Note:", 48, 10, 2, [this] { return pgm().padNote[(size_t) state.pad].load(); },
                              [this] (int v) { machine.sampler.setPadNote (pgmIndex(), state.pad, v); state.note = v; },
                              firstDrumNote, lastNote));
    fields.push_back (choice ("Pad assign:", 138, 10, 7, [this] { return pgm().masterAssign ? 1 : 0; },
                              [this] (int v) { machine.sampler.setMasterAssign (pgmIndex(), v == 1); }, { "PROGRAM", "MASTER" }));
    fields.push_back (number ("Note:", 6, 20, 2, [] { return state.note; },
                              [] (int v) { state.note = v; }, firstDrumNote, lastNote));

    Field snd;
    snd.label = "=Snd:"; snd.x = 48; snd.y = 20; snd.width = 16;
    snd.text = [this] { return soundName (params().sampleIndex); };
    snd.wheel = [this, &s] (int st) { params().sampleIndex = juce::jlimit (-1, s.getNumSounds() - 1, params().sampleIndex + st); };
    fields.push_back (snd);

    fields.push_back (choice ("Mode:", 6, 40, 6, [this] { return params().soundMode.load(); },
                              [this] (int v) { params().soundMode = v; }, { "NORMAL", "SIMULT", "VEL SW", "DCY SW" }));

    shownMode = params().soundMode;
    const auto mode = (SoundMode) shownMode;
    if (mode == SoundMode::simult)
    {
        fields.push_back (noteField ("Also play note:", 96, 30, [this] { return params().optNote1.load(); },
                                     [this] (int v) { params().optNote1 = v; }, true));
        fields.push_back (noteField ("Also play note:", 96, 40, [this] { return params().optNote2.load(); },
                                     [this] (int v) { params().optNote2 = v; }, true));
    }
    else if (mode == SoundMode::velSw || mode == SoundMode::dcySw)
    {
        const int hi = mode == SoundMode::velSw ? 127 : 100;
        for (int i = 0; i < 2; ++i)
        {
            auto over = i == 0 ? &NoteParams::optOver1 : &NoteParams::optOver2;
            auto use = i == 0 ? &NoteParams::optNote1 : &NoteParams::optNote2;
            fields.push_back (param ("If over:", 90, 30 + i * 10, 3, over, 0, hi));
            fields.push_back (noteField (", use:", 156, 30 + i * 10, [this, use] { return (params().*use).load(); },
                                         [this, use] (int v) { params().*use = v; }, true));
        }
    }
    focus = juce::jlimit (0, (int) fields.size() - 1, keep);
}

void ProgramAssignScreen::onWheel (int steps)
{
    FieldScreen::onWheel (steps);
    if (params().soundMode != shownMode)
        rebuild();
}

void ProgramAssignScreen::draw (LcdScreen& lcd)
{
    if (params().soundMode != shownMode)
        rebuild(); // another note was selected
    FieldScreen::draw (lcd);
    standardKeys (lcd, 0);
}

void ProgramAssignScreen::onPad (int padIndex, int note, int)
{
    state.pad = padIndex;
    state.note = note;
}

void ProgramAssignScreen::onOpenWindow()
{
    switch (focus)
    {
        case 0: machine.openWindow (std::make_unique<ProgramWindowScreen> (machine)); break;
        case 1: case 2: machine.openWindow (std::make_unique<AssignmentViewScreen> (machine)); break;
        case 3: machine.openWindow (std::make_unique<InitPadAssignScreen> (machine)); break;
        case 5: // Snd: the Sound window of the sound
            if (params().sampleIndex >= 0)
            {
                TrimScreenBase::state.sound = params().sampleIndex;
                machine.openWindow (std::make_unique<SoundWindowScreen> (machine));
            }
            break;
        default: break;
    }
}

// ============================================================== PARAMS
ProgramParamsScreen::ProgramParamsScreen (Machine& m) : ProgramScreenBase (m)
{
    page = 1;
    fields.push_back (number ("Pgm:", 6, 0, 2, [this] { return pgmIndex() + 1; },
                              [this] (int v) { wheelProgram (v - 1 - pgmIndex()); }, 1, Sampler::maxPrograms));
    Field note;
    note.label = "Note:"; note.x = 54; note.y = 0; note.width = 23;
    note.text = [this] { return noteText (state.note) + "-" + soundOf (state.note); };
    note.wheel = [this] (int st)
    {
        state.note = juce::jlimit (firstDrumNote, lastNote, state.note + st);
        const int p = pgm().padForNote (state.note);
        if (p >= 0) state.pad = p;
    };
    fields.push_back (note);
    fields.push_back (param ("Tune:", 156, 10, 4, &NoteParams::tune, -120, 120));
    fields.push_back (param ("Attack:", 6, 20, 3, &NoteParams::attack, 0, 100));
    fields.push_back (param ("Freq:", 96, 20, 3, &NoteParams::filterFreq, 0, 100));
    fields.push_back (param ("Decay:", 6, 30, 3, &NoteParams::decay, 0, 100));
    fields.push_back (param ("Reson:", 96, 30, 3, &NoteParams::filterRes, 0, 15));
    fields.push_back (choice ("Dcy md:", 6, 40, 5, [this] { return params().decayMode.load(); },
                              [this] (int v) { params().decayMode = v; }, { "END", "START" }));
    fields.push_back (choice ("", 174, 40, 8, [this] { return params().voiceOverlap.load(); },
                              [this] (int v) { params().voiceOverlap = v; }, { "POLY", "MONO", "NOTE OFF" }));
}

void ProgramParamsScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.text (6, 10, "<Envelope>");
    lcd.text (96, 10, "<Filter>");
    lcd.text (174, 20, "Voice");
    lcd.text (174, 30, "Overlap:");
    standardKeys (lcd, 1);
}

void ProgramParamsScreen::onPad (int padIndex, int note, int)
{
    state.pad = padIndex;
    state.note = note;
}

void ProgramParamsScreen::onOpenWindow()
{
    using K = NoteParamWindow::Kind;
    switch (focus)
    {
        case 0: machine.openWindow (std::make_unique<ProgramWindowScreen> (machine)); break;
        case 1: machine.openWindow (std::make_unique<CopyNoteParamsScreen> (machine)); break;
        case 2: machine.openWindow (std::make_unique<NoteParamWindow> (machine, K::pitch)); break;
        case 4: case 6: machine.openWindow (std::make_unique<NoteParamWindow> (machine, K::filter)); break;
        case 8: machine.openWindow (std::make_unique<NoteParamWindow> (machine, K::mute)); break;
        default: machine.openWindow (std::make_unique<NoteParamWindow> (machine, K::envelope)); break;
    }
}

// ============================================================== DRUM
DrumSettingsScreen::DrumSettingsScreen (Machine& m) : ProgramScreenBase (m)
{
    page = 2;
    auto& s = machine.sampler;
    auto& q = machine.sequencer;
    fields.push_back (number ("Drum:", 6, 0, 1, [] { return state.drum + 1; },
                              [this] (int v) { state.drum = v - 1; machine.requestRedraw(); }, 1, Sampler::numDrums));
    fields.push_back (choice ("Pad to internal sound:", 96, 0, 3, [&q] { return q.padToInternal ? 1 : 0; },
                              [&q] (int v) { q.padToInternal = v == 1; }, { "OFF", "ON" }));
    Field pg;
    pg.label = "Pgm:"; pg.x = 6; pg.y = 10; pg.width = 19;
    pg.text = [this] { return pgmText(); };
    pg.wheel = [this] (int st) { wheelProgram (st); };
    fields.push_back (pg);
    fields.push_back (choice ("Program Change:", 6, 20, 7, [&s] { return s.drumSettings[(size_t) state.drum].receiveProgramChange ? 0 : 1; },
                              [&s] (int v) { s.drumSettings[(size_t) state.drum].receiveProgramChange = v == 0; }, { "RECEIVE", "IGNORE" }));
    fields.push_back (choice ("MIDI volume:", 6, 30, 7, [&s] { return s.drumSettings[(size_t) state.drum].receiveVolume ? 0 : 1; },
                              [&s] (int v) { s.drumSettings[(size_t) state.drum].receiveVolume = v == 0; }, { "RECEIVE", "IGNORE" }));
    fields.push_back (number ("Current val.:", 132, 30, 3, [&s] { return s.drumSettings[(size_t) state.drum].midiVolume.load(); },
                              [&s] (int v) { s.drumSettings[(size_t) state.drum].midiVolume = v; }, 0, 127));
}

void DrumSettingsScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    standardKeys (lcd, 2);
}

void DrumSettingsScreen::onOpenWindow()
{
    if (focus == 2)
        machine.openWindow (std::make_unique<ProgramWindowScreen> (machine));
}

// ============================================================== PURGE
PurgeScreen::PurgeScreen (Machine& m) : ProgramScreenBase (m) { page = 3; }

void PurgeScreen::draw (LcdScreen& lcd)
{
    lcd.clear();
    const int unused = machine.sampler.countUnusedSounds();
    auto centre = [&lcd] (int y, const juce::String& t) { lcd.text ((248 - t.length() * LcdScreen::charW) / 2, y, t); };
    centre (0, "Pressing DO IT will erase");
    centre (10, "all sounds not used in");
    centre (20, "any program in memory.");
    centre (36, juce::String (unused) + (unused == 1 ? " sound" : " sounds") + " not used in any program.");
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "ASSIGN", "PARAMS", "DRUM", "PURGE", "", "DO IT" });
    const int x0 = 3 * 41 + 1;
    lcd.fillRect (x0, 50, 40, 10, false);
    lcd.rect (x0, 50, 40, 10);
    lcd.text (x0 + 5, 50, "PURGE");
}

void PurgeScreen::onFunction (int f)
{
    if (f == 6)
    {
        machine.sampler.purgeUnusedSounds();
        machine.requestRedraw();
    }
    else if (f != 5)
        ProgramScreenBase::onFunction (f);
}

// ============================================================== windows
ProgramWindow::ProgramWindow (Machine& m, juce::String t, int x, int w)
    : ProgramScreenBase (m), title (std::move (t)), wx (x), ww (w)
{
}

void ProgramWindow::drawBackground (LcdScreen& lcd)
{
    lcd.fillRect (wx, 0, ww, 50, false);
    lcd.rect (wx, 0, ww, 50);
    lcd.fillRect (wx, 0, ww, 9, true);
    lcd.text (wx + (ww - title.length() * LcdScreen::charW) / 2, 0, title, true);
}

void ProgramWindow::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, keys);
}

void ProgramWindow::onFunction (int f)
{
    if (f == 4 && keys[3].isNotEmpty())
        machine.closeWindow();
    else if (f == 5 && keys[4].isNotEmpty())
        doIt();
    else if (f == 6 && keys[5] == "PLAY")
        playNote (state.note);
}

// ---- Program (name, program change)
ProgramWindowScreen::ProgramWindowScreen (Machine& m) : ProgramWindow (m, "Program")
{
    keys = { "", "DELETE", "NEW", "CLOSE", "COPY", "" };
    Field name;
    name.label = "Program name:"; name.x = 30; name.y = 15; name.width = 16;
    name.text = [this] { return pgm().name; };
    name.wheel = [this] (int) { onPad (0, 0, 0); };
    fields.push_back (name);
    fields.push_back (number ("MIDI program change:", 30, 30, 3, [this] { return pgm().programChange; },
                              [this] (int v) { pgm().programChange = v; }, 1, 128));
}

void ProgramWindowScreen::onPad (int, int, int)
{
    if (focus != 0)
        return;
    auto& M = machine;
    const int p = pgmIndex();
    M.openWindow (std::make_unique<NameScreen> (M, pgm().name, 16, [&M, p] (const juce::String& n) { M.sampler.getProgram (p).name = n; }));
}

void ProgramWindowScreen::onFunction (int f)
{
    switch (f)
    {
        case 2: machine.openWindow (std::make_unique<DeleteProgramScreen> (machine)); break;
        case 3: machine.openWindow (std::make_unique<NewProgramScreen> (machine)); break;
        case 4: machine.closeWindow(); break;
        case 5: machine.openWindow (std::make_unique<CopyProgramScreen> (machine)); break;
        default: break;
    }
}

// ---- Delete Program
DeleteProgramScreen::DeleteProgramScreen (Machine& m) : ProgramWindow (m, "Delete Program")
{
    keys = { "", "", "ALLpgm", "CANCEL", "DO IT", "" };
    target = pgmIndex();
    auto& s = machine.sampler;
    Field f;
    f.label = "Pgm:"; f.x = 48; f.y = 12; f.width = 19;
    f.text = [this, &s] { return juce::String (target + 1).paddedLeft (' ', 2) + "-" + s.getProgram (target).name; };
    f.wheel = [this, &s] (int st) { target = juce::jlimit (0, s.getNumPrograms() - 1, target + st); };
    fields.push_back (f);
}

void DeleteProgramScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.text (48, 25, "Pressing DO IT will erase");
    lcd.text (48, 35, "this program!!");
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, keys);
}

void DeleteProgramScreen::onFunction (int f)
{
    if (f == 3)
        machine.openWindow (std::make_unique<DeleteAllProgramsScreen> (machine));
    else if (f == 4)
        machine.closeWindow();
    else if (f == 5)
    {
        machine.sampler.deleteProgram (target);
        showPage (machine, state.page);
    }
}

DeleteAllProgramsScreen::DeleteAllProgramsScreen (Machine& m) : ProgramWindow (m, "Delete ALL Programs")
{
    keys = { "", "", "", "CANCEL", "DO IT", "" };
}

void DeleteAllProgramsScreen::draw (LcdScreen& lcd)
{
    ProgramWindow::draw (lcd);
    lcd.text (48, 18, "Pressing DO IT will erase");
    lcd.text (48, 28, "ALL programs!!");
}

void DeleteAllProgramsScreen::doIt()
{
    machine.sampler.deleteAllPrograms();
    showPage (machine, state.page);
}

// ---- Create New Program
NewProgramScreen::NewProgramScreen (Machine& m) : ProgramWindow (m, "Create New Program")
{
    keys = { "", "", "", "CANCEL", "DO IT", "" };
    name = newProgramName (machine.sampler);
    pgmChange = juce::jmin (128, machine.sampler.getNumPrograms() + 1);
    Field n;
    n.label = "New name:"; n.x = 30; n.y = 15; n.width = 16;
    n.text = [this] { return name; };
    n.wheel = [this] (int) { onPad (0, 0, 0); };
    fields.push_back (n);
    fields.push_back (number ("MIDI program change:", 30, 30, 3, [this] { return pgmChange; },
                              [this] (int v) { pgmChange = v; }, 1, 128));
}

void NewProgramScreen::onPad (int, int, int)
{
    if (focus == 0)
        machine.openWindow (std::make_unique<NameScreen> (machine, name, 16, [this] (const juce::String& n) { name = n; }));
}

void NewProgramScreen::doIt()
{
    auto& s = machine.sampler;
    const int idx = s.addProgram (name);
    if (idx < 0)
        return; // all 24 programs are used
    s.getProgram (idx).programChange = pgmChange;
    s.drumProgram (state.drum) = idx;
    showPage (machine, state.page);
}

// ---- Copy Program
CopyProgramScreen::CopyProgramScreen (Machine& m) : ProgramWindow (m, "Copy Program")
{
    keys = { "", "", "", "CANCEL", "DO IT", "" };
    auto& s = machine.sampler;
    from = pgmIndex();
    to = juce::jmin (Sampler::maxPrograms - 1, s.getNumPrograms());
    Field f;
    f.label = "Pgm:"; f.x = 48; f.y = 35; f.width = 19;
    f.text = [this, &s]
    {
        return juce::String (to + 1).paddedLeft (' ', 2) + "-"
             + (to < s.getNumPrograms() ? s.getProgram (to).name : juce::String ("(no program)"));
    };
    f.wheel = [this, &s] (int st) { to = juce::jlimit (0, juce::jmin (Sampler::maxPrograms - 1, s.getNumPrograms()), to + st); };
    fields.push_back (f);
}

void CopyProgramScreen::draw (LcdScreen& lcd)
{
    ProgramWindow::draw (lcd);
    lcd.text (48, 12, "Pgm=" + juce::String (from + 1).paddedLeft (' ', 2) + "-" + machine.sampler.getProgram (from).name);
    lcd.text (72, 23, "| COPY");
}

void CopyProgramScreen::doIt()
{
    auto& s = machine.sampler;
    s.copyProgram (from, to);
    s.getProgram (to).programChange = to + 1;
    showPage (machine, state.page);
}

// ---- Assignment View
AssignmentViewScreen::AssignmentViewScreen (Machine& m) : ProgramWindow (m, "", 0, 248)
{
    keys = { "", "", "", "CLOSE", "", "" };
}

void AssignmentViewScreen::draw (LcdScreen& lcd)
{
    if (parent != nullptr) parent->draw (lcd);
    lcd.fillRect (0, 0, 248, 50, false);
    lcd.rect (0, 0, 248, 50);
    auto& pg = pgm();
    const int note = pg.padNote[(size_t) state.pad];
    lcd.fillRect (0, 0, 248, 9, true);
    lcd.text (4, 0, "Bank:" + juce::String::charToString ((juce::juce_wchar) ('A' + state.pad / 16)) + " Note:"
                        + juce::String (note) + "=" + soundOf (note), true);
    // the 16 pads of the bank, laid out like the pads (top row = PAD 13-16)
    const int bank = state.pad / 16;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
        {
            const int p = bank * 16 + (3 - row) * 4 + col;
            const int x = 30 + col * 50;
            const int y = 10 + row * 10;
            lcd.text (x, y, padName (p) + ":");
            lcd.text (x + 24, y, juce::String (pg.padNote[(size_t) p].load()), p == state.pad);
        }
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, keys);
}

void AssignmentViewScreen::onCursor (int dx, int dy)
{
    const int bank = state.pad / 16, i = state.pad % 16;
    int col = i % 4 + dx, row = i / 4 - dy; // up on the screen = higher pads
    col = juce::jlimit (0, 3, col);
    row = juce::jlimit (0, 3, row);
    state.pad = bank * 16 + row * 4 + col;
    state.note = pgm().padNote[(size_t) state.pad];
    machine.requestRedraw();
}

void AssignmentViewScreen::onWheel (int steps)
{
    // the selected pad's note
    auto& s = machine.sampler;
    const int note = juce::jlimit (firstDrumNote, lastNote, pgm().padNote[(size_t) state.pad] + steps);
    s.setPadNote (pgmIndex(), state.pad, note);
    state.note = note;
    machine.requestRedraw();
}

void AssignmentViewScreen::onPad (int padIndex, int note, int)
{
    state.pad = padIndex;
    state.note = note;
}

// ---- Initialize Pad Assign
InitPadAssignScreen::InitPadAssignScreen (Machine& m) : ProgramWindow (m, "Initialize Pad Assign")
{
    keys = { "", "", "", "CLOSE", "DO IT", "" };
    master = pgm().masterAssign ? 1 : 0;
    fields.push_back (choice ("Initialize pad assign:", 30, 22, 7, [this] { return master; },
                              [this] (int v) { master = v; }, { "PROGRAM", "MASTER" }));
}

void InitPadAssignScreen::doIt()
{
    machine.sampler.initPadAssign (pgmIndex(), master == 1);
    machine.closeWindow();
}

// ---- Copy Note Parameters
CopyNoteParamsScreen::CopyNoteParamsScreen (Machine& m) : ProgramWindow (m, "Copy Note Parameters")
{
    keys = { "", "", "", "CLOSE", "DO IT", "" };
    auto& s = machine.sampler;
    fromPgm = toPgm = pgmIndex();
    fromNote = toNote = state.note;
    auto pgmF = [this, &s] (int y, int* v)
    {
        Field f;
        f.label = "Prog:"; f.x = 16; f.y = y; f.width = 11;
        f.text = [&s, v] { return juce::String (*v + 1).paddedLeft (' ', 2) + "-" + s.getProgram (*v).name; };
        f.wheel = [&s, v] (int st) { *v = juce::jlimit (0, s.getNumPrograms() - 1, *v + st); };
        return f;
    };
    auto noteF = [&s] (int y, int* note, int* prog)
    {
        Field f;
        f.label = "Note:"; f.x = 118; f.y = y; f.width = 17;
        f.text = [&s, note, prog] { auto& pg = s.getProgram (*prog); return noteIn (pg, *note) + "-" + soundOfNote (s, pg, *note); };
        f.wheel = [note] (int st) { *note = juce::jlimit (firstDrumNote, lastNote, *note + st); };
        return f;
    };
    fields.push_back (pgmF (10, &fromPgm));
    fields.push_back (noteF (10, &fromNote, &fromPgm));
    fields.push_back (pgmF (30, &toPgm));
    fields.push_back (noteF (30, &toNote, &toPgm));
    Field copy;
    copy.x = 40; copy.y = 20; copy.width = 6; copy.selectable = false;
    copy.text = [] { return juce::String ("| COPY"); };
    fields.push_back (copy);
}

void CopyNoteParamsScreen::doIt()
{
    auto& s = machine.sampler;
    if (auto* dst = s.getProgram (toPgm).forNote (toNote))
        if (auto* src = s.getProgram (fromPgm).forNote (fromNote))
            if (dst != src)
                dst->copyFrom (*src);
    machine.closeWindow();
}

// ---- note parameter windows
NoteParamWindow::NoteParamWindow (Machine& m, Kind k)
    : ProgramWindow (m, k == Kind::envelope ? "Velo>>Env" : k == Kind::filter ? "Velo/Env>>Filter"
                       : k == Kind::pitch ? "Velo>>Pitch" : "Mute Assign"),
      kind (k)
{
    keys = { "", "", "", "CLOSE", "", "PLAY" };
    auto& s = machine.sampler;
    Field head;
    head.label = "Note:"; head.x = 16; head.y = 10; head.width = 23; head.selectable = false;
    head.text = [this] { return noteText (state.note) + "-" + soundOf (state.note); };
    fields.push_back (head);

    auto velo = [this, &s]
    {
        showsVelocity = true;
        Field v;
        v.label = "Velo:"; v.x = 170; v.y = 40; v.width = 3; v.selectable = false;
        v.text = [&s] { return juce::String (s.lastVelocity.load()).paddedLeft (' ', 3); };
        fields.push_back (v);
    };

    switch (k)
    {
        case Kind::envelope:
            fields.push_back (param ("Velo>>Attack:", 16, 20, 3, &NoteParams::veloAttack, 0, 100));
            fields.push_back (param ("Velo>>Start :", 16, 30, 3, &NoteParams::veloStart, 0, 100));
            fields.push_back (param ("Velo>>Level :", 16, 40, 3, &NoteParams::velToLevel, 0, 100));
            velo();
            break;
        case Kind::filter:
            fields.push_back (param ("Attack:", 16, 20, 3, &NoteParams::filterAttack, 0, 100));
            fields.push_back (param ("Velo>>Freq:", 130, 20, 3, &NoteParams::velToFilter, 0, 100));
            fields.push_back (param ("Decay :", 16, 30, 3, &NoteParams::filterDecay, 0, 100));
            fields.push_back (param ("Amount:", 16, 40, 3, &NoteParams::filterEnvAmount, 0, 100));
            velo();
            break;
        case Kind::pitch:
            fields.push_back (param ("Tune:", 16, 22, 4, &NoteParams::tune, -120, 120));
            fields.push_back (param ("Velo>>Pitch:", 106, 22, 4, &NoteParams::veloPitch, -120, 120));
            {
                // tempo of a beat loop sound after the sound tune and this note's tune
                Field t;
                t.label = "Prog tempo:"; t.x = 16; t.y = 34; t.width = 5; t.selectable = false;
                t.text = [this, &s]
                {
                    auto snd = s.getSound (params().sampleIndex);
                    if (snd == nullptr) return juce::String ("  ---");
                    const double tempo = soundedit::sampleTempo (*snd) * std::pow (2.0, (snd->tune + params().tune) / 120.0);
                    return tempo > 0.0 && tempo < 1000.0 ? juce::String (tempo, 1).paddedLeft (' ', 5) : juce::String ("  ---");
                };
                fields.push_back (t);
            }
            velo();
            break;
        case Kind::mute:
        {
            Field t;
            t.x = 16; t.y = 20; t.width = 20; t.selectable = false;
            t.text = [] { return juce::String ("Muted when these play:"); };
            fields.push_back (t);
            for (int i = 0; i < 2; ++i)
            {
                auto mn = i == 0 ? &NoteParams::muteNote1 : &NoteParams::muteNote2;
                Field f = noteField ("Note:", 28, 30 + i * 10, [this, mn] { return (params().*mn).load(); },
                                     [this, mn] (int v) { params().*mn = v; }, true);
                f.width = 23;
                f.text = [this, mn] { const int n = (params().*mn).load(); return noteText (n) + (n >= firstDrumNote ? "-" + soundOf (n) : juce::String()); };
                fields.push_back (f);
            }
            focus = 2;
            break;
        }
    }
    if (focus == 0)
        focus = 1;
}

void NoteParamWindow::onPad (int padIndex, int note, int)
{
    if (kind == Kind::mute && focus >= 2)
    {
        // hitting a pad enters its note in the selected Note: field
        (focus == 2 ? params().muteNote1 : params().muteNote2) = note;
        return;
    }
    state.pad = padIndex;
    state.note = note;
}

// ---- Auto Chromatic Assignment
AutoChromaticScreen::AutoChromaticScreen (Machine& m) : ProgramWindow (m, "Auto Chromatic Assignment", 0, 248)
{
    keys = { "", "", "", "CANCEL", "DO IT", "" };
    source = state.note;
    name = newProgramName (machine.sampler);
    Field src;
    src.label = "Source:"; src.x = 12; src.y = 10; src.width = 23;
    src.text = [this] { return noteText (source) + ":" + soundOf (source); };
    src.wheel = [this] (int st) { source = juce::jlimit (firstDrumNote, lastNote, source + st); };
    fields.push_back (src);
    fields.push_back (noteField ("Original key:", 12, 20, [this] { return originalKey; }, [this] (int v) { originalKey = v; }, false));
    fields.push_back (number ("Tune:", 12, 30, 4, [this] { return tune; }, [this] (int v) { tune = v; }, -120, 120));
    Field n;
    n.label = "Program name:"; n.x = 12; n.y = 40; n.width = 16;
    n.text = [this] { return name; };
    n.wheel = [this] (int)
    {
        machine.openWindow (std::make_unique<NameScreen> (machine, name, 16, [this] (const juce::String& nn) { name = nn; }));
    };
    fields.push_back (n);
}

void AutoChromaticScreen::onPad (int, int note, int)
{
    if (focus == 0) source = note;
    else if (focus == 1) originalKey = note;
    else if (focus == 3) fields[3].wheel (0);
}

void AutoChromaticScreen::doIt()
{
    auto& s = machine.sampler;
    NoteParams src;
    src.copyFrom (*pgm().forNote (source));
    const int idx = s.addProgram (name);
    if (idx < 0)
        return;
    auto& pg = s.getProgram (idx);
    for (int n = firstDrumNote; n <= lastNote; ++n)
    {
        auto* np = pg.forNote (n);
        np->copyFrom (src);
        np->tune = juce::jlimit (-120, 120, src.tune + (n - originalKey) * 10 + tune);
    }
    for (int i = 0; i < numPads; ++i)
        pg.padNote[(size_t) i] = firstDrumNote + i; // chromatic: A01 = 35 ... D16 = 98
    s.drumProgram (state.drum) = idx;
    showPage (machine, 0);
}

// ============================================================== NOTE VARIATION assign
NoteVariationAssignScreen::NoteVariationAssignScreen (Machine& m) : FieldScreen (m)
{
    auto& q = machine.sequencer;
    auto& s = machine.sampler;
    auto trackPgm = [this, &s]() -> Program& { return s.getProgram (s.drumProgram (machine.track().drum)); };

    Field note;
    note.label = "Assign note:"; note.x = 6; note.y = 0; note.width = 23;
    note.text = [&q, &s, trackPgm]
    {
        const int n = q.nvNote;
        return noteIn (trackPgm(), n) + (n >= firstDrumNote ? "-" + soundOfNote (s, trackPgm(), n) : juce::String());
    };
    note.wheel = [&q] (int st) { q.nvNote = juce::jlimit (noteOff_, lastNote, q.nvNote + st); };
    fields.push_back (note);

    Field par;
    par.label = "Parameter:"; par.x = 6; par.y = 20; par.width = 6;
    par.text = [&q] { return varNames[q.nvParam]; };
    par.wheel = [&q] (int st)
    {
        const int t = juce::jlimit (0, 3, q.nvParam + st);
        if (t != q.nvParam)
        {
            q.nvParam = t;
            q.nvLow = varMin (t);
            q.nvHigh = varMax (t);
        }
    };
    fields.push_back (par);

    auto range = [&q] (const char* label, int y, std::atomic<int>& v)
    {
        Field f;
        f.label = label; f.x = 138; f.y = y; f.width = 4;
        f.text = [&v] { return juce::String (v.load()).paddedLeft (' ', 4); };
        f.wheel = [&q, &v] (int st) { v = juce::jlimit (varMin (q.nvParam), varMax (q.nvParam), v + st); };
        f.numeric = [&q, &v] (int x) { v = juce::jlimit (varMin (q.nvParam), varMax (q.nvParam), x); };
        return f;
    };
    fields.push_back (range ("High range:", 15, q.nvHigh));
    fields.push_back (range ("Low  range:", 25, q.nvLow));

    Field cc;
    cc.label = "Assign NV slider to ctrl change:"; cc.x = 6; cc.y = 40; cc.width = 3;
    cc.text = [&q] { return q.nvCtrl < 0 ? juce::String ("OFF") : juce::String (q.nvCtrl.load()).paddedLeft (' ', 3); };
    cc.wheel = [&q] (int st) { q.nvCtrl = juce::jlimit (-1, 127, q.nvCtrl + st); };
    cc.numeric = [&q] (int v) { q.nvCtrl = juce::jlimit (0, 127, v); };
    fields.push_back (cc);
}

void NoteVariationAssignScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.hline (0, 247, 11);
    lcd.fillRect (0, 50, 248, 10, false);
}

void NoteVariationAssignScreen::onPad (int, int note, int)
{
    machine.sequencer.nvNote = note;
}

// ============================================================== 16 LEVELS
SixteenLevelsScreen::SixteenLevelsScreen (Machine& m) : FieldScreen (m)
{
    auto& M = machine;
    auto& s = machine.sampler;
    Field note;
    note.label = "Note :"; note.x = 30; note.y = 12; note.width = 23;
    note.text = [&M, &s]
    {
        auto& pg = s.getProgram (s.drumProgram (M.track().drum));
        return noteIn (pg, M.sixteenLevelsNote) + "-" + soundOfNote (s, pg, M.sixteenLevelsNote);
    };
    note.wheel = [&M] (int st) { M.sixteenLevelsNote = juce::jlimit (firstDrumNote, lastNote, M.sixteenLevelsNote + st); };
    fields.push_back (note);

    Field par;
    par.label = "Param:"; par.x = 30; par.y = 22; par.width = 8;
    par.text = [&M] { return juce::String (M.sixteenLevelsParam == 0 ? "VELOCITY" : "NOTE VAR"); };
    par.wheel = [&M] (int st) { M.sixteenLevelsParam = st > 0 ? 1 : 0; };
    fields.push_back (par);

    Field type;
    type.label = "Type:"; type.x = 30; type.y = 32; type.width = 6;
    type.text = [&M] { return M.sixteenLevelsParam == 0 ? juce::String() : varNames[M.sixteenLevelsType]; };
    type.wheel = [&M] (int st) { if (M.sixteenLevelsParam == 1) M.sixteenLevelsType = juce::jlimit (0, 3, M.sixteenLevelsType + st); };
    fields.push_back (type);

    Field key;
    key.label = ""; key.x = 108; key.y = 32; key.width = 19;
    key.text = [&M]
    {
        if (M.sixteenLevelsParam == 0 || M.sixteenLevelsType != (int) VarType::tuning)
            return juce::String();
        return "Original key pad:" + juce::String (M.sixteenLevelsKeyPad + 1).paddedLeft (' ', 2);
    };
    key.wheel = [&M] (int st) { M.sixteenLevelsKeyPad = juce::jlimit (0, 15, M.sixteenLevelsKeyPad + st); };
    fields.push_back (key);
}

void SixteenLevelsScreen::drawBackground (LcdScreen& lcd)
{
    lcd.fillRect (20, 0, 208, 50, false);
    lcd.rect (20, 0, 208, 50);
    lcd.fillRect (20, 0, 208, 9, true);
    lcd.text (20 + (208 - 16 * LcdScreen::charW) / 2, 0, "Assign 16 levels", true);
}

void SixteenLevelsScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "", "", "", "CANCEL", "TurnON", "" });
}

void SixteenLevelsScreen::onFunction (int f)
{
    if (f == 4)
        machine.closeWindow();
    else if (f == 5)
    {
        machine.sixteenLevels = true;
        machine.closeWindow();
    }
}

void SixteenLevelsScreen::onPad (int, int note, int)
{
    machine.sixteenLevelsNote = note;
}

} // namespace rks
