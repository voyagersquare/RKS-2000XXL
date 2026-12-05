#include "Machine.h"
#include "MainScreen.h"

namespace rks
{

const juce::StringArray Machine::timingNames { "OFF", "1/8", "1/8(3)", "1/16", "1/16(3)", "1/32", "1/32(3)" };

Machine::Machine (Sampler& s, Transport& t, juce::MidiMessageCollector& out)
    : sampler (s), transport (t), midiOut (out)
{
    timingIndex = 3; // 1/16
    for (int i = 0; i < (int) sequences.size(); ++i)
    {
        auto& sq = sequences[(size_t) i];
        sq.name = "Sequence" + juce::String (i + 1).paddedLeft ('0', 2);
        for (int k = 0; k < (int) sq.tracks.size(); ++k)
            sq.tracks[(size_t) k].name = "Track-" + juce::String (k + 1).paddedLeft ('0', 2);
    }
    syncTransport();
    showMainScreen();
}

Machine::~Machine() = default;

double Machine::tempo() const
{
    return masterTempo ? masterTempoValue : sequences[(size_t) currentSeq].tempo;
}

void Machine::setTempo (double bpm)
{
    bpm = juce::jlimit (30.0, 300.0, std::round (bpm * 10.0) / 10.0);
    if (masterTempo)
        masterTempoValue = bpm;
    else
        seq().tempo = bpm;
    syncTransport();
}

void Machine::selectSequence (int index)
{
    currentSeq = juce::jlimit (0, 98, index);
    syncTransport();
}

void Machine::syncTransport()
{
    transport.tempo = tempo();
    transport.bars = seq().bars;
    transport.loop = seq().loop;
    transport.tsigNum = seq().tsigNum;
    transport.tsigDen = seq().tsigDen;
    requestRedraw();
}

void Machine::showMainScreen()
{
    showScreen (std::make_unique<MainScreen> (*this));
}

void Machine::showScreen (std::unique_ptr<Screen> s)
{
    screen = std::move (s);
    requestRedraw();
}

const LcdScreen& Machine::getLcd()
{
    // the Now: field and other live values change while playing
    if (lcdDirty || transport.isPlaying())
    {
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
    if (digit >= 1 && digit <= 9)
        showScreen (std::make_unique<PlaceholderScreen> (*this, names[digit]));
}

void Machine::buttonDown (const juce::String& id)
{
    if (id == "SHIFT") { shiftHeld = true; requestRedraw(); return; }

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
            showScreen (std::make_unique<PlaceholderScreen> (*this, "SAVE"));
        else if (screen)
            screen->onEnter();
    }
    else if (id == "MAIN_SCREEN") showMainScreen();
    else if (id == "OPEN_WINDOW") { if (screen) screen->onOpenWindow(); }
    else if (id.length() == 2 && id[0] == 'F') { if (screen) screen->onFunction (id.getLastCharacters (1).getIntValue()); }
    else if (id == "CURSOR_LEFT")  { if (screen) screen->onCursor (-1, 0); }
    else if (id == "CURSOR_RIGHT") { if (screen) screen->onCursor (1, 0); }
    else if (id == "CURSOR_UP")    { if (screen) screen->onCursor (0, -1); }
    else if (id == "CURSOR_DOWN")  { if (screen) screen->onCursor (0, 1); }
    else if (id.startsWith ("BANK_")) padBank = id.getLastCharacters (1)[0] - 'A';
    else if (id == "FULL_LEVEL") fullLevel = ! fullLevel;
    else if (id == "16_LEVELS")
    {
        // TODO: the real unit first shows the "Assign 16 levels" window (VELOCITY / NOTE VAR)
        sixteenLevels = ! sixteenLevels;
        if (sixteenLevels)
            sixteenLevelsNote = sampler.getProgram (sampler.drumProgram (0)).padNote[(size_t) lastPadIndex];
    }
    else if (id == "PLAY") transport.play (false);
    else if (id == "PLAY_START") transport.play (true);
    else if (id == "STOP")
    {
        transport.stop();
        midiOut.addMessageToQueue (juce::MidiMessage::allNotesOff (1).withTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001));
    }
    else if (id == "REC")      transport.recording = ! transport.recording.load();
    else if (id == "OVERDUB")  transport.overdub = ! transport.overdub.load();
    else if (id == "GO_TO" || id == "BAR_LEFT")
    {
        if (id == "BAR_LEFT" && shiftHeld) transport.setTick (0);
        else if (id == "BAR_LEFT")
        {
            const auto bar = transport.ticksPerBar();
            transport.setTick (juce::jmax<int64_t> (0, (transport.getTick() - 1) / bar * bar));
        }
        else transport.setTick (0);
    }
    else if (id == "BAR_RIGHT")
    {
        const auto bar = transport.ticksPerBar();
        const auto t = shiftHeld ? transport.lengthTicks() - bar : (transport.getTick() / bar + 1) * bar;
        transport.setTick (juce::jlimit<int64_t> (0, transport.lengthTicks() - 1, t));
    }
    else if (id == "TAP_TEMPO")
    {
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (! tapTimes.empty() && now - tapTimes.back() > 2.0)
            tapTimes.clear();
        tapTimes.push_back (now);
        if (tapTimes.size() > 4)
            tapTimes.erase (tapTimes.begin());
        if (tapTimes.size() >= 2)
            setTempo (60.0 * (double) (tapTimes.size() - 1) / (tapTimes.back() - tapTimes.front()));
    }

