#pragma once

#include "SequenceData.h"
#include "Program.h"
#include "SysexDump.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <functional>

namespace rks
{

// The sequencer: 99 sequences x 64 tracks, 96 PPQ clock, real-time recording
// (REC / OVERDUB, timing correct, count-in, auto-overdub on loop), playback,
// NOTE REPEAT, real-time ERASE and the metronome.
//
// Threading: the sequences and the settings marked below are touched by the audio
// thread in process() (which holds `lock`) and by the message thread only while it
// holds `lock` (the Machine takes it at each of its entry points). No other method
// takes the lock itself, so the message thread can call them while holding it.
class Sequencer
{
public:
    static constexpr int ppq = 96;
    enum class RecMode { none = 0, rec, overdub };

    Sequencer();

    void prepare (double sampleRate, int maxBlockSize);
    // `midi` in: live notes from the panel (pads); out: everything the sampler must play.
    // `external`: what came from the MIDI IN ports (keyboards, clock, time code, MMC).
    void process (juce::MidiBuffer& midi, int numSamples, const juce::MidiBuffer* external = nullptr);
    // what the last process() call sent to MIDI OUT A (0) / B (1): tracks with a MIDI channel
    const juce::MidiBuffer& getMidiOut (int port) const { return portBuf[port & 1]; }
    // adds the metronome click rendered by the last process() call
    void addClick (juce::AudioBuffer<float>& out);

    // ---- guarded by `lock`
    juce::SpinLock lock;
    std::array<Sequence, 99> sequences;
    int currentSeq = 0;      // 0..98
    int currentTrack = 0;    // 0..63
    int timingIndex = 3;     // index into timingNames (1/16)
    bool masterTempo = false;
    double masterTempoValue = 120.0;
    bool count = false;      // metronome (Count: ON/OFF)
    // Count / Metronome window
    int countInMode = 1;     // Count in: 0 OFF, 1 REC ONLY, 2 REC+PLAY (one bar before starting from stop)
    bool clickInPlay = true, clickInRec = true;
    int clickRate = 0;       // index into clickRateNames
    bool waitForKey = false; // REC / OVERDUB + PLAY waits for the first pad
    static const juce::StringArray clickRateNames;
    static int clickRateTicks (int index);
    // Click sound window
    std::atomic<int> clickVolume { 100 };     // 0..100
    std::atomic<int> clickSource { 0 };       // 0 CLICK, 1..4 DRUM1..4
    std::atomic<int> clickAccentNote { 37 }, clickNormalNote { 37 };  // resolved from the pads by the panel
    std::atomic<int> clickAccentVelo { 127 }, clickNormalVelo { 64 };
    int clickAccentPad = 0, clickNormalPad = 0;   // 0..63 (A01..D16)
    int swing = 50;          // Swing%: 50 (straight) .. 75, for 1/8 and 1/16
    bool shiftEarlier = true;// Shift timing: EARLIER / LATER
    int shiftAmount = 0;     // ticks, up to half the Timing grid
    int shiftTicks() const { return shiftEarlier ? -shiftAmount : shiftAmount; }
    int soloTrack = -1;      // SOLO: only this track plays (-1 = off)
    int nextSeq = -1;        // NEXT SEQ: plays after the current one ends (-1 = none)
    std::atomic<bool> suddenRequested { false }; // NEXT SEQ "SUDDEN": switch now

    // ---- MIDI/SYNC (SHIFT + 9)
    enum SyncMode { syncOff = 0, syncMidiClock, syncTimeCode };
    static const juce::StringArray syncModeNames;    // OFF, MIDI CLOCK, TIME CODE
    static const juce::StringArray frameRateNames;   // 24, 25, 30D, 30
    std::atomic<int> syncInMode { syncOff };
    std::atomic<int> syncInPort { 0 };       // In: 1 / 2 (every MIDI input of the PC is listened to)
    std::atomic<int> syncOutMode { syncOff };
    std::atomic<int> syncOutPorts { 0 };     // Out: 0 A, 1 B, 2 A/B
    std::atomic<int> shiftEarlyMs { 0 };     // MIDI clock in: plays this much earlier
    std::atomic<int> frameRate { 1 };        // time code: index into frameRateNames
    std::atomic<bool> receiveMmc { false }, sendMmc { false };
    // a REC / OVERDUB armed while waiting for an external start
    std::atomic<int> slaveRecMode { 0 };
    bool isSlave() const { return syncInMode.load() != syncOff; }

