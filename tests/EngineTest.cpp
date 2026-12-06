// Headless tests: project files (save -> load gives back the same machine) and sampling
// (threshold, pre-record, time, stop).
// Build target: RKSEngineTests (run it; exit code 0 = all passed).

#include "engine/Recorder.h"
#include "os/Project.h"
#include "engine/SoundEdit.h"
#include "engine/MpcFiles.h"
#include "engine/Sequencer.h"

#include <iostream>
#include <memory>

using namespace rks;

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { ++failures; std::cerr << "FAILED line " << __LINE__ << ": " #cond "\n"; } } while (0)

namespace
{
Sample sine (int frames, int channels, double rate)
{
    Sample s;
    s.name = "sine";
    s.sampleRate = rate;
    s.data.setSize (channels, frames);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < frames; ++i)
            s.data.setSample (c, i, 0.5f * (float) std::sin (i * 0.05 * (c + 1)));
    s.end = frames;
    return s;
}

void testProject()
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    auto samplerPtr = std::make_unique<Sampler>(); auto& sampler = *samplerPtr;
    auto seqPtr = std::make_unique<Sequencer>(); auto& seq = *seqPtr;
    auto s = sine (3000, 2, 44100.0);
    s.name = juce::String::fromUTF8 ("Kick Čžš");
    s.start = 100;
    s.tune = -15;
    const int idx = sampler.addSound (std::move (s));
    CHECK (idx == 0);
    sampler.addSound (sine (500, 1, 22050.0));

    auto& pgm = sampler.getProgram (0);
    pgm.name = "MojKit";
    pgm.forNote (37)->sampleIndex = 0;
    pgm.forNote (37)->filterFreq = 42;
    pgm.forNote (36)->sampleIndex = 1;
    pgm.forNote (36)->muteGroup = 3;
    pgm.padNote[5] = 60;
    pgm.forNote (37)->soundMode = (int) SoundMode::velSw;
    pgm.forNote (37)->optNote1 = 36;
    pgm.forNote (37)->optOver1 = 70;
    pgm.forNote (46)->muteNote1 = 42;
    pgm.forNote (40)->veloPitch = -30;
    pgm.programChange = 9;
    sampler.drumSettings[1].receiveVolume = false;
    sampler.drumSettings[1].midiVolume = 64;
    sampler.addProgram ("Drugi");
    sampler.drumProgram (2) = 1;
    pgm.forNote (37)->fxPath = 2;
    pgm.forNote (37)->indivOut = 10;
    pgm.fx[1].set (fxEchoFbL, 77);
    pgm.fx[3].set (fxRevType, (int) RevType::gated2);
    sampler.drumMix[2][5].level = 33;
    sampler.fxDrum = 2;
    sampler.masterLevelDb = -6;
    sampler.stereoMixSourceDrum = true;

    {
        const juce::SpinLock::ScopedLockType sl (seq.lock);
        auto& sq = seq.sequences[4];
        sq.used = true;
        sq.name = juce::String::fromUTF8 ("Groove Đ");
        sq.tempo = 93.5;
        sq.bars = 4;
        sq.tracks[2].used = true;
        sq.tracks[2].name = "Bubanj";
        sq.tracks[2].midiOut = 18;
        sq.tracks[2].insert ({ 0, 37, 100, 24, 0 });
        sq.tracks[2].insert ({ 96, 36, 80, 12, 0 });
        NoteEvent dcy { 48, 37, 90, 12, 0 };
        dcy.varType = (int) VarType::decay;
        dcy.tune = 77;
        sq.tracks[2].insert (dcy);
        seq.nvNote = 40;
        seq.nvParam = (int) VarType::attack;
        seq.nvLow = 10;
        seq.nvHigh = 60;
        seq.nvAfter = true;
        seq.currentSeq = 4;
        seq.timingIndex = 5;
        seq.count = true;
    }
    juce::int64 before;
    {
        const juce::SpinLock::ScopedLockType sl (seq.lock);
        before = project::fingerprint (sampler, seq);
    }

    juce::TemporaryFile tf { juce::String (project::extension) };
    const auto saved = project::save (tf.getFile(), sampler, seq);
    CHECK (saved.wasOk());
    CHECK (tf.getFile().getSize() > 1000);

    auto s2Ptr = std::make_unique<Sampler>(); auto& s2 = *s2Ptr;
    auto q2Ptr = std::make_unique<Sequencer>(); auto& q2 = *q2Ptr;
    const auto loaded = project::load (tf.getFile(), s2, q2, formats);
    CHECK (loaded.wasOk());
    {
        const juce::SpinLock::ScopedLockType sl (q2.lock);
        CHECK (project::fingerprint (s2, q2) == before);
        CHECK (q2.currentSeq == 4);
        CHECK (q2.sequences[4].name == juce::String::fromUTF8 ("Groove Đ"));
        CHECK (q2.sequences[4].tracks[2].events.size() == 3);
        CHECK (q2.sequences[4].tracks[2].events[1].varType == (int) VarType::decay);
        CHECK (q2.sequences[4].tracks[2].events[1].tune == 77);
        CHECK (q2.nvNote == 40 && q2.nvParam == (int) VarType::attack && q2.nvLow == 10 && q2.nvHigh == 60 && q2.nvAfter);
        CHECK (q2.sequences[4].tracks[2].midiOut == 18);
        CHECK (q2.count);
    }
    CHECK (s2.getNumSounds() == 2);
    if (auto a = s2.getSound (0))
    {
        CHECK (a->name == juce::String::fromUTF8 ("Kick Čžš"));
        CHECK (a->numFrames() == 3000);
        CHECK (a->isStereo());
        CHECK (a->start == 100);
        CHECK (a->tune == -15);
        CHECK (std::abs (a->data.getSample (1, 1234) - 0.5f * (float) std::sin (1234 * 0.1)) < 1.0e-4f); // 24-bit
    }
    if (auto b = s2.getSound (1))
        CHECK (b->sampleRate == 22050.0);
    CHECK (s2.getNumPrograms() == 3); // 2 default + "Drugi"
    CHECK (s2.getProgram (2).name == "Drugi");
    CHECK (s2.getProgram (0).forNote (37)->filterFreq == 42);
    CHECK (s2.getProgram (0).forNote (36)->muteGroup == 3);
    CHECK (s2.getProgram (0).padNote[5] == 60);
    CHECK (s2.drumProgram (2) == 1);
    CHECK (s2.getProgram (0).forNote (37)->soundMode == (int) SoundMode::velSw);
    CHECK (s2.getProgram (0).forNote (37)->optNote1 == 36);
    CHECK (s2.getProgram (0).forNote (37)->optOver1 == 70);
    CHECK (s2.getProgram (0).forNote (46)->muteNote1 == 42);
    CHECK (s2.getProgram (0).forNote (40)->veloPitch == -30);
    CHECK (s2.getProgram (0).programChange == 9);
    CHECK (! s2.drumSettings[1].receiveVolume && s2.drumSettings[1].midiVolume == 64);
    CHECK (s2.getProgram (0).forNote (37)->fxPath == 2);
    CHECK (s2.getProgram (0).forNote (37)->indivOut == 10);
    CHECK (s2.getProgram (0).fx[1].get (fxEchoFbL) == 77);
    CHECK (s2.getProgram (0).fx[3].get (fxRevType) == (int) RevType::gated2);
    CHECK (s2.getProgram (0).fx[0].get (fxRevOn) == 1);
    CHECK (s2.drumMix[2][5].level == 33);
    CHECK (s2.fxDrum == 2 && s2.masterLevelDb == -6 && s2.stereoMixSourceDrum);

    // a file that is not a project leaves the machine untouched
    juce::TemporaryFile bad (".rksp");
    bad.getFile().replaceWithText ("not a zip");
    CHECK (project::load (bad.getFile(), s2, q2, formats).failed());
    CHECK (s2.getNumSounds() == 2);
}

