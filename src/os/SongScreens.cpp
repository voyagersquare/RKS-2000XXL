#include "SongScreens.h"
#include "Machine.h"
#include "NameScreen.h"

namespace rks
{

static juce::String two (int v) { return juce::String (v).paddedLeft ('0', 2); }

static juce::String songText (Sequencer& q, int i)
{
    return two (i + 1) + "-" + q.songs[(size_t) i].name;
}

static juce::String seqText (Sequencer& q, int i)
{
    const auto& s = q.sequences[(size_t) juce::jlimit (0, 98, i)];
    return two (i + 1) + "-" + (s.used ? s.name : juce::String ("(Unused)"));
}

static void dottedH (LcdScreen& lcd, int x0, int x1, int y)
{
    for (int x = x0; x <= x1; x += 2)
        lcd.set (x, y, true);
}

static void dottedV (LcdScreen& lcd, int x, int y0, int y1)
{
    for (int y = y0; y <= y1; y += 2)
        lcd.set (x, y, true);
}

static void keepLoopInRange (Song& sg)
{
    const int last = juce::jmax (0, (int) sg.steps.size() - 1);
    sg.lastLoopStep = juce::jlimit (0, last, sg.lastLoopStep);
    sg.firstLoopStep = juce::jlimit (0, sg.lastLoopStep, sg.firstLoopStep);
}

// ------------------------------------------------------------------ windows
namespace
{

void closeWindows (Machine& m, int n)
{
    for (int i = 0; i < n; ++i)
        m.closeWindow();
}

std::unique_ptr<Screen> deleteAllSongsWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "Delete All Songs");
    w->lines.add ("Delete all songs?");
    w->doIt = [&m]
    {
        auto& q = m.sequencer;
        for (int i = 0; i < Sequencer::numSongs; ++i)
            q.songs[(size_t) i] = Sequencer::blankSong (i, q.defaultSongName);
        q.selectSongStep (0);
        closeWindows (m, 3);
    };
    return w;
}

std::unique_ptr<Screen> deleteSongWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "Delete Song");
    auto which = std::make_shared<int> (m.sequencer.currentSong);
    auto& q = m.sequencer;
    w->fields.push_back ({ "Song:", 36, 20, 19,
        [which, &q] { return songText (q, *which); },
        [which] (int d) { *which = juce::jlimit (0, Sequencer::numSongs - 1, *which + d); },
        [which] (int v) { *which = juce::jlimit (1, Sequencer::numSongs, v) - 1; } });
    w->keys = { "", "", "ALL SG", "CANCEL", "DO IT", "" };
    w->onF3 = [&m] { m.openWindow (deleteAllSongsWindow (m)); };
    w->doIt = [&m, which]
    {
        auto& sq = m.sequencer;
        sq.songs[(size_t) *which] = Sequencer::blankSong (*which, sq.defaultSongName);
        if (*which == sq.currentSong)
            sq.selectSongStep (0);
        closeWindows (m, 2);
    };
    return w;
}

std::unique_ptr<Screen> copySongWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "Copy Song");
    auto& q = m.sequencer;
    auto from = std::make_shared<int> (q.currentSong);
    auto to = std::make_shared<int> (q.currentSong);
    for (int i = 0; i < Sequencer::numSongs; ++i)
        if (! q.songs[(size_t) i].used) { *to = i; break; }
    w->fields.push_back ({ "Song:", 36, 12, 19,
        [from, &q] { return songText (q, *from); },
        [from] (int d) { *from = juce::jlimit (0, Sequencer::numSongs - 1, *from + d); },
        [from] (int v) { *from = juce::jlimit (1, Sequencer::numSongs, v) - 1; } });
    w->fields.push_back ({ "  to:", 36, 30, 19,
        [to, &q] { return songText (q, *to); },
        [to] (int d) { *to = juce::jlimit (0, Sequencer::numSongs - 1, *to + d); },
        [to] (int v) { *to = juce::jlimit (1, Sequencer::numSongs, v) - 1; } });
    w->doIt = [&m, from, to]
    {
        auto& sq = m.sequencer;
        if (*from != *to)
        {
            sq.songs[(size_t) *to] = sq.songs[(size_t) *from];
            if (*to == sq.currentSong)
                sq.selectSongStep (0);
        }
        closeWindows (m, 2);
    };
    return w;
}

