#include "AdvancedPage.h"
#include "PluginProcessor.h"
#include "DSP/Space/IRLibrary.h"

namespace colossus::ui
{
// ------------------------------------------------------------------ GridCard
void GridCard::add (std::unique_ptr<juce::Component> c, int cells)
{
    if (auto* k = dynamic_cast<ParamKnob*> (c.get()))
        knobs.push_back (k);
    addAndMakeVisible (*c);
    items.push_back ({ std::move (c), cells });
}

int GridCard::rowsFor (int width) const
{
    const int perRow = std::max (1, (width - 2 * kPad) / kCellW);
    int rows = 1, col = 0;
    for (auto& it : items)
    {
        if (col + it.cells > perRow && col > 0)
        {
            ++rows;
            col = 0;
        }
        col += it.cells;
    }
    return items.empty() ? 0 : rows;
}

int GridCard::heightFor (int width) const
{
    return kHeader + rowsFor (width) * kCellH + kPad;
}

void GridCard::resized()
{
    const int perRow = std::max (1, (getWidth() - 2 * kPad) / kCellW);
    const int used = std::min (perRow, [this] { int s = 0; for (auto& it : items) s += it.cells; return s; }());
    const int x0 = (getWidth() - used * kCellW) / 2;
    int row = 0, col = 0;
    for (auto& it : items)
    {
        if (col + it.cells > perRow && col > 0)
        {
            ++row;
            col = 0;
        }
        it.comp->setBounds (x0 + col * kCellW, kHeader + row * kCellH, it.cells * kCellW, kCellH);
        col += it.cells;
    }
}

// ---------------------------------------------------------------- MatrixCard
MatrixCard::MatrixCard (ColossusAudioProcessor& p) : Card ("Modulation Matrix", 2)
{
    for (int i = 0; i < 8; ++i)
    {
        const auto src = (P) (idx (P::modSrc1) + 3 * i), dst = (P) (idx (P::modDst1) + 3 * i), amt = (P) (idx (P::modAmt1) + 3 * i);
        Row r { std::make_unique<ParamChoice> (p.apvts, src, juce::String(), false), std::make_unique<ParamChoice> (p.apvts, dst, juce::String(), false),
                std::make_unique<ParamBar> (p.apvts, amt) };
        addAndMakeVisible (*r.src);
        addAndMakeVisible (*r.dst);
        addAndMakeVisible (*r.amt);
        rows.push_back (std::move (r));
    }
}

void MatrixCard::resized()
{
    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto r = juce::Rectangle<int> (12, 28 + 20 + (int) i * kRowH, getWidth() - 24, kRowH).reduced (0, 5);
        r.removeFromLeft (22);
        rows[i].src->setBounds (r.removeFromLeft (110));
        r.removeFromLeft (8);
        rows[i].dst->setBounds (r.removeFromLeft (150));
        r.removeFromLeft (14);
        rows[i].amt->setBounds (r);
    }
}

void MatrixCard::paint (juce::Graphics& g)
{
    Card::paint (g);
    g.setFont (font (9.5f, 2, 0.15f));
    g.setColour (col::faint.brighter (0.3f));
    g.drawText ("SOURCE", 34, 28, 110, 16, juce::Justification::centredLeft, false);
    g.drawText ("DESTINATION", 152, 28, 150, 16, juce::Justification::centredLeft, false);
    g.drawText ("AMOUNT", 316, 28, 120, 16, juce::Justification::centredLeft, false);
    g.setFont (font (11.0f, 2));
    for (int i = 0; i < 8; ++i)
    {
        g.setColour (col::dim);
        g.drawText (juce::String (i + 1), 12, 28 + 20 + i * kRowH, 18, kRowH, juce::Justification::centred, false);
    }
}

// -------------------------------------------------------------- PillarPanel
PillarPanel::PillarPanel (std::vector<std::unique_ptr<Card>> c) : cards (std::move (c))
{
    for (auto& card : cards)
        addAndMakeVisible (*card);
}

