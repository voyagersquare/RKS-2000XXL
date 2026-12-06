#include "Machine.h"
#include "SeqWindows.h"
#include "engine/MpcFiles.h"
#include "MixerScreens.h"
#include "DiskScreens.h"
#include "SongScreens.h"
#include "MidiSyncScreens.h"
#include "MiscScreens.h"
#include "MainScreen.h"
#include "SampleScreen.h"
#include "SequencerScreens.h"
#include "ProgramScreens.h"
#include "TrimScreens.h"

namespace rks
{

using Lock = juce::SpinLock::ScopedLockType;
using RecMode = Sequencer::RecMode;

Machine::Machine (Sampler& s, Sequencer& q, Recorder& r, juce::MidiMessageCollector& out)
    : sampler (s), sequencer (q), recorder (r), midiOut (out)
{
    // recorded mixer changes play back into the drum's STEREO MIX (atomics: safe from the audio thread)
    sequencer.onMixEvent = [this] (int drum, int note, int param, int value)
    {
        auto& p = sampler.stereoMix (juce::jlimit (0, 3, drum), juce::jlimit (0, 127, note));
        if (param == 0) p.level = juce::jlimit (0, 100, value);
        else            p.pan = juce::jlimit (-50, 50, value);
    };
    showMainScreen();
}

Machine::~Machine() = default;

void Machine::pollDumps()
{
    const juce::SpinLock::ScopedTryLockType tl (sequencer.lock);
    if (! tl.isLocked() || sequencer.receivedDumps.empty())
        return;
    auto dumps = std::move (sequencer.receivedDumps);
    sequencer.receivedDumps.clear();
    for (auto& [kind, rest] : dumps)
    {
        auto& [index, data] = rest;
        if (kind == sysexdump::sequence && juce::isPositiveAndBelow (index, 99))
        {
            Sequence s;
            if (mpcfile::readMid (data, s))
            {
                s.used = true;
                sequencer.sequences[(size_t) index] = std::move (s);
                dumpStatus = "Received: Sq" + juce::String (index + 1).paddedLeft ('0', 2);
            }
            else
                dumpStatus = "Received a damaged dump";
        }
        else if (kind == sysexdump::allSeqs)
        {
            auto seqs = std::make_unique<std::array<Sequence, 99>>();   // too big for the stack
            if (mpcfile::readAll (data, *seqs))
            {
                sequencer.sequences = std::move (*seqs);
                mpcfile::readAllSongs (data, sequencer.songs, sequencer.defaultSongName);
                dumpStatus = "Received: all sequences & songs";
            }
            else
                dumpStatus = "Received a damaged dump";
        }
    }
    requestRedraw();
}

void Machine::setTempo (double bpm)
{
    bpm = juce::jlimit (30.0, 300.0, std::round (bpm * 10.0) / 10.0);
    if (sequencer.masterTempo)
        sequencer.masterTempoValue = bpm;
    else
        seq().tempo = bpm;
}

void Machine::selectSequence (int index)
{
    index = juce::jlimit (0, 98, index);
    if (sequencer.isPlaying())
    {
        // while playing, choosing a sequence queues it as the next one (NEXT SEQ)
        sequencer.nextSeq = index == sequencer.currentSeq ? -1 : index;
        return;
    }
    sequencer.nextSeq = -1;
    sequencer.currentSeq = index;
    sequencer.locate (0);
}

void Machine::showMainScreen()
{
    showScreen (std::make_unique<MainScreen> (*this));
}

void Machine::showScreen (std::unique_ptr<Screen> s)
{
    // screens often replace themselves from their own handlers: keep them alive until later
    if (screen) retired.push_back (std::move (screen));
    for (auto& b : below) retired.push_back (std::move (b));
    below.clear();
    screen = std::move (s);
    syncLiveDrum();
    requestRedraw();
}

int Machine::padDrumNow() const
{
    const int d = screen != nullptr ? screen->padDrum() : -1;
    return d >= 0 ? d : sequencer.seq().tracks[(size_t) sequencer.currentTrack].drum;
}

void Machine::syncLiveDrum()
{
    sequencer.liveDrumOverride = screen != nullptr ? screen->padDrum() : -1;
}

void Machine::openWindow (std::unique_ptr<Screen> w)
{
    w->parent = screen.get();
    below.push_back (std::move (screen));
    screen = std::move (w);
    syncLiveDrum();
    requestRedraw();
}

void Machine::closeWindow()
{
    if (below.empty())
        return showMainScreen();
    retired.push_back (std::move (screen));
    screen = std::move (below.back());
    below.pop_back();
    syncLiveDrum();
    requestRedraw();
}

const LcdScreen& Machine::getLcd()
{
    retired.clear(); // no screen code is running here
    // the Now: field and other live values change while playing; meters always
    if (lcdDirty || sequencer.isPlaying() || (screen != nullptr && screen->animates()))
    {
        const Lock sl (sequencer.lock);
        if (screen != nullptr && screen->animates())
            screen->tick();
        if (screen != nullptr)
            screen->draw (lcd);
        lcdDirty = false;
    }
    return lcd;
}

void Machine::openMode (int digit)
{
    static const char* names[] = { "", "SONG", "MISC.", "LOAD", "SAMPLE", "TRIM",
                                   "PROGRAM", "MIXER", "OTHER", "MIDI/SYNC" };
    if (digit == 1)
        showScreen (std::make_unique<SongScreen> (*this));
    else if (digit == 2)
        showScreen (std::make_unique<MiscScreen> (*this, MiscScreen::Page::punch));
    else if (digit == 8)
        showScreen (std::make_unique<OtherScreen> (*this, OtherScreen::Page::others));
    else if (digit == 3)
        showScreen (std::make_unique<LoadScreen> (*this));
    else if (digit == 4)
        showScreen (std::make_unique<SampleScreen> (*this));
    else if (digit == 5)
        TrimScreenBase::showPage (*this, TrimScreenBase::state.page);
    else if (digit == 6)
        showScreen (std::make_unique<SelectDrumScreen> (*this));
    else if (digit == 7)
        showScreen (std::make_unique<MixerSelectDrumScreen> (*this));
    else if (digit == 9)
        showScreen (std::make_unique<SyncScreen> (*this));
    else if (digit >= 1 && digit <= 9)
        showScreen (std::make_unique<PlaceholderScreen> (*this, names[digit]));
}

void Machine::midiSwitch (int function, bool down)
{
    static const char* keys[] { "PLAY_START", "PLAY", "STOP", nullptr, nullptr, "REC", "OVERDUB", "TAP_TEMPO",
                                "BANK_A", "BANK_B", "BANK_C", "BANK_D" };
    if (function == 3 || function == 4)          // REC+PLAY, ODUB+PLAY
    {
        const juce::String first = function == 3 ? "REC" : "OVERDUB";
        if (down) { buttonDown (first); buttonDown ("PLAY"); }
        else      { buttonUp ("PLAY"); buttonUp (first); }
    }
    else if (juce::isPositiveAndBelow (function, 12))
    {
        if (down) buttonDown (keys[function]);
        else      buttonUp (keys[function]);
    }
    else if (function >= 12 && function < 28)    // PAD 1..16
    {
        if (down) padDown (function - 12, 127);
        else      padUp (function - 12);
    }
    else if (function >= 28 && function < 34)    // F1..F6
    {
        const auto id = "F" + juce::String (function - 27);
        if (down) buttonDown (id);
        else      buttonUp (id);
    }
}

void Machine::setNoteVariation (float v01)
{
    {
        // SHIFT + slider sets St:, End:, To: ... in the TRIM screens
        const Lock sl (sequencer.lock);
        if (shiftHeld && screen != nullptr && screen->onNoteVariationSlider (v01))
        {
            lcdDirty = true;
            return;
        }
    }
    sequencer.nvSlider = v01;
}

void Machine::initAllParameters()
{
    // (caller holds the lock) the settings of the sequencer, MIDI / sync and the panel
    auto& q = sequencer;
    Sequencer fresh;   // its constructor holds the defaults
    q.timingIndex = fresh.timingIndex; q.swing = fresh.swing; q.shiftEarlier = fresh.shiftEarlier; q.shiftAmount = fresh.shiftAmount;
    q.masterTempo = fresh.masterTempo; q.masterTempoValue = fresh.masterTempoValue;
    q.count = fresh.count; q.countInMode = fresh.countInMode; q.clickInPlay = fresh.clickInPlay; q.clickInRec = fresh.clickInRec;
    q.clickRate = fresh.clickRate; q.waitForKey = fresh.waitForKey; q.clickVolume = 100; q.clickSource = 0;
    q.clickAccentPad = 0; q.clickNormalPad = 0; q.clickAccentVelo = 127; q.clickNormalVelo = 64;
    q.autoStepIncrement = fresh.autoStepIncrement; q.durationAsPlayed = fresh.durationAsPlayed; q.durationTcPercent = fresh.durationTcPercent;
    q.userDefaults = fresh.userDefaults;
    q.nvNote = 37; q.nvParam = 0; q.nvLow = -120; q.nvHigh = 120; q.nvCtrl = -1; q.nvAfter = false;
    q.padToInternal = true;
    q.syncInMode = 0; q.syncInPort = 0; q.syncOutMode = 0; q.syncOutPorts = 0; q.shiftEarlyMs = 0; q.frameRate = 1;
    q.receiveMmc = false; q.sendMmc = false; q.slaveRecMode = 0;
    q.receiveCh = -1; q.progChangeToSeq = false; q.sustainToDuration = true; q.midiFilter = false;
    for (auto& f : q.filterPass) f = true;
    q.softThru = 1;
    for (auto& n : q.deviceNames) n.clear();
    for (int i = 0; i < 4; ++i) { q.midiSwCtrl[(size_t) i] = -1; q.midiSwFunction[(size_t) i] = fresh.midiSwFunction[(size_t) i].load(); }
    q.autoPunch = false; q.punchMode = 2; q.punchIn = fresh.punchIn; q.punchOut = fresh.punchOut;
    q.transposeAmount = 0; q.transposeTrack = -1; q.transposeBarFrom = q.transposeBarTo = 0;
    q.secondSeqOn = false; q.secondSeq = 1;
    q.tapAveraging = 2;
    q.defaultSongName = "Song";
    padBank = 0; fullLevel = false; sixteenLevels = false;
    lcdContrast = 10;
}

void Machine::resetAfterLoad()
{
    {
        const Lock sl (sequencer.lock);
        undoSnapshot.reset();
        undoSeqIndex = -1;
        recArmed = overdubArmed = eraseLatched = false;
        sequencer.eraseHeld = false;
        showMainScreen();
    }
    requestRedraw();
}

juce::String Machine::noteLabel (int note)
{
    auto& pgm = sampler.getProgram (sampler.drumProgram (track().drum));
    for (int i = 0; i < numPads; ++i)
        if (pgm.padNote[(size_t) i] == note)
            return juce::String (note) + "/" + juce::String::charToString ((juce::juce_wchar) ('A' + i / 16))
                   + juce::String (i % 16 + 1).paddedLeft ('0', 2);
    return juce::String (note) + "/---";
}

void Machine::auditionNote (int note, int velocity, int lengthMs, Variation v)
{
    syncLiveDrum();
    sendNote (note, velocity, true, v);
    juce::Timer::callAfterDelay (lengthMs, [this, note] { sendNote (note, 0, false); });
}

void Machine::takeUndoSnapshot()
{
    undoSnapshot = seq();
    undoSeqIndex = sequencer.currentSeq;
}

void Machine::startTransport (bool fromStart)
{
    // MIDI/SYNC "Sync In" on: the transport waits for the external start (REC / OVERDUB stay armed)
    if (sequencer.isSlave() && ! sequencer.isPlaying())
    {
        sequencer.slaveRecMode = (int) (recArmed ? RecMode::rec : (overdubArmed ? RecMode::overdub : RecMode::none));
        if (sequencer.slaveRecMode.load() != 0)
            takeUndoSnapshot();
        recArmed = overdubArmed = false;
        sequencer.songMode = screen != nullptr && screen->playsSong();
        if (sequencer.songMode && fromStart)
            sequencer.selectSongStep (0);
        return;
    }
    // SONG mode: PLAY / PLAY START on the SONG screen play the song (no recording)
    if (! sequencer.isPlaying())
        sequencer.songMode = screen != nullptr && screen->playsSong();
    if (sequencer.songMode)
    {
        recArmed = overdubArmed = false;
        auto& sg = sequencer.song();
        const int n = (int) sg.steps.size();
        if (fromStart || sequencer.songStep >= n)
        {
            // from the first step whose sequence is used
            int st = 0;
            while (st < n && ! sequencer.sequences[(size_t) juce::jlimit (0, 98, sg.steps[(size_t) st].seq)].used)
                ++st;
            if (st >= n)
            {
                sequencer.songMode = false;   // nothing to play
                return;
            }
            sequencer.selectSongStep (st);
        }
        else if (! sequencer.isPlaying() && ! seq().used)
            return;
        sequencer.play (false);
        return;
    }
    const auto mode = recArmed ? RecMode::rec : (overdubArmed ? RecMode::overdub : RecMode::none);
    updateClickNotes();
    if (mode != RecMode::none && ! sequencer.isPlaying() && sequencer.waitForKey && ! waitingForKey)
    {
        // Wait for key: stay armed until a pad is hit
        waitingForKey = true;
        waitingFromStart = fromStart;
        return;
    }
    waitingForKey = false;
    if (mode != RecMode::none && ! sequencer.isPlaying())
        takeUndoSnapshot();
    if (sequencer.isPlaying() && fromStart)
        sequencer.locate (0);
    sequencer.play (fromStart, mode);
    recArmed = overdubArmed = false;
}

void Machine::buttonDown (const juce::String& id)
{
    retired.clear();
    {
        const Lock sl (sequencer.lock);
        handleButtonDown (id);
    }
    requestRedraw();
}

void Machine::textInput (juce::juce_wchar c)
{
    {
        const Lock sl (sequencer.lock);
        if (screen) screen->onText (c);
    }
    requestRedraw();
}

void Machine::textBackspace()
{
    {
        const Lock sl (sequencer.lock);
        if (screen) screen->onBackspace();
    }
    requestRedraw();
}

void Machine::handleButtonDown (const juce::String& id)
{
    const bool playing = sequencer.isPlaying();

    if (id != "SHIFT" && screen != nullptr && screen->onButton (id))
        return;

    if (id == "SHIFT") { shiftHeld = true; return; }
    if (id == "GO_TO") { goToHeld = true; sequencer.locate (0); return; }

    if (id.startsWith ("NUM"))
    {
        const int d = id.getLastCharacters (1).getIntValue();
        if (shiftHeld)
            openMode (d);           // SHIFT + numeric key = mode key
        else if (screen)
            screen->onDigit (d);
    }
    else if (id == "ENTER")
    {
        if (shiftHeld)
            showScreen (std::make_unique<SaveScreen> (*this));
        else if (screen)
            screen->onEnter();
    }
    else if (id == "MAIN_SCREEN") showMainScreen();
    else if (id == "TRACK_MUTE")
    {
        if (dynamic_cast<TrackMuteScreen*> (screen.get()) != nullptr) showMainScreen();
        else showScreen (std::make_unique<TrackMuteScreen> (*this));
    }
    else if (id == "NEXT_SEQ")
    {
        if (dynamic_cast<NextSeqScreen*> (screen.get()) != nullptr || dynamic_cast<NextSeqPadScreen*> (screen.get()) != nullptr)
            showMainScreen();
        else
            showScreen (std::make_unique<NextSeqScreen> (*this));
    }
    else if (id == "OPEN_WINDOW") { if (screen) screen->onOpenWindow(); }
    else if (id.length() == 2 && id[0] == 'F')
    {
        if (auto* fs = dynamic_cast<FieldScreen*> (screen.get()))
            fs->commitTyped();   // e.g. a number typed and then DO IT
        if (screen) screen->onFunction (id.getLastCharacters (1).getIntValue());
    }
    else if (id == "CURSOR_LEFT")  { if (screen) screen->onCursor (-1, 0); }
    else if (id == "CURSOR_RIGHT") { if (screen) screen->onCursor (1, 0); }
    else if (id == "CURSOR_UP")    { if (screen) screen->onCursor (0, -1); }
    else if (id == "CURSOR_DOWN")  { if (screen) screen->onCursor (0, 1); }
    else if (id.startsWith ("BANK_")) padBank = id.getLastCharacters (1)[0] - 'A';
    else if (id == "FULL_LEVEL") fullLevel = ! fullLevel;
    else if (id == "16_LEVELS")
    {
        // on: the "Assign 16 levels" window first (TurnON [F5]); off at once
        if (sixteenLevels)
            sixteenLevels = false;
        else if (dynamic_cast<SixteenLevelsScreen*> (screen.get()) == nullptr)
        {
            sixteenLevelsNote = sampler.getProgram (sampler.drumProgram (padDrumNow())).padNote[(size_t) lastPadIndex];
            openWindow (std::make_unique<SixteenLevelsScreen> (*this));
        }
    }
    else if (id == "AFTER")
    {
        if (shiftHeld)  // ASSIGN: what the NOTE VARIATION slider changes
            showScreen (std::make_unique<NoteVariationAssignScreen> (*this));
        else
            sequencer.nvAfter = ! sequencer.nvAfter;
    }

    // ---- transport / recording
    else if (id == "PLAY")       startTransport (false);
    else if (id == "PLAY_START") startTransport (true);
    else if (id == "STOP")
    {
        sequencer.stop();
        recArmed = overdubArmed = false;
        waitingForKey = false;
        eraseLatched = false;
        sequencer.eraseHeld = false;
        midiOut.addMessageToQueue (juce::MidiMessage::allNotesOff (1).withTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001));
    }
    else if (id == "REC")
    {
        if (playing)
        {
            // punch in / out
            if (sequencer.getRecMode() == RecMode::none) takeUndoSnapshot();
            sequencer.setRecMode (sequencer.getRecMode() == RecMode::rec ? RecMode::none : RecMode::rec);
        }
        else
        {
            recArmed = ! recArmed;   // then press PLAY or PLAY START (same as holding REC)
            overdubArmed = false;
        }
    }
    else if (id == "OVERDUB")
    {
        if (playing)
        {
            if (sequencer.getRecMode() == RecMode::none) takeUndoSnapshot();
            sequencer.setRecMode (sequencer.getRecMode() == RecMode::overdub ? RecMode::none : RecMode::overdub);
        }
        else
        {
            overdubArmed = ! overdubArmed;
            recArmed = false;
        }
    }
    else if (id == "UNDO_SEQ")
    {
        if (! playing && undoSnapshot.has_value() && undoSeqIndex == sequencer.currentSeq)
        {
            std::swap (*undoSnapshot, seq()); // pressing again redoes
        }
    }
    else if (id == "ERASE")
    {
        if (playing)
        {
            // mouse: ERASE latches; play the pads whose notes should be erased
            eraseLatched = ! eraseLatched;
            sequencer.eraseHeld = eraseLatched;
            if (eraseLatched && sequencer.getRecMode() == RecMode::none)
                sequencer.setRecMode (RecMode::overdub); // erasing works in overdub
        }
        else
            openWindow (makeEraseWindow (*this));
    }
    else if (id == "ERASE_KEY")  // computer keyboard: hold to erase
    {
        sequencer.eraseHeld = true;
        if (playing && sequencer.getRecMode() == RecMode::none)
            sequencer.setRecMode (RecMode::overdub);
    }

