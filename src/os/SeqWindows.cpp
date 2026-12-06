#include "SeqWindows.h"
#include "Machine.h"

namespace rks
{

namespace
{
using Get = std::function<int()>;
using Set = std::function<void (int)>;

FieldScreen::Field listField (const juce::String& label, int x, int y, int width, const juce::StringArray& names,
                              Get get, Set set)
{
    FieldScreen::Field f;
    f.label = label; f.x = x; f.y = y; f.width = width;
    f.text = [names, get] { return names[juce::jlimit (0, names.size() - 1, get())]; };
    f.wheel = [names, get, set] (int d) { set (juce::jlimit (0, names.size() - 1, get() + d)); };
    return f;
}

FieldScreen::Field numberField (const juce::String& label, int x, int y, int width, int lo, int hi, Get get, Set set)
{
    FieldScreen::Field f;
    f.label = label; f.x = x; f.y = y; f.width = width;
    f.text = [get, width] { return juce::String (get()).paddedLeft (' ', width); };
    f.wheel = [get, set, lo, hi] (int d) { set (juce::jlimit (lo, hi, get() + d)); };
    f.numeric = [set, lo, hi] (int v) { set (juce::jlimit (lo, hi, v)); };
    return f;
}

juce::String padName (int pad)
{
    return juce::String::charToString ((juce::juce_wchar) ('A' + pad / 16)) + juce::String (pad % 16 + 1).paddedLeft ('0', 2);
}

const juce::StringArray countInNames { "OFF", "REC ONLY", "REC+PLAY" };
const juce::StringArray yesNo { "NO", "YES" };
const juce::StringArray offOn { "OFF", "ON" };
const juce::StringArray soundNames { "CLICK", "DRUM1", "DRUM2", "DRUM3", "DRUM4" };

// Metronome Sound: the pad fields take the next pad hit
class MetronomeSoundWindow : public WindowScreen
{
public:
    explicit MetronomeSoundWindow (Machine& m) : WindowScreen (m, "Metronome Sound") {}

    bool capturesPads() const override { return focus == 2 || focus == 4; }
    void onPad (int padIndex, int, int) override
    {
        auto& q = machine.sequencer;
        (focus == 2 ? q.clickAccentPad : q.clickNormalPad) = juce::jlimit (0, 63, padIndex);
        machine.updateClickNotes();
        machine.requestRedraw();
    }
};
} // namespace

std::unique_ptr<Screen> makeCountMetronomeWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "Count/Metronome");
    auto& q = m.sequencer;
    w->fields.push_back (listField ("Count in:", 6, 11, 8, countInNames,
                                    [&q] { return q.countInMode; }, [&q] (int v) { q.countInMode = v; }));
    w->fields.push_back (listField ("Rate:", 174, 11, 7, Sequencer::clickRateNames,
                                    [&q] { return q.clickRate; }, [&q] (int v) { q.clickRate = v; }));
    w->fields.push_back (listField ("In play:", 12, 20, 3, yesNo,
                                    [&q] { return q.clickInPlay ? 1 : 0; }, [&q] (int v) { q.clickInPlay = v != 0; }));
    w->fields.push_back (listField ("In rec:", 18, 29, 3, yesNo,
                                    [&q] { return q.clickInRec ? 1 : 0; }, [&q] (int v) { q.clickInRec = v != 0; }));
    w->fields.push_back (listField ("Wait for key:", 150, 29, 3, offOn,
                                    [&q] { return q.waitForKey ? 1 : 0; }, [&q] (int v) { q.waitForKey = v != 0; }));
    w->keys = { "", "SOUND", "", "CLOSE", "", "" };
    w->onF2 = [&m] { m.openWindow (makeMetronomeSoundWindow (m)); };
    return w;
}