void testPrograms()
{
    // note variation travels in two controller values
    for (int t = 0; t < 4; ++t)
        for (int v = varMin (t); v <= varMax (t); ++v)
        {
            int hi = 0, lo = 0;
            encodeVariation ({ t, v }, hi, lo);
            CHECK (hi >= 0 && hi < 128 && lo >= 0 && lo < 128);
            const auto d = decodeVariation (hi, lo);
            CHECK (d.type == t && d.value == v);
        }

    auto sPtr = std::make_unique<Sampler>(); auto& s = *sPtr;
    s.addSound (sine (100, 1, 44100.0));
    s.addSound (sine (100, 1, 44100.0));
    s.addSound (sine (100, 1, 44100.0));
    s.getProgram (0).forNote (37)->sampleIndex = 2;
    s.getProgram (1).forNote (38)->sampleIndex = 0;
    CHECK (s.countUnusedSounds() == 1);
    CHECK (s.purgeUnusedSounds() == 1);
    CHECK (s.getNumSounds() == 2);
    CHECK (s.getProgram (0).forNote (37)->sampleIndex == 1); // moved down
    CHECK (s.getProgram (1).forNote (38)->sampleIndex == 0);

    // delete / copy programs
    s.addProgram ("Treci");
    s.drumProgram (0) = 2;
    s.drumProgram (1) = 1;
    s.deleteProgram (1);
    CHECK (s.getNumPrograms() == 2);
    CHECK (s.getProgram (1).name == "Treci");
    CHECK (s.drumProgram (0) == 1);
    s.copyProgram (0, 2);
    CHECK (s.getNumPrograms() == 3);
    CHECK (s.getProgram (2).forNote (37)->sampleIndex == 1);

    // master pad assign is shared by the programs that use it
    s.setMasterAssign (0, true);
    s.setMasterAssign (2, true);
    s.setPadNote (0, 4, 90);
    CHECK (s.getProgram (2).padNote[4] == 90);
    CHECK (s.getProgram (1).padNote[4] == defaultPadNotes[4]);
    s.initPadAssign (2, true);
    CHECK (s.getProgram (0).padNote[4] == defaultPadNotes[4]);

    // the sampler plays notes with a variation in front (and modes / mute assign don't crash)
    s.prepare (44100.0, 512);
    s.getProgram (0).forNote (38)->soundMode = (int) SoundMode::simult;
    s.getProgram (0).forNote (38)->optNote1 = 37;   // 38 has no sound itself: 37's plays
    s.getProgram (0).forNote (38)->muteNote1 = 36;
    s.drumProgram (0) = 0;
    juce::AudioBuffer<float> out (2, 512);
    juce::MidiBuffer midi;
    int hi = 0, lo = 0;
    encodeVariation ({ (int) VarType::tuning, 120 }, hi, lo);
    midi.addEvent (juce::MidiMessage::controllerEvent (1, varCcHigh, hi), 0);
    midi.addEvent (juce::MidiMessage::controllerEvent (1, varCcLow, lo), 0);
    midi.addEvent (juce::MidiMessage::noteOn (1, 38, (juce::uint8) 100), 0);
    s.process (out, midi);
    CHECK (out.getMagnitude (0, 512) > 0.01f);
    CHECK (s.lastVelocity == 100);
}

float energy (const juce::AudioBuffer<float>& b, int ch)
{
    return ch < b.getNumChannels() ? b.getRMSLevel (ch, 0, b.getNumSamples()) : 0.0f;
}