std::unique_ptr<Screen> songWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "Song");
    auto& q = m.sequencer;
    auto* win = w.get();
    auto editName = [&m, win]
    {
        auto& sq = m.sequencer;
        if (win->focus == 0)
        {
            const int i = sq.currentSong;
            m.openWindow (std::make_unique<NameScreen> (m, sq.song().name, 16, [&m, i] (const juce::String& n)
            {
                auto& sg = m.sequencer.songs[(size_t) i];
                sg.name = n.trimEnd();
                sg.used = true;
            }));
        }
        else
            m.openWindow (std::make_unique<NameScreen> (m, sq.defaultSongName, 16, [&m] (const juce::String& n)
            {
                auto& s2 = m.sequencer;
                s2.defaultSongName = n.trimEnd();
                for (int i = 0; i < Sequencer::numSongs; ++i)        // the unused songs take the new default name
                    if (! s2.songs[(size_t) i].used)
                        s2.songs[(size_t) i].name = Sequencer::blankSong (i, s2.defaultSongName).name;
            }));
    };
    w->fields.push_back ({ "Song name:", 30, 14, 16,
        [&q] { return q.song().name; },
        [editName] (int) { editName(); }, {} });
    w->fields.push_back ({ "Default name:", 12, 26, 16,
        [&q] { return q.defaultSongName; },
        [editName] (int) { editName(); }, {} });
    w->nameField = -2;  // both fields are names
    w->editName = editName;
    w->keys = { "", "DELETE", "", "CLOSE", "COPY", "" };
    w->onF2 = [&m] { m.openWindow (deleteSongWindow (m)); };
    w->doIt = [&m] { m.openWindow (copySongWindow (m)); };
    return w;
}

std::unique_ptr<Screen> loopSongWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "Loop Song");
    auto& q = m.sequencer;
    auto stepText = [] (int v) { return juce::String (v + 1).paddedLeft (' ', 3); };
    w->fields.push_back ({ "First step:", 54, 12, 3,
        [&q, stepText] { return stepText (q.song().firstLoopStep); },
        [&q] (int d) { auto& sg = q.song(); sg.firstLoopStep += d; sg.lastLoopStep = juce::jmax (sg.lastLoopStep, sg.firstLoopStep); keepLoopInRange (sg); },
        [&q] (int v) { auto& sg = q.song(); sg.firstLoopStep = v - 1; sg.lastLoopStep = juce::jmax (sg.lastLoopStep, sg.firstLoopStep); keepLoopInRange (sg); } });
    w->fields.push_back ({ "Last step:", 60, 22, 3,
        [&q, stepText] { return stepText (q.song().lastLoopStep); },
        [&q] (int d) { auto& sg = q.song(); sg.lastLoopStep += d; sg.firstLoopStep = juce::jmin (sg.lastLoopStep, sg.firstLoopStep); keepLoopInRange (sg); },
        [&q] (int v) { auto& sg = q.song(); sg.lastLoopStep = v - 1; sg.firstLoopStep = juce::jmin (sg.lastLoopStep, sg.firstLoopStep); keepLoopInRange (sg); } });
    w->fields.push_back ({ "Number of steps:", 24, 32, 3,
        [&q] { auto& sg = q.song(); return juce::String (sg.lastLoopStep - sg.firstLoopStep + 1).paddedLeft (' ', 3); },
        [&q] (int d) { auto& sg = q.song(); sg.lastLoopStep += d; keepLoopInRange (sg); },
        [&q] (int v) { auto& sg = q.song(); sg.lastLoopStep = sg.firstLoopStep + v - 1; keepLoopInRange (sg); } });
    w->keys = { "", "", "", "CLOSE", "", "" };
    return w;
}

