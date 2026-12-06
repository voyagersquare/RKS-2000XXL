// Headless tests of the sequencer: recording, timing correct, loop -> overdub,
// playback, REC replacing old notes, count-in, note repeat, erase.
// Build target: RKSTests (run it; exit code 0 = all passed).

#include "engine/Sequencer.h"

#include <iostream>
#include <memory>

using namespace rks;
using RecMode = Sequencer::RecMode;

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { ++failures; std::cerr << "FAILED line " << __LINE__ << ": " #cond "\n"; } } while (0)

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 480; // 10 ms

struct Rig
{
    std::unique_ptr<Sequencer> sp = std::make_unique<Sequencer>();   // too big for a Windows stack
    Sequencer& s = *sp;
    std::vector<std::pair<int64_t, int>> played; // (tick when emitted, note) for note-ons

    Rig()
    {
        s.prepare (sr, block);
        const juce::SpinLock::ScopedLockType sl (s.lock);
        s.seq().tempo = 120.0;
        s.seq().bars = 1;
        s.seq().loop = true;
    }

    // runs `n` blocks; `inject(blockIndex, midi)` may add live MIDI
    template <typename F>
    void run (int n, F inject)
    {
        for (int b = 0; b < n; ++b)
        {
            juce::MidiBuffer m;
            inject (b, m);
            s.process (m, block);
            for (const auto meta : m)
                if (meta.getMessage().isNoteOn())
                    played.push_back ({ s.getTick(), meta.getMessage().getNoteNumber() });
        }
    }
    void run (int n) { run (n, [] (int, juce::MidiBuffer&) {}); }

    void play (bool fromStart, RecMode mode)
    {
        const juce::SpinLock::ScopedLockType sl (s.lock);
        s.play (fromStart, mode);
    }
    void stop() { s.stop(); run (1); }
    std::vector<NoteEvent> events()
    {
        const juce::SpinLock::ScopedLockType sl (s.lock);
        return s.track().events;
    }
};

// 120 BPM, 96 PPQ: 192 ticks per second -> one bar (384 ticks) = 2 s = 200 blocks of 10 ms
int blockForTick (int64_t t) { return (int) (t / 192.0 * 100.0); }
} // namespace

