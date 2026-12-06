#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "engine/Sample.h"

namespace rks
{

class Sampler;

// File > Sound tools: offline processing of a sound in memory (beyond the hardware's TRIM tools):
// resample (any rate, quality, bits), bit reduction (lo-fi), wide time stretch, pitch shift and
// speed change. The result can be heard first, then kept as a new sound or in place of the original.
class SoundTools : public juce::Component
{
public:
    SoundTools (Sampler& sampler, std::function<void()> changed);
    ~SoundTools() override;

    static void show (Sampler& sampler, std::function<void()> changed, juce::Component* centreAround);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Param
    {
        juce::Label label;
        juce::Slider slider;
    };

    void toolChanged();
    void refreshSounds();
    SamplePtr source() const;
    std::optional<Sample> process();
    void audition();
    void keep (bool replace);

    Sampler& sampler;
    std::function<void()> onChanged;
    juce::Label soundLabel, toolLabel, nameLabel, qualityLabel, presetLabel, info;
    juce::ComboBox soundBox, toolBox, qualityBox, presetBox;
    Param rate, bits, crushBits, downsample, mix, ratio, semis, speedPct;
    juce::ToggleButton dither;
    juce::TextEditor nameEditor;
    juce::TextButton playButton, newButton, replaceButton, closeButton;
    std::vector<Param*> params;
};

} // namespace rks