int PillarPanel::layout (int width)
{
    constexpr int gap = 10, numCols = 4;
    const int colW = (width - gap * (numCols - 1)) / numCols;
    int colH[numCols] {};
    for (auto& card : cards)
    {
        const int span = std::clamp (card->span, 1, numCols);
        int best = 0, bestTop = INT_MAX;
        for (int c = 0; c + span <= numCols; ++c)
        {
            int top = 0;
            for (int k = c; k < c + span; ++k)
                top = std::max (top, colH[k]);
            if (top < bestTop)
            {
                bestTop = top;
                best = c;
            }
        }
        const int w = span * colW + (span - 1) * gap;
        const int h = card->heightFor (w);
        card->setBounds (best * (colW + gap), bestTop, w, h);
        for (int k = best; k < best + span; ++k)
            colH[k] = bestTop + h + gap;
    }
    int total = 0;
    for (int h : colH)
        total = std::max (total, h);
    return total;
}

void PillarPanel::tick (ColossusAudioProcessor& p)
{
    const auto& pe = p.getParamEngine();
    for (auto& card : cards)
        for (auto* k : card->knobs)
            k->setEffective (pe.uiNormalised (k->getParam()));
}

// ----------------------------------------------------------- IR loader cell
namespace
{
class IrLoader final : public juce::Component
{
public:
    explicit IrLoader (ColossusAudioProcessor& p) : proc (p)
    {
        load.setButtonText ("LOAD IR...");
        load.onClick = [this] { choose(); };
        addAndMakeVisible (load);
        name.setFont (font (10.0f, 1));
        name.setColour (juce::Label::textColourId, col::dim);
        name.setJustificationType (juce::Justification::centred);
        name.setMinimumHorizontalScale (0.6f);
        addAndMakeVisible (name);
        refresh();
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 0);
        r.removeFromTop (18);
        load.setBounds (r.removeFromTop (24));
        name.setBounds (r.removeFromTop (22));
    }
    void refresh()
    {
        const auto n = proc.getUserImpulseName();
        name.setText (n.isEmpty() ? "factory spaces" : "user: " + n, juce::dontSendNotification);
    }

private:
    void choose()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load impulse response", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        juce::Component::SafePointer<IrLoader> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc) {
                                  if (safe == nullptr)
                                      return;
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile())
                                  {
                                      safe->proc.history.push (safe->proc.history.capture());
                                      safe->proc.setUserImpulse (f);
                                      safe->refresh();
                                  }
                              });
    }
    ColossusAudioProcessor& proc;
    juce::TextButton load;
    juce::Label name;
    std::unique_ptr<juce::FileChooser> chooser;
};

struct TabDef
{
    const char* name;
    std::vector<Group> groups;
    std::vector<juce::String> only, skip;   // section filters
    P power;
};

const std::vector<TabDef>& tabDefs()
{
    static const std::vector<TabDef> defs = {
        { "WIDTH", { Group::Width }, {}, {}, P::wdOn },
        { "SPACE", { Group::Space }, {}, {}, P::sOn },
        { "WEIGHT", { Group::Weight }, {}, {}, P::wOn },
        { "THICKNESS", { Group::Thick }, {}, {}, P::tOn },
        { "LOUDNESS", { Group::Loud }, {}, {}, P::lOn },
        { "TIME", { Group::Time }, {}, {}, P::tmOn },
        { "MOTION", { Group::Motion }, {}, { "LFO 1", "LFO 2", "Envelope" }, P::moOn },
        { "IMPACT", { Group::Impact }, {}, {}, P::imOn },
        { "SAFETY", { Group::Safety, Group::Global }, {}, {}, P::sfOn },
        { "MOD", { Group::Motion, Group::Mod }, { "LFO 1", "LFO 2", "Envelope", "Matrix" }, {}, P::moOn },
    };
    return defs;
}

std::vector<std::unique_ptr<Card>> buildCards (ColossusAudioProcessor& proc, const TabDef& t)
{
    std::vector<std::unique_ptr<Card>> cards;
    std::map<juce::String, GridCard*> bySection;
    bool matrix = false;
    for (int i = 0; i < kNumParams; ++i)
    {
        const auto p = (P) i;
        const auto& s = spec (p);
        if (std::find (t.groups.begin(), t.groups.end(), s.group) == t.groups.end() || p == P::bypass)
            continue;
        const juce::String section (s.section);
        if ((! t.only.empty() && std::find (t.only.begin(), t.only.end(), section) == t.only.end())
            || std::find (t.skip.begin(), t.skip.end(), section) != t.skip.end())
            continue;
        if (s.group == Group::Mod)
        {
            if (! matrix)
                cards.push_back (std::make_unique<MatrixCard> (proc));
            matrix = true;
            continue;
        }
        auto it = bySection.find (section);
        if (it == bySection.end())
        {
            const auto title = section == "Main" ? juce::String ("Input / Output") : section;
            auto card = std::make_unique<GridCard> (title);
            it = bySection.emplace (section, card.get()).first;
            cards.push_back (std::move (card));
        }
        it->second->add (makeControl (proc.apvts, p));
        if (p == P::cLevel)
            it->second->add (std::make_unique<IrLoader> (proc), 2);
    }
    return cards;
}
} // namespace

