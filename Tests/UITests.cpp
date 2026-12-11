#include <catch2/catch_test_macros.hpp>
#include "TestHelpers.h"
#include "PluginEditor.h"

using namespace testutil;

namespace
{
juce::File snapshotDir()
{
    auto d = juce::File::getCurrentWorkingDirectory().getChildFile ("build/ui-snapshots");
    d.createDirectory();
    return d;
}

void savePng (juce::Component& c, const juce::String& name, float scale)
{
    const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    auto f = snapshotDir().getChildFile (name + ".png");
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat().writeImageToStream (img, os);
}

// Runs audio through the processor while ticking the editor, so meters,
// goniometer and spectrum have content.
void feed (ColossusAudioProcessor& p, ColossusAudioProcessorEditor& ed, double seconds)
{
    const double fs = 48000.0;
    auto src = mixSum (pad (fs, seconds), drumLoop (fs, seconds));
    juce::MidiBuffer midi;
    const int block = 512;
    juce::AudioBuffer<float> buf (2, block);
    for (int pos = 0; pos + block <= src.getNumSamples(); pos += block)
    {
        for (int ch = 0; ch < 2; ++ch)
            buf.copyFrom (ch, 0, src, ch, pos, block);
        p.processBlock (buf, midi);
        if ((pos / block) % 3 == 0)
            ed.tickForTest();
    }
}
} // namespace

TEST_CASE ("Editor builds, scales aspect-locked and renders every page", "[ui]")
{
    ColossusAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    setParams (p, { { "m_size", 72.0f }, { "m_width", 35.0f }, { "m_density", 20.0f }, { "mo_s1_src", 1.0f }, { "mo_s1_dst", 7.0f },
                    { "mo_s1_amt", 40.0f }, { "mo_on", 1.0f } });
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto* ed = dynamic_cast<ColossusAudioProcessorEditor*> (base.get());
    REQUIRE (ed != nullptr);

    for (int w : { 672, 1120, 1680, 2240 })
    {
        ed->setSize (w, w * ColossusAudioProcessorEditor::kBaseH / ColossusAudioProcessorEditor::kBaseW);
        CHECK (std::abs ((double) ed->getWidth() / ed->getHeight() - 1.6) < 0.01);
    }
    ed->setSize (1120, 700);
    feed (p, *ed, 3.0);
    savePng (*ed, "main_1x", 1.0f);
    savePng (*ed, "main_2x", 2.0f);
    ed->showPage (1);
    juce::Image sheet (juce::Image::RGB, 1120, 1400, true);
    {
        juce::Graphics sg (sheet);
        for (int t = 0; t < colossus::ui::AdvancedPage::kNumTabs; ++t)
        {
            ed->getAdvancedPage().showTab (t);
            ed->tickForTest();
            savePng (*ed, "advanced_" + juce::String (t), 1.0f);
            if (t < 8)
                sg.drawImage (ed->createComponentSnapshot (ed->getLocalBounds(), true, 0.5f), (t % 2) * 560, (t / 2) * 350, 560, 350, 0, 0, 560, 350);
        }
    }
    {
        auto f = snapshotDir().getChildFile ("advanced_sheet.png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (sheet, os);
    }
    ed->showPage (0);
    p.releaseResources();
}

TEST_CASE ("Presets: factory load, user save / load round trip, A/B and undo", "[ui][presets]")
{
    ColossusAudioProcessor p;
    auto& pm = p.presets;
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("colossus_preset_test");
    tmp.deleteRecursively();
    pm.setUserFolder (tmp);
    auto* size = p.apvts.getParameter ("m_size");
    auto* decay = p.apvts.getParameter ("s_decay");

    // user preset round trip
    size->setValueNotifyingHost (size->convertTo0to1 (83.0f));
    decay->setValueNotifyingHost (decay->convertTo0to1 (7.5f));
    REQUIRE (pm.saveUser ("My Abyss"));
    CHECK (pm.currentName() == "My Abyss");
    pm.loadInit();
    CHECK (std::abs (p.apvts.getRawParameterValue ("m_size")->load() - 40.0f) < 1.0e-3f);
    const auto list = pm.entries();
    REQUIRE (list.size() >= 1);
    CHECK (list.getLast().category == "User");
    pm.load (list.getLast());
    CHECK (std::abs (p.apvts.getRawParameterValue ("m_size")->load() - 83.0f) < 1.0e-3f);
    CHECK (std::abs (p.apvts.getRawParameterValue ("s_decay")->load() - 7.5f) < 1.0e-2f);
    CHECK (! pm.isModified());

    // undo the load -> Init state; redo -> back
    p.history.undo();
    CHECK (std::abs (p.apvts.getRawParameterValue ("m_size")->load() - 40.0f) < 1.0e-3f);
    p.history.redo();
    CHECK (std::abs (p.apvts.getRawParameterValue ("m_size")->load() - 83.0f) < 1.0e-3f);

    // gesture undo
    p.history.beginGesture();
    size->setValueNotifyingHost (size->convertTo0to1 (10.0f));
    p.history.endGesture();
    CHECK (pm.isModified());
    p.history.undo();
    CHECK (std::abs (p.apvts.getRawParameterValue ("m_size")->load() - 83.0f) < 1.0e-3f);

    // A/B: B starts as a copy of A; edits on B do not touch A
    pm.selectSlot (1);
    size->setValueNotifyingHost (size->convertTo0to1 (5.0f));
    pm.selectSlot (0);
    CHECK (std::abs (p.apvts.getRawParameterValue ("m_size")->load() - 83.0f) < 1.0e-3f);
    pm.selectSlot (1);
    CHECK (std::abs (p.apvts.getRawParameterValue ("m_size")->load() - 5.0f) < 1.0e-3f);

    // factory presets: every entry loads and names itself
    for (auto& e : pm.entries())
        if (e.factoryIndex >= 0)
        {
            pm.load (e);
            CHECK (pm.currentName() == e.name);
        }
    tmp.deleteRecursively();
}
