#pragma once

#include "engine/Sampler.h"
#include "engine/Sequencer.h"
#include "os/Machine.h"
#include "ui/PanelComponent.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace rks
{

// Owns the audio/MIDI devices, the engine and the panel.
class MainComponent : public juce::AudioAppComponent
{
public:
    MainComponent();
    ~MainComponent() override;

    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;
    void releaseResources() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    float getAspectRatio() const { return panel.getAspectRatio(); }

    void showAudioSettings();

private:
    void showContextMenu (const juce::MouseEvent&);
    void loadSampleToPad (const juce::File&, int pad);
    void chooseSampleForPad (int pad);
    void enableAllMidiInputs();

    Sampler sampler;
    Sequencer sequencer;
    juce::MidiMessageCollector midiCollector;
    juce::AudioFormatManager formats;
    Machine machine { sampler, sequencer, midiCollector };
    PanelComponent panel { machine };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::MidiBuffer midiBlock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace rks
