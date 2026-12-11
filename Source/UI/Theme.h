#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace colossus::ui
{
// COLOSSUS 01 visual system: basalt and bone, lit by a single amber sun.
// Amber means "this is active / this is your value"; red is reserved for
// alarms (clip, out of phase); ice only ever means FREEZE.
namespace col
{
    inline const juce::Colour ink { 0xff050506 };      // deepest black (sky zenith, slab faces)
    inline const juce::Colour basalt { 0xff0b0b0d };   // window background
    inline const juce::Colour slate { 0xff131316 };    // recessed surfaces (tracks)
    inline const juce::Colour stone { 0xff1b1b20 };    // raised surfaces (cards, stones)
    inline const juce::Colour ridge { 0xff26262c };    // hover / selected surfaces
    inline const juce::Colour seam { 0xff34343c };     // hairlines
    inline const juce::Colour ash { 0xff626169 };      // faint text, disabled
    inline const juce::Colour fog { 0xffa19d94 };      // secondary text
    inline const juce::Colour bone { 0xffeee9de };     // primary text
    inline const juce::Colour sun { 0xffffa42a };      // the accent
    inline const juce::Colour sunHi { 0xffffdfb0 };    // hot highlight
    inline const juce::Colour ember { 0xffc8601a };    // deep accent
    inline const juce::Colour sunLo { 0xff3b2208 };    // accent-tinted dark fill
    inline const juce::Colour alarm { 0xffff3348 };
    inline const juce::Colour ice { 0xffa5dcff };
}

// The whole editor is laid out on this fixed canvas and scaled as one piece.
namespace lay
{
    constexpr int W = 1440, H = 900;
    constexpr int topH = 68;                             // top bar
    constexpr int footH = 104;                           // foundation strip + status line
    constexpr int siteY = topH, siteH = H - topH - footH;   // the site: 728 high
    constexpr int ground = 610;                          // ground line, local to the site
    constexpr int edge = 24, meterW = 68;                // IN / OUT columns at the window edges
    constexpr int innerX = edge + meterW + 20;           // 112: content between the meter columns
    constexpr int innerW = W - 2 * innerX;               // 1216
    constexpr int stageX = 420, stageW = 600;            // the monument's stage
    constexpr int pillarW = 80, pillarGap = 20;
    constexpr int pillarTop = 78;                        // top of a pillar's travel, local to the site
}

// Typefaces (macOS system fonts, with fallbacks):
//   display - DIN Condensed Bold: numerals and titles, tall and narrow like the pillars.
//   label   - DIN Alternate Bold: caps labels and values (tabular figures).
//   body    - Avenir Next: parameter names and sentences.  weight: 0 regular, 1 medium, 2 demi-bold.
juce::Font display (float height, float tracking = 0.0f);
juce::Font label (float height, float tracking = 0.0f);
juce::Font body (float height, int weight = 0);
float stringWidth (const juce::Font&, const juce::String&);

// Procedural textures, generated once (deterministic, tileable).
const juce::Image& grain();   // film grain
const juce::Image& rock();    // stone face: fine grain + horizontal bedding
const juce::Image& mist();    // soft fog band (alpha only), tileable in x

float smoothstep (float edge0, float edge1, float x) noexcept;

// The site's backdrop: night sky down to the ground line, bedrock below it.
// `site` is the site's area in the caller's coordinates.
void paintSite (juce::Graphics&, juce::Rectangle<float> site);

// A raised stone surface with a lit top edge.
void fillSlab (juce::Graphics&, juce::Rectangle<float>, juce::Colour base = col::stone, bool lit = true);
// Card frame with a caps title and a hairline under it.
void drawCard (juce::Graphics&, juce::Rectangle<float>, const juce::String& title = {});
// Strokes a path with a soft halo (cheap glow: wide translucent passes under the core).
void strokeGlow (juce::Graphics&, const juce::Path&, juce::Colour, float width, float glow = 1.0f);
// Caps text, optically centred for the DIN faces.
void drawCaps (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification = juce::Justification::centred);
// The twin-slab mark: two pillars, two suns - the "ii" of iisben.
void drawMark (juce::Graphics&, juce::Rectangle<float>, juce::Colour slabs, juce::Colour suns);
// Power glyph.
void drawPowerGlyph (juce::Graphics&, juce::Point<float> centre, float radius, juce::Colour, float thickness = 1.7f);

enum class Glyph { width, depth, weight, density, air, motion, mix, prev, next, undo, redo, close, folder, freeze, chevron };
void drawGlyph (juce::Graphics&, Glyph, juce::Rectangle<float>, juce::Colour, float thickness = 1.6f);

class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                            bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                            const juce::Drawable* icon, const juce::Colour* textColour) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>& area, const juce::String& sectionName) override;
    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight, int& idealWidth,
                                    int& idealHeight) override;
    int getPopupMenuBorderSize() override { return 4; }

    juce::Font getLabelFont (juce::Label&) override;
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;

    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart,
                        int thumbSize, bool over, bool down) override;
    int getDefaultScrollbarWidth() override { return 10; }
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
};
} // namespace colossus::ui