std::unique_ptr<Screen> makeMetronomeSoundWindow (Machine& m)
{
    auto w = std::make_unique<MetronomeSoundWindow> (m);
    auto& q = m.sequencer;
    w->fields.push_back (listField ("Sound:", 6, 11, 5, soundNames,
                                    [&q] { return q.clickSource.load(); },
                                    [&q, &m] (int v) { q.clickSource = v; m.updateClickNotes(); }));
    w->fields.push_back (numberField ("Volume:", 162, 11, 3, 0, 100,
                                      [&q] { return q.clickVolume.load(); }, [&q] (int v) { q.clickVolume = v; }));
    FieldScreen::Field acc;
    acc.label = "Accent pad:"; acc.x = 0; acc.y = 20; acc.width = 3;
    acc.text = [&q] { return padName (q.clickAccentPad); };
    acc.wheel = [&q, &m] (int d) { q.clickAccentPad = juce::jlimit (0, 63, q.clickAccentPad + d); m.updateClickNotes(); };
    w->fields.push_back (acc);
    w->fields.push_back (numberField ("Velo:", 132, 20, 3, 1, 127,
                                      [&q] { return q.clickAccentVelo.load(); }, [&q] (int v) { q.clickAccentVelo = v; }));
    FieldScreen::Field nor;
    nor.label = "Normal pad:"; nor.x = 0; nor.y = 29; nor.width = 3;
    nor.text = [&q] { return padName (q.clickNormalPad); };
    nor.wheel = [&q, &m] (int d) { q.clickNormalPad = juce::jlimit (0, 63, q.clickNormalPad + d); m.updateClickNotes(); };
    w->fields.push_back (nor);
    w->fields.push_back (numberField ("Velo:", 132, 29, 3, 1, 127,
                                      [&q] { return q.clickNormalVelo.load(); }, [&q] (int v) { q.clickNormalVelo = v; }));
    w->fieldRows = 3;
    w->lines = { "(hit a pad to choose it)" };
    w->keys = { "", "", "", "CLOSE", "", "" };
    return w;
}

namespace
{
const std::array<int, 6> denominators { 1, 2, 4, 8, 16, 32 };

// Change Tsig: the bars and the new time signature are kept between openings
struct TsigState { int from = 1, to = 1, num = 4, den = 4; };
TsigState& tsigState() { static TsigState st; return st; }

// Tempo Change: entry 0 is the initial tempo (bar 1, 100 %); the others are the sequence's events
class TempoChangeWindow : public WindowScreen
{
public:
    explicit TempoChangeWindow (Machine& m) : WindowScreen (m, "Tempo Change")
    {
        auto& M = machine;
        auto seqTempo = [&M] { return M.seq().tempo; };
        fields.push_back (listField ("Tempo change:", 6, 11, 3, offOn,
                                     [&M] { return M.seq().tempoChangeOn ? 1 : 0; },
                                     [&M] (int v) { M.seq().tempoChangeOn = v != 0; }));
        Field init;
        init.label = "Initial:"; init.x = 150; init.y = 11; init.width = 5;
        init.text = [seqTempo] { return juce::String (seqTempo(), 1).paddedLeft (' ', 5); };
        init.wheel = [&M] (int d) { M.seq().tempo = juce::jlimit (30.0, 300.0, M.seq().tempo + d * (M.isShiftHeld() ? 1.0 : 0.1)); };
        init.numeric = [&M] (int v) { M.seq().tempo = juce::jlimit (30.0, 300.0, v / 10.0); };
        fields.push_back (init);

        Field ev;
        ev.label = "Event:"; ev.x = 6; ev.y = 20; ev.width = 2;
        ev.text = [this] { return juce::String (sel + 1).paddedLeft ('0', 2); };
        ev.wheel = [this] (int d) { sel = juce::jlimit (0, count() - 1, sel + d); };
        fields.push_back (ev);

        // bar . beat . clock of the selected event (the initial entry stays at 001.01.00)
        for (int k = 0; k < 3; ++k)
        {
            Field f;
            f.label = k == 0 ? juce::String ("At:") : juce::String ("."); f.x = k == 0 ? 60 : (k == 1 ? 96 : 114); f.y = 20;
            f.width = k == 0 ? 3 : 2;
            f.text = [this, k]
            {
                int bar = 0, beat = 0, clock = 0;
                machine.seq().split (tickOf (sel), bar, beat, clock);
                return k == 0 ? juce::String (bar + 1).paddedLeft ('0', 3)
                              : juce::String (k == 1 ? beat + 1 : clock).paddedLeft ('0', 2);
            };
            f.wheel = [this, k] (int d)
            {
                if (sel == 0) return;
                auto& sq = machine.seq();
                auto& c = sq.tempoChanges[(size_t) sel - 1];
                int bar, beat, clock;
                sq.split (c.tick, bar, beat, clock);
                if (k == 0) c.tick = sq.join (juce::jmax (0, bar + d), beat, clock);
                else c.tick += (int64_t) d * (k == 1 ? sq.beatTicks (bar) : 1);
                c.tick = juce::jlimit<int64_t> (1, juce::jmax<int64_t> (1, sq.lengthTicks() - 1), c.tick);
                reselect (c);
            };
            fields.push_back (f);
        }

        Field ratio;
        ratio.label = "Ratio:"; ratio.x = 150; ratio.y = 20; ratio.width = 6;
        ratio.text = [this] { return (juce::String (ratioOf (sel) / 10.0, 1) + "%").paddedLeft (' ', 6); };
        ratio.wheel = [this] (int d)
        {
            if (sel == 0) return;
            auto& c = machine.seq().tempoChanges[(size_t) sel - 1];
            c.ratio = juce::jlimit (1, 9999, c.ratio + d * (machine.isShiftHeld() ? 10 : 1));
        };
        ratio.numeric = [this] (int v)
        {
            if (sel > 0) machine.seq().tempoChanges[(size_t) sel - 1].ratio = juce::jlimit (1, 9999, v);
        };
        fields.push_back (ratio);

        keys = { "", "ADD", "DELETE", "CLOSE", "", "" };
        onF2 = [this] { add(); };
        onF3 = [this] { remove(); };
    }

