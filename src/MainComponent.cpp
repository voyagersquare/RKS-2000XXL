#include "MainComponent.h"
#include "ui/SoundTools.h"
#include "ui/SamplePicker.h"
#include "os/DiskScreens.h"
#include "os/Project.h"

namespace rks
{

namespace
{
enum MenuIds
{
    idNew = 1, idOpen, idSave, idSaveAs, idImport, idExport, idSampling, idAudio, idMidi, idQuit, idDisk,
    idSoundTools = 30, idVintage, idFullScreen = 40, idSize60, idSize75, idSize90, idCentre,
    idKeys = 50, idAbout,
    idRecentBase = 100
};

juce::PopupMenu::Item item (const juce::String& text, int id, const juce::String& shortcut)
{
    juce::PopupMenu::Item i (text);
    i.setID (id);
    i.shortcutKeyDescription = shortcut;
    return i;
}

juce::PropertiesFile::Options settingsOptions()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "RKS-2000XXL";
    o.folderName = "RKS-2000XXL";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    return o;
}

// ------------------------------------------------------------------ MIDI settings
class MidiSettingsComponent : public juce::Component
{
public:
    explicit MidiSettingsComponent (MainComponent& mc) : owner (mc)
    {
        auto& dm = owner.getDeviceManager();

        addAndMakeVisible (inTitle);
        inTitle.setText ("MIDI ULAZI  (MIDI kanal 1-4 = DRUM1-4; klavijature i pad kontroleri sviraju i snimaju se)",
                         juce::dontSendNotification);
        inTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));

        for (const auto& d : juce::MidiInput::getAvailableDevices())
        {
            auto* t = inputs.add (new juce::ToggleButton (d.name));
            t->setToggleState (dm.isMidiInputDeviceEnabled (d.identifier), juce::dontSendNotification);
            const auto id = d.identifier;
            t->onClick = [&dm, t, id] { dm.setMidiInputDeviceEnabled (id, t->getToggleState()); };
            addAndMakeVisible (t);
        }
        if (inputs.isEmpty())
        {
            addAndMakeVisible (noInputs);
            noInputs.setText ("(nema spojenih MIDI ulaza)", juce::dontSendNotification);
        }

        const auto outs = juce::MidiOutput::getAvailableDevices();
        for (int p = 0; p < 2; ++p)
        {
            addAndMakeVisible (outLabels[p]);
            outLabels[p].setText (p == 0 ? "MIDI OUT A  (kanali 1A-16A)" : "MIDI OUT B  (kanali 1B-16B)", juce::dontSendNotification);
            outLabels[p].setFont (juce::FontOptions (14.0f, juce::Font::bold));
            addAndMakeVisible (outBoxes[p]);
            outBoxes[p].addItem ("(nijedan)", 1);
            int selected = 1;
            for (int i = 0; i < outs.size(); ++i)
            {
                outBoxes[p].addItem (outs[i].name, i + 2);
                if (outs[i].identifier == owner.getMidiOutputId (p))
                    selected = i + 2;
            }
            outBoxes[p].setSelectedId (selected, juce::dontSendNotification);
            outBoxes[p].onChange = [this, p, outs]
            {
                const int i = outBoxes[p].getSelectedId() - 2;
                owner.setMidiOutput (p, juce::isPositiveAndBelow (i, outs.size()) ? outs[i].identifier : juce::String());
            };
        }

        addAndMakeVisible (note);
        note.setText (juce::String::fromUTF8 ("Trake sekvencera s postavljenim MIDI kanalom (MAIN ekran, polje iza S:DRUMx) "
                                              "šalju svoje note na MIDI OUT A ili B; padovi takve trake također."),
                      juce::dontSendNotification);
        note.setJustificationType (juce::Justification::topLeft);

        setSize (560, 200 + inputs.size() * 26);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        inTitle.setBounds (r.removeFromTop (24));
        for (auto* t : inputs)
            t->setBounds (r.removeFromTop (26).withTrimmedLeft (12));
        if (inputs.isEmpty())
            noInputs.setBounds (r.removeFromTop (26).withTrimmedLeft (12));
        r.removeFromTop (12);
        for (int p = 0; p < 2; ++p)
        {
            auto row = r.removeFromTop (30);
            outLabels[p].setBounds (row.removeFromLeft (230));
            outBoxes[p].setBounds (row.reduced (0, 3));
            r.removeFromTop (4);
        }
        r.removeFromTop (8);
        note.setBounds (r);
    }

