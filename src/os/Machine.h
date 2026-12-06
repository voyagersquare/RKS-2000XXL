#pragma once

#include "Screen.h"
#include "engine/Sampler.h"
#include "engine/Sequencer.h"
#include "engine/Recorder.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <map>
#include <optional>

namespace rks
{

// The "operating system" of the instrument: panel controls -> screens, transport and
// recording keys, pad handling (banks, FULL LEVEL, 16 LEVELS, NOTE REPEAT, ERASE), LEDs.
//
// Every public entry point takes the sequencer lock, so screens can read and edit the
// sequences freely while they run.
class Machine
{
public:
    Machine (Sampler&, Sequencer&, Recorder&, juce::MidiMessageCollector&);
    ~Machine();

    // ---- panel input (message thread)
    void buttonDown (const juce::String& id);
    void buttonUp (const juce::String& id);
    void padDown (int pad /*0..15, PAD 1..16*/, int velocity);
    void padUp (int pad);
    void dataWheel (int steps);
    void setNoteVariation (float v01);
    // MIDIsw: a MIDI controller pressed / released as a foot switch (function: Sequencer::midiSwFunctionNames)
    void midiSwitch (int function, bool down);
    void setMainVolume (float v01);
    void setRecGain (float v01) { recGain = v01; recorder.gain = 4.0f * v01 * v01; } // centre = unity, max +12 dB

    // ---- output
    bool led (const juce::String& id);
    bool isLatched (const juce::String& id) const; // keys shown pressed (ERASE latch)
    const LcdScreen& getLcd();   // redraws the current screen if needed
    bool isShiftHeld() const { return shiftHeld; }

    // ---- typing names with the computer keyboard
    bool wantsTextInput() const { return screen != nullptr && screen->wantsText(); }
    void textInput (juce::juce_wchar c);
    void textBackspace();
    std::function<void()> onStateChanged;
    std::function<void()> chooseDiskFolder;      // LOAD / SAVE: DISK [F1] picks the disk folder

    Sampler& sampler;
    Sequencer& sequencer;
    Recorder& recorder;

    // after a new project was made or loaded: main screen, no undo, transport stopped
    void resetAfterLoad();
    void takeUndoSnapshot();   // UNDO SEQ restores the sequence as it is now
    // "38/A06": note number and the first pad of the current track's program playing it
    juce::String noteLabel (int note);
    // plays a note on the current track's drum (step edit PLAY, auditions)
    void auditionNote (int note, int velocity, int lengthMs = 300, Variation v = {});
    // the window shows the SAMPLE screen etc. on request (File menu)
    void openModeScreen (int digit) { { const juce::SpinLock::ScopedLockType sl (sequencer.lock); openMode (digit); } requestRedraw(); }

    // ---- helpers for the screens (call with the lock held, i.e. from screen code)
    Sequence& seq() { return sequencer.seq(); }
    Track& track() { return sequencer.track(); }
    double tempo() const { return sequencer.tempo(); }
    void setTempo (double bpm);
    void selectSequence (int index);

    int padBank = 0;
    // Count/Metronome "Wait for key": REC / OVERDUB + PLAY waits for the first pad
    bool waitingForKey = false, waitingFromStart = false;
    // the metronome's DRUM sound: the notes of its accent / normal pads (call after changes)
    void updateClickNotes();
        // A..D
    int lcdContrast = 10;   // OTHER > Contrast: 0..20
    // OTHER > INIT: every setting back to its default (sounds, programs and sequences stay)
    void initAllParameters();
    int lastPadIndex = 0;   // 0..63
    bool fullLevel = false;
    bool sixteenLevels = false;
    int sixteenLevelsNote = 37;
    int sixteenLevelsParam = 0;   // 0 VELOCITY, 1 NOTE VAR
    int sixteenLevelsType = 0;    // VarType for NOTE VAR
    int sixteenLevelsKeyPad = 3;  // Original key pad (TUNING), 0..15

    void showMainScreen();
    void showScreen (std::unique_ptr<Screen> s);
    void openWindow (std::unique_ptr<Screen> w);   // over the current screen
    void closeWindow();                            // back to the screen below
    // MIDI/SYNC DUMP: loads the dumps that came in (called often from the UI; does nothing if none)
    void pollDumps();
    juce::String dumpStatus;   // the last dump sent / received, shown on the DUMP page
    void requestRedraw() { lcdDirty = true; if (onStateChanged) onStateChanged(); }

private:
    void handleButtonDown (const juce::String& id);
    void startTransport (bool fromStart);
    void sendNote (int note, int velocity, bool on, Variation v = {});
    void syncLiveDrum();          // pads play the drum of the screen shown (PROGRAM mode)
    int padDrumNow() const;
    void openMode (int digit);

    juce::MidiMessageCollector& midiOut;
    std::unique_ptr<Screen> screen;
    std::vector<std::unique_ptr<Screen>> below;    // screens under open windows
    std::vector<std::unique_ptr<Screen>> retired;  // closed while running their own code
    LcdScreen lcd;
    bool lcdDirty = true;
    bool shiftHeld = false, goToHeld = false;
    bool recArmed = false, overdubArmed = false;
    bool eraseLatched = false;
    bool tapHeld = false;
    float recGain = 0.5f;
    std::map<int, int> heldPadNotes; // pad (0..15) -> note sent
    std::vector<double> tapTimes;

    std::optional<Sequence> undoSnapshot;
    int undoSeqIndex = -1;
};

} // namespace rks