void testMixer()
{
    auto sPtr = std::make_unique<Sampler>(); auto& s = *sPtr;
    s.prepare (44100.0, 512);
    s.addSound (sine (6000, 1, 44100.0));
    auto& np = *s.getProgram (0).forNote (37);
    np.sampleIndex = 0;
    np.decay = 0;
    juce::AudioBuffer<float> out (Sampler::maxOutputs, 512);
    auto play = [&] (bool hit)
    {
        juce::MidiBuffer midi;
        if (hit)
            midi.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 127), 0);
        s.process (out, midi);
    };

    // pan L50: the right channel is silent
    np.pan = -50;
    play (true);
    CHECK (energy (out, 0) > 0.05f);
    CHECK (energy (out, 1) < 1.0e-4f);
    np.pan = 0;
    for (int i = 0; i < 40; ++i) play (false);

    // individual output 3 = device channel 4, pair 5/6 = channels 6 and 7
    np.indivOut = 3;
    play (true);
    CHECK (energy (out, 4) > 0.05f);
    CHECK (energy (out, 5) < 1.0e-6f);
    np.indivOut = 11;
    for (int i = 0; i < 40; ++i) play (false);
    play (true);
    CHECK (energy (out, 6) > 0.05f && energy (out, 7) > 0.05f);
    np.indivOut = 0;

    // stereo level 0: silent stereo
    np.level = 0;
    for (int i = 0; i < 40; ++i) play (false);
    play (true);
    CHECK (energy (out, 0) < 1.0e-6f);
    np.level = 100;

    // reverb 1 send: a tail after the sound has ended; none without the send
    for (int i = 0; i < 40; ++i) play (false);
    play (true);
    for (int i = 0; i < 30; ++i) play (false);
    CHECK (energy (out, 0) < 1.0e-6f);
    np.fxPath = 3;
    play (true);
    for (int i = 0; i < 30; ++i) play (false);
    CHECK (energy (out, 0) > 1.0e-5f);

    // Direct sig OFF: only the reverb (which starts after its pre-delay)
    for (int i = 0; i < 400; ++i) play (false);
    s.getProgram (0).fx[2].set (fxDirect, 0);
    play (true);
    CHECK (energy (out, 0) < 1.0e-4f);
    s.getProgram (0).fx[2].set (fxDirect, 1);
    np.fxPath = 0;

    // every multi-effect module and type stays finite
    auto& m1 = s.getProgram (0).fx[0];
    for (int p : { fxDistOn, fxFiltOn, fxModOn, fxEchoOn, fxRevOn })
        m1.set (p, 1);
    m1.set (fxDistGain, 60);
    m1.set (fxRingDepth, 50);
    m1.set (fxMid1Gain, 12);
    m1.set (fxMid1ModDepth, 99);
    m1.set (fxModFeedback, 99);
    np.fxPath = 1;
    for (int type = 0; type < 7; ++type)
        for (int patch = 0; patch < 3; ++patch)
        {
            m1.set (fxModType, type);
            m1.set (fxPatch, patch);
            m1.set (fxEchoType, (type + patch) % 4);
            m1.set (fxRevType, type);
            play (true);
            for (int i = 0; i < 4; ++i) play (false);
            bool finite = true;
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    finite = finite && std::isfinite (out.getSample (c, i)) && std::abs (out.getSample (c, i)) < 8.0f;
            CHECK (finite);
            CHECK (energy (out, 0) > 1.0e-6f);
        }
    // a block longer than the prepared size is processed in pieces
    juce::AudioBuffer<float> big (2, 5000);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 37, (juce::uint8) 127), 4000);
    s.process (big, midi);
    CHECK (big.getRMSLevel (0, 4000, 1000) > 0.01f);

    // Copy pgm mix to drum: a drum taking a program takes over its mixer
    s.stereoMixSourceDrum = true;
    s.getProgram (1).forNote (37)->level = 55;
    s.drumProgram (0) = 1;
    play (false);
    CHECK (s.drumMix[0][37 - firstDrumNote].level == 55);
    CHECK (&s.stereoMix (0, 37) == &s.drumMix[0][37 - firstDrumNote]);

    // Master level -inf: silence everywhere
    s.masterLevelDb = Sampler::masterLevelOff;
    s.drumProgram (0) = 0;
    play (true);
    CHECK (out.getMagnitude (0, 512) == 0.0f);
}

