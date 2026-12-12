#include <set>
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

// Runs audio through the processor while ticking the editor, so the stereo
// field, the spectrum and the level columns have content.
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

// Every control tags itself with the key of the parameter it edits.
void collectParams (juce::Component& c, std::set<juce::String>& keys)
{
    if (const auto* key = c.getProperties().getVarPointer ("param"))
        keys.insert (key->toString());
    for (auto* child : c.getChildren())
        collectParams (*child, keys);
}

template <typename T>
T* findControl (juce::Component& c, const juce::String& key)
{
    if (c.getProperties()["param"].toString() == key)
        if (auto* t = dynamic_cast<T*> (&c))
            return t;
    for (auto* child : c.getChildren())
        if (auto* t = findControl<T> (*child, key))
            return t;
    return nullptr;
}
} // namespace

TEST_CASE ("Editor builds, scales aspect-locked and renders every view", "[ui]")
{
    ColossusAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    {
        // what a new instance looks like
        std::unique_ptr<juce::AudioProcessorEditor> fresh (p.createEditor());
        auto* first = dynamic_cast<ColossusAudioProcessorEditor*> (fresh.get());
        REQUIRE (first != nullptr);
        first->setSize (ColossusAudioProcessorEditor::kBaseW, ColossusAudioProcessorEditor::kBaseH);
        feed (p, *first, 2.0);
        savePng (*first, "monument_default", 1.0f);
    }
    setParams (p, { { "m_size", 72.0f }, { "m_width", 45.0f }, { "m_depth", 30.0f }, { "m_weight", 55.0f }, { "m_density", 35.0f },
                    { "m_air", 60.0f }, { "m_motion", 25.0f }, { "mo_s1_src", 1.0f }, { "mo_s1_dst", 7.0f }, { "mo_s1_amt", 40.0f },
                    { "mo_on", 1.0f }, { "im_on", 1.0f } });
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto* ed = dynamic_cast<ColossusAudioProcessorEditor*> (base.get());
    REQUIRE (ed != nullptr);

    const int W = ColossusAudioProcessorEditor::kBaseW, H = ColossusAudioProcessorEditor::kBaseH;
    for (int w : { 1008, 1152, 1440, 2160, 2880 })
    {
        ed->setSize (w, w * H / W);
        CHECK (std::abs ((double) ed->getWidth() / ed->getHeight() - 1.6) < 0.01);
    }
    ed->setSize (W, H);

    // the monument, mid-way
    feed (p, *ed, 3.0);
    savePng (*ed, "monument_1x", 1.0f);
    savePng (*ed, "monument_2x", 2.0f);

    // paint cost of a whole frame (every component, not just the animated stage)
    {
        const int frames = 20;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < frames; ++i)
        {
            ed->tickForTest();
            (void) ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        }
        const double ms = (juce::Time::getMillisecondCounterHiRes() - t0) / frames;
        WARN ("whole-window repaint at 100 %: " << ms << " ms");
        CHECK (ms < 60.0);

        // what actually repaints 30 times a second while audio runs: the stage above the ground
        const juce::Rectangle<int> stage (colossus::ui::lay::stageX, colossus::ui::lay::siteY, colossus::ui::lay::stageW, colossus::ui::lay::ground + 24);
        for (float scale : { 1.0f, 2.0f })
        {
            const double t1 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < frames; ++i)
            {
                ed->tickForTest();
                (void) ed->createComponentSnapshot (stage, true, scale);
            }
            WARN ("animated stage repaint at " << scale << "x: " << (juce::Time::getMillisecondCounterHiRes() - t1) / frames << " ms");
        }
    }

    // at rest: nothing engaged
    setParams (p, { { "m_size", 8.0f }, { "m_width", 0.0f }, { "m_depth", 0.0f }, { "m_weight", 0.0f }, { "m_density", 0.0f },
                    { "m_air", 0.0f }, { "m_motion", 0.0f } });
    feed (p, *ed, 1.5);
    savePng (*ed, "monument_untouched", 1.0f);

    // everything up: taller than the frame
    setParams (p, { { "m_size", 100.0f }, { "m_width", 100.0f }, { "m_depth", 80.0f }, { "m_weight", 100.0f }, { "m_density", 100.0f },
                    { "m_air", 100.0f }, { "m_motion", 70.0f }, { "s_freeze", 0.0f } });
    feed (p, *ed, 2.5);
    savePng (*ed, "monument_colossal", 1.0f);

    // half dry, then bypassed and frozen
    setParams (p, { { "m_size", 55.0f }, { "m_width", 30.0f }, { "mix", 35.0f } });
    feed (p, *ed, 1.5);
    savePng (*ed, "monument_mix", 1.0f);
    setParams (p, { { "mix", 100.0f }, { "s_freeze", 1.0f } });
    feed (p, *ed, 1.5);
    savePng (*ed, "monument_frozen", 1.0f);
    setParams (p, { { "s_freeze", 0.0f }, { "bypass", 1.0f } });
    feed (p, *ed, 1.0);
    savePng (*ed, "monument_bypassed", 1.0f);
    setParams (p, { { "bypass", 0.0f }, { "m_size", 72.0f }, { "m_width", 45.0f } });
    feed (p, *ed, 1.5);

    // smallest window
    ed->setSize (1008, 630);
    ed->tickForTest();
    savePng (*ed, "monument_70pct", 1.0f);
    ed->setSize (W, H);

    // every module page
    for (int m = 0; m < colossus::ui::kNumModules; ++m)
    {
        ed->showView (m);
        CHECK (ed->currentView() == m);
        feed (p, *ed, 0.25);
        savePng (*ed, "page_" + juce::String (m) + "_" + juce::String (colossus::ui::modules()[(size_t) m].name).toLowerCase(), 1.0f);
    }

    // the preset browser lies over whatever view is current
    ed->showPresets (true);
    ed->tickForTest();
    savePng (*ed, "presets", 1.0f);
    ed->showPresets (false);
    CHECK (ed->currentView() == colossus::ui::kNumModules - 1);
    ed->showView (-1);
    CHECK (ed->currentView() == -1);
    p.releaseResources();
}

