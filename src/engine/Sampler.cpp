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

void Sampler::prepare (double sampleRate, int)
{
    rate = sampleRate;
    for (auto& v : voices)
        v.prepare (sampleRate);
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
            startLayer (drum, note, velocity, *np, var);
            if (opt1 != nullptr) startLayer (drum, note, velocity, *opt1, var);
            if (opt2 != nullptr) startLayer (drum, note, velocity, *opt2, var);
            break;
        case SoundMode::velSw:
        case SoundMode::dcySw:
        {
            // the sound switches above the If over: values (velocity, or decay incl. note variation)
            const int v = mode == SoundMode::velSw ? velocity
                        : (var.type == (int) VarType::decay ? var.value : np->decay.load());
            NoteParams* use = np;
            if (opt1 != nullptr && v > np->optOver1) use = opt1;
            if (opt2 != nullptr && v > np->optOver2) use = opt2;
            startLayer (drum, note, velocity, *use, var);
            break;
        }
        case SoundMode::normal:
        default:
            startLayer (drum, note, velocity, *np, var);
            break;
    }
}

void Sampler::startLayer (int drum, int note, int velocity, NoteParams& np, Variation var)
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
    si.level = ds.receiveVolume ? np.level * ds.midiVolume / 127 : np.level.load();
    si.pan = np.pan;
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

void Sampler::process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi)
{
    const int n = out.getNumSamples();
    out.clear();
    if (out.getNumChannels() < 1)
        return;
    float* L = out.getWritePointer (0);
    float* R = out.getNumChannels() > 1 ? out.getWritePointer (1) : L;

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
            si.velocity = 127;
            si.tune = 0; // the voice adds the sound's own tune
            Voice* target = &voices[0];
            for (auto& v : voices)
                if (! v.isActive()) { target = &v; break; }
            target->start (si, ++voiceCounter);
        }
    }

    int pos = 0;
    auto renderTo = [&] (int until)
    {
        if (until > pos)
        {
            for (auto& v : voices)
                v.renderAdd (L + pos, R + pos, until - pos);
            pos = until;
        }
    };

    for (const auto meta : midi)
    {
        renderTo (juce::jlimit (0, n, meta.samplePosition));
        const auto m = meta.getMessage();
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
    renderTo (n);

    const float g = masterVolume.load();
    out.applyGain (0, 0, n, g);
    if (R != L)
        out.applyGain (1, 0, n, g);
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