private:
    MainComponent& owner;
    juce::Label inTitle, noInputs, note;
    juce::OwnedArray<juce::ToggleButton> inputs;
    juce::Label outLabels[2];
    juce::ComboBox outBoxes[2];
};

// ------------------------------------------------------------------ text dialog
class TextPage : public juce::Component
{
public:
    explicit TextPage (const juce::String& text)
    {
        addAndMakeVisible (editor);
        editor.setMultiLine (true);
        editor.setReadOnly (true);
        editor.setScrollbarsShown (true);
        editor.setCaretVisible (false);
        editor.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain));
        editor.setText (text);
        setSize (680, 560);
    }
    void resized() override { editor.setBounds (getLocalBounds().reduced (8)); }

private:
    juce::TextEditor editor;
};
} // namespace

// ------------------------------------------------------------------ construction
MainComponent::MainComponent()
{
    formats.registerBasicFormats();
    // like the instrument after power-on: empty sound memory, no preset kit

    settings = std::make_unique<juce::PropertiesFile> (settingsOptions());
    recentProjects.setMaxNumberOfItems (10);
    recentProjects.restoreFromString (settings->getValue ("recentProjects"));
    machine.lcdContrast = juce::jlimit (0, 20, settings->getIntValue ("lcdContrast", 10));
    sampler.vintage = settings->getBoolValue ("vintage", false);

    addAndMakeVisible (panel);
    panel.onPadRightClick = [this] (int pad) { chooseSampleForPad (machine.padBank * 16 + pad); };
    panel.onLoadSampleToPad = [this] (const juce::File& f, int pad) { loadSampleToPad (f, machine.padBank * 16 + pad); };
    panel.onShortcut = [this] (const juce::KeyPress& k) { return handleShortcut (k); };
    machine.onStateChanged = [this] { panel.repaint(); };
    machine.chooseDiskFolder = [this] { chooseDiskFolder(); };
    if (const auto d = settings->getValue ("diskFolder"); d.isNotEmpty() && juce::File (d).isDirectory())
        disk::setRoot (juce::File (d));

    // ---- audio: stereo out + inputs 1-4 for sampling (ASIO, WASAPI, DirectSound)
    auto saved = settings->getXmlValue ("audioState");
    if (saved == nullptr)
    {
        // settings of version 0.1
        const auto old = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                             .getChildFile ("RKS-2000XXL").getChildFile ("audio-settings.xml");
        if (old.existsAsFile())
            saved = juce::XmlDocument::parse (old);
    }
    // outputs: stereo L/R + individual outputs 1..8 (MIXER INDIV / effect outputs), when the device has them
    auto error = deviceManager.initialise (4, Sampler::maxOutputs, saved.get(), true);
    if (error.isNotEmpty() || deviceManager.getCurrentAudioDevice() == nullptr)
        error = deviceManager.initialise (0, Sampler::maxOutputs, saved.get(), true); // no usable input: output only

    // MIDI: every enabled input plays the sampler; the first time all of them are enabled
    if (saved == nullptr)
        for (const auto& d : juce::MidiInput::getAvailableDevices())
            deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
    deviceManager.addMidiInputDeviceCallback ({}, &externalIn);
    for (int p = 0; p < 2; ++p)
        setMidiOutput (p, settings->getValue (p == 0 ? "midiOutA" : "midiOutB"));

    deviceManager.addAudioCallback (this);

    {
        const juce::SpinLock::ScopedLockType sl (sequencer.lock);
        savedFingerprint = project::fingerprint (sampler, sequencer);
    }
    setSize (1200, (int) (1200 / getAspectRatio()));
}

MainComponent::~MainComponent()
{
    saveSettings();
    deviceManager.removeAudioCallback (this);
    deviceManager.removeMidiInputDeviceCallback ({}, &externalIn);
    deviceManager.closeAudioDevice();
    const juce::SpinLock::ScopedLockType sl (midiOutLock);
    for (auto& m : midiOuts)
        m.reset();
}

