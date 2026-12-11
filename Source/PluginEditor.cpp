#include "PluginEditor.h"

using namespace colossus::ui;

namespace
{
// Opens at 100 % where the screen allows it, otherwise as large as fits.
double defaultScale()
{
    double s = 1.0;
    if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto area = display->userBounds;
        if (area.getWidth() > 0.0f && area.getHeight() > 0.0f)
            s = std::min ({ 1.0, ((double) area.getWidth() - 40.0) / lay::W, ((double) area.getHeight() - 120.0) / lay::H });
    }
    return juce::jlimit (ColossusAudioProcessorEditor::kMinScale, 1.0, s);
}
} // namespace

ColossusAudioProcessorEditor::ColossusAudioProcessorEditor (ColossusAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), monument (p, telemetry), pages (p, telemetry), levelIn (p.apvts, p.history, telemetry, false),
      levelOut (p.apvts, p.history, telemetry, true), foundation (p, telemetry), top (p), browser (p)
{
    setLookAndFeel (&lnf);
    setOpaque (true);

    root.setOpaque (true);
    root.setSize (kBaseW, kBaseH);
    addAndMakeVisible (root);
    root.addAndMakeVisible (monument);
    root.addChildComponent (pages);
    root.addAndMakeVisible (levelIn);
    root.addAndMakeVisible (levelOut);
    root.addAndMakeVisible (foundation);
    root.addAndMakeVisible (top);
    root.addChildComponent (browser);

    top.setBounds (0, 0, lay::W, lay::topH);
    monument.setBounds (0, lay::siteY, lay::W, lay::siteH);
    pages.setBounds (lay::innerX, lay::siteY, lay::innerW, lay::siteH);
    browser.setBounds (pages.getBounds());
    levelIn.setBounds (lay::edge, lay::siteY, lay::meterW, lay::siteH);
    levelOut.setBounds (lay::W - lay::edge - lay::meterW, lay::siteY, lay::meterW, lay::siteH);
    foundation.setBounds (0, lay::H - lay::footH, lay::W, lay::footH);

    foundation.onSelect = [this] (int module) { showView (module == view ? -1 : module); };
    pages.onClose = [this] { showView (-1); };
    top.onBrowse = [this] { showPresets (! browser.isVisible()); };
    top.onSaved = [this] { browser.refresh (true); };
    browser.onClose = [this] { showPresets (false); };
    browser.onSaveAs = [this] { top.beginSave(); };

    addMouseListener (this, true);

    setResizable (true, true);
    setResizeLimits (juce::roundToInt (kBaseW * kMinScale), juce::roundToInt (kBaseH * kMinScale), juce::roundToInt (kBaseW * kMaxScale),
                     juce::roundToInt (kBaseH * kMaxScale));
    getConstrainer()->setFixedAspectRatio ((double) kBaseW / (double) kBaseH);
    const double scale = juce::jlimit (kMinScale, kMaxScale, (double) proc.apvts.state.getProperty ("uiScale", defaultScale()));
    setSize (juce::roundToInt (kBaseW * scale), juce::roundToInt (kBaseH * scale));

    timerCallback();
    startTimerHz (30);
}

ColossusAudioProcessorEditor::~ColossusAudioProcessorEditor()
{
    stopTimer();
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}

void ColossusAudioProcessorEditor::showView (int newView)
{
    view = juce::jlimit (-1, kNumModules - 1, newView);
    browser.setVisible (false);
    top.setBrowserOpen (false);
    if (view >= 0)
        pages.show (view);
    pages.setVisible (view >= 0);
    monument.setVisible (view < 0);
    foundation.setCurrent (view);
}

void ColossusAudioProcessorEditor::showPresets (bool open)
{
    if (open)
        browser.refresh (true);
    browser.setVisible (open);
    top.setBrowserOpen (open);
    // whatever lies under the open browser neither animates nor paints
    monument.setVisible (! open && view < 0);
    pages.setVisible (! open && view >= 0);
}

void ColossusAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::ink);
}

void ColossusAudioProcessorEditor::resized()
{
    const double scale = (double) getWidth() / (double) kBaseW;
    root.setTransform (juce::AffineTransform::scale ((float) scale));
    proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}

void ColossusAudioProcessorEditor::Root::paint (juce::Graphics& g)
{
    // Only the strips behind the level columns ever show: every view covers the rest.
    g.fillAll (col::basalt);
    paintSite (g, juce::Rectangle<int> (0, lay::siteY, lay::W, lay::siteH).toFloat());
}

void ColossusAudioProcessorEditor::timerCallback()
{
    telemetry.tick (proc.meters, proc.getSampleRate());
    top.tick();
    if (monument.isVisible())
        monument.tick();
    if (pages.isVisible())
        pages.tick();
    if (browser.isVisible())
        browser.tick();
    levelIn.tick();
    levelOut.tick();
    foundation.tick();
    updateHint();

    if (wheelGesture && juce::Time::getMillisecondCounterHiRes() - lastWheelMs > 400.0)
    {
        wheelGesture = false;
        proc.history.endGesture();
    }
}

// The status line says what the control under the pointer does; while a value
// is being dragged it shows the value.
void ColossusAudioProcessorEditor::updateHint()
{
    juce::String hint;
    auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    if (under != nullptr && isParentOf (under))
        for (auto* c = under; c != nullptr && c != this; c = c->getParentComponent())
        {
            if (auto* control = dynamic_cast<ParamControl*> (c); control != nullptr && control->isDragging())
            {
                hint = control->getTitle() + "  |  " + control->valueText();
                break;
            }
            if (auto* client = dynamic_cast<juce::TooltipClient*> (c))
                if (hint = client->getTooltip(); hint.isNotEmpty())
                    break;
        }
    foundation.setHint (hint);
}

void ColossusAudioProcessorEditor::mouseDown (const juce::MouseEvent&)
{
    proc.history.beginGesture();
}

void ColossusAudioProcessorEditor::mouseUp (const juce::MouseEvent&)
{
    proc.history.endGesture();
}

void ColossusAudioProcessorEditor::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&)
{
    proc.history.beginGesture();
    wheelGesture = true;
    lastWheelMs = juce::Time::getMillisecondCounterHiRes();
}
