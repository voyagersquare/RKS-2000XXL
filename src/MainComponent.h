#pragma once

#include "engine/Recorder.h"
#include "engine/Sampler.h"
#include "engine/Sequencer.h"
#include "os/Machine.h"
#include "ui/PanelComponent.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace rks
{

// Owns the audio/MIDI devices, the engine, the panel, the File menu and the project.
class MainComponent : public juce::Component,
                      public juce::MenuBarModel,
                      private juce::AudioIODeviceCallback
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    float getAspectRatio() const { return panel.getAspectRatio(); }

    // ---- File menu
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int topLevelMenuIndex, const juce::String& menuName) override;
    void menuItemSelected (int menuItemID, int topLevelMenuIndex) override;

    void newProject();
    void openProject();
    void openProjectFile (const juce::File& f);
    void saveProject (std::function<void (bool saved)> then = {});
    void saveProjectAs (std::function<void (bool saved)> then = {});
    void importSound();
    void exportSounds();
    void showAudioSettings();
    void chooseDiskFolder();
    void showMidiSettings();
    void showSampling();
    void showSoundTools();
    void showKeyboardHelp();
    void showAbout();

    // asks to save unsaved changes, then runs `next` (unless cancelled)
    void askToSaveThen (std::function<void()> next);
    void quitRequested();

    std::function<void (const juce::String& title)> onTitleChanged;
    // the window (View menu): full screen and size presets; it keeps its place in the settings
    std::function<void()> onToggleFullScreen;
    std::function<bool()> isFullScreen;
    std::function<void (float screenHeightPart)> onWindowSize;
    juce::PropertiesFile& getSettings() { return *settings; }

    // MIDI OUT A / B devices (identifier, empty = none)
    void setMidiOutput (int port, const juce::String& identifier);
    juce::String getMidiOutputId (int port) const { return midiOutIds[port & 1]; }
    juce::AudioDeviceManager& getDeviceManager() { return deviceManager; }

private:
    // audio thread
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData, int numInputChannels,
                                           float* const* outputChannelData, int numOutputChannels,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

    bool handleShortcut (const juce::KeyPress&);
    void loadSampleToPad (const juce::File&, int padIndex /*0..63*/);
    void chooseSampleForPad (int padIndex);
    void saveSettings();
    void projectChanged (const juce::File& f);
    bool hasUnsavedChanges();
    juce::int64 currentFingerprint();
    juce::File defaultProjectFolder() const;
    void launchDialog (juce::Component* content, const juce::String& title);

    Sampler sampler;
    Sequencer sequencer;
    Recorder recorder;
    juce::MidiMessageCollector midiCollector;
    juce::AudioFormatManager formats;
    Machine machine { sampler, sequencer, recorder, midiCollector };
    PanelComponent panel { machine };

    juce::AudioDeviceManager deviceManager;
    std::unique_ptr<juce::PropertiesFile> settings;
    juce::RecentlyOpenedFilesList recentProjects;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::File projectFile;          // empty = not saved yet
    juce::int64 savedFingerprint = 0;

    // MIDI IN ports: to the sequencer (notes, clock, time code, MMC); MIDIsw controllers to the panel
    struct ExternalMidiIn : public juce::MidiInputCallback
    {
        explicit ExternalMidiIn (MainComponent& o) : owner (o) {}
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override;
        MainComponent& owner;
        std::array<std::atomic<bool>, 4> switchDown {};
    };
    juce::MidiMessageCollector externalCollector;
    juce::MidiBuffer externalBlock;
    ExternalMidiIn externalIn { *this };

    juce::MidiBuffer midiBlock;
    double sampleRate = 44100.0;
    double outputLatencyMs = 0.0;

    juce::SpinLock midiOutLock;
    std::unique_ptr<juce::MidiOutput> midiOuts[2];
    juce::String midiOutIds[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace rks
