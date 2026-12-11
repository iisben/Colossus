#pragma once

#include "Controls.h"

class ColossusAudioProcessor;

namespace colossus::ui
{
// A titled card of controls.  Grid cards lay controls out in cells; the
// matrix card in rows.  span = number of masonry columns it occupies.
class Card : public juce::Component
{
public:
    explicit Card (juce::String t, int s = 1) : title (std::move (t)), span (s) {}
    virtual int heightFor (int width) const = 0;
    void paint (juce::Graphics& g) override { drawCard (g, getLocalBounds().toFloat(), title); }

    juce::String title;
    int span;
    std::vector<ParamKnob*> knobs;   // effective-value rings
};

class GridCard final : public Card
{
public:
    using Card::Card;
    void add (std::unique_ptr<juce::Component>, int cells = 1);
    int heightFor (int width) const override;
    void resized() override;

    static constexpr int kCellW = 78, kCellH = 78, kHeader = 27, kPad = 6;

private:
    struct Item
    {
        std::unique_ptr<juce::Component> comp;
        int cells;
    };
    std::vector<Item> items;
    int rowsFor (int width) const;
};

class MatrixCard final : public Card
{
public:
    explicit MatrixCard (ColossusAudioProcessor&);
    int heightFor (int) const override { return 28 + 8 * kRowH + 26; }
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    static constexpr int kRowH = 34;
    struct Row
    {
        std::unique_ptr<ParamChoice> src, dst;
        std::unique_ptr<ParamBar> amt;
    };
    std::vector<Row> rows;
};

// One tab: cards in a masonry layout (scrolls when taller than the view).
class PillarPanel final : public juce::Component
{
public:
    explicit PillarPanel (std::vector<std::unique_ptr<Card>>);
    int layout (int width);   // positions cards, returns content height
    void tick (ColossusAudioProcessor&);

private:
    std::vector<std::unique_ptr<Card>> cards;
};

class AdvancedPage final : public juce::Component
{
public:
    explicit AdvancedPage (ColossusAudioProcessor&);
    ~AdvancedPage() override;
    void tick();
    void resized() override;
    void paint (juce::Graphics&) override;
    void showTab (int index);
    int currentTab() const noexcept { return current; }
    static constexpr int kNumTabs = 10;

private:
    class TabButton;
    ColossusAudioProcessor& proc;
    std::vector<std::unique_ptr<TabButton>> tabs;
    std::vector<std::unique_ptr<juce::Viewport>> views;
    std::vector<PillarPanel*> panels;
    int current = 0;
};
} // namespace colossus::ui