    void draw (LcdScreen& lcd) override
    {
        WindowScreen::draw (lcd);
        // the tempo the selected event gives, and the next two events of the list
        const auto& sq = machine.seq();
        lcd.text (12, 29, "Tempo:" + juce::String (juce::jlimit (30.0, 300.0, sq.tempo * ratioOf (sel) / 1000.0), 1).paddedLeft (' ', 5)
                          + "   (" + juce::String (count()) + " events)");
        juce::String next;
        for (int i = sel + 1; i < juce::jmin (count(), sel + 3); ++i)
        {
            int bar, beat, clock;
            sq.split (tickOf (i), bar, beat, clock);
            next << juce::String (i + 1).paddedLeft ('0', 2) << ":" << juce::String (bar + 1).paddedLeft ('0', 3) << "."
                 << juce::String (beat + 1).paddedLeft ('0', 2) << " " << juce::String (ratioOf (i) / 10.0, 1) << "%  ";
        }
        lcd.text (12, 39, next.trimEnd());
    }

private:
    int sel = 0;

    int count() const { return 1 + (int) machine.seq().tempoChanges.size(); }
    int64_t tickOf (int i) const { return i == 0 ? 0 : machine.seq().tempoChanges[(size_t) i - 1].tick; }
    int ratioOf (int i) const { return i == 0 ? 1000 : machine.seq().tempoChanges[(size_t) i - 1].ratio; }

    void reselect (TempoChange c)
    {
        auto& v = machine.seq().tempoChanges;
        v[(size_t) sel - 1] = c;
        machine.seq().sortTempoChanges();
        for (int i = 0; i < (int) v.size(); ++i)
            if (v[(size_t) i].tick == c.tick && v[(size_t) i].ratio == c.ratio) { sel = i + 1; break; }
    }

    void add()
    {
        // a new event one bar after the selected one (or at the sequencer's position, if later)
        auto& sq = machine.seq();
        const int64_t base = tickOf (sel);
        int64_t t = juce::jmax (sq.barStart (sq.barAt (base) + 1), machine.sequencer.getTick());
        t = juce::jlimit<int64_t> (1, juce::jmax<int64_t> (1, sq.lengthTicks() - 1), t);
        sq.tempoChanges.push_back ({ t, ratioOf (sel) });
        sel = (int) sq.tempoChanges.size();
        reselect (sq.tempoChanges.back());
        machine.requestRedraw();
    }

    void remove()
    {
        if (sel == 0) return;
        auto& v = machine.seq().tempoChanges;
        v.erase (v.begin() + sel - 1);
        sel = juce::jmin (sel, count() - 1);
        machine.requestRedraw();
    }
};
} // namespace

