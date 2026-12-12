#include "ModulePage.h"
#include "PluginProcessor.h"

namespace colossus::ui
{
namespace
{
constexpr int kCardHead = 34, kRowPitch = 32, kCardPad = 10, kCols = 4, kGap = 14;

// "Use your own impulse response" row on the convolution card.
class IrRow final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit IrRow (ColossusAudioProcessor& p) : proc (p), shown (p.getUserImpulseName())
    {
        const juce::String tip ("USER IMPULSE  |  load your own impulse response (WAV, AIFF or FLAC)  |  selects Impulse: User; the path is stored with the session");
        setTooltip (tip);
        load.setButtonText ("LOAD IR");
        load.setTooltip (tip);
        load.onClick = [this] { choose(); };
        addAndMakeVisible (load);
    }

    void resized() override { load.setBounds (getWidth() - 86, 4, 86, getHeight() - 8); }

    void paint (juce::Graphics& g) override
    {
        const auto bar = getLocalBounds().toFloat().reduced (0.0f, 3.0f);
        g.setColour (col::ink);
        g.fillRect (bar);
        g.setFont (body (13.5f, 1));
        g.setColour (shown.isEmpty() ? col::ash.brighter (0.3f) : col::bone.withAlpha (0.8f));
        g.drawText (shown.isEmpty() ? juce::String ("No user impulse") : shown, bar.withTrimmedLeft (10.0f).withTrimmedRight (94.0f),
                    juce::Justification::centredLeft, true);
    }

    void refresh()
    {
        const auto n = proc.getUserImpulseName();
        if (n != shown)
        {
            shown = n;
            repaint();
        }
    }

private:
    void choose()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load impulse response", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        juce::Component::SafePointer<IrRow> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc) {
            if (safe == nullptr)
                return;
            const auto f = fc.getResult();
            if (f.existsAsFile())
            {
                safe->proc.history.push (safe->proc.history.capture());   // loading an impulse is one undo step
                safe->proc.setUserImpulse (f);
                safe->refresh();
            }
        });
    }

    ColossusAudioProcessor& proc;
    juce::String shown;
    juce::TextButton load;
    std::unique_ptr<juce::FileChooser> chooser;
};

// "LFO 1 Rate" on the LFO 1 card is just "Rate".
juce::String nameOnCard (const ParamSpec& s)
{
    const juce::String name (s.name), section (s.section);
    if (name.startsWithIgnoreCase (section + " ") && juce::CharacterFunctions::isLetterOrDigit (name[section.length() + 1]))
        return name.substring (section.length() + 1);
    return name;
}
} // namespace

// ------------------------------------------------------------------------ Card
class ModulePage::Card : public juce::Component
{
public:
    explicit Card (const juce::String& t, int columns = 1) : span (columns), title (t) {}

    void add (std::unique_ptr<juce::Component> row)
    {
        if (auto* bar = dynamic_cast<ParamRow*> (row.get()))
            bars.push_back (bar);
        if (auto* ir = dynamic_cast<IrRow*> (row.get()))
            impulse = ir;
        addAndMakeVisible (*row);
        rows.push_back (std::move (row));
    }

    virtual int idealHeight() const { return kCardHead + 6 + (int) rows.size() * kRowPitch + 6; }

    void paint (juce::Graphics& g) override { drawCard (g, getLocalBounds().toFloat(), title); }

    void resized() override
    {
        for (size_t i = 0; i < rows.size(); ++i)
            rows[i]->setBounds (kCardPad, kCardHead + 6 + (int) i * kRowPitch, getWidth() - 2 * kCardPad, ParamRow::kHeight);
    }

    const int span;
    std::vector<ParamRow*> bars;
    IrRow* impulse = nullptr;

private:
    juce::String title;
    std::vector<std::unique_ptr<juce::Component>> rows;
};

