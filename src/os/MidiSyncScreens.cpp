#include "MidiSyncScreens.h"
#include "Machine.h"
#include "NameScreen.h"
#include "engine/MpcFiles.h"

namespace rks
{

using Q = Sequencer;

static void dottedH (LcdScreen& lcd, int x0, int x1, int y)
{
    for (int x = x0; x <= x1; x += 2)
        lcd.set (x, y, true);
}

static juce::String onOff (bool b) { return b ? juce::String ("ON") : juce::String ("OFF"); }

// a field that steps through a list of names
static FieldScreen::Field choice (const juce::String& label, int x, int y, int width, std::atomic<int>& v,
                                  const juce::StringArray& names)
{
    FieldScreen::Field f;
    f.label = label; f.x = x; f.y = y; f.width = width;
    f.text = [&v, &names] { return names[juce::jlimit (0, names.size() - 1, v.load())]; };
    f.wheel = [&v, &names] (int d) { v = juce::jlimit (0, names.size() - 1, v.load() + d); };
    return f;
}

static FieldScreen::Field toggle (const juce::String& label, int x, int y, std::atomic<bool>& v)
{
    FieldScreen::Field f;
    f.label = label; f.x = x; f.y = y; f.width = 3;
    f.text = [&v] { return onOff (v.load()); };
    f.wheel = [&v] (int d) { v = d > 0; };
    return f;
}

static FieldScreen::Field staticText (const juce::String& text, int x, int y)
{
    FieldScreen::Field f;
    f.label = text; f.x = x; f.y = y; f.width = 0; f.selectable = false;
    return f;
}

// ------------------------------------------------------------------ tabs
void MidiSyncScreenBase::drawTabs (LcdScreen& lcd, int page)
{
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "SYNC", "DUMP", "MIDIsw", "", page == 1 ? "DO IT" : "", "" });
    // the page shown: its key framed
    const int x0 = page * 41 + 1;
    const juce::String t = page == 0 ? "SYNC" : (page == 1 ? "DUMP" : "MIDIsw");
    lcd.fillRect (x0, 50, 40, 10, false);
    lcd.rect (x0, 50, 40, 10);
    lcd.text (x0 + (40 - t.length() * LcdScreen::charW) / 2, 50, t);
}

void MidiSyncScreenBase::onFunction (int f)
{
    if (f == 1)
        machine.showScreen (std::make_unique<SyncScreen> (machine));
    else if (f == 2)
        machine.showScreen (std::make_unique<DumpScreen> (machine));
    else if (f == 3)
        machine.showScreen (std::make_unique<MidiSwScreen> (machine));
}

// ------------------------------------------------------------------ SYNC
SyncScreen::SyncScreen (Machine& m) : MidiSyncScreenBase (m)
{
    auto& q = machine.sequencer;
    static const juce::StringArray inPorts { "1", "2" }, outPorts { " A", " B", "A/B" };
    fields.push_back (choice ("Sync In     (In:", 4, 1, 1, q.syncInPort, inPorts));
    fields.push_back (staticText (")", 106, 1));
    fields.push_back (choice ("Mode:", 4, 13, 10, q.syncInMode, Q::syncModeNames));
    fInExtra = (int) fields.size();
    fields.push_back ({});   // Shift early (MIDI CLOCK) or Frame rate (TIME CODE), set in draw()
    fields.push_back (toggle ("Receive MMC:", 4, 38, q.receiveMmc));

    fields.push_back (choice ("Sync Out (Out:", 128, 1, 3, q.syncOutPorts, outPorts));
    fields.push_back (staticText (")", 230, 1));
    fields.push_back (choice ("Mode:", 128, 13, 10, q.syncOutMode, Q::syncModeNames));
    fOutExtra = (int) fields.size();
    fields.push_back ({});   // Frame rate (TIME CODE)
    fields.push_back (toggle ("Send MMC:", 128, 38, q.sendMmc));
    focus = 0;
}

