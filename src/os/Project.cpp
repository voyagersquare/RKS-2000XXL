#include "Project.h"

namespace rks::project
{

namespace
{
using Lock = juce::SpinLock::ScopedLockType;

// every per-note program parameter, by its name in project.xml
const std::pair<const char*, std::atomic<int> NoteParams::*> noteFields[] = {
    { "sample", &NoteParams::sampleIndex }, { "tune", &NoteParams::tune },
    { "attack", &NoteParams::attack },      { "decay", &NoteParams::decay },
    { "decayMode", &NoteParams::decayMode },{ "freq", &NoteParams::filterFreq },
    { "res", &NoteParams::filterRes },      { "fEnv", &NoteParams::filterEnvAmount },
    { "fAttack", &NoteParams::filterAttack },{ "fDecay", &NoteParams::filterDecay },
    { "velLevel", &NoteParams::velToLevel },{ "velFilter", &NoteParams::velToFilter },
    { "overlap", &NoteParams::voiceOverlap },{ "muteGroup", &NoteParams::muteGroup },
    { "level", &NoteParams::level },        { "pan", &NoteParams::pan },
    { "mode", &NoteParams::soundMode },     { "opt1", &NoteParams::optNote1 },
    { "opt2", &NoteParams::optNote2 },      { "over1", &NoteParams::optOver1 },
    { "over2", &NoteParams::optOver2 },     { "veloAttack", &NoteParams::veloAttack },
    { "veloStart", &NoteParams::veloStart },{ "veloPitch", &NoteParams::veloPitch },
    { "mute1", &NoteParams::muteNote1 },    { "mute2", &NoteParams::muteNote2 },
    { "indiv", &NoteParams::indivOut },     { "indivLevel", &NoteParams::indivLevel },
    { "follow", &NoteParams::followStereo },{ "fxPath", &NoteParams::fxPath },
    { "fxLevel", &NoteParams::fxLevel },
};

const char* const fxSetTags[numFxSets] = { "MULTIFX1", "MULTIFX2", "REVERB1", "REVERB2" };

void writeFx (juce::XmlElement& parent, const std::array<FxSettings, numFxSets>& fx)
{
    for (int i = 0; i < numFxSets; ++i)
    {
        auto* e = parent.createNewChildElement (fxSetTags[i]);
        for (int p = 0; p < fxNumParams; ++p)
            e->setAttribute (fxParamInfo (p).id, fx[(size_t) i].get (p));
    }
}

void readFx (const juce::XmlElement& parent, std::array<FxSettings, numFxSets>& fx)
{
    for (int i = 0; i < numFxSets; ++i)
        if (auto* e = parent.getChildByName (fxSetTags[i]))
            for (int p = 0; p < fxNumParams; ++p)
                if (e->hasAttribute (fxParamInfo (p).id))
                    fx[(size_t) i].set (p, e->getIntAttribute (fxParamInfo (p).id));
}

juce::String soundPath (int i) { return "sounds/" + juce::String (i + 1).paddedLeft ('0', 3) + ".wav"; }

// sequences, programs, settings (no audio); `withAudioInfo` adds the sound sizes
std::unique_ptr<juce::XmlElement> toXml (Sampler& sampler, const Sequencer& sq,
                                         const std::array<Sequence, 99>& seqs, bool withAudioInfo)
{
    auto root = std::make_unique<juce::XmlElement> ("RKSPROJECT");
    root->setAttribute ("version", 1);

    auto* set = root->createNewChildElement ("SETTINGS");
    set->setAttribute ("currentSeq", sq.currentSeq);
    set->setAttribute ("currentTrack", sq.currentTrack);
    set->setAttribute ("timing", sq.timingIndex);
    set->setAttribute ("masterTempo", sq.masterTempo);
    set->setAttribute ("masterTempoValue", sq.masterTempoValue);
    set->setAttribute ("count", sq.count);
    set->setAttribute ("countInMode", sq.countInMode);
    set->setAttribute ("clickInPlay", sq.clickInPlay);
    set->setAttribute ("clickInRec", sq.clickInRec);
    set->setAttribute ("clickRate", sq.clickRate);
    set->setAttribute ("waitForKey", sq.waitForKey);
    set->setAttribute ("clickVolume", sq.clickVolume.load());
    set->setAttribute ("clickSource", sq.clickSource.load());
    set->setAttribute ("dumpReceive", sq.dumpReceive.load());
    set->setAttribute ("clickAccentPad", sq.clickAccentPad);
    set->setAttribute ("clickNormalPad", sq.clickNormalPad);
    set->setAttribute ("clickAccentVelo", sq.clickAccentVelo.load());
    set->setAttribute ("clickNormalVelo", sq.clickNormalVelo.load());
    set->setAttribute ("swing", sq.swing);
    {
        const auto& d = sq.userDefaults;
        auto* u = set->createNewChildElement ("USERDEFAULTS");
        u->setAttribute ("tempo", d.tempo); u->setAttribute ("tsigNum", d.tsigNum); u->setAttribute ("tsigDen", d.tsigDen);
        u->setAttribute ("loop", d.loop); u->setAttribute ("bars", d.bars);
        u->setAttribute ("drum", d.tracks[0].drum); u->setAttribute ("midiOut", d.tracks[0].midiOut);
        u->setAttribute ("velo", d.tracks[0].veloRatio); u->setAttribute ("pgmChange", d.tracks[0].programChange);
    }
    set->setAttribute ("shiftEarlier", sq.shiftEarlier);
    set->setAttribute ("shiftAmount", sq.shiftAmount);
    {
        auto* nv = set->createNewChildElement ("NOTEVARIATION");
        nv->setAttribute ("note", sq.nvNote.load()); nv->setAttribute ("param", sq.nvParam.load());
        nv->setAttribute ("low", sq.nvLow.load()); nv->setAttribute ("high", sq.nvHigh.load());
        nv->setAttribute ("ctrl", sq.nvCtrl.load()); nv->setAttribute ("after", sq.nvAfter.load());
    }
    set->setAttribute ("padToInternal", sq.padToInternal.load());
    {
        auto* mi = set->createNewChildElement ("MISC");
        mi->setAttribute ("autoPunch", sq.autoPunch); mi->setAttribute ("punchMode", sq.punchMode);
        mi->setAttribute ("punchIn", (double) sq.punchIn); mi->setAttribute ("punchOut", (double) sq.punchOut);
        mi->setAttribute ("transpose", sq.transposeAmount); mi->setAttribute ("transposeTrack", sq.transposeTrack);
        mi->setAttribute ("transposeFrom", sq.transposeBarFrom); mi->setAttribute ("transposeTo", sq.transposeBarTo);
        mi->setAttribute ("secondSeqOn", sq.secondSeqOn); mi->setAttribute ("secondSeq", sq.secondSeq);
        mi->setAttribute ("tapAveraging", sq.tapAveraging);
    }
    {
        auto* ms = set->createNewChildElement ("MIDISYNC");
        ms->setAttribute ("syncIn", sq.syncInMode.load()); ms->setAttribute ("syncInPort", sq.syncInPort.load());
        ms->setAttribute ("syncOut", sq.syncOutMode.load()); ms->setAttribute ("syncOutPorts", sq.syncOutPorts.load());
        ms->setAttribute ("shiftEarly", sq.shiftEarlyMs.load()); ms->setAttribute ("frameRate", sq.frameRate.load());
        ms->setAttribute ("receiveMmc", sq.receiveMmc.load()); ms->setAttribute ("sendMmc", sq.sendMmc.load());
        ms->setAttribute ("receiveCh", sq.receiveCh.load()); ms->setAttribute ("pgmToSeq", sq.progChangeToSeq.load());
        ms->setAttribute ("sustain", sq.sustainToDuration.load()); ms->setAttribute ("filter", sq.midiFilter.load());
        juce::String blocked;
        for (int i = 0; i < (int) sq.filterPass.size(); ++i)
            if (! sq.filterPass[(size_t) i].load())
                blocked << i << ",";
        ms->setAttribute ("blocked", blocked);
        ms->setAttribute ("softThru", sq.softThru.load());
        juce::StringArray names, sw;
        for (auto& n : sq.deviceNames) names.add (n);
        ms->setAttribute ("deviceNames", names.joinIntoString ("|"));
        for (int i = 0; i < 4; ++i)
            sw.add (juce::String (sq.midiSwCtrl[(size_t) i].load()) + ":" + juce::String (sq.midiSwFunction[(size_t) i].load()));
        ms->setAttribute ("midiSw", sw.joinIntoString (","));
    }

    auto* snds = root->createNewChildElement ("SOUNDS");
    for (int i = 0; i < sampler.getNumSounds(); ++i)
    {
        auto s = sampler.getSound (i);
        if (s == nullptr)
            continue;
        auto* e = snds->createNewChildElement ("SOUND");
        e->setAttribute ("file", soundPath (i));
        e->setAttribute ("name", s->name);
        e->setAttribute ("start", s->start);
        e->setAttribute ("end", s->end);
        e->setAttribute ("loopTo", s->loopTo);
        e->setAttribute ("loop", s->loop);
        e->setAttribute ("tune", s->tune);
        e->setAttribute ("level", s->level);
        e->setAttribute ("beats", s->beats);
        if (withAudioInfo)
            e->setAttribute ("frames", s->numFrames());
    }

    auto* pgms = root->createNewChildElement ("PROGRAMS");
    pgms->setAttribute ("count", sampler.getNumPrograms());
    for (int d = 0; d < Sampler::numDrums; ++d)
    {
        const auto ds = "drum" + juce::String (d + 1);
        const auto& st = sampler.drumSettings[(size_t) d];
        pgms->setAttribute (ds, sampler.drumProgram (d).load());
        pgms->setAttribute (ds + "PgmChange", st.receiveProgramChange.load());
        pgms->setAttribute (ds + "Volume", st.receiveVolume.load());
        pgms->setAttribute (ds + "VolumeValue", st.midiVolume.load());
    }
    {
        juce::StringArray pads;
        for (auto& n : sampler.masterPadNote)
            pads.add (juce::String (n.load()));
        pgms->setAttribute ("masterPads", pads.joinIntoString (","));
    }
    {
        auto* mx = root->createNewChildElement ("MIXER");
        mx->setAttribute ("stereoSourceDrum", sampler.stereoMixSourceDrum.load());
        mx->setAttribute ("indivSourceDrum", sampler.indivFxSourceDrum.load());
        mx->setAttribute ("copyPgmMix", sampler.copyPgmMixToDrum.load());
        mx->setAttribute ("recordMix", sampler.recordMixChanges.load());
        mx->setAttribute ("masterLevel", sampler.masterLevelDb.load());
        mx->setAttribute ("fxDrum", sampler.fxDrum.load());
        for (int d = 0; d < Sampler::numDrums; ++d)
        {
            auto* de = mx->createNewChildElement ("DRUM");
            for (const auto f : NoteParams::mixFields())
            {
                juce::StringArray vals;
                for (const auto& np : sampler.drumMix[(size_t) d])
                    vals.add (juce::String ((np.*f).load()));
                for (const auto& [name, field] : noteFields)
                    if (field == f)
                        de->setAttribute (name, vals.joinIntoString (","));
            }
        }
    }
    for (int p = 0; p < sampler.getNumPrograms(); ++p)
    {
        auto& pg = sampler.getProgram (p);
        auto* pe = pgms->createNewChildElement ("PROGRAM");
        pe->setAttribute ("name", pg.name);
        pe->setAttribute ("pgmChange", pg.programChange);
        pe->setAttribute ("master", pg.masterAssign);
        juce::StringArray pads;
        for (auto& n : pg.padNote)
            pads.add (juce::String (n.load()));
        pe->setAttribute ("pads", pads.joinIntoString (","));
        for (int n = 0; n < numDrumNotes; ++n)
        {
            auto& np = pg.notes[(size_t) n];
            auto* ne = pe->createNewChildElement ("NOTE");
            ne->setAttribute ("note", firstDrumNote + n);
            for (const auto& [name, field] : noteFields)
                ne->setAttribute (name, (np.*field).load());
        }
        writeFx (*pe->createNewChildElement ("EFFECTS"), pg.fx);
    }

    {
        auto* sgs = root->createNewChildElement ("SONGS");
        sgs->setAttribute ("current", sq.currentSong);
        sgs->setAttribute ("defaultName", sq.defaultSongName);
        for (int i = 0; i < Sequencer::numSongs; ++i)
        {
            const auto& sg = sq.songs[(size_t) i];
            if (! sg.used)
                continue;
            auto* e = sgs->createNewChildElement ("SONG");
            e->setAttribute ("index", i);
            e->setAttribute ("name", sg.name);
            e->setAttribute ("loop", sg.loop);
            e->setAttribute ("firstLoopStep", sg.firstLoopStep);
            e->setAttribute ("lastLoopStep", sg.lastLoopStep);
            juce::StringArray steps;
            for (const auto& st : sg.steps)
                steps.add (juce::String (st.seq) + "," + juce::String (st.reps));
            e->addTextElement (steps.joinIntoString (";"));
        }
    }

    auto* sqs = root->createNewChildElement ("SEQUENCES");
    for (int i = 0; i < (int) seqs.size(); ++i)
    {
        const auto& s = seqs[(size_t) i];
        if (! s.used)
            continue;
        auto* se = sqs->createNewChildElement ("SEQUENCE");
        se->setAttribute ("index", i);
        se->setAttribute ("name", s.name);
        se->setAttribute ("tempo", s.tempo);
        se->setAttribute ("bars", s.bars);
        se->setAttribute ("loop", s.loop);
        se->setAttribute ("tsigNum", s.tsigNum);
        se->setAttribute ("tsigDen", s.tsigDen);
        if (! s.barTsig.empty())
        {
            juce::StringArray sigs;
            for (const auto& p : s.barTsig) sigs.add (juce::String (p.first) + "/" + juce::String (p.second));
            se->setAttribute ("barTsig", sigs.joinIntoString (";"));
        }
        se->setAttribute ("tempoChangeOn", s.tempoChangeOn);
        if (! s.tempoChanges.empty())
        {
            juce::StringArray tc;
            for (const auto& c : s.tempoChanges) tc.add (juce::String (c.tick) + "," + juce::String (c.ratio));
            se->setAttribute ("tempoChanges", tc.joinIntoString (";"));
        }
        for (int t = 0; t < (int) s.tracks.size(); ++t)
        {
            const auto& tr = s.tracks[(size_t) t];
            const Track blank;
            if (! tr.used && tr.events.empty() && tr.mixEvents.empty() && tr.midiEvents.empty() && tr.on == blank.on && tr.drum == blank.drum && tr.midiOut == blank.midiOut
                && tr.veloRatio == blank.veloRatio && tr.programChange == blank.programChange
                && tr.name == "Track-" + juce::String (t + 1).paddedLeft ('0', 2))
                continue;
            auto* te = se->createNewChildElement ("TRACK");
            te->setAttribute ("index", t);
            te->setAttribute ("name", tr.name);
            te->setAttribute ("used", tr.used);
            te->setAttribute ("on", tr.on);
            te->setAttribute ("drum", tr.drum);
            te->setAttribute ("midiOut", tr.midiOut);
            te->setAttribute ("velo", tr.veloRatio);
            te->setAttribute ("pgmChange", tr.programChange);
            juce::String ev;
            ev.preallocateBytes (tr.events.size() * 16);
            for (const auto& e : tr.events)
                {
                ev << juce::String (e.tick) << ',' << e.note << ',' << e.velocity << ',' << juce::jmax (1, e.duration);
                if (e.tune != 0 || e.varType != 0) ev << ',' << e.tune;
                if (e.varType != 0) ev << ',' << e.varType;
                ev << ';';
            }
            te->addTextElement (ev);
            if (! tr.mixEvents.empty())
            {
                juce::StringArray mx;
                for (const auto& e : tr.mixEvents)
                    mx.add (juce::String (e.tick) + "," + juce::String (e.note) + "," + juce::String (e.param) + "," + juce::String (e.value));
                te->setAttribute ("mix", mx.joinIntoString (";"));
            }
            if (! tr.midiEvents.empty())
            {
                juce::StringArray me;
                for (const auto& e : tr.midiEvents)
                    me.add (juce::String (e.tick) + "," + juce::String (e.type) + "," + juce::String (e.data1) + "," + juce::String (e.data2));
                te->setAttribute ("midi", me.joinIntoString (";"));
            }
        }
    }
    return root;
}

bool getBool (const juce::XmlElement& e, juce::StringRef name, bool def) { return e.getBoolAttribute (name, def); }
} // namespace

juce::int64 fingerprint (Sampler& sampler, Sequencer& sequencer)
{
    return toXml (sampler, sequencer, sequencer.sequences, true)->toString().hashCode64();
}

juce::MemoryBlock wavData (const Sample& s, int start, int numFrames)
{
    juce::MemoryBlock mb;
    std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::MemoryOutputStream> (mb, false);
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}
                                           .withSampleRate (s.sampleRate)
                                           .withNumChannels (s.data.getNumChannels())
                                           .withBitsPerSample (24));
    if (w == nullptr)
        return {};
    start = juce::jlimit (0, s.numFrames(), start);
    w->writeFromAudioSampleBuffer (s.data, start, juce::jlimit (0, s.numFrames() - start, numFrames));
    w.reset(); // flushes into mb
    return mb;
}