// the MPC2000XL file formats: what is written is read back the same
void testMpcFiles()
{
    // SND
    auto snd = sine (2000, 2, 44100.0);
    snd.name = juce::String::fromUTF8 ("Čupavi bas");
    snd.start = 10; snd.end = 1900; snd.loopTo = 500; snd.loop = true; snd.tune = -35; snd.level = 150; snd.beats = 8;
    const auto sndData = mpcfile::writeSnd (snd);
    CHECK (sndData.getSize() == 42 + 2000 * 4);
    if (auto back = mpcfile::readSnd (sndData))
    {
        CHECK (back->name == "Cupavi bas");
        CHECK (back->start == 10 && back->end == 1900 && back->loopTo == 500 && back->loop);
        CHECK (back->tune == -35 && back->level == 150 && back->beats == 8 && back->isStereo());
        CHECK (std::abs (back->data.getSample (1, 777) - snd.data.getSample (1, 777)) < 1.0e-4f);
    }
    else
        CHECK (false);
    CHECK (mpcfile::fileName ("Kick: 1", ".snd") == "Kick_ 1.SND");

    // PGM
    auto sPtr = std::make_unique<Sampler>(); auto& s = *sPtr;
    s.addSound (sine (100, 1, 44100.0));
    s.addSound (sine (100, 1, 44100.0));
    s.editSound (0, [] (Sample& x) { x.name = "KICK"; });
    s.editSound (1, [] (Sample& x) { x.name = "SNARE"; });
    auto& pg = s.getProgram (0);
    pg.name = "Moj kit";
    pg.programChange = 7;
    pg.forNote (36)->sampleIndex = 1;
    pg.forNote (37)->sampleIndex = 0;
    pg.forNote (37)->tune = -77;
    pg.forNote (37)->soundMode = (int) SoundMode::velSw;
    pg.forNote (37)->optNote1 = 36;
    pg.forNote (37)->optOver1 = 99;
    pg.forNote (37)->veloPitch = -20;
    pg.forNote (37)->pan = -30;
    pg.forNote (37)->fxPath = 3;
    pg.forNote (37)->indivOut = 5;
    pg.forNote (40)->muteNote2 = 42;
    pg.padNote[3] = 77;
    auto nameOf = [&s] (int i) { return s.getSound (i)->name; };
    const auto pgm = mpcfile::writePgm (pg, nameOf, {});
    CHECK (pgm.getSize() == 2290 + 2 * 17);
    const auto names = mpcfile::pgmSoundNames (pgm);
    CHECK (names.size() == 2 && names[0] == "SNARE" && names[1] == "KICK");   // in the order of use
    Program back;
    CHECK (mpcfile::readPgm (pgm, back, { 11, 10 }));
    CHECK (back.name == "Moj kit" && back.programChange == 7);
    CHECK (back.forNote (36)->sampleIndex == 11 && back.forNote (37)->sampleIndex == 10 && back.forNote (38)->sampleIndex == -1);
    CHECK (back.forNote (37)->tune == -77 && back.forNote (37)->soundMode == (int) SoundMode::velSw);
    CHECK (back.forNote (37)->optNote1 == 36 && back.forNote (37)->optOver1 == 99 && back.forNote (37)->optNote2 == noteOff_);
    CHECK (back.forNote (37)->veloPitch == -20 && back.forNote (37)->pan == -30);
    CHECK (back.forNote (37)->fxPath == 3 && back.forNote (37)->indivOut == 5);
    CHECK (back.forNote (40)->muteNote2 == 42 && back.forNote (40)->muteNote1 == noteOff_);
    CHECK (back.padNote[3] == 77 && back.padNote[0] == 37);

    // APS
    s.addProgram ("Drugi");
    s.getProgram (1).forNote (50)->sampleIndex = 1;
    s.drumProgram (2) = 1;
    s.drumMix[3][4].level = 12;
    s.drumSettings[1].receiveVolume = false;
    s.stereoMixSourceDrum = true;
    s.fxDrum = 3;
    s.masterPadNote[9] = 60;
    mpcfile::ApsSettings st;
    st.padToInternal = false;
    const auto aps = mpcfile::writeAps (s, "ALL_PGMS", st);
    CHECK (mpcfile::apsSoundNames (aps).joinIntoString (",") == "KICK,SNARE");
    auto s2Ptr = std::make_unique<Sampler>(); auto& s2 = *s2Ptr;
    mpcfile::ApsSettings st2;
    CHECK (mpcfile::readAps (aps, s2, { 0, 1 }, st2));
    CHECK (! st2.padToInternal);
    CHECK (s2.getNumPrograms() == 3 && s2.getProgram (2).name == "Drugi");
    CHECK (s2.getProgram (1).forNote (50)->sampleIndex == 1);
    CHECK (s2.getProgram (0).forNote (37)->tune == -77);
    CHECK (s2.drumProgram (2) == 1);
    CHECK (s2.drumMix[3][4].level == 12);
    CHECK (! s2.drumSettings[1].receiveVolume);
    CHECK (s2.stereoMixSourceDrum && s2.fxDrum == 3 && s2.masterPadNote[9] == 60);

    // MID
    Sequence q;
    q.used = true;
    q.name = "Groove";
    q.tempo = 93.5;
    q.bars = 3;
    q.tsigNum = 3; q.tsigDen = 4;
    q.loop = false;
    q.tracks[4].used = true;
    q.tracks[4].name = "Bubnjevi";
    q.tracks[4].drum = 2;
    q.tracks[4].insert ({ 0, 37, 100, 24, -1, 0, 0 });
    q.tracks[4].insert ({ 96, 38, 80, 12, -1, 60, (int) VarType::tuning });
    q.tracks[4].insert ({ 192, 40, 70, 30, -1, -20, (int) VarType::filter });
    q.tracks[9].used = true;
    q.tracks[9].midiOut = 3;
    q.tracks[9].insert ({ 48, 60, 127, 48, -1, 33, (int) VarType::decay });
    Sequence r;
    CHECK (mpcfile::readMid (mpcfile::writeMid (q), r));
    CHECK (r.name == "Groove" && std::abs (r.tempo - 93.5) < 0.01 && ! r.loop);
    CHECK (r.tsigNum == 3 && r.tsigDen == 4 && r.bars == 3);
    CHECK (r.tracks[4].used && r.tracks[4].name == "Bubnjevi" && r.tracks[4].drum == 2);
    CHECK (r.tracks[4].events.size() == 3);
    if (r.tracks[4].events.size() == 3)
    {
        const auto& e = r.tracks[4].events;
        CHECK (e[0].tick == 0 && e[0].note == 37 && e[0].velocity == 100 && e[0].duration == 24 && e[0].tune == 0);
        CHECK (e[1].tick == 96 && e[1].tune == 60 && e[1].varType == (int) VarType::tuning);
        CHECK (e[2].tune == -20 && e[2].varType == (int) VarType::filter && e[2].duration == 30);
    }
    CHECK (r.tracks[9].midiOut == 3 && r.tracks[9].events.size() == 1);
    if (! r.tracks[9].events.empty())
        CHECK (r.tracks[9].events[0].tune == 33 && r.tracks[9].events[0].varType == (int) VarType::decay);
}

