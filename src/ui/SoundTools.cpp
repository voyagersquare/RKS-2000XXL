#include "SoundTools.h"
#include "engine/Sampler.h"
#include "engine/SoundEdit.h"

namespace rks
{

namespace se = soundedit;

namespace
{
enum Tool { toolResample = 1, toolBitReduce, toolStretch, toolPitch, toolSpeed };
const juce::Colour background (0xff2b2d31);

juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
} // namespace

SoundTools::SoundTools (Sampler& s, std::function<void()> changed)
    : sampler (s), onChanged (std::move (changed))
{
    auto setupLabel = [this] (juce::Label& l, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (l);
    };
    setupLabel (soundLabel, "Zvuk:");
    setupLabel (toolLabel, "Alat:");
    setupLabel (nameLabel, "Ime novog zvuka:");
    setupLabel (qualityLabel, "Kvaliteta:");
    setupLabel (presetLabel, "Vrsta materijala:");

    addAndMakeVisible (soundBox);
    soundBox.onChange = [this]
    {
        if (auto src = source())
            nameEditor.setText (src->name.substring (0, 13) + "-" + juce::String (toolBox.getSelectedId()), false);
    };

    toolBox.addItem ("Resample (frekvencija i bitovi)", toolResample);
    toolBox.addItem ("Bit-reduce (lo-fi)", toolBitReduce);
    toolBox.addItem (u8 ("Time-stretch (duljina, ista visina)"), toolStretch);
    toolBox.addItem (u8 ("Pitch shift (visina, ista duljina)"), toolPitch);
    toolBox.addItem (u8 ("Promjena brzine (visina i duljina)"), toolSpeed);
    toolBox.onChange = [this] { toolChanged(); };
    addAndMakeVisible (toolBox);

    auto setupParam = [this] (Param& p, const juce::String& text, double lo, double hi, double step, double value,
                              const juce::String& suffix)
    {
        p.label.setText (text, juce::dontSendNotification);
        p.label.setJustificationType (juce::Justification::centredRight);
        p.slider.setRange (lo, hi, step);
        p.slider.setValue (value, juce::dontSendNotification);
        p.slider.setTextValueSuffix (suffix);
        p.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 90, 22);
        addChildComponent (p.label);
        addChildComponent (p.slider);
        params.push_back (&p);
    };
    setupParam (rate, "Nova frekvencija:", 4000, 96000, 1, 22050, " Hz");
    setupParam (bits, "Bitovi:", 8, 16, 1, 16, " bit");
    setupParam (crushBits, "Bitovi:", 1, 16, 1, 12, " bit");
    setupParam (downsample, u8 ("Smanjenje frekvencije:"), 1, 64, 1, 2, "x");
    setupParam (mix, u8 ("Udio obrađenog:"), 0, 100, 1, 100, " %");
    setupParam (ratio, "Nova duljina:", 25, 400, 0.1, 100, " %");
    setupParam (semis, "Polutonovi:", -24, 24, 0.1, 0, " st");
    setupParam (speedPct, "Brzina:", 12.5, 800, 0.1, 100, " %");
    rate.slider.setSkewFactorFromMidPoint (22050);
    speedPct.slider.setSkewFactorFromMidPoint (100);
    ratio.slider.setSkewFactorFromMidPoint (100);

    qualityBox.addItem ("LOW (linearno)", 1);
    qualityBox.addItem ("MED (kubno)", 2);
    qualityBox.addItem ("HIGH (sinc)", 3);
    qualityBox.setSelectedId (3, juce::dontSendNotification);
    addChildComponent (qualityBox);
    addChildComponent (qualityLabel);

    presetBox.addItemList (se::stretchPresetNames(), 1);
    presetBox.setSelectedId (1, juce::dontSendNotification);
    addChildComponent (presetBox);
    addChildComponent (presetLabel);

    dither.setButtonText ("Dither");
    addChildComponent (dither);

    nameEditor.setInputRestrictions (16);
    addAndMakeVisible (nameEditor);

    info.setJustificationType (juce::Justification::centredLeft);
    info.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (info);

    playButton.setButtonText (u8 ("Preslušaj"));
    playButton.onClick = [this] { audition(); };
    newButton.setButtonText ("Spremi kao novi zvuk");
    newButton.onClick = [this] { keep (false); };
    replaceButton.setButtonText ("Zamijeni original");
    replaceButton.onClick = [this] { keep (true); };
    closeButton.setButtonText ("Zatvori");
    closeButton.onClick = [this]
    {
        sampler.stopPreview();
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (0);
    };
    for (auto* b : { &playButton, &newButton, &replaceButton, &closeButton })
        addAndMakeVisible (b);

    refreshSounds();
    toolBox.setSelectedId (toolResample, juce::sendNotificationSync);
    setSize (620, 360);
}

SoundTools::~SoundTools()
{
    sampler.stopPreview();
}

void SoundTools::show (Sampler& sampler, std::function<void()> changed, juce::Component* centreAround)
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new SoundTools (sampler, std::move (changed)));
    o.dialogTitle = "Alati za zvuk";
    o.dialogBackgroundColour = background;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = centreAround;
    o.launchAsync();
}

void SoundTools::paint (juce::Graphics& g)
{
    g.fillAll (background);
}

void SoundTools::refreshSounds()
{
    const int keep = soundBox.getSelectedId();
    soundBox.clear (juce::dontSendNotification);
    for (int i = 0; i < sampler.getNumSounds(); ++i)
        if (auto s = sampler.getSound (i))
            soundBox.addItem (juce::String (i + 1).paddedLeft ('0', 3) + "  " + s->name, i + 1);
    if (soundBox.getNumItems() == 0)
    {
        info.setText (u8 ("Nema zvukova u memoriji: učitajte ili samplirajte zvuk."), juce::dontSendNotification);
        for (auto* b : { &playButton, &newButton, &replaceButton })
            b->setEnabled (false);
        return;
    }
    soundBox.setSelectedId (keep > 0 && keep <= soundBox.getNumItems() ? keep : 1, juce::sendNotificationSync);
}

