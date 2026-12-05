#pragma once

#include "Screen.h"
#include "engine/Sampler.h"
#include "engine/Transport.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <map>

namespace rks
{

// The "operating system" of the instrument: panel controls -> screens, sequencer
// state, pad handling (banks, FULL LEVEL, 16 LEVELS) and LEDs.
class Machine
{
public:
    Machine (Sampler&, Transport&, juce::MidiMessageCollector&);
    ~Machine();

    // ---- panel input (message thread)
    void buttonDown (const juce::String& id);
    void buttonUp (const juce::String& id);
    void padDown (int pad /*0..15, PAD 1..16*/, int velocity);
    void padUp (int pad);
    void dataWheel (int steps);
    void setNoteVariation (float v01) { noteVariation = v01; }
    void setMainVolume (float v01);
    void setRecGain (float v01) { recGain = v01; }

    // ---- output
    bool led (const juce::String& id) const;
    const LcdScreen& getLcd();   // redraws the current screen if needed
    bool isShiftHeld() const { return shiftHeld; }
    std::function<void()> onStateChanged;

    // ---- state used by the screens
    struct Track
    {
        juce::String name;
        bool used = false, on = true;
        int drum = 0;        // DRUM1..4 (0..3)
        int midiOut = 0;     // 0 = OFF, 1..32
        int veloRatio = 100; // Velo% 1..200
        int programChange = 0; // 0 = OFF, 1..128
    };
    struct Sequence
    {
        juce::String name;
        bool used = false;
        double tempo = 120.0;
        int bars = 2;
        bool loop = true;
        int tsigNum = 4, tsigDen = 4;
        std::array<Track, 64> tracks;
    };

    Sampler& sampler;
    Transport& transport;

    std::array<Sequence, 99> sequences;
    int currentSeq = 0;     // 0..98
    int currentTrack = 0;   // 0..63
    int timingIndex = 2;    // index into timingNames
    bool masterTempo = false;
    double masterTempoValue = 120.0;
    static const juce::StringArray timingNames;

    Sequence& seq() { return sequences[(size_t) currentSeq]; }
    Track& track() { return seq().tracks[(size_t) currentTrack]; }
    double tempo() const;
    void setTempo (double bpm);
    void selectSequence (int index);
    void syncTransport();   // copy sequence settings to the transport

    int padBank = 0;        // A..D
    int lastPadIndex = 0;   // 0..63
    bool fullLevel = false;
    bool sixteenLevels = false;
    int sixteenLevelsNote = 37;

    void showMainScreen();
    void showScreen (std::unique_ptr<Screen> s);
    void requestRedraw() { lcdDirty = true; if (onStateChanged) onStateChanged(); }

private:
    void sendNote (int note, int velocity, bool on);
    void openMode (int digit);

    juce::MidiMessageCollector& midiOut;
    std::unique_ptr<Screen> screen;
    LcdScreen lcd;
    bool lcdDirty = true;
    bool shiftHeld = false;
    float noteVariation = 0.5f, recGain = 0.5f;
    std::map<int, int> heldPadNotes; // pad (0..15) -> note sent
    std::vector<double> tapTimes;
};

} // namespace rks