void SyncScreen::draw (LcdScreen& lcd)
{
    auto& q = machine.sequencer;
    auto frameRateField = [&q] (int x, int y)
    {
        return choice ("Frame rate:", x, y, 3, q.frameRate, Q::frameRateNames);
    };
    // the field under Mode: depends on the mode
    auto& in = fields[(size_t) fInExtra];
    if (q.syncInMode.load() == Q::syncMidiClock)
    {
        in = {};
        in.label = "Shift early(ms):"; in.x = 4; in.y = 23; in.width = 2;
        in.text = [&q] { return juce::String (q.shiftEarlyMs.load()).paddedLeft (' ', 2); };
        in.wheel = [&q] (int d) { q.shiftEarlyMs = juce::jlimit (0, 20, q.shiftEarlyMs.load() + d); };
        in.numeric = [&q] (int v) { q.shiftEarlyMs = juce::jlimit (0, 20, v); };
    }
    else if (q.syncInMode.load() == Q::syncTimeCode)
        in = frameRateField (4, 23);
    else
        in = staticText ("", 4, 23);

    auto& out = fields[(size_t) fOutExtra];
    out = q.syncOutMode.load() == Q::syncTimeCode ? frameRateField (128, 23) : staticText ("", 128, 23);
    if (! fields[(size_t) focus].selectable)
        focus = juce::jmax (0, focus - 1);

    FieldScreen::draw (lcd);
    lcd.rect (0, 0, 122, 49);
    lcd.rect (124, 0, 124, 49);
    dottedH (lcd, 1, 120, 11);
    dottedH (lcd, 125, 246, 11);
    drawTabs (lcd, 0);
}

// ------------------------------------------------------------------ MIDIsw
MidiSwScreen::MidiSwScreen (Machine& m) : MidiSyncScreenBase (m)
{
    auto& q = machine.sequencer;
    for (int i = 0; i < 4; ++i)
    {
        const int x0 = i * 62;
        fields.push_back (staticText ("Switch " + juce::String (i + 1), x0 + 7, 1));
        Field c;
        c.label = "Ctrl:"; c.x = x0 + 5; c.y = 14; c.width = 3;
        c.text = [&q, i] { const int v = q.midiSwCtrl[(size_t) i].load(); return v < 0 ? juce::String ("OFF") : juce::String (v).paddedLeft (' ', 3); };
        c.wheel = [&q, i] (int d) { q.midiSwCtrl[(size_t) i] = juce::jlimit (-1, 127, q.midiSwCtrl[(size_t) i].load() + d); };
        c.numeric = [&q, i] (int v) { q.midiSwCtrl[(size_t) i] = juce::jlimit (0, 127, v); };
        fields.push_back (c);
        fields.push_back (staticText ("Function:", x0 + 3, 25));
        Field f;
        f.x = x0 + 3; f.y = 36; f.width = 9;
        f.text = [&q, i] { return q.midiSwCtrl[(size_t) i].load() < 0 ? juce::String ("-") : Q::midiSwFunctionNames[q.midiSwFunction[(size_t) i].load()]; };
        f.wheel = [&q, i] (int d) { q.midiSwFunction[(size_t) i] = juce::jlimit (0, Q::midiSwFunctionNames.size() - 1, q.midiSwFunction[(size_t) i].load() + d); };
        fields.push_back (f);
    }
    focus = 1;
}

void MidiSwScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    lcd.rect (0, 0, 248, 49);
    for (int i = 1; i < 4; ++i)
        lcd.vline (i * 62, 0, 48);
    dottedH (lcd, 1, 246, 11);
    drawTabs (lcd, 2);
}