juce::Result save (const juce::File& file, Sampler& sampler, Sequencer& sequencer)
{
    std::unique_ptr<juce::XmlElement> xml;
    {
        // copy what the audio thread may be changing, then write without holding the lock
        auto seqs = std::make_unique<std::array<Sequence, 99>>();
        {
            const Lock sl (sequencer.lock);
            *seqs = sequencer.sequences;
            xml = toXml (sampler, sequencer, *seqs, false);
        }
    }

    juce::ZipFile::Builder zip;
    auto xmlText = xml->toString();
    zip.addEntry (std::make_unique<juce::MemoryInputStream> (xmlText.toRawUTF8(), xmlText.getNumBytesAsUTF8(), true), 9,
                  "project.xml", juce::Time::getCurrentTime());

    for (int i = 0; i < sampler.getNumSounds(); ++i)
    {
        auto s = sampler.getSound (i);
        if (s == nullptr)
            continue;
        const auto mb = wavData (*s, 0, s->numFrames());
        if (mb.isEmpty())
            return juce::Result::fail ("WAV: " + s->name);
        zip.addEntry (std::make_unique<juce::MemoryInputStream> (mb, true), 0, soundPath (i), juce::Time::getCurrentTime());
    }

    // write next to the target, then replace it (an old project is never half-overwritten)
    juce::TemporaryFile temp (file);
    {
        juce::FileOutputStream out (temp.getFile());
        if (! out.openedOk())
            return juce::Result::fail ("Ne mogu pisati u " + file.getFullPathName());
        if (! zip.writeToStream (out, nullptr))
            return juce::Result::fail (juce::String::fromUTF8 ("Greška pri pisanju projekta"));
        out.flush();
        if (out.getStatus().failed())
            return out.getStatus();
    }
    if (! temp.overwriteTargetFileWithTemporary())
        return juce::Result::fail ("Ne mogu zamijeniti " + file.getFullPathName());
    return juce::Result::ok();
}