// files written by a real MPC2000XL, when RKS_REAL_FILES names their folder (they are not in
// this repository): prints what was read and compares the files written back
void testRealFiles (const juce::String& dir)
{
    auto load = [] (const juce::String& p) { juce::MemoryBlock m; juce::File (p).loadFileAsData (m); return m; };
    
    auto pgm = load ((dir + "Pgm/NEWPGM-A.PGM"));
    std::cout << "pgm sounds: " << mpcfile::pgmSoundNames (pgm).joinIntoString (",") << "\n";
    Program p; std::vector<int> map { 10, 11 };
    std::cout << "readPgm " << mpcfile::readPgm (pgm, p, map) << " name=" << p.name << " pc=" << p.programChange
              << " n35 snd=" << p.notes[0].sampleIndex << " n36 snd=" << p.notes[1].sampleIndex << " pad0=" << p.padNote[0]
              << " lvl=" << p.notes[0].level << " pan=" << p.notes[0].pan << "\n";
    // write it back: same bytes?
    auto back = mpcfile::writePgm (p, [] (int i) { return i == 10 ? juce::String ("M") : juce::String ("ML"); },
                                   { noteOff_, 0, -120, 120 });
    std::cout << "pgm size " << pgm.getSize() << " written " << back.getSize() << "\n";
    int diffs = 0;
    for (size_t i = 0; i < juce::jmin (pgm.getSize(), back.getSize()); ++i)
        if (pgm[i] != back[i]) { if (diffs < 10) std::cout << " diff at " << i << ": " << (int)(uint8_t)pgm[i] << " vs " << (int)(uint8_t)back[i] << "\n"; ++diffs; }
    std::cout << "pgm diffs " << diffs << "\n";
    for (auto f : { "Snd/mono_loop_off.SND", "Snd/stereo_loop_off.SND" })
    {
        auto d = load ((dir + f));
        auto s = mpcfile::readSnd (d);
        std::cout << f << " ok=" << s.has_value();
        if (s) { std::cout << " " << s->name << " frames=" << s->numFrames() << " st=" << s->isStereo() << " rate=" << s->sampleRate
                           << " end=" << s->end << " lvl=" << s->level;
                 auto w = mpcfile::writeSnd (*s); int dd = 0; for (size_t i = 0; i < d.getSize(); ++i) if (d[i] != w[i]) ++dd;
                 std::cout << " rewrite diffs=" << dd << " size " << d.getSize() << "/" << w.getSize(); }
        std::cout << "\n";
    }
    auto aps = load ((dir + "Aps/ALL_PGMS.APS"));
    auto sPtr = std::make_unique<Sampler>(); auto& s = *sPtr; mpcfile::ApsSettings st;
    for (auto n : { "M", "ML" }) { Sample a; a.name = n; a.data.setSize (1, 10); a.end = 10; s.addSound (std::move (a)); }
    std::cout << "aps names " << mpcfile::apsSoundNames (aps).joinIntoString (",") << " read " << mpcfile::readAps (aps, s, { 0, 1 }, st)
              << " pgms " << s.getNumPrograms() << " name " << s.getProgram (0).name << "\n";
    auto aw = mpcfile::writeAps (s, "ALL_PGMS", st);
    int ad = 0; for (size_t i = 0; i < juce::jmin (aps.getSize(), aw.getSize()); ++i) if (aps[i] != aw[i]) { if (ad < 10) std::cout << " aps diff at " << i << ": " << (int)(uint8_t)aps[i] << " vs " << (int)(uint8_t)aw[i] << "\n"; ++ad; }
    std::cout << "aps size " << aps.getSize() << "/" << aw.getSize() << " diffs " << ad << "\n";
    auto mid = load ((dir + "Mid/mpc2000xl_seq_variations.MID"));
    Sequence sq; std::cout << "mid " << mpcfile::readMid (mid, sq) << " name=" << sq.name << " tempo=" << sq.tempo << " bars=" << sq.bars
                           << " t0 events=" << sq.tracks[0].events.size() << " drum=" << sq.tracks[0].drum << " out=" << sq.tracks[0].midiOut << "\n";
    for (auto& e : sq.tracks[0].events) std::cout << "  " << e.tick << " n" << e.note << " v" << e.velocity << " d" << e.duration << " var " << e.varType << "/" << e.tune << "\n";
    auto all = load ((dir + "All/ALL.ALL"));
    auto seqsPtr = std::make_unique<std::array<Sequence, 99>>();
    auto& seqs = *seqsPtr;
    std::cout << "all " << mpcfile::readAll (all, seqs) << " s1=" << seqs[0].name << " used=" << seqs[0].used << " tempo=" << seqs[0].tempo
              << " s2=" << seqs[1].name << " " << seqs[1].used << " t0=" << seqs[0].tracks[0].name << " drum " << seqs[0].tracks[0].drum << "\n";
}

void testSoundEdit()
{
    namespace se = soundedit;
    auto s = sine (1000, 2, 44100.0);
    s.start = 100;
    s.end = 900;

    auto d = se::discard (s, 100, 900);
    CHECK (d.numFrames() == 800);
    CHECK (d.start == 0 && d.end == 800);
    CHECK (std::abs (d.data.getSample (0, 0) - s.data.getSample (0, 100)) < 1.0e-6f);

    auto del = se::deleteSection (s, 200, 300);
    CHECK (del.numFrames() == 900);
    CHECK (std::abs (del.data.getSample (1, 200) - s.data.getSample (1, 300)) < 1.0e-6f);
    CHECK (del.end == 800);

    auto sil = se::silence (s, 10, 20);
    CHECK (sil.data.getSample (0, 15) == 0.0f && sil.data.getSample (0, 25) != 0.0f);

    auto rev = se::reverse (s, 0, 1000);
    CHECK (std::abs (rev.data.getSample (0, 0) - s.data.getSample (0, 999)) < 1.0e-6f);

    auto ins = se::insert (s, sine (50, 1, 44100.0), 500);
    CHECK (ins.numFrames() == 1050);
    CHECK (ins.isStereo());

    auto ts = se::timeStretch (sine (44100, 1, 44100.0), 150.0, 0, 0, 0);
    CHECK (std::abs (ts.numFrames() - 66150) <= 1);
    CHECK (ts.data.getMagnitude (0, 20000, 1000) > 0.3f); // still a signal, not silence

    auto rs = se::resample (s, 22050.0, 2, 16);
    CHECK (std::abs (rs.numFrames() - 500) <= 1);
    CHECK (rs.sampleRate == 22050.0);

    auto [l, r] = se::stereoToMono (s);
    CHECK (! l.isStereo() && ! r.isStereo() && l.numFrames() == 1000);
    auto st = se::monoToStereo (l, sine (400, 1, 44100.0));
    CHECK (st.isStereo() && st.numFrames() == 1000 && st.data.getSample (1, 500) == 0.0f);

    auto zones = se::equalZones (s, 4);
    CHECK (zones.size() == 4 && zones[0].first == 100 && zones[3].second == 900 && zones[1].first == 300);
    auto slices = se::slice (s, zones, 10);
    CHECK (slices.size() == 4 && slices[0].numFrames() == 210 && slices[3].numFrames() == 200);

    s.beats = 4;
    s.loop = false;
    CHECK (std::abs (se::sampleTempo (s) - 60.0 * 4 * 44100.0 / 800) < 1.0e-6);

    // settings changes share the audio
    auto p = std::make_shared<const Sample> (sine (1000, 1, 44100.0));
    auto c = withNewSettings (p);
    c->start = 50;
    CHECK (c->data.getReadPointer (0) == p->data.getReadPointer (0));
    p.reset();
    CHECK (std::abs (c->data.getSample (0, 10) - 0.5f * (float) std::sin (10 * 0.05)) < 1.0e-6f); // still alive

    auto smpPtr = std::make_unique<Sampler>(); auto& smp = *smpPtr;
    smp.addSound (sine (100, 1, 44100.0));
    smp.addSound (sine (200, 1, 44100.0));
    smp.getProgram (0).forNote (40)->sampleIndex = 1;
    smp.getProgram (0).forNote (41)->sampleIndex = 0;
    smp.editSound (1, [] (Sample& x) { x.start = 20; x.name = "Novi"; });
    CHECK (smp.getSound (1)->start == 20 && smp.getSound (1)->name == "Novi");
    smp.deleteSound (0);
    CHECK (smp.getNumSounds() == 1);
    CHECK (smp.getProgram (0).forNote (40)->sampleIndex == 0);
    CHECK (smp.getProgram (0).forNote (41)->sampleIndex == -1);
}