void MainComponent::ExternalMidiIn::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    // MIDIsw (MIDI/SYNC > MIDIsw): a controller works as a foot switch for a panel key
    if (m.isController())
        for (int i = 0; i < 4; ++i)
            if (owner.sequencer.midiSwCtrl[(size_t) i].load() == m.getControllerNumber())
            {
                const bool down = m.getControllerValue() >= 64;
                if (switchDown[(size_t) i].exchange (down) != down)
                {
                    const int function = owner.sequencer.midiSwFunction[(size_t) i].load();
                    juce::Component::SafePointer<MainComponent> safe (&owner);
                    juce::MessageManager::callAsync ([safe, function, down]
                    {
                        if (safe != nullptr)
                            safe->machine.midiSwitch (function, down);
                    });
                }
                return;
            }
    owner.externalCollector.addMessageToQueue (m);
}

void MainComponent::saveSettings()
{
    if (auto xml = deviceManager.createStateXml())
        settings->setValue ("audioState", xml.get());
    settings->setValue ("midiOutA", midiOutIds[0]);
    settings->setValue ("diskFolder", disk::root().getFullPathName());
    settings->setValue ("midiOutB", midiOutIds[1]);
    settings->setValue ("recentProjects", recentProjects.toString());
    settings->setValue ("lcdContrast", machine.lcdContrast);
    settings->saveIfNeeded();
}

// ------------------------------------------------------------------ audio
void MainComponent::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    sampleRate = device->getCurrentSampleRate();
    const int block = device->getCurrentBufferSizeSamples();
    outputLatencyMs = 1000.0 * device->getOutputLatencyInSamples() / juce::jmax (1.0, sampleRate);
    sampler.prepare (sampleRate, block);
    sequencer.prepare (sampleRate, block);
    recorder.prepare (sampleRate);
    midiCollector.reset (sampleRate);
    externalCollector.reset (sampleRate);
    midiBlock.ensureSize (4096);
    externalBlock.ensureSize (4096);
}

void MainComponent::audioDeviceStopped() {}

void MainComponent::audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                                      float* const* out, int numOut, int n,
                                                      const juce::AudioIODeviceCallbackContext&)
{
    // input first: some drivers use the same memory for the inputs and the outputs
    recorder.process (in, numIn, n);

    int used = 0;   // stereo + individual outputs the sampler fills
    while (used < juce::jmin (numOut, Sampler::maxOutputs) && out[used] != nullptr)
        ++used;
    for (int c = used; c < numOut; ++c)
        if (out[c] != nullptr)
            juce::FloatVectorOperations::clear (out[c], n);
    if (used <= 0)
        return;

    juce::AudioBuffer<float> buf (out, used, n);
    juce::AudioBuffer<float> stereo (out, juce::jmin (used, 2), n);
    midiBlock.clear();
    midiCollector.removeNextBlockOfMessages (midiBlock, n);
    externalBlock.clear();
    externalCollector.removeNextBlockOfMessages (externalBlock, n);
    sequencer.process (midiBlock, n, &externalBlock);   // live notes + MIDI IN + recording + playback
    sampler.process (buf, midiBlock);
    sequencer.addClick (stereo);
    recorder.addMonitor (out[0], numOut > 1 ? out[1] : out[0], n);

    // MIDI OUT A / B
    const juce::SpinLock::ScopedTryLockType tl (midiOutLock);
    if (tl.isLocked())
    {
        const double now = juce::Time::getMillisecondCounterHiRes() + outputLatencyMs;
        for (int p = 0; p < 2; ++p)
            if (midiOuts[p] != nullptr && ! sequencer.getMidiOut (p).isEmpty())
                midiOuts[p]->sendBlockOfMessages (sequencer.getMidiOut (p), now, sampleRate);
    }
}

void MainComponent::setMidiOutput (int port, const juce::String& identifier)
{
    port &= 1;
    std::unique_ptr<juce::MidiOutput> dev;
    if (identifier.isNotEmpty())
    {
        dev = juce::MidiOutput::openDevice (identifier);
        if (dev != nullptr)
            dev->startBackgroundThread();
    }
    midiOutIds[port] = dev != nullptr ? identifier : juce::String();
    {
        const juce::SpinLock::ScopedLockType sl (midiOutLock);
        std::swap (midiOuts[port], dev);
    }
    dev.reset(); // the old one, outside the lock
}

// ------------------------------------------------------------------ layout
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