    // ---- locate
    else if (id == "BAR_LEFT" || id == "BAR_RIGHT")
    {
        const auto& sq = seq();
        const auto len = sq.lengthTicks();
        const auto now = sequencer.getTick();
        const int bar = sq.barAt (now);
        int64_t t;
        if (id == "BAR_LEFT")
            t = (shiftHeld || goToHeld) ? 0 : (sq.barStart (bar) != now ? sq.barStart (bar) : sq.barStart (juce::jmax (0, bar - 1)));
        else
            t = (shiftHeld || goToHeld) ? len : sq.barStart (bar + 1);
        sequencer.locate (juce::jlimit<int64_t> (0, len, t));
    }
    else if (id == "STEP_LEFT" || id == "STEP_RIGHT")
    {
        const int dir = id == "STEP_LEFT" ? -1 : 1;
        const auto now = sequencer.getTick();
        int64_t t = now;
        if (shiftHeld)
        {
            // SHIFT: previous / next event on the current track
            const auto& ev = track().events;
            if (dir > 0)
            {
                for (const auto& e : ev) if (e.tick > now) { t = e.tick; break; }
            }
            else
            {
                for (auto it = ev.rbegin(); it != ev.rend(); ++it) if (it->tick < now) { t = it->tick; break; }
            }
        }
        else
        {
            const int grid = Sequencer::timingTicks (sequencer.timingIndex);
            t = dir > 0 ? (now / grid + 1) * grid : ((now % grid) != 0 ? now / grid * grid : now - grid);
        }
        sequencer.locate (juce::jlimit<int64_t> (0, seq().lengthTicks(), t));
    }