void testRecorder()
{
    constexpr double sr = 48000.0;
    constexpr int block = 480;
    Recorder r;
    r.prepare (sr);
    r.thresholdDb = -20;   // 0.1
    r.prerecMs = 10;       // 480 frames
    r.timeSeconds = 0.1;   // 4800 frames
    r.mode = (int) Recorder::Mode::stereo;

    std::vector<float> l (block), rr (block);
    const float* in[2] = { l.data(), rr.data() };
    auto feed = [&] (float level)
    {
        for (int i = 0; i < block; ++i) { l[(size_t) i] = level * (i % 2 ? 1.0f : -1.0f); rr[(size_t) i] = level * 0.5f; }
        r.process (in, 2, block);
    };

    CHECK (r.arm());
    CHECK (r.getState() == Recorder::State::waiting);
    for (int b = 0; b < 5; ++b) feed (0.01f);           // below the threshold
    CHECK (r.getState() == Recorder::State::waiting);
    feed (0.5f);                                          // starts here
    CHECK (r.getState() == Recorder::State::recording);
    for (int b = 0; b < 20; ++b) feed (0.5f);
    CHECK (r.getState() == Recorder::State::finished);
    auto s = r.takeResult();
    CHECK (s.has_value());
    if (s)
    {
        CHECK (s->numFrames() == 480 + 4800);
        CHECK (s->start == 480);
        CHECK (std::abs (s->data.getSample (0, 479)) < 0.02f);   // pre-record: the quiet part
        CHECK (std::abs (s->data.getSample (0, 480)) > 0.4f);    // threshold crossing
        CHECK (s->isStereo());
    }
    CHECK (r.getState() == Recorder::State::idle);

    // mono R, threshold -64 = starts at once, STOP ends early
    r.mode = (int) Recorder::Mode::monoR;
    r.thresholdDb = -64;
    r.prerecMs = 0;
    r.timeSeconds = 10.0;
    CHECK (r.arm());
    feed (0.2f);
    CHECK (r.getState() == Recorder::State::recording);
    feed (0.2f);
    r.stopNow();
    feed (0.2f);
    CHECK (r.getState() == Recorder::State::finished);
    s = r.takeResult();
    if (s)
    {
        CHECK (! s->isStereo());
        CHECK (s->numFrames() > block && s->numFrames() <= 3 * block);
        CHECK (std::abs (s->data.getSample (0, 10) - 0.1f) < 1.0e-6f); // the right input
    }

    // cancel while waiting
    r.thresholdDb = -10;
    CHECK (r.arm());
    feed (0.0f);
    r.cancel();
    CHECK (r.getState() == Recorder::State::idle);
}
} // namespace

// SAVE ALL (.ALL) and loading it back: sequences, notes, tracks, songs
void testAllRoundTrip()
{
    auto sqPtr = std::make_unique<Sequencer>();
    auto& sq = *sqPtr;
    auto& a = sq.sequences[0];
    a.used = true; a.name = "Groove"; a.tempo = 93.5; a.bars = 3; a.tsigNum = 3; a.tsigDen = 4; a.loop = false;
    auto& t = a.tracks[2];
    t.used = true; t.name = "Kicks"; t.drum = 1; t.veloRatio = 120; t.on = false;
    t.insert ({ 0, 37, 100, 24, -1, 0, 0 });
    t.insert ({ 300, 40, 64, 1500, -1, -40, 0 });   // long note, tuning -40
    t.insert ({ 700, 45, 127, 10, -1, 30, 3 });     // filter +30
    auto& b = sq.sequences[5];
    b.used = true; b.name = "Fill"; b.bars = 1;
    b.tracks[0].used = true;
    b.tracks[0].insert ({ 96, 38, 90, 48, -1, 0, 0 });
    auto& sg = sq.songs[1];
    sg.used = true; sg.name = "Tune"; sg.steps = { { 0, 2 }, { 5, 1 } }; sg.loop = true; sg.lastLoopStep = 1;

    const auto mb = mpcfile::writeAll (sq);
    CHECK ((mb.getSize() - (2064 + 99 * 18 + 20 * 528)) % 16 == 0);
    auto seqsPtr = std::make_unique<std::array<Sequence, 99>>();
    auto& seqs = *seqsPtr;
    CHECK (mpcfile::readAll (mb, seqs));
    CHECK (seqs[0].used && seqs[0].name.trim() == "Groove");
    CHECK (std::abs (seqs[0].tempo - 93.5) < 0.01);
    CHECK (seqs[0].bars == 3 && seqs[0].tsigNum == 3 && seqs[0].tsigDen == 4 && ! seqs[0].loop);
    const auto& rt = seqs[0].tracks[2];
    CHECK (rt.used && rt.name.trim() == "Kicks" && rt.drum == 1 && rt.veloRatio == 120 && ! rt.on);
    CHECK (rt.events.size() == 3);
    if (rt.events.size() == 3)
    {
        CHECK (rt.events[1].tick == 300 && rt.events[1].note == 40 && rt.events[1].velocity == 64);
        CHECK (rt.events[1].duration == 1500 && rt.events[1].tune == -40 && rt.events[1].varType == 0);
        CHECK (rt.events[2].varType == 3 && rt.events[2].tune == 30);
    }
    CHECK (seqs[5].used && seqs[5].tracks[0].events.size() == 1);
    CHECK (! seqs[1].used);
    std::array<Song, 20> songs;
    CHECK (mpcfile::readAllSongs (mb, songs));
    CHECK (songs[1].used && songs[1].name.trim() == "Tune" && songs[1].steps.size() == 2 && songs[1].loop);
    if (songs[1].steps.size() == 2)
        CHECK (songs[1].steps[0].reps == 2 && songs[1].steps[1].seq == 5);
    CHECK (! songs[0].used);
}

