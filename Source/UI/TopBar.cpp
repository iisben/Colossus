#include "TopBar.h"
#include "PluginProcessor.h"

namespace colossus::ui
{
TopBar::TopBar (ColossusAudioProcessor& p) : proc (p)
{
    for (auto* b : { (juce::Component*) &prev, (juce::Component*) &next, (juce::Component*) &preset, (juce::Component*) &save,
                     (juce::Component*) &slotA, (juce::Component*) &slotB, (juce::Component*) &copy, (juce::Component*) &undo,
                     (juce::Component*) &redo, (juce::Component*) &pageMain, (juce::Component*) &pageAdv, (juce::Component*) &bypass })
        addAndMakeVisible (b);
    addChildComponent (saveName);
    addChildComponent (saveOk);
    addChildComponent (saveCancel);

    prev.setTooltip ("Previous preset");
    next.setTooltip ("Next preset");
    preset.setTooltip ("Browse presets");
    save.setTooltip ("Save as a user preset");
    slotA.setTooltip ("Compare: settings A");
    slotB.setTooltip ("Compare: settings B");
    copy.setTooltip ("Copy the active compare slot to the other");
    undo.setTooltip ("Undo");
    redo.setTooltip ("Redo");
    bypass.setTooltip ("Bypass");

    prev.onClick = [this] { proc.presets.step (-1); };
    next.onClick = [this] { proc.presets.step (1); };
    preset.onClick = [this] { showPresetMenu(); };
    save.onClick = [this] { openSave(); };
    slotA.onClick = [this] { proc.presets.selectSlot (0); };
    slotB.onClick = [this] { proc.presets.selectSlot (1); };
    copy.onClick = [this] { proc.presets.copyActiveToOther(); };
    undo.onClick = [this] { proc.history.undo(); };
    redo.onClick = [this] { proc.history.redo(); };
    pageMain.onClick = [this] { setPage (0); };
    pageAdv.onClick = [this] { setPage (1); };

    bypass.setClickingTogglesState (true);
    bypass.litWhenOff = true;
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, spec (P::bypass).key, bypass);

    saveName.setFont (font (14.0f, 1));
    saveName.setJustification (juce::Justification::centredLeft);
    saveName.setIndents (8, 0);
    saveName.onReturnKey = [this] { closeSave (true); };
    saveName.onEscapeKey = [this] { closeSave (false); };
    saveOk.onClick = [this] { closeSave (true); };
    saveCancel.onClick = [this] { closeSave (false); };
    setPage (0);
}

TopBar::~TopBar() = default;

void TopBar::setPage (int page)
{
    pageMain.setToggleState (page == 0, juce::dontSendNotification);
    pageAdv.setToggleState (page == 1, juce::dontSendNotification);
    if (onPage)
        onPage (page);
}

void TopBar::showPresetMenu()
{
    const auto list = proc.presets.entries();
    juce::PopupMenu menu;
    std::map<juce::String, juce::PopupMenu> subs;
    juce::StringArray order;
    for (int i = 0; i < list.size(); ++i)
    {
        const auto& e = list.getReference (i);
        if (! order.contains (e.category))
            order.add (e.category);
        subs[e.category].addItem (i + 1, e.name, true, e.name == proc.presets.currentName());
    }
    menu.addSectionHeader ("PRESETS");
    for (auto& cat : order)
        menu.addSubMenu (cat, subs[cat]);
    menu.addSeparator();
    menu.addItem (100001, "Init (defaults)");
    menu.addItem (100002, "Save As...");
    menu.addItem (100003, "Reveal User Preset Folder");
    juce::Component::SafePointer<TopBar> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&preset).withMinimumWidth (preset.getWidth()),
                        [safe, list] (int r) {
                            if (safe == nullptr || r == 0)
                                return;
                            auto& pm = safe->proc.presets;
                            if (r == 100001)
                                pm.loadInit();
                            else if (r == 100002)
                                safe->openSave();
                            else if (r == 100003)
                            {
                                pm.getUserFolder().createDirectory();
                                pm.getUserFolder().revealToUser();
                            }
                            else if (r >= 1 && r <= list.size())
                                pm.load (list[r - 1]);
                        });
}

void TopBar::openSave()
{
    saving = true;
    saveName.setText (proc.presets.currentName() == "Init" ? juce::String() : proc.presets.currentName(), false);
    for (auto* c : { (juce::Component*) &saveName, (juce::Component*) &saveOk, (juce::Component*) &saveCancel })
        c->setVisible (true);
    for (auto* c : { (juce::Component*) &prev, (juce::Component*) &next, (juce::Component*) &preset, (juce::Component*) &save })
        c->setVisible (false);
    saveName.grabKeyboardFocus();
    saveName.selectAll();
}

void TopBar::closeSave (bool commit)
{
    if (commit && saveName.getText().trim().isNotEmpty())
        proc.presets.saveUser (saveName.getText());
    saving = false;
    for (auto* c : { (juce::Component*) &saveName, (juce::Component*) &saveOk, (juce::Component*) &saveCancel })
        c->setVisible (false);
    for (auto* c : { (juce::Component*) &prev, (juce::Component*) &next, (juce::Component*) &preset, (juce::Component*) &save })
        c->setVisible (true);
}

void TopBar::tick()
{
    const auto name = proc.presets.currentName() + (proc.presets.isModified() ? " *" : "");
    if (name != shownName)
    {
        shownName = name;
        preset.setButtonText (name);
    }
    undo.setEnabled (proc.history.canUndo());
    redo.setEnabled (proc.history.canRedo());
    slotA.setToggleState (proc.presets.activeSlot() == 0, juce::dontSendNotification);
    slotB.setToggleState (proc.presets.activeSlot() == 1, juce::dontSendNotification);
}

void TopBar::resized()
{
    const int h = 30, y = (getHeight() - h) / 2;
    // right group, laid out from the right edge
    int x = getWidth() - 24 - 30;
    bypass.setBounds (x, y, 30, h);
    pageAdv.setBounds (x -= 8 + 84, y, 84, h);
    pageMain.setBounds (x -= 2 + 52, y, 52, h);
    redo.setBounds (x -= 12 + 30, y, 30, h);
    undo.setBounds (x -= 2 + 30, y, 30, h);
    copy.setBounds (x -= 10 + 50, y, 50, h);
    slotB.setBounds (x -= 4 + 30, y, 30, h);
    slotA.setBounds (x -= 2 + 30, y, 30, h);
    // preset group ends left of A/B
    x -= 16;
    save.setBounds (x -= 56, y, 56, h);
    next.setBounds (x -= 6 + 30, y, 30, h);
    preset.setBounds (x -= 4 + 232, y, 232, h);
    prev.setBounds (x -= 4 + 30, y, 30, h);
    saveName.setBounds (prev.getX(), y, 250, h);
    saveOk.setBounds (prev.getX() + 256, y, 50, h);
    saveCancel.setBounds (prev.getX() + 312, y, 60, h);
}

void TopBar::paint (juce::Graphics& g)
{
    g.setColour (col::text);
    g.setFont (font (23.0f, 2, 0.42f));
    g.drawText ("COLOSSUS", 24, 9, 220, 26, juce::Justification::centredLeft, false);
    g.setColour (col::accent);
    g.setFont (font (8.5f, 2, 0.5f));
    g.drawText ("BENERATOR AUDIO", 25, 34, 200, 12, juce::Justification::centredLeft, false);
    g.setColour (col::line);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
}
} // namespace colossus::ui