TEST_CASE ("Every parameter has a control, and controls write undoable values", "[ui]")
{
    ColossusAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto* ed = dynamic_cast<ColossusAudioProcessorEditor*> (base.get());
    REQUIRE (ed != nullptr);

    // open every view once so its controls exist, then look for each parameter
    for (int m = 0; m < colossus::ui::kNumModules; ++m)
        ed->showView (m);
    ed->showView (-1);
    std::set<juce::String> keys;
    collectParams (*ed, keys);
    for (int i = 0; i < colossus::kNumParams; ++i)
    {
        const juce::String key (colossus::spec ((colossus::P) i).key);
        INFO ("parameter without a control: " << key);
        CHECK (keys.count (key) == 1);
    }

    // SIZE on the monument: set, reset (double-click path) and undo
    auto* size = findControl<colossus::ui::ParamControl> (*ed, "m_size");
    REQUIRE (size != nullptr);
    auto sizeNow = [&] { return p.apvts.getRawParameterValue ("m_size")->load(); };
    p.history.beginGesture();
    size->setPlain (83.0f);
    p.history.endGesture();
    CHECK (std::abs (sizeNow() - 83.0f) < 1.0e-3f);
    size->resetToDefault();
    CHECK (std::abs (sizeNow() - 40.0f) < 1.0e-3f);
    p.history.undo();
    CHECK (std::abs (sizeNow() - 83.0f) < 1.0e-3f);
    p.history.undo();
    CHECK (std::abs (sizeNow() - 40.0f) < 1.0e-3f);

    // a typed value on a module page row is one undo step
    auto* decay = findControl<colossus::ui::ParamControl> (*ed, "s_decay");
    REQUIRE (decay != nullptr);
    decay->setFromText ("7.5");
    CHECK (std::abs (p.apvts.getRawParameterValue ("s_decay")->load() - 7.5f) < 1.0e-2f);
    p.history.undo();
    CHECK (std::abs (p.apvts.getRawParameterValue ("s_decay")->load() - 2.8f) < 1.0e-2f);
    p.releaseResources();
}

TEST_CASE ("The Impulse menu: in order, and every line selects the space it names", "[ui][conv]")
{
    ColossusAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto* ed = dynamic_cast<ColossusAudioProcessorEditor*> (base.get());
    REQUIRE (ed != nullptr);
    for (int m = 0; m < colossus::ui::kNumModules; ++m)
        ed->showView (m);
    auto* row = findControl<colossus::ui::ChoiceRow> (*ed, "c_ir");
    REQUIRE (row != nullptr);
    juce::ComboBox* box = nullptr;
    for (auto* child : row->getChildren())
        if (auto* b = dynamic_cast<juce::ComboBox*> (child))
            box = b;
    REQUIRE (box != nullptr);
    auto* param = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter ("c_ir"));
    REQUIRE (param != nullptr);
    REQUIRE (box->getNumItems() == param->choices.size());
    CHECK (box->getItemText (0) == "Covered Slip");
    CHECK (box->getItemText (box->getNumItems() - 1) == "User");
    for (int i = box->getNumItems(); --i >= 0;)
    {
        const juce::String name = box->getItemText (i);
        box->setSelectedItemIndex (i, juce::sendNotificationSync);   // a pick in the menu
        CHECK (param->getCurrentChoiceName() == name);
        param->setValueNotifyingHost (param->convertTo0to1 ((float) ((param->getIndex() + 1) % param->choices.size())));   // the host moves it
        CHECK (box->getText() == param->getCurrentChoiceName());
    }
    p.releaseResources();
}

