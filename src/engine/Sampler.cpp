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
        programs[(size_t) i]->reset ("NewPgm-" + juce::String::charToString ((juce::juce_wchar) ('A' + i)));
    numPrograms = 2;
    for (auto& d : drumPrograms)
        d = 0;
}

int Sampler::addProgram (const juce::String& name)
{
    const int i = numPrograms.load();
    if (i >= maxPrograms)
        return -1;
    programs[(size_t) i]->reset (name);
    numPrograms = i + 1;
    return i;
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

    auto* np = programs[(size_t) pgmIndex]->forNote (note);
    if (np == nullptr)
        return;

    SamplePtr sample = getSound (np->sampleIndex.load());
    if (sample == nullptr || sample->numFrames() < 2)
        return;

    Voice::StartInfo si;
    si.sample = std::move (sample);
    si.note = note;
    si.velocity = juce::jlimit (1, 127, velocity);
    si.tune = np->tune;
    si.attack = np->attack;
    si.decay = np->decay;
    si.decayMode = (DecayMode) np->decayMode.load();
    si.filterFreq = np->filterFreq;
    si.filterRes = np->filterRes;
    si.filterEnvAmount = np->filterEnvAmount;
    si.filterAttack = np->filterAttack;
    si.filterDecay = np->filterDecay;
    si.velToLevel = np->velToLevel;
    si.velToFilter = np->velToFilter;
    si.level = np->level;
    si.pan = np->pan;
    si.muteGroup = np->muteGroup;
    si.overlap = (VoiceOverlap) np->voiceOverlap.load();

    // mono overlap: cut the previous instance of this note; mute groups: cut the others
    for (auto& v : voices)
    {
        if (! v.isActive())
            continue;
        if (si.overlap == VoiceOverlap::mono && v.getNote() == note)
            v.quickRelease();
        else if (si.muteGroup != 0 && v.getMuteGroup() == si.muteGroup && v.getNote() != note)
            v.quickRelease();
    }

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