// Eight routings: source > destination, by a bipolar amount.
class ModulePage::MatrixCard final : public Card
{
public:
    explicit MatrixCard (ColossusAudioProcessor& p) : Card ("Modulation Matrix", 2)
    {
        for (int i = 0; i < 8; ++i)
        {
            const auto src = (P) (idx (P::modSrc1) + 3 * i), dst = (P) (idx (P::modDst1) + 3 * i), amt = (P) (idx (P::modAmt1) + 3 * i);
            Slot s { std::make_unique<ChoiceRow> (p.apvts, src, &p.history, juce::String(), false),
                     std::make_unique<ChoiceRow> (p.apvts, dst, &p.history, juce::String(), false),
                     std::make_unique<ParamRow> (p.apvts, amt, juce::String(), false) };
            s.amount->history = &p.history;
            addAndMakeVisible (*s.source);
            addAndMakeVisible (*s.destination);
            addAndMakeVisible (*s.amount);
            bars.push_back (s.amount.get());
            slots.push_back (std::move (s));
        }
    }

    int idealHeight() const override { return kCardHead + kCaptionH + 8 * kRowPitch + 8; }

    void resized() override
    {
        const int amountW = getWidth() - kAmountX - kCardPad;
        for (size_t i = 0; i < slots.size(); ++i)
        {
            const int y = kCardHead + kCaptionH + (int) i * kRowPitch;
            slots[i].source->setBounds (kSourceX, y, kSourceW, ParamRow::kHeight);
            slots[i].destination->setBounds (kDestX, y, kDestW, ParamRow::kHeight);
            slots[i].amount->setBounds (kAmountX, y, amountW, ParamRow::kHeight);
        }
    }

    void paint (juce::Graphics& g) override
    {
        Card::paint (g);
        const float y = (float) kCardHead + 4.0f;
        g.setFont (label (10.5f, 0.2f));
        g.setColour (col::ash.brighter (0.3f));
        drawCaps (g, "SOURCE", { (float) kSourceX + 2.0f, y, 120.0f, 14.0f }, juce::Justification::centredLeft);
        drawCaps (g, "DESTINATION", { (float) kDestX + 2.0f, y, 150.0f, 14.0f }, juce::Justification::centredLeft);
        drawCaps (g, "AMOUNT", { (float) kAmountX + 2.0f, y, 120.0f, 14.0f }, juce::Justification::centredLeft);
        g.setFont (label (13.0f));
        g.setColour (col::fog);
        for (int i = 0; i < 8; ++i)
            drawCaps (g, juce::String (i + 1), { (float) kCardPad, (float) (kCardHead + kCaptionH + i * kRowPitch), 20.0f, (float) ParamRow::kHeight });
    }

private:
    static constexpr int kCaptionH = 22, kSourceX = kCardPad + 26, kSourceW = 128, kDestX = kSourceX + kSourceW + 8, kDestW = 176,
                         kAmountX = kDestX + kDestW + 10;
    struct Slot
    {
        std::unique_ptr<ChoiceRow> source, destination;
        std::unique_ptr<ParamRow> amount;
    };
    std::vector<Slot> slots;
};

// The sheet: four columns of cards.  Wide cards go first, across the top; the
// rest are packed tallest-first into the shortest column (so a long module fits
// without scrolling) and then stacked in their original order, the module's
// first section staying top left.
class ModulePage::Body final : public juce::Component
{
public:
    void add (std::unique_ptr<Card> card)
    {
        addAndMakeVisible (*card);
        cards.push_back (std::move (card));
    }