// Hidden: a paint loop to profile ("[.uibench]").
TEST_CASE ("Stage paint loop", "[.uibench]")
{
    ColossusAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    setParams (p, { { "m_size", 72.0f }, { "m_width", 45.0f }, { "m_depth", 30.0f }, { "m_weight", 55.0f }, { "m_density", 35.0f },
                    { "m_air", 60.0f }, { "m_motion", 25.0f } });
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto* ed = dynamic_cast<ColossusAudioProcessorEditor*> (base.get());
    REQUIRE (ed != nullptr);
    ed->setSize (ColossusAudioProcessorEditor::kBaseW, ColossusAudioProcessorEditor::kBaseH);
    feed (p, *ed, 2.0);
    const juce::Rectangle<int> stage (colossus::ui::lay::stageX, colossus::ui::lay::siteY, colossus::ui::lay::stageW, colossus::ui::lay::ground + 24);
    const float scale = juce::SystemStats::getEnvironmentVariable ("UIBENCH_SCALE", "1").getFloatValue();
    const int frames = 400;
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < frames; ++i)
    {
        if (i % 8 == 0)
            feed (p, *ed, 0.05);
        ed->tickForTest();
        (void) ed->createComponentSnapshot (stage, true, scale);
    }
    WARN ("stage frame at " << scale << "x: " << (juce::Time::getMillisecondCounterHiRes() - t0) / frames << " ms");
    p.releaseResources();
}

// A synthetic pointer: delivers press / drag / release to whatever component lies
// at a point of the editor, then to the editor's own listener, in JUCE's order
// (the component first, then its listeners, a double-click after the release).
struct Pointer
{
    explicit Pointer (ColossusAudioProcessorEditor& e) : ed (e) {}

    juce::MouseEvent event (juce::Point<float> at, juce::ModifierKeys mods, int clicks, bool dragged) const
    {
        return { juce::Desktop::getInstance().getMainMouseSource(), target->getLocalPoint (&ed, at), mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, target, target,
                 juce::Time::getCurrentTime(), target->getLocalPoint (&ed, down), downTime, clicks, dragged };
    }
    void press (juce::Point<float> at, int clicks = 1, juce::ModifierKeys mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier))
    {
        target = ed.getComponentAt (at.toInt());
        REQUIRE (target != nullptr);
        down = at;
        downTime = juce::Time::getCurrentTime();
        held = mods;
        moved = false;
        numClicks = clicks;
        const auto e = event (at, held, numClicks, false);
        target->mouseDown (e);
        ed.mouseDown (e.getEventRelativeTo (&ed));
    }
    void dragTo (juce::Point<float> at)
    {
        moved = true;
        target->mouseDrag (event (at, held, numClicks, true));
    }
    void release (juce::Point<float> at)
    {
        const auto e = event (at, held, numClicks, moved);
        target->mouseUp (e);
        ed.mouseUp (e.getEventRelativeTo (&ed));
        if (numClicks >= 2)
            target->mouseDoubleClick (e);
    }
    void drag (juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier))
    {
        press (from, 1, mods);
        for (int i = 1; i <= 8; ++i)
            dragTo (from + (to - from) * ((float) i / 8.0f));
        release (to);
    }
    void click (juce::Point<float> at)
    {
        press (at);
        release (at);
    }
    void doubleClick (juce::Point<float> at)
    {
        click (at);
        press (at, 2);
        release (at);
    }

    ColossusAudioProcessorEditor& ed;
    juce::Component* target = nullptr;
    juce::Point<float> down;
    juce::Time downTime;
    juce::ModifierKeys held;
    int numClicks = 1;
    bool moved = false;
};