// ------------------------------------------------------------------ DUMP
DumpScreen::DumpScreen (Machine& m) : MidiSyncScreenBase (m)
{
    auto& q = machine.sequencer;
    static const juce::StringArray what { "SEQUENCE", "ALL SEQS & SONGS" }, ports { " A", " B", "A/B" };
    seq = q.currentSeq;
    Field w;
    w.label = "Dump:"; w.x = 4; w.y = 2; w.width = 16;
    w.text = [this] { return what[kind]; };
    w.wheel = [this] (int d) { kind = juce::jlimit (0, 1, kind + d); };
    fields.push_back (w);
    Field sq;
    sq.label = "Seq:"; sq.x = 4; sq.y = 13; sq.width = 19;
    sq.text = [this, &q]
    {
        if (kind != 0) return juce::String ("--");
        const auto& s = q.sequences[(size_t) seq];
        return juce::String (seq + 1).paddedLeft ('0', 2) + "-" + (s.used ? s.name : juce::String ("(Unused)"));
    };
    sq.wheel = [this] (int d) { seq = juce::jlimit (0, 98, seq + d); };
    sq.numeric = [this] (int v) { seq = juce::jlimit (1, 99, v) - 1; };
    fields.push_back (sq);
    Field out;
    out.label = "Send to MIDI out:"; out.x = 4; out.y = 24; out.width = 3;
    out.text = [this] { return ports[port]; };
    out.wheel = [this] (int d) { port = juce::jlimit (0, 2, port + d); };
    fields.push_back (out);
    fields.push_back (toggle ("Receive dumps:", 4, 35, q.dumpReceive));
}

void DumpScreen::onFunction (int f)
{
    if (f != 5)
    {
        MidiSyncScreenBase::onFunction (f);
        return;
    }
    // DO IT: send the dump as system exclusive messages
    auto& q = machine.sequencer;
    if (q.sysexPending() > 0)
        return;
    std::vector<juce::MidiMessage> msgs;
    if (kind == 0)
    {
        if (! q.sequences[(size_t) seq].used)
        {
            machine.dumpStatus = "The sequence is empty";
            machine.requestRedraw();
            return;
        }
        msgs = sysexdump::encode (sysexdump::sequence, seq, mpcfile::writeMid (q.sequences[(size_t) seq]));
    }
    else
        msgs = sysexdump::encode (sysexdump::allSeqs, 0, mpcfile::writeAll (q));
    machine.dumpStatus = "Sent: " + juce::String ((int) msgs.size()) + " messages";
    q.queueSysex (port + 1, std::move (msgs));
    machine.requestRedraw();
}

void DumpScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    const int pending = machine.sequencer.sysexPending();
    const auto status = pending > 0 ? "Sending... " + juce::String (pending) : machine.dumpStatus;
    lcd.text (248 - status.length() * LcdScreen::charW - 4, 35, status);
    drawTabs (lcd, 1);
}

// ------------------------------------------------------------------ MIDI monitor
namespace
{

class MidiMonitorWindow : public WindowScreen
{
public:
    MidiMonitorWindow (Machine& m, bool out) : WindowScreen (m, out ? "MIDI Output Monitor" : "MIDI Input Monitor"), output (out)
    {
        keys = { "", "", "", "CLOSE", "", "" };
        lit.fill (0.0);
    }
    bool animates() const override { return true; }
    void tick() override
    {
        auto& q = machine.sequencer;
        const double now = juce::Time::getMillisecondCounterHiRes();
        const uint64_t bits = output ? q.outActivity.exchange (0) : (uint64_t) q.inActivity.exchange (0);
        for (int i = 0; i < 32; ++i)
            if ((bits >> i) & 1)
                lit[(size_t) i] = now;
    }
    void draw (LcdScreen& lcd) override
    {
        WindowScreen::draw (lcd);
        const double now = juce::Time::getMillisecondCounterHiRes();
        const int rows = output ? 2 : 1;
        for (int r = 0; r < rows; ++r)
        {
            const int y = output ? 12 + r * 18 : 20;
            if (output)
                lcd.text (6, y + 6, r == 0 ? "A" : "B");
            for (int c = 0; c < 16; ++c)
            {
                const int x = 16 + c * 14;
                lcd.text (x + (c < 9 ? 3 : 0), y, juce::String (c + 1));
                lcd.rect (x + 1, y + 10, 9, 6);
                if (now - lit[(size_t) (r * 16 + c)] < 150.0)
                    lcd.fillRect (x + 1, y + 10, 9, 6, true);
            }
        }
    }

private:
    bool output;
    std::array<double, 32> lit {};
};

} // namespace