    int layout (int width)
    {
        const int colW = (width - kGap * (kCols - 1)) / kCols;
        int colH[kCols] {};
        std::vector<size_t> singles;
        for (size_t i = 0; i < cards.size(); ++i)
        {
            auto& card = *cards[i];
            const int span = juce::jlimit (1, kCols, card.span);
            if (span == 1)
            {
                singles.push_back (i);
                continue;
            }
            int best = 0, bestTop = std::numeric_limits<int>::max();
            for (int c = 0; c + span <= kCols; ++c)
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
            const int h = card.idealHeight();
            card.setBounds (best * (colW + kGap), bestTop, span * colW + (span - 1) * kGap, h);
            for (int k = best; k < best + span; ++k)
                colH[k] = bestTop + h + kGap;
        }

        if (singles.size() > 1)   // the first section keeps its place; the others go tallest first
            std::stable_sort (singles.begin() + 1, singles.end(),
                              [this] (size_t a, size_t b) { return cards[a]->idealHeight() > cards[b]->idealHeight(); });
        std::vector<size_t> column[kCols];
        int packed[kCols];
        std::copy (colH, colH + kCols, packed);
        for (size_t i : singles)
        {
            const int c = (int) (std::min_element (packed, packed + kCols) - packed);
            column[c].push_back (i);
            packed[c] += cards[i]->idealHeight() + kGap;
        }
        for (int c = 0; c < kCols; ++c)
        {
            std::sort (column[c].begin(), column[c].end());
            for (size_t i : column[c])
            {
                const int h = cards[i]->idealHeight();
                cards[i]->setBounds (c * (colW + kGap), colH[c], colW, h);
                colH[c] += h + kGap;
            }
        }
        return std::max (0, *std::max_element (colH, colH + kCols) - kGap);
    }

    std::vector<std::unique_ptr<Card>> cards;
};