    // ---- TAP TEMPO / NOTE REPEAT
    else if (id == "TAP_TEMPO")
    {
        tapHeld = true;
        if (playing)
            sequencer.noteRepeat = true; // hold and play pads: notes repeat on the Timing grid
        else
        {
            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
            if (! tapTimes.empty() && now - tapTimes.back() > 2.0)
                tapTimes.clear();
            tapTimes.push_back (now);
            while ((int) tapTimes.size() > juce::jlimit (2, 4, sequencer.tapAveraging))   // OTHER > Tap averaging
                tapTimes.erase (tapTimes.begin());
            if (tapTimes.size() >= 2)
                setTempo (60.0 * (double) (tapTimes.size() - 1) / (tapTimes.back() - tapTimes.front()));
        }
    }
}

void Machine::buttonUp (const juce::String& id)
{
    if (id == "SHIFT") shiftHeld = false;
    else if (id == "GO_TO") goToHeld = false;
    else if (id == "TAP_TEMPO") { tapHeld = false; sequencer.noteRepeat = false; }
    else if (id == "ERASE_KEY") sequencer.eraseHeld = eraseLatched;
    requestRedraw();
}

void Machine::sendNote (int note, int velocity, bool on, Variation v)
{
    const double ts = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (on && ! v.isNeutral())
    {
        // the note variation goes just before the note (the sequencer records it with the note)
        int hi = 0, lo = 0;
        encodeVariation (v, hi, lo);
        midiOut.addMessageToQueue (juce::MidiMessage::controllerEvent (1, varCcHigh, hi).withTimeStamp (ts));
        midiOut.addMessageToQueue (juce::MidiMessage::controllerEvent (1, varCcLow, lo).withTimeStamp (ts));
    }
    auto m = on ? juce::MidiMessage::noteOn (1, note, (juce::uint8) juce::jlimit (1, 127, velocity))
                : juce::MidiMessage::noteOff (1, note);
    m.setTimeStamp (ts);
    midiOut.addMessageToQueue (m);
}