std::unique_ptr<Screen> makeChangeTsigWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "Change Tsig");
    auto& st = tsigState();
    const auto& sq = m.seq();
    // starts at the bar the sequencer is in, with that bar's time signature
    const int cur = juce::jlimit (0, juce::jmax (0, sq.bars - 1), sq.barAt (m.sequencer.getTick()));
    st.from = st.to = cur + 1;
    st.num = sq.numOf (cur);
    st.den = sq.denOf (cur);
    auto bars = [&m] { return juce::jmax (1, m.seq().bars); };
    w->fields.push_back (numberField ("Bars:", 6, 11, 3, 1, 999,
                                      [&st] { return st.from; },
                                      [&st, bars] (int v) { st.from = juce::jmin (v, bars()); st.to = juce::jmax (st.to, st.from); }));
    w->fields.push_back (numberField ("-", 54, 11, 3, 1, 999,
                                      [&st] { return st.to; },
                                      [&st, bars] (int v) { st.to = juce::jmin (v, bars()); st.from = juce::jmin (st.to, st.from); }));
    w->fields.push_back (numberField ("Change Tsig to:", 6, 21, 2, 1, 32,
                                      [&st] { return st.num; }, [&st] (int v) { st.num = v; }));
    FieldScreen::Field den;
    den.label = "/"; den.x = 108; den.y = 21; den.width = 2;
    den.text = [&st] { return juce::String (st.den).paddedLeft (' ', 2); };
    den.wheel = [&st] (int d)
    {
        int i = 0;
        while (i < 5 && denominators[(size_t) i] < st.den) ++i;
        st.den = denominators[(size_t) juce::jlimit (0, 5, i + d)];
    };
    w->fields.push_back (den);
    w->fieldRows = 3;
    w->fields[0].text = [&st] { return juce::String (st.from).paddedLeft ('0', 3); };
    w->fields[1].text = [&st] { return juce::String (st.to).paddedLeft ('0', 3); };
    w->lines = { "(a shorter bar loses notes past end)" };
    w->keys = { "", "", "", "CANCEL", "DO IT", "" };
    w->doIt = [&m, &st]
    {
        m.takeUndoSnapshot();
        m.seq().applyTsig (st.from - 1, st.to - 1, st.num, st.den);
        m.sequencer.locate (juce::jlimit<int64_t> (0, m.seq().lengthTicks(), m.sequencer.getTick()));
        m.closeWindow();
    };
    return w;
}

std::unique_ptr<Screen> makeTempoChangeWindow (Machine& m)
{
    return std::make_unique<TempoChangeWindow> (m);
}

namespace
{
// bar . beat . clock fields for a time (as Now: on the MAIN screen)
void addTimeFields (std::vector<FieldScreen::Field>& fields, Machine& m, const juce::String& label, int x, int y,
                    std::function<int64_t&()> target)
{
    for (int k = 0; k < 3; ++k)
    {
        FieldScreen::Field f;
        f.label = k == 0 ? label : juce::String (".");
        f.x = k == 0 ? x : x + label.length() * 6 + (k == 1 ? 18 : 36);
        f.y = y;
        f.width = k == 0 ? 3 : 2;
        f.text = [&m, target, k]
        {
            int bar, beat, clock;
            m.seq().split (target(), bar, beat, clock);
            return k == 0 ? juce::String (bar + 1).paddedLeft ('0', 3) : juce::String (k == 1 ? beat + 1 : clock).paddedLeft ('0', 2);
        };
        f.wheel = [&m, target, k] (int d)
        {
            const auto& sq = m.seq();
            auto& t = target();
            int bar, beat, clock;
            sq.split (t, bar, beat, clock);
            if (k == 0) t = sq.join (juce::jmax (0, bar + d), beat, clock);
            else t += (int64_t) d * (k == 1 ? sq.beatTicks (bar) : 1);
            t = juce::jlimit<int64_t> (0, sq.lengthTicks(), t);
        };
        fields.push_back (f);
    }
}

const juce::StringArray eraseModes { "ALL EVENTS", "ALL EXCEPT", "ONLY ERASE" };
const juce::StringArray eraseTypes { "NOTES", "PITCH BEND", "CTRL", "PROG CHANGE", "CH PRESSURE", "POLY PRESS" };

struct EraseState { int track = -1; int64_t from = 0, to = 0; int mode = 0, type = 0, note = -1; };
EraseState& eraseState() { static EraseState st; return st; }

class EraseWindow : public WindowScreen
{
public:
    explicit EraseWindow (Machine& m) : WindowScreen (m, "Erase") {}
    // the Notes field takes the next pad hit
    bool capturesPads() const override { return focus == (int) fields.size() - 1; }
    void onPad (int, int note, int) override
    {
        eraseState().note = juce::jlimit (0, 127, note);
        machine.requestRedraw();
    }
};
} // namespace