// ------------------------------------------------------------------ menu
juce::StringArray MainComponent::getMenuBarNames()
{
    return { "Datoteka", "Prikaz", juce::String::fromUTF8 ("Pomoć") };
}

juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
{
    juce::PopupMenu m;
    if (index == 0)
    {
        m.addItem (item ("Novi projekt", idNew, "Ctrl+N"));
        m.addItem (item ("Otvori projekt...", idOpen, "Ctrl+O"));
        juce::PopupMenu recent;
        recentProjects.removeNonExistentFiles();
        recentProjects.createPopupMenuItems (recent, idRecentBase, true, true);
        m.addSubMenu ("Nedavni projekti", recent, recent.getNumItems() > 0);
        m.addSeparator();
        m.addItem (item ("Spremi projekt", idSave, "Ctrl+S"));
        m.addItem (item ("Spremi projekt kao...", idSaveAs, "Ctrl+Shift+S"));
        m.addSeparator();
        const auto pad = juce::String::charToString ((juce::juce_wchar) ('A' + machine.lastPadIndex / 16))
                       + juce::String (machine.lastPadIndex % 16 + 1).paddedLeft ('0', 2);
        m.addItem (item ("Uvezi zvuk (WAV/AIFF/FLAC) na pad " + pad + "...", idImport, "Ctrl+I"));
        m.addItem (item ("Izvezi sve zvukove (WAV)...", idExport, "Ctrl+E"));
        m.addSeparator();
        m.addItem (item ("Sampling - snimanje s PC-a (SAMPLE)", idSampling, "Ctrl+R"));
        m.addItem (item ("Alati za zvuk (resample, bit-reduce, time-stretch)...", idSoundTools, "Ctrl+T"));
        auto vin = item (juce::String::fromUTF8 ("Vintage zvuk (16-bit izlaz, interpolacija kao na hardveru)"), idVintage, "");
        vin.setTicked (sampler.vintage.load());
        m.addItem (vin);
        m.addSeparator();
        m.addItem (item ("Audio postavke (ASIO / WASAPI)...", idAudio, "Ctrl+,"));
        m.addItem (item ("MIDI postavke...", idMidi, "Ctrl+M"));
        m.addItem (item ("MPC disk (mapa za LOAD / SAVE)...", idDisk, ""));
        m.addSeparator();
        m.addItem (item ("Izlaz", idQuit, "Alt+F4"));
    }
    else if (index == 1)
    {
        auto full = item ("Cijeli zaslon", idFullScreen, "F12");
        full.setTicked (isFullScreen != nullptr && isFullScreen());
        m.addItem (full);
        m.addSeparator();
        m.addItem (item (juce::String::fromUTF8 ("Mali prozor (60 % visine zaslona)"), idSize60, ""));
        m.addItem (item (juce::String::fromUTF8 ("Srednji prozor (75 % visine zaslona)"), idSize75, ""));
        m.addItem (item (juce::String::fromUTF8 ("Veliki prozor (90 % visine zaslona)"), idSize90, ""));
        m.addSeparator();
        m.addItem (item (juce::String::fromUTF8 ("Prozor na sredinu zaslona"), idCentre, ""));
    }
    else
    {
        m.addItem (idKeys, "Tipkovnica i kontrole...");
        m.addItem (idAbout, "O programu RKS-2000XXL");
    }
    return m;
}

void MainComponent::menuItemSelected (int id, int)
{
    if (id >= idRecentBase)
    {
        const auto f = recentProjects.getFile (id - idRecentBase);
        askToSaveThen ([this, f] { openProjectFile (f); });
    }
    else switch (id)
    {
        case idNew:      newProject(); break;
        case idOpen:     openProject(); break;
        case idSave:     saveProject(); break;
        case idSaveAs:   saveProjectAs(); break;
        case idImport:   importSound(); break;
        case idExport:   exportSounds(); break;
        case idSampling: showSampling(); break;
        case idAudio:    showAudioSettings(); break;
        case idMidi:     showMidiSettings(); break;
        case idDisk:     chooseDiskFolder(); break;
        case idQuit:     quitRequested(); break;
        case idSoundTools: showSoundTools(); break;
        case idVintage:
            sampler.vintage = ! sampler.vintage.load();
            settings->setValue ("vintage", sampler.vintage.load());
            settings->saveIfNeeded();
            break;
        case idFullScreen: if (onToggleFullScreen) onToggleFullScreen(); break;
        case idSize60:   if (onWindowSize) onWindowSize (0.6f); break;
        case idSize75:   if (onWindowSize) onWindowSize (0.75f); break;
        case idSize90:   if (onWindowSize) onWindowSize (0.9f); break;
        case idCentre:   if (onWindowSize) onWindowSize (0.0f); break;
        case idKeys:     showKeyboardHelp(); break;
        case idAbout:    showAbout(); break;
        default: break;
    }
    panel.grabKeyboardFocus();
}