// ------------------------------------------------------------------ ModulePage
ModulePage::ModulePage (ColossusAudioProcessor& p, Telemetry& t, int m)
    : proc (p), module (m), def (modules()[(size_t) m]),
      power (p.apvts, def.power, m == kModPage ? "MOTION ON" : "ACTIVE", m == kModPage ? "MOTION OFF" : "OFF"), scope (t)
{
    setOpaque (true);
    power.setTooltip (m == kModPage ? juce::String ("MOTION  |  the modulators run while the MOTION module is on (or the MOTION macro is up)")
                                    : juce::String (def.name) + "  |  switches this module in or out of the chain  |  a macro that needs it keeps it processing");
    addAndMakeVisible (power);
    close.setTooltip ("CLOSE  |  back to the monument");
    close.onClick = [this] {
        if (onClose)
            onClose();
    };
    addAndMakeVisible (close);
    addAndMakeVisible (scope);

    // the module's own Mix (and MOTION's depth) sit in the header, next to its switch
    auto addHead = [&] (P param, const juce::String& name) {
        auto row = std::make_unique<ParamRow> (p.apvts, param, name);
        row->history = &p.history;
        addAndMakeVisible (*row);
        headRows.push_back (std::move (row));
    };

    sheet = std::make_unique<Body>();
    std::map<juce::String, Card*> bySection;
    if (m == kModPage)
    {
        sheet->add (std::make_unique<MatrixCard> (p));
        addHead (P::moDepth, "Mod Depth");
    }
    for (int i = 0; i < kNumParams; ++i)
    {
        const auto param = (P) i;
        const auto& s = spec (param);
        if (std::find (def.groups.begin(), def.groups.end(), s.group) == def.groups.end() || param == P::bypass || param == def.power
            || s.group == Group::Mod)
            continue;
        const juce::String section (s.section);
        if ((! def.only.empty() && std::find (def.only.begin(), def.only.end(), section) == def.only.end())
            || std::find (def.skip.begin(), def.skip.end(), section) != def.skip.end())
            continue;
        if (section == "Module")
        {
            addHead (param, juce::String (s.name).endsWith (" Mix") ? juce::String ("Mix") : juce::String (s.name));
            continue;
        }
        auto it = bySection.find (section);
        if (it == bySection.end())
        {
            auto card = std::make_unique<Card> (section == "Main" ? juce::String ("Input / Output") : section);
            it = bySection.emplace (section, card.get()).first;
            sheet->add (std::move (card));
        }
        it->second->add (makeRow (p.apvts, param, &p.history, nameOnCard (s)));
        if (param == P::cLevel)
            it->second->add (std::make_unique<IrRow> (p));
    }

    view.setViewedComponent (sheet.get(), false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
}

ModulePage::~ModulePage() = default;

void ModulePage::resized()
{
    const int w = getWidth();
    close.setBounds (w - 16 - 40, 14, 40, 40);
    power.setBounds (close.getX() - 12 - 150, 14, 150, 40);
    int x = power.getX();
    if (! headRows.empty())
    {
        x -= 16 + 250;
        const int y0 = headRows.size() == 1 ? 19 : 4;
        for (size_t i = 0; i < headRows.size(); ++i)
            headRows[i]->setBounds (x, y0 + (int) i * 31, 250, ParamRow::kHeight);
    }
    scope.setBounds (x - 20 - 240, 8, 240, 58);

    view.setBounds (16, kHeaderH + 12, w - 22, getHeight() - kHeaderH - 22);
    const int contentW = view.getWidth() - 14;
    sheet->setSize (contentW, std::max (10, sheet->layout (contentW)));
}

void ModulePage::tick()
{
    const bool macro = moduleByMacro (proc.apvts, module) && ! moduleOn (proc.apvts, module);
    if (macro != byMacro)
    {
        byMacro = macro;
        repaint (0, 0, getWidth(), kHeaderH);
    }
    scope.tick();

    // the value the macros and the modulation are driving each parameter to
    const bool live = proc.getSampleRate() > 0.0;
    const auto& pe = proc.getParamEngine();
    auto show = [&] (ParamRow& row) { row.setEffective (live ? pe.uiNormalised (row.getParam()) : -1.0f); };
    for (auto& row : headRows)
        show (*row);
    for (auto& card : sheet->cards)
    {
        for (auto* bar : card->bars)
            show (*bar);
        if (card->impulse != nullptr)
            card->impulse->refresh();
    }
}

void ModulePage::paint (juce::Graphics& g)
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

    // "05 SPACE": the stone's number, then its name
    float x = 18.0f;
    const auto titleFont = display (66.0f, 0.02f);
    g.setFont (titleFont);
    if (def.index[0] != 0)
    {
        const float w = stringWidth (titleFont, def.index) + 4.0f;
        g.setColour (col::sun);
        drawCaps (g, def.index, { x, 4.0f, w, 62.0f }, juce::Justification::centredLeft);
        x += w + 14.0f;
    }
    g.setColour (col::bone);
    drawCaps (g, module == kModPage ? "MODULATION" : def.name, { x, 4.0f, (float) scope.getX() - x - 10.0f, 62.0f }, juce::Justification::centredLeft);

    g.setFont (body (14.0f, 1));
    g.setColour (col::fog);
    g.drawText (def.tagline, juce::Rectangle<float> (19.0f, 70.0f, r.getWidth() - 40.0f, 20.0f), juce::Justification::centredLeft, true);

    if (byMacro)
    {
        g.setFont (label (10.5f, 0.14f));
        g.setColour (col::sun);
        drawCaps (g, "KEPT PROCESSING BY A MACRO", { (float) power.getX() - 60.0f, 58.0f, (float) power.getWidth() + 60.0f, 13.0f },
                  juce::Justification::centredRight);
    }
}

// ----------------------------------------------------------------- ModulePages
ModulePages::ModulePages (ColossusAudioProcessor& p, Telemetry& t) : proc (p), tel (t)
{
    setInterceptsMouseClicks (false, true);
}

void ModulePages::show (int m)
{
    if (shown >= 0 && pages[shown] != nullptr)
        pages[shown]->setVisible (false);
    shown = juce::jlimit (-1, kNumModules - 1, m);
    if (shown < 0)
        return;
    auto& page = pages[shown];
    if (page == nullptr)
    {
        page = std::make_unique<ModulePage> (proc, tel, shown);
        page->onClose = [this] {
            if (onClose)
                onClose();
        };
        addChildComponent (*page);
        page->setBounds (getLocalBounds());
    }
    page->setVisible (true);
    page->tick();
}

void ModulePages::tick()
{
    if (shown >= 0 && pages[shown] != nullptr)
        pages[shown]->tick();
}

void ModulePages::resized()
{
    for (auto& page : pages)
        if (page != nullptr)
            page->setBounds (getLocalBounds());
}
} // namespace colossus::ui