int main()
{
    // ---- 1. record 4 notes slightly off the 1/16 grid, check timing correct
    {
        Rig r;
        r.play (true, RecMode::rec);
        const int64_t hits[] = { 2, 98, 190, 291 }; // near 0, 96, 192, 288
        r.run (190, [&] (int b, juce::MidiBuffer& m)
        {
            for (auto t : hits)
                if (b == blockForTick (t))
                {
                    m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0);
                    m.addEvent (juce::MidiMessage::noteOff (1, 36), block - 1);
                }
        });
        auto ev = r.events();
        CHECK (ev.size() == 4);
        if (ev.size() == 4)
        {
            CHECK (ev[0].tick == 0);
            CHECK (ev[1].tick == 96);
            CHECK (ev[2].tick == 192);
            CHECK (ev[3].tick == 288);
            CHECK (ev[0].duration > 0);
        }

        // ---- 2. after the loop wraps, REC becomes OVERDUB and the notes play back
        r.played.clear();
        r.run (200); // ticks ~365 -> wrap -> ~365 of the next pass (all 4 notes once)
        CHECK (r.s.getRecMode() == RecMode::overdub);
        int heard = 0;
        for (auto& p : r.played) if (p.second == 36) ++heard;
        CHECK (heard == 4);
        if (heard != 4) std::cerr << "  heard " << heard << "\n";
        CHECK (r.events().size() == 4); // overdub keeps them

        // ---- 3. REC again over the same track, no new notes: old notes are erased
        r.stop();
        r.play (true, RecMode::rec);
        r.run (205);
        CHECK (r.events().empty());
        r.stop();
    }

    // ---- 4. count-in: the position does not move during the first bar
    {
        Rig r;
        { const juce::SpinLock::ScopedLockType sl (r.s.lock); r.s.count = true; }
        r.play (true, RecMode::rec);
        r.run (150);
        CHECK (r.s.isCountingIn());
        CHECK (r.s.getTick() == 0);
        r.run (60);
        CHECK (! r.s.isCountingIn());
        CHECK (r.s.getTick() > 0);
        r.stop();
    }

    // ---- 5. note repeat: a held pad records on every 1/16 while recording
    {
        Rig r;
        r.play (true, RecMode::overdub);
        r.s.heldPadNote[0] = 40;
        r.s.heldPadVelocity[0] = 90;
        r.s.noteRepeat = true;
        r.run (100); // half a bar = 8 sixteenths
        r.s.noteRepeat = false;
        r.s.heldPadNote[0] = -1;
        auto ev = r.events();
        CHECK (ev.size() >= 8 && ev.size() <= 9);
        bool onGrid = true;
        for (auto& e : ev) onGrid = onGrid && (e.tick % 24 == 0) && e.note == 40;
        CHECK (onGrid);

        // ---- 6. erase: holding ERASE + pad while overdubbing removes that note
        r.run (110); // to the end of the bar
        r.s.eraseHeld = true;
        r.s.heldPadNote[0] = 40;
        r.run (205); // one full pass
        r.s.eraseHeld = false;
        r.s.heldPadNote[0] = -1;
        CHECK (r.events().empty());
        r.stop();
    }

    // ---- 7. playback without loop stops at the end
    {
        Rig r;
        { const juce::SpinLock::ScopedLockType sl (r.s.lock); r.s.seq().loop = false; }
        r.play (true, RecMode::none);
        r.run (210);
        CHECK (! r.s.isPlaying());
    }

    // ---- 8. NEXT SEQ: sequence 2 starts where sequence 1 ends
    {
        Rig r;
        {
            const juce::SpinLock::ScopedLockType sl (r.s.lock);
            auto& a = r.s.sequences[0];
            a.used = true; a.tracks[0].used = true; a.tracks[0].insert ({ 0, 36, 100, 24, 0 });
            auto& b = r.s.sequences[1];
            b = r.s.sequences[0];
            b.tracks[0].events.clear();
            b.tracks[0].insert ({ 0, 40, 100, 24, 0 });
            r.s.nextSeq = 1;
        }
        r.play (true, RecMode::none);
        r.run (150);
        CHECK (r.s.currentSeq == 0);
        r.run (60); // past the end of the bar
        CHECK (r.s.currentSeq == 1);
        CHECK (r.s.nextSeq == -1);
        bool heard40 = false;
        for (auto& p : r.played) heard40 = heard40 || p.second == 40;
        CHECK (heard40);
        r.stop();
    }

    // ---- 9. SOLO: only the solo track plays
    {
        Rig r;
        {
            const juce::SpinLock::ScopedLockType sl (r.s.lock);
            auto& a = r.s.seq();
            a.used = true;
            a.tracks[0].used = true; a.tracks[0].insert ({ 0, 36, 100, 24, 0 });
            a.tracks[1].used = true; a.tracks[1].insert ({ 0, 38, 100, 24, 0 });
            r.s.soloTrack = 1;
        }
        r.play (true, RecMode::none);
        r.run (20);
        bool heard36 = false, heard38 = false;
        for (auto& p : r.played) { heard36 = heard36 || p.second == 36; heard38 = heard38 || p.second == 38; }
        CHECK (! heard36);
        CHECK (heard38);
        r.stop();
    }

    // ---- 10. NOTE VARIATION: the slider's value goes with the assigned note (and is recorded);
    //          AFTER changes that note of the sequence, overdub records it
    {
        Rig r;
        r.s.nvNote = 37;
        r.s.nvParam = (int) VarType::tuning;
        r.s.nvLow = -120;
        r.s.nvHigh = 120;
        r.s.nvSlider = 1.0f;
        r.play (true, RecMode::overdub);
        r.run (60); // count-in
        bool sawVar = false;
        r.run (1, [] (int, juce::MidiBuffer& m) { m.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 100), 0); });
        r.run (1, [] (int, juce::MidiBuffer& m) { m.addEvent (juce::MidiMessage::noteOff (1, 37), 0); });
        r.stop();
        auto ev = r.events();
        CHECK (ev.size() == 1);
        if (! ev.empty())
        {
            CHECK (ev[0].varType == (int) VarType::tuning);
            CHECK (ev[0].tune == 120);
        }

        // playback: controller pair just before the note on
        r.s.nvSlider = 0.0f;
        r.s.nvAfter = true;
        r.play (true, RecMode::overdub);
        for (int b = 0; b < 200 && ! sawVar; ++b)
        {
            juce::MidiBuffer m;
            r.s.process (m, block);
            int hi = -1, lo = -1;
            for (const auto meta : m)
            {
                const auto msg = meta.getMessage();
                if (msg.isController() && msg.getControllerNumber() == varCcHigh) hi = msg.getControllerValue();
                if (msg.isController() && msg.getControllerNumber() == varCcLow) lo = msg.getControllerValue();
                if (msg.isNoteOn() && msg.getNoteNumber() == 37 && hi >= 0 && lo >= 0)
                {
                    const auto v = decodeVariation (hi, lo);
                    CHECK (v.value == -120); // AFTER: the slider (now at the bottom), not the recorded +120
                    sawVar = true;
                }
            }
        }
        CHECK (sawVar);
        r.stop();
        ev = r.events();
        CHECK (! ev.empty() && ev[0].tune == -120); // overdub recorded the slider
    }

    // ---- SONG: step 1 = Sq01 x2, step 2 = Sq02 x1; then the loop and CONVRT
    {
        Rig r;
        {
            const juce::SpinLock::ScopedLockType sl (r.s.lock);
            for (int i = 0; i < 2; ++i)
            {
                auto& sq = r.s.sequences[(size_t) i];
                sq.used = true; sq.tempo = 120.0; sq.bars = 1; sq.loop = true;
                sq.tracks[0].used = true;
                sq.tracks[0].events.push_back ({ 0, i == 0 ? 36 : 38, 100, 24 });
            }
            r.s.sequences[2].used = false;   // a step with an unused sequence is skipped
            auto& sg = r.s.song();
            sg.used = true;
            sg.steps = { { 0, 2 }, { 2, 1 }, { 1, 1 } };
            r.s.songMode = true;
            r.s.selectSongStep (0);
            r.s.play (false);
        }
        r.run (650); // 3 bars = 600 blocks, then the song has ended
        std::vector<int> notes;
        for (auto& p : r.played) notes.push_back (p.second);
        CHECK ((notes == std::vector<int> { 36, 36, 38 }));
        CHECK (! r.s.isPlaying());

        // loop: back from step 3 to step 3 -> Sq02 over and over
        {
            const juce::SpinLock::ScopedLockType sl (r.s.lock);
            auto& sg = r.s.song();
            sg.loop = true; sg.firstLoopStep = 2; sg.lastLoopStep = 2;
            r.s.selectSongStep (0);
            r.s.play (false);
        }
        r.played.clear();
        r.run (1050);  // 5 bars
        notes.clear();
        for (auto& p : r.played) notes.push_back (p.second);
        CHECK ((notes == std::vector<int> { 36, 36, 38, 38, 38, 38 }));
        CHECK (r.s.isPlaying());
        {
            const juce::SpinLock::ScopedLockType sl (r.s.lock);
            CHECK (r.s.songBarsBefore() == 2); // step 1 (Sq01 x2) and step 2 (unused) before step 3
        }
        r.stop();

        // CONVRT: one sequence of 3 bars with the notes at their song positions
        const juce::SpinLock::ScopedLockType sl (r.s.lock);
        auto conv = Sequencer::songToSequence (r.s.song(), r.s.sequences, 0);
        CHECK (conv.used && conv.bars == 3);
        const auto& ev = conv.tracks[0].events;
        CHECK (ev.size() == 3);
        if (ev.size() == 3)
            CHECK (ev[0].tick == 0 && ev[0].note == 36 && ev[1].tick == 384 && ev[2].tick == 768 && ev[2].note == 38);
        // OFF TRACKS IGNORED: a muted track is left out
        r.s.sequences[1].tracks[0].on = false;
        conv = Sequencer::songToSequence (r.s.song(), r.s.sequences, 1);
        CHECK (conv.tracks[0].events.size() == 2);
    }

    // ---- MIDI/SYNC: clock out, clock in, MMC in, program change -> sequence, channel filter, sustain
    {
        Rig r;
        r.s.syncOutMode = Sequencer::syncMidiClock;
        r.s.syncOutPorts = 0;
        r.play (true, RecMode::none);
        int starts = 0, clocks = 0;
        for (int b = 0; b < 100; ++b)       // 1 s = 192 ticks = 48 clocks
        {
            juce::MidiBuffer m;
            r.s.process (m, block);
            for (const auto meta : r.s.getMidiOut (0))
            {
                const auto& msg = meta.getMessage();
                if (msg.isMidiStart()) ++starts;
                if (msg.isMidiClock()) ++clocks;
            }
        }
        CHECK (starts == 1);
        CHECK (clocks >= 48 && clocks <= 49);
        r.s.stop();
        juce::MidiBuffer m;
        r.s.process (m, block);
        bool sawStop = false;
        for (const auto meta : r.s.getMidiOut (0)) sawStop |= meta.getMessage().isMidiStop();
        CHECK (sawStop);
    }
    {
        Rig r;
        r.s.syncInMode = Sequencer::syncMidiClock;
        auto ext = [&] (const juce::MidiMessage& msg)
        {
            juce::MidiBuffer m, e;
            e.addEvent (msg, 0);
            r.s.process (m, block, &e);
        };
        ext (juce::MidiMessage::midiStart());
        CHECK (r.s.isPlaying());
        r.run (50);                                  // no clocks: the position does not move
        CHECK (r.s.getTick() == 0);
        for (int k = 0; k < 25; ++k) ext (juce::MidiMessage::midiClock());   // first = tick 0, then 24 x 4
        CHECK (r.s.getTick() == 96);
        ext (juce::MidiMessage::midiStop());
        CHECK (! r.s.isPlaying());
        ext (juce::MidiMessage::songPositionPointer (8)); // 8 sixteenths = 2 beats
        CHECK (r.s.getTick() == 192);

        // MMC play / stop
        r.s.syncInMode = Sequencer::syncOff;
        r.s.receiveMmc = true;
        const juce::uint8 play[] { 0x7f, 0x7f, 0x06, 0x02 }, stop[] { 0x7f, 0x7f, 0x06, 0x01 };
        ext (juce::MidiMessage::createSysExMessage (play, 4));
        CHECK (r.s.isPlaying());
        ext (juce::MidiMessage::createSysExMessage (stop, 4));
        CHECK (! r.s.isPlaying());

        // program change 5 -> sequence 6
        r.s.progChangeToSeq = true;
        ext (juce::MidiMessage::programChange (1, 5));
        CHECK (r.s.currentSeq == 5);
        r.s.currentSeq = 0;

        // receive channel 2: notes on channel 1 are ignored
        r.s.receiveCh = 1;
        r.played.clear();
        juce::MidiBuffer m, e;
        e.addEvent (juce::MidiMessage::noteOn (1, 40, (juce::uint8) 100), 0);
        r.s.process (m, block, &e);
        bool heard = false;
        for (const auto meta : m) heard |= meta.getMessage().isNoteOn();
        CHECK (! heard);
        m.clear(); e.clear();
        e.addEvent (juce::MidiMessage::noteOn (2, 40, (juce::uint8) 100), 0);
        r.s.process (m, block, &e);
        for (const auto meta : m) heard |= meta.getMessage().isNoteOn();
        CHECK (heard);
        r.s.receiveCh = -1;

        // sustain pedal to duration: the note lasts until the pedal is released
        {
            const juce::SpinLock::ScopedLockType sl (r.s.lock);
            r.s.seq().tracks[0].events.clear();
        }
        r.s.progChangeToSeq = false;
        r.play (true, RecMode::overdub);
        auto send = [&] (const juce::MidiMessage& msg) { juce::MidiBuffer mm, ee; ee.addEvent (msg, 0); r.s.process (mm, block, &ee); };
        send (juce::MidiMessage::controllerEvent (1, 64, 127));
        send (juce::MidiMessage::noteOn (1, 41, (juce::uint8) 100));
        r.run (10);
        send (juce::MidiMessage::noteOff (1, 41));
        r.run (40);
        send (juce::MidiMessage::controllerEvent (1, 64, 0));
        auto ev = r.events();
        CHECK (ev.size() == 1);
        if (ev.size() == 1)
            CHECK (ev[0].duration > 80);  // ~52 blocks = ~100 ticks, not ~20
        r.stop();
    }

    // ---- MISC: auto punch, 2nd sequence, transpose
    {
        Rig r;
        {
            const juce::SpinLock::ScopedLockType sl (r.s.lock);
            r.s.autoPunch = true;
            r.s.punchMode = 2;
            r.s.punchIn = 192; r.s.punchOut = 288;   // beats 3 .. 4
        }
        r.play (true, RecMode::overdub);
        const int64_t hits[] = { 2, 98, 194, 291 };
        r.run (190, [&] (int b, juce::MidiBuffer& m)
        {
            for (auto t : hits)
                if (b == blockForTick (t))
                {
                    m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0);
                    m.addEvent (juce::MidiMessage::noteOff (1, 36), block - 1);
                }
        });
        auto ev = r.events();
        CHECK (ev.size() == 1 && ev[0].tick == 192);   // only the note inside the punch range
        r.stop();
    }
    {
        Rig r;
        {
            const juce::SpinLock::ScopedLockType sl (r.s.lock);
            auto& a = r.s.sequences[0];
            a.used = true; a.tracks[0].used = true; a.tracks[0].events.push_back ({ 0, 36, 100, 24 });
            auto& b = r.s.sequences[1];
            b.used = true; b.bars = 1; b.loop = true; b.tracks[0].used = true; b.tracks[0].events.push_back ({ 96, 40, 100, 24 });
            r.s.secondSeqOn = true; r.s.secondSeq = 1;
        }
        r.play (true, RecMode::none);
        r.run (210);
        int n36 = 0, n40 = 0;
        for (auto& p : r.played) { n36 += p.second == 36 ? 1 : 0; n40 += p.second == 40 ? 1 : 0; }
        CHECK (n36 == 2 && n40 == 1);   // ~1 bar: the active one twice (loop), the 2nd once at beat 2
        r.stop();

        // TRANS: MIDI tracks are transposed on MIDI OUT and FIX changes their notes; drum tracks stay
        const juce::SpinLock::ScopedLockType sl (r.s.lock);
        auto& a = r.s.sequences[0];
        a.tracks[1].used = true; a.tracks[1].midiOut = 1; a.tracks[1].events.push_back ({ 0, 60, 100, 24 });
        r.s.transposeAmount = 5; r.s.transposeTrack = -1; r.s.transposeBarFrom = 0; r.s.transposeBarTo = 0;
        r.s.fixTranspose();
        CHECK (a.tracks[1].events[0].note == 65);
        CHECK (a.tracks[0].events[0].note == 36);
        CHECK (r.s.transposeAmount == 0);
    }

    std::cout << (failures == 0 ? "All sequencer tests passed\n" : "Some tests FAILED\n");
    return failures == 0 ? 0 : 1;
}