void clear (Sampler& sampler, Sequencer& sequencer)
{
    {
        const Lock sl (sequencer.lock);
        sequencer.stop();
    }
    sampler.clearAll();
    const Lock sl (sequencer.lock);
    for (int i = 0; i < (int) sequencer.sequences.size(); ++i)
        sequencer.sequences[(size_t) i] = Sequencer::blankSequence (i);
    sequencer.soloTrack = -1;
    sequencer.nextSeq = -1;
    sequencer.nvNote = 37;
    sequencer.nvParam = 0;
    sequencer.nvLow = -120;
    sequencer.nvHigh = 120;
    sequencer.nvCtrl = -1;
    sequencer.nvAfter = false;
    sequencer.padToInternal = true;
    sequencer.currentSeq = 0;
    sequencer.currentTrack = 0;
    sequencer.defaultSongName = "Song";
    for (int i = 0; i < Sequencer::numSongs; ++i)
        sequencer.songs[(size_t) i] = Sequencer::blankSong (i);
    sequencer.currentSong = sequencer.songStep = sequencer.songRep = 0;
    sequencer.songMode = false;
    sequencer.locate (0);
}

juce::Result load (const juce::File& file, Sampler& sampler, Sequencer& sequencer, juce::AudioFormatManager& formats)
{
    juce::ZipFile zip (file);
    const auto* xmlEntry = zip.getEntry ("project.xml");
    if (xmlEntry == nullptr)
        return juce::Result::fail ("To nije RKS-2000XXL projekt: " + file.getFileName());

    std::unique_ptr<juce::InputStream> xs (zip.createStreamForEntry (*xmlEntry));
    auto xml = xs != nullptr ? juce::parseXML (xs->readEntireStreamAsString()) : nullptr;
    if (xml == nullptr || ! xml->hasTagName ("RKSPROJECT"))
        return juce::Result::fail (juce::String::fromUTF8 ("Oštećen projekt: ") + file.getFileName());

    // read everything first, so a broken file leaves the machine as it was
    std::vector<Sample> sounds;
    if (auto* snds = xml->getChildByName ("SOUNDS"))
        for (auto* e : snds->getChildWithTagNameIterator ("SOUND"))
        {
            Sample s;
            s.name = e->getStringAttribute ("name");
            if (const auto* ze = zip.getEntry (e->getStringAttribute ("file")))
            {
                std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (
                    std::unique_ptr<juce::InputStream> (zip.createStreamForEntry (*ze))));
                if (r != nullptr && r->lengthInSamples > 0)
                {
                    s.sampleRate = r->sampleRate;
                    s.data.setSize (r->numChannels > 1 ? 2 : 1, (int) r->lengthInSamples);
                    r->read (&s.data, 0, (int) r->lengthInSamples, 0, true, s.data.getNumChannels() > 1);
                }
            }
            if (s.data.getNumSamples() < 2)
                s.data.setSize (1, 2, false, true); // missing audio: keep the slot (programs point to it)
            const int n = s.numFrames();
            s.start = juce::jlimit (0, n - 1, e->getIntAttribute ("start", 0));
            s.end = juce::jlimit (s.start + 1, n, e->getIntAttribute ("end", n));
            s.loopTo = juce::jlimit (0, n - 1, e->getIntAttribute ("loopTo", 0));
            s.loop = getBool (*e, "loop", false);
            s.tune = e->getIntAttribute ("tune", 0);
            s.level = juce::jlimit (0, 200, e->getIntAttribute ("level", 100));
            s.beats = juce::jlimit (1, 32, e->getIntAttribute ("beats", 4));
            sounds.push_back (std::move (s));
        }

    auto seqs = std::make_unique<std::array<Sequence, 99>>();
    for (int i = 0; i < 99; ++i)
        (*seqs)[(size_t) i] = Sequencer::blankSequence (i);
    if (auto* sqs = xml->getChildByName ("SEQUENCES"))
        for (auto* se : sqs->getChildWithTagNameIterator ("SEQUENCE"))
        {
            const int i = se->getIntAttribute ("index", -1);
            if (! juce::isPositiveAndBelow (i, 99))
                continue;
            auto& s = (*seqs)[(size_t) i];
            s.used = true;
            s.name = se->getStringAttribute ("name", s.name);
            s.tempo = juce::jlimit (30.0, 300.0, se->getDoubleAttribute ("tempo", 120.0));
            s.bars = juce::jlimit (1, 999, se->getIntAttribute ("bars", 2));
            s.loop = getBool (*se, "loop", true);
            s.tsigNum = juce::jlimit (1, 32, se->getIntAttribute ("tsigNum", 4));
            s.tsigDen = juce::jlimit (1, 32, se->getIntAttribute ("tsigDen", 4));
            s.barTsig.clear();
            for (const auto& p : juce::StringArray::fromTokens (se->getStringAttribute ("barTsig"), ";", {}))
                if (p.containsChar ('/'))
                    s.barTsig.push_back ({ juce::jlimit (1, 32, p.upToFirstOccurrenceOf ("/", false, false).getIntValue()),
                                           juce::jlimit (1, 32, p.fromFirstOccurrenceOf ("/", false, false).getIntValue()) });
            s.tempoChangeOn = getBool (*se, "tempoChangeOn", true);
            s.tempoChanges.clear();
            for (const auto& c : juce::StringArray::fromTokens (se->getStringAttribute ("tempoChanges"), ";", {}))
                if (c.containsChar (','))
                    s.tempoChanges.push_back ({ juce::jmax<juce::int64> (0, c.upToFirstOccurrenceOf (",", false, false).getLargeIntValue()),
                                                juce::jlimit (1, 9999, c.fromFirstOccurrenceOf (",", false, false).getIntValue()) });
            s.sortTempoChanges();
            for (auto* te : se->getChildWithTagNameIterator ("TRACK"))
            {
                const int t = te->getIntAttribute ("index", -1);
                if (! juce::isPositiveAndBelow (t, 64))
                    continue;
                auto& tr = s.tracks[(size_t) t];
                tr.name = te->getStringAttribute ("name", tr.name);
                tr.used = getBool (*te, "used", false);
                tr.on = getBool (*te, "on", true);
                tr.drum = juce::jlimit (0, 3, te->getIntAttribute ("drum", 0));
                tr.midiOut = juce::jlimit (0, 32, te->getIntAttribute ("midiOut", 0));
                tr.veloRatio = juce::jlimit (1, 200, te->getIntAttribute ("velo", 100));
                tr.programChange = juce::jlimit (0, 128, te->getIntAttribute ("pgmChange", 0));
                tr.mixEvents.clear();
                for (const auto& mxs : juce::StringArray::fromTokens (te->getStringAttribute ("mix"), ";", {}))
                {
                    auto f = juce::StringArray::fromTokens (mxs, ",", {});
                    if (f.size() < 4)
                        continue;
                    MixEvent e;
                    e.tick = juce::jmax<juce::int64> (0, f[0].getLargeIntValue());
                    e.note = juce::jlimit (0, 127, f[1].getIntValue());
                    e.param = juce::jlimit (0, 1, f[2].getIntValue());
                    e.value = e.param == 0 ? juce::jlimit (0, 100, f[3].getIntValue()) : juce::jlimit (-50, 50, f[3].getIntValue());
                    tr.insertMix (e);
                }
                tr.midiEvents.clear();
                for (const auto& mes : juce::StringArray::fromTokens (te->getStringAttribute ("midi"), ";", {}))
                {
                    auto f = juce::StringArray::fromTokens (mes, ",", {});
                    if (f.size() < 4)
                        continue;
                    MidiEvent e;
                    e.tick = juce::jmax<juce::int64> (0, f[0].getLargeIntValue());
                    e.type = juce::jlimit (0, 4, f[1].getIntValue());
                    e.data1 = juce::jlimit (0, e.type == MidiEvent::pitchBend ? 16383 : 127, f[2].getIntValue());
                    e.data2 = juce::jlimit (0, 127, f[3].getIntValue());
                    tr.insertMidi (e);
                }
                for (const auto& ev : juce::StringArray::fromTokens (te->getAllSubText(), ";", {}))
                {
                    auto f = juce::StringArray::fromTokens (ev, ",", {});
                    if (f.size() < 4)
                        continue;
                    NoteEvent e;
                    e.tick = juce::jmax<juce::int64> (0, f[0].getLargeIntValue());
                    e.note = juce::jlimit (0, 127, f[1].getIntValue());
                    e.velocity = juce::jlimit (1, 127, f[2].getIntValue());
                    e.duration = juce::jmax (1, f[3].getIntValue());
                    e.varType = f.size() > 5 ? juce::jlimit (0, 3, f[5].getIntValue()) : 0;
                    e.tune = f.size() > 4 ? juce::jlimit (varMin (e.varType), varMax (e.varType), f[4].getIntValue()) : 0;
                    tr.events.push_back (e);
                }
                std::stable_sort (tr.events.begin(), tr.events.end(),
                                  [] (const NoteEvent& a, const NoteEvent& b) { return a.tick < b.tick; });
            }
        }

    // ---- replace the machine's memory
    clear (sampler, sequencer);
    for (auto& s : sounds)
        sampler.addSound (std::move (s));

    if (auto* pgms = xml->getChildByName ("PROGRAMS"))
    {
        int p = 0;
        for (auto* pe : pgms->getChildWithTagNameIterator ("PROGRAM"))
        {
            if (p >= Sampler::maxPrograms)
                break;
            auto& pg = sampler.getProgram (p);
            pg.reset (pe->getStringAttribute ("name", "NewPgm"), juce::jlimit (1, 128, pe->getIntAttribute ("pgmChange", p + 1)));
            pg.masterAssign = getBool (*pe, "master", false);
            auto pads = juce::StringArray::fromTokens (pe->getStringAttribute ("pads"), ",", {});
            for (int i = 0; i < juce::jmin (numPads, pads.size()); ++i)
                pg.padNote[(size_t) i] = juce::jlimit (firstDrumNote, firstDrumNote + numDrumNotes - 1, pads[i].getIntValue());
            for (auto* ne : pe->getChildWithTagNameIterator ("NOTE"))
                if (auto* np = pg.forNote (ne->getIntAttribute ("note")))
                    for (const auto& [name, field] : noteFields)
                        if (ne->hasAttribute (name))
                            (np->*field) = ne->getIntAttribute (name);
            if (auto* fe = pe->getChildByName ("EFFECTS"))
                readFx (*fe, pg.fx);
            ++p;
        }
        sampler.setNumPrograms (juce::jmax (1, p));
        for (int d = 0; d < Sampler::numDrums; ++d)
        {
            const auto ds = "drum" + juce::String (d + 1);
            auto& st = sampler.drumSettings[(size_t) d];
            sampler.drumProgram (d) = juce::jlimit (0, sampler.getNumPrograms() - 1, pgms->getIntAttribute (ds, 0));
            st.receiveProgramChange = getBool (*pgms, ds + "PgmChange", true);
            st.receiveVolume = getBool (*pgms, ds + "Volume", true);
            st.midiVolume = juce::jlimit (0, 127, pgms->getIntAttribute (ds + "VolumeValue", 127));
        }
        auto master = juce::StringArray::fromTokens (pgms->getStringAttribute ("masterPads"), ",", {});
        for (int i = 0; i < juce::jmin (numPads, master.size()); ++i)
            sampler.masterPadNote[(size_t) i] = juce::jlimit (firstDrumNote, firstDrumNote + numDrumNotes - 1, master[i].getIntValue());
    }
    if (auto* mx = xml->getChildByName ("MIXER"))
    {
        sampler.stereoMixSourceDrum = getBool (*mx, "stereoSourceDrum", false);
        sampler.indivFxSourceDrum = getBool (*mx, "indivSourceDrum", false);
        sampler.copyPgmMixToDrum = getBool (*mx, "copyPgmMix", true);
        sampler.recordMixChanges = getBool (*mx, "recordMix", false);
        sampler.masterLevelDb = juce::jlimit (Sampler::masterLevelOff, 6, mx->getIntAttribute ("masterLevel", 0));
        sampler.fxDrum = juce::jlimit (0, Sampler::numDrums - 1, mx->getIntAttribute ("fxDrum", 0));
        // the loaded drum mixers stay as saved (no copy from the programs)
        for (int dr = 0; dr < Sampler::numDrums; ++dr)
            sampler.markDrumMixCurrent (dr);
        int d = 0;
        for (auto* de : mx->getChildWithTagNameIterator ("DRUM"))
        {
            if (d >= Sampler::numDrums)
                break;
            for (const auto& [name, field] : noteFields)
                if (de->hasAttribute (name))
                {
                    auto vals = juce::StringArray::fromTokens (de->getStringAttribute (name), ",", {});
                    for (int i = 0; i < juce::jmin (numDrumNotes, vals.size()); ++i)
                        (sampler.drumMix[(size_t) d][(size_t) i].*field) = vals[i].getIntValue();
                }
            ++d;
        }
    }

    const Lock sl (sequencer.lock);
    sequencer.sequences = *seqs;
    if (auto* sgs = xml->getChildByName ("SONGS"))
    {
        sequencer.defaultSongName = sgs->getStringAttribute ("defaultName", "Song");
        for (int i = 0; i < Sequencer::numSongs; ++i)
            sequencer.songs[(size_t) i] = Sequencer::blankSong (i, sequencer.defaultSongName);
        sequencer.currentSong = juce::jlimit (0, Sequencer::numSongs - 1, sgs->getIntAttribute ("current", 0));
        for (auto* e : sgs->getChildWithTagNameIterator ("SONG"))
        {
            const int i = e->getIntAttribute ("index", -1);
            if (! juce::isPositiveAndBelow (i, Sequencer::numSongs))
                continue;
            auto& sg = sequencer.songs[(size_t) i];
            sg.used = true;
            sg.name = e->getStringAttribute ("name", sg.name);
            sg.loop = getBool (*e, "loop", false);
            for (const auto& st : juce::StringArray::fromTokens (e->getAllSubText(), ";", {}))
            {
                auto f = juce::StringArray::fromTokens (st, ",", {});
                if (f.size() >= 2 && (int) sg.steps.size() < Song::maxSteps)
                    sg.steps.push_back ({ juce::jlimit (0, 98, f[0].getIntValue()), juce::jlimit (1, 99, f[1].getIntValue()) });
            }
            const int last = juce::jmax (0, (int) sg.steps.size() - 1);
            sg.lastLoopStep = juce::jlimit (0, last, e->getIntAttribute ("lastLoopStep", 0));
            sg.firstLoopStep = juce::jlimit (0, sg.lastLoopStep, e->getIntAttribute ("firstLoopStep", 0));
        }
    }
    if (auto* set = xml->getChildByName ("SETTINGS"))
    {
        sequencer.currentSeq = juce::jlimit (0, 98, set->getIntAttribute ("currentSeq", 0));
        sequencer.currentTrack = juce::jlimit (0, 63, set->getIntAttribute ("currentTrack", 0));
        sequencer.timingIndex = juce::jlimit (0, Sequencer::timingNames.size() - 1, set->getIntAttribute ("timing", 3));
        sequencer.masterTempo = getBool (*set, "masterTempo", false);
        if (auto* mi = set->getChildByName ("MISC"))
        {
            auto& q = sequencer;
            q.autoPunch = getBool (*mi, "autoPunch", false);
            q.punchMode = juce::jlimit (0, 2, mi->getIntAttribute ("punchMode", 2));
            q.punchIn = juce::jmax<int64_t> (0, (int64_t) mi->getDoubleAttribute ("punchIn", 0));
            q.punchOut = juce::jmax<int64_t> (q.punchIn, (int64_t) mi->getDoubleAttribute ("punchOut", 1536));
            q.transposeAmount = juce::jlimit (-12, 12, mi->getIntAttribute ("transpose", 0));
            q.transposeTrack = juce::jlimit (-1, 63, mi->getIntAttribute ("transposeTrack", -1));
            q.transposeBarFrom = juce::jmax (0, mi->getIntAttribute ("transposeFrom", 0));
            q.transposeBarTo = juce::jmax (q.transposeBarFrom, mi->getIntAttribute ("transposeTo", 0));
            q.secondSeqOn = getBool (*mi, "secondSeqOn", false);
            q.secondSeq = juce::jlimit (0, 98, mi->getIntAttribute ("secondSeq", 1));
            q.tapAveraging = juce::jlimit (2, 4, mi->getIntAttribute ("tapAveraging", 2));
        }
        if (auto* ms = set->getChildByName ("MIDISYNC"))
        {
            auto& q = sequencer;
            q.syncInMode = juce::jlimit (0, 2, ms->getIntAttribute ("syncIn", 0));
            q.syncInPort = juce::jlimit (0, 1, ms->getIntAttribute ("syncInPort", 0));
            q.syncOutMode = juce::jlimit (0, 2, ms->getIntAttribute ("syncOut", 0));
            q.syncOutPorts = juce::jlimit (0, 2, ms->getIntAttribute ("syncOutPorts", 0));
            q.shiftEarlyMs = juce::jlimit (0, 20, ms->getIntAttribute ("shiftEarly", 0));
            q.frameRate = juce::jlimit (0, 3, ms->getIntAttribute ("frameRate", 1));
            q.receiveMmc = getBool (*ms, "receiveMmc", false);
            q.sendMmc = getBool (*ms, "sendMmc", false);
            q.receiveCh = juce::jlimit (-1, 15, ms->getIntAttribute ("receiveCh", -1));
            q.progChangeToSeq = getBool (*ms, "pgmToSeq", false);
            q.sustainToDuration = getBool (*ms, "sustain", true);
            q.midiFilter = getBool (*ms, "filter", false);
            for (auto& f : q.filterPass) f = true;
            for (const auto& b : juce::StringArray::fromTokens (ms->getStringAttribute ("blocked"), ",", {}))
                if (juce::isPositiveAndBelow (b.getIntValue(), (int) q.filterPass.size()) && b.isNotEmpty())
                    q.filterPass[(size_t) b.getIntValue()] = false;
            q.softThru = juce::jlimit (0, 4, ms->getIntAttribute ("softThru", 1));
            auto names = juce::StringArray::fromTokens (ms->getStringAttribute ("deviceNames"), "|", {});
            for (int i = 0; i < 32; ++i)
                q.deviceNames[(size_t) i] = i < names.size() ? names[i] : juce::String();
            auto sw = juce::StringArray::fromTokens (ms->getStringAttribute ("midiSw"), ",", {});
            for (int i = 0; i < juce::jmin (4, sw.size()); ++i)
            {
                q.midiSwCtrl[(size_t) i] = juce::jlimit (-1, 127, sw[i].upToFirstOccurrenceOf (":", false, false).getIntValue());
                q.midiSwFunction[(size_t) i] = juce::jlimit (0, Sequencer::midiSwFunctionNames.size() - 1, sw[i].fromFirstOccurrenceOf (":", false, false).getIntValue());
            }
        }
        sequencer.masterTempoValue = juce::jlimit (30.0, 300.0, set->getDoubleAttribute ("masterTempoValue", 120.0));
        sequencer.count = getBool (*set, "count", false);
        sequencer.countInMode = juce::jlimit (0, 2, set->getIntAttribute ("countInMode", getBool (*set, "countIn", true) ? 1 : 0));
        sequencer.clickInPlay = getBool (*set, "clickInPlay", true);
        sequencer.clickInRec = getBool (*set, "clickInRec", true);
        sequencer.clickRate = juce::jlimit (0, 7, set->getIntAttribute ("clickRate", 0));
        sequencer.waitForKey = getBool (*set, "waitForKey", false);
        sequencer.clickVolume = juce::jlimit (0, 100, set->getIntAttribute ("clickVolume", 100));
        sequencer.clickSource = juce::jlimit (0, 4, set->getIntAttribute ("clickSource", 0));
        sequencer.dumpReceive = getBool (*set, "dumpReceive", true);
        sequencer.clickAccentPad = juce::jlimit (0, 63, set->getIntAttribute ("clickAccentPad", 0));
        sequencer.clickNormalPad = juce::jlimit (0, 63, set->getIntAttribute ("clickNormalPad", 0));
        sequencer.clickAccentVelo = juce::jlimit (1, 127, set->getIntAttribute ("clickAccentVelo", 127));
        sequencer.clickNormalVelo = juce::jlimit (1, 127, set->getIntAttribute ("clickNormalVelo", 64));
        sequencer.swing = juce::jlimit (50, 75, set->getIntAttribute ("swing", 50));
        if (auto* u = set->getChildByName ("USERDEFAULTS"))
        {
            auto& d = sequencer.userDefaults;
            d.tempo = juce::jlimit (30.0, 300.0, u->getDoubleAttribute ("tempo", 120.0));
            d.tsigNum = juce::jlimit (1, 32, u->getIntAttribute ("tsigNum", 4));
            d.tsigDen = juce::jlimit (1, 32, u->getIntAttribute ("tsigDen", 4));
            d.loop = getBool (*u, "loop", true);
            d.bars = juce::jlimit (1, 999, u->getIntAttribute ("bars", 2));
            d.tracks[0].drum = juce::jlimit (0, 3, u->getIntAttribute ("drum", 0));
            d.tracks[0].midiOut = juce::jlimit (0, 32, u->getIntAttribute ("midiOut", 0));
            d.tracks[0].veloRatio = juce::jlimit (1, 200, u->getIntAttribute ("velo", 100));
            d.tracks[0].programChange = juce::jlimit (0, 128, u->getIntAttribute ("pgmChange", 0));
            sequencer.applyUserDefaults();
        }
        sequencer.shiftEarlier = getBool (*set, "shiftEarlier", true);
        sequencer.shiftAmount = juce::jlimit (0, 24, set->getIntAttribute ("shiftAmount", 0));
        if (auto* nv = set->getChildByName ("NOTEVARIATION"))
        {
            sequencer.nvNote = juce::jlimit (noteOff_, firstDrumNote + numDrumNotes - 1, nv->getIntAttribute ("note", 37));
            sequencer.nvParam = juce::jlimit (0, 3, nv->getIntAttribute ("param", 0));
            const int t = sequencer.nvParam;
            sequencer.nvLow = juce::jlimit (varMin (t), varMax (t), nv->getIntAttribute ("low", varMin (t)));
            sequencer.nvHigh = juce::jlimit (varMin (t), varMax (t), nv->getIntAttribute ("high", varMax (t)));
            sequencer.nvCtrl = juce::jlimit (-1, 127, nv->getIntAttribute ("ctrl", -1));
            sequencer.nvAfter = getBool (*nv, "after", false);
        }
        sequencer.padToInternal = getBool (*set, "padToInternal", true);
    }
    sequencer.locate (0);
    return juce::Result::ok();
}

} // namespace rks::project
