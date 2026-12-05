#include "MainComponent.h"

#include <juce_gui_extra/juce_gui_extra.h>

namespace rks
{

class MainWindow : public juce::DocumentWindow
{
public:
    explicit MainWindow (const juce::String& name)
        : DocumentWindow (name, juce::Colour (0xff1b1c1e), DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        auto* content = new MainComponent();
        setContentOwned (content, true);
        setResizable (true, true);

        // keep the panel's proportions; start at ~90 % of the screen height
        const float aspect = content->getAspectRatio();
        getConstrainer()->setFixedAspectRatio (aspect);
        setResizeLimits (600, (int) (600 / aspect), 4000, (int) (4000 / aspect));

        const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds;
        int h = (int) (area.getHeight() * 0.9);
        int w = (int) (h * aspect);
        if (w > area.getWidth() * 0.95) { w = (int) (area.getWidth() * 0.95); h = (int) (w / aspect); }
        centreWithSize (w, h);
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};

class Application : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override { window = std::make_unique<MainWindow> (getApplicationName()); }
    void shutdown() override { window = nullptr; }
    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<MainWindow> window;
};

} // namespace rks

START_JUCE_APPLICATION (rks::Application)