bool MainComponent::handleShortcut (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    if (k.getKeyCode() == juce::KeyPress::F12Key)
    {
        if (onToggleFullScreen) onToggleFullScreen();
        return true;
    }
    if (! mods.isCtrlDown())
        return false;
    const auto c = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode());
    if (c == 'S') { if (mods.isShiftDown()) saveProjectAs(); else saveProject(); return true; }
    if (c == 'N') { newProject(); return true; }
    if (c == 'O') { openProject(); return true; }
    if (c == 'I') { importSound(); return true; }
    if (c == 'E') { exportSounds(); return true; }
    if (c == 'R') { showSampling(); return true; }
    if (c == 'T') { showSoundTools(); return true; }
    if (c == 'M') { showMidiSettings(); return true; }
    if (c == ',') { showAudioSettings(); return true; }
    return false;
}

void MainComponent::showSoundTools()
{
    SoundTools::show (sampler, [this] { machine.requestRedraw(); }, this);
}

void MainComponent::launchDialog (juce::Component* content, const juce::String& title)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = title;
    o.dialogBackgroundColour = juce::Colour (0xff2a2b2e);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = this;
    o.launchAsync();
}

// ------------------------------------------------------------------ project
juce::File MainComponent::defaultProjectFolder() const
{
    if (projectFile != juce::File())
        return projectFile.getParentDirectory();
    auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RKS-2000XXL");
    d.createDirectory();
    return d;
}

juce::int64 MainComponent::currentFingerprint()
{
    const juce::SpinLock::ScopedLockType sl (sequencer.lock);
    return project::fingerprint (sampler, sequencer);
}

bool MainComponent::hasUnsavedChanges()
{
    return currentFingerprint() != savedFingerprint;
}

void MainComponent::projectChanged (const juce::File& f)
{
    projectFile = f;
    savedFingerprint = currentFingerprint();
    if (f != juce::File())
    {
        recentProjects.addFile (f);
        saveSettings();
    }
    if (onTitleChanged)
        onTitleChanged (f == juce::File() ? juce::String ("RKS-2000XXL")
                                          : "RKS-2000XXL  -  " + f.getFileNameWithoutExtension());
}

void MainComponent::askToSaveThen (std::function<void()> next)
{
    if (! hasUnsavedChanges())
    {
        next();
        return;
    }
    juce::Component::SafePointer<MainComponent> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("RKS-2000XXL")
                                      .withMessage ("Projekt ima nespremljene promjene. Spremiti ih?")
                                      .withButton ("Spremi")
                                      .withButton ("Ne spremaj")
                                      .withButton ("Odustani")
                                      .withAssociatedComponent (this),
                                  [safe, next] (int result)
                                  {
                                      if (safe == nullptr) return;
                                      if (result == 1)
                                          safe->saveProject ([next] (bool saved) { if (saved) next(); });
                                      else if (result == 2)
                                          next();
                                  });
}

void MainComponent::quitRequested()
{
    askToSaveThen ([] { juce::JUCEApplication::getInstance()->quit(); });
}

void MainComponent::newProject()
{
    askToSaveThen ([this]
    {
        project::clear (sampler, sequencer);
        machine.resetAfterLoad();
        projectChanged ({});
    });
}

void MainComponent::openProject()
{
    askToSaveThen ([this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Otvori projekt", defaultProjectFolder(),
                                                       juce::String ("*") + project::extension);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile())
                                      openProjectFile (f);
                              });
    });
}

void MainComponent::openProjectFile (const juce::File& f)
{
    const auto r = project::load (f, sampler, sequencer, formats);
    if (r.failed())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RKS-2000XXL", r.getErrorMessage());
        return;
    }
    machine.resetAfterLoad();
    projectChanged (f);
}