SamplePtr SoundTools::source() const
{
    const int id = soundBox.getSelectedId();
    return id > 0 ? sampler.getSound (id - 1) : nullptr;
}

void SoundTools::toolChanged()
{
    const int t = toolBox.getSelectedId();
    for (auto* p : params) { p->label.setVisible (false); p->slider.setVisible (false); }
    for (juce::Component* c : { (juce::Component*) &qualityBox, (juce::Component*) &qualityLabel, (juce::Component*) &presetBox,
                                (juce::Component*) &presetLabel, (juce::Component*) &dither })
        c->setVisible (false);
    auto showParam = [] (Param& p) { p.label.setVisible (true); p.slider.setVisible (true); };
    switch (t)
    {
        case toolResample: showParam (rate); showParam (bits); qualityBox.setVisible (true); qualityLabel.setVisible (true); break;
        case toolBitReduce: showParam (crushBits); showParam (downsample); showParam (mix); dither.setVisible (true); break;
        case toolStretch: showParam (ratio); presetBox.setVisible (true); presetLabel.setVisible (true); break;
        case toolPitch: showParam (semis); presetBox.setVisible (true); presetLabel.setVisible (true); break;
        default: showParam (speedPct); qualityBox.setVisible (true); qualityLabel.setVisible (true); break;
    }
    soundBox.onChange();
    resized();
}

std::optional<Sample> SoundTools::process()
{
    auto src = source();
    if (src == nullptr)
        return std::nullopt;
    const int quality = qualityBox.getSelectedId() - 1;
    const int preset = presetBox.getSelectedId() - 1;
    Sample out;
    switch (toolBox.getSelectedId())
    {
        case toolResample:  out = se::resample (*src, rate.slider.getValue(), quality, (int) bits.slider.getValue()); break;
        case toolBitReduce: out = se::bitReduce (*src, (int) crushBits.slider.getValue(), (int) downsample.slider.getValue(),
                                                 dither.getToggleState(), (int) mix.slider.getValue()); break;
        case toolStretch:   out = se::stretchWide (*src, ratio.slider.getValue(), preset); break;
        case toolPitch:     out = se::pitchShift (*src, semis.slider.getValue(), preset); break;
        default:            out = se::speed (*src, speedPct.slider.getValue() / 100.0, quality); break;
    }
    out.name = nameEditor.getText().trim().substring (0, 16);
    if (out.name.isEmpty())
        out.name = src->name;
    const double secs = out.numFrames() / juce::jmax (1.0, out.sampleRate);
    info.setText (juce::String (secs, 2) + " s,  " + juce::String (juce::roundToInt (out.sampleRate)) + " Hz,  "
                      + (out.isStereo() ? "stereo" : "mono"), juce::dontSendNotification);
    return out;
}

void SoundTools::audition()
{
    if (auto out = process())
        sampler.preview (std::make_shared<Sample> (std::move (*out)));
}

void SoundTools::keep (bool replace)
{
    auto out = process();
    if (! out.has_value())
        return;
    sampler.stopPreview();
    const int index = soundBox.getSelectedId() - 1;
    if (replace)
    {
        out->name = source()->name;   // the original keeps its name (and its place in the programs)
        sampler.setSound (index, std::make_shared<const Sample> (std::move (*out)));
        info.setText ("Zvuk je zamijenjen.", juce::dontSendNotification);
    }
    else if (sampler.addSound (std::move (*out)) < 0)
        info.setText ("Memorija za zvukove je puna.", juce::dontSendNotification);
    else
        info.setText ("Spremljeno kao novi zvuk.", juce::dontSendNotification);
    refreshSounds();
    if (onChanged)
        onChanged();
}

void SoundTools::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto row = [&r] (int h = 26) { auto x = r.removeFromTop (h); r.removeFromTop (8); return x; };
    constexpr int labelW = 160;
    auto place = [&] (juce::Label& l, juce::Component& c)
    {
        auto x = row();
        l.setBounds (x.removeFromLeft (labelW));
        x.removeFromLeft (8);
        c.setBounds (x);
    };
    place (soundLabel, soundBox);
    place (toolLabel, toolBox);
    r.removeFromTop (4);
    for (auto* p : params)
        if (p->slider.isVisible())
            place (p->label, p->slider);
    if (qualityBox.isVisible()) place (qualityLabel, qualityBox);
    if (presetBox.isVisible()) place (presetLabel, presetBox);
    if (dither.isVisible()) { auto x = row(); x.removeFromLeft (labelW + 8); dither.setBounds (x); }

    auto bottom = getLocalBounds().reduced (12).removeFromBottom (30);
    auto infoRow = getLocalBounds().reduced (12).withTrimmedBottom (38).removeFromBottom (26);
    auto nameRow = infoRow.translated (0, -34);
    nameLabel.setBounds (nameRow.removeFromLeft (labelW));
    nameRow.removeFromLeft (8);
    nameEditor.setBounds (nameRow.removeFromLeft (200));
    info.setBounds (infoRow);
    closeButton.setBounds (bottom.removeFromRight (90));
    bottom.removeFromRight (8);
    replaceButton.setBounds (bottom.removeFromRight (140));
    bottom.removeFromRight (8);
    newButton.setBounds (bottom.removeFromRight (160));
    playButton.setBounds (bottom.removeFromLeft (110));
}

} // namespace rks
