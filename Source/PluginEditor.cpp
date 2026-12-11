#include "PluginEditor.h"

using namespace colossus::ui;

ColossusAudioProcessorEditor::ColossusAudioProcessorEditor (ColossusAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), top (p), main (p), advanced (p)
{
    setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);
    root.setSize (kBaseW, kBaseH);
    addAndMakeVisible (root);
    root.addAndMakeVisible (top);
    root.addAndMakeVisible (main);
    root.addChildComponent (advanced);
    top.setBounds (0, 0, kBaseW, 56);
    main.setBounds (0, 56, kBaseW, kBaseH - 56);
    advanced.setBounds (0, 56, kBaseW, kBaseH - 56);
    top.onPage = [this] (int page) { showPage (page); };

    addMouseListener (this, true);

    setResizable (true, true);
    setResizeLimits (kBaseW * 6 / 10, kBaseH * 6 / 10, kBaseW * 2, kBaseH * 2);
    getConstrainer()->setFixedAspectRatio ((double) kBaseW / (double) kBaseH);
    const int w = juce::jlimit (kBaseW * 6 / 10, kBaseW * 2, (int) proc.apvts.state.getProperty ("uiWidth", kBaseW));
    setSize (w, juce::roundToInt (w * (double) kBaseH / kBaseW));
    startTimerHz (30);
}

ColossusAudioProcessorEditor::~ColossusAudioProcessorEditor()
{
    stopTimer();
    removeMouseListener (this);
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void ColossusAudioProcessorEditor::showPage (int page)
{
    main.setVisible (page == 0);
    advanced.setVisible (page == 1);
    root.mainPage = page == 0;
    root.repaint();
}

void ColossusAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg0);
}

void ColossusAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) kBaseW;
    root.setTransform (juce::AffineTransform::scale (s));
    proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
}

void ColossusAudioProcessorEditor::Root::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    juce::ColourGradient base (col::bg1, r.getCentreX(), 0.0f, col::bg0, r.getCentreX(), r.getBottom(), false);
    g.setGradientFill (base);
    g.fillRect (r);
    if (mainPage)
    {
        juce::ColourGradient glow (col::accent.withAlpha (0.07f), 560.0f, 233.0f, col::accent.withAlpha (0.0f), 560.0f + 420.0f, 233.0f, true);
        g.setGradientFill (glow);
        g.fillRect (r);
    }
    juce::ColourGradient vignette (juce::Colours::transparentBlack, r.getCentreX(), r.getCentreY(), juce::Colours::black.withAlpha (0.55f),
                                   0.0f, 0.0f, true);
    g.setGradientFill (vignette);
    g.fillRect (r);
    g.setTiledImageFill (grain(), 0, 0, 0.045f);
    g.fillRect (r);
}

void ColossusAudioProcessorEditor::timerCallback()
{
    top.tick();
    if (main.isVisible())
        main.tick();
    advanced.tick();
    if (wheelGesture && juce::Time::getMillisecondCounterHiRes() - lastWheelMs > 400.0)
    {
        wheelGesture = false;
        proc.history.endGesture();
    }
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