void MainComponent::saveProject (std::function<void (bool)> then)
{
    if (projectFile == juce::File())
    {
        saveProjectAs (std::move (then));
        return;
    }
    const auto r = project::save (projectFile, sampler, sequencer);
    if (r.failed())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RKS-2000XXL", r.getErrorMessage());
    else
        projectChanged (projectFile);
    if (then)
        then (r.wasOk());
}

void MainComponent::saveProjectAs (std::function<void (bool)> then)
{
    const auto start = projectFile != juce::File() ? projectFile
                                                   : defaultProjectFolder().getChildFile (juce::String ("Projekt") + project::extension);
    chooser = std::make_unique<juce::FileChooser> ("Spremi projekt kao", start, juce::String ("*") + project::extension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, then] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == juce::File())
                              {
                                  if (then) then (false);
                                  return;
                              }
                              f = f.withFileExtension (project::extension);
                              projectFile = f;
                              saveProject (then);
                          });
}

// ------------------------------------------------------------------ sounds
void MainComponent::loadSampleToPad (const juce::File& f, int padIndex)
{
    auto s = Sampler::loadFile (f, formats);
    if (! s.has_value())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RKS-2000XXL",
                                                juce::String::fromUTF8 ("Ne mogu učitati datoteku:\n") + f.getFullPathName());
        return;
    }
    const int idx = sampler.addSound (std::move (*s));
    if (idx < 0)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "RKS-2000XXL",
                                                "Memorija za zvukove je puna (256 zvukova).");
        return;
    }
    {
        const juce::SpinLock::ScopedLockType sl (sequencer.lock);
        auto& pgm = sampler.getProgram (sampler.drumProgram (sequencer.track().drum));
        const int note = pgm.padNote[(size_t) juce::jlimit (0, numPads - 1, padIndex)];
        if (auto* np = pgm.forNote (note))
            np->sampleIndex = idx;
    }
    machine.requestRedraw();
}

void MainComponent::chooseSampleForPad (int padIndex)
{
    const auto name = juce::String::charToString ((juce::juce_wchar) ('A' + padIndex / 16)) + juce::String (padIndex % 16 + 1).paddedLeft ('0', 2);
    juce::File folder (settings->getValue ("lastSoundFolder"));
    if (! folder.isDirectory())
        folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    SamplePicker::show ("Odaberi zvuk za pad " + name, sampler, formats, folder,
                        [this, padIndex] (const juce::File& f)
                        {
                            settings->setValue ("lastSoundFolder", f.getParentDirectory().getFullPathName());
                            loadSampleToPad (f, padIndex);
                        });
}

void MainComponent::importSound()
{
    chooseSampleForPad (machine.lastPadIndex);
}

void MainComponent::exportSounds()
{
    if (sampler.getNumSounds() == 0)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "RKS-2000XXL", "U memoriji nema zvukova.");
        return;
    }
    chooser = std::make_unique<juce::FileChooser> ("Odaberi mapu za WAV datoteke", defaultProjectFolder());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto dir = fc.getResult();
                              if (! dir.isDirectory())
                                  return;
                              int written = 0;
                              for (int i = 0; i < sampler.getNumSounds(); ++i)
                              {
                                  auto s = sampler.getSound (i);
                                  if (s == nullptr)
                                      continue;
                                  auto name = juce::File::createLegalFileName (s->name.trim());
                                  if (name.isEmpty()) name = "sound" + juce::String (i + 1);
                                  auto f = dir.getNonexistentChildFile (name, ".wav", false);
                                  const auto mb = project::wavData (*s, s->start, juce::jmax (1, s->end - s->start));
                                  if (mb.isEmpty() || ! f.replaceWithData (mb.getData(), mb.getSize()))
                                      continue;
                                  ++written;
                              }
                              juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "RKS-2000XXL",
                                                                      "Izvezeno zvukova: " + juce::String (written) + "\n" + dir.getFullPathName());
                          });
}

// ------------------------------------------------------------------ dialogs
void MainComponent::chooseDiskFolder()
{
    chooser = std::make_unique<juce::FileChooser> ("MPC disk: mapa za LOAD / SAVE", disk::root());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto dir = fc.getResult();
                              if (! dir.isDirectory())
                                  return;
                              disk::setRoot (dir);
                              saveSettings();
                              machine.requestRedraw();
                          });
}