// every note on counts for the pad lights, sound or not (drum = MIDI channel)
void testBarTsigAndTempo()
{
    Sequence s;
    s.used = true; s.bars = 4; s.tempo = 100.0;
    s.tracks[0].used = true;
    s.tracks[0].insert ({ 0, 37, 100, 24, -1, 0, 0 });
    s.tracks[0].insert ({ 384 + 300, 38, 100, 24, -1, 0, 0 });   // bar 2, beat 4: lost when bar 2 becomes 3/4
    s.tracks[0].insert ({ 768 + 10, 39, 100, 24, -1, 0, 0 });    // bar 3: moves 96 earlier
    s.tempoChanges.push_back ({ 1152, 1500 });                    // bar 4: 150 %
    s.applyTsig (1, 1, 3, 4);
    CHECK (s.hasBarTsig() && s.numOf (1) == 3 && s.numOf (0) == 4 && s.numOf (2) == 4);
    CHECK (s.barStart (2) == 384 + 288 && s.lengthTicks() == 384 * 3 + 288);
    CHECK (s.tracks[0].events.size() == 2);
    if (s.tracks[0].events.size() == 2)
        CHECK (s.tracks[0].events[1].tick == 768 + 10 - 96);
    CHECK (s.tempoChanges.size() == 1 && s.tempoChanges[0].tick == 1152 - 96);
    CHECK (s.barAt (384 + 287) == 1 && s.barAt (384 + 288) == 2);
    int bar, beat, clock;
    s.split (384 + 288 + 100, bar, beat, clock);
    CHECK (bar == 2 && beat == 1 && clock == 4);
    CHECK (s.join (bar, beat, clock) == 384 + 288 + 100);
    CHECK (std::abs (s.tempoAt (0) - 100.0) < 1e-9 && std::abs (s.tempoAt (1152 - 96) - 150.0) < 1e-9);
    s.tempoChangeOn = false;
    CHECK (std::abs (s.tempoAt (2000) - 100.0) < 1e-9);
    s.tempoChangeOn = true;
    // back to 4/4: one signature again
    s.applyTsig (1, 1, 4, 4);
    CHECK (! s.hasBarTsig() && s.lengthTicks() == 384 * 4);

    // MIDI file keeps the bar signatures and the tempo changes
    s.applyTsig (2, 3, 7, 8);
    const auto mid = mpcfile::writeMid (s);
    Sequence m;
    CHECK (mpcfile::readMid (mid, m));
    CHECK (m.bars == 4 && m.numOf (0) == 4 && m.numOf (2) == 7 && m.denOf (3) == 8);
    CHECK (m.tempoChanges.size() == 1 && m.tempoChanges[0].ratio == 1500);

    // .ALL keeps the bar signatures
    auto sqPtr = std::make_unique<Sequencer>();
    auto& sq = *sqPtr;
    sq.sequences[0] = s;
    auto seqsPtr = std::make_unique<std::array<Sequence, 99>>();
    auto& seqs = *seqsPtr;
    CHECK (mpcfile::readAll (mpcfile::writeAll (sq), seqs));
    CHECK (seqs[0].bars == 4 && seqs[0].numOf (1) == 4 && seqs[0].numOf (2) == 7 && seqs[0].denOf (3) == 8);
    CHECK (seqs[0].lengthTicks() == s.lengthTicks());
}

void testDumpAndMix()
{
    // a dump survives the trip through system exclusive messages
    juce::MemoryBlock data;
    for (int i = 0; i < 1000; ++i) { const auto b = (uint8_t) (i * 37 + 200); data.append (&b, 1); }
    const auto msgs = sysexdump::encode (sysexdump::sequence, 7, data);
    CHECK (msgs.size() == 4);
    sysexdump::Receiver rx;
    int done = 0;
    for (const auto& m : msgs)
    {
        for (int i = 0; i < m.getSysExDataSize(); ++i) CHECK (m.getSysExData()[i] < 0x80);
        done += rx.add (m) ? 1 : 0;
    }
    CHECK (done == 1 && rx.index == 7 && rx.kind == 0 && rx.data == data);
    // a lost part spoils the dump
    sysexdump::Receiver rx2;
    CHECK (! rx2.add (msgs[0]) && ! rx2.add (msgs[2]) && ! rx2.add (msgs[3]));

    // recorded mixer changes play back
    auto qPtr = std::make_unique<Sequencer>();
    auto& q = *qPtr;
    q.prepare (44100.0, 512);
    auto& s = q.sequences[0];
    s.used = true; s.bars = 1;
    s.tracks[0].used = true; s.tracks[0].drum = 2;
    s.tracks[0].insertMix ({ 10, 40, 0, 55, -1 });
    s.tracks[0].insertMix ({ 20, 40, 1, -20, -1 });
    std::vector<std::array<int, 4>> got;
    q.onMixEvent = [&got] (int d, int n, int p, int v) { got.push_back ({ d, n, p, v }); };
    q.play (true);
    juce::MidiBuffer mb;
    for (int b = 0; b < 40; ++b) { mb.clear(); q.process (mb, 512); }
    CHECK (got.size() >= 2);
    if (got.size() >= 2)
        CHECK (got[0] == (std::array<int, 4> { 2, 40, 0, 55 }) && got[1] == (std::array<int, 4> { 2, 40, 1, -20 }));
}