    // MIDI Input window (MAIN, OPEN WINDOW on S:)
    static const juce::StringArray filterTypeNames;  // NOTES ... EXCLUSIVE, then the 128 controllers
    std::atomic<int> receiveCh { -1 };      // -1 = ALL, 0..15
    std::atomic<bool> progChangeToSeq { false };
    std::atomic<bool> sustainToDuration { true };
    std::atomic<bool> midiFilter { false };
    std::array<std::atomic<bool>, 6 + 128> filterPass;

    // MIDI Output window (MAIN, OPEN WINDOW on the MIDI channel)
    static const juce::StringArray softThruNames;    // OFF, AS TRACK, OMNI-A, OMNI-B, OMNI-AB
    std::atomic<int> softThru { 1 };
    std::array<juce::String, 32> deviceNames;        // 1A..16A, 1B..16B (message thread)
    std::atomic<bool> panicRequested { false };

    // MIDI monitor: channels that had activity since the monitor last looked (bit per channel)
    std::atomic<uint32_t> inActivity { 0 };
    std::atomic<uint64_t> outActivity { 0 };         // bits 0..15 port A, 16..31 port B

    // MIDIsw: 4 controllers that work as foot switches (-1 = OFF)
    static const juce::StringArray midiSwFunctionNames;
    std::array<std::atomic<int>, 4> midiSwCtrl;
    std::array<std::atomic<int>, 4> midiSwFunction;

    // ---- MISC (SHIFT + 2), guarded by `lock`
    // PUNCH: recording only happens inside the punch range
    static const juce::StringArray punchModeNames;   // PUNCH IN ONLY, PUNCH OUT ONLY, PUNCH IN OUT
    bool autoPunch = false;
    int punchMode = 2;
    int64_t punchIn = 0, punchOut = 4 * 96 * 4;
    bool punchAllows (int64_t t) const;
    // TRANS: real-time transpose of the notes the MIDI tracks send (the drum notes stay); FIX makes it permanent
    int transposeAmount = 0;        // -12..12 semitones
    int transposeTrack = -1;        // -1 = all tracks
    int transposeBarFrom = 0, transposeBarTo = 0;   // FIX: bars (0-based, inclusive)
    void fixTranspose();            // applies the amount to the notes of the bars, then resets it
    // 2ndSEQ: a second sequence plays with the active sequence or song
    bool secondSeqOn = false;
    int secondSeq = 1;

    // ---- OTHER (SHIFT + 8)
    int tapAveraging = 2;           // TAP TEMPO: taps averaged (2..4)

    // ---- SONG mode (guarded by `lock`)
    static constexpr int numSongs = 20;
    std::array<Song, numSongs> songs;
    int currentSong = 0;
    juce::String defaultSongName { "Song" };
    bool songMode = false;   // the transport plays the current song (set by PLAY on the SONG screen)
    int songStep = 0;        // the step playing / selected
    int songRep = 0;         // repetitions of that step already played
    Song& song() { return songs[(size_t) currentSong]; }
    static Song blankSong (int index, const juce::String& defaultName = "Song");
    // SONG > CONVRT: the song as one sequence. trackStatus: 0 REFERENCED TO 1ST SQ (track i of every
    // step goes to track i, with the settings of the first sequence), 1 OFF TRACKS IGNORED (the same,
    // without the tracks that are off), 2 MERGED ON MIDI CH. (tracks with the same output are merged)
    static const juce::StringArray convertTrackStatusNames;
    static Sequence songToSequence (const Song& sg, const std::array<Sequence, 99>& seqs, int trackStatus);
    // song position: selects the step (stopped), its sequence and its first tick
    void selectSongStep (int step);
    // bars played before the current pass of the current step (for the Now: field)
    int songBarsBefore() const;
    // MIXER "Record mix changes": while recording, a level / pan change goes onto the current track
    // (caller holds `lock`); in playback the events call onMixEvent (audio thread)
    void recordMixChange (int note, int param, int value);

