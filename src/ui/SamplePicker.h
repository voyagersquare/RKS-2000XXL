#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <functional>

namespace rks
{

class Sampler;

// "Choose a sound for pad A01": a file browser that auditions every sound file as it is
// selected (through the sampler's preview voice), so it is heard before it goes on the pad.
class SamplePicker : public juce::Component,
                     private juce::FileBrowserListener
{
public:
    SamplePicker (Sampler& sampler, juce::AudioFormatManager& formats, const juce::File& startFolder,
                  std::function<void (const juce::File&)> onChosen);
    ~SamplePicker() override;

    // opens the picker in its own window
    static void show (const juce::String& title, Sampler& sampler, juce::AudioFormatManager& formats,
                      const juce::File& startFolder, std::function<void (const juce::File&)> onChosen);

    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void selectionChanged() override;
    void fileClicked (const juce::File&, const juce::MouseEvent&) override {}
    void fileDoubleClicked (const juce::File&) override;
    void browserRootChanged (const juce::File&) override {}

    void audition (const juce::File& f);
    void choose();
    void close();

    Sampler& sampler;
    juce::AudioFormatManager& formats;
    std::function<void (const juce::File&)> onChosen;
    juce::WildcardFileFilter filter { "*.wav;*.aif;*.aiff;*.flac", "*", "Zvukovi" };
    juce::FileBrowserComponent browser;
    juce::ToggleButton autoPlay;
    juce::TextButton playButton, loadButton, cancelButton;
    juce::Label info;
};

} // namespace rks