void testMidiEvents()
{
    // pitch bend / controllers / program changes from MIDI IN are recorded and played to the track's MIDI OUT
    auto qPtr = std::make_unique<Sequencer>(); auto& q = *qPtr;
    q.prepare (44100.0, 512);
    auto& s = q.sequences[0];
    s.used = true; s.bars = 1;
    s.tracks[0].used = true; s.tracks[0].midiOut = 3;   // A3
    q.play (true, Sequencer::RecMode::overdub);
    juce::MidiBuffer mb, ext;
    for (int b = 0; b < 20; ++b)
    {
        mb.clear(); ext.clear();
        if (b == 5) ext.addEvent (juce::MidiMessage::controllerEvent (1, 7, 99), 0);
        if (b == 8) ext.addEvent (juce::MidiMessage::pitchWheel (1, 12000), 0);
        if (b == 9) ext.addEvent (juce::MidiMessage::programChange (1, 5), 0);
        q.process (mb, 512, &ext);
    }
    const auto& me = s.tracks[0].midiEvents;
    CHECK (me.size() == 3);
    if (me.size() == 3)
    {
        CHECK (me[0].type == MidiEvent::control && me[0].data1 == 7 && me[0].data2 == 99);
        CHECK (me[1].type == MidiEvent::pitchBend && me[1].data1 == 12000);
        CHECK (me[2].type == MidiEvent::program && me[2].data1 == 5);
        CHECK (me[0].tick < me[1].tick);
    }
    q.stop();
    mb.clear(); q.process (mb, 512);
    q.play (true);
    int cc = 0, pb = 0, pc = 0;
    for (int b = 0; b < 40; ++b)
    {
        mb.clear(); q.process (mb, 512);
        for (const auto meta : q.getMidiOut (0))
        {
            const auto m = meta.getMessage();
            if (m.getChannel() != 3) continue;
            if (m.isController() && m.getControllerValue() == 99) ++cc;
            if (m.isPitchWheel() && m.getPitchWheelValue() == 12000) ++pb;
            if (m.isProgramChange() && m.getProgramChangeNumber() == 5) ++pc;
        }
    }
    CHECK (cc == 1 && pb == 1 && pc == 1);

    // .MID keeps them
    Sequence back;
    CHECK (mpcfile::readMid (mpcfile::writeMid (s), back));
    CHECK (back.tracks[0].midiEvents.size() == 3);
}

void testSoundTools()
{
    namespace se = soundedit;
    const auto s = sine (20000, 1, 44100.0);
    auto crushed = se::bitReduce (s, 2, 4, false, 100);
    bool held = true, levels = true;
    for (int i = 0; i < crushed.numFrames(); ++i)
    {
        const float v = crushed.data.getSample (0, i);
        held = held && v == crushed.data.getSample (0, i - i % 4);
        levels = levels && std::abs (v * 2.0f - std::round (v * 2.0f)) < 1.0e-6f;   // steps of 1/2
    }
    CHECK (held && levels && crushed.numFrames() == s.numFrames());
    auto dry = se::bitReduce (s, 2, 4, false, 0);
    CHECK (std::abs (dry.data.getSample (0, 123) - s.data.getSample (0, 123)) < 1.0e-6f);

    auto crossings = [] (const Sample& x)
    {
        int n = 0;
        for (int i = 1; i < x.numFrames(); ++i)
            n += (x.data.getSample (0, i - 1) < 0.0f) != (x.data.getSample (0, i) < 0.0f) ? 1 : 0;
        return n;
    };
    auto longer = se::stretchWide (s, 300.0, 0);
    CHECK (std::abs (longer.numFrames() - 60000) < 200);
    auto shorter = se::stretchWide (s, 30.0, 0);
    CHECK (std::abs (shorter.numFrames() - 6000) < 100);
    auto up = se::pitchShift (s, 12.0, 0);
    CHECK (std::abs (up.numFrames() - s.numFrames()) < 200);
    const double ratio = (double) crossings (up) / juce::jmax (1, crossings (s));
    CHECK (ratio > 1.8 && ratio < 2.2);
    auto fast = se::speed (s, 2.0, 1);
    CHECK (std::abs (fast.numFrames() - 10000) < 10 && fast.sampleRate == s.sampleRate);

    // vintage: the outputs are 16-bit values
    auto smpPtr = std::make_unique<Sampler>(); auto& smp = *smpPtr;
    smp.prepare (44100.0, 512);
    smp.vintage = true;
    auto snd = std::make_shared<Sample> (sine (20000, 1, 44100.0));
    for (int i = 0; i < snd->numFrames(); ++i) snd->data.setSample (0, i, snd->data.getSample (0, i) * 0.7f + 0.00001234f);
    smp.preview (snd);
    juce::AudioBuffer<float> out (2, 512);
    juce::MidiBuffer none;
    bool words = true, sound = false;
    for (int b = 0; b < 8; ++b)
    {
        smp.process (out, none);
        for (int i = 0; i < 512; ++i)
        {
            const float v = out.getSample (0, i);
            sound = sound || v != 0.0f;
            words = words && v * 32768.0f == std::round (v * 32768.0f);
        }
    }
    CHECK (sound && words);
}

void testPadLights()
{
    auto sPtr = std::make_unique<Sampler>(); auto& s = *sPtr;
    s.prepare (44100.0, 512);
    juce::AudioBuffer<float> out (Sampler::maxOutputs, 512);
    CHECK (s.noteHitCount (1, 40) == 0);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (2, 40, (juce::uint8) 100), 0);
    midi.addEvent (juce::MidiMessage::noteOn (2, 40, (juce::uint8) 100), 100);
    s.process (out, midi);
    CHECK (s.noteHitCount (1, 40) == 2);
    CHECK (s.noteHitCount (0, 40) == 0);
}

int main()
{
    testPadLights();
    testAllRoundTrip();
    testBarTsigAndTempo();
    testDumpAndMix();
    testMidiEvents();
    testSoundTools();
    testProject();
    testPrograms();
    testSoundEdit();
    testMixer();
    testMpcFiles();
    if (auto* real = std::getenv ("RKS_REAL_FILES"))
        testRealFiles (juce::String (real));
    testRecorder();
    if (failures == 0)
        std::cout << "All engine tests passed\n";
    return failures == 0 ? 0 : 1;
}