void MainComponent::showAudioSettings()
{
    // inputs 1/2 = ANALOG, 3/4 = DIGITAL in the SAMPLE screen; outputs 1/2 = STEREO, 3..10 = ASSIGNABLE MIX OUT 1..8
    auto* selector = new juce::AudioDeviceSelectorComponent (deviceManager, 0, 4, 1, Sampler::maxOutputs, false, false, true, false);
    selector->setSize (600, 520);
    launchDialog (selector, "Audio postavke");
}

void MainComponent::showMidiSettings()
{
    launchDialog (new MidiSettingsComponent (*this), "MIDI postavke");
}

void MainComponent::showSampling()
{
    machine.openModeScreen (4);
    panel.grabKeyboardFocus();
}

void MainComponent::showKeyboardHelp()
{
    launchDialog (new TextPage (juce::String::fromUTF8 (
        "TIPKOVNICA RAČUNALA (radi i s hrvatskim rasporedom - tipke se gledaju po položaju)\n"
        "\n"
        "PADOVI          1 2 3 4      = PAD 13 14 15 16\n"
        "                Q W E R      = PAD  9 10 11 12\n"
        "                A S D F      = PAD  5  6  7  8\n"
        "                Y X C V      = PAD  1  2  3  4   (Z na US tipkovnici)\n"
        "\n"
        "Š / Đ           PAD BANK - / +\n"
        "Č               FULL LEVEL\n"
        "Ć               16 LEVELS\n"
        "Ž  ili F11      UNDO SEQ\n"
        "N (drži)        TAP TEMPO / NOTE REPEAT\n"
        "Delete (drži)   ERASE\n"
        "Space           PLAY / STOP        Home  PLAY START\n"
        "F9 / F10        REC / OVERDUB\n"
        "F1 - F6         soft tipke ispod ekrana\n"
        "Strelice        CURSOR             Enter  ENTER\n"
        "Tab             OPEN WINDOW        Esc    MAIN SCREEN\n"
        "+ / - , PgUp/PgDn   DATA kotač\n"
        "Numerička       0-9 (Shift + broj = MODE: 1 SONG ... 4 SAMPLE ... 9 MIDI/SYNC)\n"
        "Shift           SHIFT\n"
        "F12             cijeli zaslon (izbornik Prikaz: veličina prozora)\n"
        "\n"
        "Imena (Tab na polju Sq: ili Tr:): tipkaj slova direktno, i Č Ć Ž Đ Š.\n"
        "\n"
        "IZBORNIK DATOTEKA\n"
        "Ctrl+N novi projekt, Ctrl+O otvori, Ctrl+S spremi, Ctrl+Shift+S spremi kao,\n"
        "Ctrl+I uvezi zvuk na zadnji pad, Ctrl+E izvezi zvukove, Ctrl+R sampling, Ctrl+T alati za zvuk,\n"
        "Ctrl+, audio postavke, Ctrl+M MIDI postavke.\n"
        "\n"
        "SAMPLING (SHIFT+4 ili Ctrl+R)\n"
        "Input: ANALOG = ulazi 1/2 zvučne kartice, DIGITAL = ulazi 3/4,\n"
        "       PC MIX = zvuk koji PC upravo svira (YouTube, player, DAW...).\n"
        "REC GAIN gumb = jačina ulaza. F6 RECORD čeka Threshold (-64 = odmah),\n"
        "F6 START kreće odmah, F6 STOP završava. Zatim KEEP or RETRY:\n"
        "F4 PLAY sluša, F5 KEEP sprema zvuk na odabranu notu/pad, F2 RETRY odbacuje.\n")),
        "Tipkovnica i kontrole");
}

void MainComponent::showAbout()
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "RKS-2000XXL",
        juce::String ("RKS-2000XXL ") + JUCE_APPLICATION_VERSION_STRING
            + juce::String::fromUTF8 ("\n\nSampler i sekvencer - softverska kopija klasičnog MPC-a.\n"
                                      "Napravljeno s JUCE (AGPLv3).")
#if JUCE_ASIO
            + "\nASIO Technology by Steinberg Media Technologies GmbH."
#endif
        , "OK", this);
}

} // namespace rks
