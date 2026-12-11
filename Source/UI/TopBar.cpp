#include "TopBar.h"
#include "PluginProcessor.h"

namespace colossus::ui
{
namespace
{
constexpr int kY = 14, kH = 40;

// Factory presets carry their category; anything else that has a name is the user's.
juce::String categoryOf (const juce::String& presetName)
{
    if (presetName == "Init")
        return "DEFAULT";
    for (const auto& fp : factoryPresets())
        if (presetName == fp.name)
            return juce::String (fp.category).toUpperCase();
    return "USER";
}
} // namespace

// The preset on show: category above, name below; a click opens the browser.
class TopBar::PresetButton final : public juce::Button
{
public:
    PresetButton() : juce::Button ("Presets") {}

    void set (const juce::String& newName, const juce::String& newCategory, bool nowModified)
    {
        if (newName == name && newCategory == category && nowModified == modified)
            return;
        name = newName;
        category = newCategory;
        modified = nowModified;
        repaint();
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool open = getToggleState();
        auto fill = open ? col::ridge : col::stone;
        if (over)
            fill = fill.brighter (0.08f);
        if (down)
            fill = fill.brighter (0.14f);
        fillSlab (g, r, fill);
        if (open)
        {
            g.setColour (col::sun);
            g.drawRect (r, 1.0f);
        }
        g.setFont (label (10.5f, 0.2f));
        g.setColour (col::ash.brighter (0.4f));
        drawCaps (g, category, { 14.0f, 5.0f, r.getWidth() - 60.0f, 13.0f }, juce::Justification::centredLeft);
        if (modified)
        {
            g.setColour (col::sun);
            drawCaps (g, "EDITED", { r.getRight() - 110.0f, 5.0f, 72.0f, 13.0f }, juce::Justification::centredRight);
        }
        g.setFont (body (16.0f, 2));
        g.setColour (col::bone);
        g.drawText (name, juce::Rectangle<float> (14.0f, 17.0f, r.getWidth() - 52.0f, 20.0f), juce::Justification::centredLeft, true);
        drawGlyph (g, Glyph::chevron, juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ r.getRight() - 20.0f, r.getCentreY() }),
                   over || open ? col::bone : col::fog, 1.6f);
    }

private:
    juce::String name, category;
    bool modified = false;
};

TopBar::TopBar (ColossusAudioProcessor& p)
    : proc (p), preset (std::make_unique<PresetButton>()), power (p.apvts, P::bypass, "ACTIVE", "BYPASSED", true)
{
    setOpaque (true);
    for (auto* c : std::initializer_list<juce::Component*> { &prev, preset.get(), &next, &save, &slotA, &slotB, &copy, &undo, &redo, &power })
        addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &saveName, &saveOk, &saveCancel })
        addChildComponent (c);

    prev.setTooltip ("PREVIOUS PRESET");
    next.setTooltip ("NEXT PRESET");
    preset->setTooltip ("PRESETS  |  open the browser: ten factory categories and your own  |  EDITED marks unsaved changes");
    save.setTooltip ("SAVE  |  store the current settings as a user preset");
    slotA.setTooltip ("A  |  compare: settings slot A");
    slotB.setTooltip ("B  |  compare: settings slot B (starts as a copy of A)");
    copy.setTooltip ("COPY  |  copy the active compare slot to the other one");
    undo.setTooltip ("UNDO  |  every drag, preset load, A / B switch and impulse load is one step");
    redo.setTooltip ("REDO");
    power.setTooltip ("POWER  |  bypass the whole plug-in: latency-compensated and click-free");

    prev.onClick = [this] { proc.presets.step (-1); };
    next.onClick = [this] { proc.presets.step (1); };
    preset->onClick = [this] {
        if (onBrowse)
            onBrowse();
    };
    save.onClick = [this] { beginSave(); };
    slotA.onClick = [this] { proc.presets.selectSlot (0); };
    slotB.onClick = [this] { proc.presets.selectSlot (1); };
    copy.onClick = [this] { proc.presets.copyActiveToOther(); };
    undo.onClick = [this] { proc.history.undo(); };
    redo.onClick = [this] { proc.history.redo(); };

    saveName.setFont (body (16.0f, 1));
    saveName.setJustification (juce::Justification::centredLeft);
    saveName.setIndents (12, 0);
    saveName.setTextToShowWhenEmpty ("Name this preset", col::ash);
    saveName.onReturnKey = [this] { endSave (true); };
    saveName.onEscapeKey = [this] { endSave (false); };
    saveOk.onClick = [this] { endSave (true); };
    saveCancel.onClick = [this] { endSave (false); };
    saveOk.setTooltip ("SAVE  |  writes a .colossuspreset file to your preset folder");
    tick();
}