TEST_CASE ("Pointer: what is under it, drags, resets, stones and their undo steps", "[ui][interaction]")
{
    ColossusAudioProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto* ed = dynamic_cast<ColossusAudioProcessorEditor*> (base.get());
    REQUIRE (ed != nullptr);
    ed->setSize (ColossusAudioProcessorEditor::kBaseW, ColossusAudioProcessorEditor::kBaseH);
    ed->setVisible (true);   // not on a desktop, but hit-testing asks for the flag
    ed->tickForTest();

    auto value = [&] (const char* key) { return p.apvts.getRawParameterValue (key)->load(); };
    auto keyAt = [&] (int x, int y) {
        for (auto* c = ed->getComponentAt (x, y); c != nullptr; c = c->getParentComponent())
            if (c->getProperties().contains ("param"))
                return c->getProperties()["param"].toString();
        return juce::String();
    };

    // every control is where it is drawn (window coordinates at 100 %)
    CHECK (keyAt (720, 368) == "m_size");    // the monument
    CHECK (keyAt (560, 230) == "m_size");    // the dial and the readouts are part of the stage
    CHECK (keyAt (152, 468) == "m_width");
    CHECK (keyAt (252, 468) == "m_depth");
    CHECK (keyAt (352, 468) == "m_weight");
    CHECK (keyAt (1088, 468) == "m_density");
    CHECK (keyAt (1188, 468) == "m_air");
    CHECK (keyAt (1288, 468) == "m_motion");
    CHECK (keyAt (152, 730) == "m_width");   // a pillar's caption drags it too
    CHECK (keyAt (640, 726) == "mix");
    CHECK (keyAt (950, 726) == "s_freeze");
    CHECK (keyAt (48, 703) == "in_trim");
    CHECK (keyAt (1392, 703) == "out_gain");
    CHECK (keyAt (1340, 34) == "bypass");

    Pointer ptr (*ed);

    // SIZE: 560 px of drag is the whole range
    ptr.drag ({ 720.0f, 400.0f }, { 720.0f, 288.0f });
    CHECK (std::abs (value ("m_size") - 60.0f) < 0.3f);
    ptr.drag ({ 720.0f, 300.0f }, { 720.0f, 356.0f }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier));
    CHECK (std::abs (value ("m_size") - 59.0f) < 0.3f);   // Shift: a tenth of the travel
    p.history.undo();
    CHECK (std::abs (value ("m_size") - 60.0f) < 0.3f);
    p.history.undo();
    CHECK (std::abs (value ("m_size") - 40.0f) < 0.3f);
    p.history.redo();
    CHECK (std::abs (value ("m_size") - 60.0f) < 0.3f);

    // a pillar rises with the pointer: its travel is the pillar's full height
    const float travel = (float) (colossus::ui::lay::ground - colossus::ui::lay::pillarTop);
    ptr.drag ({ 152.0f, 640.0f }, { 152.0f, 640.0f - travel * 0.5f });
    CHECK (std::abs (value ("m_width") - 50.0f) < 0.3f);
    ptr.drag ({ 1188.0f, 640.0f }, { 1188.0f, 640.0f - travel * 0.25f });
    CHECK (std::abs (value ("m_air") - 25.0f) < 0.3f);
    ptr.drag ({ 1188.0f, 500.0f }, { 1188.0f, 900.0f });   // dragged past the ground: stops at 0
    CHECK (value ("m_air") == 0.0f);

    // the mix bar runs left to right
    ptr.drag ({ 760.0f, 726.0f }, { 660.0f, 726.0f });
    CHECK (value ("mix") < 80.0f);
    CHECK (value ("mix") > 50.0f);

    // double-click resets, as one undo step
    ptr.doubleClick ({ 152.0f, 500.0f });
    CHECK (value ("m_width") == 0.0f);
    p.history.undo();
    CHECK (std::abs (value ("m_width") - 50.0f) < 0.3f);
    ptr.doubleClick ({ 720.0f, 400.0f });
    CHECK (std::abs (value ("m_size") - 40.0f) < 1.0e-3f);

    // the foundation: a stone's power mark switches the module, its body opens the page
    const bool weightOn = value ("w_on") > 0.5f;
    ptr.click ({ 179.0f, 832.0f });
    CHECK ((value ("w_on") > 0.5f) != weightOn);
    CHECK (ed->currentView() == -1);
    p.history.undo();
    CHECK ((value ("w_on") > 0.5f) == weightOn);
    ptr.click ({ 240.0f, 832.0f });
    CHECK (ed->currentView() == 0);
    ptr.click ({ 752.0f, 832.0f });
    CHECK (ed->currentView() == 4);
    ptr.click ({ 752.0f, 832.0f });   // the open page's stone again: back to the monument
    CHECK (ed->currentView() == -1);
    ptr.click ({ 1380.0f, 832.0f });
    CHECK (ed->currentView() == colossus::ui::kModPage);
    ptr.click ({ 100.0f, 832.0f });
    CHECK (ed->currentView() == -1);

    // a module page row: drag along the bar, then reset
    ed->showView (4);
    auto* decay = findControl<colossus::ui::ParamControl> (*ed, "s_decay");
    REQUIRE (decay != nullptr);
    const auto row = ed->getLocalArea (decay, decay->getLocalBounds()).toFloat();
    CHECK (keyAt ((int) row.getCentreX(), (int) row.getCentreY()) == "s_decay");
    const float before = value ("s_decay");
    ptr.drag ({ row.getX() + 40.0f, row.getCentreY() }, { row.getX() + 140.0f, row.getCentreY() });
    CHECK (value ("s_decay") > before);
    p.history.undo();
    CHECK (std::abs (value ("s_decay") - before) < 1.0e-3f);
    ed->showView (-1);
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
