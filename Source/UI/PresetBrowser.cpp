#include "PresetBrowser.h"
#include "PluginProcessor.h"

namespace colossus::ui
{
namespace
{
constexpr int kCategoryH = 44, kStoneH = 46, kGridGap = 10, kGridCols = 3;
}

class PresetBrowser::CategoryButton final : public juce::Button
{
public:
    explicit CategoryButton (const juce::String& name) : juce::Button (name) {}

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool selected = getToggleState();
        if (selected)
        {
            g.setColour (col::ridge);
            g.fillRect (r);
            g.setColour (col::sun);
            g.fillRect (r.withWidth (3.0f));
        }
        else if (over)
        {
            g.setColour (col::stone);
            g.fillRect (r);
        }
        g.setFont (label (14.0f, 0.14f));
        g.setColour (selected ? col::sunHi : over ? col::bone : count > 0 ? col::fog : col::ash);
        drawCaps (g, getName().toUpperCase(), r.withTrimmedLeft (18.0f).withTrimmedRight (44.0f), juce::Justification::centredLeft);
        g.setFont (label (12.5f));
        g.setColour (selected ? col::bone : col::ash.brighter (0.3f));
        drawCaps (g, juce::String (count), r.withTrimmedRight (16.0f), juce::Justification::centredRight);
        g.setColour (col::seam.withAlpha (0.55f));
        g.fillRect (r.getX() + 12.0f, r.getBottom() - 1.0f, r.getWidth() - 24.0f, 1.0f);
    }

    int count = 0;
};

class PresetBrowser::PresetStone final : public juce::Button
{
public:
    PresetStone (const PresetManager::Entry& e, bool showCategory)
        : juce::Button (e.name), entry (e), tag (showCategory || e.factoryIndex < 0 ? e.category.toUpperCase() : juce::String())
    {
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat();
        auto fill = playing ? col::sunLo : col::stone;
        if (over)
            fill = fill.brighter (0.09f);
        if (down)
            fill = fill.brighter (0.16f);
        fillSlab (g, r, fill, ! playing);
        if (playing)
        {
            g.setColour (col::sun);
            g.drawRect (r, 1.0f);
            g.fillRect (r.withWidth (3.0f));
        }
        const auto tagFont = label (10.5f, 0.14f);
        const float tagW = tag.isEmpty() ? 0.0f : stringWidth (tagFont, tag) + 10.0f;
        g.setFont (body (15.0f, playing ? 2 : 1));
        g.setColour (playing ? col::sunHi : over ? col::bone : col::bone.withAlpha (0.86f));
        g.drawText (entry.name, r.withTrimmedLeft (16.0f).withTrimmedRight (tagW + 12.0f), juce::Justification::centredLeft, true);
        if (tag.isNotEmpty())
        {
            g.setFont (tagFont);
            g.setColour (playing ? col::sun : col::ash.brighter (0.3f));
            drawCaps (g, tag, r.withTrimmedRight (12.0f), juce::Justification::centredRight);
        }
    }

    const PresetManager::Entry entry;
    bool playing = false;

private:
    juce::String tag;
};