    requestRedraw();
}

void Machine::buttonUp (const juce::String& id)
{
    if (id == "SHIFT")
        shiftHeld = false;
    requestRedraw();
}

void Machine::sendNote (int note, int velocity, bool on)
{
    const double ts = juce::Time::getMillisecondCounterHiRes() * 0.001;
    auto m = on ? juce::MidiMessage::noteOn (1, note, (juce::uint8) juce::jlimit (1, 127, velocity))
                : juce::MidiMessage::noteOff (1, note);
    m.setTimeStamp (ts);
    midiOut.addMessageToQueue (m);
}

void Machine::padDown (int pad, int velocity)
{
    const int padIndex = padBank * 16 + pad;
    auto& pgm = sampler.getProgram (sampler.drumProgram (0));
    int note = pgm.padNote[(size_t) padIndex];

    if (sixteenLevels)
    {
        // VELOCITY type: PAD 1 weakest .. PAD 16 strongest, all pads play the same note
        note = sixteenLevelsNote;
        velocity = (pad + 1) * 127 / 16;
    }
    else
    {
        lastPadIndex = padIndex;
        if (fullLevel)
            velocity = 127;
    }

    sendNote (note, velocity, true);
    heldPadNotes[pad] = note;
    if (screen)
        screen->onPad (padIndex, note, velocity);
    requestRedraw();
}

void Machine::padUp (int pad)
{
    auto it = heldPadNotes.find (pad);
    if (it != heldPadNotes.end())
    {
        sendNote (it->second, 0, false);
        heldPadNotes.erase (it);
    }
}

void Machine::dataWheel (int steps)
{
    if (screen)
        screen->onWheel (steps);
}

void Machine::setMainVolume (float v01)
{
    // audio taper
    sampler.masterVolume = v01 * v01;
}

bool Machine::led (const juce::String& id) const
{
    if (id.startsWith ("BANK_")) return padBank == id.getLastCharacters (1)[0] - 'A';
    if (id == "FULL_LEVEL") return fullLevel;
    if (id == "16_LEVELS") return sixteenLevels;
    if (id == "PLAY") return transport.isPlaying();
    if (id == "REC") return transport.recording.load();
    if (id == "OVERDUB") return transport.overdub.load();
    return false;
}

} // namespace rks