class AdvancedPage::TabButton final : public juce::Button
{
public:
    TabButton (const juce::String& n) : juce::Button (n) { setRadioGroupId (0xC0105); setClickingTogglesState (true); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool sel = getToggleState();
        if (sel)
        {
            g.setColour (col::bg3);
            g.fillRoundedRectangle (r.reduced (1.0f), 4.0f);
            g.setColour (col::accent);
            g.fillRect (r.withTop (r.getBottom() - 2.0f).reduced (10.0f, 0.0f));
        }
        const auto led = juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ r.getX() + 12.0f, r.getCentreY() });
        g.setColour (moduleOn ? col::accentHi : col::faint);
        g.fillEllipse (led);
        g.setColour (sel ? col::text : over ? col::text.withAlpha (0.8f) : col::dim);
        g.setFont (font (11.0f, 2, 0.16f));
        g.drawText (getButtonText(), r.withTrimmedLeft (18.0f), juce::Justification::centred, false);
    }
    bool moduleOn = false;
};

AdvancedPage::AdvancedPage (ColossusAudioProcessor& p) : proc (p)
{
    const auto& defs = tabDefs();
    for (size_t i = 0; i < defs.size(); ++i)
    {
        auto tab = std::make_unique<TabButton> (defs[i].name);
        tab->onClick = [this, i] { showTab ((int) i); };
        addAndMakeVisible (*tab);
        tabs.push_back (std::move (tab));

        auto* panel = new PillarPanel (buildCards (p, defs[i]));
        auto view = std::make_unique<juce::Viewport>();
        view->setViewedComponent (panel, true);
        view->setScrollBarsShown (true, false);
        view->setScrollBarThickness (8);
        addChildComponent (*view);
        panels.push_back (panel);
        views.push_back (std::move (view));
    }
    showTab (1);
}

AdvancedPage::~AdvancedPage() = default;

void AdvancedPage::showTab (int index)
{
    current = juce::jlimit (0, kNumTabs - 1, index);
    for (int i = 0; i < (int) views.size(); ++i)
    {
        views[(size_t) i]->setVisible (i == current);
        tabs[(size_t) i]->setToggleState (i == current, juce::dontSendNotification);
    }
}

void AdvancedPage::resized()
{
    auto r = getLocalBounds().reduced (24, 0);
    auto bar = r.removeFromTop (44).withTrimmedTop (8);
    const int w = bar.getWidth() / kNumTabs;
    for (int i = 0; i < kNumTabs; ++i)
        tabs[(size_t) i]->setBounds (bar.getX() + i * w, bar.getY(), w, bar.getHeight() - 4);
    r.removeFromTop (8);
    r.removeFromBottom (12);
    for (size_t i = 0; i < views.size(); ++i)
    {
        views[i]->setBounds (r);
        const int contentW = r.getWidth() - 12;
        const int h = panels[i]->layout (contentW);
        panels[i]->setSize (contentW, std::max (h, r.getHeight()));
    }
}

void AdvancedPage::paint (juce::Graphics& g)
{
    g.setColour (col::line);
    g.fillRect (24, 47, getWidth() - 48, 1);
}

void AdvancedPage::tick()
{
    const auto& defs = tabDefs();
    for (size_t i = 0; i < tabs.size(); ++i)
    {
        const bool on = proc.apvts.getRawParameterValue (spec (defs[i].power).key)->load() > 0.5f;
        if (on != tabs[i]->moduleOn)
        {
            tabs[i]->moduleOn = on;
            tabs[i]->repaint();
        }
    }
    if (isVisible())
        panels[(size_t) current]->tick (proc);
}
} // namespace colossus::ui