void Machine::updateClickNotes()
{
    auto& q = sequencer;
    const int src = q.clickSource.load();
    if (src < 1 || src > 4)
        return;
    auto& pgm = sampler.getProgram (sampler.drumProgram (src - 1));
    q.clickAccentNote = pgm.padNote[(size_t) juce::jlimit (0, 63, q.clickAccentPad)].load();
    q.clickNormalNote = pgm.padNote[(size_t) juce::jlimit (0, 63, q.clickNormalPad)].load();
}

void Machine::padDown (int pad, int velocity)
{
    if (waitingForKey && (screen == nullptr || ! screen->capturesPads()))
    {
        // Wait for key: the first pad starts the recording (and is recorded)
        const Lock sl (sequencer.lock);
        startTransport (waitingFromStart);
    }
    int note = 0;
    Variation var;
    {
        const Lock sl (sequencer.lock);
        syncLiveDrum();
        const int padIndex = padBank * 16 + pad;
        auto& pgm = sampler.getProgram (sampler.drumProgram (padDrumNow()));
        note = pgm.padNote[(size_t) padIndex];

        if (sixteenLevels)
        {
            // all 16 pads play the same note: VELOCITY PAD 1 weakest .. PAD 16 strongest,
            // NOTE VAR 16 steps of the parameter (TUNING: semitones from the Original key pad)
            note = sixteenLevelsNote;
            if (sixteenLevelsParam == 0)
                velocity = (pad + 1) * 127 / 16;
            else
            {
                if (fullLevel) velocity = 127;
                const int t = sixteenLevelsType;
                var.type = t;
                if (t == (int) VarType::tuning)
                    var.value = juce::jlimit (-120, 120, (pad - sixteenLevelsKeyPad) * 10);
                else
                {
                    // the range set in the note variation assign window when it is the same parameter
                    const bool same = sequencer.nvParam.load() == t;
                    const int lo = same ? sequencer.nvLow.load() : varMin (t);
                    const int hi = same ? sequencer.nvHigh.load() : varMax (t);
                    var.value = lo + (hi - lo) * pad / 15;
                }
            }
        }
        else
        {
            lastPadIndex = padIndex;
            if (fullLevel)
                velocity = 127;
        }
        if (screen)
        {
            screen->onPad (padIndex, note, velocity);
            if (screen->capturesPads())
            {
                lcdDirty = true;
                return; // the pad entered data, it does not play
            }
        }
    }

    sequencer.heldPadVelocity[(size_t) pad] = velocity;
    sequencer.heldPadNote[(size_t) pad] = note;
    // while erasing, the pads only select what to erase
    if (! sequencer.eraseHeld.load())
        sendNote (note, velocity, true, var);
    heldPadNotes[pad] = note;
    requestRedraw();
}

