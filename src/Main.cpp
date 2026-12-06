#include "MainComponent.h"
#include "os/Project.h"

#include <juce_gui_extra/juce_gui_extra.h>

namespace rks
{

// keeps the panel's proportions while resizing; the menu bar is not part of the panel
struct PanelConstrainer : public juce::ComponentBoundsConstrainer
{
    int extraHeight = 0;

    void checkBounds (juce::Rectangle<int>& b, const juce::Rectangle<int>& previous, const juce::Rectangle<int>& limits,
                      bool top, bool left, bool bottom, bool right) override
    {
        auto inner = b.withTrimmedTop (extraHeight);
        ComponentBoundsConstrainer::checkBounds (inner, previous.withTrimmedTop (extraHeight), limits, top, left, bottom, right);
        b = inner.withTrimmedTop (-extraHeight);
    }
};

class MainWindow : public juce::DocumentWindow
{
public:
    explicit MainWindow (const juce::String& name)
        : DocumentWindow (name, juce::Colour (0xff1b1c1e), DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        auto* content = new MainComponent();
        mainComponent = content;
        setContentOwned (content, true);
        setMenuBar (content, menuBarHeight);
        content->onTitleChanged = [this] (const juce::String& t) { setName (t); };

        // keep the panel's proportions; start at ~90 % of the screen height
        const float aspect = content->getAspectRatio();
        constrainer.extraHeight = menuBarHeight;
        constrainer.setFixedAspectRatio (aspect);
        constrainer.setSizeLimits (600, (int) (600 / aspect), 4000, (int) (4000 / aspect));
        setConstrainer (&constrainer);
        setResizable (true, true);

        content->onToggleFullScreen = [this] { toggleFullScreen(); };
        content->isFullScreen = [this] { return fullScreen; };
        content->onWindowSize = [this] (float part) { setSizePreset (part); };

        // the last size and place, else ~90 % of the screen height
        const auto saved = content->getSettings().getValue ("windowState");
        if (saved.isEmpty() || ! restoreWindowStateFromString (saved))
            setSizePreset (0.9f);
        setVisible (true);
        if (content->getSettings().getBoolValue ("fullScreen", false))
            toggleFullScreen();
    }

    ~MainWindow() override
    {
        if (fullScreen)
            juce::Desktop::getInstance().setKioskModeComponent (nullptr, false);
        else
            mainComponent->getSettings().setValue ("windowState", getWindowStateAsString());
        mainComponent->getSettings().setValue ("fullScreen", fullScreen);
        mainComponent->getSettings().saveIfNeeded();
        setMenuBar (nullptr);
    }

    // F12 / View menu: the whole screen (the panel keeps its proportions, black around it)
    void toggleFullScreen()
    {
        auto& desktop = juce::Desktop::getInstance();
        if (! fullScreen)
        {
            mainComponent->getSettings().setValue ("windowState", getWindowStateAsString());
            setConstrainer (nullptr);
            desktop.setKioskModeComponent (this, false);
            fullScreen = true;
        }
        else
        {
            desktop.setKioskModeComponent (nullptr, false);
            fullScreen = false;
            setConstrainer (&constrainer);
            const auto saved = mainComponent->getSettings().getValue ("windowState");
            if (saved.isEmpty() || ! restoreWindowStateFromString (saved))
                setSizePreset (0.9f);
        }
    }

    // a part of the screen height (0 = keep the size, only centre the window)
    void setSizePreset (float part)
    {
        if (fullScreen)
            toggleFullScreen();
        const float aspect = mainComponent->getAspectRatio();
        const auto area = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()) != nullptr
                              ? juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds())->userBounds
                              : juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds;
        int h = part > 0.0f ? (int) (area.getHeight() * part) - menuBarHeight : getHeight() - menuBarHeight;
        int w = (int) (h * aspect);
        if (w > area.getWidth() * 0.95) { w = (int) (area.getWidth() * 0.95); h = (int) (w / aspect); }
        setBounds (juce::Rectangle<int> (w, h + menuBarHeight).withCentre (area.getCentre().toInt()));
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

    void requestQuit() { mainComponent->quitRequested(); }

    // a project given on the command line (double-click on a .rksp file)
    void openFromCommandLine (const juce::String& commandLine)
    {
        for (auto arg : juce::StringArray::fromTokens (commandLine, true))
        {
            arg = arg.unquoted().trim();
            if (arg.isEmpty())
                continue;
            const juce::File f (juce::File::isAbsolutePath (arg) ? juce::File (arg)
                                                                 : juce::File::getCurrentWorkingDirectory().getChildFile (arg));
            if (f.existsAsFile() && f.hasFileExtension (project::extension))
            {
                mainComponent->openProjectFile (f);
                toFront (true);
                return;
            }
        }
    }

private:
    static constexpr int menuBarHeight = 24;
    MainComponent* mainComponent = nullptr;
    bool fullScreen = false;
    PanelConstrainer constrainer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};

class Application : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& commandLine) override
    {
        window = std::make_unique<MainWindow> (getApplicationName());
        window->openFromCommandLine (commandLine);
    }
    // only one RKS-2000XXL runs: a project opened while it runs goes to it
    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        if (window != nullptr)
            window->openFromCommandLine (commandLine);
    }
    void shutdown() override { window = nullptr; }
    void systemRequestedQuit() override
    {
        // unsaved changes are offered for saving first
        if (window != nullptr) window->requestQuit();
        else quit();
    }

private:
    std::unique_ptr<MainWindow> window;
};

} // namespace rks

START_JUCE_APPLICATION (rks::Application)
