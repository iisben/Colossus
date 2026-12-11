#include "MainPage.h"
#include "PluginProcessor.h"

namespace colossus::ui
{
MainPage::MainPage (ColossusAudioProcessor& p)
    : proc (p),
      size (p.apvts, P::mSize, KnobStyle::Giant),
      scope (p.meters),
      corr (p.meters),
      spectrum (p.meters, [&p] { return p.getSampleRate(); }),
      levels (p.meters),
      freeze (p.apvts, P::sFreeze, "FREEZE"),
      impact (p.apvts, P::imOn, "IMPACT")
{
    addAndMakeVisible (size);
    size.slider.setTooltip ("SIZE: 0 = untouched, 40 = the Advanced settings, 100 = colossal");
    const std::pair<P, const char*> mk[] = { { P::mWidth, "Width" }, { P::mDepth, "Depth" }, { P::mWeight, "Weight" }, { P::mDensity, "Density" },
                                             { P::mAir, "Air" }, { P::mMotion, "Motion" }, { P::mix, "Mix" } };
    for (auto [param, label] : mk)
    {
        macros.push_back (std::make_unique<ParamKnob> (p.apvts, param, KnobStyle::Macro, label));
        addAndMakeVisible (*macros.back());
    }
    for (auto* c : { (juce::Component*) &scope, (juce::Component*) &corr, (juce::Component*) &spectrum, (juce::Component*) &levels,
                     (juce::Component*) &freeze, (juce::Component*) &impact })
        addAndMakeVisible (c);
    const std::pair<P, const char*> mods[] = { { P::wOn, "WEIGHT" }, { P::tOn, "THICK" }, { P::lOn, "LOUD" }, { P::wdOn, "WIDTH" },
                                               { P::sOn, "SPACE" }, { P::tmOn, "TIME" }, { P::moOn, "MOTION" }, { P::sfOn, "SAFETY" } };
    for (auto [param, label] : mods)
    {
        chips.emplace_back (param, std::make_unique<ModuleChip> (p.apvts, param, label));
        addAndMakeVisible (*chips.back().second);
    }
}

bool MainPage::engagedByMacro (P module) const
{
    auto v = [this] (P q) { return proc.apvts.getRawParameterValue (spec (q).key)->load(); };
    const bool size = v (P::mSize) > 40.0f, wid = v (P::mWidth) > 0.0f, depth = v (P::mDepth) > 0.0f, wgt = v (P::mWeight) > 0.0f,
               dens = v (P::mDensity) > 0.0f, air = v (P::mAir) > 0.0f, mot = v (P::mMotion) > 0.0f;
    const bool braam = v (P::imOn) > 0.5f && v (P::imBraam) > 0.5f;
    switch (module)
    {
        case P::wOn:  return size || wgt;
        case P::tOn:  return wid || dens || air || braam;
        case P::lOn:  return dens;
        case P::wdOn: return size || wid;
        case P::sOn:  return size || depth || braam;
        case P::moOn: return mot;
        default:      return false;
    }
}

void MainPage::tick()
{
    scope.tick();
    corr.tick();
    spectrum.tick();
    levels.tick();
    for (auto& [param, chip] : chips)
        chip->setEngagedByMacro (engagedByMacro (param));
    if (proc.meters.impactFlash.exchange (0.0f) > 0.0f)
        impactGlow = 1.0f;
    else
        impactGlow *= 0.88f;
    if (impactGlow > 0.01f)
        repaint (impact.getBounds().expanded (14));
}

void MainPage::resized()
{
    cardField = { 24, 12, 300, 340 };
    cardSpectrum = { 796, 12, 300, 200 };
    cardLevels = { 796, 224, 300, 128 };
    cardMacros = { 24, 366, 1072, 196 };
    footer = { 24, 612, 1072, 24 };

    scope.setBounds (cardField.getX() + 22, cardField.getY() + 30, 256, 256);
    corr.setBounds (cardField.getX() + 14, cardField.getBottom() - 46, cardField.getWidth() - 28, 34);
    spectrum.setBounds (cardSpectrum.reduced (12).withTrimmedTop (18));
    levels.setBounds (cardLevels.reduced (12).withTrimmedTop (16));

    size.setBounds (juce::Rectangle<int> (330, 330).withCentre ({ 560, 12 + 165 }));
    freeze.setBounds (360, 322, 108, 26);
    impact.setBounds (652, 322, 108, 26);

    const int cellW = cardMacros.getWidth() / (int) macros.size();
    for (size_t i = 0; i < macros.size(); ++i)
        macros[i]->setBounds (juce::Rectangle<int> (cardMacros.getX() + (int) i * cellW, cardMacros.getY() + 30, cellW, cardMacros.getHeight() - 40)
                                  .withSizeKeepingCentre (112, cardMacros.getHeight() - 40));

    const int gap = 8, n = (int) chips.size();
    const int chipW = (cardMacros.getWidth() - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i)
        chips[(size_t) i].second->setBounds (cardMacros.getX() + i * (chipW + gap), 574, chipW, 28);
}

void MainPage::paint (juce::Graphics& g)
{
    drawCard (g, cardField.toFloat(), "Stereo Field");
    drawCard (g, cardSpectrum.toFloat(), "Spectrum");
    drawCard (g, cardLevels.toFloat(), "Levels");
    drawCard (g, cardMacros.toFloat(), "Macros");

    g.setFont (font (10.0f, 1, 0.14f));
    g.setColour (col::faint.brighter (0.25f));
    const double fs = proc.getSampleRate();
    const auto lat = fs > 0.0 ? juce::String (1000.0 * proc.getLatencySamples() / fs, 1) + " ms" : juce::String ("-");
    g.drawText ("LATENCY " + lat + "   " + juce::String (fs / 1000.0, 1) + " KHZ", footer, juce::Justification::centredLeft, false);
    g.drawText ("BENERATOR AUDIO  COLOSSUS " COLOSSUS_VERSION_STRING, footer, juce::Justification::centredRight, false);
}

void MainPage::paintOverChildren (juce::Graphics& g)
{
    if (impactGlow > 0.01f)
    {
        const auto r = impact.getBounds().toFloat();
        g.setColour (col::accentHi.withAlpha (0.55f * impactGlow));
        g.drawRoundedRectangle (r.expanded (3.0f), r.getHeight() * 0.5f + 3.0f, 2.0f);
        g.setColour (col::accent.withAlpha (0.2f * impactGlow));
        g.drawRoundedRectangle (r.expanded (7.0f), r.getHeight() * 0.5f + 7.0f, 4.0f);
    }
}
} // namespace colossus::ui
