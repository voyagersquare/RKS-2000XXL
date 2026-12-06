#include "Sampler.h"

namespace rks
{

Sampler::Sampler()
{
    for (int i = 0; i < maxPrograms; ++i)
        programs.push_back (std::make_unique<Program>());
    clearAll();
}

void Sampler::clearAll()
{
    killAllPending = true;
    {
        const juce::SpinLock::ScopedLockType sl (soundLock);
        sounds.clear();
        previewSample = nullptr;
    }
    for (int i = 0; i < maxPrograms; ++i)
        programs[(size_t) i]->reset ("NewPgm-" + juce::String::charToString ((juce::juce_wchar) ('A' + i)), i + 1);
    numPrograms = 2;
    for (auto& d : drumPrograms)
        d = 0;
    for (int i = 0; i < numPads; ++i)
        masterPadNote[(size_t) i] = defaultPadNotes[(size_t) i];
    for (auto& d : drumSettings)
    {
        d.receiveProgramChange = true;
        d.receiveVolume = true;
        d.midiVolume = 127;
    }
    for (auto& d : drumMix)
        for (auto& n : d)
            n.reset();
    stereoMixSourceDrum = false;
    indivFxSourceDrum = false;
    copyPgmMixToDrum = true;
    recordMixChanges = false;
    masterLevelDb = 0;
    fxDrum = 0;
    for (auto& p : mixProgramSeen)
        p = -1;
}

NoteParams& Sampler::stereoMix (int drum, int note)
{
    drum = juce::jlimit (0, numDrums - 1, drum);
    const int i = juce::jlimit (0, numDrumNotes - 1, note - firstDrumNote);
    return stereoMixSourceDrum ? drumMix[(size_t) drum][(size_t) i] : getProgram (drumPrograms[(size_t) drum]).notes[(size_t) i];
}

NoteParams& Sampler::indivFxMix (int drum, int note)
{
    drum = juce::jlimit (0, numDrums - 1, drum);
    const int i = juce::jlimit (0, numDrumNotes - 1, note - firstDrumNote);
    return indivFxSourceDrum ? drumMix[(size_t) drum][(size_t) i] : getProgram (drumPrograms[(size_t) drum]).notes[(size_t) i];
}

void Sampler::copyProgramMixToDrum (int drum)
{
    auto& pg = getProgram (drumPrograms[(size_t) drum]);
    for (int i = 0; i < numDrumNotes; ++i)
        drumMix[(size_t) drum][(size_t) i].copyMixFrom (pg.notes[(size_t) i]);
}

int Sampler::addProgram (const juce::String& name)
{
    const int i = numPrograms.load();
    if (i >= maxPrograms)
        return -1;
    programs[(size_t) i]->reset (name, i + 1);
    numPrograms = i + 1;
    return i;
}

void Sampler::deleteProgram (int index)
{
    const int count = numPrograms.load();
    if (! juce::isPositiveAndBelow (index, count))
        return;
    if (count == 1)
    {
        programs[0]->reset ("NewPgm-A");
        return;
    }
    for (int i = index; i < count - 1; ++i)
        programs[(size_t) i]->copyFrom (*programs[(size_t) i + 1]);
    numPrograms = count - 1;
    for (auto& d : drumPrograms)
    {
        if (d > index) d = d - 1;
        else if (d == index) d = juce::jmin (index, count - 2);
    }
}

void Sampler::deleteAllPrograms()
{
    killAllPending = true;
    for (int i = 0; i < maxPrograms; ++i)
        programs[(size_t) i]->reset ("NewPgm-" + juce::String::charToString ((juce::juce_wchar) ('A' + i)), i + 1);
    numPrograms = 1;
    for (auto& d : drumPrograms)
        d = 0;
}

void Sampler::copyProgram (int from, int to)
{
    if (from == to || ! juce::isPositiveAndBelow (from, maxPrograms) || ! juce::isPositiveAndBelow (to, maxPrograms))
        return;
    programs[(size_t) to]->copyFrom (*programs[(size_t) from]);
    if (to >= numPrograms.load())
        numPrograms = to + 1;
}

void Sampler::setPadNote (int program, int pad, int note)
{
    auto& pg = getProgram (program);
    pad = juce::jlimit (0, numPads - 1, pad);
    pg.padNote[(size_t) pad] = note;
    if (pg.masterAssign)
    {
        masterPadNote[(size_t) pad] = note;
        for (auto& p : programs)
            if (p->masterAssign)
                p->padNote[(size_t) pad] = note;
    }
}

void Sampler::setMasterAssign (int program, bool master)
{
    auto& pg = getProgram (program);
    pg.masterAssign = master;
    if (master)
        for (int i = 0; i < numPads; ++i)
            pg.padNote[(size_t) i] = masterPadNote[(size_t) i].load();
}

void Sampler::initPadAssign (int program, bool master)
{
    if (master)
    {
        for (int i = 0; i < numPads; ++i)
            masterPadNote[(size_t) i] = defaultPadNotes[(size_t) i];
        for (auto& p : programs)
            if (p->masterAssign)
                for (int i = 0; i < numPads; ++i)
                    p->padNote[(size_t) i] = defaultPadNotes[(size_t) i];
    }
    else
        for (int i = 0; i < numPads; ++i)
            getProgram (program).padNote[(size_t) i] = defaultPadNotes[(size_t) i];
}

bool Sampler::isSoundUsed (int index) const
{
    for (int p = 0; p < numPrograms.load(); ++p)
        for (const auto& np : programs[(size_t) p]->notes)
            if (np.sampleIndex == index)
                return true;
    return false;
}

int Sampler::countUnusedSounds() const
{
    int n = 0;
    for (int i = 0; i < getNumSounds(); ++i)
        if (! isSoundUsed (i))
            ++n;
    return n;
}

int Sampler::purgeUnusedSounds()
{
    const int count = getNumSounds();
    std::vector<int> newIndex ((size_t) count, -1);
    std::vector<SamplePtr> kept;
    {
        const juce::SpinLock::ScopedLockType sl (soundLock);
        for (int i = 0; i < count; ++i)
            if (isSoundUsed (i))
            {
                newIndex[(size_t) i] = (int) kept.size();
                kept.push_back (sounds[(size_t) i]);
            }
        sounds = kept; // playing voices keep their own reference to the sound data
        for (auto& p : programs)
            for (auto& np : p->notes)
                if (juce::isPositiveAndBelow (np.sampleIndex.load(), count))
                    np.sampleIndex = newIndex[(size_t) np.sampleIndex.load()];
    }
    return count - (int) kept.size();
}

void Sampler::preview (SamplePtr s)
{
    {
        const juce::SpinLock::ScopedLockType sl (soundLock);
        previewSample = std::move (s);
    }
    previewPending = true;
}

void Sampler::prepare (double sampleRate, int maxBlockSize)
{
    rate = sampleRate;
    for (auto& v : voices)
        v.prepare (sampleRate);
    chunkSize = juce::jlimit (64, 2048, juce::jmax (512, maxBlockSize));
    tmpL.assign ((size_t) chunkSize, 0.0f);
    tmpR.assign ((size_t) chunkSize, 0.0f);
    dummyR.assign ((size_t) chunkSize, 0.0f);
    for (size_t i = 0; i < sendBuf.size(); ++i)
    {
        sendBuf[i].assign ((size_t) chunkSize, 0.0f);
        sendPtr[i] = sendBuf[i].data();
    }
    effects.prepare (sampleRate, chunkSize);
}

int Sampler::addSound (Sample s)
{
    if (s.end <= 0 || s.end > s.numFrames())
        s.end = s.numFrames();
    auto ptr = std::make_shared<const Sample> (std::move (s));
    const juce::SpinLock::ScopedLockType sl (soundLock);
    if ((int) sounds.size() >= maxSounds)
        return -1;
    sounds.push_back (std::move (ptr));
    return (int) sounds.size() - 1;
}

SamplePtr Sampler::getSound (int index) const
{
    const juce::SpinLock::ScopedLockType sl (soundLock);
    return juce::isPositiveAndBelow (index, (int) sounds.size()) ? sounds[(size_t) index] : nullptr;
}

void Sampler::setSound (int index, SamplePtr s)
{
    const juce::SpinLock::ScopedLockType sl (soundLock);
    if (juce::isPositiveAndBelow (index, (int) sounds.size()) && s != nullptr)
        sounds[(size_t) index] = std::move (s);
}

void Sampler::editSound (int index, const std::function<void (Sample&)>& edit)
{
    auto cur = getSound (index);
    if (cur == nullptr)
        return;
    auto n = withNewSettings (cur);
    edit (*n);
    n->end = juce::jlimit (1, n->numFrames(), n->end > 0 ? n->end : n->numFrames());
    n->start = juce::jlimit (0, n->end - 1, n->start);
    n->loopTo = juce::jlimit (0, n->end - 1, n->loopTo);
    setSound (index, std::move (n));
}

void Sampler::deleteSound (int index)
{
    {
        const juce::SpinLock::ScopedLockType sl (soundLock);
        if (! juce::isPositiveAndBelow (index, (int) sounds.size()))
            return;
        sounds.erase (sounds.begin() + index);
    }
    for (auto& p : programs)
        for (auto& np : p->notes)
        {
            const int i = np.sampleIndex.load();
            if (i == index) np.sampleIndex = -1;
            else if (i > index) np.sampleIndex = i - 1;
        }
}

void Sampler::deleteAllSounds()
{
    {
        const juce::SpinLock::ScopedLockType sl (soundLock);
        sounds.clear();
    }
    for (auto& p : programs)
        for (auto& np : p->notes)
            np.sampleIndex = -1;
}

int Sampler::getNumSounds() const
{
    const juce::SpinLock::ScopedLockType sl (soundLock);
    return (int) sounds.size();
}

void Sampler::noteOn (int drum, int note, int velocity)
{
    if (juce::isPositiveAndBelow (drum, numDrums) && juce::isPositiveAndBelow (note, 128))
        noteHits[(size_t) drum][(size_t) note].fetch_add (1, std::memory_order_relaxed);
    const int pgmIndex = drumPrograms[(size_t) drum].load();
    if (! juce::isPositiveAndBelow (pgmIndex, (int) programs.size()))
        return;
    auto& pgm = *programs[(size_t) pgmIndex];
    auto* np = pgm.forNote (note);
    const auto var = pendingVar[(size_t) drum];
    pendingVar[(size_t) drum] = {};
    velocity = juce::jlimit (1, 127, velocity);
    lastVelocity = velocity;

    // Mute assign: voices of this drum that this note stops
    for (auto& v : voices)
        if (v.isActive() && v.getDrum() == drum && v.isMutedBy (note))
            v.quickRelease();
    if (np == nullptr)
        return;

    // mono overlap: cut the previous instance of this note; mute groups: cut the others
    const auto overlap = (VoiceOverlap) np->voiceOverlap.load();
    const int group = np->muteGroup.load();
    for (auto& v : voices)
    {
        if (! v.isActive() || v.getDrum() != drum)
            continue;
        if (overlap == VoiceOverlap::mono && v.getNote() == note)
            v.quickRelease();
        else if (group != 0 && v.getMuteGroup() == group && v.getNote() != note)
            v.quickRelease();
    }

    // Mode: which sounds the note plays
    const auto mode = (SoundMode) np->soundMode.load();
    auto* opt1 = pgm.forNote (np->optNote1);
    auto* opt2 = pgm.forNote (np->optNote2);
    switch (mode)
    {
        case SoundMode::simult:
            startLayer (drum, note, note, velocity, *np, var);
            if (opt1 != nullptr) startLayer (drum, note, np->optNote1, velocity, *opt1, var);
            if (opt2 != nullptr) startLayer (drum, note, np->optNote2, velocity, *opt2, var);
            break;
        case SoundMode::velSw:
        case SoundMode::dcySw:
        {
            // the sound switches above the If over: values (velocity, or decay incl. note variation)
            const int v = mode == SoundMode::velSw ? velocity
                        : (var.type == (int) VarType::decay ? var.value : np->decay.load());
            NoteParams* use = np;
            int useNote = note;
            if (opt1 != nullptr && v > np->optOver1) { use = opt1; useNote = np->optNote1; }
            if (opt2 != nullptr && v > np->optOver2) { use = opt2; useNote = np->optNote2; }
            startLayer (drum, note, useNote, velocity, *use, var);
            break;
        }
        case SoundMode::normal:
        default:
            startLayer (drum, note, note, velocity, *np, var);
            break;
    }
}

void Sampler::startLayer (int drum, int note, int layerNote, int velocity, NoteParams& np, Variation var)
{
    SamplePtr sample = getSound (np.sampleIndex.load());
    if (sample == nullptr || sample->numFrames() < 2)
        return;

    const float vel01 = velocity / 127.0f;
    Voice::StartInfo si;
    si.note = note;
    si.drum = drum;
    si.velocity = velocity;
    si.tune = np.tune + (int) std::lround (np.veloPitch * vel01);
    si.attack = np.attack;
    si.decay = np.decay;
    si.decayMode = (DecayMode) np.decayMode.load();
    si.filterFreq = np.filterFreq;
    si.filterRes = np.filterRes;
    si.filterEnvAmount = np.filterEnvAmount;
    si.filterAttack = np.filterAttack;
    si.filterDecay = np.filterDecay;
    si.velToLevel = np.velToLevel;
    si.velToFilter = np.velToFilter;
    const auto& ds = drumSettings[(size_t) drum];
    si.level = ds.receiveVolume ? 100 * ds.midiVolume / 127 : 100;
    si.mixNote = layerNote;
    si.muteGroup = np.muteGroup;
    si.muteNote1 = np.muteNote1;
    si.muteNote2 = np.muteNote2;
    si.overlap = (VoiceOverlap) np.voiceOverlap.load();

    // note variation: tuning and filter are offsets, attack and decay replace the program value
    switch ((VarType) var.type)
    {
        case VarType::tuning: si.tune += var.value; break;
        case VarType::decay:  si.decay = juce::jlimit (0, 100, var.value); break;
        case VarType::attack: si.attack = juce::jlimit (0, 100, var.value); break;
        case VarType::filter: si.filterFreq = juce::jlimit (0, 100, si.filterFreq + var.value); break;
    }
    // Velo >> attack: harder hits attack faster; Velo >> start: softer hits start later
    si.attack = (int) std::lround (si.attack * (1.0f - np.veloAttack / 100.0f * vel01));
    const int len = juce::jmax (0, (sample->end > 0 ? sample->end : sample->numFrames()) - sample->start);
    si.startOffset = (int) ((1.0f - vel01) * np.veloStart / 100.0f * juce::jmin (len / 2, (int) (sample->sampleRate * 0.1)));
    si.sample = std::move (sample);

    // free voice, otherwise steal the oldest one
    Voice* target = nullptr;
    for (auto& v : voices)
        if (! v.isActive()) { target = &v; break; }
    if (target == nullptr)
    {
        target = &voices[0];
        for (auto& v : voices)
            if (v.getOrder() < target->getOrder())
                target = &v;
    }
    target->start (si, ++voiceCounter);
}

void Sampler::noteOff (int, int note)
{
    for (auto& v : voices)
        if (v.isActive() && v.getNote() == note)
            v.noteOff();
}

void Sampler::handleMidi (const juce::MidiMessage& m)
{
    const int drum = juce::jlimit (0, numDrums - 1, m.getChannel() - 1);
    if (m.isNoteOn())
        noteOn (drum, m.getNoteNumber(), m.getVelocity());
    else if (m.isNoteOff())
        noteOff (drum, m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        for (auto& v : voices)
            v.quickRelease();
    else if (m.isController())
    {
        const int cc = m.getControllerNumber(), val = m.getControllerValue();
        lastCC[(size_t) (cc & 127)] = val;
        if (cc == varCcHigh)
            pendingVarHigh[(size_t) drum] = val;
        else if (cc == varCcLow)
            pendingVar[(size_t) drum] = decodeVariation (pendingVarHigh[(size_t) drum], val);
        else if (cc == 7 && drumSettings[(size_t) drum].receiveVolume)
            drumSettings[(size_t) drum].midiVolume = val;
    }
    else if (m.isProgramChange() && drumSettings[(size_t) drum].receiveProgramChange)
    {
        // the program whose MIDI program change number matches
        const int pc = m.getProgramChangeNumber() + 1;
        for (int p = 0; p < numPrograms.load(); ++p)
            if (programs[(size_t) p]->programChange == pc)
            {
                drumPrograms[(size_t) drum] = p;
                break;
            }
    }
}

void Sampler::renderVoices (float* const* outs, int numOuts, int from, int to)
{
    const int len = to - from;
    if (len <= 0)
        return;
    float* L = outs[0] + from;
    float* R = (numOuts > 1 ? outs[1] : dummyR.data()) + from;
    const auto& fxPgm = *programs[(size_t) juce::jlimit (0, maxPrograms - 1, drumPrograms[(size_t) juce::jlimit (0, numDrums - 1, fxDrum.load())].load())];
    constexpr float halfPi = juce::MathConstants<float>::halfPi;

    for (auto& v : voices)
    {
        if (! v.isActive())
            continue;
        std::fill (tmpL.begin(), tmpL.begin() + len, 0.0f);
        std::fill (tmpR.begin(), tmpR.begin() + len, 0.0f);
        v.renderAdd (tmpL.data(), tmpR.data(), len, vintage.load());
        const float* l = tmpL.data();
        const float* r = tmpR.data();

        if (v.getNote() == previewNote)
        {
            for (int i = 0; i < len; ++i) { L[i] += l[i]; R[i] += r[i]; }
            continue;
        }
        const int drum = v.getDrum();
        const auto& sm = stereoMix (drum, v.getMixNote());
        const auto& im = indivFxMix (drum, v.getMixNote());

        // STEREO: level and equal-power pan
        const float lvl = sm.level.load (std::memory_order_relaxed) / 100.0f;
        const float p = (sm.pan.load (std::memory_order_relaxed) + 50) / 100.0f;
        const float panL = std::cos (p * halfPi), panR = std::sin (p * halfPi);
        const int fxPath = im.fxPath.load (std::memory_order_relaxed);
        bool direct = true;
        if (fxPath > 0)
        {
            const auto& fs = fxPgm.fx[(size_t) (fxPath - 1)];
            direct = fs.get (fxMixOn) == 0 || fs.get (fxDirect) != 0;
        }
        if (direct && lvl > 0.0f)
        {
            const float gl = lvl * panL, gr = lvl * panR;
            for (int i = 0; i < len; ++i) { L[i] += l[i] * gl; R[i] += r[i] * gr; }
        }

        // INDIV: mono outputs 1..8 or pairs 1/2 .. 7/8 (device channels 3..10)
        const int indiv = im.indivOut.load (std::memory_order_relaxed);
        if (indiv > 0)
        {
            const bool follow = im.followStereo.load (std::memory_order_relaxed) != 0;
            const float il = follow ? lvl : im.indivLevel.load (std::memory_order_relaxed) / 100.0f;
            if (indiv <= 8)
            {
                const int ch = 1 + indiv;
                if (ch < numOuts && il > 0.0f)
                {
                    float* d = outs[ch] + from;
                    const float g = il * 0.7071f;
                    for (int i = 0; i < len; ++i) d[i] += (l[i] + r[i]) * g;
                }
            }
            else
            {
                const int ch = 2 * (indiv - 8);
                if (ch + 1 < numOuts && il > 0.0f)
                {
                    float* dl = outs[ch] + from;
                    float* dr = outs[ch + 1] + from;
                    const float gl = follow ? il * panL : il, gr = follow ? il * panR : il;
                    for (int i = 0; i < len; ++i) { dl[i] += l[i] * gl; dr[i] += r[i] * gr; }
                }
            }
        }

        // FX send (after the stereo pan, independent of the stereo level)
        if (fxPath > 0)
        {
            const float fl = im.fxLevel.load (std::memory_order_relaxed) / 100.0f * 1.4142f;
            if (fl > 0.0f)
            {
                float* sl = sendPtr[(size_t) (2 * (fxPath - 1))] + from;
                float* sr = sendPtr[(size_t) (2 * (fxPath - 1) + 1)] + from;
                const float gl = fl * panL, gr = fl * panR;
                for (int i = 0; i < len; ++i) { sl[i] += l[i] * gl; sr[i] += r[i] * gr; }
            }
        }
    }
}

void Sampler::process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi)
{
    const int n = out.getNumSamples();
    out.clear();
    const int numOuts = juce::jmin (out.getNumChannels(), maxOutputs);
    if (numOuts < 1 || chunkSize <= 0)
        return;

    if (killAllPending.exchange (false))
        for (auto& v : voices)
            v.quickRelease();
    if (stopPreviewPending.exchange (false))
        for (auto& v : voices)
            if (v.isActive() && v.getNote() == previewNote)
                v.quickRelease();
    if (previewPending.exchange (false))
    {
        Voice::StartInfo si;
        {
            const juce::SpinLock::ScopedLockType sl (soundLock);
            si.sample = previewSample;
        }
        if (si.sample != nullptr && si.sample->numFrames() >= 2)
        {
            for (auto& v : voices)
                if (v.isActive() && v.getNote() == previewNote)
                    v.quickRelease();
            si.note = previewNote;
            si.mixNote = previewNote;
            si.velocity = 127;
            si.tune = 0; // the voice adds the sound's own tune
            Voice* target = &voices[0];
            for (auto& v : voices)
                if (! v.isActive()) { target = &v; break; }
            target->start (si, ++voiceCounter);
        }
    }

    // Copy pgm mix to drum: a drum that got another program takes over the program's mixer
    for (int d = 0; d < numDrums; ++d)
    {
        const int p = drumPrograms[(size_t) d].load();
        if (mixProgramSeen[(size_t) d].exchange (p) != p && copyPgmMixToDrum)
            copyProgramMixToDrum (d);
    }

    std::array<float*, maxOutputs> outs {};
    auto it = midi.cbegin();
    for (int start = 0; start < n; start += chunkSize)
    {
        const int len = juce::jmin (chunkSize, n - start);
        for (int c = 0; c < numOuts; ++c)
            outs[(size_t) c] = out.getWritePointer (c) + start;
        for (auto& sb : sendBuf)
            std::fill (sb.begin(), sb.begin() + len, 0.0f);

        int pos = 0;
        for (; it != midi.cend(); ++it)
        {
            const auto meta = *it;
            if (meta.samplePosition - start >= len)
                break;
            const int at = juce::jlimit (0, len, meta.samplePosition - start);
            renderVoices (outs.data(), numOuts, pos, at);
            pos = juce::jmax (pos, at);
            handleMidi (meta.getMessage());
            // program changes take the drum mixer along right away
            for (int d = 0; d < numDrums; ++d)
            {
                const int p = drumPrograms[(size_t) d].load();
                if (mixProgramSeen[(size_t) d].exchange (p) != p && copyPgmMixToDrum)
                    copyProgramMixToDrum (d);
            }
        }
        renderVoices (outs.data(), numOuts, pos, len);

        // effects of the FX drum's program
        const auto& fxPgm = *programs[(size_t) juce::jlimit (0, maxPrograms - 1, drumPrograms[(size_t) juce::jlimit (0, numDrums - 1, fxDrum.load())].load())];
        if (numOuts > 1)
            effects.process (fxPgm.fx, sendPtr.data(), outs.data(), numOuts, len, lastCC.data());
        else
        {
            float* mono[2] = { outs[0], dummyR.data() };
            effects.process (fxPgm.fx, sendPtr.data(), mono, 2, len, lastCC.data());
        }
    }

    // Master level on every output, MAIN VOLUME on the stereo outputs
    const int db = masterLevelDb.load();
    const float master = db <= masterLevelOff ? 0.0f : juce::Decibels::decibelsToGain ((float) db);
    const float g = masterVolume.load();
    for (int c = 0; c < numOuts; ++c)
        out.applyGain (c, 0, n, c < 2 ? master * g : master);
    if (vintage.load())
        for (int c = 0; c < numOuts; ++c)
        {
            auto* d = out.getWritePointer (c);
            for (int i = 0; i < n; ++i)
                d[i] = std::floor (juce::jlimit (-1.0f, 32767.0f / 32768.0f, d[i]) * 32768.0f) / 32768.0f;
        }
}

std::optional<Sample> Sampler::loadFile (const juce::File& f, juce::AudioFormatManager& fm)
{
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return std::nullopt;

    const int frames = (int) juce::jmin<juce::int64> (reader->lengthInSamples, 44100 * 60 * 6); // up to ~6 min
    Sample s;
    s.name = f.getFileNameWithoutExtension().substring (0, 16);
    s.sampleRate = reader->sampleRate;
    s.data.setSize (reader->numChannels > 1 ? 2 : 1, frames);
    reader->read (&s.data, 0, frames, 0, true, s.data.getNumChannels() > 1);
    s.end = frames;
    return s;
}

} // namespace rks