    // MIDI/SYNC DUMP (caller holds `lock`): messages to send on MIDI OUT A / B (ports: bit 0 = A, bit 1 = B),
    // a few per audio block; with Receive on, dumps from MIDI IN are collected for the machine to load
    void queueSysex (int ports, std::vector<juce::MidiMessage> msgs)
    {
        for (auto& m : msgs) sysexOut.push_back ({ ports, std::move (m) });
    }
    int sysexPending() const { return (int) (sysexOut.size() - sysexSent); }
    std::atomic<bool> dumpReceive { true };
    std::vector<std::pair<int, std::pair<int, juce::MemoryBlock>>> receivedDumps;   // kind, index, data
    std::function<void (int drum, int note, int param, int value)> onMixEvent;
    // SONG screen Now: go to a bar of the whole song (from 0; caller holds `lock`, transport stopped)
    void locateSongBar (int bar);
    int songBar() const { return songBarsBefore() + sequences[(size_t) currentSeq].barAt (tick.load()); }

    // a blank sequence with the default names (Sequence01, Track-01 ...)
    static Sequence blankSequence (int index);

    static const juce::StringArray timingNames;
    static int timingTicks (int timingIndex); // grid in ticks (1 for OFF)
    // timing correct of one position: grid, swing on the even steps, shift (real time and DO IT)
    static int64_t correctTick (int64_t tick, int timingIndex, int swingPercent, int shiftTicks);

    Sequence& seq() { return sequences[(size_t) currentSeq]; }
    Track& track() { return seq().tracks[(size_t) currentTrack]; }
    // the tempo now: master tempo, or the sequence's tempo with its TEMPO CHANGE events
    double tempo() const { return masterTempo ? masterTempoValue : sequences[(size_t) currentSeq].tempoAt (tick.load()); }

    // EDIT > USER: settings a sequence gets when it is first recorded into
    // (tempo, Tsig, Loop, Bars; track 1's S:, MIDI channel, Velo%, Pgm for every track)
    Sequence userDefaults;
    void applyUserDefaults(); // to every unused sequence

    // step edit options
    bool autoStepIncrement = true;
    bool durationAsPlayed = true;   // false: TC VALUE
    int durationTcPercent = 100;    // of the Timing grid

    // ---- transport (message thread, with `lock` held)
    void play (bool fromStart, RecMode mode = RecMode::none);
    void stop();
    void setRecMode (RecMode m) { recMode.store ((int) m); }   // punch in / out while playing
    RecMode getRecMode() const { return (RecMode) recMode.load(); }
    bool isPlaying() const { return playing.load(); }
    bool isCountingIn() const { return countInLeft.load() > 0; }
    int64_t getTick() const { return tick.load(); }
    void locate (int64_t t) { pendingLocate.store (t); if (! playing.load()) tick.store (juce::jmax<int64_t> (0, t)); }
    juce::String positionString(); // "001.01.00"

    // live performance helpers (message thread)
    std::atomic<bool> noteRepeat { false };
    std::atomic<bool> eraseHeld { false };
    std::array<std::atomic<int>, 16> heldPadNote;  // -1 = pad not held
    std::array<std::atomic<int>, 16> heldPadVelocity;

    // NOTE VARIATION slider: the assign window (SHIFT + AFTER) and the AFTER key
    std::atomic<int> nvNote { 37 };          // Assign note 35..98, noteOff_ = OFF
    std::atomic<int> nvParam { 0 };          // VarType
    std::atomic<int> nvLow { -120 }, nvHigh { 120 };
    std::atomic<int> nvCtrl { -1 };          // controller that moves the slider (-1 = OFF)
    std::atomic<bool> nvAfter { false };     // AFTER: the slider also changes the sequence's notes
    std::atomic<float> nvSlider { 0.5f };    // 0..1
    Variation sliderVariation() const
    {
        const float v = nvSlider.load();
        return { nvParam.load(), (int) std::lround (nvLow.load() + (nvHigh.load() - nvLow.load()) * v) };
    }
    // DRUM screen "Pad to internal sound": OFF = pads (and MIDI in) do not play the sampler
    std::atomic<bool> padToInternal { true };
    // PROGRAM mode: live notes play the drum being edited (-1 = the current track's drum)
    std::atomic<int> liveDrumOverride { -1 };

private:
    struct PendingOff { int64_t tick; int note; int channel; int port; };

