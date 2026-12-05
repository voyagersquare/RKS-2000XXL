#include "MainComponent.h"
#include "engine/DefaultKit.h"

namespace rks
{

static juce::File settingsFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("RKS-2000XXL").getChildFile ("audio-settings.xml");
}

MainComponent::MainComponent()
{
    formats.registerBasicFormats();
    loadDefaultKit (sampler);

    addAndMakeVisible (panel);
    panel.onContextMenu = [this] (const juce::MouseEvent& e) { showContextMenu (e); };
    panel.onLoadSampleToPad = [this] (const juce::File& f, int pad) { loadSampleToPad (f, pad); };
    machine.onStateChanged = [this] { panel.repaint(); };

    // audio: stereo out (sampling inputs come with the SAMPLE mode)
    std::unique_ptr<juce::XmlElement> saved;
    if (settingsFile().existsAsFile())
        saved = juce::XmlDocument::parse (settingsFile());
    setAudioChannels (0, 2, saved.get());
    enableAllMidiInputs();

    setSize (1200, (int) (1200 / getAspectRatio()));
}

MainComponent::~MainComponent()
{
    if (auto xml = deviceManager.createStateXml())
    {
        settingsFile().getParentDirectory().createDirectory();
        xml->writeTo (settingsFile());
    }
    for (const auto& d : juce::MidiInput::getAvailableDevices())
        deviceManager.removeMidiInputDeviceCallback (d.identifier, &midiCollector);
    shutdownAudio();
}

void MainComponent::enableAllMidiInputs()
{
    // every connected MIDI keyboard / pad controller plays the sampler (channel 1 = DRUM1)
    for (const auto& d : juce::MidiInput::getAvailableDevices())
    {
        deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
        deviceManager.addMidiInputDeviceCallback (d.identifier, &midiCollector);
    }
}

void MainComponent::prepareToPlay (int samplesPerBlockExpected, double sampleRate)
{
    sampler.prepare (sampleRate, samplesPerBlockExpected);
    sequencer.prepare (sampleRate, samplesPerBlockExpected);
    midiCollector.reset (sampleRate);
    midiBlock.ensureSize (4096);
}

void MainComponent::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    juce::AudioBuffer<float> buf (info.buffer->getArrayOfWritePointers(), info.buffer->getNumChannels(),
                                  info.startSample, info.numSamples);
    midiBlock.clear();
    midiCollector.removeNextBlockOfMessages (midiBlock, info.numSamples);
    sequencer.process (midiBlock, info.numSamples);   // live notes + recording + playback
    sampler.process (buf, midiBlock);
    sequencer.addClick (buf);
}

void MainComponent::releaseResources() {}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff121314));
}

void MainComponent::resized()
{
    // keep the panel's proportions (no stretching when maximised / full screen): letterbox it
    const auto area = getLocalBounds().toFloat();
    const float aspect = panel.getAspectRatio();
    float w = area.getWidth(), h = w / aspect;
    if (h > area.getHeight())
    {
        h = area.getHeight();
        w = h * aspect;
    }
    panel.setBounds (juce::Rectangle<float> (w, h).withCentre (area.getCentre()).toNearestInt());
}

void MainComponent::showAudioSettings()
{
    auto* selector = new juce::AudioDeviceSelectorComponent (deviceManager, 0, 2, 0, 2, true, false, true, false);
    selector->setSize (560, 460);

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (selector);
    o.dialogTitle = "Audio / MIDI postavke";
    o.dialogBackgroundColour = juce::Colour (0xff2a2b2e);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

void MainComponent::loadSampleToPad (const juce::File& f, int pad)
{
    auto s = Sampler::loadFile (f, formats);
    if (! s.has_value())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RKS-2000XXL",
                                                "Ne mogu ucitati datoteku:\n" + f.getFullPathName());
        return;
    }
    const int idx = sampler.addSound (std::move (*s));
    if (idx < 0)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RKS-2000XXL",
                                                "Memorija za zvukove je puna (256 zvukova).");
        return;
    }
    auto& pgm = sampler.getProgram (sampler.drumProgram (0));
    const int note = pgm.padNote[(size_t) (machine.padBank * 16 + pad)];
    if (auto* np = pgm.forNote (note))
        np->sampleIndex = idx;
    machine.requestRedraw();
}

void MainComponent::chooseSampleForPad (int pad)
{
    chooser = std::make_unique<juce::FileChooser> ("Odaberi zvuk za PAD " + juce::String (pad + 1),
                                                   juce::File(), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, pad] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f.existsAsFile())
                                  loadSampleToPad (f, pad);
                          });
}

void MainComponent::showContextMenu (const juce::MouseEvent&)
{
    juce::PopupMenu padMenu;
    const char bank = (char) ('A' + machine.padBank);
    for (int i = 0; i < 16; ++i)
        padMenu.addItem (100 + i, "PAD " + juce::String (i + 1) + "  (" + juce::String::charToString (bank)
                                     + juce::String (i + 1).paddedLeft ('0', 2) + ")");

    juce::PopupMenu m;
    m.addItem (1, "Audio / MIDI postavke...");
    m.addSubMenu ("Ucitaj zvuk (WAV/AIFF) na pad", padMenu);
    m.addSeparator();
    m.addItem (2, "Tipkovnica: padovi 1234/QWER/ASDF/ZXCV, strelice = CURSOR, Shift = SHIFT", false, false);
    m.addItem (3, "Space = PLAY/STOP, Esc = MAIN SCREEN, Tab = OPEN WINDOW, +/- = DATA", false, false);

    m.showMenuAsync (juce::PopupMenu::Options(), [this] (int r)
    {
        if (r == 1) showAudioSettings();
        else if (r >= 100) chooseSampleForPad (r - 100);
    });
}

} // namespace rks