void Machine::padUp (int pad)
{
    {
        const Lock sl (sequencer.lock);
        if (screen)
            screen->onPadUp (padBank * 16 + pad);
    }
    sequencer.heldPadNote[(size_t) pad] = -1;
    auto it = heldPadNotes.find (pad);
    if (it != heldPadNotes.end())
    {
        sendNote (it->second, 0, false);
        heldPadNotes.erase (it);
    }
}

void Machine::dataWheel (int steps)
{
    {
        const Lock sl (sequencer.lock);
        if (screen)
            screen->onWheel (steps);
    }
    requestRedraw();
}

void Machine::setMainVolume (float v01)
{
    sampler.masterVolume = v01 * v01; // audio taper
}

bool Machine::led (const juce::String& id)
{
    const auto mode = sequencer.getRecMode();
    const bool blink = (juce::Time::getMillisecondCounter() / 250) % 2 == 0;
    if (id.startsWith ("BANK_")) return padBank == (int) id.getLastCharacters (1)[0] - (int) 'A';
    if (id == "FULL_LEVEL") return fullLevel;
    if (id == "TRACK_MUTE") return dynamic_cast<TrackMuteScreen*> (screen.get()) != nullptr;
    if (id == "NEXT_SEQ") return dynamic_cast<NextSeqScreen*> (screen.get()) != nullptr
                                 || dynamic_cast<NextSeqPadScreen*> (screen.get()) != nullptr
                                 || (sequencer.nextSeq >= 0 && blink);
    if (id == "16_LEVELS") return sixteenLevels;
    if (id == "AFTER") return sequencer.nvAfter.load();
    if (id == "PLAY") return sequencer.isPlaying();
    if (id == "REC") return mode == RecMode::rec || (recArmed && blink) || (sequencer.isCountingIn() && mode == RecMode::rec && blink);
    if (id == "OVERDUB") return mode == RecMode::overdub || (overdubArmed && blink);
    if (id == "UNDO_SEQ") return undoSnapshot.has_value() && undoSeqIndex == sequencer.currentSeq && ! sequencer.isPlaying();
    return false;
}

bool Machine::isLatched (const juce::String& id) const
{
    return (id == "ERASE" && eraseLatched) || (id == "TAP_TEMPO" && tapHeld);
}

} // namespace rks