std::unique_ptr<Screen> convertSongWindow (Machine& m)
{
    auto w = std::make_unique<WindowScreen> (m, "Convert Song to Seq");
    auto& q = m.sequencer;
    auto from = std::make_shared<int> (q.currentSong);
    auto to = std::make_shared<int> (0);
    auto status = std::make_shared<int> (0);
    for (int i = 0; i < 99; ++i)
        if (! q.sequences[(size_t) i].used) { *to = i; break; }
    w->fields.push_back ({ "From song:", 24, 12, 19,
        [from, &q] { return songText (q, *from); },
        [from] (int d) { *from = juce::jlimit (0, Sequencer::numSongs - 1, *from + d); },
        [from] (int v) { *from = juce::jlimit (1, Sequencer::numSongs, v) - 1; } });
    w->fields.push_back ({ "To sequence:", 12, 22, 19,
        [to, &q] { return seqText (q, *to); },
        [to] (int d) { *to = juce::jlimit (0, 98, *to + d); },
        [to] (int v) { *to = juce::jlimit (1, 99, v) - 1; } });
    w->fields.push_back ({ "Track status:", 6, 36, 20,
        [status] { return Sequencer::convertTrackStatusNames[*status]; },
        [status] (int d) { *status = juce::jlimit (0, Sequencer::convertTrackStatusNames.size() - 1, *status + d); }, {} });
    w->keys = { "", "", "", "CLOSE", "DO IT", "" };
    w->doIt = [&m, from, to, status]
    {
        auto& sq = m.sequencer;
        if (sq.isPlaying())
            return;
        auto converted = Sequencer::songToSequence (sq.songs[(size_t) *from], sq.sequences, *status);
        if (converted.used)
            sq.sequences[(size_t) *to] = std::move (converted);
        m.closeWindow();
    };
    return w;
}

} // namespace

// ------------------------------------------------------------------ SONG screen
SongScreen::SongScreen (Machine& m) : FieldScreen (m)
{
    auto& M = machine;
    auto& q = M.sequencer;
    if (! q.isPlaying())
        q.selectSongStep (q.songStep);   // the sequence of the selected step

    fSong = (int) fields.size();
    fields.push_back ({ "Song:", 2, 2, 19,
        [&q] { return songText (q, q.currentSong); },
        [&q] (int d) { if (q.isPlaying()) return; q.currentSong = juce::jlimit (0, Sequencer::numSongs - 1, q.currentSong + d); q.selectSongStep (0); },
        [&q] (int v) { if (q.isPlaying()) return; q.currentSong = juce::jlimit (1, Sequencer::numSongs, v) - 1; q.selectSongStep (0); } });

    Field now;
    now.label = "Now:"; now.x = 168; now.y = 0; now.width = 9;
    now.text = [&q]
    {
        const auto pos = q.positionString();
        return juce::String (pos.substring (0, 3).getIntValue() + q.songBarsBefore()).paddedLeft ('0', 3) + pos.substring (3);
    };
    // the wheel moves through the bars of the whole song (stopped)
    now.wheel = [&q] (int d) { if (! q.isPlaying()) q.locateSongBar (q.songBar() + d); };
    now.numeric = [&q] (int v) { if (! q.isPlaying()) q.locateSongBar (juce::jmax (1, v) - 1); };
    fields.push_back (now);

    fields.push_back ({ "TEMPO:", 6, 13, 3,
        [&q] { return juce::String (q.masterTempo ? "MAS" : "SEQ"); },
        [&q] (int) { q.masterTempo = ! q.masterTempo; }, {} });

    fields.push_back ({ juce::String::charToString ((juce::juce_wchar) 0x2669) + ":", 18, 23, 5,
        [&M] { return juce::String (M.tempo(), 1).paddedLeft (' ', 5); },
        [&M] (int d) { M.setTempo (M.tempo() + d * (M.isShiftHeld() ? 1.0 : 0.1)); },
        [&M] (int v) { M.setTempo (v / 10.0); } });

    // the step list: the selected step in the middle row, the ones before / after above and below
    for (int row = 0; row < 3; ++row)
    {
        const int y = 23 + row * 8;
        const int rel = row - 1;
        auto idx = [&q, rel] { return q.songStep + rel; };
        auto stepCount = [&q] { return (int) q.song().steps.size(); };

        Field st;
        st.x = 77; st.y = y; st.width = 4; st.selectable = row == 1;
        st.text = [idx, stepCount]
        {
            const int i = idx();
            return (i < 0 || i >= stepCount()) ? juce::String() : juce::String (i + 1).paddedLeft (' ', 3);
        };
        if (row == 1)
        {
            st.wheel = [&q] (int d) { if (! q.isPlaying()) q.selectSongStep (q.songStep + d); };
            st.numeric = [&q] (int v) { if (! q.isPlaying()) q.selectSongStep (v - 1); };
        }

        Field sq;
        sq.x = 105; sq.y = y; sq.width = 19; sq.selectable = row == 1;
        sq.text = [idx, stepCount, &q]
        {
            const int i = idx();
            if (i == stepCount())
                return juce::String ("   (end of song)");
            if (i < 0 || i > stepCount())
                return juce::String();
            return seqText (q, q.song().steps[(size_t) i].seq);
        };
        if (row == 1)
        {
            auto setSeq = [&q] (int v)
            {
                auto& sg = q.song();
                if (q.songStep >= (int) sg.steps.size())
                    return;
                sg.steps[(size_t) q.songStep].seq = juce::jlimit (0, 98, v);
                if (! q.isPlaying())
                    q.selectSongStep (q.songStep);
            };
            sq.wheel = [&q, setSeq] (int d)
            {
                auto& sg = q.song();
                if (q.songStep < (int) sg.steps.size())
                    setSeq (sg.steps[(size_t) q.songStep].seq + d);
            };
            sq.numeric = [setSeq] (int v) { setSeq (v - 1); };
        }

        Field reps;
        reps.x = 227; reps.y = y; reps.width = 2; reps.selectable = row == 1;
        reps.text = [idx, stepCount, &q]
        {
            const int i = idx();
            return (i < 0 || i >= stepCount()) ? juce::String() : juce::String (q.song().steps[(size_t) i].reps).paddedLeft (' ', 2);
        };
        if (row == 1)
        {
            auto setReps = [&q] (int v)
            {
                auto& sg = q.song();
                if (q.songStep < (int) sg.steps.size())
                    sg.steps[(size_t) q.songStep].reps = juce::jlimit (1, 99, v);
            };
            reps.wheel = [&q, setReps] (int d)
            {
                auto& sg = q.song();
                if (q.songStep < (int) sg.steps.size())
                    setReps (sg.steps[(size_t) q.songStep].reps + d);
            };
            reps.numeric = setReps;
        }

        fields.push_back (st);
        fields.push_back (sq);
        fields.push_back (reps);

        if (row == 1)
        {
            fLoop = (int) fields.size();
            fields.push_back ({ "LOOP:", 12, 36, 3,
                [&q] { return juce::String (q.song().loop ? " ON" : "OFF"); },
                [&q] (int d) { q.song().loop = d > 0; keepLoopInRange (q.song()); }, {} });
        }
    }
    focus = fSong + 0;
    for (int i = 0; i < (int) fields.size(); ++i)
        if (fields[(size_t) i].selectable && fields[(size_t) i].x == 77) focus = i; // starts on the step
}