    void onTick (Sequence& sq, int64_t t, int samplePos);
    // the notes of the sequence's tracks at tick t (the active sequence, or the 2nd one)
    void playTracks (Sequence& sq, int64_t t, int samplePos, bool second);
    void handleLive (const juce::MidiMessage& m, int samplePos, Sequence& sq, bool toTrackOut = true, bool recordOff = true);
    // MIDI IN: channel filter, MIDI filter, soft thru, program change -> sequence, sustain pedal
    void handleExternal (const juce::MidiMessage& m, int samplePos, Sequence& sq);
    void emitSync (const juce::MidiMessage& m, int samplePos);   // to the Sync Out port(s)
    juce::MidiMessage mmc (int command) const;
    double secondsAt (int64_t t) const;
    void sendQuarterFrame (int samplePos);
    void fullFrameTime (double seconds, int& h, int& m, int& s, int& f) const;
    void recordNoteOn (Sequence& sq, int note, int velocity, Variation v);
    // note on to the sampler, with its note variation sent just before it
    void noteOnOut (int channel, int note, int velocity, Variation v, int samplePos);
    void recordNoteOff (Sequence& sq, int note);
    void addOff (int64_t offTick, int note, int channel, int port = 0);
    void emit (int port, const juce::MidiMessage& m, int samplePos);
    void emitToTrackOut (const Track& tr, const juce::MidiMessage& m, int samplePos);
    void flushOffs (int samplePos);
    void finishHeldRecordings (Sequence& sq);
    // end of a sequence in SONG mode: next repetition / step; false = the song has ended
    bool advanceSong();

    double rate = 44100.0;
    std::atomic<bool> playing { false };
    std::atomic<bool> stopRequested { false };
    std::atomic<int> recMode { 0 };
    std::atomic<int64_t> tick { 0 };
    std::atomic<int64_t> pendingLocate { -1 };
    std::atomic<int> countInLeft { 0 };
    std::atomic<bool> startFresh { false };
    double tickFrac = 0.0;
    int pass = 0;
    Variation liveVar;                  // sent by the panel with the next live note (16 LEVELS)
    int liveVarHigh = 0;
    bool liveVarSet = false;

    juce::MidiBuffer outBuf;
    std::vector<std::pair<int, juce::MidiMessage>> sysexOut;
    size_t sysexSent = 0;
    sysexdump::Receiver dumpReceiver;
    juce::MidiBuffer portBuf[2];        // MIDI OUT A / B
    std::vector<PendingOff> offs;       // preallocated, never grows past its capacity
    std::array<int64_t, 128> recStart;  // raw tick of each held, recording note (-1 = none)

    int64_t tick2 = 0;                  // position in the 2nd sequence
    // sync
    int64_t samplesDone = 0;
    bool clockStartPending = false;     // the first MIDI clock after START / CONTINUE is the current tick
    int mtcInPieces[8] {};
    int mtcInMask = 0;
    int64_t lastMtcAt = -1;
    double mtcOutAcc = 0.0;
    int mtcOutPiece = 0;
    int mtcOutTime[4] {};               // h, m, s, f of the current quarter frame cycle
    bool sustainDown = false;
    std::array<bool, 128> sustained {};

    // metronome
    juce::AudioBuffer<float> clickBuf;
    int clickBufLen = 0;
    int clickPos = -1;
    float clickFreq = 1000.0f;
    float clickGain = 1.0f;
    void triggerClick (bool accent, int64_t t, int samplePos);
    int countInLength() const;
};

} // namespace rks