PresetBrowser::PresetBrowser (ColossusAudioProcessor& p) : proc (p)
{
    setOpaque (true);
    for (auto* b : { &init, &saveAs, &reveal })
        addAndMakeVisible (b);
    addAndMakeVisible (close);
    init.setTooltip ("INIT  |  every parameter back to its default  |  one undo step");
    saveAs.setTooltip ("SAVE AS  |  store the current settings as a user preset");
    reveal.setTooltip ("SHOW FOLDER  |  opens your preset folder in Finder  |  presets are plain files you can copy between machines");
    close.setTooltip ("CLOSE  |  back to where you were");
    init.onClick = [this] { proc.presets.loadInit(); };
    saveAs.onClick = [this] {
        if (onSaveAs)
            onSaveAs();
    };
    reveal.onClick = [this] {
        const auto folder = proc.presets.getUserFolder();
        if (folder.createDirectory())
            folder.revealToUser();
    };
    close.onClick = [this] {
        if (onClose)
            onClose();
    };

    categories.add ("All");
    for (const char* c : kPresetCategories)
        categories.add (c);
    categories.add ("User");
    for (int i = 0; i < categories.size(); ++i)
    {
        auto b = std::make_unique<CategoryButton> (categories[i]);
        b->onClick = [this, i] { selectCategory (i); };
        b->setTooltip (i == 0 ? juce::String ("ALL  |  every preset, factory first")
                              : categories[i] == "User" ? juce::String ("USER  |  the presets you saved")
                                                        : categories[i].toUpperCase() + "  |  factory presets");
        addAndMakeVisible (*b);
        categoryButtons.push_back (std::move (b));
    }

    view.setViewedComponent (&grid, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    refresh (true);
}

PresetBrowser::~PresetBrowser() = default;

void PresetBrowser::refresh (bool followCurrent)
{
    all = proc.presets.entries();
    playing = proc.presets.currentName();
    factoryCount = userCount = 0;
    for (auto& b : categoryButtons)
        b->count = 0;
    int target = -1;
    for (const auto& e : all)
    {
        ++(e.factoryIndex >= 0 ? factoryCount : userCount);
        const int c = categories.indexOf (e.category);
        if (c > 0)
            ++categoryButtons[(size_t) c]->count;
        if (followCurrent && target < 0 && e.name == playing)
            target = c;
    }
    categoryButtons[0]->count = all.size();
    selectCategory (target > 0 ? target : category);
}

void PresetBrowser::selectCategory (int index)
{
    category = juce::jlimit (0, categories.size() - 1, index);
    for (int i = 0; i < (int) categoryButtons.size(); ++i)
    {
        categoryButtons[(size_t) i]->setToggleState (i == category, juce::dontSendNotification);
        categoryButtons[(size_t) i]->repaint();
    }
    stones.clear();
    for (const auto& e : all)
    {
        if (category != 0 && e.category != categories[category])
            continue;
        auto stone = std::make_unique<PresetStone> (e, category == 0);
        stone->playing = e.name == playing;
        stone->setTooltip (e.name + "  |  " + e.category + (e.factoryIndex >= 0 ? " factory preset" : " preset") + "  |  click to load: the browser stays open");
        stone->onClick = [this, e] { proc.presets.load (e); };
        grid.addAndMakeVisible (*stone);
        stones.push_back (std::move (stone));
    }
    layoutGrid();
    view.setViewPosition (0, 0);
    repaint();
}

void PresetBrowser::layoutGrid()
{
    const int w = std::max (60, view.getWidth() - 14);
    const int itemW = (w - kGridGap * (kGridCols - 1)) / kGridCols;
    for (int i = 0; i < (int) stones.size(); ++i)
        stones[(size_t) i]->setBounds ((i % kGridCols) * (itemW + kGridGap), (i / kGridCols) * (kStoneH + kGridGap), itemW, kStoneH);
    const int rows = ((int) stones.size() + kGridCols - 1) / kGridCols;
    grid.setSize (w, std::max (10, rows * (kStoneH + kGridGap) - kGridGap));
}

void PresetBrowser::tick()
{
    const auto now = proc.presets.currentName();
    if (now == playing)
        return;
    playing = now;
    for (auto& s : stones)
    {
        const bool p = s->entry.name == playing;
        if (p != s->playing)
        {
            s->playing = p;
            s->repaint();
        }
    }
}

void PresetBrowser::resized()
{
    const int w = getWidth();
    close.setBounds (w - 16 - 40, 14, 40, 40);
    reveal.setBounds (close.getX() - 12 - 132, 14, 132, 40);
    saveAs.setBounds (reveal.getX() - 6 - 100, 14, 100, 40);
    init.setBounds (saveAs.getX() - 6 - 72, 14, 72, 40);
    for (int i = 0; i < (int) categoryButtons.size(); ++i)
        categoryButtons[(size_t) i]->setBounds (16, kHeaderH + 12 + i * kCategoryH, kSideW - 16, kCategoryH);
    view.setBounds (kSideW + 22, kHeaderH + 12, w - kSideW - 28, getHeight() - kHeaderH - 22);
    layoutGrid();
}

void PresetBrowser::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.fillAll (col::basalt);
    juce::ColourGradient band (juce::Colour (0xff151518), 0.0f, 0.0f, col::basalt, 0.0f, (float) kHeaderH, false);
    g.setGradientFill (band);
    g.fillRect (r.withHeight ((float) kHeaderH));
    g.setColour (col::seam);
    g.fillRect (0.0f, (float) kHeaderH - 1.0f, r.getWidth(), 1.0f);
    g.fillRect (0.0f, 0.0f, 1.0f, r.getHeight());
    g.fillRect (r.getRight() - 1.0f, 0.0f, 1.0f, r.getHeight());
    g.fillRect ((float) kSideW + 10.0f, (float) kHeaderH + 12.0f, 1.0f, r.getHeight() - (float) kHeaderH - 24.0f);

    g.setFont (display (66.0f, 0.02f));
    g.setColour (col::bone);
    drawCaps (g, "PRESETS", { 18.0f, 4.0f, 400.0f, 62.0f }, juce::Justification::centredLeft);
    juce::String line;
    line << factoryCount << " factory presets in " << (int) std::size (kPresetCategories) << " categories";
    if (userCount > 0)
        line << " and " << userCount << " of your own";
    line << ". Click one to load it: the browser stays open, so you can audition.";
    g.setFont (body (14.0f, 1));
    g.setColour (col::fog);
    g.drawText (line, juce::Rectangle<float> (19.0f, 70.0f, r.getWidth() - 40.0f, 20.0f), juce::Justification::centredLeft, true);

    if (stones.empty())
    {
        g.setFont (body (15.0f, 1));
        g.setColour (col::ash.brighter (0.3f));
        g.drawText ("Nothing here yet. SAVE AS stores the current settings as a user preset.", view.getBounds().toFloat().withHeight (60.0f),
                    juce::Justification::centredLeft, true);
    }
}
} // namespace colossus::ui