TopBar::~TopBar() = default;

void TopBar::setBrowserOpen (bool open)
{
    preset->setToggleState (open, juce::dontSendNotification);
}

void TopBar::beginSave()
{
    saving = true;
    const auto current = proc.presets.currentName();
    saveName.setText (current == "Init" ? juce::String() : current, false);
    for (auto* c : std::initializer_list<juce::Component*> { &saveName, &saveOk, &saveCancel })
        c->setVisible (true);
    for (auto* c : std::initializer_list<juce::Component*> { &prev, preset.get(), &next, &save })
        c->setVisible (false);
    saveName.grabKeyboardFocus();
    saveName.selectAll();
}

void TopBar::endSave (bool commit)
{
    if (! saving)
        return;
    saving = false;
    const auto name = saveName.getText().trim();
    for (auto* c : std::initializer_list<juce::Component*> { &saveName, &saveOk, &saveCancel })
        c->setVisible (false);
    for (auto* c : std::initializer_list<juce::Component*> { &prev, preset.get(), &next, &save })
        c->setVisible (true);
    if (commit && name.isNotEmpty() && proc.presets.saveUser (name) && onSaved)
        onSaved();
}

void TopBar::tick()
{
    const auto name = proc.presets.currentName();
    if (name != shownName)
    {
        shownName = name;
        shownCategory = categoryOf (name);
    }
    preset->set (name, shownCategory, proc.presets.isModified());
    undo.setEnabled (proc.history.canUndo());
    redo.setEnabled (proc.history.canRedo());
    slotA.setToggleState (proc.presets.activeSlot() == 0, juce::dontSendNotification);
    slotB.setToggleState (proc.presets.activeSlot() == 1, juce::dontSendNotification);
}

void TopBar::resized()
{
    int x = getWidth() - lay::edge;
    auto place = [&] (juce::Component& c, int w, int gap) {
        x -= w;
        c.setBounds (x, kY, w, kH);
        x -= gap;
    };
    place (power, 152, 20);
    place (redo, 40, 4);
    place (undo, 40, 20);
    place (copy, 64, 4);
    place (slotB, 40, 4);
    place (slotA, 40, 28);
    place (save, 70, 8);
    place (next, 40, 4);
    place (*preset, 380, 4);
    place (prev, 40, 0);

    // the inline name field takes the preset's place
    saveName.setBounds (prev.getX(), kY, 356, kH);
    saveOk.setBounds (saveName.getRight() + 8, kY, 84, kH);
    saveCancel.setBounds (saveOk.getRight() + 4, kY, 92, kH);
}

void TopBar::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    juce::ColourGradient bed (juce::Colour (0xff121214), 0.0f, 0.0f, col::basalt, 0.0f, r.getBottom(), false);
    g.setGradientFill (bed);
    g.fillRect (r);
    g.setColour (col::seam);
    g.fillRect (0.0f, r.getBottom() - 1.0f, r.getWidth(), 1.0f);

    // the mark: twin slabs under twin suns, then the name, its number and its maker
    drawMark (g, { (float) lay::edge, 15.0f, 20.0f, 38.0f }, col::bone, col::sun);
    const auto word = display (46.0f, 0.05f);
    const float wx = (float) lay::edge + 34.0f, ww = stringWidth (word, "COLOSSUS");
    g.setFont (word);
    g.setColour (col::bone);
    drawCaps (g, "COLOSSUS", { wx, 10.0f, ww + 8.0f, 48.0f }, juce::Justification::centredLeft);

    const juce::Rectangle<float> box (wx + ww + 14.0f, 18.0f, 44.0f, 32.0f);
    g.setColour (col::sun);
    g.drawRect (box, 1.5f);
    g.setFont (display (30.0f, 0.04f));
    drawCaps (g, "01", box.translated (1.0f, 0.0f));

    g.setColour (col::seam.brighter (0.3f));
    g.fillRect (box.getRight() + 16.0f, 22.0f, 1.0f, 24.0f);
    g.setFont (body (16.0f, 2));
    g.setColour (col::fog);
    g.drawText ("iisben", juce::Rectangle<float> (box.getRight() + 32.0f, 22.0f, 80.0f, 24.0f), juce::Justification::centredLeft, false);
}
} // namespace colossus::ui
