#include "SamplePicker.h"
#include "engine/Sampler.h"

namespace rks
{

namespace
{
constexpr int browserFlags = juce::FileBrowserComponent::openMode
                           | juce::FileBrowserComponent::canSelectFiles
                           | juce::FileBrowserComponent::filenameBoxIsReadOnly;

juce::String describe (const juce::AudioFormatReader& r)
{
    const double secs = (double) r.lengthInSamples / juce::jmax (1.0, r.sampleRate);
    return juce::String (secs, 2) + " s,  " + juce::String (juce::roundToInt (r.sampleRate)) + " Hz,  "
         + juce::String ((int) r.bitsPerSample) + "-bit,  " + (r.numChannels > 1 ? "stereo" : "mono");
}
} // namespace

SamplePicker::SamplePicker (Sampler& s, juce::AudioFormatManager& f, const juce::File& startFolder,
                            std::function<void (const juce::File&)> chosen)
    : sampler (s), formats (f), onChosen (std::move (chosen)),
      browser (browserFlags, startFolder, &filter, nullptr)
{
    addAndMakeVisible (browser);
    browser.addListener (this);

    autoPlay.setButtonText (juce::String::fromUTF8 ("Preslušaj odmah pri odabiru"));
    autoPlay.setToggleState (true, juce::dontSendNotification);
    addAndMakeVisible (autoPlay);

    playButton.setButtonText (juce::String::fromUTF8 ("Preslušaj"));
    playButton.onClick = [this]
    {
        if (browser.getNumSelectedFiles() > 0)
            audition (browser.getSelectedFile (0));
    };
    addAndMakeVisible (playButton);

    loadButton.setButtonText (juce::String::fromUTF8 ("Učitaj na pad"));
    loadButton.onClick = [this] { choose(); };
    addAndMakeVisible (loadButton);

    cancelButton.setButtonText ("Odustani");
    cancelButton.onClick = [this] { close(); };
    addAndMakeVisible (cancelButton);

    info.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (info);

    playButton.setEnabled (false);
    loadButton.setEnabled (false);
    setSize (720, 520);
}

SamplePicker::~SamplePicker()
{
    browser.removeListener (this);
    sampler.stopPreview();
}

void SamplePicker::show (const juce::String& title, Sampler& sampler, juce::AudioFormatManager& formats,
                         const juce::File& startFolder, std::function<void (const juce::File&)> onChosen)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new SamplePicker (sampler, formats, startFolder, std::move (onChosen)));
    o.dialogTitle = title;
    o.dialogBackgroundColour = juce::Colour (0xff2b2d31);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    if (auto* w = o.launchAsync())
    {
        w->setResizeLimits (480, 360, 1600, 1200);
        w->centreAroundComponent (nullptr, w->getWidth(), w->getHeight());
    }
}

void SamplePicker::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff2b2d31));
}

void SamplePicker::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto bottom = r.removeFromBottom (30);
    r.removeFromBottom (6);
    auto row = r.removeFromBottom (24);
    r.removeFromBottom (6);
    browser.setBounds (r);

    autoPlay.setBounds (row.removeFromLeft (260));
    info.setBounds (row);

    cancelButton.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (8);
    loadButton.setBounds (bottom.removeFromRight (130));
    playButton.setBounds (bottom.removeFromLeft (110));
}

bool SamplePicker::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey && playButton.isEnabled())
    {
        playButton.triggerClick();
        return true;
    }
    if (k == juce::KeyPress::returnKey && loadButton.isEnabled())
    {
        choose();
        return true;
    }
    return false;
}

void SamplePicker::selectionChanged()
{
    const auto f = browser.getNumSelectedFiles() > 0 ? browser.getSelectedFile (0) : juce::File();
    const bool isFile = f.existsAsFile();
    playButton.setEnabled (isFile);
    loadButton.setEnabled (isFile);
    sampler.stopPreview();
    info.setText ({}, juce::dontSendNotification);
    if (! isFile)
        return;

    if (std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f)); reader != nullptr)
        info.setText (describe (*reader), juce::dontSendNotification);
    else
        info.setText (juce::String::fromUTF8 ("Ne mogu pročitati ovu datoteku"), juce::dontSendNotification);

    if (autoPlay.getToggleState())
        audition (f);
}

void SamplePicker::fileDoubleClicked (const juce::File& f)
{
    if (f.existsAsFile())
        choose();
}

void SamplePicker::audition (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return;
    // the first 20 seconds are enough to hear what it is (and quick to read)
    const int frames = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 20.0));
    auto s = std::make_shared<Sample>();
    s->name = f.getFileNameWithoutExtension().substring (0, 16);
    s->sampleRate = reader->sampleRate;
    s->data.setSize (reader->numChannels > 1 ? 2 : 1, frames);
    reader->read (&s->data, 0, frames, 0, true, s->data.getNumChannels() > 1);
    s->end = frames;
    sampler.preview (std::move (s));
}

void SamplePicker::choose()
{
    if (browser.getNumSelectedFiles() == 0)
        return;
    const auto f = browser.getSelectedFile (0);
    if (! f.existsAsFile())
        return;
    sampler.stopPreview();
    auto cb = onChosen;
    close();
    if (cb)
        cb (f);
}

void SamplePicker::close()
{
    sampler.stopPreview();
    if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
        dw->exitModalState (0);
}

} // namespace rks