void SongScreen::draw (LcdScreen& lcd)
{
    FieldScreen::draw (lcd);
    // the frame and the table, drawn after the text so the glyph cells do not erase them
    lcd.hline (0, 150, 0);
    lcd.vline (150, 0, 10);
    lcd.hline (150, 247, 10);
    dottedH (lcd, 0, 148, 11);
    lcd.vline (247, 10, 48);
    lcd.hline (0, 247, 48);
    lcd.fillRect (77, 12, 24, 9, false);
    lcd.text (77, 11, "Step");
    lcd.fillRect (137, 12, 48, 9, false);
    lcd.text (137, 11, "Sequence");
    lcd.fillRect (221, 12, 24, 9, false);
    lcd.text (221, 11, "Reps");
    dottedH (lcd, 75, 246, 21);
    dottedV (lcd, 75, 12, 47);
    dottedV (lcd, 103, 12, 47);
    dottedV (lcd, 219, 12, 47);
    lcd.fillRect (0, 50, 248, 10, false);
    drawSoftKeys (lcd, { "", "", "", "CONVRT", "DELETE", "INSERT" });
}

void SongScreen::onFunction (int f)
{
    auto& q = machine.sequencer;
    auto& sg = q.song();
    if (f == 4)
    {
        machine.openWindow (convertSongWindow (machine));
        return;
    }
    if (q.isPlaying())
        return;
    if (f == 5 && q.songStep < (int) sg.steps.size())        // DELETE the selected step
    {
        sg.steps.erase (sg.steps.begin() + q.songStep);
        keepLoopInRange (sg);
        q.selectSongStep (q.songStep);
    }
    else if (f == 6 && (int) sg.steps.size() < Song::maxSteps) // INSERT a step before the selected one
    {
        SongStep st;
        st.seq = q.songStep < (int) sg.steps.size() ? sg.steps[(size_t) q.songStep].seq : q.currentSeq;
        sg.steps.insert (sg.steps.begin() + q.songStep, st);
        sg.used = true;
        keepLoopInRange (sg);
        q.selectSongStep (q.songStep);
    }
    machine.requestRedraw();
}

void SongScreen::onOpenWindow()
{
    if (focus == fSong)
        machine.openWindow (songWindow (machine));
    else if (focus == fLoop)
        machine.openWindow (loopSongWindow (machine));
}

} // namespace rks