std::unique_ptr<Screen> makeEraseWindow (Machine& m)
{
    auto w = std::make_unique<EraseWindow> (m);
    auto& st = eraseState();
    st.track = m.sequencer.currentTrack;
    st.from = 0;
    st.to = m.seq().lengthTicks();

    FieldScreen::Field tr;
    tr.label = "Track:"; tr.x = 6; tr.y = 11; tr.width = 3;
    tr.text = [&st] { return st.track < 0 ? juce::String ("ALL") : juce::String (st.track + 1).paddedLeft ('0', 2) + " "; };
    tr.wheel = [&st] (int d) { st.track = juce::jlimit (-1, 63, st.track + d); };
    tr.numeric = [&st] (int v) { st.track = juce::jlimit (0, 64, v) - 1; };
    w->fields.push_back (tr);
    addTimeFields (w->fields, m, "Time:", 72, 11, [&st]() -> int64_t& { return st.from; });
    addTimeFields (w->fields, m, "-", 156, 11, [&st]() -> int64_t& { return st.to; });
    w->fields.push_back (listField ("Erase:", 6, 21, 10, eraseModes, [&st] { return st.mode; }, [&st] (int v) { st.mode = v; }));
    w->fields.push_back (listField ("Type:", 144, 21, 11, eraseTypes, [&st] { return st.type; }, [&st] (int v) { st.type = v; }));
    FieldScreen::Field notes;
    notes.label = "Notes:"; notes.x = 6; notes.y = 31; notes.width = 3;
    notes.text = [&st] { return st.note < 0 ? juce::String ("ALL") : juce::String (st.note).paddedLeft (' ', 3); };
    notes.wheel = [&st] (int d) { st.note = juce::jlimit (-1, 127, st.note + d); };
    w->fields.push_back (notes);
    w->fieldRows = 3;
    w->lines = { "      (hit a pad to choose the note)" };
    w->keys = { "", "", "", "CANCEL", "DO IT", "" };
    w->doIt = [&m, &st]
    {
        m.takeUndoSnapshot();
        const int64_t from = juce::jmin (st.from, st.to), to = juce::jmax (st.from, st.to);
        for (int t = 0; t < 64; ++t)
        {
            if (st.track >= 0 && t != st.track) continue;
            auto& tr = m.seq().tracks[(size_t) t];
            auto inTime = [&] (int64_t tick) { return tick >= from && tick < to; };
            // ALL EVENTS: everything; ALL EXCEPT: all but the chosen type; ONLY ERASE: the chosen type
            auto erase = [&] (int64_t tick, bool isType)
            {
                if (! inTime (tick)) return false;
                if (st.mode == 0) return true;
                return st.mode == 1 ? ! isType : isType;
            };
            tr.events.erase (std::remove_if (tr.events.begin(), tr.events.end(), [&] (const NoteEvent& e)
            {
                return erase (e.tick, st.type == 0 && (st.note < 0 || e.note == st.note));
            }), tr.events.end());
            tr.midiEvents.erase (std::remove_if (tr.midiEvents.begin(), tr.midiEvents.end(), [&] (const MidiEvent& e)
            {
                return erase (e.tick, st.type == e.type + 1);
            }), tr.midiEvents.end());
            // recorded mixer changes are events too: no type of their own
            tr.mixEvents.erase (std::remove_if (tr.mixEvents.begin(), tr.mixEvents.end(), [&] (const MixEvent& e)
            {
                return erase (e.tick, false);
            }), tr.mixEvents.end());
        }
        m.closeWindow();
    };
    return w;
}

} // namespace rks