// ------------------------------------------------------------------ MIDI Input / Output windows
std::unique_ptr<Screen> makeMidiInputWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "MIDI Input");
    auto& q = m.sequencer;
    auto& f = w->fields;
    FieldScreen::Field ch;
    ch.label = "Receive ch:"; ch.x = 26; ch.y = 11; ch.width = 3;
    ch.text = [&q] { const int c = q.receiveCh.load(); return c < 0 ? juce::String ("ALL") : juce::String (c + 1).paddedLeft (' ', 3); };
    ch.wheel = [&q] (int d) { q.receiveCh = juce::jlimit (-1, 15, q.receiveCh.load() + d); };
    ch.numeric = [&q] (int v) { q.receiveCh = juce::jlimit (0, 16, v) - 1; };
    f.push_back (ch);
    f.push_back (staticText ("Prog change>", 116, 11));
    f.push_back (toggle ("Seq:", 188, 11, q.progChangeToSeq));
    f.push_back (staticText ("Sustain pedal to", 26, 20));
    f.push_back (toggle ("Duration:", 128, 20, q.sustainToDuration));
    f.push_back (toggle ("MIDI filter:", 26, 30, q.midiFilter));

    auto type = std::make_shared<int> (0);
    FieldScreen::Field ty;
    ty.label = "Type:"; ty.x = 26; ty.y = 39; ty.width = 16;
    ty.text = [type] { return Q::filterTypeNames[*type]; };
    ty.wheel = [type] (int d) { *type = juce::jlimit (0, Q::filterTypeNames.size() - 1, *type + d); };
    f.push_back (ty);
    FieldScreen::Field pass;
    pass.label = "Pass?:"; pass.x = 169; pass.y = 39; pass.width = 3;
    pass.text = [type, &q] { return juce::String (q.filterPass[(size_t) *type].load() ? "YES" : "NO"); };
    pass.wheel = [type, &q] (int d) { q.filterPass[(size_t) *type] = d > 0; };
    f.push_back (pass);

    w->separators = { 29 };
    w->keys = { "", "MONITR", "", "CLOSE", "", "" };
    w->onF2 = [&m] { m.openWindow (std::make_unique<MidiMonitorWindow> (m, false)); };
    return w;
}

std::unique_ptr<Screen> makeMidiOutputWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "MIDI Output");
    auto& q = m.sequencer;
    w->fields.push_back (choice ("Soft thru:", 44, 14, 8, q.softThru, Q::softThruNames));

    // the device (MIDI channel 1A..16B) whose name is shown and edited; the current track's first
    auto dev = std::make_shared<int> (juce::jmax (0, m.track().midiOut - 1));
    FieldScreen::Field num;
    num.label = "Device name:"; num.x = 32; num.y = 34; num.width = 3;
    num.text = [dev] { return juce::String (*dev % 16 + 1).paddedLeft (' ', 2) + (*dev >= 16 ? "B" : "A"); };
    num.wheel = [dev] (int d) { *dev = juce::jlimit (0, 31, *dev + d); };
    w->fields.push_back (num);

    auto* win = w.get();
    auto editName = [&m, dev]
    {
        m.openWindow (std::make_unique<NameScreen> (m, m.sequencer.deviceNames[(size_t) *dev], 8, [&m, dev] (const juce::String& n)
        {
            m.sequencer.deviceNames[(size_t) *dev] = n.trimEnd();
        }));
    };
    FieldScreen::Field name;
    name.label = "-"; name.x = 122; name.y = 34; name.width = 8;
    name.text = [&q, dev] { return q.deviceNames[(size_t) *dev]; };
    name.wheel = [editName] (int) { editName(); };
    w->fields.push_back (name);
    win->nameField = 2;
    win->editName = editName;

    w->separators = { 29 };
    w->keys = { "", "MONITR", "", "CLOSE", "PANIC", "" };
    w->onF2 = [&m] { m.openWindow (std::make_unique<MidiMonitorWindow> (m, true)); };
    w->doIt = [&q] { q.panicRequested = true; };   // F5 PANIC: all notes off on every channel
    return w;
}

} // namespace rks
