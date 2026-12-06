#pragma once

#include "Screen.h"
#include "engine/Sample.h"

namespace rks
{

// TRIM mode (SHIFT + 5): editing the sounds in memory.
//   TRIM [F1]   St: / End: of the sound, the whole wave with the part played highlighted
//   LOOP [F2]   To: / Lngth: or End: / Loop: ON-OFF
//   ZONE [F3]   the sound divided into up to 16 zones, each with its own St: / End:
//   PARAMS [F4] Level, Tune, BEAT LOOP FUNCTION (Beat, Sample tempo, New tempo)
//   EDIT [F5]   DISCARD, LOOP FROM ST TO END, SECTION -> NEW SOUND, INSERT, DELETE, SILENCE,
//               REVERSE, TIME STRETCH (+ BPM match), SLICE SOUND (from ZONE)
//   PLAY X [F6] plays the sound as the PLAY X: field says (ALL, ZONE, BEFOR ST, BEFOR TO, AFTR END)
// OPEN WINDOW on Snd: opens the Sound window (name, spec, DELETE, CONVRT, COPY); on St:, End:,
// To: ... the fine windows with a zoomed wave. Pressing the key of the page shown changes the
// order the DATA wheel goes through the sounds (memory, size, name).

struct TrimState
{
    int sound = 0;
    int page = 0;          // 0 TRIM, 1 LOOP, 2 ZONE, 3 PARAMS
    int playX = 0;         // ALL, ZONE, BEFOR ST, BEFOR TO, AFTR END
    int view = 0;          // stereo: LEFT / RIGHT
    bool fixLength = false;     // Smpl Lngth: VARI / FIX
    bool fixLoopLength = false; // Loop Lngth: VARI / FIX
    bool loopShowsEnd = false;  // LOOP screen: Lngth: or End:
    int zoneCount = 16, zone = 0;   // the instrument divides a sound into 16 zones by default
    std::vector<std::pair<int, int>> zones;
    int zonesForSound = -1;
    const void* zonesForData = nullptr;
    int sortMode = 0;      // 0 memory, 1 size, 2 name
    double sortShownAt = 0.0;
    int zoom = 4;          // fine windows
};

class TrimScreenBase : public FieldScreen
{
public:
    using FieldScreen::FieldScreen;
    void onFunction (int f) override;
    bool onNoteVariationSlider (float v01) override;
    bool animates() const override { return true; } // the sort message times out

    static TrimState state;
    static void showPage (Machine& m, int page);

protected:
    SamplePtr sound() const;
    void edit (const std::function<void (Sample&)>& fn);
    void ensureZones();
    // section the EDIT operations work on: trim St..End, or the zone on the ZONE screen
    std::pair<int, int> section() const;
    void playX();

    Field soundField (int x, int y, int width);
    Field playXField (int x, int y);
    Field frameField (const juce::String& label, int x, int y, std::function<int (const Sample&)> get,
                      std::function<void (Sample&, int)> set);
    // waveform of frames [from, to) in the box; frames [selA, selB) shown inverted; marker frame (-1 none)
    void drawWave (LcdScreen& lcd, int x, int y, int w, int h, int from, int to, int selA, int selB, int marker = -1);
    void drawCommon (LcdScreen& lcd, const std::array<juce::String, 6>& keys);
    void drawWindowFrame (LcdScreen& lcd, const juce::String& title, int x = 0, int w = 248);
    void stepSound (int steps);
    void addFrameField (Field f) { frameFields.push_back ((int) fields.size()); fields.push_back (std::move (f)); }

    int page = 0;
    std::vector<int> frameFields;   // fields the SHIFT + NOTE VARIATION slider can set
};

class TrimScreen : public TrimScreenBase
{
public:
    explicit TrimScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onOpenWindow() override;
};

class LoopScreen : public TrimScreenBase
{
public:
    explicit LoopScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onOpenWindow() override;
};

class ZoneScreen : public TrimScreenBase
{
public:
    explicit ZoneScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onOpenWindow() override;
};

class SoundParamsScreen : public TrimScreenBase
{
public:
    explicit SoundParamsScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onOpenWindow() override;
};

// Start fine / End fine / Loop To fine / Loop End fine / Zone start fine / Zone end fine
class TrimFineScreen : public TrimScreenBase
{
public:
    enum class Kind { start, end, loopTo, loopEnd, zoneStart, zoneEnd };
    TrimFineScreen (Machine& m, Kind k);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onWheel (int steps) override;
    void onCursor (int dx, int dy) override;
private:
    int point() const;
    void setPoint (int v);
    int framesPerColumn() const;
    Kind kind;
};

class EditSoundScreen : public TrimScreenBase
{
public:
    EditSoundScreen (Machine& m, bool fromZone);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onPad (int, int, int) override;
    bool capturesPads() const override;

    int ratio = 10000;    // TIME STRETCH: 1/100 %
private:
    void rebuild();
    void doIt();
    juce::String nameFor (int which);

    bool fromZone;
    int mode = 0;
    juce::String newName;
    int insertSound = 0;
    int preset = 0, variant = 0, adjust = 0;
    int margin = 30;
    bool newProgram = true;
    juce::StringArray modes;
};

class BpmMatchScreen : public TrimScreenBase
{
public:
    BpmMatchScreen (Machine& m, int& ratioRef, int sectionFrames);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
private:
    int& ratio;
    int frames;
    int beat = 4;
    int sourceTempo = 1200, newTempo = 1200; // 1/10 BPM
};

class SoundWindowScreen : public TrimScreenBase
{
public:
    explicit SoundWindowScreen (Machine& m);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onPad (int, int, int) override;
    bool capturesPads() const override { return focus == 0; }
};

// DELETE (one or ALL), COPY, CONVERT (stereo <-> mono, re-sample)
class SoundOpScreen : public TrimScreenBase
{
public:
    enum class Kind { del, delAll, copy, convert, stereoToMono, monoToStereo, resample, zones };
    SoundOpScreen (Machine& m, Kind k);
    void draw (LcdScreen& lcd) override;
    void onFunction (int f) override;
    void onPad (int, int, int) override;
    bool capturesPads() const override;
private:
    void doIt();
    void nameWindow (juce::String& target);
    Kind kind;
    std::vector<juce::String*> nameRefs;   // per field: the name it edits (nullptr = none)
    int target = 0, other = 0, convertMode = 0, zoneCount = 1;
    juce::String name1, name2;
    int newRate = 44100, quality = 0, bits = 16;
};

} // namespace rks
