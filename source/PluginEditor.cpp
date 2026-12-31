#include "PluginEditor.h"
#include "ThemeBackdrop.h"
#include "MidiLearnIcon.h"
#include "CompactRadioStyle.h"
#include "SharedHeaderLayout.h"
#include "ExpanseReverbParameters.h"
#include <BinaryData.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
const juce::Colour knobTrackColour(0xff343940);
const juce::Colour knobBodyColour(0xff2b3036);
const juce::Colour knobLabelColour(0xff8d949e);
const juce::Colour knobValueColour(knobLabelColour.brighter(0.18f));
const juce::Colour controlAccentColour(0xff65cbb9);
const juce::Colour knobIndicatorColour(0xffd2b84f);
const juce::Colour tempoSyncLedColour(0xff55c96b);
const juce::Colour freezeActiveColour(0xff69bfff);
const juce::Colour bipolarLedColour(0xffd96b72);
const juce::Colour unipolarNegativeLedColour(0xff8f68cf);
const juce::Colour powerLedColour(0xff82d16a);
const juce::Colour presetAccentColour(0xff72b9a9);
constexpr auto presetFileExtension = ".expansepreset";
constexpr auto sequencerTargetDragPrefix = "expanse-sequencer-target:";

class CircularTextToggle final : public juce::ToggleButton
{
public:
    bool hitTest(int x, int y) override
    {
        if (!juce::ToggleButton::hitTest(x, y)) return false;
        const auto centre = getLocalBounds().toFloat().getCentre();
        const float dx = static_cast<float>(x) - centre.x;
        const float dy = static_cast<float>(y) - centre.y;
        const float radius = 0.5f * static_cast<float>(juce::jmin(getWidth(), getHeight()));
        return dx * dx + dy * dy <= radius * radius;
    }
};

// Horizontal chain ends, with a separate floating centre link.
void drawLinkGlyph(juce::Graphics& g, juce::Rectangle<float> bounds, bool linked)
{
    const auto c = bounds.getCentre();
    const float scale = juce::jmin(bounds.getWidth(), bounds.getHeight()) / 18.0f;
    juce::Path sides;
    sides.startNewSubPath(c.x - 2.5f * scale, c.y - 3.8f * scale);
    sides.lineTo(c.x - 4.0f * scale, c.y - 3.8f * scale);
    sides.cubicTo(c.x - 8.5f * scale, c.y - 3.8f * scale,
                  c.x - 8.5f * scale, c.y + 3.8f * scale,
                  c.x - 4.0f * scale, c.y + 3.8f * scale);
    sides.lineTo(c.x - 2.5f * scale, c.y + 3.8f * scale);
    sides.startNewSubPath(c.x + 2.5f * scale, c.y - 3.8f * scale);
    sides.lineTo(c.x + 4.0f * scale, c.y - 3.8f * scale);
    sides.cubicTo(c.x + 8.5f * scale, c.y - 3.8f * scale,
                  c.x + 8.5f * scale, c.y + 3.8f * scale,
                  c.x + 4.0f * scale, c.y + 3.8f * scale);
    sides.lineTo(c.x + 2.5f * scale, c.y + 3.8f * scale);
    g.strokePath(sides, juce::PathStrokeType(1.6f * scale,
        juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (linked)
    {
        juce::Path middle;
        middle.startNewSubPath(c.x - 2.0f * scale, c.y);
        middle.lineTo(c.x + 2.0f * scale, c.y);
        g.strokePath(middle, juce::PathStrokeType(1.6f * scale,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

// Match Afterglow v1.98.6 circular Link artwork and themed button colours.
void paintCircularLinkButton(juce::Graphics& g, juce::ToggleButton& button,
                         bool active, bool enabled, bool highlighted, bool down)
{
    auto& lf = button.getLookAndFeel();
    const auto bounds = button.getLocalBounds().toFloat();
    const auto circle = bounds.reduced(0.5f);
    auto fill = expanseTheme::ink(lf, active && enabled
        ? juce::Colour(0xff47432c) : juce::Colour(0xff242a30));
    if (highlighted && enabled) fill = fill.brighter(0.10f);
    if (down && enabled) fill = fill.darker(0.15f);
    g.setColour(fill);
    g.fillEllipse(circle);
    g.setColour(expanseTheme::ink(lf, active && enabled
        ? knobIndicatorColour : (highlighted ? knobLabelColour : juce::Colour(0xff59616a))));
    g.drawEllipse(circle, 1.0f);
    g.setColour(expanseTheme::ink(lf, enabled
        ? (active ? knobIndicatorColour : knobValueColour)
        : knobLabelColour).withAlpha(enabled ? 1.0f : 0.5f));
    drawLinkGlyph(g, bounds.reduced(2.5f), active);
}

// Traced from the supplied duck reference. Only its dark artwork is filled;
// even-odd subpaths keep the body and wing interiors transparent.
void drawDuckIcon(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    static const auto duck = []
    {
        juce::Path path;
        path.setUsingNonZeroWinding(false);
        const auto append = [&path](const auto& points)
        {
            path.startNewSubPath(points[0][0], points[0][1]);
            for (std::size_t i = 1; i < sizeof(points) / sizeof(points[0]); ++i)
                path.lineTo(points[i][0], points[i][1]);
            path.closeSubPath();
        };
        constexpr float outerOutline[][2] = {
            {251.0f, 41.0f}, {220.0f, 63.0f}, {191.0f, 90.0f}, {171.0f, 114.0f},
            {152.0f, 143.0f}, {136.0f, 176.0f}, {124.0f, 212.0f}, {117.0f, 250.0f},
            {115.0f, 285.0f}, {87.0f, 308.0f}, {56.0f, 324.0f}, {8.0f, 344.0f},
            {0.0f, 354.0f}, {1.0f, 368.0f}, {9.0f, 378.0f}, {19.0f, 382.0f},
            {49.0f, 386.0f}, {51.0f, 402.0f}, {59.0f, 411.0f}, {180.0f, 464.0f},
            {222.0f, 505.0f}, {268.0f, 535.0f}, {232.0f, 587.0f}, {196.0f, 653.0f},
            {176.0f, 704.0f}, {167.0f, 737.0f}, {162.0f, 766.0f}, {160.0f, 818.0f},
            {169.0f, 872.0f}, {183.0f, 909.0f}, {209.0f, 953.0f}, {230.0f, 979.0f},
            {258.0f, 1007.0f}, {303.0f, 1042.0f}, {339.0f, 1060.0f}, {388.0f, 1072.0f},
            {828.0f, 1073.0f}, {863.0f, 1068.0f}, {887.0f, 1061.0f}, {908.0f, 1052.0f},
            {936.0f, 1035.0f}, {959.0f, 1016.0f}, {980.0f, 993.0f}, {1010.0f, 950.0f},
            {1036.0f, 894.0f}, {1054.0f, 829.0f}, {1064.0f, 756.0f}, {1065.0f, 664.0f},
            {1058.0f, 595.0f}, {1044.0f, 535.0f}, {1039.0f, 531.0f}, {1031.0f, 532.0f},
            {1014.0f, 552.0f}, {978.0f, 586.0f}, {938.0f, 613.0f}, {896.0f, 629.0f},
            {859.0f, 635.0f}, {816.0f, 633.0f}, {777.0f, 623.0f}, {749.0f, 610.0f},
            {718.0f, 590.0f}, {687.0f, 574.0f}, {628.0f, 554.0f}, {564.0f, 546.0f},
            {530.0f, 547.0f}, {492.0f, 552.0f}, {492.0f, 550.0f}, {514.0f, 542.0f},
            {543.0f, 527.0f}, {589.0f, 493.0f}, {608.0f, 474.0f}, {632.0f, 444.0f},
            {658.0f, 397.0f}, {667.0f, 374.0f}, {676.0f, 341.0f}, {681.0f, 306.0f},
            {682.0f, 279.0f}, {675.0f, 221.0f}, {657.0f, 167.0f}, {642.0f, 138.0f},
            {628.0f, 117.0f}, {604.0f, 88.0f}, {584.0f, 69.0f}, {539.0f, 37.0f},
            {511.0f, 23.0f}, {478.0f, 11.0f}, {442.0f, 3.0f}, {413.0f, 0.0f},
            {355.0f, 3.0f}, {301.0f, 17.0f}
        };
        append(outerOutline);
        constexpr float bodyCutout[][2] = {
            {258.0f, 76.0f}, {302.0f, 52.0f}, {327.0f, 43.0f}, {358.0f, 36.0f},
            {412.0f, 33.0f}, {450.0f, 38.0f}, {470.0f, 43.0f}, {495.0f, 52.0f},
            {523.0f, 66.0f}, {550.0f, 84.0f}, {572.0f, 103.0f}, {605.0f, 142.0f},
            {631.0f, 190.0f}, {640.0f, 217.0f}, {646.0f, 245.0f}, {648.0f, 304.0f},
            {642.0f, 342.0f}, {629.0f, 381.0f}, {616.0f, 407.0f}, {601.0f, 430.0f},
            {582.0f, 453.0f}, {560.0f, 474.0f}, {525.0f, 499.0f}, {500.0f, 512.0f},
            {467.0f, 524.0f}, {455.0f, 535.0f}, {451.0f, 544.0f}, {450.0f, 559.0f},
            {455.0f, 572.0f}, {465.0f, 582.0f}, {474.0f, 586.0f}, {488.0f, 587.0f},
            {521.0f, 581.0f}, {565.0f, 579.0f}, {619.0f, 586.0f}, {675.0f, 605.0f},
            {733.0f, 639.0f}, {768.0f, 655.0f}, {796.0f, 663.0f}, {833.0f, 668.0f},
            {879.0f, 666.0f}, {927.0f, 654.0f}, {973.0f, 631.0f}, {1000.0f, 611.0f},
            {1020.0f, 592.0f}, {1024.0f, 592.0f}, {1032.0f, 665.0f}, {1032.0f, 738.0f},
            {1026.0f, 798.0f}, {1015.0f, 850.0f}, {997.0f, 902.0f}, {973.0f, 947.0f},
            {949.0f, 978.0f}, {927.0f, 1000.0f}, {911.0f, 1012.0f}, {878.0f, 1029.0f},
            {855.0f, 1036.0f}, {828.0f, 1040.0f}, {391.0f, 1039.0f}, {348.0f, 1028.0f},
            {312.0f, 1008.0f}, {279.0f, 981.0f}, {248.0f, 949.0f}, {235.0f, 932.0f},
            {213.0f, 895.0f}, {197.0f, 847.0f}, {193.0f, 817.0f}, {193.0f, 788.0f},
            {196.0f, 761.0f}, {206.0f, 719.0f}, {226.0f, 667.0f}, {255.0f, 613.0f},
            {296.0f, 554.0f}, {301.0f, 542.0f}, {301.0f, 527.0f}, {298.0f, 519.0f},
            {290.0f, 509.0f}, {262.0f, 493.0f}, {231.0f, 469.0f}, {206.0f, 443.0f},
            {185.0f, 414.0f}, {172.0f, 390.0f}, {160.0f, 359.0f}, {148.0f, 277.0f},
            {156.0f, 220.0f}, {165.0f, 192.0f}, {176.0f, 168.0f}, {196.0f, 136.0f},
            {216.0f, 112.0f}
        };
        append(bodyCutout);
        constexpr float wingOutline[][2] = {
            {397.0f, 799.0f}, {403.0f, 829.0f}, {418.0f, 864.0f}, {438.0f, 892.0f},
            {459.0f, 912.0f}, {487.0f, 930.0f}, {515.0f, 941.0f}, {549.0f, 947.0f},
            {582.0f, 946.0f}, {632.0f, 936.0f}, {666.0f, 924.0f}, {711.0f, 901.0f},
            {742.0f, 880.0f}, {780.0f, 848.0f}, {824.0f, 801.0f}, {860.0f, 752.0f},
            {861.0f, 741.0f}, {856.0f, 734.0f}, {851.0f, 732.0f}, {829.0f, 732.0f},
            {813.0f, 729.0f}, {782.0f, 718.0f}, {763.0f, 708.0f}, {731.0f, 684.0f},
            {692.0f, 659.0f}, {628.0f, 628.0f}, {584.0f, 616.0f}, {539.0f, 616.0f},
            {512.0f, 622.0f}, {477.0f, 638.0f}, {448.0f, 660.0f}, {430.0f, 680.0f},
            {418.0f, 698.0f}, {402.0f, 736.0f}, {397.0f, 763.0f}
        };
        append(wingOutline);
        constexpr float wingCutout[][2] = {
            {429.0f, 786.0f}, {431.0f, 757.0f}, {435.0f, 741.0f}, {446.0f, 716.0f},
            {465.0f, 690.0f}, {495.0f, 666.0f}, {524.0f, 653.0f}, {548.0f, 648.0f},
            {574.0f, 648.0f}, {592.0f, 651.0f}, {633.0f, 666.0f}, {689.0f, 696.0f},
            {752.0f, 740.0f}, {777.0f, 752.0f}, {811.0f, 763.0f}, {786.0f, 794.0f},
            {759.0f, 822.0f}, {725.0f, 851.0f}, {693.0f, 873.0f}, {639.0f, 899.0f},
            {604.0f, 909.0f}, {572.0f, 914.0f}, {549.0f, 914.0f}, {523.0f, 909.0f},
            {494.0f, 896.0f}, {475.0f, 882.0f}, {454.0f, 859.0f}, {440.0f, 834.0f},
            {432.0f, 810.0f}
        };
        append(wingCutout);
        constexpr float eye[][2] = {
            {304.0f, 255.0f}, {290.0f, 260.0f}, {282.0f, 267.0f}, {277.0f, 276.0f},
            {275.0f, 288.0f}, {277.0f, 298.0f}, {287.0f, 312.0f}, {294.0f, 316.0f},
            {308.0f, 319.0f}, {318.0f, 317.0f}, {332.0f, 307.0f}, {338.0f, 295.0f},
            {339.0f, 285.0f}, {334.0f, 270.0f}, {327.0f, 262.0f}, {316.0f, 256.0f}
        };
        append(eye);
        return path;
    }();
    const auto area = juce::Rectangle<float>(20.0f, 20.0f).withCentre(bounds.getCentre());
    g.fillPath(duck, duck.getTransformToScaleToFit(area, true));
}
// One disabled text shade for all sequencer captions and values, including
// JUCE's internal slider/combobox labels. Keep geometry opacity separate.
constexpr float sequencerDisabledOpacity = 0.48f;
bool sequencerDimmed(juce::Component& component)
{
    for (auto* current = &component; current != nullptr; current = current->getParentComponent())
        if (static_cast<bool>(current->getProperties().getWithDefault("sequencerDimmed", false)))
            return true;
    return false;
}
juce::Colour sequencerDisabledText(juce::Component& component)
{
    const auto& palette = expanseTheme::getPalette(component.getLookAndFeel());
    return expanseTheme::colour(palette, expanseTheme::sequencerPanelBackground).interpolatedWith(
        expanseTheme::colour(palette, expanseTheme::text), sequencerDisabledOpacity);
}
struct ScopedSequencerGraphicsDim
{
    juce::Graphics& graphics;
    bool dim;
    ScopedSequencerGraphicsDim(juce::Graphics& g, juce::Component& component)
        : graphics(g), dim(sequencerDimmed(component))
    { if (dim) graphics.beginTransparencyLayer(sequencerDisabledOpacity); }
    ~ScopedSequencerGraphicsDim() { if (dim) graphics.endTransparencyLayer(); }
};

juce::String parameterHelp(const juce::String& title,
                           const juce::String& description)
{
    // Normalize embedded line breaks; the information strip wraps at natural width.
    return title.toUpperCase() + " | "
        + description.replaceCharacters("\r\n", "  ").trim();
}

// Help is editor metadata, never JUCE's native popup-tooltip text.
void setStripHelp(juce::Component& component, const juce::String& description)
{
    component.getProperties().set("expanseStripHelp", description);
    if (auto* tooltip = dynamic_cast<juce::SettableTooltipClient*>(&component))
        tooltip->setTooltip(description);
}

juce::String getStripHelp(const juce::Component& component)
{
    return component.getProperties().getWithDefault("expanseStripHelp", juce::var{}).toString();
}

void setPairedStripHelp(juce::Component& control, juce::Component& heading,
                        juce::String title, const juce::String& description)
{
    control.setName(title);
    heading.setName(title);
    setStripHelp(control, description);
    setStripHelp(heading, description);
}

const juce::Component* resolveStripHelpOwner(const juce::Component* hit,
                                             const juce::Component& scope)
{
    const juce::Component* owner = nullptr;
    for (auto* component = hit; component != nullptr && component != &scope;
         component = component->getParentComponent())
    {
        if (getStripHelp(*component).isNotEmpty() && component->getName().isNotEmpty())
            owner = component;
    }
    return owner;
}

juce::String resolvedStripHelp(const juce::Component* hit, const juce::Component& scope)
{
    if (const auto* owner = resolveStripHelpOwner(hit, scope))
        return parameterHelp(owner->getName(), getStripHelp(*owner));
    return {};
}

juce::Array<juce::File> presetFilesInFolder(const juce::File& folder)
{
    juce::Array<juce::File> files;
    if (! folder.isDirectory())
        return files;

    folder.findChildFiles(files, juce::File::findFiles, false);
    files.removeIf([](const juce::File& file)
    {
        return ! file.hasFileExtension(presetFileExtension);
    });
    std::sort(files.begin(), files.end(),
              [](const juce::File& first, const juce::File& second)
              {
                  return first.getFileNameWithoutExtension().compareNatural(
                             second.getFileNameWithoutExtension(), true) < 0;
              });
    return files;
}

juce::Path makeStarPath(juce::Rectangle<float> bounds)
{
    juce::Path path;
    const auto centre = bounds.getCentre();
    const float outerRadius = 0.5f * juce::jmin(bounds.getWidth(),
                                                bounds.getHeight());
    const float innerRadius = outerRadius * 0.43f;
    for (int point = 0; point < 10; ++point)
    {
        const float radius = (point % 2 == 0) ? outerRadius : innerRadius;
        const float angle = -juce::MathConstants<float>::halfPi
            + static_cast<float>(point)
                * juce::MathConstants<float>::pi / 5.0f;
        const juce::Point<float> position(
            centre.x + std::cos(angle) * radius,
            centre.y + std::sin(angle) * radius);
        if (point == 0)
            path.startNewSubPath(position);
        else
            path.lineTo(position);
    }
    path.closeSubPath();
    return path;
}

struct InterfaceSettings
{
    bool sequencerOpen = false;
    bool sequencerAnimate = false;
};

InterfaceSettings loadInterfaceSettings()
{
    InterfaceSettings settings;
    const auto file = ExpanseAudioProcessor::getSettingsDirectory()
        .getChildFile("Settings.ini");
    if (! file.existsAsFile())
        return settings;

    juce::StringArray lines;
    lines.addLines(file.loadFileAsString());
    bool inGuiSection = false;
    for (auto line : lines)
    {
        line = line.trim();
        if (line.startsWithChar('['))
        {
            inGuiSection = line.equalsIgnoreCase("[GUI]");
            continue;
        }
        if (! inGuiSection)
            continue;

        const int separator = line.indexOfChar('=');
        if (separator <= 0)
            continue;
        const auto key = line.substring(0, separator).trim();
        const auto value = line.substring(separator + 1).trim();
        if (key.equalsIgnoreCase("SequencerOpen"))
            settings.sequencerOpen = value.getIntValue() != 0;
        else if (key.equalsIgnoreCase("SequencerAnimate"))
            settings.sequencerAnimate = value.getIntValue() != 0;
    }
    return settings;
}

class PresetPopupList final : public juce::PopupMenu::CustomComponent,
                              private juce::ListBoxModel
{
public:
    PresetPopupList(juce::Array<juce::File> filesToUse,
                    const juce::File& currentFile,
                    const expanseTheme::Palette& paletteToUse,
                    std::function<void(const juce::File&)> selectionCallback)
        : juce::PopupMenu::CustomComponent(false),
          files(std::move(filesToUse)),
          palette(paletteToUse),
          onSelected(std::move(selectionCallback)),
          list("Preset quick list", this)
    {
        list.setRowHeight(rowHeight);
        list.setColour(juce::ListBox::backgroundColourId,
                       expanseTheme::colour(palette,expanseTheme::menuBackground));
        list.setColour(juce::ListBox::outlineColourId,
                       juce::Colours::transparentBlack);
        list.setOutlineThickness(0);
        addAndMakeVisible(list);
        list.updateContent();

        const int currentRow = files.indexOf(currentFile);
        if (currentRow >= 0)
        {
            list.selectRow(currentRow, false, false);
            rowToReveal = currentRow;
        }
    }

    void getIdealSize(int& idealWidth, int& idealHeight) override
    {
        idealWidth = 224;
        idealHeight = juce::jmax(1, juce::jmin(maximumVisibleRows,
                                               files.size())) * rowHeight + 4;
    }

    void resized() override
    {
        // Leave the same two-pixel frame visible as the Mode and Type menus.
        list.setBounds(getLocalBounds().reduced(2));
        if (rowToReveal >= 0)
        {
            list.scrollToEnsureRowIsOnscreen(rowToReveal);
            rowToReveal = -1;
        }
    }

private:
    int getNumRows() override
    {
        return files.size();
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height,
                          bool rowIsSelected) override
    {
        if (! juce::isPositiveAndBelow(row, files.size()))
            return;

        if (rowIsSelected)
        {
            g.setColour(expanseTheme::mapColour(palette, juce::Colour(0xff2a3037)));
            g.fillRoundedRectangle(3.0f, 1.0f,
                                   static_cast<float>(width - 6),
                                   static_cast<float>(height - 2), 2.0f);
        }

        g.setColour(rowIsSelected
            ? expanseTheme::mapColour(palette, knobIndicatorColour).brighter(0.28f)
            : expanseTheme::mapColour(palette, knobValueColour));
        g.setFont(getLookAndFeel().getPopupMenuFont());
        g.drawFittedText(files.getReference(row).getFileNameWithoutExtension(),
                         8, 0, juce::jmax(0, width - 16), height,
                         juce::Justification::centredLeft, 1, 0.75f);
    }

    void listBoxItemClicked(int row, const juce::MouseEvent&) override
    {
        chooseRow(row);
    }

    void returnKeyPressed(int row) override
    {
        chooseRow(row);
    }

    void chooseRow(int row)
    {
        if (! juce::isPositiveAndBelow(row, files.size()))
            return;

        if (onSelected)
            onSelected(files.getReference(row));
        triggerMenuItem();
    }

    static constexpr int rowHeight = 20;
    static constexpr int maximumVisibleRows = 20;
    juce::Array<juce::File> files;
    const expanseTheme::Palette& palette;
    std::function<void(const juce::File&)> onSelected;
    juce::ListBox list;
    int rowToReveal = -1;
};
}

class ExpanseAudioProcessorEditor::FolderTreeItem final
    : public juce::TreeViewItem
{
public:
    FolderTreeItem(juce::File directoryToUse,
                   std::function<void(const juce::File&, bool)>
                       selectionCallback,
                   std::function<void(const juce::File&, bool,
                                      juce::Point<int>)> contextCallback,
                   bool favouriteItem = false,
                   int depth = 0)
        : directory(std::move(directoryToUse)),
          onSelected(std::move(selectionCallback)),
          onContext(std::move(contextCallback)),
          isFavouriteItem(favouriteItem)
    {
        if (isFavouriteItem || depth >= 32)
            return;

        if (depth == 0)
            addSubItem(new FolderTreeItem(
                directory, onSelected, onContext, true, depth + 1));

        juce::Array<juce::File> childDirectories;
        directory.findChildFiles(childDirectories, juce::File::findDirectories,
                                 false);
        std::sort(childDirectories.begin(), childDirectories.end(),
                  [](const juce::File& first, const juce::File& second)
                  {
                      return first.getFileName().compareNatural(
                                 second.getFileName(), true) < 0;
                  });
        for (const auto& child : childDirectories)
            if (! child.isSymbolicLink())
                addSubItem(new FolderTreeItem(
                    child, onSelected, onContext, false, depth + 1));
    }

    bool mightContainSubItems() override
    {
        return getNumSubItems() > 0;
    }

    juce::String getUniqueName() const override
    {
        return isFavouriteItem
            ? directory.getFullPathName() + "::Favourites"
            : directory.getFullPathName();
    }

    int getItemHeight() const override
    {
        return 22;
    }

    void paintItem(juce::Graphics& g, int width, int height) override
    {
        if (isSelected())
        {
            g.setColour(expanseTheme::ink(*this, presetAccentColour).withAlpha(0.30f));
            g.fillRoundedRectangle(0.0f, 1.0f, static_cast<float>(width),
                                   static_cast<float>(height - 2), 3.0f);
        }

        if (isFavouriteItem)
        {
            g.setColour(isSelected() ? expanseTheme::ink(*this, knobIndicatorColour)
                                     : expanseTheme::ink(*this, knobLabelColour).brighter(0.12f));
            g.fillPath(makeStarPath({ 2.0f,
                static_cast<float>(height) * 0.5f - 6.0f,
                12.0f, 12.0f }));
        }
        else
        {
            const auto folderBounds = juce::Rectangle<float>(
                2.0f, static_cast<float>(height) * 0.5f - 5.0f,
                13.0f, 10.0f);
            g.setColour(isSelected() ? expanseTheme::ink(*this, knobIndicatorColour)
                                     : expanseTheme::ink(*this, knobLabelColour).brighter(0.12f));
            g.fillRoundedRectangle(folderBounds, 1.5f);
            g.fillRect(folderBounds.getX() + 1.5f,
                       folderBounds.getY() - 2.0f, 5.0f, 3.0f);
        }
        g.setColour(isSelected() ? juce::Colours::white
                                 : expanseTheme::ink(*this, knobValueColour));
        g.setFont(juce::Font(juce::FontOptions(11.0f)));
        g.drawFittedText(isFavouriteItem ? "Favourites"
                                         : directory.getFileName(),
                         21, 0, juce::jmax(0, width - 24), height,
                         juce::Justification::centredLeft, 1);
    }

    void itemSelectionChanged(bool isNowSelected) override
    {
        if (isNowSelected && onSelected)
            onSelected(directory, isFavouriteItem);
        repaintItem();
    }

    void itemClicked(const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu() && onContext)
            onContext(directory, isFavouriteItem,
                      event.getScreenPosition());
    }

    FolderTreeItem* findItemForDirectory(const juce::File& target,
                                         bool findFavourites = false)
    {
        if (isFavouriteItem == findFavourites
            && (findFavourites || directory == target))
            return this;

        for (int index = 0; index < getNumSubItems(); ++index)
            if (auto* child = dynamic_cast<FolderTreeItem*>(getSubItem(index)))
                if (auto* match = child->findItemForDirectory(
                        target, findFavourites))
                    return match;
        return nullptr;
    }

private:
    juce::File directory;
    std::function<void(const juce::File&, bool)> onSelected;
    std::function<void(const juce::File&, bool, juce::Point<int>)> onContext;
    bool isFavouriteItem = false;
};

namespace
{
void setParameterActualValue(juce::RangedAudioParameter* parameter,
                             float actualValue)
{
    if (parameter == nullptr)
        return;
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(parameter->convertTo0to1(actualValue));
    parameter->endChangeGesture();
}
}

class ExpanseAudioProcessorEditor::SequencerPanel final
    : public juce::Component
{
public:
    class StepGrid final : public juce::Component,
                           public juce::SettableTooltipClient
    {
    public:
        StepGrid(ExpanseAudioProcessor& audioProcessor,
                 LookAndFeel& sharedLookAndFeelToUse,
                 LookAndFeel& compactLookAndFeelToUse,
                 std::function<void(const juce::String&)> helpCallback, int bank)
            : processor(audioProcessor), bankIndex(bank),
              sharedPopupLookAndFeel(sharedLookAndFeelToUse),
              compactPopupLookAndFeel(compactLookAndFeelToUse), stepHelp(std::move(helpCallback))
        {
            for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
            {
                steps[static_cast<size_t>(step)]
                    = processor.parameters.getParameter(
                        expansefx::sequencer::stepParameterId(step, bankIndex));
                gateSteps[static_cast<size_t>(step)]
                    = processor.parameters.getParameter(
                        expansefx::sequencer::gateStepParameterId(step));
            }
            masterPower = processor.parameters.getRawParameterValue("sequencerMasterEnabled");
            bankPower = processor.parameters.getRawParameterValue(expansefx::sequencer::bankId("sequencerEnabled", bankIndex));
            gateModeValue = processor.parameters.getRawParameterValue("sequencerGateMode");
            start = processor.parameters.getRawParameterValue(expansefx::sequencer::bankId("sequencerStart", bankIndex));
            end = processor.parameters.getRawParameterValue(expansefx::sequencer::bankId("sequencerEnd", bankIndex));
            peak = processor.parameters.getRawParameterValue(expansefx::sequencer::bankId("sequencerPeak", bankIndex));
            move = processor.parameters.getRawParameterValue(expansefx::sequencer::bankId("sequencerMove", bankIndex));
            attack = processor.parameters.getRawParameterValue(
                expansefx::sequencer::bankId("sequencerAttack", bankIndex));
            release = processor.parameters.getRawParameterValue(
                expansefx::sequencer::bankId("sequencerRelease", bankIndex));
            setMouseCursor(juce::MouseCursor::NormalCursor);
            setStripHelp(*this, "Click or drag vertically to set the sequencer steps; scroll to adjust; hold Shift before dragging or scrolling for fine adjustment");
        }

        void setAccent(juce::Colour colour)
        {
            accent = colour;
            repaint();
        }

        void setPolarityMode(int newMode)
        {
            newMode = juce::jlimit(0, 2, newMode);
            if (polarityMode == newMode)
                return;

            polarityMode = newMode;
            repaint();
        }

        void paint(juce::Graphics& graphics) override
        {
            const auto whole = getLocalBounds().toFloat();
            graphics.setColour(expanseTheme::ink(*this, juce::Colour(0xff10151a)));
            graphics.fillRoundedRectangle(whole, 5.0f);
            const auto graph = graphBounds();
            const float columnWidth = graph.getWidth()
                                    / expansefx::sequencer::stepCount;
            const bool isBipolar = polarityMode == 1;
            const bool isNegative = polarityMode == 2;
            const int first = juce::jlimit(0, 30,
                juce::roundToInt(start != nullptr ? start->load() : 1.0f) - 1);
            const int last = juce::jlimit(first + 1, 31,
                juce::roundToInt(end != nullptr ? end->load() : 32.0f) - 1);
            // The shared gate row must remain independently visible and editable.
            const bool masterOn = masterPower != nullptr && masterPower->load() >= 0.5f;
            const bool bankOn = masterOn && bankPower != nullptr && bankPower->load() >= 0.5f;
            // Gate processing uses SEQ 1's clock and is bypassed in OFF mode.
            const bool gateOn = gateModeValue != nullptr && juce::roundToInt(gateModeValue->load()) != 3;
            const auto displaySteps = processor.getSequencerDisplaySteps(bankIndex);
            const int active = bankOn ? displaySteps.sequence : -1;
            if (! bankOn)
                graphics.beginTransparencyLayer(0.48f);

            std::array<float, expansefx::sequencer::stepCount> values {};
            float patternMinimum = 1.0f;
            float patternMaximum = 0.0f;
            for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
            {
                const auto index = static_cast<size_t>(step);
                values[index] = steps[index] != nullptr
                    ? steps[index]->convertFrom0to1(steps[index]->getValue())
                    : 1.0f;
                patternMinimum = juce::jmin(patternMinimum, values[index]);
                patternMaximum = juce::jmax(patternMaximum, values[index]);
            }
            const float peakValue = peak != nullptr ? peak->load() : 0.0f;
            const float moveValue = move != nullptr ? move->load() : 0.0f;
            for (auto& value : values)
                value = expansefx::sequencer::applyDepthOffset(
                    value, patternMinimum, patternMaximum,
                    peakValue, moveValue, isBipolar);

            const auto displayedMagnitude = [isBipolar](float canonical)
            {
                return isBipolar ? juce::jlimit(0.0f, 1.0f, canonical)
                    : juce::jlimit(0.0f, 1.0f, 2.0f * canonical - 1.0f);
            };
            const auto displayY = [graph, isBipolar, isNegative,
                                   &displayedMagnitude](float canonical)
            {
                const float displayed = displayedMagnitude(canonical);
                if (isBipolar)
                    return graph.getBottom() - graph.getHeight() * displayed;
                return isNegative ? graph.getY()
                                      + graph.getHeight() * displayed
                                  : graph.getBottom()
                                      - graph.getHeight() * displayed;
            };
            if (isBipolar)
            {
                graphics.setColour(accent.withAlpha(0.22f));
                graphics.drawHorizontalLine(
                    juce::roundToInt(graph.getCentreY()), graph.getX(),
                    graph.getRight());
            }

            graphics.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
            {
                const float x = graph.getX() + columnWidth * step;
                const auto cell = juce::Rectangle<float>(
                    x, graph.getY(), columnWidth, graph.getHeight());
                if ((step / 4) % 2 != 0)
                {
                    graphics.setColour(expanseTheme::ink(*this, juce::Colour(0x0dffffff)));
                    graphics.fillRect(cell);
                }
                if (step == active)
                {
                    graphics.setColour(accent.withAlpha(0.22f));
                    graphics.fillRect(cell);
                }
                const float displayed = displayedMagnitude(
                    values[static_cast<size_t>(step)]);
                graphics.setColour(accent.withAlpha(
                    step == active ? 0.95f : 0.68f));
                if (isBipolar)
                {
                    const float y = graph.getBottom()
                                  - graph.getHeight() * displayed;
                    graphics.fillRect(x + 1.0f,
                        juce::jmin(y, graph.getCentreY()),
                        juce::jmax(1.0f, columnWidth - 2.0f),
                        std::abs(y - graph.getCentreY()));
                }
                else
                {
                    const float y = displayY(values[static_cast<size_t>(step)]);
                    graphics.fillRect(x + 1.0f,
                        isNegative ? graph.getY() : y,
                        juce::jmax(1.0f, columnWidth - 2.0f),
                        juce::jmax(0.0f, graph.getHeight() * displayed));
                }
                graphics.setColour(expanseTheme::ink(*this, juce::Colour(0x553b4650)));
                graphics.drawVerticalLine(juce::roundToInt(x + columnWidth),
                                           graph.getY(), graph.getBottom());
            }

            const float attackValue = juce::jlimit(
                0.0f, 1.0f, attack != nullptr ? attack->load() : 0.0f);
            const float releaseValue = juce::jlimit(
                0.0f, 1.0f, release != nullptr ? release->load() : 0.0f);
            juce::Path envelope;
            constexpr int pointsPerStep = 16;
            for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
            {
                const int previous = (step - 1
                    + expansefx::sequencer::stepCount)
                    % expansefx::sequencer::stepCount;
                for (int point = 0; point <= pointsPerStep; ++point)
                {
                    const float position = static_cast<float>(point)
                                         / static_cast<float>(pointsPerStep);
                    const float value = expansefx::sequencer::transition(
                        values[static_cast<size_t>(previous)],
                        values[static_cast<size_t>(step)], position,
                        attackValue, releaseValue);
                    const float x = graph.getX() + columnWidth
                        * (static_cast<float>(step) + position);
                    const float y = displayY(value);
                    if (step == 0 && point == 0)
                        envelope.startNewSubPath(x, y);
                    else
                        envelope.lineTo(x, y);
                }
            }
            graphics.setColour(expanseTheme::ink(*this, juce::Colour(0xb0000000)));
            graphics.strokePath(envelope, juce::PathStrokeType(3.2f));
            graphics.setColour(accent.brighter(0.50f));
            graphics.strokePath(envelope, juce::PathStrokeType(1.35f));
            for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
            {
                if (step >= first && step <= last)
                    continue;
                const float x = graph.getX() + columnWidth * step;
                graphics.setColour(expanseTheme::ink(*this, juce::Colour(0xb0101419)));
                graphics.fillRect(x, graph.getY(), columnWidth,
                                  graph.getHeight());
            }
            graphics.setColour(accent.withAlpha(0.72f));
            graphics.drawRoundedRectangle(graph, 4.0f, 1.1f);
            if (! bankOn)
                graphics.endTransparencyLayer();
            graphics.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            graphics.setColour(bankOn ? expanseTheme::ink(*this, knobLabelColour)
                                      : sequencerDisabledText(*this));
            for (int step = 0; step < expansefx::sequencer::stepCount; step += 4)
                graphics.drawText(juce::String(step + 1),
                    juce::roundToInt(graph.getX() + columnWidth * step), 0,
                    juce::roundToInt(columnWidth * 4.0f), 12,
                    juce::Justification::centredLeft);

            if (! gateOn)
                graphics.beginTransparencyLayer(0.48f);
            const auto gateColour = processor.sequencerColour(0);
            const int gateActive = gateOn ? displaySteps.gate : -1;
            const int gateFirst = juce::jlimit(0, 30, juce::roundToInt(processor.parameters.getRawParameterValue("sequencerStart")->load()) - 1);
            const int gateLast = juce::jlimit(gateFirst + 1, 31, juce::roundToInt(processor.parameters.getRawParameterValue("sequencerEnd")->load()) - 1);
            const auto gateRow = gateBounds();
            const float gateColumnWidth = gateRow.getWidth()
                                        / expansefx::sequencer::stepCount;
            for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
            {
                const auto index = static_cast<size_t>(step);
                const float x = gateRow.getX() + gateColumnWidth * step;
                const auto cell = juce::Rectangle<float>(
                    x + 1.0f, gateRow.getY(),
                    juce::jmax(1.0f, gateColumnWidth - 2.0f),
                    gateRow.getHeight());
                const auto mode = gateSteps[index] != nullptr
                    ? expansefx::sequencer::gateStepModeFromChoice(
                        gateSteps[index]->convertFrom0to1(
                            gateSteps[index]->getValue()))
                    : expansefx::sequencer::GateStepMode::rest;
                const auto cellAccent = gateColour.withAlpha(
                    step == gateActive ? 0.95f : 0.72f);

                graphics.setColour(expanseTheme::ink(*this, juce::Colour(0xff111820)));
                graphics.fillRoundedRectangle(cell, 2.0f);
                if (mode == expansefx::sequencer::GateStepMode::shortStep)
                {
                    auto fill = cell.reduced(2.0f);
                    fill.setWidth(fill.getWidth() * 0.5f);
                    graphics.setColour(cellAccent);
                    graphics.fillRoundedRectangle(fill, 1.5f);
                }
                else if (mode == expansefx::sequencer::GateStepMode::longStep
                         || mode == expansefx::sequencer::GateStepMode::rest)
                {
                    graphics.setColour(cellAccent);
                    graphics.fillRoundedRectangle(cell.reduced(2.0f), 1.5f);
                    if (mode == expansefx::sequencer::GateStepMode::rest)
                    {
                        const auto centre = cell.getCentre();
                        const float halfWidth = cell.getWidth() * 0.22f;
                        const float halfHeight = cell.getHeight() * 0.19f;
                        juce::Path arrow;
                        arrow.startNewSubPath(centre.x - halfWidth, centre.y);
                        arrow.lineTo(centre.x + halfWidth, centre.y);
                        arrow.startNewSubPath(centre.x + halfWidth, centre.y);
                        arrow.lineTo(centre.x + halfWidth - halfHeight,
                                     centre.y - halfHeight);
                        arrow.startNewSubPath(centre.x + halfWidth, centre.y);
                        arrow.lineTo(centre.x + halfWidth - halfHeight,
                                     centre.y + halfHeight);
                        graphics.setColour(expanseTheme::ink(*this, juce::Colour(0xff10151a))
                                               .withAlpha(0.88f));
                        graphics.strokePath(
                            arrow, juce::PathStrokeType(1.25f));
                    }
                }

                graphics.setColour(
                    mode == expansefx::sequencer::GateStepMode::off
                        ? expanseTheme::ink(*this, knobTrackColour) : cellAccent.brighter(0.18f));
                graphics.drawRoundedRectangle(
                    cell, 2.0f, step == gateActive ? 1.4f : 0.8f);
                if (step < gateFirst || step > gateLast)
                {
                    graphics.setColour(expanseTheme::ink(*this, juce::Colour(0xb0101419)));
                    graphics.fillRoundedRectangle(cell, 2.0f);
                }
            }
            if (! gateOn)
                graphics.endTransparencyLayer();
        }

        void mouseDown(const juce::MouseEvent& event) override
        {
            if (event.mods.isPopupMenu())
            {
                if (gateBounds().contains(event.position))
                    showGateMenu();
                else
                    showPatternMenu();
                return;
            }
            lastEditedCell = -1;
            fineStepIndex = -1;
            editingGateRow = gateBounds().contains(event.position);
            if (editingGateRow)
            {
                cycleGateMode(event.position);
                return;
            }
            const auto graph = graphBounds();
            if (event.mods.isShiftDown() && graph.contains(event.position))
            {
                const int step = stepAt(event.position, graph);
                if (auto* parameter = steps[static_cast<std::size_t>(step)])
                {
                    fineStepIndex = step;
                    fineStepAnchor = event.position;
                    fineStepStart = parameter->convertFrom0to1(parameter->getValue());
                    updateStepHelp(event.position);
                }
                return;
            }
            editAt(event.position);
        }

        void mouseDrag(const juce::MouseEvent& event) override
        {
            if (editingGateRow)
                return;
            if (fineStepIndex >= 0)
            {
                // Relative precision edit of the selected step, without an
                // absolute jump on mouse-down or editing neighbouring steps.
                const float height = juce::jmax(1.0f, graphBounds().getHeight());
                const float direction = polarityMode == 2 ? -1.0f : 1.0f;
                const float span = polarityMode == 1 ? 1.0f : 0.5f;
                const float minimum = polarityMode == 1 ? 0.0f : 0.5f;
                const float delta = direction * span * 0.2f
                    * (fineStepAnchor.y - event.position.y) / height;
                setParameterActualValue(steps[static_cast<std::size_t>(fineStepIndex)],
                    juce::jlimit(minimum, 1.0f, fineStepStart + delta));
                updateStepHelp(fineStepAnchor);
                repaint();
                return;
            }
            editAt(event.position);
        }

        void mouseUp(const juce::MouseEvent&) override
        {
            lastEditedCell = -1;
            fineStepIndex = -1;
            editingGateRow = false;
        }

        void mouseEnter(const juce::MouseEvent& event) override
        {
            updateStepHelp(event.position);
        }

        void mouseMove(const juce::MouseEvent& event) override
        {
            updateStepHelp(event.position);
        }

        void mouseWheelMove(const juce::MouseEvent& event,
                            const juce::MouseWheelDetails& wheel) override
        {
            const auto graph = graphBounds();
            if (! graph.contains(event.position) || wheel.deltaY == 0.0f)
                return;
            const int step = stepAt(event.position, graph);
            auto* parameter = steps[static_cast<std::size_t>(step)];
            if (parameter == nullptr) return;
            const float minimum = polarityMode == 1 ? 0.0f : 0.5f;
            // Wheel movement follows the visible bar edge in every polarity.
            const float direction = polarityMode == 2 ? -1.0f : 1.0f;
            const float delta = direction * (wheel.deltaY > 0.0f ? 1.0f : -1.0f)
                * (event.mods.isShiftDown() ? 0.005f : 0.025f);
            const float value = parameter->convertFrom0to1(parameter->getValue());
            setParameterActualValue(parameter, juce::jlimit(minimum, 1.0f, value + delta));
            updateStepHelp(event.position);
            repaint();
        }

        void nudge(int direction)
        {
            processor.nudgeSequencerPattern(false, direction, bankIndex);
            repaint();
        }

        void nudgeGates(int direction)
        {
            processor.nudgeSequencerPattern(true, direction);
            repaint();
        }

        std::function<void()> onSaveRequested;

    private:
        static int stepAt(juce::Point<float> position, juce::Rectangle<float> graph)
        {
            return juce::jlimit(0, expansefx::sequencer::stepCount - 1,
                static_cast<int>(std::floor((position.x - graph.getX()) / graph.getWidth()
                    * expansefx::sequencer::stepCount)));
        }

        void updateStepHelp(juce::Point<float> position)
        {
            const auto graph = graphBounds();
            juce::String description("Click or drag vertically to set the sequencer steps; scroll to adjust; hold Shift before dragging or scrolling for fine adjustment");
            if (graph.contains(position))
            {
                const int step = stepAt(position, graph);
                if (auto* parameter = steps[static_cast<std::size_t>(step)])
                {
                    const float canonical = parameter->convertFrom0to1(parameter->getValue());
                    const float value = polarityMode == 1 ? (2.0f * canonical - 1.0f)
                        : juce::jmax(0.0f, 2.0f * canonical - 1.0f) * (polarityMode == 2 ? -1.0f : 1.0f);
                    description += " | Step " + juce::String(step + 1) + ": " + juce::String(value * 100.0f, 1) + "%";
                }
            }
            setStripHelp(*this, description);
            if (stepHelp != nullptr) stepHelp(parameterHelp("Steps", description));
        }

        juce::Rectangle<float> graphBounds() const
        {
            const auto gate = gateBounds();
            auto graph = getLocalBounds().toFloat().reduced(5.0f)
                .withTrimmedTop(12.0f);
            graph.setBottom(gate.getY() - 4.0f);
            return graph;
        }

        juce::Rectangle<float> gateBounds() const
        {
            const auto inner = getLocalBounds().toFloat().reduced(5.0f);
            const float columnWidth = inner.getWidth()
                                    / expansefx::sequencer::stepCount;
            const float height = juce::jmax(
                8.0f, std::floor(columnWidth * 0.60f));
            return { inner.getX(), inner.getBottom() - height,
                     inner.getWidth(), height };
        }

        void cycleGateMode(juce::Point<float> position)
        {
            const auto row = gateBounds();
            const int step = juce::jlimit(
                0, expansefx::sequencer::stepCount - 1,
                static_cast<int>(std::floor(
                    (position.x - row.getX()) / row.getWidth()
                        * expansefx::sequencer::stepCount)));
            auto* parameter = gateSteps[static_cast<size_t>(step)];
            if (parameter == nullptr)
                return;
            const int current = static_cast<int>(
                expansefx::sequencer::gateStepModeFromChoice(
                    parameter->convertFrom0to1(parameter->getValue())));
            const int next = (current + 1)
                % (static_cast<int>(
                    expansefx::sequencer::GateStepMode::rest) + 1);
            setParameterActualValue(parameter, static_cast<float>(next));
            repaint();
        }

        void editAt(juce::Point<float> position)
        {
            const auto graph = graphBounds();
            if (! graph.contains(position))
                return;
            const float column = (position.x - graph.getX()) / graph.getWidth()
                               * expansefx::sequencer::stepCount;
            const int step = juce::jlimit(0,
                expansefx::sequencer::stepCount - 1,
                static_cast<int>(std::floor(column)));
            const bool isBipolar = polarityMode == 1;
            const bool isNegative = polarityMode == 2;
            const float displayed = isBipolar
                ? juce::jlimit(0.0f, 1.0f,
                    (graph.getBottom() - position.y) / graph.getHeight())
                : juce::jlimit(0.0f, 1.0f,
                    (isNegative ? position.y - graph.getY()
                                : graph.getBottom() - position.y)
                        / graph.getHeight());
            const float canonical = isBipolar
                ? displayed : 0.5f + 0.5f * displayed;
            setParameterActualValue(steps[static_cast<size_t>(step)],
                                    canonical);
            lastEditedCell = step;
            updateStepHelp(position);
            repaint();
        }

        void showPatternMenu()
        {
            compactPopupLookAndFeel.setPopupBorderColour(
                sharedPopupLookAndFeel.getPopupBorderColour());
            juce::PopupMenu menu;
            menu.setLookAndFeel(&compactPopupLookAndFeel);
            menu.addItem(1, "Zero");
            menu.addItem(2, "Max");
            menu.addItem(3, "Min");
            menu.addItem(4, "Random");
            menu.addSeparator();
            menu.addItem(5, "Reset");
            menu.addItem(6, "Save Sequence...");
            menu.addSeparator();
            menu.addItem(7, "Copy");
            menu.addItem(8, "Paste", clipboardValid);
            const juce::Component::SafePointer<StepGrid> safeThis(this);
            menu.showMenuAsync(
                juce::PopupMenu::Options()
                    .withTargetComponent(this)
                    .withMinimumWidth(128)
                    .withStandardItemHeight(20),
                [safeThis](int result)
                {
                    if (safeThis == nullptr || result == 0)
                        return;
                    auto& grid = *safeThis;
                    const bool isBipolar = grid.polarityMode == 1;
                    if (result >= 1 && result <= 4)
                    {
                        juce::Random random;
                        for (auto* parameter : grid.steps)
                        {
                            const float value = result == 1 ? 0.5f
                                : result == 2 ? 1.0f
                                : result == 3 ? (isBipolar ? 0.0f : 0.5f)
                                : (isBipolar ? random.nextFloat()
                                             : 0.5f
                                                 + 0.5f * random.nextFloat());
                            setParameterActualValue(parameter, value);
                        }
                    }
                    else if (result == 5)
                    {
                        for (int step = 0;
                             step < expansefx::sequencer::stepCount; ++step)
                        {
                            auto* parameter = grid.steps[static_cast<size_t>(step)];
                            const auto saved = grid.processor.getSavedParameterValue(
                                expansefx::sequencer::stepParameterId(step, grid.bankIndex));
                            const float value = saved.has_value()
                                ? *saved
                                : parameter->convertFrom0to1(
                                      parameter->getDefaultValue());
                            setParameterActualValue(parameter, value);
                        }
                    }
                    else if (result == 6
                             && grid.onSaveRequested != nullptr)
                    {
                        grid.onSaveRequested();
                    }
                    else if (result == 7)
                    {
                        for (size_t index = 0; index < grid.steps.size(); ++index)
                            clipboard[index]
                                = grid.steps[index]->convertFrom0to1(
                                    grid.steps[index]->getValue());
                        clipboardValid = true;
                    }
                    else if (result == 8 && clipboardValid)
                    {
                        for (size_t index = 0; index < grid.steps.size(); ++index)
                            setParameterActualValue(grid.steps[index],
                                                    clipboard[index]);
                    }
                    grid.repaint();
                });
        }

        void showGateMenu()
        {
            compactPopupLookAndFeel.setPopupBorderColour(
                sharedPopupLookAndFeel.getPopupBorderColour());
            juce::PopupMenu menu;
            menu.setLookAndFeel(&compactPopupLookAndFeel);
            menu.addItem(1, "Short");
            menu.addItem(2, "Long");
            menu.addItem(3, "Rest");
            menu.addItem(4, "Off");
            menu.addItem(5, "Random");
            menu.addSeparator();
            menu.addItem(6, "Reset");
            menu.addSeparator();
            menu.addItem(7, "Copy");
            menu.addItem(8, "Paste", gateClipboardValid);
            const juce::Component::SafePointer<StepGrid> safeThis(this);
            menu.showMenuAsync(
                juce::PopupMenu::Options()
                    .withTargetComponent(this)
                    .withMinimumWidth(128)
                    .withStandardItemHeight(20),
                [safeThis](int result)
                {
                    if (safeThis == nullptr || result == 0)
                        return;
                    auto& grid = *safeThis;
                    if (result >= 1 && result <= 4)
                    {
                        const std::array<expansefx::sequencer::GateStepMode, 4>
                            modes
                            {
                                expansefx::sequencer::GateStepMode::shortStep,
                                expansefx::sequencer::GateStepMode::longStep,
                                expansefx::sequencer::GateStepMode::rest,
                                expansefx::sequencer::GateStepMode::off
                            };
                        const auto mode = modes[static_cast<size_t>(result - 1)];
                        for (auto* parameter : grid.gateSteps)
                            setParameterActualValue(
                                parameter, static_cast<float>(mode));
                    }
                    else if (result == 5)
                    {
                        juce::Random random;
                        for (auto* parameter : grid.gateSteps)
                            setParameterActualValue(parameter,
                                static_cast<float>(random.nextInt(4)));
                    }
                    else if (result == 6)
                    {
                        for (int step = 0;
                             step < expansefx::sequencer::stepCount; ++step)
                        {
                            auto* parameter = grid.gateSteps[
                                static_cast<size_t>(step)];
                            const auto saved = grid.processor
                                .getSavedParameterValue(
                                    expansefx::sequencer::gateStepParameterId(
                                        step));
                            const float value = saved.has_value()
                                ? *saved
                                : parameter->convertFrom0to1(
                                      parameter->getDefaultValue());
                            setParameterActualValue(parameter, value);
                        }
                    }
                    else if (result == 7)
                    {
                        for (size_t index = 0;
                             index < grid.gateSteps.size(); ++index)
                            gateClipboard[index] = grid.gateSteps[index]
                                ->convertFrom0to1(
                                    grid.gateSteps[index]->getValue());
                        gateClipboardValid = true;
                    }
                    else if (result == 8 && gateClipboardValid)
                    {
                        for (size_t index = 0;
                             index < grid.gateSteps.size(); ++index)
                            setParameterActualValue(grid.gateSteps[index],
                                                    gateClipboard[index]);
                    }
                    grid.repaint();
                });
        }

        ExpanseAudioProcessor& processor;
        const int bankIndex;
        LookAndFeel& sharedPopupLookAndFeel;
        LookAndFeel& compactPopupLookAndFeel;
        std::function<void(const juce::String&)> stepHelp;
        std::array<juce::RangedAudioParameter*,
                   expansefx::sequencer::stepCount> steps {};
        std::array<juce::RangedAudioParameter*,
                   expansefx::sequencer::stepCount> gateSteps {};
        std::atomic<float>* masterPower = nullptr;
        std::atomic<float>* bankPower = nullptr;
        std::atomic<float>* gateModeValue = nullptr;
        std::atomic<float>* start = nullptr;
        std::atomic<float>* end = nullptr;
        std::atomic<float>* peak = nullptr;
        std::atomic<float>* move = nullptr;
        std::atomic<float>* attack = nullptr;
        std::atomic<float>* release = nullptr;
        juce::Colour accent { controlAccentColour };
        int polarityMode = 0;
        int lastEditedCell = -1;
        int fineStepIndex = -1;
        juce::Point<float> fineStepAnchor;
        float fineStepStart = 0.5f;
        bool editingGateRow = false;
        inline static std::array<float,
                                 expansefx::sequencer::stepCount> clipboard {};
        inline static bool clipboardValid = false;
        inline static std::array<float,
                                 expansefx::sequencer::stepCount>
            gateClipboard {};
        inline static bool gateClipboardValid = false;
    };

    class TargetList final : public juce::Component,
                             public juce::DragAndDropTarget,
                             public juce::SettableTooltipClient
    {
    public:
        TargetList(ExpanseAudioProcessor& audioProcessor,
                   std::function<void(const juce::String&)> helpCallback,
                   std::function<juce::Colour()> themeAccentProvider, int bank)
            : processor(audioProcessor), bankIndex(bank), showHelp(std::move(helpCallback)),
              getThemeAccent(std::move(themeAccentProvider))
        {
            for (int slot = 0; slot < expansefx::sequencer::targetSlotCount;
                 ++slot)
            {
                choices[static_cast<size_t>(slot)]
                    = processor.parameters.getParameter(
                        choiceId(slot));
                enabled[static_cast<size_t>(slot)]
                    = processor.parameters.getParameter(
                        enabledId(slot));
                depths[static_cast<size_t>(slot)]
                    = processor.parameters.getParameter(
                        depthId(slot));
                phases[static_cast<size_t>(slot)]
                    = isEnv() ? nullptr : processor.parameters.getParameter(
                        expansefx::sequencer::targetPhaseParameterId(slot, bankIndex));
            }
            setName("Targets");
            setTooltip(isEnv()?"Drop an effect parameter here. Bipolar target Depth.":"Drop a parameter heading or switch here. Left dial: Depth; right dial: Phase.");
        }

        void visitMidiTargetDials(const std::function<void(juce::Component&, const juce::String&, juce::Rectangle<int>, bool)>& visit)
        {
            const auto slots = assignedSlots();
            for (int row = 0; row < visibleRowCount() && row + firstVisibleRow < static_cast<int>(slots.size()); ++row)
            {
                const int slot = slots[static_cast<std::size_t>(row + firstVisibleRow)];
                visit(*this, depthId(slot), dialBounds(row, false), true);
                if(isEnv()) visit(*this,enabledId(slot), {8,26+row*rowHeight,6,6},true);
                if (!isEnv()) visit(*this, expansefx::sequencer::targetPhaseParameterId(slot, bankIndex), dialBounds(row, true), true);
            }
        }

        bool isInterestedInDragSource(const SourceDetails& details) override
        {
            const auto description = details.description.toString();
            if (!description.startsWith(sequencerTargetDragPrefix)) return false;
            const int choice=expansefx::sequencer::targetChoiceForParameter(description.fromFirstOccurrenceOf(sequencerTargetDragPrefix,false,false));
            return isEnv() ? expansefx::sequencer::isEnvelopeDestination(choice) : choice>0;
        }

        void itemDragEnter(const SourceDetails&) override
        {
            dragOver = true;
            repaint();
        }

        void itemDragExit(const SourceDetails&) override
        {
            dragOver = false;
            repaint();
        }

        ~TargetList() override
        {
            closingTargetList = true;
            if(draggedDialParameter!=nullptr) draggedDialParameter->endChangeGesture();
            if (targetDialog != nullptr)
            {
                targetDialog->exitModalState(0);
                targetDialog->setLookAndFeel(nullptr);
                targetDialog.reset();
            }
        }

        void itemDropped(const SourceDetails& details) override
        {
            dragOver = false;
            repaint();
            if (targetDialog != nullptr) return;
            const int requested = expansefx::sequencer::targetChoiceForParameter(
                details.description.toString().fromFirstOccurrenceOf(
                    sequencerTargetDragPrefix, false, false));
            if (isEnv())
            {
                if (!processor.isEnvelopeTargetAssigned(requested) && !processor.addEnvelopeTarget(requested))
                    showTargetNotice("Envelope destination unavailable or all 16 slots are occupied.");
                repaint(); return;
            }
            using dca::targetOwnership::DropKind;
            const auto plan = processor.planSequencerTargetDrop(requested, bankIndex);
            switch (plan.kind)
            {
                case DropKind::unchanged: return;
                case DropKind::full:
                    showTargetNotice("SEQ " + juce::String(bankIndex + 1)
                        + " has no free target slots. No target assignments were changed.");
                    return;
                case DropKind::move: confirmTargetMove(requested, plan.source); return;
                case DropKind::add:
                    if (!processor.commitSequencerTargetDrop(requested, bankIndex, plan.source))
                        showTargetNotice("The target assignments changed. Please drop the parameter again.");
                    repaint();
                    return;
                default:
                    if (requested > 0) showTargetNotice("The target assignments are invalid. No target was changed.");
                    return;
            }
        }

        void paint(juce::Graphics& graphics) override
        {
            const bool bankDimmed = sequencerDimmed(*this);
            const auto dimInk = [bankDimmed](juce::Colour colour)
            { return bankDimmed ? colour.withMultipliedAlpha(sequencerDisabledOpacity) : colour; };
            graphics.setColour(dimInk(expanseTheme::ink(*this, juce::Colour(0xff10151a))));
            graphics.fillRoundedRectangle(getLocalBounds().toFloat(), 5.0f);
            graphics.setColour(dimInk(dragOver
                ? listColour().brighter(0.25f)
                : listColour().withAlpha(0.65f)));
            graphics.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f),
                                           5.0f, dragOver ? 2.0f : 1.0f);
            graphics.setColour(bankDimmed ? sequencerDisabledText(*this) : expanseTheme::ink(*this, knobLabelColour));
            graphics.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            graphics.drawText(isEnv() ? "ENV TARGETS" : "TARGETS", 5, 3, getWidth() - 10, 14,
                              juce::Justification::centred);
            graphics.setColour(dimInk(expanseTheme::ink(*this, knobIndicatorColour)));
            graphics.setFont(juce::FontOptions(12.5f, juce::Font::bold));
            if (!isEnv()) graphics.drawText("!!!", randomButtonBounds(),
                              juce::Justification::centred, false);
            const auto slots = assignedSlots();
            const auto depthColour = getThemeAccent();
            if (slots.empty())
            {
                graphics.setColour(bankDimmed ? sequencerDisabledText(*this) : expanseTheme::ink(*this, knobLabelColour).darker(0.25f));
                graphics.setFont(juce::FontOptions(10.5f));
                graphics.drawFittedText("DROP HEADINGS OR SWITCHES HERE",
                    8, 28, getWidth() - 16, getHeight() - 36,
                    juce::Justification::centred, 2);
                return;
            }
            const int visibleRows = juce::jmax(1, (getHeight() - 20) / rowHeight);
            const int maximumFirst = juce::jmax(
                0, static_cast<int>(slots.size()) - visibleRows);
            firstVisibleRow = juce::jlimit(0, maximumFirst, firstVisibleRow);
            for (int visibleRow = 0;
                 visibleRow < visibleRows
                    && firstVisibleRow + visibleRow
                        < static_cast<int>(slots.size());
                 ++visibleRow)
            {
                const int slot = slots[static_cast<size_t>(
                    firstVisibleRow + visibleRow)];
                const int y = 20 + visibleRow * rowHeight;
                const bool isEnabled = enabledForSlot(slot);
                graphics.setColour(dimInk(isEnabled
                                             ? listColour().withAlpha(0.18f)
                                             : expanseTheme::ink(*this, juce::Colour(0xff171c21))));
                graphics.fillRoundedRectangle(4.0f, static_cast<float>(y),
                    static_cast<float>(getWidth() - 8),
                    static_cast<float>(rowHeight - 2), 2.5f);
                graphics.setColour(dimInk(isEnabled ? listColour()
                                             : expanseTheme::ink(*this, knobTrackColour)));
                graphics.fillEllipse(8.0f, static_cast<float>(y + 6), 6.0f, 6.0f);

                const float rowAlpha = isEnabled ? 1.0f : 0.42f;
                for (const bool phaseDial : { false, true })
                {
                    if (isEnv() && phaseDial) continue;
                    const auto knob = dialBounds(visibleRow, phaseDial).toFloat();
                    graphics.setColour(dimInk(expanseTheme::ink(*this, juce::Colour(0xff090c0f)).withMultipliedAlpha(
                        rowAlpha)));
                    graphics.fillEllipse(knob);
                    graphics.setColour(dimInk(depthColour.withAlpha(
                        0.42f * rowAlpha)));
                    graphics.drawEllipse(knob.reduced(0.5f), 1.0f);
                    const float amount = dialValue(slot, phaseDial);
                    if (isEnv() ? std::abs(amount-0.5f)>0.0001f : amount > 0.0001f)
                    {
                        constexpr float startAngle =
                            juce::MathConstants<float>::pi * 1.20f;
                        constexpr float arcLength =
                            juce::MathConstants<float>::pi * 1.60f;
                        juce::Path arc;
                        const auto arcBounds = knob.reduced(2.5f);
                        arc.addCentredArc(
                            arcBounds.getCentreX(), arcBounds.getCentreY(),
                            arcBounds.getWidth() * 0.5f,
                            arcBounds.getHeight() * 0.5f, 0.0f,
                            isEnv()?startAngle+arcLength*juce::jmin(0.5f,amount):startAngle,
                            startAngle + arcLength * (isEnv()?juce::jmax(0.5f,amount):amount), true);
                        graphics.setColour(dimInk(depthColour.withAlpha(
                            0.90f * rowAlpha)));
                        graphics.strokePath(
                            arc, juce::PathStrokeType(
                                1.7f, juce::PathStrokeType::curved,
                                juce::PathStrokeType::rounded));
                    }

                }
                graphics.setColour(bankDimmed ? sequencerDisabledText(*this)
                    : (isEnabled ? expanseTheme::ink(*this, knobValueColour)
                                 : expanseTheme::ink(*this, knobLabelColour).darker(0.35f)));
                graphics.setFont(juce::FontOptions(10.5f,
                    isEnabled ? juce::Font::bold : juce::Font::plain));
                graphics.drawFittedText(expansefx::sequencer::targetName(choiceForSlot(slot)),
                    isEnv()?38:58, y + 1, getWidth() - (isEnv()?61:81),
                    rowHeight - 4, juce::Justification::centredLeft, 1);
                graphics.setColour(dimInk(expanseTheme::ink(*this, knobLabelColour)));
                const float closeX = static_cast<float>(getWidth() - 12);
                const float closeY = static_cast<float>(y)
                                   + 0.5f * static_cast<float>(rowHeight - 2);
                graphics.drawLine(closeX - 3.0f, closeY - 3.0f,
                                  closeX + 3.0f, closeY + 3.0f, 1.25f);
                graphics.drawLine(closeX + 3.0f, closeY - 3.0f,
                                  closeX - 3.0f, closeY + 3.0f, 1.25f);
            }
            if (canScrollUp())
            {
                graphics.setColour(dimInk(listColour()));
                const auto bounds = scrollUpBounds().toFloat();
                const auto centre = bounds.getCentre();
                graphics.drawLine(centre.x - 4.0f, centre.y + 2.0f,
                                  centre.x, centre.y - 2.0f, 1.6f);
                graphics.drawLine(centre.x, centre.y - 2.0f,
                                  centre.x + 4.0f, centre.y + 2.0f, 1.6f);
            }
            if (canScrollDown())
            {
                graphics.setColour(dimInk(listColour()));
                const auto bounds = scrollDownBounds().toFloat();
                const auto centre = bounds.getCentre();
                graphics.drawLine(centre.x - 4.0f, centre.y - 2.0f,
                                  centre.x, centre.y + 2.0f, 1.6f);
                graphics.drawLine(centre.x, centre.y + 2.0f,
                                  centre.x + 4.0f, centre.y - 2.0f, 1.6f);
            }
        }

        void mouseDown(const juce::MouseEvent& event) override
        {
            if (event.mods.isMiddleButtonDown())
            {
                resetDial(event, true);
                return;
            }
            if (!event.mods.isLeftButtonDown()) return;
            if (!isEnv() && randomButtonBounds().contains(event.getPosition()))
            {
                randomiseTargets();
                return;
            }
            if (canScrollUp() && scrollUpBounds().contains(event.getPosition()))
            {
                --firstVisibleRow;
                repaint();
                return;
            }
            if (canScrollDown()
                && scrollDownBounds().contains(event.getPosition()))
            {
                ++firstVisibleRow;
                repaint();
                return;
            }
            if (event.y < 20)
                return;
            const int row = (event.y - 20) / rowHeight + firstVisibleRow;
            const auto slots = assignedSlots();
            if (! juce::isPositiveAndBelow(row,
                                           static_cast<int>(slots.size())))
                return;
            const int slot = slots[static_cast<size_t>(row)];
            const int visibleRow = row - firstVisibleRow;
            const int dial = dialAt(visibleRow, event.getPosition());
            if (dial >= 0)
            {
                draggingPhase = dial == 1;
                draggedDialParameter = dialParameter(slot, draggingPhase);
                if (draggedDialParameter != nullptr)
                {
                    dragStartDialValue = dialValue(slot, draggingPhase);
                    dragStartY = event.y;
                    dialDragSensitivity = event.mods.isShiftDown() ? 600.0f : 120.0f;
                    draggedDialParameter->beginChangeGesture();
                }
            }
            else if (dialBounds(visibleRow, false).contains(event.getPosition())
                     || (!isEnv() && dialBounds(visibleRow, true).contains(event.getPosition())))
                return; // Empty corners are neither the knob nor the target row.
            else if (event.x >= getWidth() - 24)
                { if (isEnv()) processor.removeEnvelopeTarget(slot); else processor.removeSequencerTarget(bankIndex, slot); }
            else
                setParameterActualValue(enabled[static_cast<size_t>(slot)],
                                        enabledForSlot(slot) ? 0.0f : 1.0f);
            repaint();
        }

        void mouseDrag(const juce::MouseEvent& event) override
        {
            if (draggedDialParameter == nullptr)
                return;

            float value = juce::jlimit(
                0.0f, 1.0f,
                dragStartDialValue
                    + static_cast<float>(dragStartY - event.y) / dialDragSensitivity);
            if (isEnv())
                value=static_cast<float>(dca::centreDetent::snap(value,0.5,
                    draggedDialParameter->getValue(),value,0.5,
                    dialDragSensitivity>120?dca::centreDetent::Interaction::fineDrag:dca::centreDetent::Interaction::drag));
            draggedDialParameter->setValueNotifyingHost(
                draggedDialParameter->convertTo0to1(value));
            setDialTooltip(draggedDialParameter->convertFrom0to1(draggedDialParameter->getValue()), draggingPhase);
            repaint();
        }

        void mouseUp(const juce::MouseEvent&) override
        {
            if (draggedDialParameter != nullptr)
            {
                draggedDialParameter->endChangeGesture();
                draggedDialParameter = nullptr;
            }
        }

        void mouseDoubleClick(const juce::MouseEvent& event) override
        {
            if (event.mods.isLeftButtonDown() && !event.mods.isMiddleButtonDown() && !event.mods.isRightButtonDown())
                resetDial(event, false);
        }

        void resetDial(const juce::MouseEvent& event, bool init)
        {
            if (! isEnabled())
                return;
            const int row = (event.y - 20) / rowHeight + firstVisibleRow;
            const auto slots = assignedSlots();
            if (event.y < 20
                || ! juce::isPositiveAndBelow(
                    row, static_cast<int>(slots.size())))
                return;

            const int visibleRow = row - firstVisibleRow;
            const int dial = dialAt(visibleRow, event.getPosition());
            if (dial < 0)
                return;
            const bool phaseDial = dial == 1;
            const int slot = slots[static_cast<size_t>(row)];
            auto* parameter = dialParameter(slot, phaseDial);
            if (parameter == nullptr)
                return;
            if (draggedDialParameter != nullptr)
            {
                draggedDialParameter->endChangeGesture();
                draggedDialParameter = nullptr;
            }
            const auto saved = init ? std::optional<float>{}
                : processor.getSavedParameterValue(phaseDial
                    ? expansefx::sequencer::targetPhaseParameterId(slot, bankIndex)
                    : depthId(slot));
            const float value = saved.value_or(parameter->convertFrom0to1(parameter->getDefaultValue()));
            setParameterActualValue(parameter, value);
            setDialTooltip(parameter->convertFrom0to1(
                parameter->getValue()), phaseDial);
            repaint();
        }

        void mouseMove(const juce::MouseEvent& event) override
        {
            if (!isEnv() && randomButtonBounds().contains(event.getPosition()))
            {
                setMouseCursor(juce::MouseCursor::PointingHandCursor);
                const auto tooltip =
                    "Randomise target assignments, enabled states and individual Depths";
                setName("Randomise Targets");
                setTooltip(tooltip);
                if (showHelp != nullptr)
                    showHelp(parameterHelp("Randomise Targets", tooltip));
                return;
            }
            if ((canScrollUp()
                    && scrollUpBounds().contains(event.getPosition()))
                || (canScrollDown()
                    && scrollDownBounds().contains(event.getPosition())))
            {
                setMouseCursor(juce::MouseCursor::PointingHandCursor);
                const bool upwards = scrollUpBounds().contains(
                    event.getPosition());
                const auto tooltip = upwards ? "Show earlier targets"
                                             : "Show later targets";
                setName("Targets");
                setTooltip(tooltip);
                if (showHelp != nullptr)
                    showHelp(parameterHelp("Targets", tooltip));
                return;
            }

            const int row = (event.y - 20) / rowHeight + firstVisibleRow;
            const auto slots = assignedSlots();
            const int visibleRow = row - firstVisibleRow;
            if (event.y >= 20
                && juce::isPositiveAndBelow(
                    row, static_cast<int>(slots.size()))
                && dialAt(visibleRow, event.getPosition()) >= 0)
            {
                setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
                const bool phaseDial = dialAt(visibleRow, event.getPosition()) == 1;
                setDialTooltip(dialValue(slots[static_cast<size_t>(row)], phaseDial), phaseDial);
            }
            else
            {
                setMouseCursor(juce::MouseCursor::NormalCursor);
                setName("Targets");
                setTooltip(isEnv()?"Drop an effect parameter here. Bipolar target Depth.":"Drop a parameter label here. Left dial: Depth; right dial: Phase.");
                if (showHelp != nullptr)
                    showHelp(parameterHelp("Targets", getTooltip()));
            }
        }

        void mouseWheelMove(const juce::MouseEvent& event,
                            const juce::MouseWheelDetails& wheel) override
        {
            const auto slots = assignedSlots();
            const int row = (event.y - 20) / rowHeight + firstVisibleRow;
            const int visibleRow = row - firstVisibleRow;
            if (event.y >= 20
                && juce::isPositiveAndBelow(
                    row, static_cast<int>(slots.size()))
                && dialAt(visibleRow, event.getPosition()) >= 0)
            {
                const bool phaseDial = dialAt(visibleRow, event.getPosition()) == 1;
                auto* parameter = dialParameter(slots[static_cast<size_t>(row)], phaseDial);
                if (parameter != nullptr)
                {
                    float value = juce::jlimit(
                        0.0f, 1.0f,
                        parameter->convertFrom0to1(parameter->getValue())
                            + wheel.deltaY * (event.mods.isShiftDown() ? 0.024f : 0.12f));
                    if (isEnv()) value=static_cast<float>(dca::centreDetent::snap(value,0.5,
                        parameter->getValue(),value,0.5,dca::centreDetent::Interaction::wheel));
                    parameter->beginChangeGesture();
                    parameter->setValueNotifyingHost(
                        parameter->convertTo0to1(value));
                    parameter->endChangeGesture();
                    setDialTooltip(parameter->convertFrom0to1(parameter->getValue()), phaseDial);
                    repaint();
                }
                return;
            }

            const int visibleRows = juce::jmax(1, (getHeight() - 20) / rowHeight);
            const int maximumFirst = juce::jmax(
                0, static_cast<int>(slots.size()) - visibleRows);
            firstVisibleRow = juce::jlimit(
                0, maximumFirst,
                firstVisibleRow + (wheel.deltaY > 0.0f ? -1 : 1));
            repaint();
        }

    private:
        bool isEnv() const noexcept { return bankIndex == expansefx::sequencer::envBank; }
        juce::Colour listColour() const noexcept { return isEnv()?processor.envelopeColour():processor.sequencerColour(bankIndex); }
        juce::String choiceId(int slot) const { return isEnv()?expansefx::sequencer::envTargetId(slot):expansefx::sequencer::targetParameterId(slot,bankIndex); }
        juce::String depthId(int slot) const { return isEnv()?expansefx::sequencer::envTargetDepthId(slot):expansefx::sequencer::targetDepthParameterId(slot,bankIndex); }
        juce::String enabledId(int slot) const { return isEnv()?expansefx::sequencer::envTargetEnabledId(slot):expansefx::sequencer::targetEnabledParameterId(slot,bankIndex); }

        void showTargetNotice(const juce::String& message)
        {
            openTargetDialog(isEnv()?"Envelope Targets":"Sequencer Targets", message, -1, {});
        }

        void confirmTargetMove(int choice, dca::targetOwnership::Location source)
        {
            const auto from = "SEQ " + juce::String(source.bank + 1);
            const auto to = "SEQ " + juce::String(bankIndex + 1);
            openTargetDialog("Move sequencer target?",
                expansefx::sequencer::targetName(choice) + " is already assigned to " + from
                    + ".\n\nWould you like to move it to " + to + "?", choice, source);
        }

        void openTargetDialog(const juce::String& title, const juce::String& message,
                              int choice, dca::targetOwnership::Location source)
        {
            if (closingTargetList || targetDialog != nullptr) return;
            // Anchor the dialog to the entire plugin GUI, not the TARGETS list.
            auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>();
            auto* anchor = editor != nullptr ? static_cast<juce::Component*>(editor)
                                             : getTopLevelComponent();
            targetDialog = std::make_unique<juce::AlertWindow>(title, message,
                juce::AlertWindow::WarningIcon, anchor);
            targetDialog->setLookAndFeel(&getLookAndFeel());
            if (choice > 0)
            {
                targetDialog->addButton("Keep in SEQ " + juce::String(source.bank + 1), 0,
                    juce::KeyPress(juce::KeyPress::escapeKey, 0, 0),
                    juce::KeyPress(juce::KeyPress::returnKey, 0, 0));
                targetDialog->addButton("Move to SEQ " + juce::String(bankIndex + 1), 1);
            }
            else
                targetDialog->addButton("OK", 0, juce::KeyPress(juce::KeyPress::escapeKey, 0, 0),
                    juce::KeyPress(juce::KeyPress::returnKey, 0, 0));
            // Centre after the message and buttons have established the final size.
            targetDialog->centreAroundComponent(anchor, targetDialog->getWidth(),
                                               targetDialog->getHeight());
            const juce::Component::SafePointer<TargetList> safeThis(this);
            targetDialog->enterModalState(true, juce::ModalCallbackFunction::create(
                [safeThis, choice, source](int result)
                {
                    auto* list = safeThis.getComponent();
                    if (list == nullptr || list->closingTargetList || list->targetDialog == nullptr) return;
                    list->targetDialog->setLookAndFeel(nullptr);
                    list->targetDialog.reset();
                    if (result == 1 && choice > 0)
                    {
                        if (!list->processor.commitSequencerTargetDrop(choice, list->bankIndex, source))
                            list->showTargetNotice("The target assignments changed or the destination is full. No target was moved.");
                        list->repaint();
                    }
                }), false);
        }

        void randomiseTargets()
        {
            processor.randomiseSequencerTargets(bankIndex);
            firstVisibleRow = 0;
            repaint();
            if (showHelp != nullptr)
                showHelp("RANDOMISE TARGETS\nTarget assignments, enabled states and individual Depths were randomised using unassigned parameters.");
        }

        juce::Rectangle<int> randomButtonBounds() const
        {
            return { 0, 2, 24, 16 };
        }

        int choiceForSlot(int slot) const
        {
            auto* parameter = choices[static_cast<size_t>(slot)];
            return parameter != nullptr ? juce::roundToInt(
                parameter->convertFrom0to1(parameter->getValue())) : 0;
        }

        bool enabledForSlot(int slot) const
        {
            auto* parameter = enabled[static_cast<size_t>(slot)];
            return parameter != nullptr
                && parameter->convertFrom0to1(parameter->getValue()) >= 0.5f;
        }

        juce::RangedAudioParameter* dialParameter(int slot, bool phaseDial) const
        {
            return phaseDial ? phases[static_cast<size_t>(slot)] : depths[static_cast<size_t>(slot)];
        }

        float dialValue(int slot, bool phaseDial) const
        {
            auto* parameter = dialParameter(slot, phaseDial);
            return parameter != nullptr
                ? juce::jlimit(0.0f, 1.0f, parameter->convertFrom0to1(parameter->getValue()))
                : (phaseDial ? 0.0f : 1.0f);
        }

        juce::Rectangle<int> dialBounds(int visibleRow, bool phaseDial) const
        {
            return { phaseDial ? 38 : 18, 21 + visibleRow * rowHeight, 16, 16 };
        }

        int dialAt(int visibleRow, juce::Point<int> pos) const
        {
            for (const bool phaseDial : { false, true })
            {
                if (isEnv() && phaseDial) continue;
                const auto delta = pos.toFloat() - dialBounds(visibleRow, phaseDial).toFloat().getCentre();
                if (delta.x * delta.x + delta.y * delta.y <= 64.0f)
                    return phaseDial ? 1 : 0;
            }
            return -1;
        }

        void setDialTooltip(float value, bool phaseDial)
        {
            const auto name = phaseDial ? "Target Phase" : "Target Depth";
            const auto tooltip = phaseDial
                ? "Shift this target's position in the sequence ("
                    + juce::String(juce::roundToInt(value * 360.0f)) + juce::String::fromUTF8("\xc2\xb0") + ")"
                : "Modulation amount (" + juce::String(juce::roundToInt(isEnv()?value*200.0f-100.0f:value*100.0f)) + "%)";
            setName(name);
            setTooltip(tooltip);
            if (showHelp != nullptr)
                showHelp(parameterHelp(name, tooltip));
        }

        std::vector<int> assignedSlots() const
        {
            std::vector<int> result;
            for (int slot = 0; slot < expansefx::sequencer::targetSlotCount;
                 ++slot)
                if (choiceForSlot(slot) > 0)
                    result.push_back(slot);
            return result;
        }

        int visibleRowCount() const
        {
            return juce::jmax(1, (getHeight() - 20) / rowHeight);
        }

        bool canScrollUp() const
        {
            return firstVisibleRow > 0;
        }

        bool canScrollDown() const
        {
            return firstVisibleRow + visibleRowCount()
                < static_cast<int>(assignedSlots().size());
        }

        juce::Rectangle<int> scrollUpBounds() const
        {
            return { getWidth() - 22, 1, 20, 18 };
        }

        juce::Rectangle<int> scrollDownBounds() const
        {
            return { getWidth() - 22, getHeight() - 14, 20, 13 };
        }

        ExpanseAudioProcessor& processor;
        const int bankIndex;
        std::function<void(const juce::String&)> showHelp;
        std::function<juce::Colour()> getThemeAccent;
        std::array<juce::RangedAudioParameter*,
                   expansefx::sequencer::targetSlotCount> choices {};
        std::array<juce::RangedAudioParameter*,
                   expansefx::sequencer::targetSlotCount> enabled {};
        std::array<juce::RangedAudioParameter*,
                   expansefx::sequencer::targetSlotCount> depths {}, phases {};
        bool draggingPhase = false;
        juce::RangedAudioParameter* draggedDialParameter = nullptr;
        float dragStartDialValue = 1.0f;
        int dragStartY = 0;
        float dialDragSensitivity = 120.0f;
        bool dragOver = false;
        bool closingTargetList = false;
        std::unique_ptr<juce::AlertWindow> targetDialog;
        int firstVisibleRow = 0;
        static constexpr int rowHeight = 20;
    };

    class EnvelopeGraph final : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit EnvelopeGraph(ExpanseAudioProcessor& p):processor(p)
        {
            setName("Envelope display");
            setTooltip("Detector input and smoothed envelope over the last 1.28 seconds (read only)");
            setMouseCursor(juce::MouseCursor::NormalCursor);
        }
        void refresh()
        {
            const auto next = processor.envelopeDisplay();
            const bool active = processor.isEnvelopeEffective();
            const bool missing = processor.isEnvelopeExternalSelected() && !processor.isEnvelopeExternalAvailable();
            if (next == history && active == displayedActive && missing == displayedMissing) return;
            history = next;
            displayedActive = active;
            displayedMissing = missing;
            repaint();
        }
        void paint(juce::Graphics& g) override
        {
            auto area=getLocalBounds().toFloat().reduced(1.0f);
            const auto& palette=processor.componentPalette();
            g.setColour(expanseTheme::colour(palette,expanseTheme::gridBackground));
            g.fillRoundedRectangle(area,4.0f);
            g.setColour(expanseTheme::colour(palette,expanseTheme::gridLine).withAlpha(0.55f));
            for(int i=1;i<4;++i) g.drawHorizontalLine(juce::roundToInt(area.getY()+area.getHeight()*i/4.0f),area.getX(),area.getRight());
            for(bool smooth:{false,true})
            {
                juce::Path path;
                for(size_t i=0;i<history.size();++i)
                {
                    const auto word=history[i];
                    const float v=static_cast<float>(smooth?(word&65535u):(word>>16))/65535.0f;
                    const float x=area.getX()+area.getWidth()*static_cast<float>(i)/static_cast<float>(history.size()-1);
                    const float y=area.getBottom()-1.0f-v*(area.getHeight()-2.0f);
                    if(i==0) path.startNewSubPath(x,y); else path.lineTo(x,y);
                }
                g.setColour(expanseTheme::colour(palette,smooth?expanseTheme::envelopeTrace:expanseTheme::envelopeInput));
                g.strokePath(path,juce::PathStrokeType(smooth?1.5f:1.0f));
            }
            if (!displayedActive)
            {
                g.setFont(juce::FontOptions(10.5f));
                g.setColour(expanseTheme::colour(palette,expanseTheme::text));
                g.drawText(displayedMissing?"NO SIDECHAIN INPUT":"ENV OFF",
                    getLocalBounds(),juce::Justification::centred);
            }
        }
    private:
        ExpanseAudioProcessor& processor;
        std::array<std::uint32_t, expansefx::envelope::historySize> history {};
        bool displayedActive = false, displayedMissing = false;
    };

    SequencerPanel(ExpanseAudioProcessor& audioProcessor,
                   LookAndFeel& sharedLookAndFeel,
                   std::function<void(juce::Graphics&, juce::Rectangle<float>)> surroundPainter,
                   std::function<void(const juce::String&)> helpCallback,
                   std::function<juce::Colour()> themeAccentProvider, int bank)
        : processor(audioProcessor), bankIndex(bank),
          paintSurround(std::move(surroundPainter)),
          showHelp(std::move(helpCallback)),
          grid(audioProcessor, sharedLookAndFeel, patternMenuLookAndFeel, showHelp, bankIndex),
          targets(audioProcessor, showHelp, themeAccentProvider, bankIndex),
          envTargets(audioProcessor, showHelp, std::move(themeAccentProvider), expansefx::sequencer::envBank),
          envGraph(audioProcessor)
    {
        setLookAndFeel(&sharedLookAndFeel);
        patternMenuLookAndFeel.setThemePalette(sharedLookAndFeel.getThemePalette());
        addMouseListener(this, true);
        addAndMakeVisible(grid);
        addAndMakeVisible(targets);
        addChildComponent(envTargets);
        addChildComponent(envGraph);
        // ENV view selection is independent of the shared ENV power parameter.
        dca::compactRadio::configure(envViewButton);
        envViewButton.getProperties().set("sequencerBankSelector", true);
        envViewButton.setButtonText("ENV");
        envViewButton.setName("Envelope");
        envViewButton.setTooltip("Show the envelope follower; sequencers and Gate continue running");
        envViewButton.setClickingTogglesState(false);
        envViewButton.onClick=[this] { if(onEnvViewChanged) onEnvViewChanged(!envView); };
        addAndMakeVisible(envViewButton);
        envPowerButton.setName("Envelope Power");
        envPowerButton.setTooltip("Enable the signal-driven envelope follower");
        envPowerButton.setClickingTogglesState(true);
        envPowerButton.getProperties().set("statusLedOnly",true);
        envPowerButton.getProperties().set("ledDiameter",8.0f);
        envPowerButton.getProperties().set("sequencerBankPower",true);
        envPowerButton.getProperties().set("activeColour",powerLedColour.toString());
        envPowerButton.getProperties().set("midiLearnId","envEnabled");
        envPowerButton.getProperties().set("envDragId","envEnabled");
        addAndMakeVisible(envPowerButton);
        envPowerAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.parameters,"envEnabled",envPowerButton);
        envSource.setName("Envelope Source");
        envSource.setTooltip("Detect the main input (INT) or external sidechain (EXT)");
        envSource.setClickingTogglesState(true);
        envSource.setButtonText("INT");
        envSource.getProperties().set("standardTextButton",true);
        envSource.getProperties().set("yellowActive",true);
        envSource.getProperties().set("midiLearnId","envExternal");
        envSource.getProperties().set("envDragId","envExternal");
        addChildComponent(envSource);
        envSourceAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(processor.parameters,"envExternal",envSource);
        const std::array<const char*,6> envCaption {"SENS","ATT","REL","HP","LP","DEPTH"};
        const std::array<const char*,6> envNames {"Envelope Sensitivity","Envelope Attack","Envelope Release","Envelope Detection High-Pass","Envelope Detection Low-Pass","Envelope Depth"};
        const std::array<const char*,6> envHelp {"Adjust the detector input level",
            "Time for the envelope to rise","Time for the envelope to fall",
            "Remove low frequency detector content; 20 Hz bypasses",
            "Remove high frequency detector content; 20 kHz bypasses",
            "Bipolar overall modulation strength"};
        for(size_t i=0;i<envKnobs.size();++i)
        {
            const juce::String id=envIds[i];
            auto& k=envKnobs[i]; auto& label=envLabels[i];
            auto* param=processor.parameters.getParameter(id);
            const auto range=param->getNormalisableRange();
            configureKnob(k,range.start,range.end,range.interval);
            k.setTextBoxStyle(juce::Slider::TextBoxBelow,false,59,18);
            k.setName(envNames[i]); k.setTooltip(envHelp[i]);
            label.setName(envNames[i]); label.setText(envCaption[i],juce::dontSendNotification);
            label.setJustificationType(juce::Justification::centred);
            label.setFont(juce::FontOptions(10.5f,juce::Font::bold));
            label.fixedCaptionWidth=true;
            label.parameterIdProvider=[id]{return id;};
            label.setTooltip(envHelp[i]);
            addChildComponent(k); addChildComponent(label);
            envAttachments[i]=makeSliderAttachment(id,k);
            if (i==3 || i==4)
            {
                k.textFromValueFunction=[](double v) { return v>=1000 ? juce::String(v/1000.0, v>=10000?1:2)+" kHz" : juce::String(v,0)+" Hz"; };
                k.valueFromTextFunction=[](const juce::String& text) { return static_cast<double>(text.getFloatValue())*(text.containsIgnoreCase("kHz")?1000.0:1.0); };
                k.updateText();
            }
            configureSavedReset(k,id);
        }
        setEnvView(false);
        for (int choice = 0; choice < 3; ++choice)
        {
            auto& button = bankButtons[static_cast<size_t>(choice)];
            dca::compactRadio::configure(button);
            button.getProperties().set("sequencerBankSelector", true);
            button.setButtonText("SEQ " + juce::String(choice + 1));
            button.setName("Sequencer " + juce::String(choice + 1));
            button.setTooltip("Select the sequencer to edit; enabled sequencers run together");
            button.setClickingTogglesState(false);
            button.setToggleState(choice == bankIndex, juce::dontSendNotification);
            button.onClick = [this, choice] { if (onBankSelected != nullptr) onBankSelected(choice); };
            addAndMakeVisible(button);

            auto& power = bankPowerButtons[static_cast<size_t>(choice)];
            power.setButtonText({});
            power.setName("Sequencer " + juce::String(choice + 1) + " Power");
            power.setTooltip("Enable or disable modulation for sequencer " + juce::String(choice + 1));
            power.setClickingTogglesState(true);
            power.getProperties().set("statusLedOnly", true);
            power.getProperties().set("sequencerBankPower", true);
            power.getProperties().set("activeColour", powerLedColour.toString());
            power.getProperties().set("midiLearnId", expansefx::sequencer::bankId("sequencerEnabled", choice));
            addAndMakeVisible(power);
        }
        const std::array<juce::Component*, 37> components
        {{ &hostSync, &bipolarButton,
           &animateButton, &gateModeButtons[0], &gateModeButtons[1],
           &gateModeButtons[2], &gateModeButtons[3],
           &waveformBox, &userSequenceBox, &directionBox, &directionModeBox,
           &rateSlider, &startSlider, &endSlider, &attackSlider,
           &releaseSlider, &peakSlider, &moveSlider,
           &startLabel, &endLabel, &attackLabel, &releaseLabel,
           &peakLabel, &moveLabel, &shortGateLabel, &longGateLabel,
           &nudgeLeft, &nudgeRight, &gateNudgeLeft, &gateNudgeRight,
           &rangeLinkButton,
           &shortGateSlider, &longGateSlider, &gateAttackSlider, &gateReleaseSlider,
           &gateAttackLabel, &gateReleaseLabel }};
        for (auto* component : components)
            addAndMakeVisible(component);

        waveformBox.getProperties().set("midiLearnId", expansefx::sequencer::bankId("sequencerWaveform", bankIndex));
        userSequenceBox.getProperties().set("midiLearnId", expansefx::sequencer::bankId("sequencerUserSequence", bankIndex));
        directionBox.getProperties().set("midiLearnId", expansefx::sequencer::bankId("sequencerDirection", bankIndex));
        directionModeBox.getProperties().set("midiLearnId", expansefx::sequencer::bankId("sequencerDirectionMode", bankIndex));
        hostSync.getProperties().set("midiLearnId", expansefx::sequencer::bankId("sequencerHostSync", bankIndex));
        rangeLinkButton.getProperties().set("midiLearnId", expansefx::sequencer::bankId("sequencerRangeLink", bankIndex));
        hostSync.setButtonText("HOST SYNC");
        bipolarButton.setButtonText("UNIPOLAR +");
        animateButton.setButtonText("ANIMATE");
        hostSync.setName("Host Sync");
        bipolarButton.setName("Sequencer Polarity");
        animateButton.setName("Animate");
        waveformBox.setName("Waveform");
        userSequenceBox.setName("User Sequence");
        directionBox.setName("Direction");
        directionModeBox.setName("Direction Mode");
        directionModeBox.setTooltip("Direction Mode: Normal runs continuously; Played runs from the start while MIDI notes are held; Step advances once per MIDI phrase or chord. Env Played runs while the envelope is active; Env Step advances once per envelope trigger (50% on, 45% rearm).");
        rateSlider.setName("Rate");
        startSlider.setName("Start");
        endSlider.setName("End");
        rangeLinkButton.setName("Start / End Link");
        attackSlider.setName("SQ ATT");
        releaseSlider.setName("SQ REL");
        peakSlider.setName("Depth");
        moveSlider.setName("Offset");
        shortGateSlider.setName("Short");
        longGateSlider.setName("Long");
        gateAttackSlider.setName("GT ATT");
        gateReleaseSlider.setName("GT REL");
        grid.setName("Steps");
        targets.setName("Targets");
        for (auto* button : { &hostSync, &bipolarButton,
                              &animateButton })
        {
            button->setClickingTogglesState(true);
            button->setColour(juce::ToggleButton::textColourId,
                              knobLabelColour);
            button->getProperties().set("activeColour",
                                        controlAccentColour.toString());
            button->getProperties().set("sequencerLabelStyle", true);
        }
        hostSync.getProperties().set("activeColour",
                                     juce::Colour(0xffffad42).toString());
        bipolarButton.setClickingTogglesState(false);
        bipolarButton.setToggleState(true, juce::dontSendNotification);
        for (auto* button : { &hostSync, &animateButton, &bipolarButton })
            button->getProperties().set("smallSequencerLed", true);
        const std::array<juce::String, 4> gateModeNames { "INPUT", "EFFECT", "OUTPUT", "OFF" };
        for (std::size_t i = 0; i < gateModeButtons.size(); ++i)
        {
            auto& button = gateModeButtons[i];
            button.setButtonText(gateModeNames[i]);
            button.setName("Gate Mode: " + gateModeNames[i]);
            dca::compactRadio::configure(button);
            button.setClickingTogglesState(false);
            button.getProperties().set("midiLearnId", "sequencerGateMode");
        }
        nudgeLeft.getProperties().set("midiLearnId", expansefx::sequencer::bankId("sequencerStepNudge", bankIndex));
        nudgeRight.getProperties().set("midiLearnId", expansefx::sequencer::bankId("sequencerStepNudge", bankIndex));
        gateNudgeLeft.getProperties().set("midiLearnId", "sequencerGateNudge");
        gateNudgeRight.getProperties().set("midiLearnId", "sequencerGateNudge");
        nudgeLeft.setName("Nudge pattern left");
        nudgeRight.setName("Nudge pattern right");
        gateNudgeLeft.setName("Nudge Gates left");
        gateNudgeRight.setName("Nudge Gates right");
        for (auto* button : { &nudgeLeft, &nudgeRight,
                              &gateNudgeLeft, &gateNudgeRight })
            button->setClickingTogglesState(false);
        nudgeLeft.getProperties().set("presetArrowDirection", -1);
        nudgeRight.getProperties().set("presetArrowDirection", 1);
        gateNudgeLeft.getProperties().set("presetArrowDirection", -1);
        gateNudgeRight.getProperties().set("presetArrowDirection", 1);
        for (auto* button : { &nudgeLeft, &nudgeRight,
                              &gateNudgeLeft, &gateNudgeRight })
            button->getProperties().set("compactPresetArrow", true);
        rangeLinkButton.setButtonText({});
        rangeLinkButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        rangeLinkButton.setClickingTogglesState(true);
        rangeLinkButton.getProperties().set("rangeLinkIcon", true);
        rangeLinkButton.getProperties().set("yellowActive", true);
        rangeLinkButton.getProperties().set("compactRangeLink", true);
        rangeLinkButton.getProperties().set("activeColour",
                                             controlAccentColour.toString());
        nudgeLeft.onClick = [this] { grid.nudge(-1); };
        nudgeRight.onClick = [this] { grid.nudge(1); };
        gateNudgeLeft.onClick = [this] { grid.nudgeGates(-1); };
        gateNudgeRight.onClick = [this] { grid.nudgeGates(1); };

        hostSync.setTooltip("Synchronise the sequencer clock to the host tempo");
        bipolarButton.setTooltip(
            "Cycle target movement between Unipolar +, Bipolar and Unipolar -");
        setStripHelp(animateButton,
            "Animate assigned controls without changing their stored values");
        animateButton.onClick = [this]
        {
            updateAnimatedControls();
            if (onAnimateChanged != nullptr)
                onAnimateChanged();
        };
        waveformBox.setTooltip("Replace the steps with a generated waveform");
        userSequenceBox.setTooltip("Load a saved user sequence");
        rateSlider.setTooltip("Set the sequencer rate");
        startSlider.setTooltip("Set the first step in the playback range");
        rangeLinkButton.setTooltip("Link Start and End so the range moves without changing length");
        endSlider.setTooltip("Set the last step in the playback range");
        directionBox.setTooltip("Direction: Choose how the sequence traverses its selected range (Forward, Reverse, Bounce, Random or Once). Once plays one pass; Step + Once holds the last step.");
        attackSlider.setTooltip("Smooth the rising edge between sequence steps");
        releaseSlider.setTooltip("Smooth the falling edge between sequence steps");
        peakSlider.setTooltip("Move all steps toward neutral or full scale; 0% restores the original curve");
        moveSlider.setTooltip("Offset the complete sequence up or down");
        nudgeLeft.setTooltip("Move the step values one position left");
        nudgeRight.setTooltip("Move the step values one position right");
        gateNudgeLeft.setTooltip("Move the Gate states one position left");
        gateNudgeRight.setTooltip("Move the Gate states one position right");
        shortGateSlider.setTooltip(
            "Set how much of a step remains open in Short Gate mode");
        setStripHelp(longGateSlider,
            "Set how much of a step remains open in Long Gate mode");
        gateAttackSlider.setTooltip("Smooth the opening edge of each Gate pulse; 0 ms opens instantly");
        gateReleaseSlider.setTooltip("Smooth the closing edge of each Gate pulse; 0 ms closes instantly");
        gateModeButtons[0].setTooltip("Gate the input signal before the effect");
        gateModeButtons[1].setTooltip("Gate the effect signal only");
        gateModeButtons[2].setTooltip("Gate the complete output signal");
        gateModeButtons[3].setTooltip("Bypass Gate processing");

        // These headings are painted, so give them invisible help hit areas
        // with the same descriptions as their corresponding controls.
        const std::array<juce::Component*, 1> headingControls
        {{ &rateSlider }};
        for (size_t i = 0; i < headingControls.size(); ++i)
        {
            auto& heading = headingHelpAreas[i];
            auto* control = headingControls[i];
            heading.setName(control->getName());
            setStripHelp(heading, getStripHelp(*control));
            heading.setInterceptsMouseClicks(true, false);
            addAndMakeVisible(heading);
        }

        const auto configureTargetLabel = [](ParameterDragLabel& label,
                                             const juce::String& text,
                                             const juce::String& parameterId)
        {
            label.setText(text, juce::dontSendNotification);
            label.setName(text);
            label.setJustificationType(juce::Justification::centred);
            label.setFont(juce::Font(juce::FontOptions(
                10.5f, juce::Font::bold)));
            label.setColour(juce::Label::textColourId, knobLabelColour);
            label.setInterceptsMouseClicks(true, false);
            label.parameterIdProvider = [parameterId] { return parameterId; };
        };
        configureTargetLabel(startLabel, "START", expansefx::sequencer::bankId("sequencerStart", bankIndex));
        configureTargetLabel(endLabel, "END", expansefx::sequencer::bankId("sequencerEnd", bankIndex));
        configureTargetLabel(attackLabel, "SQ ATT", expansefx::sequencer::bankId("sequencerAttack", bankIndex));
        configureTargetLabel(releaseLabel, "SQ REL", expansefx::sequencer::bankId("sequencerRelease", bankIndex));
        configureTargetLabel(peakLabel, "DEPTH", expansefx::sequencer::bankId("sequencerPeak", bankIndex));
        configureTargetLabel(moveLabel, "OFFSET", expansefx::sequencer::bankId("sequencerMove", bankIndex));
        configureTargetLabel(shortGateLabel, "SHORT",
                             "sequencerGateShortLength");
        configureTargetLabel(longGateLabel, "LONG",
                             "sequencerGateLongLength");
        configureTargetLabel(gateAttackLabel, "GT ATT", "sequencerGateAttack");
        configureTargetLabel(gateReleaseLabel, "GT REL", "sequencerGateRelease");
        gateAttackLabel.setTooltip(gateAttackSlider.getTooltip());
        gateReleaseLabel.setTooltip(gateReleaseSlider.getTooltip());
        startLabel.setTooltip(startSlider.getTooltip());
        endLabel.setTooltip(endSlider.getTooltip());
        attackLabel.setTooltip(attackSlider.getTooltip());
        releaseLabel.setTooltip(releaseSlider.getTooltip());
        peakLabel.setTooltip(peakSlider.getTooltip());
        moveLabel.setTooltip(moveSlider.getTooltip());
        shortGateLabel.setTooltip(shortGateSlider.getTooltip());
        longGateLabel.setTooltip(longGateSlider.getTooltip());

        waveformBox.addItem("Saw", 1);
        waveformBox.addItem("Saw Double", 2);
        waveformBox.addItem("Saw Down", 3);
        waveformBox.addItem("Saw Down Double", 4);
        waveformBox.addItem("Sine", 5);
        waveformBox.addItem("Sine Double", 6);
        waveformBox.addItem("Triangle", 7);
        waveformBox.addItem("Triangle Double", 8);
        waveformBox.addItem("Pulse 25", 9);
        waveformBox.addItem("Pulse 25 Double", 10);
        waveformBox.addItem("Square", 11);
        waveformBox.addItem("Square Double", 12);
        waveformBox.addItem("Pulse 75", 13);
        waveformBox.addItem("Pulse 75 Double", 14);
        waveformBox.setTextWhenNothingSelected("WAVEFORM");
        waveformBox.onChange = [this]
        {
            processor.selectWaveform(waveformBox.getSelectedItemIndex(), true, bankIndex);
            displayedWaveform = processor.getSelectedWaveform(bankIndex);
            grid.repaint();
        };
        displayedWaveform = processor.getSelectedWaveform(bankIndex);
        waveformBox.setSelectedItemIndex(displayedWaveform, juce::dontSendNotification);

        directionBox.addItem("Bounce", 2);
        directionBox.addItem("Forward", 1);
        directionBox.addItem("Once", 6);
        directionModeBox.addItem("Env Played", 2);
        directionModeBox.addItem("Env Step", 3);
        directionModeBox.addItem("Normal", 1);
        directionModeBox.addItem("Played", 4);
        directionModeBox.addItem("Step", 5);
        directionBox.addItem("Random", 5);
        directionBox.addItem("Reverse", 3);
        const std::array<juce::ComboBox*, 4> sequenceBoxes { &waveformBox, &userSequenceBox, &directionBox, &directionModeBox };
        for (auto* box : sequenceBoxes)
        {
            box->setJustificationType(juce::Justification::centred);
            box->setColour(juce::ComboBox::backgroundColourId,
                           juce::Colour(0xff19151f));
            box->setColour(juce::ComboBox::textColourId, knobValueColour);
            box->setColour(juce::ComboBox::outlineColourId, knobTrackColour);
            box->setColour(juce::ComboBox::arrowColourId,
                           knobIndicatorColour);
            box->setScrollWheelEnabled(true);
            box->getProperties().set("compactClosedCombo", true);
        }
        directionAttachment = std::make_unique<dca::SortedChoiceAttachment>(
            *processor.parameters.getParameter(expansefx::sequencer::bankId("sequencerDirection", bankIndex)), directionBox, 4, 1);
        directionModeAttachment = std::make_unique<dca::SortedChoiceAttachment>(
            *processor.parameters.getParameter(expansefx::sequencer::bankId("sequencerDirectionMode", bankIndex)), directionModeBox);
        hostSyncAttachment = std::make_unique<
            juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.parameters, expansefx::sequencer::bankId("sequencerHostSync", bankIndex), hostSync);
        for (int choice = 0; choice < 3; ++choice)
        {
            const auto index = static_cast<size_t>(choice);
            bankPowerAttachments[index] = std::make_unique<
                juce::AudioProcessorValueTreeState::ButtonAttachment>(
                    processor.parameters, expansefx::sequencer::bankId("sequencerEnabled", choice), bankPowerButtons[index]);
        }
        bankPowerButtons[static_cast<size_t>(bankIndex)].onStateChange = [this]
        {
            updateSequencerControlEnablement();
        };
        updateSequencerControlEnablement();
        auto* bipolarParameter = processor.parameters.getParameter(
            expansefx::sequencer::bankId("sequencerBipolar", bankIndex));
        auto* negativeParameter = processor.parameters.getParameter(
            expansefx::sequencer::bankId("sequencerUnipolarNegative", bankIndex));
        jassert(bipolarParameter != nullptr && negativeParameter != nullptr);
        if (bipolarParameter != nullptr && negativeParameter != nullptr)
        {
            bipolarModeAttachment = std::make_unique<juce::ParameterAttachment>(
                *bipolarParameter,
                [this](float)
                {
                    if (! updatingPolarityParameters)
                        syncPolarityFromParameters();
                }, nullptr);
            negativeModeAttachment = std::make_unique<juce::ParameterAttachment>(
                *negativeParameter,
                [this](float)
                {
                    if (! updatingPolarityParameters)
                        syncPolarityFromParameters();
                }, nullptr);
            bipolarButton.onClick = [this] { cyclePolarityMode(); };
            bipolarModeAttachment->sendInitialUpdate();
            negativeModeAttachment->sendInitialUpdate();
            syncPolarityFromParameters();
        }
        rangeLinkAttachment = std::make_unique<
            juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.parameters, expansefx::sequencer::bankId("sequencerRangeLink", bankIndex), rangeLinkButton);
        if (auto* gateModeParameter = processor.parameters.getParameter(
                "sequencerGateMode"))
        {
            gateModeAttachment = std::make_unique<juce::ParameterAttachment>(
                *gateModeParameter,
                [this](float)
                {
                    if (! updatingGateModeParameter)
                        syncGateModeFromParameter();
                }, nullptr);
            for (std::size_t i = 0; i < gateModeButtons.size(); ++i)
                gateModeButtons[i].onClick = [this, i] { selectGateMode(static_cast<int>(i)); };
            gateModeAttachment->sendInitialUpdate();
            syncGateModeFromParameter();
        }

        configureKnob(rateSlider, 0.0, 13.0, 1.0);
        configureKnob(startSlider, 1.0, 31.0, 1.0);
        configureKnob(endSlider, 2.0, 32.0, 1.0);
        configureKnob(attackSlider, 0.0, 1.0, 0.001);
        configureKnob(releaseSlider, 0.0, 1.0, 0.001);
        attackSlider.textFromValueFunction
            = releaseSlider.textFromValueFunction
            = [](double value)
            {
                return juce::String(juce::roundToInt(value * 100.0)) + "%";
            };
        attackSlider.valueFromTextFunction
            = releaseSlider.valueFromTextFunction
            = [](const juce::String& text)
            {
                const double entered = text.getDoubleValue();
                return juce::jlimit(0.0, 1.0,
                                    entered > 1.0 || text.containsChar('%')
                                        ? entered * 0.01 : entered);
            };
        attackSlider.setTextBoxStyle(
            juce::Slider::TextBoxBelow, false, 52, 14);
        releaseSlider.setTextBoxStyle(
            juce::Slider::TextBoxBelow, false, 52, 14);
        configureKnob(shortGateSlider, 0.10, 0.60, 0.01);
        configureKnob(longGateSlider, 0.65, 0.95, 0.01);
        shortGateSlider.setDoubleClickReturnValue(true, 0.50);
        longGateSlider.setDoubleClickReturnValue(true, 0.90);
        for (auto* slider : { &gateAttackSlider, &gateReleaseSlider })
        {
            configureKnob(*slider, 0.0, 100.0, 0.1);
            slider->setDoubleClickReturnValue(true, 2.0);
            slider->textFromValueFunction = [](double value)
            {
                return juce::String(value, std::abs(value - std::round(value)) < 0.0001 ? 0 : 1) + "ms";
            };
            slider->valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        }
        configureKnob(peakSlider, -1.0, 1.0, 0.001);
        configureKnob(moveSlider, -1.0, 1.0, 0.001);
        peakSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 14);
        moveSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 14);
        peakSlider.setScrollWheelEnabled(true);
        moveSlider.setScrollWheelEnabled(true);
        peakSlider.setCentreDetent(0.0);
        peakSlider.setDoubleClickReturnValue(true, 0.0);
        moveSlider.setCentreDetent(0.0);
        rateAttachment = makeSliderAttachment(expansefx::sequencer::bankId("sequencerRate", bankIndex), rateSlider);
        startAttachment = makeSliderAttachment(expansefx::sequencer::bankId("sequencerStart", bankIndex), startSlider);
        endAttachment = makeSliderAttachment(expansefx::sequencer::bankId("sequencerEnd", bankIndex), endSlider);
        attackAttachment = makeSliderAttachment(expansefx::sequencer::bankId("sequencerAttack", bankIndex), attackSlider);
        releaseAttachment = makeSliderAttachment(expansefx::sequencer::bankId("sequencerRelease", bankIndex), releaseSlider);
        peakAttachment = makeSliderAttachment(expansefx::sequencer::bankId("sequencerPeak", bankIndex), peakSlider);
        moveAttachment = makeSliderAttachment(expansefx::sequencer::bankId("sequencerMove", bankIndex), moveSlider);
        shortGateAttachment = makeSliderAttachment(
            "sequencerGateShortLength", shortGateSlider);
        longGateAttachment = makeSliderAttachment(
            "sequencerGateLongLength", longGateSlider);
        configureSavedReset(rateSlider, expansefx::sequencer::bankId("sequencerRate", bankIndex));
        configureSavedReset(startSlider, expansefx::sequencer::bankId("sequencerStart", bankIndex));
        configureSavedReset(endSlider, expansefx::sequencer::bankId("sequencerEnd", bankIndex));
        configureSavedReset(attackSlider, expansefx::sequencer::bankId("sequencerAttack", bankIndex));
        configureSavedReset(releaseSlider, expansefx::sequencer::bankId("sequencerRelease", bankIndex));
        configureSavedReset(peakSlider, expansefx::sequencer::bankId("sequencerPeak", bankIndex));
        configureSavedReset(moveSlider, expansefx::sequencer::bankId("sequencerMove", bankIndex));
        configureSavedReset(shortGateSlider, "sequencerGateShortLength");
        configureSavedReset(longGateSlider, "sequencerGateLongLength");
        gateAttackAttachment = makeSliderAttachment("sequencerGateAttack", gateAttackSlider);
        gateReleaseAttachment = makeSliderAttachment("sequencerGateRelease", gateReleaseSlider);
        configureSavedReset(gateAttackSlider, "sequencerGateAttack");
        configureSavedReset(gateReleaseSlider, "sequencerGateRelease");
        gateAttackSlider.updateText();
        gateReleaseSlider.updateText();
        linkedRangeLength = juce::jmax(
            1, juce::roundToInt(endSlider.getValue()
                               - startSlider.getValue()));
        rangeLinkButton.onClick = [this]
        {
            if (rangeLinkButton.getToggleState())
                linkedRangeLength = juce::jmax(
                    1, juce::roundToInt(endSlider.getValue()
                                       - startSlider.getValue()));
        };
        startSlider.onValueChange = [this]
        {
            if (! rangeLinkButton.getToggleState() || updatingLinkedRange)
                return;
            const juce::ScopedValueSetter<bool> guard(updatingLinkedRange, true);
            const int startValue = juce::roundToInt(startSlider.getValue());
            const int requestedEnd = startValue + linkedRangeLength;
            if (requestedEnd <= expansefx::sequencer::stepCount)
                endSlider.setValue(requestedEnd, juce::sendNotificationSync);
            else
                startSlider.setValue(expansefx::sequencer::stepCount
                                         - linkedRangeLength,
                                     juce::sendNotificationSync);
        };
        endSlider.onValueChange = [this]
        {
            if (! rangeLinkButton.getToggleState() || updatingLinkedRange)
                return;
            const juce::ScopedValueSetter<bool> guard(updatingLinkedRange, true);
            const int endValue = juce::roundToInt(endSlider.getValue());
            const int requestedStart = endValue - linkedRangeLength;
            if (requestedStart >= 1)
                startSlider.setValue(requestedStart, juce::sendNotificationSync);
            else
                endSlider.setValue(1 + linkedRangeLength,
                                   juce::sendNotificationSync);
        };
        rateSlider.textFromValueFunction = [](double value)
        {
            static const std::array<const char*, 14> names
            { "1/128", "1/64T", "1/64", "1/32T", "1/32", "1/16T",
              "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2T", "1/2", "1/1" };
            return juce::String(names[static_cast<size_t>(juce::jlimit(
                0, 13, juce::roundToInt(value)))]);
        };
        peakSlider.textFromValueFunction = moveSlider.textFromValueFunction
            = [](double value)
            {
                const auto percent = value * 100.0;
                return std::abs(percent) < 0.05
                    ? juce::String("0%")
                    : juce::String(percent, 1) + "%";
            };
        peakSlider.valueFromTextFunction = moveSlider.valueFromTextFunction
            = [](const juce::String& text) { return juce::jlimit(-1.0, 1.0, 0.01 * static_cast<double>(text.getFloatValue())); };
        shortGateSlider.textFromValueFunction
            = longGateSlider.textFromValueFunction
            = [](double value) { return juce::String(value * 100.0, 0) + "%"; };
        attackSlider.updateText();
        releaseSlider.updateText();
        peakSlider.updateText();
        moveSlider.updateText();

        grid.onSaveRequested = [this] { saveUserSequence(); };
        userSequenceBox.setTextWhenNothingSelected("USER");
        userSequenceBox.onChange = [this] { loadSelectedUserSequence(); };
        refreshUserSequences();
        updateAccent();
    }

    ~SequencerPanel() override
    {
        sequenceFileChooser.reset();
        removeMouseListener(this);
        setLookAndFeel(nullptr);
    }

    juce::Colour getAccent() const noexcept { return accent; }
    bool getAnimate() const noexcept
    {
        return animateButton.getToggleState();
    }
    void setAnimate(bool shouldAnimate)
    {
        animateButton.setToggleState(shouldAnimate,
                                     juce::dontSendNotification);
        updateAnimatedControls();
    }
    std::function<void()> onAnimateChanged;
    std::function<void(int)> onBankSelected;
    std::function<void(bool)> onEnvViewChanged;
    void setEnvView(bool enabled)
    {
        envView=enabled;
        envViewButton.setToggleState(enabled,juce::dontSendNotification);
        grid.setVisible(!enabled);
        targets.setEnabled(enabled || sequencerControlsEnabled);
        envTargets.setVisible(enabled); envGraph.setVisible(enabled); envSource.setVisible(enabled);
        for(auto& k:envKnobs) k.setVisible(enabled);
        for(auto& label:envLabels) label.setVisible(enabled);
        if (enabled) envGraph.refresh();
        repaint();
    }
    bool isSequenceChooserActive() const noexcept { return sequenceChooserActive; }

    void refreshComponentTheme(const expanseTheme::Palette& palette)
    {
        patternMenuLookAndFeel.setThemePalette(palette);
        updateAccent();
        grid.repaint(); targets.repaint(); envGraph.repaint(); envTargets.repaint(); repaint();
    }

    void updateTargetHighlights()
    {
        const auto update = [this](ParameterDragLabel& label)
        {
            const auto parameterId = label.parameterIdProvider != nullptr
                ? label.parameterIdProvider() : juce::String();
            const int assignedBank = processor.assignedSequencerBank(expansefx::sequencer::targetChoiceForParameter(parameterId));
            label.setTargetAppearance(assignedBank >= 0, assignedBank >= 0 ? processor.sequencerColour(assignedBank) : accent);
        };
        update(startLabel);
        update(endLabel);
        update(attackLabel);
        update(releaseLabel);
        update(peakLabel);
        update(moveLabel);
        update(shortGateLabel);
        update(longGateLabel);
        update(gateAttackLabel);
        update(gateReleaseLabel);
        for(auto& label:envLabels) update(label);
    }
    void timerTick()
    {
        if (displayedWaveform != processor.getSelectedWaveform(bankIndex))
        {
            displayedWaveform = processor.getSelectedWaveform(bankIndex);
            waveformBox.setSelectedItemIndex(displayedWaveform, juce::dontSendNotification);
        }
        const auto now = juce::Time::getMillisecondCounter();
        if (now - lastUserRefresh >= 500u && !userSequenceBox.isPopupActive())
        {
            lastUserRefresh = now;
            refreshUserSequences();
        }
        if (displayedUserSequence != processor.getSelectedUserSequence(bankIndex))
        {
            displayedUserSequence = processor.getSelectedUserSequence(bankIndex);
            userSequenceBox.setSelectedItemIndex(userSequenceFiles.indexOf(displayedUserSequence), juce::dontSendNotification);
        }
        updateSequencerControlEnablement();
        if (! updatingPolarityParameters)
            syncPolarityFromParameters();
        if (! updatingGateModeParameter)
            syncGateModeFromParameter();
        if (!envView) grid.repaint();
        targets.repaint();
        if (envView) { envTargets.repaint(); envGraph.refresh(); }
        const auto source=processor.getSequencerAnimatedNormalised("envExternal");
        envSource.setButtonText((getAnimate() && source.has_value()?*source>=0.5f:envSource.getToggleState())?"EXT":"INT");
        if(getAnimate() && source.has_value()) envSource.getProperties().set("animatedToggleState",*source>=0.5f);
        else envSource.getProperties().remove("animatedToggleState");
        envSource.repaint();
        auto& props=envPowerButton.getProperties();
        const auto power=processor.getSequencerAnimatedNormalised("envEnabled");
        if(getAnimate() && power.has_value()) props.set("animatedToggleState",*power>=0.5f);
        else props.remove("animatedToggleState");
        envPowerButton.repaint();
        updateAnimatedControls();
    }

    void paint(juce::Graphics& graphics) override
    {
        if (paintSurround != nullptr)
            paintSurround(graphics, getLocalBounds().toFloat());
        const auto panelColour = expanseTheme::colour(
            expanseTheme::getPalette(getLookAndFeel()), expanseTheme::sequencerPanelBackground);
        const auto drawPanel = [this, &graphics, panelColour](juce::Rectangle<float> area)
        {
            graphics.setColour(panelColour);
            graphics.fillRoundedRectangle(area, 8.0f);
            graphics.setColour(expanseTheme::ink(*this, knobTrackColour));
            graphics.drawRoundedRectangle(area, 8.0f, 1.0f);
        };
        drawPanel({ 10.0f, 10.0f, static_cast<float>(getWidth() - 20), 68.0f });
        drawPanel({ 10.0f, 84.0f, static_cast<float>(getWidth() - 20), 152.0f });
        if (envView) drawPanel({ 194.0f, 92.0f, 388.0f, 136.0f });
        graphics.setColour(timingControlsEnabled
            ? expanseTheme::ink(*this, knobLabelColour) : sequencerDisabledText(*this));
        graphics.setFont(juce::FontOptions(10.5f, juce::Font::bold));
        graphics.drawText("RATE", 301, 11, 52, 13,
                          juce::Justification::centred);
        graphics.setColour(sequencerControlsEnabled
            ? expanseTheme::ink(*this, knobLabelColour) : sequencerDisabledText(*this));
        graphics.drawText("STEPS", 12, 190, 58, 13,
                          juce::Justification::centred);
        graphics.setColour(gateControlsEnabled
            ? expanseTheme::ink(*this, knobLabelColour) : sequencerDisabledText(*this));
        graphics.drawText("GATE", 70, 190, 62, 13,
                          juce::Justification::centred);
    }

    void resized() override
    {
        for (int choice = 0; choice < 3; ++choice)
        {
            const auto index = static_cast<size_t>(choice);
            bankPowerButtons[index].setBounds(16, 17 + choice * 20, 16, 16);
            bankButtons[index].setBounds(34, 15 + choice * 20, 64, 18);
        }
        envPowerButton.setBounds(100, 17, 16, 16);
        envViewButton.setBounds(118, 15, 80, 18);
        hostSync.setBounds(100, 35, 100, 18);
        animateButton.setBounds(100, 55, 100, 18);
        hostSync.getProperties().set("fixedLedCentreX",8.0f);
        animateButton.getProperties().set("fixedLedCentreX",8.0f);
        waveformBox.setBounds(205, 19, 90, 20);
        userSequenceBox.setBounds(205, 49, 90, 20);
        headingHelpAreas[0].setBounds(301, 11, 52, 13);
        rateSlider.setBounds(305, 26, 44, 48);
        startLabel.setBounds(353, 11, 52, 13);
        startSlider.setBounds(357, 26, 44, 48);
        rangeLinkButton.setBounds(402, 33, 18, 18);
        endLabel.setBounds(419, 11, 52, 13);
        endSlider.setBounds(423, 26, 44, 48);
        directionModeBox.setBounds(477, 19, 90, 20);
        directionBox.setBounds(477, 49, 90, 20);
        shortGateLabel.setBounds(656, 11, 56, 13);
        shortGateSlider.setBounds(662, 26, 44, 48);
        longGateLabel.setBounds(714, 11, 56, 13);
        longGateSlider.setBounds(720, 26, 44, 48);
        gateAttackLabel.setBounds(771, 11, 58, 13);
        gateAttackSlider.setBounds(774, 26, 52, 48);
        gateReleaseLabel.setBounds(829, 11, 58, 13);
        gateReleaseSlider.setBounds(832, 26, 52, 48);
        // Four headerless radio rows before the Gate knobs.
        // The shared 10 px ring and 9 px label stay intact; only row pitch is compacted.
        for (std::size_t i = 0; i < gateModeButtons.size(); ++i)
            gateModeButtons[i].setBounds(586, 11 + static_cast<int>(i) * 16, 68, 18);
        bipolarButton.setBounds(12, 88, 118, 24);
        // Anchor every polarity caption to the centred UNIPOLAR + layout.
        // The LED and text origin must not move as the mode changes.
        const juce::Font polarityFont(juce::FontOptions(10.5f, juce::Font::bold));
        const float polarityCaptionWidth = juce::GlyphArrangement::getStringWidth(
            polarityFont, "UNIPOLAR +");
        const float polarityLedDiameter = dca::compactRadio::labelLedDiameter(bipolarButton);
        const float polarityContentX = static_cast<float>(bipolarButton.getWidth()) * 0.5f
            - (polarityLedDiameter + 5.0f + polarityCaptionWidth) * 0.5f;
        bipolarButton.getProperties().set("fixedLedCentreX",
            polarityContentX + polarityLedDiameter * 0.5f);
        attackLabel.setBounds(12, 118, 58, 13);
        releaseLabel.setBounds(70, 118, 62, 13);
        peakLabel.setBounds(135, 93, 58, 13);
        moveLabel.setBounds(135, 167, 58, 13);
        attackSlider.setBounds(15, 131, 52, 49);
        releaseSlider.setBounds(75, 131, 52, 49);
        peakSlider.setBounds(137, 107, 56, 40);
        moveSlider.setBounds(137, 181, 56, 40);
        nudgeLeft.setBounds(18, 204, 20, 20);
        nudgeRight.setBounds(44, 204, 20, 20);
        gateNudgeLeft.setBounds(78, 204, 20, 20);
        gateNudgeRight.setBounds(104, 204, 20, 20);
        grid.setBounds(194, 92, 554, 136);
        targets.setBounds(754, 92, getWidth() - 772, 136);
        envTargets.setBounds(590,92,158,136);
        envSource.setBounds(198,96,42,18);
        envGraph.setBounds(245,96,333,68);
        for(int i=0;i<static_cast<int>(envKnobs.size());++i)
        {
            int x=198+i*63;
            envLabels[static_cast<size_t>(i)].setBounds(x,164,63,13);
            envKnobs[static_cast<size_t>(i)].setBounds(x+2,177,59,48);
        }
    }

    void visitMidiTargetDials(const std::function<void(juce::Component&, const juce::String&, juce::Rectangle<int>, bool)>& visit)
    { if (targets.isShowing()) targets.visitMidiTargetDials(visit); if(envTargets.isShowing()) envTargets.visitMidiTargetDials(visit); }
private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    void setPolarityMode(int polarityMode)
    {
        polarityMode = juce::jlimit(0, 2, polarityMode);
        displayedPolarityMode = polarityMode;
        grid.setPolarityMode(polarityMode);

        const bool isBipolar = polarityMode == 1;
        const bool isNegative = polarityMode == 2;
        bipolarButton.setButtonText(isBipolar ? "BIPOLAR"
            : (isNegative ? "UNIPOLAR -" : "UNIPOLAR +"));
        bipolarButton.getProperties().set(
            "activeColour",
            (isBipolar ? bipolarLedColour
                       : (isNegative ? unipolarNegativeLedColour
                                     : controlAccentColour)).toString());
        bipolarButton.setToggleState(true, juce::dontSendNotification);
        bipolarButton.repaint();
    }

    void syncPolarityFromParameters()
    {
        const auto* bipolar = processor.parameters.getRawParameterValue(
            expansefx::sequencer::bankId("sequencerBipolar", bankIndex));
        const auto* negative = processor.parameters.getRawParameterValue(
            expansefx::sequencer::bankId("sequencerUnipolarNegative", bankIndex));
        const bool isBipolar = bipolar != nullptr && bipolar->load() >= 0.5f;
        const bool isNegative = ! isBipolar && negative != nullptr
            && negative->load() >= 0.5f;
        const int polarityMode = isBipolar ? 1 : (isNegative ? 2 : 0);
        if (displayedPolarityMode == polarityMode)
            return;
        setPolarityMode(polarityMode);
    }

    void cyclePolarityMode()
    {
        if (bipolarModeAttachment == nullptr
            || negativeModeAttachment == nullptr)
            return;

        const int nextMode = (juce::jlimit(0, 2, displayedPolarityMode) + 1) % 3;

        // Advance the label, LED and grid as one state. The two persisted
        // booleans are then written as a canonical pair without exposing the
        // intermediate pair through either attachment callback.
        setPolarityMode(nextMode);
        const juce::ScopedValueSetter<bool> guard(
            updatingPolarityParameters, true);
        negativeModeAttachment->setValueAsCompleteGesture(
            nextMode == 2 ? 1.0f : 0.0f);
        bipolarModeAttachment->setValueAsCompleteGesture(
            nextMode == 1 ? 1.0f : 0.0f);
    }

    void setGateMode(int gateMode)
    {
        gateMode = juce::jlimit(0, 3, gateMode);
        displayedGateMode = gateMode;
        for (std::size_t i = 0; i < gateModeButtons.size(); ++i)
            gateModeButtons[i].setToggleState(static_cast<int>(i) == gateMode,
                                               juce::dontSendNotification);
        updateSequencerControlEnablement();
    }

    void syncGateModeFromParameter()
    {
        const auto* gateMode = processor.parameters.getRawParameterValue(
            "sequencerGateMode");
        const int mode = gateMode != nullptr
            ? juce::jlimit(0, 3, juce::roundToInt(gateMode->load())) : 0;
        if (displayedGateMode != mode)
            setGateMode(mode);
    }

    void selectGateMode(int nextMode)
    {
        if (gateModeAttachment == nullptr || nextMode == displayedGateMode)
            return;

        setGateMode(nextMode);
        const juce::ScopedValueSetter<bool> guard(
            updatingGateModeParameter, true);
        gateModeAttachment->setValueAsCompleteGesture(
            static_cast<float>(nextMode));
    }

    void mouseEnter(const juce::MouseEvent& event) override
    {
        if (showHelp == nullptr)
            return;

        const auto isWithin = [](juce::Component* component,
                                 const juce::Component& owner)
        {
            for (auto* current = component; current != nullptr;
                 current = current->getParentComponent())
                if (current == &owner)
                    return true;
            return false;
        };
        juce::String controlTitle;
        const std::array<juce::Slider*, 11> sequencerSliders
        {{ &rateSlider, &startSlider, &endSlider,
           &attackSlider, &releaseSlider, &peakSlider,
           &moveSlider, &shortGateSlider, &longGateSlider, &gateAttackSlider, &gateReleaseSlider }};
        for (auto* slider : sequencerSliders)
            if (isWithin(event.eventComponent, *slider))
            {
                controlTitle = slider->getName().trim();
                break;
            }

        for (auto* component = event.eventComponent;
             component != nullptr && component != this;
             component = component->getParentComponent())
        {
            if (auto* tooltipClient = dynamic_cast<juce::TooltipClient*>(component))
            {
                const auto tooltip = tooltipClient->getTooltip();
                if (tooltip.isNotEmpty())
                {
                    auto title = controlTitle.isNotEmpty()
                        ? controlTitle : component->getName().trim();
                    if (title.isEmpty())
                        if (auto* label = dynamic_cast<juce::Label*>(component))
                            title = label->getText().trim();
                    if (title.isEmpty())
                        title = "Sequencer";
                    showHelp(parameterHelp(title, tooltip));
                    return;
                }
            }
        }
    }

    void configureKnob(juce::Slider& slider, double minimum,
                       double maximum, double interval)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 18);
        slider.setRange(minimum, maximum, interval);
        slider.setMouseDragSensitivity(80);
        slider.setColour(juce::Slider::rotarySliderFillColourId,
                         knobIndicatorColour);
        slider.setColour(juce::Slider::textBoxTextColourId, knobValueColour);
        slider.setColour(juce::Slider::textBoxBackgroundColourId,
                         juce::Colours::transparentBlack);
        slider.setColour(juce::Slider::textBoxOutlineColourId,
                         juce::Colours::transparentBlack);
    }

    void updateSequencerControlEnablement()
    {
        const auto* master = processor.parameters.getRawParameterValue("sequencerMasterEnabled");
        const auto* bank = processor.parameters.getRawParameterValue(
            expansefx::sequencer::bankId("sequencerEnabled", bankIndex));
        const bool shouldEnable = master != nullptr && master->load() >= 0.5f
            && bank != nullptr && bank->load() >= 0.5f;
        const bool gateOn = displayedGateMode >= 0 && displayedGateMode != 3;
        const bool timingOn = shouldEnable || (bankIndex == 0 && gateOn);
        if (controlEnablementInitialized && sequencerControlsEnabled == shouldEnable
            && timingControlsEnabled == timingOn && gateControlsEnabled == gateOn)
            return;

        controlEnablementInitialized = true;
        sequencerControlsEnabled = shouldEnable;
        timingControlsEnabled = timingOn;
        gateControlsEnabled = gateOn;
        const auto setState = [](juce::Component& control, bool editable, bool lit, bool iconOnly = false)
        {
            control.getProperties().set("sequencerDimmed", ! lit);
            control.setEnabled(editable);
            // Text is drawn with the common disabled ink; only icon-only controls
            // use component opacity. Gate controls remain editable even when dim.
            control.setAlpha(! lit && iconOnly ? sequencerDisabledOpacity : 1.0f);
            control.repaint();
        };
        for (auto* control : std::array<juce::Component*, 9> {{
            &hostSync, &directionBox, &directionModeBox, &rateSlider, &startSlider, &endSlider,
            &startLabel, &endLabel, &rangeLinkButton }})
            setState(*control, timingOn, timingOn, control == &rangeLinkButton);
        for (auto* control : std::array<juce::Component*, 14> {{
            &bipolarButton, &waveformBox, &userSequenceBox,
            &attackSlider, &releaseSlider, &peakSlider, &moveSlider,
            &attackLabel, &releaseLabel, &peakLabel, &moveLabel,
            &nudgeLeft, &nudgeRight, &targets }})
            setState(*control, shouldEnable || (control==&targets && envView), shouldEnable,
                     control == &nudgeLeft || control == &nudgeRight);
        for (auto* control : std::array<juce::Component*, 10> {{
            &gateNudgeLeft, &gateNudgeRight, &shortGateLabel, &longGateLabel,
            &shortGateSlider, &longGateSlider, &gateAttackLabel, &gateReleaseLabel,
            &gateAttackSlider, &gateReleaseSlider }})
            setState(*control, true, gateOn,
                     control == &gateNudgeLeft || control == &gateNudgeRight);
        // The shared grid paints its modulation and Gate rows independently.
        for (auto& button : gateModeButtons)
            setState(button, true, true);
        repaint();
    }

    void configureVerticalSlider(juce::Slider& slider, double minimum,
                                 double maximum, double interval)
    {
        slider.setSliderStyle(juce::Slider::LinearVertical);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setRange(minimum, maximum, interval);
        slider.setMouseDragSensitivity(80);
        slider.setColour(juce::Slider::rotarySliderFillColourId,
                         knobIndicatorColour);
    }

    std::unique_ptr<SliderAttachment> makeSliderAttachment(
        const juce::String& id, juce::Slider& slider)
    {
        if (processor.isMidiLearnTarget(id))
            slider.getProperties().set("midiLearnId", id);
        auto attachment = std::make_unique<SliderAttachment>(processor.parameters, id, slider);
        if (auto* detented = dynamic_cast<DetentedSlider*>(&slider))
        {
            if (auto* parameter = processor.parameters.getParameter(id)) detented->configureSmoothTravel(*parameter);
            detented->configureBipolarDetent();
        }
        return attachment;
    }

    void configureSavedReset(DetentedSlider& slider, juce::String id)
    {
        if (auto* parameter = processor.parameters.getParameter(id))
        {
            const double initValue = parameter->convertFrom0to1(parameter->getDefaultValue());
            slider.onInitReset = [&slider, initValue]
            {
                slider.setValue(initValue, juce::sendNotificationSync);
            };
        }
        slider.onSavedStateReset = [this, &slider, id = std::move(id)]
        {
            const auto saved = processor.getSavedParameterValue(id);
            if (! saved.has_value())
                return false;
            slider.setValue(*saved, juce::sendNotificationSync);
            return true;
        };
    }

    void updateAccent()
    {
        accent = processor.sequencerColour(bankIndex);
        grid.setAccent(accent);
        updateTargetHighlights();
        repaint();
    }

    void updateAnimatedControls()
    {
        const auto update = [this](DetentedSlider& slider,
                                   const juce::String& parameterId)
        {
            const auto value = animateButton.getToggleState()
                ? processor.getSequencerAnimatedNormalised(parameterId)
                : std::nullopt;
            auto& sliderProperties = slider.getProperties();
            if (value.has_value())
            {
                const float displayPosition = slider.animationPosition(processor.parameters.getParameter(parameterId), *value);
                const bool changed = ! sliderProperties.contains("animatedNormalised")
                    || std::abs(static_cast<float>(
                           sliderProperties["animatedNormalised"]) - displayPosition)
                           > 0.000001f;
                if (changed)
                {
                    sliderProperties.set("animatedNormalised", displayPosition);
                    slider.repaint();
                }
            }
            else if (sliderProperties.contains("animatedNormalised"))
            {
                sliderProperties.remove("animatedNormalised");
                slider.repaint();
            }
        };
        update(attackSlider, expansefx::sequencer::bankId("sequencerAttack", bankIndex));
        update(releaseSlider, expansefx::sequencer::bankId("sequencerRelease", bankIndex));
        update(peakSlider, expansefx::sequencer::bankId("sequencerPeak", bankIndex));
        update(moveSlider, expansefx::sequencer::bankId("sequencerMove", bankIndex));
        update(startSlider, expansefx::sequencer::bankId("sequencerStart", bankIndex));
        update(endSlider, expansefx::sequencer::bankId("sequencerEnd", bankIndex));
        update(shortGateSlider, "sequencerGateShortLength");
        update(longGateSlider, "sequencerGateLongLength");
        update(gateAttackSlider, "sequencerGateAttack");
        update(gateReleaseSlider, "sequencerGateRelease");
        for(size_t i=0;i<envKnobs.size();++i) update(envKnobs[i],envIds[i]);
    }

    void refreshUserSequences()
    {
        auto files = processor.listUserSequences();
        if (files == userSequenceFiles) return;
        userSequenceFiles = std::move(files);
        userSequenceBox.clear(juce::dontSendNotification);
        for (int index = 0; index < userSequenceFiles.size(); ++index)
            userSequenceBox.addItem(userSequenceFiles[index].getFileNameWithoutExtension(), index + 1);
        userSequenceBox.setTextWhenNothingSelected("USER");
        displayedUserSequence = processor.getSelectedUserSequence(bankIndex);
        userSequenceBox.setSelectedItemIndex(userSequenceFiles.indexOf(displayedUserSequence), juce::dontSendNotification);
    }

    void loadSelectedUserSequence()
    {
        const int index = userSequenceBox.getSelectedItemIndex();
        if (juce::isPositiveAndBelow(index, userSequenceFiles.size()))
            processor.selectUserSequence(userSequenceFiles[index], true, bankIndex);
        displayedUserSequence = processor.getSelectedUserSequence(bankIndex);
        userSequenceBox.setSelectedItemIndex(userSequenceFiles.indexOf(displayedUserSequence), juce::dontSendNotification);
        grid.repaint();
    }

    void saveUserSequence()
    {
        if (sequenceChooserActive) return;
        sequenceChooserActive = true;
        sequenceFileChooser = std::make_unique<juce::FileChooser>(
            "Save Expanse User Sequence",
            ExpanseAudioProcessor::getSequencesDirectory()
                .getChildFile("New Sequence.expanseseq"), "*.expanseseq");
        const juce::Component::SafePointer<SequencerPanel> safeThis(this);
        sequenceFileChooser->launchAsync(
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser)
            {
                const auto chosenFile = chooser.getResult();
                juce::MessageManager::callAsync([safeThis, chosenFile]() mutable
                {
                    if (safeThis == nullptr)
                        return;
                    safeThis->sequenceChooserActive = false;
                    safeThis->sequenceFileChooser.reset();
                    auto file = chosenFile;
                    if (file == juce::File())
                        return;
                    if (! file.hasFileExtension(".expanseseq"))
                        file = file.withFileExtension(".expanseseq");
                    auto xml = std::make_unique<juce::XmlElement>(
                        "ExpanseSequence");
                    xml->setAttribute("gateShort",
                        safeThis->shortGateSlider.getValue());
                    xml->setAttribute("gateLong",
                        safeThis->longGateSlider.getValue());
                    xml->setAttribute("gateAttack", safeThis->gateAttackSlider.getValue());
                    xml->setAttribute("gateRelease", safeThis->gateReleaseSlider.getValue());
                    for (int step = 0; step < expansefx::sequencer::stepCount;
                         ++step)
                    {
                        auto* element = xml->createNewChildElement("Step");
                        element->setAttribute("index", step);
                        const auto read = [&safeThis](const juce::String& id)
                        {
                            auto* parameter = safeThis->processor.parameters
                                .getParameter(id);
                            return parameter != nullptr
                                ? parameter->convertFrom0to1(parameter->getValue())
                                : 0.0f;
                        };
                        element->setAttribute("value", read(
                            expansefx::sequencer::stepParameterId(step, safeThis->bankIndex)));
                        element->setAttribute("gate", read(
                            expansefx::sequencer::gateStepParameterId(step)));
                    }
                    if (xml->writeTo(file))
                        safeThis->refreshUserSequences();
                });
            });
    }

    ExpanseAudioProcessor& processor;
    const int bankIndex;
    std::function<void(juce::Graphics&, juce::Rectangle<float>)> paintSurround;
    std::function<void(const juce::String&)> showHelp;
    LookAndFeel patternMenuLookAndFeel { true };
    StepGrid grid;
    TargetList targets, envTargets;
    EnvelopeGraph envGraph;
    dca::compactRadio::LedLabelToggle envViewButton, envPowerButton;
    juce::ToggleButton envSource;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> envPowerAttachment,envSourceAttachment;
    std::array<DetentedSlider,6> envKnobs;
    std::array<ParameterDragLabel,6> envLabels;
    std::array<std::unique_ptr<SliderAttachment>,6> envAttachments;
    const std::array<const char*,6> envIds {"envSensitivity","envAttack","envRelease","envHP","envLP","envDepth"};
    bool envView=false;
    dca::compactRadio::LedLabelToggle hostSync;
    dca::compactRadio::LedLabelToggle bipolarButton;
    dca::compactRadio::LedLabelToggle animateButton;
    std::array<dca::compactRadio::LedLabelToggle, 4> gateModeButtons;
    std::array<dca::compactRadio::LedLabelToggle, 3> bankButtons, bankPowerButtons;
    CircularTextToggle rangeLinkButton;
    juce::uint32 lastUserRefresh = 0;
    int displayedWaveform = -1;
    juce::File displayedUserSequence;
    SteppedComboBox waveformBox;
    SteppedComboBox userSequenceBox;
    SteppedComboBox directionBox, directionModeBox;
    juce::ToggleButton nudgeLeft;
    juce::ToggleButton nudgeRight;
    juce::ToggleButton gateNudgeLeft;
    juce::ToggleButton gateNudgeRight;
    DetentedSlider rateSlider;
    DetentedSlider startSlider;
    DetentedSlider endSlider;
    DetentedSlider attackSlider;
    DetentedSlider releaseSlider;
    DetentedSlider peakSlider;
    DetentedSlider moveSlider;
    DetentedSlider shortGateSlider;
    DetentedSlider longGateSlider;
    DetentedSlider gateAttackSlider, gateReleaseSlider;
    std::array<juce::Label, 1> headingHelpAreas;
    ParameterDragLabel startLabel;
    ParameterDragLabel endLabel;
    ParameterDragLabel attackLabel;
    ParameterDragLabel releaseLabel;
    ParameterDragLabel peakLabel;
    ParameterDragLabel moveLabel;
    ParameterDragLabel shortGateLabel;
    ParameterDragLabel longGateLabel;
    ParameterDragLabel gateAttackLabel, gateReleaseLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        hostSyncAttachment, rangeLinkAttachment;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>, 3> bankPowerAttachments;
    std::unique_ptr<juce::ParameterAttachment> bipolarModeAttachment,
        negativeModeAttachment, gateModeAttachment;
    std::unique_ptr<dca::SortedChoiceAttachment> directionAttachment, directionModeAttachment;
    std::unique_ptr<SliderAttachment> rateAttachment, startAttachment,
        endAttachment, attackAttachment, releaseAttachment, peakAttachment,
        moveAttachment, shortGateAttachment, longGateAttachment, gateAttackAttachment, gateReleaseAttachment;
    juce::Array<juce::File> userSequenceFiles;
    std::unique_ptr<juce::FileChooser> sequenceFileChooser;
    bool sequenceChooserActive = false;
    juce::Colour accent { 0xff34d6c6 };
    int linkedRangeLength = expansefx::sequencer::stepCount - 1;
    int displayedPolarityMode = -1;
    int displayedGateMode = -1;
    bool updatingPolarityParameters = false;
    bool updatingGateModeParameter = false;
    bool updatingLinkedRange = false;
    bool sequencerControlsEnabled = true;
    bool timingControlsEnabled = true;
    bool gateControlsEnabled = true;
    bool controlEnablementInitialized = false;
};

void ExpanseAudioProcessorEditor::InformationLabel::paint(juce::Graphics& g)
{
    juce::AttributedString text;
    text.setJustification(juce::Justification::left);
    text.setWordWrap(juce::AttributedString::WordWrap::byWord);
    text.append(getText(), getFont(), findColour(juce::Label::textColourId));
    juce::TextLayout layout;
    layout.createLayout(text, static_cast<float>(getWidth()));
    const float top = juce::jmax(0.0f, (static_cast<float>(getHeight()) - layout.getHeight()) * 0.5f);
    layout.draw(g, { 0.0f, top, static_cast<float>(getWidth()), layout.getHeight() });
}

void ExpanseAudioProcessorEditor::PresetDisplayLabel::paint(
    juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(findColour(juce::Label::backgroundColourId));
    g.fillRoundedRectangle(bounds, 3.0f);
    g.setColour(findColour(juce::Label::outlineColourId));
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);
    g.setColour(isEnabled()
        ? findColour(juce::Label::textColourId)
        : findColour(juce::Label::textColourId).darker(0.45f));
    g.setFont(getFont());
    g.drawFittedText(getText(), getLocalBounds().reduced(6, 1),
                     getJustificationType(), 1, 0.72f);
}

void ExpanseAudioProcessorEditor::PresetDisplayLabel::mouseDown(
    const juce::MouseEvent& event)
{
    if (isEnabled() && event.mods.isLeftButtonDown() && onShowMenu != nullptr)
        onShowMenu();
}

void ExpanseAudioProcessorEditor::PresetDisplayLabel::mouseWheelMove(
    const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (! isEnabled() || onStep == nullptr
        || std::abs(wheel.deltaY) < 0.0001f)
        return;

    const int direction = wheel.deltaY > 0.0f ? -1 : 1;
    const auto now = juce::Time::getMillisecondCounter();
    if (direction == lastWheelDirection && now - lastWheelTimeMs < 100u)
        return;

    lastWheelDirection = direction;
    lastWheelTimeMs = now;
    onStep(direction);
}

void ExpanseAudioProcessorEditor::ParameterDragLabel::setTargetAppearance(
    bool assigned, juce::Colour accent)
{
    if (targetAssigned == assigned && targetAccent == accent)
        return;

    targetAssigned = assigned;
    targetAccent = accent;
    refreshThemeColour();
    repaint();
}

void ExpanseAudioProcessorEditor::ParameterDragLabel::refreshThemeColour()
{
    setColour(juce::Label::textColourId, targetAssigned ? targetAccent : expanseTheme::ink(*this,knobLabelColour));
}

void ExpanseAudioProcessorEditor::ParameterDragLabel::paint(
    juce::Graphics& graphics)
{
    const auto parameterId = parameterIdProvider != nullptr
        ? parameterIdProvider() : juce::String();
    const bool draggable = expansefx::sequencer::targetChoiceForParameter(
        parameterId) > 0;
    if (!draggable && dragHandleOnly) return;
    if (!draggable && static_cast<bool>(getProperties().getWithDefault("sharedHeaderCaption", false)))
    {
        juce::Label::paint(graphics);
        return;
    }

    auto colour = targetAssigned ? targetAccent : expanseTheme::ink(*this, knobLabelColour);
    if (sequencerDimmed(*this))
        colour = sequencerDisabledText(*this);
    else if (! isEnabled())
        colour = colour.darker(0.42f);

    const auto caption = dragHandleOnly ? juce::String()
                                        : getText().trim();
    graphics.setColour(colour);
    if (fixedCaptionWidth)
    {
        graphics.drawText(caption, getLocalBounds(), getJustificationType(), false);
        if (draggable)
        {
            const auto labelFont = getFont();
            const float cw=juce::GlyphArrangement::getStringWidth(labelFont, caption);
            const float mw=juce::GlyphArrangement::getStringWidth(labelFont, "::");
            const float gap=juce::GlyphArrangement::getStringWidth(labelFont, " ");
            const float left=(getWidth()-cw)*0.5f;
            const float x=dragHandleRight?left+cw+gap:left-gap-mw;
            graphics.drawText("::",juce::roundToInt(x-2),0,juce::roundToInt(mw+4),getHeight(),getJustificationType(),false);
        }
        return;
    }
    // Measure the full caption + marker as a single layout. Keep the caption
    // centred where space permits, shifting the group only to avoid clipping.
    // Draw glyphs directly: no fitted-text ellipsis or clipped marker rectangle.
    const auto labelFont = getFont();
    const juce::String marker = draggable ? juce::String("::") : juce::String();
    auto width = [&](const juce::String& text)
    { return juce::GlyphArrangement::getStringWidth(labelFont, text); };
    const float captionWidth = width(caption), markerWidth = width(marker);
    const float gap = caption.isEmpty() || !draggable ? 0.0f : juce::jmax(2.0f, width(" "));
    const float groupWidth = captionWidth + markerWidth + gap;
    const float desiredLeft = headingRightAligned ? getWidth() - 2.0f - groupWidth : caption.isEmpty() ? (getWidth() - markerWidth) * 0.5f
        : (getWidth() - captionWidth) * 0.5f - (dragHandleRight ? 0.0f : markerWidth + gap);
    const float groupLeft = juce::jlimit(2.0f, juce::jmax(2.0f, getWidth() - 2.0f - groupWidth), desiredLeft);
    const float baseline = (getHeight() - labelFont.getHeight()) * 0.5f + labelFont.getAscent();
    juce::GlyphArrangement glyphs;
    if (draggable)
        glyphs.addLineOfText(labelFont, marker,
                            groupLeft + (dragHandleRight ? captionWidth + gap : 0.0f), baseline);
    if (!caption.isEmpty())
        glyphs.addLineOfText(labelFont, caption,
                            groupLeft + (dragHandleRight ? 0.0f : markerWidth + gap), baseline);
    glyphs.draw(graphics);
}

int ExpanseAudioProcessorEditor::ParameterDragLabel::requiredHeadingWidth() const
{
    const bool draggable = parameterIdProvider != nullptr
        && expansefx::sequencer::targetChoiceForParameter(parameterIdProvider()) > 0;
    const auto headingFont = getFont();
    const auto caption = dragHandleOnly ? juce::String() : getText().trim();
    const float captionWidth = juce::GlyphArrangement::getStringWidth(headingFont, caption);
    const float markerWidth = draggable ? juce::GlyphArrangement::getStringWidth(headingFont, "::") : 0.0f;
    const float gap = draggable && caption.isNotEmpty() ? juce::jmax(2.0f, juce::GlyphArrangement::getStringWidth(headingFont, " ")) : 0.0f;
    return 4 + static_cast<int>(std::ceil(captionWidth + markerWidth + gap));
}

void ExpanseAudioProcessorEditor::ParameterDragLabel::mouseDrag(
    const juce::MouseEvent& event)
{
    if (event.getDistanceFromDragStart() < 4)
        return;
    const auto parameterId = parameterIdProvider != nullptr
        ? parameterIdProvider() : juce::String();
    if (expansefx::sequencer::targetChoiceForParameter(parameterId) <= 0)
        return;
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this))
        if (! container->isDragAndDropActive())
            container->startDragging(
                juce::var(juce::String(sequencerTargetDragPrefix) + parameterId),
                this);
}

ExpanseAudioProcessorEditor::LookAndFeel::LookAndFeel(
    bool compactPopupFont, bool zoomPopup)
    : popupBorderColour(juce::Colour(0xff1479b8)),
      useCompactPopupFont(compactPopupFont), useZoomPopup(zoomPopup)
{
    setColour(juce::Slider::textBoxTextColourId, knobValueColour);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff14181d));
    setColour(juce::PopupMenu::textColourId, knobValueColour);
    setColour(juce::PopupMenu::highlightedBackgroundColourId,
              juce::Colour(0xff2a3037));
    setColour(juce::PopupMenu::highlightedTextColourId,
              knobValueColour);
}

void ExpanseAudioProcessorEditor::LookAndFeel::setThemePalette(const expanseTheme::Palette& palette)
{
    componentPalette = &palette;
    setColour(juce::Slider::textBoxTextColourId, expanseTheme::colour(palette,expanseTheme::value));
    setColour(juce::PopupMenu::backgroundColourId, expanseTheme::colour(palette,expanseTheme::menuBackground));
    setColour(juce::PopupMenu::textColourId, expanseTheme::colour(palette,expanseTheme::value));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, expanseTheme::colour(palette,expanseTheme::menuHighlight));
    setColour(juce::PopupMenu::highlightedTextColourId, expanseTheme::colour(palette,expanseTheme::value));
}

juce::Font ExpanseAudioProcessorEditor::LookAndFeel::getPopupMenuFont()
{
    auto font = juce::LookAndFeel_V4::getPopupMenuFont();
    if (useCompactPopupFont)
        font.setHeight(juce::jmax(9.0f, font.getHeight() - 1.5f));
    return font;
}

juce::Font ExpanseAudioProcessorEditor::LookAndFeel::getComboBoxFont(
    juce::ComboBox& box)
{
    auto font = juce::LookAndFeel_V4::getComboBoxFont(box);
    if (static_cast<bool>(box.getProperties().getWithDefault(
            "compactClosedCombo", false)))
        font.setHeight(font.getHeight() * 0.85f);
    return font;
}

void ExpanseAudioProcessorEditor::LookAndFeel::drawComboBoxTextWhenNothingSelected(
    juce::Graphics& g, juce::ComboBox& box, juce::Label& label)
{
    // JUCE paints the empty caption in ComboBox coordinates, whereas a
    // selected value is painted at the child label's actual origin.
    if (box.getName() == "User Sequence"
        && static_cast<bool>(box.getProperties().getWithDefault("compactClosedCombo", false)))
    {
        const juce::Graphics::ScopedSaveState saved(g);
        g.setOrigin(label.getX(), label.getY());
        if (sequencerDimmed(box))
        {
            // Match the selected-value label's disabled ink and text bounds.
            // JUCE's native placeholder uses a different shade, so bypass it
            // only while this USER selector is visually dimmed.
            g.setColour(sequencerDisabledText(label));
            g.setFont(label.getFont());
            g.drawFittedText(box.getTextWhenNothingSelected(),
                             label.getBorderSize().subtractedFrom(label.getLocalBounds()),
                             label.getJustificationType(), 1, label.getMinimumHorizontalScale());
        }
        else
            juce::LookAndFeel_V4::drawComboBoxTextWhenNothingSelected(g, box, label);
        return;
    }
    juce::LookAndFeel_V4::drawComboBoxTextWhenNothingSelected(g, box, label);
}

void ExpanseAudioProcessorEditor::LookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    if (auto* box = dynamic_cast<juce::ComboBox*>(label.getParentComponent()))
    {
        const auto& comboProperties = box->getProperties();
        if (comboProperties.contains("animatedChoiceText") && !label.isBeingEdited())
        {
            // Paint the effective choice without changing the attachment's
            // underlying selected ID, text, or host parameter.
            g.fillAll(label.findColour(juce::Label::backgroundColourId));
            g.setColour(label.findColour(juce::Label::textColourId)
                .withMultipliedAlpha(label.isEnabled() ? 1.0f : 0.5f));
            g.setFont(label.getFont());
            g.drawFittedText(comboProperties["animatedChoiceText"].toString(),
                label.getBorderSize().subtractedFrom(label.getLocalBounds()),
                label.getJustificationType(), 1, label.getMinimumHorizontalScale());
            return;
        }
    }
    if (! sequencerDimmed(label) || label.isBeingEdited())
    {
        juce::LookAndFeel_V4::drawLabel(g, label);
        return;
    }
    g.fillAll(label.findColour(juce::Label::backgroundColourId));
    g.setColour(sequencerDisabledText(label));
    g.setFont(label.getFont());
    g.drawFittedText(label.getText(), label.getBorderSize().subtractedFrom(label.getLocalBounds()),
                     label.getJustificationType(), 1, label.getMinimumHorizontalScale());
}

// The compact controls need a much smaller right-hand arrow reservation
// than the native 30 px. Use the same geometry for painting and text layout.
namespace { constexpr int compactComboArrowSpace = 18; }
void ExpanseAudioProcessorEditor::LookAndFeel::drawComboBox(
    juce::Graphics& g, int width, int height, bool down, int bx, int by,
    int bw, int bh, juce::ComboBox& box)
{
    const ScopedSequencerGraphicsDim dim(g, box);
    if (!static_cast<bool>(box.getProperties().getWithDefault("compactClosedCombo", false)))
    {
        juce::LookAndFeel_V4::drawComboBox(g,width,height,down,bx,by,bw,bh,box);
        return;
    }
    const juce::Rectangle<float> bounds(0.0f,0.0f,static_cast<float>(width),static_cast<float>(height));
    const float radius = 3.0f;
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds,radius);
    g.setColour(box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(bounds.reduced(0.5f),radius,1.0f);
    const float x = static_cast<float>(width) - 10.0f, y = static_cast<float>(height) * 0.5f;
    juce::Path chevron;
    chevron.startNewSubPath(x-5.5f,y-2.0f);
    chevron.lineTo(x,y+3.0f);
    chevron.lineTo(x+5.5f,y-2.0f);
    g.setColour(box.findColour(juce::ComboBox::arrowColourId).withAlpha(box.isEnabled()?0.9f:0.2f));
    g.strokePath(chevron,juce::PathStrokeType(2.0f));
}

void ExpanseAudioProcessorEditor::LookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    if (!static_cast<bool>(box.getProperties().getWithDefault("compactClosedCombo", false)))
    {
        juce::LookAndFeel_V4::positionComboBoxText(box,label);
        return;
    }
    label.setBounds(2,1,juce::jmax(0,box.getWidth()-compactComboArrowSpace-2),juce::jmax(0,box.getHeight()-2));
    label.setBorderSize(juce::BorderSize<int>(0,1,0,1));
    label.setFont(getComboBoxFont(box));
}

juce::Label* ExpanseAudioProcessorEditor::LookAndFeel::createSliderTextBox(juce::Slider& slider)
{
    auto* label = juce::LookAndFeel_V4::createSliderTextBox(slider);
    const bool compactIr = static_cast<bool>(slider.getProperties().getWithDefault("compactIrValue", false));
    label->setFont(juce::Font(juce::FontOptions(compactIr ? 10.5f : 12.5f)));
    return label;
}

void ExpanseAudioProcessorEditor::LookAndFeel::drawRotarySlider(
    juce::Graphics& g, int x, int y, int width, int height,
    float position, float startAngle, float endAngle, juce::Slider& slider)
{
    const ScopedSequencerGraphicsDim dim(g, slider);
    if (slider.getProperties().contains("animatedNormalised"))
        position = juce::jlimit(0.0f, 1.0f, static_cast<float>(
            slider.getProperties()["animatedNormalised"]));
    const auto knobExtent = static_cast<float>(juce::jmin(width, height));
    const auto standardRadius = knobExtent * 0.40f + 2.0f;
    const auto radius = static_cast<bool>(slider.getProperties().getWithDefault(
        "afterglowTopBarKnob", false))
        ? juce::jmin(standardRadius, knobExtent * 0.5f - 2.0f)
        : standardRadius;
    const auto centre = juce::Point<float>(static_cast<float>(x + width) * 0.5f,
                                           static_cast<float>(y + height) * 0.5f);
    const auto angle = startAngle + position * (endAngle - startAngle);
    // Gate knobs remain editable in OFF but must use the same disabled
    // palette as an inactive modulation sequencer, not dimmed active ink.
    const bool enabled = slider.isEnabled() && ! sequencerDimmed(slider);
    const auto trackColour = enabled ? expanseTheme::ink(*this, knobTrackColour) : expanseTheme::ink(*this, juce::Colour(0xff25292e));
    const auto bodyColour = enabled ? expanseTheme::ink(*this, knobBodyColour) : expanseTheme::ink(*this, juce::Colour(0xff202328));
    auto indicatorColour = enabled ? ((static_cast<bool>(slider.getProperties().getWithDefault("themeHsl",false))
            || static_cast<bool>(slider.getProperties().getWithDefault("fixedRotaryColour", false)))
            ? slider.findColour(juce::Slider::rotarySliderFillColourId)
            : expanseTheme::ink(*this, slider.findColour(juce::Slider::rotarySliderFillColourId)))
                                   : expanseTheme::ink(*this, juce::Colour(0xff555b63));

    if (enabled && slider.isMouseOverOrDragging())
        indicatorColour = indicatorColour.brighter(0.10f);

    float fillStartAngle = startAngle;
    float fillEndAngle = angle;
    if (static_cast<bool>(slider.getProperties().getWithDefault("reverseRotaryFill", false)))
    {
        fillStartAngle = angle;
        fillEndAngle = endAngle;
    }
    else if (slider.getProperties().contains("rotaryFillCentre") || static_cast<bool>(slider.getProperties().getWithDefault("hasCentreDetent", false)))
    {
        const double centreDetent = static_cast<double>(slider.getProperties()
            .getWithDefault("rotaryFillCentre", slider.getProperties().getWithDefault("centreDetentValue", 0.0)));
        const auto normalisedCentre = static_cast<float>(slider.getNormalisableRange()
            .convertTo0to1(centreDetent));
        const float centreAngle = startAngle + normalisedCentre * (endAngle - startAngle);
        fillStartAngle = juce::jmin(angle, centreAngle);
        fillEndAngle = juce::jmax(angle, centreAngle);
    }

    constexpr float ringThickness = 2.0f;
    juce::Path track;
    track.addCentredArc(centre.x, centre.y, radius, radius,
                        0.0f, startAngle, endAngle, true);
    g.setColour(trackColour);
    g.strokePath(track, juce::PathStrokeType(ringThickness,
                                              juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));

    if (std::abs(fillEndAngle - fillStartAngle) > 0.0001f)
    {
        juce::Path fill;
        fill.addCentredArc(centre.x, centre.y, radius, radius,
                           0.0f, fillStartAngle, fillEndAngle, true);
        g.setColour(indicatorColour);
        g.strokePath(fill, juce::PathStrokeType(ringThickness,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }

    g.setColour(bodyColour);
    g.fillEllipse(centre.x - radius * 0.72f,
                  centre.y - radius * 0.72f,
                  radius * 1.44f,
                  radius * 1.44f);
    g.setColour(indicatorColour);
    g.drawLine(centre.x, centre.y,
               centre.x + std::sin(angle) * radius * 0.58f,
               centre.y - std::cos(angle) * radius * 0.58f,
               2.0f);
}

void ExpanseAudioProcessorEditor::LookAndFeel::drawLinearSlider(
    juce::Graphics& graphics, int x, int y, int width, int height,
    float sliderPosition, float minSliderPosition, float maxSliderPosition,
    juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (slider.getProperties().contains("animatedNormalised"))
    {
        const float animated = juce::jlimit(
            0.0f, 1.0f, static_cast<float>(
                slider.getProperties()["animatedNormalised"]));
        sliderPosition = style == juce::Slider::LinearVertical
            ? static_cast<float>(y + height - 1)
                - animated * static_cast<float>(height - 2)
            : static_cast<float>(x + 1)
                + animated * static_cast<float>(width - 2);
    }
    if (style != juce::Slider::LinearVertical
        && style != juce::Slider::LinearHorizontal)
    {
        juce::LookAndFeel_V4::drawLinearSlider(
            graphics, x, y, width, height, sliderPosition,
            minSliderPosition, maxSliderPosition, style, slider);
        return;
    }

    const bool enabled = slider.isEnabled();
    const auto accent = enabled
        ? (static_cast<bool>(slider.getProperties().getWithDefault("themeHsl",false))
            ? slider.findColour(juce::Slider::rotarySliderFillColourId)
            : expanseTheme::ink(*this, slider.findColour(juce::Slider::rotarySliderFillColourId)))
        : expanseTheme::ink(*this, juce::Colour(0xff555b63));
    if (style == juce::Slider::LinearHorizontal)
    {
        const float left = static_cast<float>(x + 1);
        const float right = static_cast<float>(x + width - 1);
        const float centreX = 0.5f * (left + right);
        const float centreY = static_cast<float>(y + height / 2);
        graphics.setColour(enabled
            ? expanseTheme::ink(*this, juce::Colour(0xffb5bac0)).withAlpha(0.86f)
            : expanseTheme::ink(*this, juce::Colour(0xff555b63)).withAlpha(0.58f));
        graphics.drawLine(left, centreY, right, centreY, 1.25f);
        graphics.drawLine(centreX, centreY - 4.0f,
                          centreX, centreY + 4.0f, 1.0f);
        graphics.setColour(accent);
        graphics.fillRoundedRectangle(sliderPosition - 2.0f,
                                      centreY - 6.0f,
                                      4.0f, 12.0f, 1.0f);
        return;
    }

    const float centreX = static_cast<float>(x + width / 2);
    const float top = static_cast<float>(y + 1);
    const float bottom = static_cast<float>(y + height - 1);
    const float centreY = 0.5f * (top + bottom);
    graphics.setColour(enabled
        ? expanseTheme::ink(*this, knobTrackColour).withAlpha(0.90f)
        : expanseTheme::ink(*this, juce::Colour(0xff555b63)).withAlpha(0.58f));
    graphics.drawLine(centreX, top, centreX, bottom, 1.25f);
    graphics.setColour(accent.withAlpha(enabled ? 0.92f : 0.42f));
    graphics.drawLine(centreX, centreY, centreX, sliderPosition, 2.6f);
    graphics.setColour(enabled
        ? expanseTheme::ink(*this, knobTrackColour).withAlpha(0.90f)
        : expanseTheme::ink(*this, juce::Colour(0xff555b63)).withAlpha(0.58f));
    graphics.drawLine(centreX - 4.0f, centreY,
                      centreX + 4.0f, centreY, 1.0f);
    graphics.setColour(accent);
    graphics.fillRoundedRectangle(centreX - 6.0f,
                                  sliderPosition - 2.0f,
                                  12.0f, 4.0f, 1.0f);
}

void ExpanseAudioProcessorEditor::LookAndFeel::drawToggleButton(
    juce::Graphics& g, juce::ToggleButton& button,
    bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    const auto bounds = button.getLocalBounds().toFloat();
    const bool ledOnly = static_cast<bool>(button.getProperties().getWithDefault("ledOnly", false));
    const bool statusLedOnly = static_cast<bool>(
        button.getProperties().getWithDefault("statusLedOnly", false));
    const bool snowflakeIcon = static_cast<bool>(
        button.getProperties().getWithDefault("snowflakeIcon", false));
    const bool listIcon = static_cast<bool>(
        button.getProperties().getWithDefault("listIcon", false));
    const bool themeGearIcon = static_cast<bool>(
        button.getProperties().getWithDefault("themeGearIcon", false));
    const bool duckIcon = static_cast<bool>(
        button.getProperties().getWithDefault("duckIcon", false));
    const bool designerIcon = static_cast<bool>(
        button.getProperties().getWithDefault("designerIcon", false));
    const int presetArrowDirection = static_cast<int>(
        button.getProperties().getWithDefault("presetArrowDirection", 0));
    const bool saveIcon = static_cast<bool>(
        button.getProperties().getWithDefault("saveIcon", false));
    const bool saveAsIcon = static_cast<bool>(
        button.getProperties().getWithDefault("saveAsIcon", false));
    const bool folderIcon = static_cast<bool>(
        button.getProperties().getWithDefault("folderIcon", false));
    const bool rangeLinkIcon = static_cast<bool>(
        button.getProperties().getWithDefault("rangeLinkIcon", false));
    const bool randomIcon = static_cast<bool>(
        button.getProperties().getWithDefault("randomIcon", false));
    const bool mixLockIcon = static_cast<bool>(
        button.getProperties().getWithDefault("mixLockIcon", false));
    const bool sequencerLabelStyle = static_cast<bool>(
        button.getProperties().getWithDefault("sequencerLabelStyle", false));
    const bool standardTextButton = static_cast<bool>(
        button.getProperties().getWithDefault("standardTextButton", false));
    const bool midiIcon = static_cast<bool>(button.getProperties().getWithDefault("midiLearnIcon", false));
    const bool yellowActive = static_cast<bool>(button.getProperties().getWithDefault("yellowActive", false));
    const bool active = static_cast<bool>(button.getProperties().getWithDefault(
        "animatedToggleState", button.getToggleState()));
    // Use the visual state for icon colours without disabling Gate editing.
    const bool dimmed = sequencerDimmed(button);
    const bool enabled = button.isEnabled() && ! dimmed;
    if (dimmed)
    {
        shouldDrawButtonAsHighlighted = false;
        shouldDrawButtonAsDown = false;
    }
    if (static_cast<bool>(button.getProperties().getWithDefault("compactRadioToggle", false)))
    {
        dca::compactRadio::draw(g, button, shouldDrawButtonAsHighlighted,
                                shouldDrawButtonAsDown, [this](juce::Colour c) { return expanseTheme::ink(*this,c); });
        return;
    }
    auto activeColour = ledOnly ? expanseTheme::ink(*this, juce::Colour(0xffff9363)) : expanseTheme::ink(*this, controlAccentColour);
    const auto configuredColour = button.getProperties()
        .getWithDefault("activeColour", juce::var()).toString();
    if (configuredColour.isNotEmpty())
        activeColour = expanseTheme::ink(*this, juce::Colour::fromString(configuredColour));

    if (shouldDrawButtonAsHighlighted)
        activeColour = activeColour.brighter(0.10f);
    if (shouldDrawButtonAsDown)
        activeColour = activeColour.darker(0.15f);

    if (rangeLinkIcon)
    {
        paintCircularLinkButton(g, button, active, enabled, shouldDrawButtonAsHighlighted,
                                shouldDrawButtonAsDown);
        return;
    }

    if (static_cast<bool>(button.getProperties().getWithDefault("freezeModeLed", false)))
    {
        // One control owns the caption and LED: one hit area and one help string.
        const auto led = juce::Rectangle<float>(dca::compactRadio::smallSequencerDiameter,
                                                dca::compactRadio::smallSequencerDiameter)
            .withCentre({ bounds.getCentreX(), 18.0f });
        if (active && enabled)
        {
            g.setColour(activeColour.withAlpha(0.20f));
            g.fillEllipse(dca::compactRadio::unclippedGlow(led, bounds));
        }
        g.setColour(active && enabled ? activeColour : expanseTheme::ink(*this, juce::Colour(0xff343940)));
        g.fillEllipse(led);
        g.setColour(active && enabled ? activeColour.brighter(0.30f) : expanseTheme::ink(*this, juce::Colour(0xff596069)));
        g.drawEllipse(led, 1.0f);
        g.setColour(expanseTheme::ink(*this, knobLabelColour));
        g.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        g.drawText(active ? "T" : "M", 0, 0, button.getWidth(), 12,
                   juce::Justification::centred, false);
        return;
    }

    if (snowflakeIcon || listIcon || themeGearIcon || duckIcon || designerIcon || presetArrowDirection != 0
        || saveIcon || saveAsIcon || folderIcon || rangeLinkIcon
        || randomIcon || mixLockIcon || standardTextButton || midiIcon)
    {
        const auto buttonBounds = bounds.reduced(0.5f);
        if (! mixLockIcon)
        {
            g.setColour(snowflakeIcon && active && enabled ? juce::Colour(0xff253e52)
                                         : active && enabled ? (yellowActive ? expanseTheme::ink(*this, juce::Colour(0xff47432c)) : activeColour.darker(0.32f))
                                         : expanseTheme::ink(*this, juce::Colour(0xff242a30)));
            g.fillRoundedRectangle(buttonBounds, 3.0f);
            g.setColour(snowflakeIcon && active && enabled ? freezeActiveColour
                                         : active && enabled ? (yellowActive ? expanseTheme::ink(*this, knobIndicatorColour) : activeColour.brighter(0.12f))
                                         : (shouldDrawButtonAsHighlighted
                                                ? expanseTheme::ink(*this, knobLabelColour)
                                                : expanseTheme::ink(*this, juce::Colour(0xff59616a))));
            g.drawRoundedRectangle(buttonBounds, 3.0f, 1.0f);
        }

        const auto iconColour = mixLockIcon
            ? (active && enabled ? activeColour
                                 : expanseTheme::ink(*this, juce::Colour(0xff69717b)))
            : presetArrowDirection != 0
            ? expanseTheme::ink(*this, knobIndicatorColour).withAlpha(enabled ? 0.9f : 0.2f)
            : (enabled
                   ? (active ? (yellowActive ? expanseTheme::ink(*this, knobIndicatorColour).brighter(0.12f) : juce::Colours::white) : expanseTheme::ink(*this, knobValueColour))
                   : expanseTheme::ink(*this, knobLabelColour).darker(0.45f));
        g.setColour(iconColour);
        if (mixLockIcon)
        {
            const auto centre = bounds.getCentre();
            const auto body = juce::Rectangle<float>(10.0f, 8.0f)
                .withCentre(centre.translated(0.0f, 2.5f));
            const auto shackle = juce::Rectangle<float>(7.0f, 8.0f)
                .withCentre(centre.translated(0.0f, -2.0f));
            g.drawRoundedRectangle(shackle, 3.5f, 1.5f);
            g.fillRoundedRectangle(body, 1.5f);
            g.setColour(expanseTheme::ink(*this, juce::Colour(0xff242a30)));
            g.fillEllipse(centre.x - 1.0f, centre.y + 1.0f,
                          2.0f, 2.0f);
        }
        else if (midiIcon)
        {
            expansefx::artwork::drawMidiLearnIcon(g, bounds, iconColour);
        }
        else if (randomIcon)
        {
            g.setFont(juce::Font(juce::FontOptions(
                15.0f, juce::Font::bold)));
            g.drawText("!!!", button.getLocalBounds(),
                       juce::Justification::centred, false);
        }
        else if (standardTextButton)
        {
            g.setFont(juce::Font(juce::FontOptions(9.0f, juce::Font::bold)));
            g.drawFittedText(button.getButtonText(),
                                 (static_cast<bool>(button.getProperties().getWithDefault("hasSequencerPower", false))
                                 ? button.getLocalBounds().withTrimmedLeft(16)
                                 : button.getLocalBounds()).reduced(5, 2),
                                 juce::Justification::centred, 1);
        }
        else if (snowflakeIcon)
        {
            // Ice-blue active state only; retain the original unlit theme ink.
            if (active && enabled) g.setColour(juce::Colour(0xffc8ecff));
            const auto centre = bounds.getCentre();
            const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.35f;
            // Six open, branched crystal arms, with no polygon or central web.
            juce::Path crystal;
            for (int arm = 0; arm < 6; ++arm)
            {
                const float angle = juce::MathConstants<float>::pi * (static_cast<float>(arm) / 3.0f - 0.5f);
                const juce::Point<float> d(std::cos(angle), std::sin(angle));
                const juce::Point<float> n(-d.y, d.x);
                crystal.startNewSubPath(centre);
                crystal.lineTo(centre + d * radius);
                for (const float fraction : { 0.43f, 0.73f })
                {
                    const auto root = centre + d * (radius * fraction);
                    for (const float side : { -1.0f, 1.0f })
                    {
                        crystal.startNewSubPath(root);
                        crystal.lineTo(root + d * (radius * 0.20f) + n * (side * radius * 0.22f));
                    }
                }
            }
            g.strokePath(crystal, juce::PathStrokeType(1.15f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else if (themeGearIcon)
        {
            expanseTheme::drawGearIcon(g, bounds);
        }
        else if (duckIcon)
        {
            drawDuckIcon(g, bounds);
        }
        else if (designerIcon)
        {
            // Three staggered adjustment sliders: a text-free Designer glyph.
            const auto centre = bounds.getCentre();
            constexpr std::array<float, 3> offsets {{ -3.5f, 3.0f, -1.0f }};
            for (std::size_t i = 0; i < offsets.size(); ++i)
            {
                const float x = centre.x + (static_cast<float>(i) - 1.0f) * 6.0f;
                const float y = centre.y + offsets[i];
                g.drawLine(x, centre.y - 8.0f, x, y - 2.0f, 1.4f);
                g.drawLine(x, y + 2.0f, x, centre.y + 8.0f, 1.4f);
                g.fillRoundedRectangle(x - 2.6f, y - 1.6f, 5.2f, 3.2f, 0.9f);
            }
        }
        else if (listIcon)
        {
            const float left = bounds.getX() + bounds.getWidth() * 0.26f;
            const float lineLeft = bounds.getX() + bounds.getWidth() * 0.43f;
            const float lineRight = bounds.getRight() - bounds.getWidth() * 0.22f;
            for (int row = 0; row < 3; ++row)
            {
                const float y = bounds.getY() + bounds.getHeight()
                              * (0.31f + static_cast<float>(row) * 0.19f);
                g.fillEllipse(left - 1.25f, y - 1.25f, 2.5f, 2.5f);
                g.drawLine(lineLeft, y, lineRight, y, 1.5f);
            }
        }
        else if (presetArrowDirection != 0)
        {
            const auto centre = bounds.getCentre();
            const float arrowScale = static_cast<bool>(
                button.getProperties().getWithDefault(
                    "compactPresetArrow", false)) ? 0.75f : 1.0f;
            const float innerOffset = 2.0f * arrowScale;
            const float pointOffset = 3.0f * arrowScale;
            const float halfHeight = 7.0f * arrowScale;
            juce::Path arrow;
            if (presetArrowDirection < 0)
            {
                arrow.startNewSubPath(centre.x + innerOffset,
                                      centre.y - halfHeight);
                arrow.lineTo(centre.x - pointOffset, centre.y);
                arrow.lineTo(centre.x + innerOffset,
                             centre.y + halfHeight);
            }
            else
            {
                arrow.startNewSubPath(centre.x - innerOffset,
                                      centre.y - halfHeight);
                arrow.lineTo(centre.x + pointOffset, centre.y);
                arrow.lineTo(centre.x - innerOffset,
                             centre.y + halfHeight);
            }
            g.strokePath(arrow, juce::PathStrokeType(2.0f * arrowScale));
        }
        else if (folderIcon)
        {
            const auto icon = juce::Rectangle<float>(14.0f, 10.0f)
                .withCentre(bounds.getCentre().translated(0.0f, 1.0f));
            g.fillRoundedRectangle(icon, 1.5f);
            g.fillRect(icon.getX() + 1.5f, icon.getY() - 2.0f,
                       5.0f, 3.0f);
        }
        else
        {
            const auto icon = bounds.withSizeKeepingCentre(14.0f, 14.0f);

            g.drawRoundedRectangle(icon, 1.5f, 1.4f);
            g.fillRect(icon.getX() + 3.0f, icon.getY(),
                       icon.getWidth() - 6.0f, 5.0f);
            g.setColour(expanseTheme::ink(*this, juce::Colour(0xff242a30)));
            g.fillRect(icon.getX() + 5.0f, icon.getY() + 1.0f,
                       icon.getWidth() - 9.0f, 3.0f);
            g.setColour(iconColour);
            g.drawRect(icon.getX() + 3.5f, icon.getBottom() - 7.0f,
                       icon.getWidth() - 7.0f, 5.0f, 1.2f);

            if (saveAsIcon)
            {
                const auto pencilStart = juce::Point<float>(
                    icon.getRight() - 4.0f, icon.getBottom() + 2.5f);
                const auto pencilEnd = juce::Point<float>(
                    icon.getRight() + 3.0f, icon.getBottom() - 4.5f);
                g.drawLine({ pencilStart, pencilEnd }, 2.8f);
                g.fillEllipse(pencilEnd.x - 1.6f, pencilEnd.y - 1.6f,
                              3.2f, 3.2f);
                g.drawLine(pencilStart.x - 1.3f, pencilStart.y + 1.3f,
                           pencilStart.x + 1.3f, pencilStart.y - 1.3f,
                           1.3f);
            }
        }
        return;
    }

    const bool centredLed = ledOnly || statusLedOnly;
    const float configuredLedDiameter = static_cast<float>(
        button.getProperties().getWithDefault("ledDiameter", -1.0f));
    const float diameter = configuredLedDiameter > 0.0f
                         ? configuredLedDiameter
                         : statusLedOnly
                           ? dca::compactRadio::smallSequencerDiameter
                           : ledOnly
                             ? juce::jmin(bounds.getWidth(), bounds.getHeight()) - 6.0f
                             : dca::compactRadio::labelLedDiameter(button);
    const juce::Font toggleFont(sequencerLabelStyle
        ? juce::FontOptions(10.5f, juce::Font::bold)
        : juce::FontOptions(11.0f));
    const float textWidth = statusLedOnly ? 0.0f
        : juce::GlyphArrangement::getStringWidth(toggleFont, button.getButtonText());
    const float contentWidth = diameter + 5.0f + textWidth;
    const float contentX = bounds.getCentreX() - contentWidth * 0.5f;
    const float fixedLedCentreX = static_cast<float>(button.getProperties()
        .getWithDefault("fixedLedCentreX", -1.0f));
    const juce::Point<float> centre = centredLed
        ? bounds.getCentre()
        : juce::Point<float>(fixedLedCentreX >= 0.0f
                                 ? fixedLedCentreX
                                 : contentX + diameter * 0.5f,
                             bounds.getCentreY());
    const auto ledBounds = juce::Rectangle<float>(diameter, diameter).withCentre(centre);
    const bool dimLabelLed = ! centredLed && sequencerLabelStyle && sequencerDimmed(button);
    if (dimLabelLed)
        g.beginTransparencyLayer(sequencerDisabledOpacity);
    if (active && enabled)
    {
        g.setColour(activeColour.withAlpha(0.20f));
        g.fillEllipse(dca::compactRadio::unclippedGlow(ledBounds, bounds));
    }

    if (statusLedOnly)
    {
        const auto disabledActiveColour = activeColour.darker(0.72f);
        g.setColour(enabled
            ? (active ? activeColour : expanseTheme::ink(*this, juce::Colour(0xff343940)))
            : (active ? disabledActiveColour : expanseTheme::ink(*this, juce::Colour(0xff282c31))));
        g.fillEllipse(ledBounds);
        g.setColour(enabled
            ? (active ? activeColour.brighter(0.30f) : expanseTheme::ink(*this, juce::Colour(0xff596069)))
            : (active ? disabledActiveColour.brighter(0.12f)
                      : expanseTheme::ink(*this, juce::Colour(0xff41474e))));
        g.drawEllipse(ledBounds, 1.0f);
        if (button.getButtonText().isNotEmpty())
        {
            g.setColour(enabled
                ? (active ? expanseTheme::ink(*this, juce::Colour(0xff17201b)) : expanseTheme::ink(*this, knobValueColour))
                : expanseTheme::ink(*this, knobValueColour).darker(0.45f));
            g.setFont(juce::Font(juce::FontOptions(8.0f, juce::Font::bold)));
            g.drawText(button.getButtonText(), ledBounds.toNearestInt(),
                       juce::Justification::centred, false);
        }
        return;
    }

    if (ledOnly)
    {
        g.setColour(expanseTheme::ink(*this, juce::Colour(0xff24282e)));
        g.fillEllipse(ledBounds);
        g.setColour(active ? activeColour : expanseTheme::ink(*this, juce::Colour(0xff69717b)));
        g.drawEllipse(ledBounds, 1.0f);

        const float iconRadius = diameter * 0.285f;
        const float gapAngle = juce::MathConstants<float>::pi * 0.23f;
        juce::Path powerRing;
        powerRing.addCentredArc(centre.x, centre.y, iconRadius, iconRadius, 0.0f,
                               gapAngle,
                               juce::MathConstants<float>::twoPi - gapAngle,
                               true);
        g.strokePath(powerRing, juce::PathStrokeType(1.8f,
                                                     juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
        g.drawLine(centre.x, centre.y - iconRadius * 0.82f,
                   centre.x, centre.y + iconRadius * 0.10f, 1.8f);
        return;
    }

    g.setColour(active ? activeColour : expanseTheme::ink(*this, juce::Colour(0xff343940)));
    g.fillEllipse(ledBounds);
    g.setColour(active ? activeColour.brighter(0.30f) : expanseTheme::ink(*this, juce::Colour(0xff596069)));
    g.drawEllipse(ledBounds, 1.0f);

    if (dimLabelLed)
        g.endTransparencyLayer();
    g.setColour(dimLabelLed ? sequencerDisabledText(button)
        : (button.isEnabled() ? button.findColour(juce::ToggleButton::textColourId)
                              : expanseTheme::ink(*this, knobLabelColour).darker(0.35f)));
    g.setFont(toggleFont);
    const int textX = juce::roundToInt(fixedLedCentreX >= 0.0f
        ? centre.x + diameter * 0.5f + 5.0f
        : contentX + diameter + 5.0f);
    g.drawFittedText(button.getButtonText(), textX, 0,
                     juce::jmax(0, button.getWidth() - textX), button.getHeight(),
                     juce::Justification::centredLeft, 1);
}

void ExpanseAudioProcessorEditor::LookAndFeel::getIdealPopupMenuSectionHeaderSizeWithOptions(
    const juce::String& text, int standardMenuItemHeight,
    int& idealWidth, int& idealHeight, const juce::PopupMenu::Options& options)
{
    if (!useZoomPopup)
    {
        juce::LookAndFeel_V4::getIdealPopupMenuSectionHeaderSizeWithOptions(
            text, standardMenuItemHeight, idealWidth, idealHeight, options);
        return;
    }
    const int rowHeight = options.getStandardItemHeight() > 0
        ? options.getStandardItemHeight() : standardMenuItemHeight;
    getIdealPopupMenuItemSizeWithOptions(
        text, false, rowHeight,
        idealWidth, idealHeight, options);
    if (rowHeight > 0)
        idealHeight = rowHeight;
}

void ExpanseAudioProcessorEditor::LookAndFeel::drawPopupMenuItem(
    juce::Graphics& g, const juce::Rectangle<int>& area,
    bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
    bool hasSubMenu, const juce::String& text,
    const juce::String& shortcutKeyText, const juce::Drawable* icon,
    const juce::Colour* textColour)
{
    const auto insetArea = area.withTrimmedLeft(3).withTrimmedRight(3);
    juce::LookAndFeel_V4::drawPopupMenuItem(
        g, insetArea, isSeparator, isActive, isHighlighted, isTicked,
        hasSubMenu, text, shortcutKeyText, icon, textColour);
}

void ExpanseAudioProcessorEditor::LookAndFeel::drawPopupMenuSectionHeader(
    juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& sectionName)
{
    if (!useZoomPopup)
    {
        juce::LookAndFeel_V4::drawPopupMenuSectionHeader(g, area, sectionName);
        return;
    }
    auto font = getPopupMenuFont();
    const auto itemTextBounds = area.reduced(1);
    font.setHeight(juce::jmin(
        font.getHeight(),
        static_cast<float>(itemTextBounds.getHeight()) / 1.3f));
    g.setFont(font.boldened());
    g.setColour(findColour(juce::PopupMenu::headerTextColourId));
    g.drawFittedText(sectionName, area.reduced(12, 0),
                     juce::Justification::centredLeft, 1, 1.0f);
}

void ExpanseAudioProcessorEditor::LookAndFeel::drawPopupMenuBackground(
    juce::Graphics& g, int width, int height)
{
    g.fillAll(expanseTheme::ink(*this, juce::Colour(0xff14181d)));
    g.setColour(getPopupBorderColour());
    g.drawRect(0, 0, width, height, 2);
}

juce::PopupMenu::Options
ExpanseAudioProcessorEditor::LookAndFeel::getOptionsForComboBoxPopupMenu(
    juce::ComboBox& box, juce::Label& label)
{
    return juce::PopupMenu::Options()
        .withTargetComponent(&box)
        .withTargetScreenArea(box.getScreenBounds())
        .withPreferredPopupDirection(
            juce::PopupMenu::Options::PopupDirection::downwards)
        .withMinimumWidth(box.getWidth())
        .withMaximumNumColumns(1)
        .withStandardItemHeight(label.getHeight());
}

class ExpanseAudioProcessorEditor::MidiLearnOverlay final : public juce::Component
{
public:
    explicit MidiLearnOverlay(ExpanseAudioProcessorEditor& e) : editor(e)
    {
        setMouseCursor(juce::MouseCursor::NormalCursor);
    }
    void refresh()
    {
        std::vector<Target> next;
        const auto add = [&](juce::Component& component, const juce::String& id, juce::Rectangle<int> local, bool circle)
        {
            if (id.isEmpty() || !component.isShowing() || !component.isEnabled()
                || !editor.processor.isMidiLearnTarget(id)) return;
            auto b = getLocalArea(&component, local).toFloat();
            if (b.isEmpty()) return;
            for (auto& t : next)
                // The master and bank power LEDs have distinct parameter IDs.
                // Combine deliberate radio/nudge groups only as before.
                if (t.id == id && id != "sequencerEnabled")
                { t.bounds = t.bounds.getUnion(b); t.circle = false; return; }
            next.push_back({ id, b, circle, editor.processor.getMidiLearnCC(id), editor.processor.getArmedMidiLearn() == id });
        };
        const auto scan = [&](const auto& self, juce::Component& parent) -> void
        {
            for (int i = 0; i < parent.getNumChildComponents(); ++i)
            {
                auto* child = parent.getChildComponent(i);
                if (child == this || !child->isShowing()) continue;
                const auto id = child->getProperties().getWithDefault("midiLearnId", juce::var()).toString();
                if (id.isNotEmpty())
                {
                    if (auto* slider = dynamic_cast<juce::Slider*>(child))
                    {
                        const auto style = slider->getSliderStyle();
                        const bool rotary = style == juce::Slider::Rotary || style == juce::Slider::RotaryHorizontalDrag
                            || style == juce::Slider::RotaryVerticalDrag || style == juce::Slider::RotaryHorizontalVerticalDrag;
                        auto b = slider->getLookAndFeel().getSliderLayout(*slider).sliderBounds;
                        if (rotary)
                        {
                            const auto size = juce::jmin(b.getWidth(), b.getHeight());
                            const int diameter = juce::jmin(size, juce::roundToInt(size * 0.8f + 7.0f));
                            b = juce::Rectangle<int>(diameter, diameter).withCentre(b.getCentre());
                        }
                        add(*child, id, b, rotary);
                    }
                    else if (dynamic_cast<CircularTextToggle*>(child) != nullptr)
                        add(*child, id, child->getLocalBounds(), true);
                    else if (static_cast<bool>(child->getProperties().getWithDefault("sequencerBankPower", false)))
                        add(*child, id, juce::Rectangle<int>(8, 8).withCentre(child->getLocalBounds().getCentre()), true);
                    else add(*child, id, child->getLocalBounds(), false);
                    continue;
                }
                self(self, *child);
            }
        };
        scan(scan, editor.content);
        if (editor.sequencerOpen && editor.sequencerPanel != nullptr) editor.sequencerPanel->visitMidiTargetDials(add);
        if (next != targets)
        {
            targets = std::move(next);
            repaint();
            updateMouseCursor();
        }
    }
    bool hitTest(int, int) override
    {
        // Receive mouse moves across the whole panel so underlying controls
        // cannot show their own hand cursor outside a MIDI target.
        return true;
    }
    juce::MouseCursor getMouseCursor() override
    {
        // JUCE queries this when the mouse moves, including inside a single
        // overlay component. Use the real local outline hit test, not a cached
        // cursor state or the rectangular bounding box of a rotary.
        return juce::MouseCursor(find(getMouseXYRelative().toFloat(), false) != nullptr
            ? juce::MouseCursor::PointingHandCursor
            : juce::MouseCursor::NormalCursor);
    }
    void mouseEnter(const juce::MouseEvent&) override { updateMouseCursor(); }
    void mouseMove(const juce::MouseEvent&) override { updateMouseCursor(); }
    void mouseDrag(const juce::MouseEvent&) override { updateMouseCursor(); }
    void mouseDown(const juce::MouseEvent& event) override
    {
        const auto* target = find(event.position);
        if (target == nullptr) return;
        const auto id = target->id;
        if (event.mods.isRightButtonDown())
        {
            editor.processor.clearMidiLearn(id);
            editor.information.setText("MIDI LEARN | Assignment cleared.", juce::dontSendNotification);
        }
        else if (event.mods.isLeftButtonDown())
        {
            editor.processor.armMidiLearn(id);
            const auto* parameter = editor.processor.parameters.getParameter(id);
            if (expansefx::sequencer::baseId(id) == "sequencerStepNudge" || id == "sequencerGateNudge")
                editor.information.setText("MIDI LEARN | Turn an absolute MIDI CC knob for "
                    + juce::String(id == "sequencerStepNudge" ? "STEPS" : "GATE") + " nudge.",
                    juce::dontSendNotification);
            else
                editor.information.setText("MIDI LEARN | Move a MIDI controller for " + (parameter != nullptr ? parameter->getName(64) : (id == "sequencerWaveform" ? juce::String("WAVEFORM") : juce::String("USER"))) + ".", juce::dontSendNotification);
        }
        refresh();
    }
    void paint(juce::Graphics& g) override
    {
        for (const auto& target : targets)
        {
            const auto colour = target.armed ? expanseTheme::ink(*this, juce::Colour(0xffffd46a)) : expanseTheme::ink(*this, juce::Colour(0xff69bfff));
            g.setColour(colour.withAlpha(target.cc >= 0 || target.armed ? 1.0f : 0.7f));
            if (target.circle) g.drawEllipse(target.bounds, 1.5f);
            else g.drawRoundedRectangle(target.bounds, 2.0f, 1.3f);
            if (target.cc >= 0)
            {
                const auto badge = juce::Rectangle<float>(22.0f, 12.0f).withCentre(
                    { target.bounds.getCentreX(), target.bounds.getBottom() - 3.0f });
                g.setColour(expanseTheme::ink(*this, juce::Colour(0xff316b9f)));
                g.fillRoundedRectangle(badge, 3.0f);
                g.setColour(expanseTheme::ink(*this, juce::Colour(0xffa8d8ff)));
                g.drawRoundedRectangle(badge, 3.0f, 0.8f);
                g.setColour(juce::Colours::white);
                g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
                g.drawText(juce::String(target.cc), badge.toNearestInt(), juce::Justification::centred, false);
            }
        }
    }
private:
    struct Target
    {
        juce::String id;
        juce::Rectangle<float> bounds;
        bool circle;
        int cc;
        bool armed;
        bool operator==(const Target& t) const { return id == t.id && bounds == t.bounds && circle == t.circle && cc == t.cc && armed == t.armed; }
    };
    const Target* find(juce::Point<float> point, bool includeBadge = true) const
    {
        for (auto it = targets.rbegin(); it != targets.rend(); ++it)
        {
            bool inside = it->bounds.contains(point);
            if (inside && it->circle)
            {
                const auto centre = it->bounds.getCentre();
                const auto dx = point.x - centre.x;
                const auto dy = point.y - centre.y;
                const auto radius = it->bounds.getWidth() * 0.5f;
                inside = dx * dx + dy * dy <= radius * radius;
            }
            if (inside || (includeBadge && it->cc >= 0
                && juce::Rectangle<float>(22.0f, 12.0f)
                    .withCentre({ it->bounds.getCentreX(),
                                  it->bounds.getBottom() - 3.0f })
                    .contains(point)))
                return &*it;
        }
        return nullptr;
    }
    ExpanseAudioProcessorEditor& editor;
    std::vector<Target> targets;
};

void ExpanseAudioProcessorEditor::setMidiLearnOpen(bool open)
{
    if (midiLearnOverlay == nullptr) return;
    midiLearnButton.setToggleState(open, juce::dontSendNotification);
    midiLearnOverlay->setVisible(open);
    if (open)
    {
        midiLearnOverlay->setBounds(content.getLocalBounds());
        midiLearnOverlay->toFront(false);
        midiLearnButton.toFront(false);
        midiLearnOverlay->refresh();
        information.setText("MIDI LEARN | Click a highlighted control, then move a MIDI CC controller. Right-click to clear.", juce::dontSendNotification);
    }
    else processor.cancelMidiLearn();
    // Refresh even if the pointer is stationary when entering/leaving Learn.
    updateMouseCursor();
}

ExpanseAudioProcessorEditor::ExpanseAudioProcessorEditor(ExpanseAudioProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    // Poll the complete global snapshot before painting a newly opened editor.
    processor.serviceComponentTheme(true);
    const auto storedSettings = loadInterfaceSettings();
    const auto presetsDirectory = ExpanseAudioProcessor::getPresetsDirectory();
    loadFavouritePresets();
    const auto storedPresetFile = processor.getCurrentPresetFile();
    const auto storedPresetFolder = storedPresetFile.getParentDirectory();
    if (storedPresetFile != juce::File()
        && (storedPresetFolder == presetsDirectory
            || storedPresetFolder.isAChildOf(presetsDirectory)))
    {
        currentPresetFile = storedPresetFile;
        selectedPresetFolder = storedPresetFolder;
    }

    const auto decodeSoftwareArtwork = [](const void* data, size_t size)
    {
        const auto decoded = juce::ImageFileFormat::loadFrom(data, size);
        if (!decoded.isValid()) return juce::Image();
        juce::Image software(decoded.getFormat(), decoded.getWidth(), decoded.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics graphics(software);
        graphics.drawImageAt(decoded, 0, 0);
        return software;
    };
    const auto logo = decodeSoftwareArtwork(BinaryData::logo_png, static_cast<size_t>(BinaryData::logo_pngSize));
    if (logo.isValid())
    {
        auto drawable = std::make_unique<juce::DrawableImage>();
        drawable->setImage(logo);
        logoDrawable = std::move(drawable);
    }
    // PNG canvases may include transparent padding. Measure the visible logo once.
    if (const auto* drawableImage = dynamic_cast<const juce::DrawableImage*>(logoDrawable.get()))
    {
        const auto image = drawableImage->getImage();
        if (image.isValid())
        {
            int left = image.getWidth(), right = 0;
            int top = image.getHeight(), bottom = 0;
            for (int y = 0; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                    if (image.getPixelAt(x, y).getAlpha() != 0)
                    {
                        left = juce::jmin(left, x); right = juce::jmax(right, x + 1);
                        top = juce::jmin(top, y); bottom = juce::jmax(bottom, y + 1);
                    }
            if (right > left && bottom > top)
                logoVisibleFraction = { static_cast<float>(left) / static_cast<float>(image.getWidth()),
                    static_cast<float>(top) / static_cast<float>(image.getHeight()),
                    static_cast<float>(right - left) / static_cast<float>(image.getWidth()),
                    static_cast<float>(bottom - top) / static_cast<float>(image.getHeight()) };
        }
    }
#if defined(DCA_HAS_BACKGROUND_PNG) && DCA_HAS_BACKGROUND_PNG
    backgroundImage = decodeSoftwareArtwork(
        BinaryData::background_png, static_cast<size_t>(BinaryData::background_pngSize));
#elif defined(DCA_HAS_BACKGROUND_JPG) && DCA_HAS_BACKGROUND_JPG
    backgroundImage = decodeSoftwareArtwork(
        BinaryData::background_jpg, static_cast<size_t>(BinaryData::background_jpgSize));
#endif
    lookAndFeel.setThemePalette(processor.componentPalette());
    zoomLookAndFeel.setThemePalette(processor.componentPalette());
    lookAndFeel.setPopupBorderColourProvider([this] { return themeAccent(); });
    zoomLookAndFeel.setPopupBorderColourProvider([this] { return themeAccent(); });
    setLookAndFeel(&lookAndFeel);
    addAndMakeVisible(content);
    content.addMouseListener(this, true);
    content.setInterceptsMouseClicks(false, true);

    logoHitArea.setName("Zoom");
    setStripHelp(logoHitArea, "Choose the interface zoom percentage");
    logoHitArea.setInterceptsMouseClicks(true, false);
    logoHitArea.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    content.addAndMakeVisible(logoHitArea);

    versionLabel.setText("v" + juce::String(JucePlugin_VersionString),
                         juce::dontSendNotification);
    versionLabel.setJustificationType(juce::Justification::centred);
    versionLabel.setColour(juce::Label::textColourId, knobIndicatorColour);
    versionLabel.setFont(juce::Font(juce::FontOptions(8.5f,
                                                     juce::Font::bold)));
    content.addAndMakeVisible(versionLabel);

    const auto signedBalanceText = [](double value)
    {
        const double signedValue = expansefx::reverb::signedBalance(static_cast<float>(value));
        return juce::String(signedValue, 1) + "%";
    };
    const auto signedBalanceFromText = [](const juce::String& text)
    { return static_cast<double>(expansefx::reverb::storedBalance(text.getFloatValue())); };
    static_assert(expansefx::reverb::parameters.size() == 26);
    for (std::size_t i = 0; i < expansefx::reverb::parameters.size(); ++i)
    {
        const auto& spec = expansefx::reverb::parameters[i];
        auto* dial = addDial(spec.id, spec.caption, spec.help);
        reverbDials[i] = dial;
        dial->slider.getProperties().set("compactIrValue", true);
        setPairedStripHelp(dial->slider, dial->label, spec.name, spec.help);
        const bool cutControl = i == 8 || i == 9 || i == 11;
        dial->slider.textFromValueFunction = [decimals = spec.decimals, unit = juce::String(spec.unit), cutControl, off = spec.initial](double value)
        {
            if (cutControl && value == static_cast<double>(off)) return juce::String("Off");
            return juce::String(value, decimals) + (unit == "%" ? "" : " ") + unit;
        };
        dial->slider.valueFromTextFunction = [cutControl, off = spec.initial](const juce::String& text)
        {
            return cutControl && text.trim().equalsIgnoreCase("Off") ? static_cast<double>(off) : text.getDoubleValue();
        };
        if (i == 6 || i == 12 || i == 13) dial->slider.getProperties().set("rotaryFillCentre", 100.0);
        if (i == 8) dial->slider.getProperties().set("reverseRotaryFill", true);
        if (i == 7)
        {
            dial->slider.setCentreDetent(50.0);
            dial->slider.getProperties().set("rotaryFillCentre", 50.0);
            dial->slider.textFromValueFunction = signedBalanceText;
            dial->slider.valueFromTextFunction = signedBalanceFromText;
        }
        dial->slider.updateText();
    }
    for (std::size_t i = 0; i < expansefx::reverb::irShapeParameters.size(); ++i)
    {
        const auto& spec = expansefx::reverb::irShapeParameters[i];
        if (i == 5)
        {
            irReverseButton.setName(spec.name);
            setStripHelp(irReverseButton, spec.help);
            irReverseButton.setClickingTogglesState(true);
            irReverseButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
            irReverseButton.getProperties().set("midiLearnId", spec.id);
            irReverseButton.getProperties().set("sequencerLabelStyle", true);
            irReverseButton.getProperties().set("activeColour", juce::Colour(0xffffad42).toString());
            irReverseButton.setColour(juce::ToggleButton::textColourId, knobLabelColour);
            content.addChildComponent(irReverseButton);
            irReverseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                processor.parameters, spec.id, irReverseButton);
            continue;
        }
        if (i == expansefx::reverb::retiredFxModeIndex) continue;
        auto* dial = addDial(spec.id, spec.caption, spec.help);
        irDials[i] = dial;
        if (i != 20) // Header BLEND retains its existing geometry.
        {
            dial->slider.getProperties().set("compactIrValue", true);
            dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 18);
            dial->label.setBorderSize(juce::BorderSize<int>(0));
        }
        if (expansefx::reverb::isLiveIrTargetIndex(i))
        {
            dial->help = juce::String(spec.help) + " Sequencer modulation supported.";
            setPairedStripHelp(dial->slider, dial->label, spec.name, dial->help);
        }
        else
            setPairedStripHelp(dial->slider, dial->label, spec.name, spec.help);
        if (i == 16)
        {
            dial->slider.textFromValueFunction = [](double value)
            { return value >= expansefx::reverb::irBitsOff ? juce::String("OFF") : juce::String(value, 0) + " bit"; };
            dial->slider.valueFromTextFunction = [](const juce::String& text)
            { return text.trim().equalsIgnoreCase("OFF") ? double(expansefx::reverb::irBitsOff) : text.getDoubleValue(); };
            dial->slider.updateText();
            continue;
        }
        dial->slider.textFromValueFunction = [decimals = spec.decimals, unit = juce::String(spec.unit)](double value)
        {
            return juce::String(value, decimals) + (unit == "%" ? "" : " ") + unit;
        };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        if (i == 6) dial->slider.getProperties().set("reverseRotaryFill", true);
        if (i == 3 || i == 8 || i == 9 || i == 19) dial->slider.getProperties().set("rotaryFillCentre", 0.0);
        if (i == 4 || i == 13) dial->slider.getProperties().set("rotaryFillCentre", 100.0);
        if (i == 20 || i == expansefx::reverb::irEarlyLateIndex)
        {
            dial->slider.setCentreDetent(50.0);
            dial->slider.getProperties().set("rotaryFillCentre", 50.0);
            dial->slider.textFromValueFunction = signedBalanceText;
            dial->slider.valueFromTextFunction = signedBalanceFromText;
        }
        dial->slider.updateText();
    }
    // The header BLEND dial uses the same compact geometry as THEME.
    // Show its exact saved percentage in the information strip, not a squeezed text box.
    auto* blendDial = irDials[20];
    blendDial->slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    const auto updateBlendHelp = [blendDial]
    {
        const auto description = blendDial->slider.getTextFromValue(blendDial->slider.getValue())
            + " | " + blendDial->help;
        setPairedStripHelp(blendDial->slider, blendDial->label, "IR Blend", description);
    };
    updateBlendHelp();
    blendDial->slider.onValueChange = [this, blendDial, updateBlendHelp]
    {
        updateBlendHelp();
        information.setText(parameterHelp(blendDial->slider.getName(), getStripHelp(blendDial->slider)),
                            juce::dontSendNotification);
    };
    hybridDial = addDial("hybridBalance", "HYBRID", "Balance algorithmic and convolution wet signals; -100% algorithmic, 0% equal, 100% convolution.");
    hybridDial->slider.setCentreDetent(50.0);
    hybridDial->slider.getProperties().set("compactIrValue", true);
    hybridDial->slider.setColour(juce::Slider::rotarySliderFillColourId, freezeActiveColour);
    hybridDial->slider.getProperties().set("fixedRotaryColour", true);
    hybridDial->slider.getProperties().set("rotaryFillCentre", 50.0);
    hybridDial->slider.textFromValueFunction = signedBalanceText;
    hybridDial->slider.valueFromTextFunction = signedBalanceFromText;
    hybridDial->slider.updateText();
    algorithmicFeedbackDial = addDial("algorithmicFeedback", "FDBK", "Return the Algorithmic wet signal to its own input for extended, evolving tails; 0% is off. Independent of Convolution feedback.");
    convolutionFeedbackDial = addDial("convolutionFeedback", "FDBK", "Return the Convolution wet signal to its own input for extended, evolving tails; 0% is off. Independent of Algorithmic feedback.");
    for (auto* dial : { algorithmicFeedbackDial, convolutionFeedbackDial })
    {
        dial->slider.getProperties().set("compactIrValue", true);
        dial->slider.textFromValueFunction = [](double value) { return juce::String(value, 1) + "%"; };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        dial->slider.updateText();
    }
    freezeTimeDial = addDial(expansefx::reverb::freezeTimeId, "FRZ TIME",
        "Maximum hold duration from capture; INF holds until released. SYNC selects musical lengths up to eight bars (or INF). Shared by all reverb modes.");
    freezeTimeDial->slider.getProperties().set("compactIrValue", true);
    freezeTimeDial->slider.textFromValueFunction = [this](double value)
    {
        if (value <= 0.0) return juce::String("INF");
        if (freezeSyncButton.getToggleState()) return juce::String(expansefx::reverb::freezeNoteFor(static_cast<float>(value)).text);
        return juce::String(value, 1) + " s";
    };
    freezeTimeDial->slider.valueFromTextFunction = [this](const juce::String& text)
    {
        const auto trimmed = text.trim();
        if (trimmed.equalsIgnoreCase("INF")) return 0.0;
        if (freezeSyncButton.getToggleState())
            for (const auto& note : expansefx::reverb::freezeNotes)
                if (trimmed.equalsIgnoreCase(note.text)) return static_cast<double>(note.position);
        return trimmed.getDoubleValue();
    };
    freezeBufferDial = addDial(expansefx::reverb::freezeBufferId, "FRZ BUF",
        "Length of the captured wet loop in milliseconds. Resize the loop during Freeze; SYNC does not affect this control.");
    freezeBufferDial->slider.getProperties().set("compactIrValue", true);
    freezeBufferDial->slider.setTextValueSuffix(" ms");
    freezeSyncButton.setButtonText("SYNC");
    freezeSyncButton.setName("Freeze Sync");
    freezeSyncButton.setClickingTogglesState(true);
    freezeSyncButton.setColour(juce::ToggleButton::textColourId, knobLabelColour);
    freezeSyncButton.getProperties().set("activeColour", tempoSyncLedColour.toString());
    freezeSyncButton.getProperties().set("sequencerLabelStyle", true);
    freezeSyncButton.getProperties().set("smallSequencerLed", true);
    freezeSyncButton.getProperties().set("midiLearnId", expansefx::reverb::freezeSyncId);
    setStripHelp(freezeSyncButton, "Synchronise Freeze hold duration to host tempo and time signature (up to eight bars or INF); the capture buffer remains in milliseconds.");
    freezeSyncButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    content.addChildComponent(freezeSyncButton);
    freezeSyncAttachment = std::make_unique<juce::ParameterAttachment>(
        *processor.parameters.getParameter(expansefx::reverb::freezeSyncId),
        [this](float value)
        {
            freezeSyncButton.setToggleState(value >= 0.5f, juce::dontSendNotification);
            freezeTimeDial->slider.updateText();
        }, nullptr);
    freezeSyncButton.onClick = [this]
    {
        freezeSyncAttachment->setValueAsCompleteGesture(freezeSyncButton.getToggleState() ? 1.0f : 0.0f);
        freezeTimeDial->slider.updateText();
    };
    freezeSyncAttachment->sendInitialUpdate();
    mixDial = addDial(
        "mix", "MIX",
        "Blend dry and processed audio.");
    mixDial->slider.setCentreDetent(50.0);
    mixDial->slider.setDoubleClickReturnValue(true, 50.0);
    mixDial->slider.textFromValueFunction = [](double value)
    {
        const double signedValue = 2.0 * value - 100.0;
        return juce::String(signedValue, 1) + "%";
    };
    mixDial->slider.valueFromTextFunction = [](const juce::String& text)
    { return juce::jlimit(0.0, 100.0, 50.0 + 0.5 * static_cast<double>(text.getFloatValue())); };
    mixDial->slider.updateText();
    outputDial = addDial(
        "output", "OUT",
        "Adjust the final output level. 0 dB is unity gain.");
    outputDial->slider.setCentreDetent(0.0);
    outputDial->slider.setDoubleClickReturnValue(true, 0.0);
    themeDial = addDial(
        "", "THEME",
        "Fade between background artwork and the selected colour gradient.",
        false);
    themeDial->label.setJustificationType(juce::Justification::centred);
    themeDial->slider.setRange(0.0, 100.0, 0.1);
    themeDial->slider.setValue(processor.componentPalette().themeValue,
                               juce::dontSendNotification);
    themeDial->slider.setDoubleClickReturnValue(true, 50.0);
    themeDial->slider.onInitReset = [this]
    {
        themeDial->slider.setValue(50.0, juce::sendNotificationSync);
    };
    themeDial->slider.setTextBoxStyle(
        juce::Slider::NoTextBox, false, 0, 0);
    themeDial->slider.getProperties().set("afterglowTopBarKnob", true);
    themeDial->label.getProperties().set("sharedHeaderCaption", true);
    themeDial->slider.onValueChange = [this]
    {
        auto& theme = processor.componentPalette();
        const bool pendingExternalRefresh = observedThemeRevision != processor.componentThemeRevision();
        const auto value = static_cast<float>(themeDial->slider.getValue());
        if (theme.themeValue != value)
        {
            theme.themeValue = value;
            processor.componentThemeChanged();
        }
        if (pendingExternalRefresh)
        {
            refreshComponentTheme();
            if (componentThemeEditor != nullptr) componentThemeEditor->refresh(true);
        }
        else
            observedThemeRevision = processor.componentThemeRevision();
        information.setText(
            "THEME | Fade between background artwork and the selected colour gradient.",
            juce::dontSendNotification);
        repaint();
        if (sequencerPanel != nullptr) sequencerPanel->repaint();
    };

    componentThemeEditor = std::make_unique<expanseTheme::ComponentThemeEditor>(*this,
        processor.componentPalette(), processor.componentThemeFile(), processor.componentThemeSettings(),
        [this] { processor.componentThemeChanged(); refreshComponentTheme(); },
        [this](const juce::String& message) { information.setText(message, juce::dontSendNotification); },
        [this](bool visible) { componentThemeButton.setToggleState(visible, juce::dontSendNotification); });
    componentThemeButton.setName("Theme Editor");
    setStripHelp(componentThemeButton, "Customise and share the component colour palette");
    componentThemeButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    componentThemeButton.getProperties().set("themeGearIcon", true);
    componentThemeButton.getProperties().set("yellowActive", true);
    componentThemeButton.getProperties().set("activeColour", presetAccentColour.toString());
    componentThemeButton.setClickingTogglesState(false);
    componentThemeButton.onClick = [this] {
        componentThemeEditor->setZoomScale(juce::jmin(static_cast<float>(getWidth()) / designWidth,
            static_cast<float>(getHeight()) / activeDesignHeight()));
        componentThemeEditor->show(!componentThemeEditor->isVisible());
    };
    content.addAndMakeVisible(componentThemeButton);

    browserMixDial = addDial(
        "mix", "MIX",
        "Adjust the main Mix level while the preset browser is open.");
    browserMixDial->parameterId.clear();
    browserMixDial->slider.onSavedStateReset = [this]
    {
        const auto saved = processor.getSavedParameterValue("mix");
        if (! saved.has_value()) return false;
        browserMixDial->slider.setValue(*saved, juce::sendNotificationSync);
        return true;
    };
    browserMixDial->label.parameterIdProvider = {};
    browserMixDial->label.setInterceptsMouseClicks(true, false);
    browserMixDial->slider.setTextBoxStyle(
        juce::Slider::NoTextBox, false, 0, 0);
    browserMixDial->slider.getProperties().set("afterglowTopBarKnob", true);
    browserMixDial->label.getProperties().set("sharedHeaderCaption", true);
    browserMixDial->slider.setCentreDetent(50.0);
    browserMixDial->slider.setDoubleClickReturnValue(true, 50.0);
    browserMixDial->slider.textFromValueFunction = [](double value)
    {
        const double signedValue = 2.0 * value - 100.0;
        return juce::String(signedValue, 1) + "%";
    };
    browserMixDial->slider.valueFromTextFunction = [](const juce::String& text)
    { return juce::jlimit(0.0, 100.0, 50.0 + 0.5 * static_cast<double>(text.getFloatValue())); };
    browserMixDial->slider.updateText();
    browserMixDial->slider.setVisible(false);
    browserMixDial->label.setVisible(false);

    const auto configureCombo = [this](SteppedComboBox& box,
                                        juce::Label& label,
                                        const juce::String& title,
                                        const juce::String& tooltip)
    {
        box.setJustificationType(juce::Justification::centred);
        box.setColour(juce::ComboBox::backgroundColourId,
                      juce::Colour(0xff19151f));
        box.setColour(juce::ComboBox::textColourId, knobValueColour);
        box.setColour(juce::ComboBox::outlineColourId, knobTrackColour);
        box.setColour(juce::ComboBox::arrowColourId, knobIndicatorColour);
        box.setScrollWheelEnabled(true);
        box.getProperties().set("compactClosedCombo", true);
        box.setName(title);
        box.setTooltip(tooltip);
        content.addAndMakeVisible(box);
        label.setText(title.toUpperCase(), juce::dontSendNotification);
        label.setInterceptsMouseClicks(true, false);
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, knobLabelColour);
        label.setFont(juce::Font(juce::FontOptions(
            10.5f, juce::Font::bold)));
        content.addAndMakeVisible(label);
    };

    for (const int index : { 0, 5, 1, 2, 3, 4 })
        wetShapeBox.addItem(expansefx::reverb::shapeNames[static_cast<std::size_t>(index)], index + 1);
    configureCombo(wetShapeBox, wetShapeLabel, "Shape", "Bloom rises into a natural tail; Gated holds then fades; Natural is unchanged; Reverse rises then fades; Swell smoothly rises and falls; Contour adjusts decay curvature and gain.");
    wetShapeLabel.parameterIdProvider = [] { return juce::String(expansefx::reverb::shapeModeId); };
    wetShapeLabel.setMinimumHorizontalScale(1.0f);
    wetShapeBox.getProperties().set("compactClosedCombo", true);
    wetShapeBox.getProperties().set("midiLearnId", expansefx::reverb::shapeModeId);
    wetShapeTimeDial = addDial(expansefx::reverb::shapeTimeId, "SH TIME",
        "Wet envelope duration, including pre-delay. No effect on Natural. Gated counts from the last audible input; other shapes count from onset. Swell uses it for the rise.");
    wetShapeReleaseDial = addDial(expansefx::reverb::shapeReleaseId, "SH REL",
        "Fade-out duration after Shape Time for Gated, Reverse and Swell. No effect on Bloom or Natural.");
    wetShapeCurveDial = addDial(expansefx::reverb::shapeCurveId, "SH CURVE",
        "Decay contour: 0% sharp, 50% natural, 100% soft and sustained. Changes the shared wet envelope outside feedback.");
    wetShapeGainDial = addDial(expansefx::reverb::shapeGainId, "SH GAIN",
        "Adjust the Contour wet level from -12 to 6 dB; 0 dB is unchanged. Large peaks are protected.");
    wetShapeCurveDial->slider.getProperties().set("rotaryFillCentre", 50.0);
    wetShapeGainDial->slider.getProperties().set("rotaryFillCentre", 0.0);
    const auto configureShapeDial = [this](Dial* dial, juce::Label& valueLabel, const char* fullName, bool timeControl = true)
    {
        setPairedStripHelp(dial->slider, dial->label, fullName, dial->help);
        dial->label.headingRightAligned = true;
        dial->label.setMinimumHorizontalScale(1.0f);
        dial->label.setBorderSize(juce::BorderSize<int>(0));
        dial->slider.getProperties().set("compactIrValue", true);
        dial->slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        // Independent sibling components: never paint a rotary in the text column.
        valueLabel.setName(fullName);
        setStripHelp(valueLabel, dial->help);
        valueLabel.setFont(juce::Font(juce::FontOptions(10.5f)));
        valueLabel.setMinimumHorizontalScale(1.0f);
        valueLabel.setJustificationType(juce::Justification::centredRight);
        valueLabel.setBorderSize(juce::BorderSize<int>(0, 0, 0, 2));
        valueLabel.setColour(juce::Label::textColourId, knobValueColour);
        valueLabel.setEditable(true, true, false);
        content.addAndMakeVisible(valueLabel);
        dial->slider.setMouseDragSensitivity(200);
        if (timeControl)
        {
            dial->slider.textFromValueFunction = [](double value)
            {
                return value < 1.0 ? juce::String(juce::roundToInt(value * 1000.0)) + " ms"
                                   : juce::String(value, 3) + " s";
            };
            dial->slider.valueFromTextFunction = [](const juce::String& text)
            {
                return text.trim().endsWithIgnoreCase("ms") ? text.getDoubleValue() * 0.001 : text.getDoubleValue();
            };
        }
        else
        {
            const bool isGain = dial == wetShapeGainDial;
            dial->slider.textFromValueFunction = [isGain](double value)
            { return juce::String(value, 1) + (isGain ? " dB" : "%"); };
            dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
        }
        const auto refreshValue = [dial, &valueLabel]
        {
            if (!valueLabel.isBeingEdited())
                valueLabel.setText(dial->slider.getTextFromValue(dial->slider.getValue()), juce::dontSendNotification);
        };
        const auto previousChange = dial->slider.onValueChange;
        dial->slider.onValueChange = [previousChange, refreshValue]
        {
            if (previousChange) previousChange();
            refreshValue();
        };
        valueLabel.onTextChange = [dial, &valueLabel, refreshValue]
        {
            dial->slider.setValue(dial->slider.getValueFromText(valueLabel.getText()), juce::sendNotificationSync);
            refreshValue();
        };
        refreshValue();
    };
    configureShapeDial(wetShapeTimeDial, wetShapeTimeValue, "Shape Time");
    configureShapeDial(wetShapeReleaseDial, wetShapeReleaseValue, "Shape Release");
    configureShapeDial(wetShapeCurveDial, wetShapeCurveValue, "Shape Curve", false);
    configureShapeDial(wetShapeGainDial, wetShapeGainValue, "Shape Gain", false);
    for (std::size_t i = 0; i < duckDials.size(); ++i)
    {
        const auto& spec = expansefx::reverb::duckParameters[i];
        auto* dial = addDial(spec.id, spec.caption, spec.help);
        duckDials[i] = dial;
        dial->slider.getProperties().set("compactIrValue", true);
        setPairedStripHelp(dial->slider, dial->label, spec.name, spec.help);
        dial->slider.textFromValueFunction = [decimals = spec.decimals, unit = juce::String(spec.unit), amount = i == 0](double value)
        {
            if (amount && value == 0.0) return juce::String("Off");
            return juce::String(value, decimals) + " " + unit;
        };
        dial->slider.valueFromTextFunction = [](const juce::String& text) { return text.getDoubleValue(); };
    }
    duckSourceLabel.setText("SOURCE", juce::dontSendNotification);
    duckSourceLabel.parameterIdProvider = [] { return juce::String(expansefx::reverb::duckSourceId); };
    duckSourceLabel.setInterceptsMouseClicks(true, false);
    dca::compactRadio::configureHeading(duckSourceLabel);
    duckSourceLabel.setName("Ducking Source");
    setStripHelp(duckSourceLabel, "Internal: main input. External: host sidechain input.");
    content.addChildComponent(duckSourceLabel);
    duckInternalButton.setButtonText("INT");
    duckExternalButton.setButtonText("EXT");
    for (auto* button : { &duckInternalButton, &duckExternalButton })
    {
        dca::compactRadio::configure(*button);
        button->setClickingTogglesState(false);
        button->setName("Ducking Source");
        button->getProperties().set("midiLearnId", expansefx::reverb::duckSourceId);
        content.addChildComponent(*button);
    }
    setStripHelp(duckInternalButton, "Internal: trigger wet ducking from the main audio input.");
    setStripHelp(duckExternalButton, "External: trigger wet ducking from the host sidechain input; no signal means no ducking.");
    if (auto* parameter = processor.parameters.getParameter(expansefx::reverb::duckSourceId))
    {
        duckSourceAttachment = std::make_unique<juce::ParameterAttachment>(*parameter, [this](float value)
        {
            duckInternalButton.setToggleState(value < 0.5f, juce::dontSendNotification);
            duckExternalButton.setToggleState(value >= 0.5f, juce::dontSendNotification);
        });
        duckInternalButton.onClick = [this] { duckSourceAttachment->setValueAsCompleteGesture(0.0f); };
        duckExternalButton.onClick = [this] { duckSourceAttachment->setValueAsCompleteGesture(1.0f); };
        duckSourceAttachment->sendInitialUpdate();
    }
    freezeButton.setName("Freeze");
    setStripHelp(freezeButton, "Hold the current stereo reverb tail. FRZ TIME sets hold duration; FRZ BUF sets loop length (FX panel). Momentary: hold and release. Toggle: press to hold or release immediately.");
    freezeButton.getProperties().set("snowflakeIcon", true);
    freezeButton.getProperties().set("yellowActive", true);
    freezeButton.getProperties().set("midiLearnId", expansefx::reverb::freezeId);
    freezeButton.setClickingTogglesState(false);
    freezeButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    content.addAndMakeVisible(freezeButton);
    freezeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.parameters, expansefx::reverb::freezeId, freezeButton);
    freezeModeButton.setName("Freeze Mode");
    setStripHelp(freezeModeButton, "M (unlit): Momentary, hold to freeze and release to resume. T (lit): Toggle, press to freeze or resume immediately.");
    freezeModeButton.getProperties().set("freezeModeLed", true);
    freezeModeButton.getProperties().set("activeColour", juce::Colour(0xff55c96b).toString());
    freezeModeButton.getProperties().set("midiLearnId", expansefx::reverb::freezeModeId);
    freezeModeButton.setClickingTogglesState(true);
    freezeModeButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    content.addAndMakeVisible(freezeModeButton);
    freezeModeAttachment = std::make_unique<juce::ParameterAttachment>(
        *processor.parameters.getParameter(expansefx::reverb::freezeModeId),
        [this](float value)
        {
            const bool toggle = value >= 0.5f;
            freezeModeButton.setToggleState(toggle, juce::dontSendNotification);
            freezeButton.setToggleMode(toggle);
        }, nullptr);
    freezeModeButton.onClick = [this]
    {
        const bool toggle = freezeModeButton.getToggleState();
        if (!toggle) freezeButton.setToggleState(false, juce::sendNotificationSync);
        freezeModeAttachment->setValueAsCompleteGesture(toggle ? 1.0f : 0.0f);
    };
    freezeModeAttachment->sendInitialUpdate();
    duckViewButton.setName("Ducking Controls");
    setStripHelp(duckViewButton, "Show or hide the shared ducking controls and live gain reduction; this does not switch ducking on or off.");
    duckViewButton.getProperties().set("duckIcon", true);
    duckViewButton.getProperties().set("yellowActive", true);
    duckViewButton.setClickingTogglesState(true);
    duckViewButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    duckViewButton.onClick = [this]
    {
        duckView = duckViewButton.getToggleState();
        if (duckView) { designerView = false; fxView = false; }
        updatePresetBrowserVisibility();
    };
    content.addAndMakeVisible(duckViewButton);
    designerViewButton.setName("Reverb Designer");
    setStripHelp(designerViewButton, "Edit feedback geometry and coupling, early reflection shape and width, feedback colour and dispersion.");
    designerViewButton.getProperties().set("designerIcon", true);
    designerViewButton.getProperties().set("yellowActive", true);
    designerViewButton.setClickingTogglesState(true);
    designerViewButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    designerViewButton.onClick = [this]
    {
        designerView = designerViewButton.getToggleState();
        if (designerView) { duckView = false; fxView = false; }
        updatePresetBrowserVisibility();
    };
    content.addChildComponent(designerViewButton);
    for (auto* label : { &duckMeterLabel, &duckMeterValue })
    {
        label->setName("Ducking Gain Reduction");
        setStripHelp(*label, "Current linked stereo wet gain reduction, before MIX and OUT.");
        label->setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        label->setMinimumHorizontalScale(1.0f);
        label->setColour(juce::Label::textColourId, knobLabelColour);
        label->setBorderSize(juce::BorderSize<int>(0));
        content.addChildComponent(*label);
    }
    duckMeterLabel.setJustificationType(juce::Justification::centredLeft);
    duckMeterValue.setJustificationType(juce::Justification::centredRight);
    duckMeterLabel.setText("GAIN REDUCTION", juce::dontSendNotification);
    duckMeterValue.setText("0.0 dB", juce::dontSendNotification);
    wetShapeAttachment = std::make_unique<dca::SortedChoiceAttachment>(*processor.parameters.getParameter(expansefx::reverb::shapeModeId), wetShapeBox);

    for (int i = 0; i < expansefx::reverb::typeCount; ++i)
        reverbTypeBox.addItem(expansefx::reverb::typeNames[static_cast<std::size_t>(i)], i + 1);
    algorithmicEngineButton.setButtonText("ALGORITHMIC");
    convolutionEngineButton.setButtonText("CONVOLUTION");
    for (auto* button : { &algorithmicEngineButton, &convolutionEngineButton })
    {
        dca::compactRadio::configure(*button);
        button->setClickingTogglesState(false);
        button->getProperties().set("midiLearnId", expansefx::reverb::engineParameterId);
        content.addChildComponent(*button);
    }
    algorithmicEngineButton.setName("Algorithmic");
    setStripHelp(algorithmicEngineButton, "Synthesised acoustic reflections and reverberation; edit this branch when Hybrid is linked.");
    convolutionEngineButton.setName("Convolution");
    setStripHelp(convolutionEngineButton, "Reverberation using an imported impulse response; edit this branch when Hybrid is linked.");
    hybridEngineButton.setName("Hybrid");
    hybridEngineButton.setButtonText("HYBRID MODE");
    setStripHelp(hybridEngineButton, "Combine algorithmic and convolution reverberation in parallel, using the Hybrid balance to mix their wet signals.");
    dca::compactRadio::configure(hybridEngineButton);
    hybridEngineButton.setClickingTogglesState(false);
    hybridEngineButton.getProperties().set("solidCompactLed", true);
    hybridEngineButton.getProperties().set("smallCompactLed", true);
    hybridEngineButton.getProperties().set("activeColour", freezeActiveColour.toString());
    hybridEngineButton.getProperties().set("fixedActiveColour", true);
    hybridEngineButton.getProperties().set("midiLearnId", expansefx::reverb::engineParameterId);
    content.addChildComponent(hybridEngineButton);
    configureCombo(reverbTypeBox, reverbTypeLabel, "Type",
        "Acoustic character of the selected reverb engine.");
    for (int i = 0; i < expansefx::reverb::roomSpaceCount; ++i)
        roomSpaceBox.addItem(expansefx::reverb::roomSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(roomSpaceBox, roomSpaceLabel, "Space", "Select the Room geometry and surface character without changing the knobs.");
    roomSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::roomSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::hallSpaceCount; ++i)
        hallSpaceBox.addItem(expansefx::reverb::hallSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(hallSpaceBox, hallSpaceLabel, "Space", "Select the Hall geometry and surface character without changing the knobs.");
    hallSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::hallSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::chamberSpaceCount; ++i)
        chamberSpaceBox.addItem(expansefx::reverb::chamberSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(chamberSpaceBox, chamberSpaceLabel, "Space", "Select the Chamber geometry and surface character without changing the knobs.");
    chamberSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::chamberSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::plateSpaceCount; ++i)
        plateSpaceBox.addItem(expansefx::reverb::plateSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(plateSpaceBox, plateSpaceLabel, "Space", "Select the Plate voicing and resonance character without changing the knobs.");
    plateSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::plateSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::ambienceSpaceCount; ++i)
        ambienceSpaceBox.addItem(expansefx::reverb::ambienceSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(ambienceSpaceBox, ambienceSpaceLabel, "Space", "Select the Ambience reflection spacing and acoustic character without changing the knobs.");
    ambienceSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::ambienceSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::vintageSpaceCount; ++i)
        vintageSpaceBox.addItem(expansefx::reverb::vintageSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(vintageSpaceBox, vintageSpaceLabel, "Space", "Select the Vintage digital-era voicing without changing the knobs.");
    vintageSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::vintageSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::springSpaceCount; ++i)
        springSpaceBox.addItem(expansefx::reverb::springSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(springSpaceBox, springSpaceLabel, "Space", "Select the spring tank configuration without changing the knobs.");
    springSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::springSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::shimmerSpaceCount; ++i)
        shimmerSpaceBox.addItem(expansefx::reverb::shimmerSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(shimmerSpaceBox, shimmerSpaceLabel, "Space", "Select the Shimmer tank voicing without changing the knobs.");
    shimmerSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::shimmerSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::cloudSpaceCount; ++i)
        cloudSpaceBox.addItem(expansefx::reverb::cloudSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(cloudSpaceBox, cloudSpaceLabel, "Space", "Select the Cloud tank voicing without changing the knobs.");
    cloudSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::cloudSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::granularSpaceCount; ++i)
        granularSpaceBox.addItem(expansefx::reverb::granularSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(granularSpaceBox, granularSpaceLabel, "Space", "Select the Granular grain and reflection character without changing the knobs.");
    granularSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::granularSpaceParameterId);
    for (int i = 0; i < expansefx::reverb::resonatorSpaceCount; ++i)
        resonatorSpaceBox.addItem(expansefx::reverb::resonatorSpaceNames[static_cast<std::size_t>(i)], i + 1);
    configureCombo(resonatorSpaceBox, resonatorSpaceLabel, "Space", "Select the Resonator tuning and reflection character without changing the knobs.");
    resonatorSpaceBox.getProperties().set("midiLearnId", expansefx::reverb::resonatorSpaceParameterId);
    if (auto* parameter = processor.parameters.getParameter(expansefx::reverb::engineParameterId))
    {
        engineAttachment = std::make_unique<juce::ParameterAttachment>(*parameter, [this](float value)
        {
            const bool linked = value >= 1.5f;
            if (!linked) hybridAlgorithmicPage = value < 0.5f;
            algorithmicEngineButton.setToggleState(hybridAlgorithmicPage, juce::dontSendNotification);
            convolutionEngineButton.setToggleState(!hybridAlgorithmicPage, juce::dontSendNotification);
            hybridEngineButton.setToggleState(linked, juce::dontSendNotification);
            repaint();
        });
        algorithmicEngineButton.onClick = [this]
        {
            if (processor.getEngineSelection() == 2)
            {
                hybridAlgorithmicPage = true;
                updatePresetBrowserVisibility();
            }
            else engineAttachment->setValueAsCompleteGesture(0.0f);
        };
        convolutionEngineButton.onClick = [this]
        {
            if (processor.getEngineSelection() == 2)
            {
                hybridAlgorithmicPage = false;
                updatePresetBrowserVisibility();
            }
            else engineAttachment->setValueAsCompleteGesture(1.0f);
        };
        hybridEngineButton.onClick = [this]
        {
            const int engine = processor.getEngineSelection();
            if (engine != 2) hybridAlgorithmicPage = engine == 0;
            engineAttachment->setValueAsCompleteGesture(engine == 2 ? (hybridAlgorithmicPage ? 0.0f : 1.0f) : 2.0f);
            updatePresetBrowserVisibility();
        };
        engineAttachment->sendInitialUpdate();
    }
    reverbTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::typeParameterId, reverbTypeBox);
    roomSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::roomSpaceParameterId, roomSpaceBox);
    hallSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::hallSpaceParameterId, hallSpaceBox);
    chamberSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::chamberSpaceParameterId, chamberSpaceBox);
    plateSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::plateSpaceParameterId, plateSpaceBox);
    ambienceSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::ambienceSpaceParameterId, ambienceSpaceBox);
    vintageSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::vintageSpaceParameterId, vintageSpaceBox);
    springSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::springSpaceParameterId, springSpaceBox);
    shimmerSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::shimmerSpaceParameterId, shimmerSpaceBox);
    cloudSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::cloudSpaceParameterId, cloudSpaceBox);
    granularSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::granularSpaceParameterId, granularSpaceBox);
    resonatorSpaceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.parameters, expansefx::reverb::resonatorSpaceParameterId, resonatorSpaceBox);
    loadIrButton.setName("Load WAV A");
    setStripHelp(loadIrButton, "Select a measured impulse response or ordinary WAV audio.");
    loadIrButton.getProperties().set("standardTextButton", true);
    loadIrButton.setClickingTogglesState(false);
    loadIrButton.onClick = [this] { chooseImpulseResponse(false); };
    content.addChildComponent(loadIrButton);
    loadIrBButton.setName("Load WAV B");
    setStripHelp(loadIrBButton, "Select the second impulse response to blend with A.");
    loadIrBButton.getProperties().set("standardTextButton", true);
    loadIrBButton.setClickingTogglesState(false);
    loadIrBButton.onClick = [this] { chooseImpulseResponse(true); };
    content.addChildComponent(loadIrBButton);
    clearIrButton.setName("Clear WAV A");
    setStripHelp(clearIrButton, "Remove the first impulse response without deleting the WAV file.");
    clearIrButton.getProperties().set("standardTextButton", true);
    clearIrButton.setClickingTogglesState(false);
    clearIrButton.onClick = [this] { if (irChooser == nullptr) processor.selectImpulseResponse(juce::File{}, false); };
    content.addChildComponent(clearIrButton);
    clearIrBButton.setName("Clear WAV B");
    setStripHelp(clearIrBButton, "Remove the second impulse response without deleting the WAV file.");
    clearIrBButton.getProperties().set("standardTextButton", true);
    clearIrBButton.setClickingTogglesState(false);
    clearIrBButton.onClick = [this] { if (irChooser == nullptr) processor.selectImpulseResponse(juce::File{}, true); };
    content.addChildComponent(clearIrBButton);
    exportIrButton.setName("Export WAV");
    setStripHelp(exportIrButton, "Export the edited IR as 32-bit float WAV, including a static render of current FX settings.");
    exportIrButton.getProperties().set("saveIcon", true);
    exportIrButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    exportIrButton.setClickingTogglesState(false);
    exportIrButton.setEnabled(false);
    exportIrButton.onClick = [this] { chooseIrExport(); };
    content.addChildComponent(exportIrButton);
    irDecayButton.setButtonText("DECAY");
    irWaveformsButton.setButtonText("WAVEFORMS");
    for (auto* button : { &irDecayButton, &irWaveformsButton })
    {
        dca::compactRadio::configure(*button);
        button->setClickingTogglesState(false);
        button->setName("IR Display");
        content.addChildComponent(*button);
    }
    setStripHelp(irDecayButton, "Show measured edited IR energy decay before live Shape processing.");
    setStripHelp(irWaveformsButton, "Compare the overlaid original and edited IR waveforms.");
    irFxButton.setName("Wet Effects");
    setStripHelp(irFxButton, "Show or hide shared chorus and character controls for all reverb engines; effects remain active when hidden.");
    irFxButton.getProperties().set("standardTextButton", true);
    irFxButton.getProperties().set("yellowActive", true);
    irFxButton.getProperties().set("activeColour", presetAccentColour.toString());
    irFxButton.setClickingTogglesState(true);
    irFxButton.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    irFxButton.onClick = [this]
    {
        fxView = irFxButton.getToggleState();
        if (fxView) { duckView = false; designerView = false; }
        updatePresetBrowserVisibility();
    };
    content.addChildComponent(irFxButton);
    const auto selectIrView = [this](int view)
    {
        irView = view;
        irDecayButton.setToggleState(view == 0, juce::dontSendNotification);
        irWaveformsButton.setToggleState(view == 1, juce::dontSendNotification);
        updatePresetBrowserVisibility();
    };
    irDecayButton.onClick = [selectIrView] { selectIrView(0); };
    irWaveformsButton.onClick = [selectIrView] { selectIrView(1); };
    // Initial visibility is set after the editor has finished construction.
    irDecayButton.setToggleState(true, juce::dontSendNotification);
    for (auto* label : { &irFileLabelA, &irFileLabelB })
    {
        label->setJustificationType(juce::Justification::centredLeft);
        label->setFont(juce::Font(juce::FontOptions(10.5f)));
        label->setColour(juce::Label::textColourId, knobLabelColour);
        label->setText("No WAV loaded", juce::dontSendNotification);
        label->setInterceptsMouseClicks(true, false);
        content.addChildComponent(*label);
    }
    irFileLabelA.setName("WAV A");
    irFileLabelB.setName("WAV B");
    irStatusLabel.setName("IR Status");
    irStatusLabel.setJustificationType(juce::Justification::centred);
    irStatusLabel.setFont(juce::Font(juce::FontOptions(10.5f)));
    irStatusLabel.setColour(juce::Label::textColourId, knobLabelColour);
    content.addChildComponent(irStatusLabel);

    const auto trackLockedMix = [this](Dial& dial)
    {
        const auto existing = dial.slider.onValueChange;
        dial.slider.onValueChange = [this, &dial, existing]
        {
            if (existing != nullptr)
                existing();
            if (mixLockButton.getToggleState() && ! restoringLockedMix)
                lockedMixValue = dial.slider.getValue();
        };
    };
    trackLockedMix(*mixDial);
    trackLockedMix(*browserMixDial);
    mixLockButton.setClickingTogglesState(true);
    mixLockButton.setName("Mix Lock");
    mixLockButton.getProperties().set("mixLockIcon", true);
    mixLockButton.getProperties().set(
        "activeColour", knobIndicatorColour.toString());
    setStripHelp(mixLockButton,
        "Lock the current Mix level so loading presets cannot change it");
    mixLockButton.onClick = [this]
    {
        if (mixLockButton.getToggleState() && mixDial != nullptr)
            lockedMixValue = mixDial->slider.getValue();
        information.setText(
            mixLockButton.getToggleState()
                ? "MIX LOCK: ON | Presets retain the current Mix level."
                : "MIX LOCK: OFF | Presets can load their saved Mix level.",
            juce::dontSendNotification);
    };
    content.addAndMakeVisible(mixLockButton);

    bypassButton.getProperties().set("midiLearnId", "bypass");
    bypassButton.setName("Power");
    setStripHelp(bypassButton, "Switch Expanse processing on or off");
    bypassButton.getProperties().set("ledOnly", true);
    bypassButton.getProperties().set("ledDiameter", 24.0f);
    bypassButton.getProperties().set(
        "activeColour", powerLedColour.toString());
    content.addAndMakeVisible(bypassButton);
    if (auto* parameter = processor.parameters.getParameter("bypass"))
        bypassAttachment = std::make_unique<juce::ParameterAttachment>(
            *parameter,
            [this](float value)
            {
                bypassButton.setToggleState(
                    value < 0.5f, juce::dontSendNotification);
            });
    bypassButton.onClick = [this]
    {
        // The host parameter is Bypass, while the UI presents Power.
        if (auto* parameter = processor.parameters.getParameter("bypass"))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(
                bypassButton.getToggleState() ? 0.0f : 1.0f);
            parameter->endChangeGesture();
        }
    };
    if (bypassAttachment != nullptr)
        bypassAttachment->sendInitialUpdate();

    presetBrowserButton.setName("Preset Browser");
    setStripHelp(presetBrowserButton, "Open or close the preset browser");
    presetBrowserButton.getProperties().set("listIcon", true);
    presetBrowserButton.getProperties().set("yellowActive", true);
    presetBrowserButton.getProperties().set(
        "activeColour", presetAccentColour.toString());
    presetBrowserButton.setClickingTogglesState(true);
    presetBrowserButton.onClick = [this]
    {
        setPresetBrowserOpen(presetBrowserButton.getToggleState());
    };
    content.addAndMakeVisible(presetBrowserButton);

    const auto configurePresetStepButton = [this](
        juce::ToggleButton& button, int direction,
        const juce::String& description)
    {
        button.setName(description);
        setStripHelp(button, description);
        button.getProperties().set("presetArrowDirection", direction);
        button.setClickingTogglesState(false);
        content.addAndMakeVisible(button);
    };
    configurePresetStepButton(previousPresetButton, -1, "Previous preset");
    configurePresetStepButton(nextPresetButton, 1, "Next preset");
    previousPresetButton.onClick = [this] { stepPreset(-1); };
    nextPresetButton.onClick = [this] { stepPreset(1); };

    currentPresetLabel.setJustificationType(juce::Justification::centred);
    currentPresetLabel.setColour(juce::Label::backgroundColourId,
                                 juce::Colour(0xff14181d));
    currentPresetLabel.setColour(juce::Label::outlineColourId,
                                 knobTrackColour);
    currentPresetLabel.setColour(juce::Label::textColourId,
                                 knobValueColour);
    currentPresetLabel.setFont(juce::Font(
        juce::FontOptions(10.0f, juce::Font::bold)));
    currentPresetLabel.setMinimumHorizontalScale(0.68f);
    currentPresetLabel.setInterceptsMouseClicks(true, false);
    currentPresetLabel.setName("Current Preset");
    currentPresetLabel.onStep = [this](int direction) { stepPreset(direction); };
    currentPresetLabel.onShowMenu = [this] { showPresetQuickMenu(); };
    content.addAndMakeVisible(currentPresetLabel);

    const auto configureBrowserHeading = [this](
        juce::Label& label, const juce::String& text)
    {
        label.setText(text, juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centredLeft);
        label.setColour(juce::Label::textColourId, knobLabelColour);
        label.setFont(juce::Font(juce::FontOptions(
            9.5f, juce::Font::bold)));
        content.addChildComponent(label);
    };
    configureBrowserHeading(presetFolderLabel, "FOLDERS");
    configureBrowserHeading(presetListLabel, "PRESETS");
    presetFolderTree.setRootItemVisible(false);
    presetFolderTree.setDefaultOpenness(false);
    presetFolderTree.setIndentSize(14);
    presetFolderTree.setColour(juce::TreeView::backgroundColourId,
                               juce::Colour(0xff11151a));
    presetFolderTree.setColour(juce::TreeView::linesColourId,
                               knobTrackColour);
    presetFolderTree.setColour(
        juce::TreeView::selectedItemBackgroundColourId,
        juce::Colours::transparentBlack);
    content.addChildComponent(presetFolderTree);
    presetList.setRowHeight(22);
    presetList.setColour(juce::ListBox::backgroundColourId,
                         juce::Colour(0xff11151a));
    presetList.setColour(juce::ListBox::outlineColourId, knobTrackColour);
    presetList.setOutlineThickness(1);
    presetList.onHorizontalStep = [this](int direction)
    {
        return handlePresetCursorKey(direction);
    };
    content.addChildComponent(presetList);

    const auto configureBrowserActionButton = [this](
        juce::ToggleButton& button, const juce::String& name,
        const juce::Identifier& icon)
    {
        button.setName(name);
        setStripHelp(button, name);
        button.getProperties().set(icon, true);
        button.getProperties().set(
            "activeColour", presetAccentColour.toString());
        button.setClickingTogglesState(false);
        content.addChildComponent(button);
    };
    configureBrowserActionButton(
        presetSaveButton, "Save preset", juce::Identifier("saveIcon"));
    configureBrowserActionButton(
        presetSaveAsButton, "Save preset as", juce::Identifier("saveAsIcon"));
    configureBrowserActionButton(
        presetOpenFolderButton, "Open current preset folder",
        juce::Identifier("folderIcon"));
    presetSaveButton.onClick = [this] { saveCurrentPreset(); };
    presetSaveAsButton.onClick = [this] { showPresetSaveAs(); };
    presetOpenFolderButton.onClick = [this]
    {
        const auto root = ExpanseAudioProcessor::getPresetsDirectory();
        auto folder = selectedPresetFolder;
        if (! folder.isDirectory()
            || (folder != root && ! folder.isAChildOf(root)))
            folder = root;
        if (! folder.startAsProcess())
            information.setText(
                "PRESET FOLDER | The current folder could not be opened.",
                juce::dontSendNotification);
    };

    midiLearnButton.setName("MIDI LEARN");
    setStripHelp(midiLearnButton, "Click a highlighted control, then move a MIDI CC controller; right-click to clear its assignment.");
    midiLearnButton.setClickingTogglesState(true);
    midiLearnButton.getProperties().set("midiLearnIcon", true);
    midiLearnButton.getProperties().set("yellowActive", true);
    midiLearnButton.onClick = [this] { setMidiLearnOpen(midiLearnButton.getToggleState()); };
    content.addAndMakeVisible(midiLearnButton);

    randomButton.setClickingTogglesState(false);
    randomButton.setName("Randomise");
    randomButton.getProperties().set("randomIcon", true);
    randomButton.getProperties().set(
        "activeColour", knobIndicatorColour.toString());
    setStripHelp(randomButton,
        "Randomise the current reverb edit page. MIX, OUT and the sequencer stay unchanged.");
    randomButton.onClick = [this] { randomiseEffectParameters(); };
    content.addAndMakeVisible(randomButton);

    information.setText(
        juce::String(JucePlugin_Name).toUpperCase() + " "
            + JucePlugin_VersionString + " | Algorithmic and convolution reverb.",
        juce::dontSendNotification);
    information.setColour(juce::Label::textColourId,
                          juce::Colours::lightgrey);
    information.setJustificationType(juce::Justification::centredLeft);
    information.setFont(juce::FontOptions(11.5f));
    information.setMinimumHorizontalScale(1.0f);
    content.addAndMakeVisible(information);

    int lowerPanelState = processor.getEditorLowerPanelState();
    if (lowerPanelState < 0)
        lowerPanelState = storedSettings.sequencerOpen ? 1 : 0;
    sequencerOpen = (lowerPanelState & 1) != 0;
    envelopeViewSelected = (lowerPanelState & 2) != 0;
    selectedSequencerBank = lowerPanelState >> 2;
    processor.setEditorLowerPanelState(lowerPanelState);
    for (int bank = 0; bank < expansefx::sequencer::bankCount; ++bank)
    {
        auto& panel = sequencerPanels[static_cast<size_t>(bank)];
        panel = std::make_unique<SequencerPanel>(
            processor, lookAndFeel,
            [this](juce::Graphics& g, juce::Rectangle<float> area)
            {
                paintPanelSurround(g, area, static_cast<float>(collapsedDesignHeight));
            },
            [this](const juce::String& helpText)
            {
                information.setText(helpText, juce::dontSendNotification);
            },
            [this] { return colourBarColour(); }, bank);
        content.addChildComponent(*panel);
        panel->setAnimate(storedSettings.sequencerAnimate);
        panel->setEnvView(envelopeViewSelected);
        panel->onEnvViewChanged=[this](bool enabled)
        {
            envelopeViewSelected = enabled;
            for(auto& other:sequencerPanels) if(other) other->setEnvView(enabled);
            storeLowerPanelState();
            updateSequencerTargetHighlights();
        };

        panel->onBankSelected = [this](int choice)
        {
            if (sequencerPanel == sequencerPanels[static_cast<size_t>(choice)].get()) return;
            if (sequencerPanel != nullptr) sequencerPanel->setVisible(false);
            selectedSequencerBank = choice;
            sequencerPanel = sequencerPanels[static_cast<size_t>(choice)].get();
            storeLowerPanelState();
            sequencerPanel->setVisible(sequencerOpen);
            sequencerPanel->timerTick();
            updateSequencerTargetHighlights();
            updateAnimatedParameterDisplays();
        };
        panel->onAnimateChanged = [this]
        {
            if (sequencerPanel == nullptr) return;
            for (auto& other : sequencerPanels) if (other != nullptr) other->setAnimate(sequencerPanel->getAnimate());
            updateAnimatedParameterDisplays();
            saveInterfaceSettings();
        };
    }
    sequencerPanel = sequencerPanels[static_cast<size_t>(selectedSequencerBank)].get();
    sequencerPanel->setVisible(sequencerOpen);

    sequencerButton.setClickingTogglesState(true);
    sequencerButton.setName("Sequencer");
    sequencerButton.setToggleState(sequencerOpen,
                                   juce::dontSendNotification);
    sequencerButton.getProperties().set("standardTextButton", true);
    sequencerButton.getProperties().set("yellowActive", true);
    sequencerButton.getProperties().set(
        "activeColour", controlAccentColour.toString());
    setStripHelp(sequencerButton, "Show or hide the sequencer");
    sequencerButton.onClick = [this]
    {
        setSequencerOpen(sequencerButton.getToggleState());
    };
    content.addAndMakeVisible(sequencerButton);
    sequencerButton.getProperties().set("hasSequencerPower", true);
    sequencerPowerButton.setName("Sequencer Master On");
    sequencerPowerButton.setTooltip("Enable or disable all three modulation sequencers");
    sequencerPowerButton.setClickingTogglesState(true);
    sequencerPowerButton.getProperties().set("midiLearnId", "sequencerMasterEnabled");
    sequencerPowerButton.getProperties().set("statusLedOnly", true);
    sequencerPowerButton.getProperties().set("activeColour", powerLedColour.toString());
    sequencerButton.addAndMakeVisible(sequencerPowerButton);
    sequencerPowerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.parameters, "sequencerMasterEnabled", sequencerPowerButton);

    midiLearnOverlay = std::make_unique<MidiLearnOverlay>(*this);
    content.addChildComponent(*midiLearnOverlay);
    midiLearnOverlay->setVisible(false);

    updateSequencerTargetHighlights();
    updatePresetNavigationDisplay();
    updatePresetBrowserVisibility();
    refreshComponentTheme();
    setResizable(true, true);
    updateZoomLimits();
    const float scale = static_cast<float>(processor.getInstanceZoom()) * 0.01f;
    setSize(juce::roundToInt(static_cast<float>(designWidth) * scale),
            juce::roundToInt(static_cast<float>(activeDesignHeight()) * scale));
    zoomReady = true;
    observedEditorWidth = getWidth();
    observedThemeValue = themeDial->slider.getValue();
    saveInterfaceSettings();
    startTimerHz(30);
}

ExpanseAudioProcessorEditor::~ExpanseAudioProcessorEditor()
{
    closingEditor = true;
    processor.setImpulsePreviewVisible(false);
    freezeButton.releaseMomentary();
    stopTimer();
    componentThemeEditor.reset();
    juce::PopupMenu::dismissAllActiveMenus();
    irChooser.reset();
    presetFileChooser.reset();
    if (presetOverwriteWindow != nullptr)
    {
        presetOverwriteWindow->exitModalState(0);
        presetOverwriteWindow->setLookAndFeel(nullptr);
        presetOverwriteWindow.reset();
    }
    if (presetDeleteWindow != nullptr)
    {
        presetDeleteWindow->exitModalState(0);
        presetDeleteWindow->setLookAndFeel(nullptr);
        presetDeleteWindow.reset();
    }
    processor.cancelMidiLearn();
    midiLearnOverlay.reset();
    processor.flushComponentTheme();
    saveInterfaceSettings();
    if (presetFolderNameWindow != nullptr)
    {
        presetFolderNameWindow->exitModalState(0);
        presetFolderNameWindow->setLookAndFeel(nullptr);
        presetFolderNameWindow.reset();
    }
    content.removeMouseListener(this);
    presetFolderTree.setRootItem(nullptr);
    presetFolderRoot.reset();
    sequencerPanel = nullptr;
    for (auto& panel : sequencerPanels) panel.reset();
    logoDrawable.reset();
    backgroundImage = juce::Image();
    setLookAndFeel(nullptr);
}

bool ExpanseAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::leftKey)
        return handlePresetCursorKey(-1);
    if (key.getKeyCode() == juce::KeyPress::rightKey)
        return handlePresetCursorKey(1);
    return juce::AudioProcessorEditor::keyPressed(key);
}

void ExpanseAudioProcessorEditor::mouseDown(const juce::MouseEvent& event)
{
    if (event.eventComponent == &logoHitArea && event.mods.isLeftButtonDown())
    {
        showZoomMenu();
        return;
    }
    if (! presetBrowserOpen || ! event.mods.isPopupMenu())
        return;
    for (auto* component = event.eventComponent; component != nullptr;
         component = component->getParentComponent())
    {
        if (component != &presetList)
            continue;
        const auto relative = event.getEventRelativeTo(&presetList);
        const int row = presetList.getRowContainingPosition(
            juce::roundToInt(relative.position.x),
            juce::roundToInt(relative.position.y));
        if (row < 0)
            showPresetContextMenu({}, event.getScreenPosition());
        return;
    }
}

void ExpanseAudioProcessorEditor::mouseWheelMove(const juce::MouseEvent& event,
                                                     const juce::MouseWheelDetails& wheel)
{
    // The blank graph is painted by the editor; child controls retain their own wheel handling.
    if ((event.eventComponent != this && event.eventComponent != &content)
        || presetBrowserOpen || duckView || designerView || fxView)
        return;
    const bool hybrid = processor.getEngineSelection() == 2;
    const bool convolutionPage = processor.isConvolutionSelected() && !(hybrid && hybridAlgorithmicPage);
    if (convolutionPage && irView != 0) return;
    const auto position = event.getEventRelativeTo(&content).position;
    if (!juce::Rectangle<float>(21.0f, 89.0f, 235.0f, 116.0f).contains(position)) return;
    if (!std::isfinite(wheel.deltaY) || wheel.deltaY == 0.0f) return;
    const float next = juce::jlimit(15.0f, 60.0f, decayGraphRangeDb - 30.0f * wheel.deltaY);
    if (next != decayGraphRangeDb) { decayGraphRangeDb = next; repaint(); }
}

void ExpanseAudioProcessorEditor::mouseDrag(const juce::MouseEvent& event)
{
    // The existing editor listener observes child controls. Start the same
    // target-list drag as a parameter heading, without changing a normal click.
    if (!event.mods.isLeftButtonDown() || event.getDistanceFromDragStart() < 4
        || !sequencerOpen || isDragAndDropActive()
        || (midiLearnOverlay != nullptr && midiLearnOverlay->isVisible()))
        return;

    const auto* source = event.eventComponent;
    juce::String parameterId;
    if (source == &freezeButton) parameterId = expansefx::reverb::freezeId;
    else if (source == &bypassButton) parameterId = "bypass";
    else if (source == &duckInternalButton || source == &duckExternalButton)
        parameterId = expansefx::reverb::duckSourceId;
    else if (source != nullptr) parameterId=source->getProperties().getWithDefault("envDragId",juce::var()).toString();
    if (expansefx::sequencer::targetChoiceForParameter(parameterId) <= 0)
        return;

    if (source == &freezeButton) freezeButton.cancelPressForTargetDrag();
    startDragging(juce::var(juce::String(sequencerTargetDragPrefix) + parameterId),
                  event.eventComponent);
}

void ExpanseAudioProcessorEditor::mouseEnter(const juce::MouseEvent& event)
{
    // The sequencer uses the same resolver within its own scope.
    if (sequencerPanel != nullptr)
        for (auto* component = event.eventComponent; component != nullptr;
             component = component->getParentComponent())
            if (component == sequencerPanel)
                return;

    const auto help = resolvedStripHelp(event.eventComponent, content);
    if (help.isNotEmpty())
        information.setText(help, juce::dontSendNotification);
}

ExpanseAudioProcessorEditor::Dial* ExpanseAudioProcessorEditor::addDial(
    const char* id, const char* caption, const char* description,
    bool attachToParameter)
{
    auto dial = std::make_unique<Dial>();
    dial->help = description;
    dial->parameterId = attachToParameter ? juce::String(id)
                                          : juce::String();
    dial->targetChoice = expansefx::sequencer::targetChoiceForParameter(dial->parameterId);
    dial->slider.setSliderStyle(
        juce::Slider::RotaryHorizontalVerticalDrag);
    dial->slider.setTextBoxStyle(
        juce::Slider::TextBoxBelow, false, 72, 18);
    dial->slider.setMouseDragSensitivity(80);
    dial->slider.setColour(
        juce::Slider::rotarySliderFillColourId, knobIndicatorColour);
    dial->slider.setColour(
        juce::Slider::textBoxTextColourId, knobValueColour);
    dial->slider.setColour(juce::Slider::textBoxBackgroundColourId,
                           juce::Colours::transparentBlack);
    dial->slider.setColour(juce::Slider::textBoxOutlineColourId,
                           juce::Colours::transparentBlack);
    dial->label.setText(caption, juce::dontSendNotification);
    auto* pointer = dial.get();
    dial->label.parameterIdProvider = [pointer]
    {
        return pointer->parameterId;
    };
    setPairedStripHelp(dial->slider, dial->label, caption, description);
    if (attachToParameter) dial->slider.getProperties().set("midiLearnId", id);
    dial->label.setJustificationType(juce::Justification::centredTop);
    dial->label.setInterceptsMouseClicks(true, false);
    dial->label.setColour(juce::Label::textColourId, knobLabelColour);
    dial->label.setFont(juce::Font(juce::FontOptions(
        10.5f, juce::Font::bold)));
    content.addAndMakeVisible(dial->slider);
    content.addAndMakeVisible(dial->label);
    if (attachToParameter)
        dial->attachment = std::make_unique<SliderAttachment>(
            processor.parameters, id, dial->slider);
    if (attachToParameter)
    {
        if (auto* parameter = processor.parameters.getParameter(id)) dial->slider.configureSmoothTravel(*parameter);
        dial->slider.configureBipolarDetent();
        if (auto* parameter = processor.parameters.getParameter(id))
        {
            const double initValue = parameter->convertFrom0to1(parameter->getDefaultValue());
            pointer->slider.onInitReset = [pointer, initValue]
            {
                pointer->slider.setValue(initValue, juce::sendNotificationSync);
            };
        }
        pointer->slider.onSavedStateReset = [this, pointer]
        {
            return restoreDialFromSavedState(*pointer);
        };
    }
    pointer->slider.onValueChange = [this, pointer]
    {
        information.setText(
            parameterHelp(pointer->slider.getName(), pointer->help),
            juce::dontSendNotification);
    };
    dials.push_back(std::move(dial));
    return pointer;
}

bool ExpanseAudioProcessorEditor::restoreDialFromSavedState(Dial& dial)
{
    if (dial.parameterId.isEmpty())
        return false;
    const auto saved = processor.getSavedParameterValue(dial.parameterId);
    if (! saved.has_value())
        return false;
    dial.slider.setValue(*saved, juce::sendNotificationSync);
    information.setText(
        "RESTORED: " + dial.slider.getName().toUpperCase() + " = "
            + dial.slider.getTextFromValue(dial.slider.getValue())
            + "\nReturned to the value stored in the current saved state.",
        juce::dontSendNotification);
    return true;
}

void ExpanseAudioProcessorEditor::refreshComponentTheme()
{
    const auto& palette = processor.componentPalette();
    observedThemeRevision = processor.componentThemeRevision();
    if (themeDial != nullptr)
        themeDial->slider.setValue(palette.themeValue, juce::dontSendNotification);
    lookAndFeel.setThemePalette(palette);
    zoomLookAndFeel.setThemePalette(palette);
    for (auto& panel : sequencerPanels) if (panel != nullptr) panel->refreshComponentTheme(palette);
    const auto apply = [&](const auto& self, juce::Component& component) -> void
    {
        const auto update = [&](int id)
        {
            if (!component.isColourSpecified(id)) return;
            const juce::Identifier key("themeFactory_" + juce::String(id));
            auto& themeProperties = component.getProperties();
            if (!themeProperties.contains(key)) themeProperties.set(key, component.findColour(id).toString());
            const auto base = juce::Colour::fromString(themeProperties[key].toString());
            component.setColour(id,expanseTheme::mapColour(palette,base));
        };
        if (auto* label = dynamic_cast<ParameterDragLabel*>(&component)) label->refreshThemeColour();
        else if (dynamic_cast<juce::Label*>(&component) != nullptr)
        {
            update(juce::Label::textColourId); update(juce::Label::backgroundColourId); update(juce::Label::outlineColourId);
        }
        if (dynamic_cast<juce::Slider*>(&component) != nullptr)
        {
            update(juce::Slider::textBoxTextColourId); update(juce::Slider::textBoxBackgroundColourId); update(juce::Slider::textBoxOutlineColourId);
        }
        else if (dynamic_cast<juce::ComboBox*>(&component) != nullptr)
        {
            update(juce::ComboBox::backgroundColourId); update(juce::ComboBox::textColourId);
            update(juce::ComboBox::outlineColourId); update(juce::ComboBox::arrowColourId);
        }
        else
        {
            if (dynamic_cast<juce::ToggleButton*>(&component) != nullptr) update(juce::ToggleButton::textColourId);
            if (dynamic_cast<juce::ListBox*>(&component) != nullptr)
            { update(juce::ListBox::backgroundColourId); update(juce::ListBox::outlineColourId); }
            else if (dynamic_cast<juce::TreeView*>(&component) != nullptr)
            { update(juce::TreeView::backgroundColourId); update(juce::TreeView::linesColourId); }
            else
                for (int i=0;i<component.getNumChildComponents();++i) self(self,*component.getChildComponent(i));
        }
        component.repaint();
    };
    apply(apply,content);
    repaint();
}

juce::Colour ExpanseAudioProcessorEditor::themeAccent() const
{
    return expanseTheme::colour(processor.componentPalette(), expanseTheme::effectAccent);
}

juce::Colour ExpanseAudioProcessorEditor::colourBarColour() const
{
    // The bar and target depth dials use the exact rightmost gradient top.
    return expanseTheme::colour(processor.componentPalette(), expanseTheme::effectTop);
}

void ExpanseAudioProcessorEditor::paintPanelSurround(
    juce::Graphics& g, juce::Rectangle<float> area, float globalY) const
{
    const float theme = themeDial != nullptr
        ? static_cast<float>(themeDial->slider.getValue()) : 50.0f;
    expanseTheme::paintSurround(g, area, globalY, designWidth, expandedDesignHeight,
                               backgroundImage, theme, processor.componentPalette());
}

void ExpanseAudioProcessorEditor::updateContextSensitiveHelp()
{
    repaint();
}
void ExpanseAudioProcessorEditor::setPresetBrowserOpen(bool shouldOpen)
{
    presetBrowserOpen = shouldOpen;
    presetBrowserButton.setToggleState(shouldOpen,
                                       juce::dontSendNotification);
    if (shouldOpen)
    {
        const auto root = ExpanseAudioProcessor::getPresetsDirectory();
        root.createDirectory();
        if (! selectedPresetFolder.isDirectory()
            || (selectedPresetFolder != root
                && ! selectedPresetFolder.isAChildOf(root)))
            selectedPresetFolder = root;
        rebuildPresetFolderTree();
        information.setText(
            "PRESET BROWSER | Choose a folder, then click a preset to load it.\nSAVE confirms before overwriting; SAVE AS creates a new preset or copy.",
            juce::dontSendNotification);
    }
    updatePresetBrowserVisibility();
}

void ExpanseAudioProcessorEditor::chooseImpulseResponse(bool slotB)
{
    if (closingEditor || irChooser != nullptr) return;
    auto folder = ExpanseAudioProcessor::getImpulseDirectory();
    if (folder.createDirectory().failed()) folder = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    irChooser = std::make_unique<juce::FileChooser>("Load impulse response", folder, "*.wav;*.wave;*.rf64;*.bw64");
    juce::Component::SafePointer<ExpanseAudioProcessorEditor> safe(this);
    irChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe, slotB](const juce::FileChooser& chooser)
        {
            const auto file = chooser.getResult();
            juce::MessageManager::callAsync([safe, file, slotB]() mutable
            {
                if (safe == nullptr || safe->closingEditor) return;
                safe->irChooser.reset();
                if (file != juce::File{}) safe->processor.selectImpulseResponse(file, slotB);
            });
        });
}

void ExpanseAudioProcessorEditor::chooseIrExport()
{
    if (closingEditor || irChooser != nullptr || !processor.getImpulseStatus().canExport) return;
    auto folder = ExpanseAudioProcessor::getImpulseDirectory();
    if (folder.createDirectory().failed()) folder = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    irChooser = std::make_unique<juce::FileChooser>("Export edited impulse response (new WAV)", folder.getNonexistentChildFile("Expanse IR", ".wav", false), "*.wav");
    juce::Component::SafePointer<ExpanseAudioProcessorEditor> safe(this);
    if (componentThemeEditor != nullptr) componentThemeEditor->setExternalDialogActive(true);
    irChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& chooser)
        {
            const auto chosen = chooser.getResult();
            juce::MessageManager::callAsync([safe, chosen]() mutable
            {
                if (safe == nullptr || safe->closingEditor) return;
                safe->irChooser.reset();
                if (chosen == juce::File{}) return;
                const auto result = safe->processor.exportImpulseResponse(chosen.withFileExtension("wav"));
                safe->information.setText(result.wasOk() ? "IR EXPORT | Preparing WAV..." : "IR EXPORT | " + result.getErrorMessage(), juce::dontSendNotification);
            });
        });
}

void ExpanseAudioProcessorEditor::updateShapeControls()
{
    using namespace expansefx::reverb;
    const auto mode = processor.getWetShapeSettings().mode;
    const bool contour = mode == ShapeMode::contour;
    const auto update = [this](Dial* dial, juce::Label& value, bool show, bool enabled)
    {
        for (auto* component : std::array<juce::Component*, 3>{ &dial->slider, &dial->label, &value })
        {
            component->setVisible(!presetBrowserOpen && show);
            component->setEnabled(enabled);
            component->setAlpha(enabled ? 1.0f : 0.48f);
        }
    };
    update(wetShapeTimeDial, wetShapeTimeValue, !contour, usesShapeTime(mode));
    update(wetShapeReleaseDial, wetShapeReleaseValue, !contour, usesShapeRelease(mode));
    update(wetShapeCurveDial, wetShapeCurveValue, contour, contour);
    update(wetShapeGainDial, wetShapeGainValue, contour, contour);
}

void ExpanseAudioProcessorEditor::updatePresetBrowserVisibility()
{
    const int engine = processor.getEngineSelection();
    if (engine != 2) hybridAlgorithmicPage = engine == 0;
    lastEngineSelection = engine;
    const bool convolutionSelected = engine != 0;
    const bool algorithmicPage = engine == 0 || (engine == 2 && hybridAlgorithmicPage);
    const bool irPage = convolutionSelected && !algorithmicPage;
    const auto type = processor.getReverbType();
    const bool designerAvailable = algorithmicPage && type == expansefx::reverb::Type::designer;
    // The graph, ducking controls and Designer controls share the left panel.
    // Leave Designer view when its algorithmic branch is no longer selected.
    if (!designerAvailable) designerView = false;
    irFxButton.setToggleState(fxView, juce::dontSendNotification);
    duckViewButton.setToggleState(duckView, juce::dontSendNotification);
    designerViewButton.setToggleState(designerView, juce::dontSendNotification);
    algorithmicEngineButton.setToggleState(algorithmicPage, juce::dontSendNotification);
    convolutionEngineButton.setToggleState(irPage, juce::dontSendNotification);
    hybridEngineButton.setToggleState(engine == 2, juce::dontSendNotification);
    // Linked radio clicks are editor-only, not separate MIDI/automation targets.
    for (auto* button : { &algorithmicEngineButton, &convolutionEngineButton })
    {
        if (engine == 2) button->getProperties().remove("midiLearnId");
        else button->getProperties().set("midiLearnId", expansefx::reverb::engineParameterId);
    }
    for (const auto& dial : dials)
    {
        // Preserve contextual header controls, but swap THEME for MIX
        // while browsing presets. BLEND remains an IR header control.
        const bool visible = dial.get() == themeDial
            ? !presetBrowserOpen
            : (dial.get() == browserMixDial
                ? presetBrowserOpen
                : (dial.get() == irDials[20] || !presetBrowserOpen));
        const auto algorithmicPosition = std::find(reverbDials.begin(), reverbDials.end(), dial.get());
        const bool algorithmicDial = algorithmicPosition != reverbDials.end();
        const auto dialIndex = static_cast<std::size_t>(algorithmicPosition - reverbDials.begin());
        const bool shimmerDial = algorithmicDial && dialIndex >= 14 && dialIndex < 16;
        const bool granularDial = algorithmicDial && dialIndex >= 16 && dialIndex < 18;
        const bool springDial = algorithmicDial && dialIndex >= 18 && dialIndex < 20;
        const bool designerDial = algorithmicDial && dialIndex >= 20 && dialIndex < 26;
        const bool contextualVisible = (!shimmerDial || (type != expansefx::reverb::Type::granular && type != expansefx::reverb::Type::spring))
            && (!granularDial || type == expansefx::reverb::Type::granular)
            && (!springDial || type == expansefx::reverb::Type::spring)
            && (!designerDial || (designerAvailable && designerView));
        const auto irPosition = std::find(irDials.begin(), irDials.end(), dial.get());
        const bool irDial = irPosition != irDials.end();
        const bool fxDial = dial.get() == freezeTimeDial || dial.get() == freezeBufferDial
            || (irDial && expansefx::reverb::isLiveIrTargetIndex(
                static_cast<std::size_t>(irPosition - irDials.begin())));
        const bool duckDial = std::find(duckDials.begin(), duckDials.end(), dial.get()) != duckDials.end();
        const bool show = visible && (!duckDial || duckView) && (!algorithmicDial || algorithmicPage)
            && (!irDial || fxDial || irPage) && (!fxDial || (fxView && !duckView && !designerView)) && contextualVisible
            && (dial.get() != algorithmicFeedbackDial || algorithmicPage)
            && (dial.get() != convolutionFeedbackDial || irPage);
        dial->slider.setVisible(show);
        dial->label.setVisible(show);
        if (dial.get() == hybridDial)
        {
            const bool enabled = engine == 2;
            dial->slider.setEnabled(enabled);
            dial->label.setEnabled(enabled);
            dial->slider.setAlpha(enabled ? 1.0f : 0.48f);
            dial->label.setAlpha(enabled ? 1.0f : 0.48f);
        }
        if (shimmerDial)
        {
            const bool enabled = processor.getReverbType() == expansefx::reverb::Type::shimmer;
            dial->slider.setEnabled(enabled);
            dial->label.setEnabled(enabled);
            // Keep the full grid visible, including the value and drag heading.
            dial->slider.setAlpha(enabled ? 1.0f : 0.48f);
            dial->label.setAlpha(enabled ? 1.0f : 0.48f);
        }
    }

    updateShapeControls();
    algorithmicEngineButton.setVisible(true);
    convolutionEngineButton.setVisible(true);
    hybridEngineButton.setVisible(true);
    reverbTypeBox.setVisible(algorithmicPage);
    reverbTypeLabel.setVisible(algorithmicPage);
    lastRoomType = processor.getReverbType() == expansefx::reverb::Type::room;
    roomSpaceBox.setVisible(algorithmicPage && lastRoomType);
    roomSpaceLabel.setVisible(algorithmicPage && lastRoomType);
    lastHallType = processor.getReverbType() == expansefx::reverb::Type::hall;
    hallSpaceBox.setVisible(algorithmicPage && lastHallType);
    hallSpaceLabel.setVisible(algorithmicPage && lastHallType);
    lastChamberType = processor.getReverbType() == expansefx::reverb::Type::chamber;
    chamberSpaceBox.setVisible(algorithmicPage && lastChamberType);
    chamberSpaceLabel.setVisible(algorithmicPage && lastChamberType);
    lastPlateType = processor.getReverbType() == expansefx::reverb::Type::plate;
    plateSpaceBox.setVisible(algorithmicPage && lastPlateType);
    plateSpaceLabel.setVisible(algorithmicPage && lastPlateType);
    lastAmbienceType = processor.getReverbType() == expansefx::reverb::Type::ambience;
    lastVintageType = processor.getReverbType() == expansefx::reverb::Type::vintage;
    lastSpringType = processor.getReverbType() == expansefx::reverb::Type::spring;
    lastShimmerType = processor.getReverbType() == expansefx::reverb::Type::shimmer;
    lastCloudType = processor.getReverbType() == expansefx::reverb::Type::cloud;
    lastGranularType = processor.getReverbType() == expansefx::reverb::Type::granular;
    lastResonatorType = processor.getReverbType() == expansefx::reverb::Type::resonator;
    lastDesignerType = processor.getReverbType() == expansefx::reverb::Type::designer;
    ambienceSpaceBox.setVisible(algorithmicPage && lastAmbienceType);
    vintageSpaceBox.setVisible(algorithmicPage && lastVintageType);
    springSpaceBox.setVisible(algorithmicPage && lastSpringType);
    shimmerSpaceBox.setVisible(algorithmicPage && lastShimmerType);
    cloudSpaceBox.setVisible(algorithmicPage && lastCloudType);
    granularSpaceBox.setVisible(algorithmicPage && lastGranularType);
    resonatorSpaceBox.setVisible(algorithmicPage && lastResonatorType);
    ambienceSpaceLabel.setVisible(algorithmicPage && lastAmbienceType);
    vintageSpaceLabel.setVisible(algorithmicPage && lastVintageType);
    springSpaceLabel.setVisible(algorithmicPage && lastSpringType);
    shimmerSpaceLabel.setVisible(algorithmicPage && lastShimmerType);
    cloudSpaceLabel.setVisible(algorithmicPage && lastCloudType);
    granularSpaceLabel.setVisible(algorithmicPage && lastGranularType);
    resonatorSpaceLabel.setVisible(algorithmicPage && lastResonatorType);
    loadIrButton.setVisible(irPage);
    loadIrBButton.setVisible(irPage);
    clearIrButton.setVisible(irPage);
    clearIrBButton.setVisible(irPage);
    exportIrButton.setVisible(irPage);
    irDecayButton.setVisible(!presetBrowserOpen && irPage && !duckView && !fxView);
    irWaveformsButton.setVisible(!presetBrowserOpen && irPage && !duckView && !fxView);
    irFxButton.setVisible(!presetBrowserOpen);
    freezeSyncButton.setVisible(!presetBrowserOpen && fxView && !duckView && !designerView);
    freezeButton.setVisible(true);
    freezeModeButton.setVisible(true);
    duckViewButton.setVisible(!presetBrowserOpen);
    designerViewButton.setVisible(!presetBrowserOpen && designerAvailable);
    duckMeterLabel.setVisible(!presetBrowserOpen && duckView);
    duckMeterValue.setVisible(!presetBrowserOpen && duckView);
    for (auto* component : std::array<juce::Component*, 3>{ &duckSourceLabel, &duckInternalButton, &duckExternalButton })
        component->setVisible(!presetBrowserOpen && duckView);
    for (auto* component : std::array<juce::Component*, 2>{ &wetShapeBox, &wetShapeLabel })
        component->setVisible(!presetBrowserOpen);
    irReverseButton.setVisible(!presetBrowserOpen && irPage);
    irFileLabelA.setVisible(irPage);
    irFileLabelB.setVisible(irPage);
    irStatusLabel.setVisible(!presetBrowserOpen && convolutionSelected && !algorithmicPage);
    information.setVisible(! presetBrowserOpen);
    if (presetBrowserOpen) setMidiLearnOpen(false);
    midiLearnButton.setVisible(!presetBrowserOpen);
    randomButton.setVisible(!presetBrowserOpen);
    mixLockButton.setVisible(! presetBrowserOpen);
    presetFolderLabel.setVisible(presetBrowserOpen);
    presetListLabel.setVisible(presetBrowserOpen);
    presetFolderTree.setVisible(presetBrowserOpen);
    presetList.setVisible(presetBrowserOpen);
    presetSaveButton.setVisible(presetBrowserOpen);
    presetSaveAsButton.setVisible(presetBrowserOpen);
    presetOpenFolderButton.setVisible(presetBrowserOpen);
    resized();
    repaint();
}

void ExpanseAudioProcessorEditor::updateZoomLimits()
{
    const auto height = activeDesignHeight();
    if (auto* zoomConstrainer = getConstrainer())
        zoomConstrainer->setFixedAspectRatio(
            static_cast<double>(designWidth) / static_cast<double>(height));
    setResizeLimits(juce::roundToInt(designWidth * 0.75f),
                    juce::roundToInt(height * 0.75f),
                    designWidth * 3, height * 3);
}

void ExpanseAudioProcessorEditor::setZoomPercent(int percent)
{
    processor.setInstanceZoom(percent);
    const auto scale = juce::jlimit(75, 300, percent) * 0.01f;
    setSize(juce::roundToInt(designWidth * scale),
            juce::roundToInt(activeDesignHeight() * scale));
    saveInterfaceSettings();
}

void ExpanseAudioProcessorEditor::showZoomMenu()
{
    if (zoomMenuOpen) { juce::PopupMenu::dismissAllActiveMenus(); return; }
    zoomMenuOpen = true;
    juce::PopupMenu menu;
    menu.setLookAndFeel(&zoomLookAndFeel);
    const int current = juce::jlimit(
        75, 300, juce::roundToInt(
            100.0f * static_cast<float>(getWidth())
                / static_cast<float>(designWidth)));
    const auto zoomHeading = "GUI Zoom: " + juce::String(current) + "%";
    menu.addSectionHeader(zoomHeading);
    for (int percent = 75; percent <= 300; percent += 25)
        menu.addItem(percent, juce::String(percent) + "%", true,
                     percent == current);
    menu.addSeparator();
    menu.addItem(301, "Set as Default");

    const juce::Component::SafePointer<ExpanseAudioProcessorEditor> safeThis(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetComponent(&logoHitArea)
            .withTargetScreenArea(logoHitArea.getScreenBounds())
            .withPreferredPopupDirection(
                juce::PopupMenu::Options::PopupDirection::downwards)
            .withMinimumWidth(75)
            .withMaximumNumColumns(1)
            .withStandardItemHeight(19),
        [safeThis](int result)
        {
            if (safeThis == nullptr || safeThis->closingEditor) return;
            safeThis->zoomMenuOpen = false;
            if (result == 301) safeThis->processor.saveDefaultZoom();
            else if (result >= 75 && result <= 300) safeThis->setZoomPercent(result);
        });
}

void ExpanseAudioProcessorEditor::storeLowerPanelState()
{
    const auto state = (selectedSequencerBank << 2) | (envelopeViewSelected ? 2 : 0)
        | (sequencerOpen ? 1 : 0);
    if (processor.getEditorLowerPanelState() != state)
    {
        processor.setEditorLowerPanelState(state);
        processor.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
    }
}

void ExpanseAudioProcessorEditor::restoreLowerPanelView()
{
    const auto state = processor.getEditorLowerPanelState();
    if (state < 0) return;
    const int bank = state >> 2;
    const bool env = (state & 2) != 0;
    if (env == envelopeViewSelected && bank == selectedSequencerBank
        && sequencerOpen == ((state & 1) != 0)) return;
    if (sequencerPanel != nullptr) sequencerPanel->setVisible(false);
    envelopeViewSelected = env;
    selectedSequencerBank = bank;
    for (auto& panel : sequencerPanels) if (panel) panel->setEnvView(env);
    sequencerPanel = sequencerPanels[static_cast<size_t>(bank)].get();
    setSequencerOpen((state & 1) != 0);
    if (sequencerPanel != nullptr) sequencerPanel->setVisible(sequencerOpen);
    updateSequencerTargetHighlights();
}

void ExpanseAudioProcessorEditor::setSequencerOpen(bool shouldOpen)
{
    if (sequencerOpen == shouldOpen)
        return;

    const float scale = juce::jlimit(
        0.75f, 3.0f,
        static_cast<float>(getWidth()) / static_cast<float>(designWidth));
    sequencerOpen = shouldOpen;
    storeLowerPanelState();
    sequencerButton.setToggleState(shouldOpen, juce::dontSendNotification);
    if (sequencerPanel != nullptr)
        sequencerPanel->setVisible(shouldOpen);
    updateZoomLimits();
    setSize(juce::roundToInt(static_cast<float>(designWidth) * scale),
            juce::roundToInt(static_cast<float>(activeDesignHeight()) * scale));
    saveInterfaceSettings();
    resized();
    repaint();
}

void ExpanseAudioProcessorEditor::updateSequencerTargetHighlights()
{
    if (sequencerPanel == nullptr)
        return;

    const auto highlights = processor.getTargetHighlights();
    for (const auto& dial : dials)
    {
        const auto choice = dial->label.parameterIdProvider != nullptr ? expansefx::sequencer::targetChoiceForParameter(dial->label.parameterIdProvider()) : 0;
        const int bank = highlights.sequencerOwners[static_cast<size_t>(choice)].bank;
        const bool envAssigned = highlights.envelopeOwners[static_cast<size_t>(expansefx::sequencer::canonicalTargetChoice(choice))];
        dial->label.setTargetAppearance(bank >= 0 || envAssigned, bank>=0?processor.sequencerColour(bank):processor.envelopeColour());
    }
    for (auto* heading : { &wetShapeLabel, &duckSourceLabel })
    {
        const auto id = heading->parameterIdProvider();
        const int choice = expansefx::sequencer::targetChoiceForParameter(id);
        const int bank = processor.assignedSequencerBank(choice);
        const bool env = processor.isEnvelopeTargetAssigned(choice);
        heading->setTargetAppearance(bank >= 0 || env, bank >= 0 ? processor.sequencerColour(bank) : processor.envelopeColour());
    }
    sequencerPanel->updateTargetHighlights();
}

void ExpanseAudioProcessorEditor::updateAnimatedParameterDisplays()
{
    const bool animate = sequencerPanel != nullptr
                      && sequencerPanel->getAnimate();
    for (const auto& dial : dials)
    {
        const auto parameterId = dial->label.parameterIdProvider != nullptr
            ? dial->label.parameterIdProvider() : juce::String();
        const auto value = animate && parameterId.isNotEmpty()
            ? processor.getSequencerAnimatedNormalised(parameterId)
            : std::nullopt;
        auto& sliderProperties = dial->slider.getProperties();
        if (value.has_value())
        {
            const float displayPosition = dial->slider.animationPosition(processor.parameters.getParameter(parameterId), *value);
            const bool changed = ! sliderProperties.contains("animatedNormalised")
                || std::abs(static_cast<float>(
                       sliderProperties["animatedNormalised"]) - displayPosition)
                       > 0.000001f;
            if (changed)
            {
                sliderProperties.set("animatedNormalised", displayPosition);
                dial->slider.repaint();
            }
        }
        else if (sliderProperties.contains("animatedNormalised"))
        {
            sliderProperties.remove("animatedNormalised");
            dial->slider.repaint();
        }
    }

    const auto liveValue = [this, animate](const juce::String& id) -> std::optional<float>
    {
        return animate ? processor.getSequencerAnimatedNormalised(id) : std::nullopt;
    };
    const auto paintOnly = [](juce::Component& component, const juce::Identifier& key,
                             const juce::var& value)
    {
        auto& animationProperties = component.getProperties();
        if (value.isVoid())
        {
            if (!animationProperties.contains(key)) return;
            animationProperties.remove(key);
        }
        else
        {
            if (animationProperties.contains(key) && animationProperties[key] == value) return;
            animationProperties.set(key, value);
        }
        component.repaint();
    };
    const auto showToggle = [&paintOnly](juce::ToggleButton& button,
                                       std::optional<float> value, bool inverted = false)
    {
        paintOnly(button, "animatedToggleState", value.has_value()
            ? juce::var((*value >= 0.5f) != inverted) : juce::var());
    };
    // The top-bar power LED has the inverse meaning of the Bypass parameter.
    showToggle(bypassButton, liveValue("bypass"), true);
    showToggle(freezeButton, liveValue(expansefx::reverb::freezeId));
    const auto source = liveValue(expansefx::reverb::duckSourceId);
    showToggle(duckInternalButton, source, true);
    showToggle(duckExternalButton, source);

    juce::var shapeText;
    if (const auto shape = liveValue(expansefx::reverb::shapeModeId))
        if (auto* parameter = processor.parameters.getParameter(expansefx::reverb::shapeModeId))
            shapeText = parameter->getText(*shape, 64);
    paintOnly(wetShapeBox, "animatedChoiceText", shapeText);
}

void ExpanseAudioProcessorEditor::randomiseEffectParameters()
{
    juce::Random random;
    const int engine = processor.getEngineSelection();
    const bool irPage = engine == 1 || (engine == 2 && !hybridAlgorithmicPage);
    if (irPage)
    {
        // One manual edit, not a modulation source. The existing IR worker
        // coalesces settled parameter changes before preparing a new kernel.
        for (const auto& edit : expansefx::reverb::irRandomRanges)
        {
            const auto& spec = expansefx::reverb::irShapeParameters[edit.index];
            auto* parameter = processor.parameters.getParameter(spec.id);
            const float value = edit.minimum + random.nextFloat() * (edit.maximum - edit.minimum);
            setParameterActualValue(parameter, edit.index == 16 ? std::round(value) : value);
        }
        information.setText("RANDOMISE | IR controls randomised; WAVs, BLEND, REVERSE and shared controls unchanged.",
                            juce::dontSendNotification);
        return;
    }
    // Conservative preview settings. Do not touch MIX, OUT or the sequencer.
    const std::array<std::pair<float, float>, 8> limits {{
        { 0.4f, 6.0f }, { 20.0f, 85.0f }, { 0.0f, 80.0f },
        { 40.0f, 95.0f }, { 40.0f, 95.0f }, { 20.0f, 80.0f },
        { 70.0f, 130.0f }, { 35.0f, 85.0f }
    }};
    for (std::size_t i = 0; i < limits.size(); ++i)
    {
        const auto& range = limits[i];
        setParameterActualValue(processor.parameters.getParameter(expansefx::reverb::parameters[i].id),
            range.first + random.nextFloat() * (range.second - range.first));
    }
    information.setText("RANDOMISE | Reverb control settings randomised; MIX, OUT and sequencer unchanged.",
                        juce::dontSendNotification);
}

void ExpanseAudioProcessorEditor::loadFavouritePresets()
{
    favouritePresetPaths.clear();
    const auto file = ExpanseAudioProcessor::getSettingsDirectory()
        .getChildFile("Favourites.ini");
    if (! file.existsAsFile())
        return;

    juce::StringArray lines;
    lines.addLines(file.loadFileAsString());
    bool inFavourites = false;
    for (auto line : lines)
    {
        line = line.trim();
        if (line.startsWithChar('['))
        {
            inFavourites = line.equalsIgnoreCase("[Favourites]");
            continue;
        }
        if (! inFavourites || ! line.startsWithIgnoreCase("Preset="))
            continue;

        auto relativePath = line.substring(7).trim()
            .replaceCharacter('\\', '/');
        if (relativePath.isNotEmpty()
            && ! favouritePresetPaths.contains(relativePath, true))
            favouritePresetPaths.add(relativePath);
    }
}

void ExpanseAudioProcessorEditor::saveFavouritePresets() const
{
    const auto settingsDirectory =
        ExpanseAudioProcessor::getSettingsDirectory();
    settingsDirectory.createDirectory();
    juce::String contents("[Favourites]\r\n");
    for (const auto& relativePath : favouritePresetPaths)
        contents += "Preset=" + relativePath + "\r\n";
    settingsDirectory.getChildFile("Favourites.ini")
        .replaceWithText(contents, false, false, "\r\n");
}

bool ExpanseAudioProcessorEditor::isPresetFavourite(
    const juce::File& file) const
{
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    if (! file.existsAsFile()
        || (file.getParentDirectory() != root
            && ! file.isAChildOf(root)))
        return false;

    const auto relativePath = file.getRelativePathFrom(root)
        .replaceCharacter('\\', '/');
    return favouritePresetPaths.contains(relativePath, true);
}

juce::Array<juce::File>
ExpanseAudioProcessorEditor::favouritePresetFiles() const
{
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    juce::Array<juce::File> files;
    for (const auto& relativePath : favouritePresetPaths)
    {
        const auto file = root.getChildFile(relativePath);
        if (file.existsAsFile() && file.hasFileExtension(presetFileExtension)
            && (file.getParentDirectory() == root || file.isAChildOf(root)))
            files.addIfNotAlreadyThere(file);
    }
    std::sort(files.begin(), files.end(),
              [](const juce::File& first, const juce::File& second)
              {
                  const int nameOrder = first.getFileNameWithoutExtension()
                      .compareNatural(second.getFileNameWithoutExtension(),
                                      true);
                  return nameOrder != 0
                      ? nameOrder < 0
                      : first.getFullPathName().compareNatural(
                            second.getFullPathName(), true) < 0;
              });
    return files;
}

juce::Array<juce::File>
ExpanseAudioProcessorEditor::navigationPresetFiles() const
{
    if (favouritesViewSelected)
        return favouritePresetFiles();

    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    auto folder = currentPresetFile.existsAsFile()
        ? currentPresetFile.getParentDirectory()
        : selectedPresetFolder;
    if (! folder.isDirectory()
        || (folder != root && ! folder.isAChildOf(root)))
        folder = root;
    return presetFilesInFolder(folder);
}

void ExpanseAudioProcessorEditor::togglePresetFavourite(
    const juce::File& file)
{
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    if (! file.existsAsFile()
        || (file.getParentDirectory() != root && ! file.isAChildOf(root)))
        return;

    const auto relativePath = file.getRelativePathFrom(root)
        .replaceCharacter('\\', '/');
    const int existing = favouritePresetPaths.indexOf(relativePath, true);
    if (existing >= 0)
        favouritePresetPaths.remove(existing);
    else
        favouritePresetPaths.add(relativePath);
    saveFavouritePresets();
    refreshPresetList();
}

void ExpanseAudioProcessorEditor::copyPreset(const juce::File& file)
{
    if (! file.existsAsFile() || ! file.hasFileExtension(presetFileExtension))
        return;
    copiedPresetFile = file;
    information.setText(
        "PRESET COPIED: " + file.getFileNameWithoutExtension()
            + "\nRight-click a real preset folder and choose Paste preset here, or right-click the preset list and choose Paste.",
        juce::dontSendNotification);
}

void ExpanseAudioProcessorEditor::pastePresetIntoFolder(
    const juce::File& folder)
{
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    if (! copiedPresetFile.existsAsFile() || ! folder.isDirectory()
        || (folder != root && ! folder.isAChildOf(root)))
        return;

    const auto baseName = copiedPresetFile.getFileNameWithoutExtension();
    auto destination = folder.getChildFile(
        baseName + presetFileExtension);
    if (destination.exists())
    {
        destination = folder.getChildFile(
            baseName + " Copy" + presetFileExtension);
        int copyNumber = 2;
        while (destination.exists())
            destination = folder.getChildFile(
                baseName + " Copy " + juce::String(copyNumber++)
                    + presetFileExtension);
    }

    if (! copiedPresetFile.copyFileTo(destination))
    {
        information.setText(
            "PRESET PASTE FAILED | The preset file could not be copied.",
            juce::dontSendNotification);
        return;
    }

    selectedPresetFolder = folder;
    favouritesViewSelected = false;
    rebuildPresetFolderTree();
    information.setText(
        "PRESET PASTED: " + destination.getFileNameWithoutExtension()
            + "\nThe copy is independent of the original and can be edited or saved normally.",
        juce::dontSendNotification);
}

void ExpanseAudioProcessorEditor::showPresetContextMenu(
    const juce::File& file, juce::Point<int> position)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&lookAndFeel);
    if (file.existsAsFile())
        menu.addItem(1, "Copy");
    menu.addItem(2, "Paste",
                 copiedPresetFile.existsAsFile()
                    && ! favouritesViewSelected
                    && selectedPresetFolder.isDirectory());
    if (file.existsAsFile() && file.hasFileExtension(presetFileExtension))
    {
        menu.addSeparator();
        menu.addItem(3, "Delete");
    }
    const auto safeThis = juce::Component::SafePointer<
        ExpanseAudioProcessorEditor>(this);
    const auto destinationFolder = selectedPresetFolder;
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetScreenArea({ position.x, position.y, 1, 1 })
            .withMinimumWidth(150),
        [safeThis, file, destinationFolder](int result)
        {
            if (auto* editor = safeThis.getComponent())
            {
                if (result == 1)
                    editor->copyPreset(file);
                else if (result == 2)
                    editor->pastePresetIntoFolder(destinationFolder);
                else if (result == 3)
                    editor->confirmDeletePreset(file);
            }
        });
}

void ExpanseAudioProcessorEditor::confirmDeletePreset(const juce::File& file)
{
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    if (closingEditor || presetDeleteWindow != nullptr
        || presetOverwriteWindow != nullptr
        || ! file.existsAsFile() || ! file.hasFileExtension(presetFileExtension)
        || ! file.isAChildOf(root))
        return;

    presetDeleteWindow = std::make_unique<juce::AlertWindow>(
        "Delete Preset?",
        "Are you sure you want to delete the preset '" + file.getFileNameWithoutExtension()
            + "'?\n\nThe preset will be moved to the system Recycle Bin or Trash.",
        juce::AlertWindow::WarningIcon, this);
    presetDeleteWindow->setLookAndFeel(&lookAndFeel);
    presetDeleteWindow->addButton("Cancel", 0,
        juce::KeyPress(juce::KeyPress::escapeKey, 0, 0));
    presetDeleteWindow->addButton("Delete", 1);

    const auto safeThis = juce::Component::SafePointer<
        ExpanseAudioProcessorEditor>(this);
    presetDeleteWindow->enterModalState(
        true,
        juce::ModalCallbackFunction::create(
            [safeThis, file](int result)
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || editor->closingEditor
                    || editor->presetDeleteWindow == nullptr)
                    return;

                editor->presetDeleteWindow->setLookAndFeel(nullptr);
                editor->presetDeleteWindow.reset();
                if (result != 1)
                    return;

                const auto rootDirectory = ExpanseAudioProcessor::getPresetsDirectory();
                if (! file.existsAsFile() || ! file.hasFileExtension(presetFileExtension)
                    || ! file.isAChildOf(rootDirectory) || ! file.moveToTrash())
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Preset Deletion Failed",
                        "The preset could not be moved to the system Recycle Bin or Trash.",
                        "OK", editor);
                    return;
                }

                const auto relativePath = file.getRelativePathFrom(rootDirectory)
                    .replaceCharacter('\\', '/');
                const int favouriteIndex = editor->favouritePresetPaths.indexOf(relativePath, true);
                if (favouriteIndex >= 0)
                {
                    editor->favouritePresetPaths.remove(favouriteIndex);
                    editor->saveFavouritePresets();
                }
                if (editor->copiedPresetFile == file)
                    editor->copiedPresetFile = juce::File();
                if (editor->processor.getCurrentPresetFile() == file)
                    editor->processor.parameters.state.removeProperty("currentPresetPath", nullptr);
                if (editor->currentPresetFile == file)
                    editor->currentPresetFile = juce::File();

                editor->refreshPresetList();
                editor->information.setText(
                    "PRESET DELETED: " + file.getFileNameWithoutExtension()
                        + "\nThe preset has been moved to the system Recycle Bin or Trash.",
                    juce::dontSendNotification);
            }),
        false);
}

void ExpanseAudioProcessorEditor::showCreatePresetFolderDialog(
    const juce::File& parentFolder)
{
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    if (! parentFolder.isDirectory()
        || (parentFolder != root && ! parentFolder.isAChildOf(root)))
        return;

    presetFolderNameWindow = std::make_unique<juce::AlertWindow>(
        "New Preset Folder",
        "Enter a name for the new folder inside "
            + (parentFolder == root ? juce::String("Presets")
                                    : parentFolder.getFileName()) + ".",
        juce::AlertWindow::NoIcon);
    presetFolderNameWindow->setLookAndFeel(&lookAndFeel);
    presetFolderNameWindow->addTextEditor(
        "folderName", {}, "Folder name:");
    presetFolderNameWindow->addButton(
        "Create", 1,
        juce::KeyPress(juce::KeyPress::returnKey, 0, 0));
    presetFolderNameWindow->addButton(
        "Cancel", 0,
        juce::KeyPress(juce::KeyPress::escapeKey, 0, 0));

    const auto safeThis = juce::Component::SafePointer<
        ExpanseAudioProcessorEditor>(this);
    presetFolderNameWindow->enterModalState(
        true,
        juce::ModalCallbackFunction::create(
            [safeThis, parentFolder](int result)
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || editor->presetFolderNameWindow == nullptr)
                    return;

                const auto name = editor->presetFolderNameWindow
                    ->getTextEditorContents("folderName").trim();
                editor->presetFolderNameWindow->setLookAndFeel(nullptr);
                editor->presetFolderNameWindow.reset();
                if (result != 1)
                    return;

                if (name.isEmpty() || name == "." || name == ".."
                    || name.containsAnyOf("\\/:*?\"<>|")
                    || name.endsWithChar('.') || name.endsWithChar(' '))
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Invalid Folder Name",
                        "Please use a normal folder name without \\ / : * ? \" < > | or a trailing dot.",
                        "OK", editor);
                    return;
                }

                const auto folder = parentFolder.getChildFile(name);
                if (folder.exists())
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Folder Already Exists",
                        "A file or folder with that name already exists.",
                        "OK", editor);
                    return;
                }

                const auto createResult = folder.createDirectory();
                if (createResult.failed())
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Folder Creation Failed",
                        createResult.getErrorMessage(), "OK", editor);
                    return;
                }

                editor->selectedPresetFolder = folder;
                editor->favouritesViewSelected = false;
                editor->rebuildPresetFolderTree();
            }),
        false);
}

void ExpanseAudioProcessorEditor::confirmDeletePresetFolder(
    const juce::File& folder)
{
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    if (! folder.isDirectory() || folder == root
        || ! folder.isAChildOf(root))
        return;

    const bool hasContents = folder.getNumberOfChildFiles(
        juce::File::findFilesAndDirectories) > 0;
    const auto message = hasContents
        ? "Delete the folder '" + folder.getFileName()
            + "' and everything inside it?\n\nThis moves the folder, presets and subfolders to the system Recycle Bin or Trash."
        : "Delete the empty folder '" + folder.getFileName()
            + "'?\n\nThis moves it to the system Recycle Bin or Trash.";
    const auto safeThis = juce::Component::SafePointer<
        ExpanseAudioProcessorEditor>(this);
    juce::AlertWindow::showOkCancelBox(
        juce::AlertWindow::WarningIcon,
        "Delete Preset Folder", message,
        "Delete", "Cancel", this,
        juce::ModalCallbackFunction::create(
            [safeThis, folder](int result)
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || result != 1)
                    return;

                const bool containedCurrentPreset =
                    editor->currentPresetFile.existsAsFile()
                    && editor->currentPresetFile.isAChildOf(folder);
                const bool containedCopiedPreset =
                    editor->copiedPresetFile.existsAsFile()
                    && editor->copiedPresetFile.isAChildOf(folder);
                if (! folder.moveToTrash())
                {
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::AlertWindow::WarningIcon,
                        "Folder Deletion Failed",
                        "The preset folder could not be moved to the system Recycle Bin or Trash.",
                        "OK", editor);
                    return;
                }

                const auto rootDirectory =
                    ExpanseAudioProcessor::getPresetsDirectory();
                bool favouritesChanged = false;
                for (int index = editor->favouritePresetPaths.size();
                     --index >= 0;)
                {
                    const auto favouriteFile = rootDirectory.getChildFile(
                        editor->favouritePresetPaths[index]);
                    if (favouriteFile.isAChildOf(folder))
                    {
                        editor->favouritePresetPaths.remove(index);
                        favouritesChanged = true;
                    }
                }
                if (favouritesChanged)
                    editor->saveFavouritePresets();
                if (containedCopiedPreset)
                    editor->copiedPresetFile = juce::File();
                if (containedCurrentPreset)
                {
                    editor->currentPresetFile = juce::File();
                    editor->processor.parameters.state.removeProperty(
                        "currentPresetPath", nullptr);
                }

                editor->selectedPresetFolder = rootDirectory;
                editor->favouritesViewSelected = false;
                editor->rebuildPresetFolderTree();
                editor->updatePresetNavigationDisplay();
            }));
}

void ExpanseAudioProcessorEditor::showPresetFolderContextMenu(
    const juce::File& folder, bool favourites, juce::Point<int> position)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&lookAndFeel);
    menu.addItem(1, "New folder...");
    menu.addItem(2, "Delete folder...",
                 ! favourites
                    && folder != ExpanseAudioProcessor::getPresetsDirectory()
                    && folder.isDirectory());
    menu.addSeparator();
    menu.addItem(3, "Paste preset here",
                 ! favourites && copiedPresetFile.existsAsFile()
                    && folder.isDirectory());
    const auto safeThis = juce::Component::SafePointer<
        ExpanseAudioProcessorEditor>(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetScreenArea({ position.x, position.y, 1, 1 })
            .withMinimumWidth(150),
        [safeThis, folder, favourites](int result)
        {
            if (auto* editor = safeThis.getComponent())
            {
                if (result == 1)
                    editor->showCreatePresetFolderDialog(
                        favourites
                            ? ExpanseAudioProcessor::getPresetsDirectory()
                            : folder);
                else if (result == 2)
                    editor->confirmDeletePresetFolder(folder);
                else if (result == 3)
                    editor->pastePresetIntoFolder(folder);
            }
        });
}

void ExpanseAudioProcessorEditor::rebuildPresetFolderTree()
{
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    root.createDirectory();
    presetFolderTree.setRootItem(nullptr);
    presetFolderRoot.reset();
    presetFolderRoot = std::make_unique<FolderTreeItem>(
        root,
        [this](const juce::File& folder, bool favourites)
        {
            if (favourites)
                selectFavouritePresets();
            else
                selectPresetFolder(folder);
        },
        [this](const juce::File& folder, bool favourites,
               juce::Point<int> position)
        {
            showPresetFolderContextMenu(folder, favourites, position);
        });
    presetFolderTree.setRootItem(presetFolderRoot.get());
    presetFolderRoot->setOpen(true);

    auto target = selectedPresetFolder;
    if (! target.isDirectory()
        || (target != root && ! target.isAChildOf(root)))
        target = root;

    if (auto* item = presetFolderRoot->findItemForDirectory(
            target, favouritesViewSelected))
    {
        for (auto* parent = item->getParentItem(); parent != nullptr;
             parent = parent->getParentItem())
            parent->setOpen(true);
        item->setSelected(true, true, juce::sendNotification);
        presetFolderTree.scrollToKeepItemVisible(item);
    }
    else
    {
        selectedPresetFolder = root;
        presetFolderRoot->setSelected(true, true, juce::sendNotification);
    }
}

void ExpanseAudioProcessorEditor::selectPresetFolder(
    const juce::File& folder)
{
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    if (! folder.isDirectory()
        || (folder != root && ! folder.isAChildOf(root)))
        return;

    favouritesViewSelected = false;
    selectedPresetFolder = folder;
    refreshPresetList();
}

void ExpanseAudioProcessorEditor::selectFavouritePresets()
{
    favouritesViewSelected = true;
    refreshPresetList();
}

void ExpanseAudioProcessorEditor::refreshPresetList()
{
    visiblePresetFiles = favouritesViewSelected
        ? favouritePresetFiles()
        : presetFilesInFolder(selectedPresetFolder);

    presetList.updateContent();
    presetList.deselectAllRows();
    if ((favouritesViewSelected && isPresetFavourite(currentPresetFile))
        || (! favouritesViewSelected
            && currentPresetFile.getParentDirectory() == selectedPresetFolder))
        for (int index = 0; index < visiblePresetFiles.size(); ++index)
            if (visiblePresetFiles[index] == currentPresetFile)
            {
                selectedPresetBrowserColumn = index % 2;
                presetList.selectRow(index / 2);
                break;
            }
    presetList.repaint();
    updatePresetNavigationDisplay();
}

void ExpanseAudioProcessorEditor::updatePresetNavigationDisplay()
{
    const auto files = navigationPresetFiles();
    const bool hasPresets = ! files.isEmpty();
    previousPresetButton.setEnabled(hasPresets);
    nextPresetButton.setEnabled(hasPresets);

    if (currentPresetFile != juce::File())
    {
        currentPresetLabel.setText(
            currentPresetFile.getFileNameWithoutExtension(),
            juce::dontSendNotification);
        setStripHelp(currentPresetLabel, currentPresetFile.getFullPathName());
    }
    else
    {
        currentPresetLabel.setText("NO PRESET", juce::dontSendNotification);
        setStripHelp(currentPresetLabel, {});
    }
}

bool ExpanseAudioProcessorEditor::handlePresetCursorKey(int direction)
{
    auto& keyDown = direction < 0
        ? previousPresetKeyDown : nextPresetKeyDown;
    if (! keyDown)
        stepPreset(direction);
    keyDown = true;
    return true;
}

void ExpanseAudioProcessorEditor::stepPreset(int direction)
{
    const auto files = navigationPresetFiles();
    if (files.isEmpty())
    {
        information.setText(
            "PRESET NAVIGATION | No presets are available in the selected folder.",
            juce::dontSendNotification);
        updatePresetNavigationDisplay();
        return;
    }

    int currentIndex = files.indexOf(currentPresetFile);
    if (currentIndex < 0)
        currentIndex = direction >= 0 ? -1 : 0;
    const int nextIndex = (currentIndex + (direction >= 0 ? 1 : -1)
                           + files.size()) % files.size();
    loadPresetFile(files[nextIndex]);
}

void ExpanseAudioProcessorEditor::showPresetQuickMenu()
{
    const auto files = navigationPresetFiles();
    if (files.isEmpty())
    {
        information.setText(
            "PRESET MENU | No presets are available in the current folder.",
            juce::dontSendNotification);
        return;
    }

    const auto safeThis = juce::Component::SafePointer<
        ExpanseAudioProcessorEditor>(this);
    auto quickList = std::make_unique<PresetPopupList>(
        files, currentPresetFile, processor.componentPalette(),
        [safeThis](const juce::File& file)
        {
            if (auto* editor = safeThis.getComponent())
                editor->loadPresetFile(file);
        });

    juce::PopupMenu menu;
    menu.setLookAndFeel(&lookAndFeel);
    menu.addCustomItem(1, std::move(quickList), nullptr, "Preset list");
    menu.showMenuAsync(
        juce::PopupMenu::Options()
            .withTargetComponent(&currentPresetLabel)
            .withTargetScreenArea(currentPresetLabel.getScreenBounds())
            .withPreferredPopupDirection(
                juce::PopupMenu::Options::PopupDirection::downwards)
            .withMinimumWidth(220)
            .withMaximumNumColumns(1));
}

int ExpanseAudioProcessorEditor::getNumRows()
{
    return (visiblePresetFiles.size() + 1) / 2;
}

void ExpanseAudioProcessorEditor::paintListBoxItem(
    int row, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    const int firstColumnWidth = width / 2;
    for (int column = 0; column < 2; ++column)
    {
        const int index = row * 2 + column;
        if (! juce::isPositiveAndBelow(index, visiblePresetFiles.size()))
            continue;

        const int cellX = column == 0 ? 0 : firstColumnWidth;
        const int cellWidth = column == 0
            ? firstColumnWidth : width - firstColumnWidth;
        const auto& file = visiblePresetFiles.getReference(index);
        const bool isSelected = rowIsSelected
                             && column == selectedPresetBrowserColumn;
        if (isSelected)
        {
            g.setColour(expanseTheme::ink(*this, presetAccentColour).withAlpha(0.30f));
            g.fillRoundedRectangle(static_cast<float>(cellX + 2), 1.0f,
                                   static_cast<float>(cellWidth - 4),
                                   static_cast<float>(height - 2), 3.0f);
        }

        const bool isCurrent = file == currentPresetFile;
        const bool isFavourite = isPresetFavourite(file);
        g.setColour(isFavourite ? expanseTheme::ink(*this, knobIndicatorColour)
                                : expanseTheme::ink(*this, knobLabelColour).darker(0.25f));
        g.fillPath(makeStarPath({ static_cast<float>(cellX + 7),
                                 static_cast<float>(height) * 0.5f - 5.0f,
                                 10.0f, 10.0f }));
        g.setColour(isCurrent ? expanseTheme::ink(*this, knobIndicatorColour) : expanseTheme::ink(*this, knobValueColour));
        g.setFont(juce::Font(juce::FontOptions(
            11.0f, isCurrent ? juce::Font::bold : juce::Font::plain)));
        g.drawFittedText(file.getFileNameWithoutExtension(), cellX + 24, 0,
                         juce::jmax(0, cellWidth - 48), height,
                         juce::Justification::centredLeft, 1);
        if (isCurrent)
        {
            g.setColour(expanseTheme::ink(*this, knobIndicatorColour));
            g.fillEllipse(static_cast<float>(cellX + cellWidth - 18),
                          static_cast<float>(height) * 0.5f - 3.0f,
                          6.0f, 6.0f);
        }
    }
}

void ExpanseAudioProcessorEditor::listBoxItemClicked(
    int row, const juce::MouseEvent& event)
{
    const int eventWidth = event.eventComponent != nullptr
        ? event.eventComponent->getWidth() : presetList.getWidth();
    const int clickedColumn = event.position.x
        >= static_cast<float>(eventWidth) * 0.5f ? 1 : 0;
    const int clickedIndex = row * 2 + clickedColumn;
    if (! juce::isPositiveAndBelow(clickedIndex, visiblePresetFiles.size()))
    {
        if (event.mods.isPopupMenu())
            showPresetContextMenu({}, event.getScreenPosition());
        return;
    }
    selectedPresetBrowserColumn = clickedColumn;
    presetList.repaintRow(row);
    const int index = row * 2 + selectedPresetBrowserColumn;
    if (! juce::isPositiveAndBelow(index, visiblePresetFiles.size()))
        return;

    const int firstColumnWidth = eventWidth / 2;
    const int cellX = selectedPresetBrowserColumn == 0
        ? 0 : firstColumnWidth;
    const float positionInCell = event.position.x
        - static_cast<float>(cellX);
    const auto file = visiblePresetFiles[index];
    if (event.mods.isPopupMenu())
    {
        showPresetContextMenu(file, event.getScreenPosition());
        return;
    }
    if (positionInCell >= 3.0f && positionInCell <= 22.0f)
    {
        togglePresetFavourite(file);
        return;
    }
    loadPresetFile(file);
}

void ExpanseAudioProcessorEditor::returnKeyPressed(int row)
{
    loadPresetAtBrowserCell(row, selectedPresetBrowserColumn);
}

void ExpanseAudioProcessorEditor::selectedRowsChanged(int row)
{
    if (row < 0)
        return;

    if (! juce::isPositiveAndBelow(
            row * 2 + selectedPresetBrowserColumn,
            visiblePresetFiles.size()))
        selectedPresetBrowserColumn = 0;

    presetList.repaintRow(row);
}

void ExpanseAudioProcessorEditor::loadPresetAtBrowserCell(
    int row, int column)
{
    const int index = row * 2 + juce::jlimit(0, 1, column);
    if (! juce::isPositiveAndBelow(index, visiblePresetFiles.size()))
        return;

    loadPresetFile(visiblePresetFiles[index]);
}

void ExpanseAudioProcessorEditor::loadPresetFile(const juce::File& file)
{
    const bool preserveMix = mixLockButton.getToggleState();
    const double mixToPreserve = lockedMixValue;
    const juce::ScopedValueSetter<bool> mixRestoreGuard(
        restoringLockedMix, preserveMix);
    const auto result = processor.loadPresetFromFile(file);
    if (result.failed())
    {
        information.setText("PRESET LOAD FAILED | " + result.getErrorMessage(),
                            juce::dontSendNotification);
        return;
    }

    if (preserveMix)
    {
        setParameterActualValue(
            processor.parameters.getParameter("mix"),
            static_cast<float>(mixToPreserve));
        lockedMixValue = mixToPreserve;
    }

    currentPresetFile = file;
    selectedPresetFolder = file.getParentDirectory();
    if (presetBrowserOpen)
        refreshPresetList();
    else
        updatePresetNavigationDisplay();
    information.setText(
        "PRESET LOADED: " + file.getFileNameWithoutExtension()
            + "\nClick another preset to load it, or use the Save As... button to save a copy.",
        juce::dontSendNotification);
}

void ExpanseAudioProcessorEditor::saveCurrentPreset()
{
    if (currentPresetFile == juce::File())
    {
        showPresetSaveAs();
        return;
    }

    requestPresetSave(currentPresetFile, false);
}

void ExpanseAudioProcessorEditor::requestPresetSave(const juce::File& file, bool saveAs)
{
    if (closingEditor || presetOverwriteWindow != nullptr
        || presetDeleteWindow != nullptr)
        return;

    if (! file.existsAsFile())
    {
        writePresetFile(file, saveAs, false);
        return;
    }

    presetOverwriteWindow = std::make_unique<juce::AlertWindow>(
        "Overwrite Preset?",
        "Are you sure you want to overwrite the preset '" + file.getFileNameWithoutExtension()
            + "'?\n\nThe existing preset will be replaced with the current settings.",
        juce::AlertWindow::WarningIcon, this);
    presetOverwriteWindow->setLookAndFeel(&lookAndFeel);
    presetOverwriteWindow->addButton("Cancel", 0,
        juce::KeyPress(juce::KeyPress::escapeKey, 0, 0));
    presetOverwriteWindow->addButton("Overwrite", 1);

    const auto safeThis = juce::Component::SafePointer<
        ExpanseAudioProcessorEditor>(this);
    presetOverwriteWindow->enterModalState(
        true,
        juce::ModalCallbackFunction::create(
            [safeThis, file, saveAs](int result)
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || editor->closingEditor
                    || editor->presetOverwriteWindow == nullptr)
                    return;

                editor->presetOverwriteWindow->setLookAndFeel(nullptr);
                editor->presetOverwriteWindow.reset();
                if (result == 1)
                    editor->writePresetFile(file, saveAs, true);
            }),
        false);
}

void ExpanseAudioProcessorEditor::writePresetFile(const juce::File& file, bool saveAs,
                                          bool overwriteConfirmed)
{
    // Recheck the destination before writing, in case a new file appeared.
    if (! overwriteConfirmed && file.existsAsFile())
    {
        requestPresetSave(file, saveAs);
        return;
    }

    const auto result = processor.savePresetToFile(file);
    if (result.failed())
    {
        information.setText("PRESET SAVE FAILED | " + result.getErrorMessage(),
                            juce::dontSendNotification);
        return;
    }

    if (saveAs)
    {
        currentPresetFile = file;
        selectedPresetFolder = file.getParentDirectory();
        rebuildPresetFolderTree();
    }
    else
    {
        refreshPresetList();
    }
    updatePresetNavigationDisplay();
    information.setText(
        juce::String(saveAs ? "PRESET SAVED AS: " : "PRESET SAVED: ")
            + file.getFileNameWithoutExtension()
            + (overwriteConfirmed
                ? "\nThe preset file has been overwritten with the latest settings."
                : "\nThe preset has been saved."),
        juce::dontSendNotification);
}

void ExpanseAudioProcessorEditor::showPresetSaveAs()
{
    if (presetChooserActive) return;
    const auto root = ExpanseAudioProcessor::getPresetsDirectory();
    root.createDirectory();
    auto destinationFolder = selectedPresetFolder;
    if (! destinationFolder.isDirectory()
        || (destinationFolder != root
            && ! destinationFolder.isAChildOf(root)))
        destinationFolder = root;

    const auto suggestedName = currentPresetFile == juce::File()
        ? juce::String("New Preset")
        : currentPresetFile.getFileNameWithoutExtension();
    const auto suggestedFile = destinationFolder.getChildFile(
        suggestedName + presetFileExtension);
    presetChooserActive = true;
    if (componentThemeEditor != nullptr) componentThemeEditor->setExternalDialogActive(true);
    presetFileChooser = std::make_unique<juce::FileChooser>(
        "Save Expanse Preset As", suggestedFile,
        "*" + juce::String(presetFileExtension), true, false, this);
    const auto safeThis = juce::Component::SafePointer<
        ExpanseAudioProcessorEditor>(this);
    presetFileChooser->launchAsync(
        juce::FileBrowserComponent::saveMode
            | juce::FileBrowserComponent::canSelectFiles,
        [safeThis](const juce::FileChooser& chooser)
        {
            const auto chosenFile = chooser.getResult();
            juce::MessageManager::callAsync([safeThis, chosenFile]() mutable
            {
                auto* editor = safeThis.getComponent();
                if (editor == nullptr || editor->closingEditor)
                    return;
                editor->presetChooserActive = false;
                editor->presetFileChooser.reset();
                auto file = chosenFile;
                if (file == juce::File())
                    return;
                if (! file.hasFileExtension(presetFileExtension))
                    file = file.withFileExtension(presetFileExtension);

                const auto rootDirectory =
                    ExpanseAudioProcessor::getPresetsDirectory();
                const auto parentDirectory = file.getParentDirectory();
                if (parentDirectory != rootDirectory
                    && ! parentDirectory.isAChildOf(rootDirectory))
                {
                    editor->information.setText(
                        "PRESET SAVE FAILED | Presets must be saved inside the Expanse Presets folder.",
                        juce::dontSendNotification);
                    return;
                }

                editor->requestPresetSave(file, true);
            });
        });
}

void ExpanseAudioProcessorEditor::paint(juce::Graphics& g)
{
    const int designHeight = activeDesignHeight();
    g.fillAll(expanseTheme::ink(*this, juce::Colour(0xff1b2026)));
    const float scale = juce::jmin(
        static_cast<float>(getWidth()) / static_cast<float>(designWidth),
        static_cast<float>(getHeight()) / static_cast<float>(designHeight));
    const float offsetX = 0.5f * (static_cast<float>(getWidth())
        - static_cast<float>(designWidth) * scale);
    const float offsetY = 0.5f * (static_cast<float>(getHeight())
        - static_cast<float>(designHeight) * scale);
    g.saveState();
    g.addTransform(
        juce::AffineTransform::scale(scale).translated(offsetX, offsetY));

    paintPanelSurround(g, { 8.0f, 52.0f,
                           static_cast<float>(designWidth - 16), 216.0f }, 0.0f);

    const auto drawControlPanel = [this, &g](float x, float y,
                                       float width, float height)
    {
        g.setColour(expanseTheme::colour(processor.componentPalette(), expanseTheme::mainPanelBackground));
        g.fillRoundedRectangle(x, y, width, height, 8.0f);
        g.setColour(expanseTheme::ink(*this, knobTrackColour));
        g.drawRoundedRectangle(x, y, width, height, 8.0f, 1.0f);
    };

    if (presetBrowserOpen)
    {
        drawControlPanel(18.0f, 62.0f, 890.0f, 196.0f);
        g.setColour(expanseTheme::ink(*this, knobTrackColour));
        g.drawLine(288.0f, 70.0f, 288.0f, 250.0f, 1.0f);
    }
    else
    {
        drawControlPanel(18.0f, 62.0f, 250.0f, 170.0f);
        drawControlPanel(274.0f, 62.0f, 562.0f, 170.0f);
        drawControlPanel(842.0f, 62.0f, 66.0f, 170.0f);

        if (duckView)
        {
            const auto& palette = processor.componentPalette();
            const juce::Rectangle<float> meter(30.0f, 216.0f, 226.0f, 8.0f);
            g.setColour(expanseTheme::colour(palette, expanseTheme::gridBackground));
            g.fillRoundedRectangle(meter, 2.0f);
            const auto reduction = juce::jlimit(0.0f, 24.0f, displayedDuckReduction);
            if (reduction > 0.0f)
            {
                g.setColour(expanseTheme::colour(palette, expanseTheme::effectAccent));
                g.fillRoundedRectangle(meter.withWidth(meter.getWidth() * reduction / 24.0f), 2.0f);
            }
            g.setColour(expanseTheme::ink(*this, knobTrackColour));
            g.drawRoundedRectangle(meter, 2.0f, 1.0f);
        }
        else if (designerView)
        {
            g.setColour(expanseTheme::colour(processor.componentPalette(), expanseTheme::text));
            g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            constexpr std::array<const char*, 3> headings {{ "GEOMETRY", "REFLECTIONS", "FEEDBACK" }};
            for (std::size_t i = 0; i < headings.size(); ++i)
                g.drawText(headings[i], 21 + 82 * static_cast<int>(i), 68, 80, 13,
                           juce::Justification::centred, false);
        }
        else if (fxView)
        {
            // FX controls occupy the existing graph panel.
        }
        else
        {
        // Measured response of an independent selected reverb engine at the base settings.
        const auto& palette = processor.componentPalette();
        const juce::Rectangle<float> graph(49.0f, 89.0f, 207.0f, 116.0f);
        g.setColour(expanseTheme::colour(palette, expanseTheme::gridBackground));
        g.fillRoundedRectangle(graph, 3.0f);
        const bool hybrid = processor.getEngineSelection() == 2;
        const bool convolutionSelected = processor.isConvolutionSelected() && !(hybrid && hybridAlgorithmicPage);
        if (convolutionSelected && irView != 0)
        {
            const auto& edited = irStatus.editedWaveform;
            const auto& original = irStatus.originalWaveform;
            g.setColour(expanseTheme::colour(palette, expanseTheme::gridLine));
            for (int i = 0; i <= 4; ++i)
            {
                const float x = graph.getX() + graph.getWidth() * i / 4.0f;
                g.drawVerticalLine(juce::roundToInt(x), graph.getY(), graph.getBottom());
            }
            g.setFont(juce::FontOptions(9.0f));
            const int channels = std::max(original.channels, edited.channels);
            if (channels > 0)
            {
                const float laneHeight = graph.getHeight() / static_cast<float>(channels);
                const double duration = std::max(original.seconds, edited.seconds);
                const float peak = std::max(original.peak, edited.peak);
                const auto drawWave = [&g, &graph, laneHeight, peak, duration](const expansefx::reverb::IrWaveform& wave,
                                             int ch, juce::Colour colour, float thickness)
                {
                    if (wave.channels <= 0 || peak <= 0.0f || duration <= 0.0)
                        return;
                    const int sourceCh = wave.channels == 1 ? 0 : juce::jmin(ch, wave.channels - 1);
                    const float centre = graph.getY() + laneHeight * (ch + 0.5f);
                    const float half = laneHeight * 0.46f;
                    const float waveWidth = graph.getWidth() * static_cast<float>(wave.seconds / duration);
                    for (std::size_t i = 0; i < wave.lanes[sourceCh].size(); ++i)
                    {
                        const auto& b = wave.lanes[sourceCh][i];
                        const float x = graph.getX() + waveWidth * (static_cast<float>(i) + 0.5f) / wave.lanes[sourceCh].size();
                        g.setColour(colour);
                        g.drawLine(x, centre - half * (b.high / peak), x, centre - half * (b.low / peak), thickness);
                    }
                };
                for (int ch = 0; ch < channels; ++ch)
                {
                    const float centre = graph.getY() + laneHeight * (ch + 0.5f);
                    g.setColour(expanseTheme::colour(palette, expanseTheme::gridLine));
                    g.drawHorizontalLine(juce::roundToInt(centre), graph.getX(), graph.getRight());
                    g.setColour(expanseTheme::colour(palette, expanseTheme::text));
                    g.drawText(channels == 1 ? "M" : (ch == 0 ? "L" : "R"), 22,
                               juce::roundToInt(centre) - 6, 24, 12, juce::Justification::centredRight);
                    drawWave(original, ch, expanseTheme::colour(palette, expanseTheme::waveformOriginal).withAlpha(0.90f), 1.0f);
                    drawWave(edited, ch, expanseTheme::colour(palette, expanseTheme::waveformEdited).withAlpha(0.92f), 1.0f);
                }
                // Centre the complete two-swatch legend, including actual text widths.
                const auto legendY = juce::roundToInt(graph.getY()) + 4;
                const juce::Font legendFont(juce::FontOptions(8.8f, juce::Font::bold));
                g.setFont(legendFont);
                const int originalWidth = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(legendFont, "ORIGINAL"))) + 2;
                const int editedWidth = static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(legendFont, "EDITED"))) + 2;
                constexpr int swatchSpan = 12, gap = 15;
                const int legendWidth = 2 * swatchSpan + originalWidth + editedWidth + gap;
                const int originalX = juce::roundToInt(graph.getCentreX() - legendWidth * 0.5f);
                const int editedX = originalX + swatchSpan + originalWidth + gap;
                const auto drawLegend = [&](int x, int width, const char* caption, expanseTheme::Role role)
                {
                    g.setColour(expanseTheme::colour(palette, role));
                    g.fillRoundedRectangle(static_cast<float>(x), static_cast<float>(legendY + 2), 8.0f, 4.0f, 1.5f);
                    g.setColour(expanseTheme::colour(palette, expanseTheme::text));
                    g.drawText(caption, x + swatchSpan, legendY - 1, width, 12, juce::Justification::left);
                };
                drawLegend(originalX, originalWidth, "ORIGINAL", expanseTheme::waveformOriginal);
                drawLegend(editedX, editedWidth, "EDITED", expanseTheme::waveformEdited);
                for (int i = 0; i <= 4; ++i)
                {
                    const float x = graph.getX() + graph.getWidth() * i / 4.0f;
                    const double seconds = duration * i / 4.0;
                    const bool useMs = duration < 1.0;
                    const auto label = juce::String(seconds * (useMs ? 1000.0 : 1.0),
                        useMs ? (duration < 0.001 ? 4 : (duration < 0.01 ? 2 : 0)) : 1)
                        + (i == 4 ? (useMs ? "ms" : "s") : "");
                    g.drawText(label, juce::jlimit(21, 225, juce::roundToInt(x) - 21), 211, 42, 14, juce::Justification::centred);
                }
            }
            else
            {
                g.setColour(expanseTheme::colour(palette, expanseTheme::text));
                g.drawText("No waveform available", graph.toNearestInt(), juce::Justification::centred);
            }
        }
        else
        {
            g.setColour(expanseTheme::colour(palette, expanseTheme::gridLine));
            for (int i = 0; i <= 4; ++i)
            {
                const float y = graph.getY() + graph.getHeight() * static_cast<float>(i) / 4.0f;
                g.drawHorizontalLine(juce::roundToInt(y), graph.getX(), graph.getRight());
            }
            const auto& displayedResponse = convolutionSelected ? irDecayResponse : roomResponse;
            const float axisSeconds = std::max(expansefx::reverb::Response::maximumSeconds, displayedResponse.seconds);
            const std::array<float, 6> timeTicks {{ 0.0f, 0.1f, 0.5f, 2.0f, 10.0f, axisSeconds }};
            for (const auto seconds : timeTicks)
            {
                const float x = graph.getX() + graph.getWidth() * expansefx::reverb::Response::fractionAtTime(seconds, axisSeconds);
                g.drawVerticalLine(juce::roundToInt(x), graph.getY(), graph.getBottom());
            }
            g.setColour(expanseTheme::colour(palette, expanseTheme::text));
            g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            if (!convolutionSelected)
                g.drawText(hybrid ? "ALGO RESPONSE" : (roomResponse.preview ? "RESPONSE (PREVIEW)" : "RESPONSE (LOG TIME)"),
                           25, 68, 236, 14, juce::Justification::centred);
            g.setFont(juce::FontOptions(9.0f));
            for (int i = 0; i <= 4; ++i)
            {
                const int y = juce::roundToInt(graph.getY() + graph.getHeight() * static_cast<float>(i) / 4.0f);
                const float tick = -decayGraphRangeDb * static_cast<float>(i) / 4.0f;
                const bool integral = std::abs(tick - std::round(tick)) < 0.05f;
                g.drawText(i == 0 ? juce::String("0") : juce::String(tick, integral ? 0 : 1),
                           19, y - 6, 27, 12, juce::Justification::centredRight);
            }
            g.drawText("dB", 22, 77, 23, 10, juce::Justification::centredRight);
            if (displayedResponse.seconds > 0.0f && (convolutionSelected || (roomResponse.type == processor.getReverbType() && (roomResponse.type != expansefx::reverb::Type::room || roomResponse.space == processor.getRoomSpace()) && (roomResponse.type != expansefx::reverb::Type::hall || roomResponse.hallSpace == processor.getHallSpace()) && (roomResponse.type != expansefx::reverb::Type::chamber || roomResponse.chamberSpace == processor.getChamberSpace()) && (roomResponse.type != expansefx::reverb::Type::plate || roomResponse.plateSpace == processor.getPlateSpace()) && (roomResponse.type != expansefx::reverb::Type::ambience || roomResponse.ambienceSpace == processor.getAmbienceSpace()) && (roomResponse.type != expansefx::reverb::Type::vintage || roomResponse.vintageSpace == processor.getVintageSpace()) && (roomResponse.type != expansefx::reverb::Type::spring || roomResponse.springSpace == processor.getSpringSpace()) && (roomResponse.type != expansefx::reverb::Type::shimmer || roomResponse.shimmerSpace == processor.getShimmerSpace()) && (roomResponse.type != expansefx::reverb::Type::cloud || roomResponse.cloudSpace == processor.getCloudSpace()) && (roomResponse.type != expansefx::reverb::Type::granular || roomResponse.granularSpace == processor.getGranularSpace()) && (roomResponse.type != expansefx::reverb::Type::resonator || roomResponse.resonatorSpace == processor.getResonatorSpace()))))
            {
                juce::Path curve;
                for (std::size_t i = 0; i < displayedResponse.db.size(); ++i)
                {
                    const float x = graph.getX() + graph.getWidth() * static_cast<float>(i) / static_cast<float>(displayedResponse.db.size() - 1);
                    const float db = displayedResponse.db[i];
                    if (db <= -decayGraphRangeDb)
                    {
                        // Interpolate the exact crossing rather than extending below the plot.
                        if (i != 0)
                        {
                            const float previous = displayedResponse.db[i - 1];
                            const float dx = graph.getWidth() / static_cast<float>(displayedResponse.db.size() - 1);
                            const float fraction = previous > db ? juce::jlimit(0.0f, 1.0f, (previous + decayGraphRangeDb) / (previous - db)) : 0.0f;
                            curve.lineTo(x - dx + dx * fraction, graph.getBottom());
                        }
                        break;
                    }
                    const float y = graph.getY() + graph.getHeight() * (-db / decayGraphRangeDb);
                    if (i == 0) curve.startNewSubPath(x, y); else curve.lineTo(x, y);
                }
                g.setColour(expanseTheme::colour(palette, expanseTheme::effectAccent));
                g.strokePath(curve, juce::PathStrokeType(1.2f));
            }
            g.setColour(expanseTheme::colour(palette, expanseTheme::text));
            for (const auto seconds : timeTicks)
            {
                const float x = graph.getX() + graph.getWidth() * expansefx::reverb::Response::fractionAtTime(seconds, axisSeconds);
                const auto label = juce::String(seconds, seconds > 0.0f && seconds < 1.0f ? 1 : 0)
                    + (seconds == axisSeconds ? "s" : "");
                g.drawText(label, juce::jlimit(21, 240, juce::roundToInt(x) - 14), 211, 28, 14,
                           juce::Justification::centred);
            }
        }
        } // response graph
    }

    const juce::Rectangle<float> typeStrip(
        18.0f, 53.0f, static_cast<float>(designWidth - 36), 7.0f);
    expanseTheme::paintColourBar(g, typeStrip, processor.componentPalette());

    if (logoDrawable != nullptr)
        logoDrawable->drawWithin(
            g, logoDrawArea(),
            juce::RectanglePlacement::xLeft
                | juce::RectanglePlacement::yMid
                | juce::RectanglePlacement::onlyReduceInSize,
            1.0f);
    else
    {
        g.setColour(expanseTheme::ink(*this, juce::Colours::lightgrey));
        g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
        g.drawText(juce::String(JucePlugin_Name).toUpperCase(),
                   18, 5, 280, 43, juce::Justification::centredLeft);
    }
    // A short link behind the two radio rings makes the parallel mode visible.
    // The radio dots still identify the branch being edited, not both engines.
    if (processor.getEngineSelection() == 2)
    {
        const auto upper = algorithmicEngineButton.getBounds().toFloat();
        const auto lower = convolutionEngineButton.getBounds().toFloat();
        const float x = upper.getX() + dca::compactRadio::centreX;
        const float radius = dca::compactRadio::diameter * 0.5f;
        g.setColour(freezeActiveColour);
        g.drawLine(x, upper.getCentreY() + radius,
                   x, lower.getCentreY() - radius, 1.5f);
    }
    g.restoreState();
}

juce::Rectangle<float> ExpanseAudioProcessorEditor::logoDrawArea() const
{
    juce::Rectangle<float> area(18.0f, 5.0f, 280.0f, 43.0f);
    if (logoDrawable != nullptr)
    {
        const juce::RectanglePlacement placement(juce::RectanglePlacement::xLeft
            | juce::RectanglePlacement::yMid | juce::RectanglePlacement::onlyReduceInSize);
        auto fitted = placement.appliedTo(logoDrawable->getDrawableBounds(), area);
        const float visibleWidth = fitted.getWidth() * logoVisibleFraction.getWidth();
        // Reserve the header controls; preserve the current artwork scale unless its
        // actual visible width would overlap the engine radio group.
        constexpr float maxVisibleWidth = 194.0f;
        if (visibleWidth > maxVisibleWidth)
        {
            const float scale = maxVisibleWidth / visibleWidth;
            area = area.withSizeKeepingCentre(area.getWidth() * scale, area.getHeight() * scale);
            fitted = placement.appliedTo(logoDrawable->getDrawableBounds(), area);
        }
        const float visibleLeft = fitted.getX() + fitted.getWidth() * logoVisibleFraction.getX();
        area.translate(18.0f - visibleLeft, 0.0f);
    }
    return area;
}

void ExpanseAudioProcessorEditor::resized()
{
    if (zoomReady)
        processor.setInstanceZoom(juce::roundToInt(100.0f * getWidth() / designWidth));
    const int designHeight = activeDesignHeight();
    content.setTransform(juce::AffineTransform());
    content.setBounds(0, 0, designWidth, designHeight);
    const float scale = juce::jmin(
        static_cast<float>(getWidth()) / static_cast<float>(designWidth),
        static_cast<float>(getHeight()) / static_cast<float>(designHeight));
    const float offsetX = 0.5f * (static_cast<float>(getWidth())
        - static_cast<float>(designWidth) * scale);
    const float offsetY = 0.5f * (static_cast<float>(getHeight())
        - static_cast<float>(designHeight) * scale);
    content.setTransform(
        juce::AffineTransform::scale(scale).translated(offsetX, offsetY));
    if (componentThemeEditor != nullptr) componentThemeEditor->setZoomScale(scale);

    constexpr int knobWidth = 60;
    const auto placeDial = [knobWidth](
        Dial* dial, int knobX, int labelY, int labelWidth)
    {
        if (dial == nullptr)
            return;
        const int headingWidth = juce::jmax(labelWidth, dial->label.requiredHeadingWidth());
        dial->label.setBounds(
            knobX - (headingWidth - knobWidth) / 2,
            labelY, headingWidth, 13);
        dial->slider.setBounds(knobX, labelY + 13, knobWidth, 57);
    };

    // A single algorithmic layout regardless of whether Hybrid is linked.
    // Reserve the same first slot as Convolution for the shared Hybrid balance.
    constexpr std::array<std::size_t, 16> algorithmicOrder {{ 0, 6, 2, 4, 9, 10, 13, 14,
                                                            1, 5, 7, 3, 8, 11, 12, 15 }};
    static_assert(algorithmicOrder.size() + 10 == expansefx::reverb::parameters.size());
    constexpr int irPitch = 55;
    constexpr int irColumns = 10;
    constexpr int irPanelCentre = 555;
    constexpr int irLeft = irPanelCentre - irColumns * irPitch / 2;
    const auto placeCompactDial = [](Dial* dial, int cx, int row, int cellWidth, int yOffset = 0)
    {
        const int y = (row == 0 ? 67 : 138) + yOffset;
        // Identical typography for every compact heading. No per-label scaling.
        dial->label.setFont(juce::Font(juce::FontOptions(10.5f, juce::Font::bold)));
        dial->label.setBorderSize(juce::BorderSize<int>(0));
        dial->label.setMinimumHorizontalScale(1.0f);
        const int labelWidth = juce::jmax(cellWidth, dial->label.requiredHeadingWidth());
        dial->label.setBounds(cx - labelWidth / 2, y, labelWidth, 13);
        dial->slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 18);
        dial->slider.setBounds(cx - 27, y + 13, 54, 48);
    };
    // Keep the Shimmer-only column visible but disabled on other types,
    // so SH TIME/SH REL never move when selecting another algorithm.
    for (std::size_t i = 0; i < algorithmicOrder.size(); ++i)
        placeCompactDial(reverbDials[algorithmicOrder[i]],
            irLeft + (static_cast<int>(i % 8) + 1) * irPitch + irPitch / 2,
            static_cast<int>(i / 8), irPitch);
    // Granular and Spring retain the contextual Shimmer column.
    for (std::size_t i = 16; i < 20; ++i)
        placeCompactDial(reverbDials[i], irLeft + 8 * irPitch + irPitch / 2,
                         static_cast<int>((i - 16) % 2), irPitch);
    // Designer uses the full response panel, with three independently
    // labelled columns and all six existing controls simultaneously visible.
    for (std::size_t i = 20; i < reverbDials.size(); ++i)
        placeCompactDial(reverbDials[i], 61 + 82 * static_cast<int>((i - 20) / 2),
                         static_cast<int>((i - 20) % 2), 80, 16);
    const auto placeCompactIrDial = [&](Dial* dial, int col, int row)
    {
        placeCompactDial(dial, irLeft + col * irPitch + irPitch / 2, row, irPitch);
    };
    // Eight columns, matching Algorithmic, plus the shared SHAPE column.
    constexpr std::array<std::size_t, 16> irOrder {{
        18, 1, 0, expansefx::reverb::irPreDelayIndex, 3, expansefx::reverb::irDensityIndex, 6, 9,
        19, 2, 4, expansefx::reverb::irEarlyLateIndex, 13, expansefx::reverb::irDiffusionIndex, 7, 8 }};
    static_assert(irOrder.size() + expansefx::reverb::liveIrTargetIndices.size() + 3
                  == expansefx::reverb::irShapeParameters.size());
    for (std::size_t i = 0; i < irOrder.size(); ++i)
        placeCompactIrDial(irDials[irOrder[i]], 1 + static_cast<int>(i % 8),
                           static_cast<int>(i / 8));
    // Four columns in the existing 250 px FX panel. Preserve DUCK row
    // heights and dial dimensions; only horizontal FX spacing changes.
    constexpr int leftControlCentre = 61, leftControlPitch = 82;
    constexpr int fxCentre = 50, fxPitch = 62;
    constexpr std::array<std::size_t, 6> fxOrder {{ 10, 11, 17, 15, 12, 16 }};
    for (std::size_t i = 0; i < fxOrder.size(); ++i)
        placeCompactDial(irDials[fxOrder[i]], fxCentre + fxPitch * static_cast<int>(i % 3),
                         static_cast<int>(i / 3), fxPitch);
    placeCompactDial(freezeBufferDial, fxCentre + 3 * fxPitch, 0, fxPitch);
    placeCompactDial(freezeTimeDial, fxCentre + 3 * fxPitch, 1, fxPitch);
    freezeSyncButton.setBounds(fxCentre + 3 * fxPitch - 30, 201, 60, 24);
    placeCompactIrDial(hybridDial, 0, 0);
    placeCompactIrDial(algorithmicFeedbackDial, 0, 1);
    placeCompactIrDial(convolutionFeedbackDial, 0, 1);
    // Identical SHAPE knob, label and value geometry on both engine pages.
    constexpr int footerY = 205;
    wetShapeLabel.setBounds(678, footerY, 60, 24);
    wetShapeBox.setBounds(740, footerY + 2, 90, 20);
    const auto placeShapeDial = [&](Dial* dial, juce::Label& value, int row)
    {
        dial->label.headingRightAligned = false;
        value.setJustificationType(juce::Justification::centred);
        value.setBorderSize(juce::BorderSize<int>(0));
        const int cx = irLeft + 9 * irPitch + irPitch / 2;
        const int y = row == 0 ? 67 : 138;
        const int width = juce::jmax(irPitch, dial->label.requiredHeadingWidth());
        dial->label.setBounds(cx - width / 2, y, width, 13);
        dial->slider.setBounds(cx - 27, y + 13, 54, 30);
        value.setBounds(cx - 27, y + 43, 54, 18);
        dial->label.repaint();
    };
    placeShapeDial(wetShapeTimeDial, wetShapeTimeValue, 0);
    placeShapeDial(wetShapeReleaseDial, wetShapeReleaseValue, 1);
    placeShapeDial(wetShapeCurveDial, wetShapeCurveValue, 0);
    placeShapeDial(wetShapeGainDial, wetShapeGainValue, 1);
    // Main right inset panel: x=274, bottom=232. Centre REVERSE/status
    // as one footer group, leaving DUCK and SHAPE in their original positions.
    duckViewButton.setBounds(280, 200, 30, 26);
    irFxButton.setBounds(duckViewButton.getRight() + 4, 200, 26, 26);
    designerViewButton.setBounds(irFxButton.getRight() + 4, 200, 36, 26);
    constexpr int reverseWidth = 72, statusWidth = 154, statusGap = 2;
    constexpr int reverseX = irPanelCentre - (reverseWidth + statusGap + statusWidth) / 2;
    irReverseButton.setBounds(reverseX, footerY, reverseWidth, 24);
    irStatusLabel.setBounds(irReverseButton.getRight() + statusGap, footerY + 5, statusWidth, 14);
    // Three columns: SOURCE | AMOUNT/THRESH | ATTACK/RELEASE.
    // Use the existing compact radio metrics and retain the meter geometry.
    constexpr int duckSourceX = 37, duckSourceY = 68;
    duckSourceLabel.setBounds(duckSourceX + dca::compactRadio::headingInset, duckSourceY, 64,
                              dca::compactRadio::headingHeight);
    duckInternalButton.setBounds(duckSourceX, duckSourceY + dca::compactRadio::firstRowOffset, 60,
                                 dca::compactRadio::rowHeight);
    duckExternalButton.setBounds(duckSourceX, duckSourceY + dca::compactRadio::firstRowOffset
                                 + dca::compactRadio::rowPitch, 60, dca::compactRadio::rowHeight);
    for (std::size_t i = 0; i < duckDials.size(); ++i)
        placeCompactDial(duckDials[i], leftControlCentre + leftControlPitch * (1 + static_cast<int>(i / 2)),
                         static_cast<int>(i % 2), leftControlPitch);
    // Align the text with the existing meter edges (x=30 to x=256).
    duckMeterLabel.setBounds(30, 199, 150, 16);
    duckMeterValue.setBounds(180, 199, 76, 16);
    placeDial(mixDial, 845, 67, 66);
    placeDial(outputDial, 845, 154, 66);

    // Match the actual fitted drawable, not the full available logo space.
    const auto logoArea = logoDrawArea();
    const juce::RectanglePlacement placement(
        juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid
        | juce::RectanglePlacement::onlyReduceInSize);
    if (logoDrawable != nullptr)
    {
        const auto fitted = placement.appliedTo(logoDrawable->getDrawableBounds(), logoArea);
        logoHitArea.setBounds(juce::Rectangle<float>(
            fitted.getX() + fitted.getWidth() * logoVisibleFraction.getX(),
            fitted.getY() + fitted.getHeight() * logoVisibleFraction.getY(),
            fitted.getWidth() * logoVisibleFraction.getWidth(),
            fitted.getHeight() * logoVisibleFraction.getHeight()).getSmallestIntegerContainer());
    }
    else
    {
        const juce::Font fallbackFont(juce::FontOptions(20.0f, juce::Font::bold));
        const auto width = juce::GlyphArrangement::getStringWidth(fallbackFont, juce::String(JucePlugin_Name).toUpperCase());
        logoHitArea.setBounds(logoArea.withWidth(juce::jmin(logoArea.getWidth(), width)).getSmallestIntegerContainer());
    }
    // Keep the engine radios and the independent LED in the same third row.
    algorithmicEngineButton.setBounds(226, 0, 96, 18);
    convolutionEngineButton.setBounds(226, 17, 96, 18);
    hybridEngineButton.setBounds(226, 34, 96, 18);
    reverbTypeLabel.setBounds(325, 1, 112, 13);
    reverbTypeBox.setBounds(325, 15, 112, 26);
    roomSpaceLabel.setBounds(449, 1, 112, 13);
    roomSpaceBox.setBounds(449, 15, 112, 26);
    hallSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    hallSpaceBox.setBounds(roomSpaceBox.getBounds());
    chamberSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    chamberSpaceBox.setBounds(roomSpaceBox.getBounds());
    plateSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    plateSpaceBox.setBounds(roomSpaceBox.getBounds());
    ambienceSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    vintageSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    springSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    shimmerSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    cloudSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    granularSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    resonatorSpaceLabel.setBounds(roomSpaceLabel.getBounds());
    ambienceSpaceBox.setBounds(roomSpaceBox.getBounds());
    vintageSpaceBox.setBounds(roomSpaceBox.getBounds());
    springSpaceBox.setBounds(roomSpaceBox.getBounds());
    shimmerSpaceBox.setBounds(roomSpaceBox.getBounds());
    cloudSpaceBox.setBounds(roomSpaceBox.getBounds());
    granularSpaceBox.setBounds(roomSpaceBox.getBounds());
    resonatorSpaceBox.setBounds(roomSpaceBox.getBounds());
    // Separate the IR export from the preset controls with a deliberate gap.
    irDials[20]->label.setBounds(322, 2, 44, 12);
    irDials[20]->slider.setBounds(329, 16, 30, 30);
    loadIrButton.setBounds(370, 7, 17, 17);
    irFileLabelA.setBounds(391, 7, 122, 17);
    clearIrButton.setBounds(517, 7, 17, 17);
    loadIrBButton.setBounds(370, 28, 17, 17);
    irFileLabelB.setBounds(391, 28, 122, 17);
    clearIrBButton.setBounds(517, 28, 17, 17);
    exportIrButton.setBounds(540, 13, 26, 26);
    freezeButton.setBounds(574, 13, 26, 26);
    freezeModeButton.setBounds(603, 13, 16, 26);
    const juce::Font viewFont(juce::FontOptions(dca::compactRadio::optionFontSize, juce::Font::bold));
    const int decayWidth = 21 + static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(viewFont, "DECAY")));
    const int waveWidth = 21 + static_cast<int>(std::ceil(juce::GlyphArrangement::getStringWidth(viewFont, "WAVEFORMS")));
    constexpr int viewGap = 6;
    const int viewLeft = 143 - (decayWidth + waveWidth + viewGap) / 2;
    irDecayButton.setBounds(viewLeft, 66, decayWidth, 19);
    irWaveformsButton.setBounds(irDecayButton.getRight() + viewGap, 66, waveWidth, 19);
    dca::sharedHeader::layout(currentPresetLabel, previousPresetButton,
        nextPresetButton, presetBrowserButton, componentThemeButton,
        bypassButton, versionLabel,
        themeDial != nullptr ? &themeDial->label : nullptr,
        themeDial != nullptr ? &themeDial->slider : nullptr,
        browserMixDial != nullptr ? &browserMixDial->label : nullptr,
        browserMixDial != nullptr ? &browserMixDial->slider : nullptr);
    mixLockButton.setBounds(891, 66, 14, 14);

    presetFolderLabel.setBounds(28, 66, 252, 14);
    presetListLabel.setBounds(298, 66, 544, 14);
    presetFolderTree.setBounds(26, 82, 256, 168);
    presetList.setBounds(296, 82, 548, 168);
    presetSaveButton.setBounds(870, 85, 26, 26);
    presetSaveAsButton.setBounds(870, 130, 26, 26);
    presetOpenFolderButton.setBounds(870, 175, 26, 26);

    information.setBounds(25, 236, 755, 28);
    midiLearnButton.setBounds(790, 236, 26, 26);
    randomButton.setBounds(826, 236, 26, 26);
    sequencerButton.setBounds(presetBrowserOpen ? 855 : 862,
                              presetBrowserOpen ? 220 : 236,
                              46, 26);
    sequencerPowerButton.setBounds(2, 3, 16, 20);
    for (auto& panel : sequencerPanels)
        if (panel != nullptr) panel->setBounds(
            8, collapsedDesignHeight, designWidth - 16,
            expandedDesignHeight - collapsedDesignHeight - 8);

    if (midiLearnOverlay != nullptr)
    {
        midiLearnOverlay->setBounds(content.getLocalBounds());
        if (midiLearnOverlay->isVisible()) midiLearnOverlay->refresh();
    }

    if (isShowing() && ! presetBrowserOpen
        && getWidth() != observedEditorWidth)
    {
        const int scalePercent = juce::jlimit(
            75, 300, juce::roundToInt(
                100.0f * static_cast<float>(getWidth())
                    / static_cast<float>(designWidth)));
        information.setText(
            "ZOOM | " + juce::String(scalePercent) + "%",
            juce::dontSendNotification);
    }
}

void ExpanseAudioProcessorEditor::timerCallback()
{
    restoreLowerPanelView();
    processor.serviceComponentTheme();
    if (observedThemeRevision != processor.componentThemeRevision())
    {
        refreshComponentTheme();
        if (componentThemeEditor != nullptr) componentThemeEditor->refresh(true);
    }
    freezeButton.checkMomentaryRelease();
    if (componentThemeEditor != nullptr)
        componentThemeEditor->setExternalDialogActive(irChooser != nullptr || presetChooserActive || presetOverwriteWindow != nullptr
            || presetDeleteWindow != nullptr || presetFolderNameWindow != nullptr
            || (sequencerPanel != nullptr && sequencerPanel->isSequenceChooserActive()));
    if (zoomReady && processor.getInstanceZoom() != juce::jlimit(75, 300, juce::roundToInt(100.0f * getWidth() / designWidth)))
        setZoomPercent(processor.getInstanceZoom());
    if (midiLearnOverlay != nullptr && midiLearnOverlay->isVisible()) midiLearnOverlay->refresh();
    const bool leftKeyDown = isShowing()
        && juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::leftKey);
    const bool rightKeyDown = isShowing()
        && juce::KeyPress::isKeyCurrentlyDown(juce::KeyPress::rightKey);
    if (leftKeyDown && ! previousPresetKeyDown)
        stepPreset(-1);
    if (rightKeyDown && ! nextPresetKeyDown)
        stepPreset(1);
    previousPresetKeyDown = leftKeyDown;
    nextPresetKeyDown = rightKeyDown;

    updateSequencerTargetHighlights();
    if (sequencerOpen && sequencerPanel != nullptr)
        sequencerPanel->timerTick();
    updateAnimatedParameterDisplays();
    updateShapeControls();

    if (duckView && !presetBrowserOpen && isShowing())
    {
        const float reduction = processor.getDuckingReductionDb();
        if (std::abs(reduction - displayedDuckReduction) >= 0.05f || (reduction == 0.0f && displayedDuckReduction != 0.0f))
        {
            displayedDuckReduction = reduction;
            duckMeterValue.setText(juce::String(reduction, 1) + " dB", juce::dontSendNotification);
            const float scale = juce::jmin(static_cast<float>(getWidth()) / designWidth,
                                            static_cast<float>(getHeight()) / activeDesignHeight());
            const float x = 0.5f * (getWidth() - designWidth * scale);
            const float y = 0.5f * (getHeight() - activeDesignHeight() * scale);
            repaint(juce::Rectangle<float>(29.0f, 215.0f, 228.0f, 10.0f)
                .transformedBy(juce::AffineTransform::scale(scale).translated(x, y)).getSmallestIntegerContainer());
        }
    }
    // Measure continuously while controls move; coalesce to the latest request.
    // The worker caches separate preview and full-rate engines.
    const int selectedEngine = processor.getEngineSelection();
    const bool convolutionSelected = selectedEngine != 0;
    if (selectedEngine != lastEngineSelection || lastRoomType != (processor.getReverbType() == expansefx::reverb::Type::room) || lastHallType != (processor.getReverbType() == expansefx::reverb::Type::hall) || lastChamberType != (processor.getReverbType() == expansefx::reverb::Type::chamber) || lastPlateType != (processor.getReverbType() == expansefx::reverb::Type::plate) || lastAmbienceType != (processor.getReverbType() == expansefx::reverb::Type::ambience) || lastVintageType != (processor.getReverbType() == expansefx::reverb::Type::vintage) || lastSpringType != (processor.getReverbType() == expansefx::reverb::Type::spring) || lastShimmerType != (processor.getReverbType() == expansefx::reverb::Type::shimmer) || lastCloudType != (processor.getReverbType() == expansefx::reverb::Type::cloud) || lastGranularType != (processor.getReverbType() == expansefx::reverb::Type::granular) || lastResonatorType != (processor.getReverbType() == expansefx::reverb::Type::resonator) || lastDesignerType != (processor.getReverbType() == expansefx::reverb::Type::designer))
    {
        lastResponseRate = 0;
        updatePresetBrowserVisibility();
    }
    const bool irGraphVisible = isShowing() && convolutionSelected && !presetBrowserOpen && !duckView
        && !(selectedEngine == 2 && hybridAlgorithmicPage) && !fxView;
    processor.setImpulsePreviewVisible(irGraphVisible);
    const auto repaintIrGraph = [this]()
    {
        const float scale = juce::jmin(static_cast<float>(getWidth()) / designWidth,
                                        static_cast<float>(getHeight()) / activeDesignHeight());
        const float x = 0.5f * (getWidth() - designWidth * scale);
        const float y = 0.5f * (getHeight() - activeDesignHeight() * scale);
        repaint(juce::Rectangle<float>(18.0f, 62.0f, 250.0f, 170.0f)
            .transformedBy(juce::AffineTransform::scale(scale).translated(x, y)).getSmallestIntegerContainer());
    };
    if (isShowing() && convolutionSelected)
    {
        const auto next = processor.getImpulseStatus();
        exportIrButton.setEnabled(next.canExport && irChooser == nullptr);
        if (next.exportMessage != irStatus.exportMessage)
        {
            irStatus.exportMessage = next.exportMessage;
            if (next.exportMessage.isNotEmpty()) information.setText("IR EXPORT | " + next.exportMessage, juce::dontSendNotification);
        }
        if (irStatusLabel.getText().isEmpty() || next.ticket != irStatus.ticket || next.revision != irStatus.revision || next.message != irStatus.message || next.name != irStatus.name || next.nameB != irStatus.nameB)
        {
            irStatus = next;
            irDecayDirty = true;
            const auto updateFile = [](IrFilenameLabel& label, const juce::String& name)
            {
                const auto text = name.isEmpty() ? juce::String("No WAV loaded")
                    : (name.endsWithIgnoreCase(".wav") ? name.dropLastCharacters(4) : name);
                label.setText(text, juce::dontSendNotification);
                setStripHelp(label, name.isEmpty() ? text : name);
            };
            updateFile(irFileLabelA, next.name);
            updateFile(irFileLabelB, next.nameB);
            setStripHelp(irStatusLabel, next.message);
            if (next.message.containsIgnoreCase("cropped") || next.message.containsIgnoreCase("folded")
                || next.message.containsIgnoreCase("resampled") || next.message.containsIgnoreCase("valid slot only")
                || next.message.containsIgnoreCase("Silent IR") || next.message.containsIgnoreCase("Previous IR retained")
                || (next.response.seconds <= 0.0f && (next.name.isNotEmpty() || next.nameB.isNotEmpty())
                    && !next.message.startsWith("Preparing") && !next.message.startsWith("Waiting")))
                information.setText("IR | " + next.message, juce::dontSendNotification);
            irStatusLabel.setText(next.message.contains("Previous IR retained") ? "Edit rejected"
                : next.preview ? juce::String(next.response.seconds, 2) + " s | Preview"
                : next.response.seconds > 0.0f ? juce::String(next.response.seconds, 2) + (next.message.containsIgnoreCase("cropped") ? " s | Cropped" : next.message.containsIgnoreCase("valid slot only") ? " s | One slot" : next.message.containsIgnoreCase("Silent IR") ? " s | Silent" : " s | Ready")
                : next.message.startsWith("Preparing") ? "Preparing..."
                : next.name.isEmpty() && next.nameB.isEmpty() ? "No WAV loaded"
                : next.message.startsWith("Waiting") ? "Waiting for audio" : "IR error (hover)", juce::dontSendNotification);
            if (irGraphVisible && irView != 0) repaintIrGraph();
        }
    }
    // Recalculate the display only, from cached IR energy. The exported IR,
    // original/edited waveforms and audio kernel remain unchanged.
    if (irGraphVisible && irView == 0)
    {
        auto shape = processor.getWetShapeSettings();
        if (!expansefx::reverb::usesShapeTime(shape.mode))
            shape.timeSeconds = expansefx::reverb::shapeTimeDefault;
        if (!expansefx::reverb::usesShapeRelease(shape.mode))
            shape.releaseSeconds = expansefx::reverb::shapeReleaseDefault;
        if (shape.mode == expansefx::reverb::ShapeMode::contour)
        {
            const auto alg = processor.getRoomSettings();
            const float blend = selectedEngine == 1 ? 1.0f : selectedEngine == 2
                ? static_cast<float>(hybridDial->slider.getValue() * 0.01) : 0.0f;
            shape.contourSeconds = expansefx::reverb::contourDuration(alg[0] + 0.001f * alg[2],
                irStatus.response.seconds, blend);
        }
        else
        {
            shape.curve = expansefx::reverb::shapeCurveDefault;
            shape.gainDb = expansefx::reverb::shapeGainDefault;
        }
        if (irDecayDirty || shape != lastIrResponseShape)
        {
            irDecayResponse = irStatus.decayEnergy
                ? irStatus.decayEnergy->shapedResponse(irStatus.response, shape) : irStatus.response;
            lastIrResponseShape = shape;
            irDecayDirty = false;
            repaintIrGraph();
        }
    }
    const bool algorithmicGraphVisible = !presetBrowserOpen && !duckView && !designerView && !fxView && isShowing()
        && (!convolutionSelected || (selectedEngine == 2 && hybridAlgorithmicPage));
    if (!algorithmicGraphVisible && algorithmicGraphWasVisible)
    {
        responseWorker.cancel();
        lastResponseRate = 0; // remeasure on return, even when controls did not change
    }
    algorithmicGraphWasVisible = algorithmicGraphVisible;
    if (algorithmicGraphVisible)
    {
        auto settings = processor.getRoomSettings();
        auto shapeSettings = processor.getWetShapeSettings();
        if (!expansefx::reverb::usesShapeTime(shapeSettings.mode))
            shapeSettings.timeSeconds = expansefx::reverb::shapeTimeDefault;
        if (!expansefx::reverb::usesShapeRelease(shapeSettings.mode))
            shapeSettings.releaseSeconds = expansefx::reverb::shapeReleaseDefault;
        if (shapeSettings.mode == expansefx::reverb::ShapeMode::contour)
        {
            const auto alg = processor.getRoomSettings();
            const float blend = selectedEngine == 1 ? 1.0f : selectedEngine == 2
                ? static_cast<float>(hybridDial->slider.getValue() * 0.01) : 0.0f;
            shapeSettings.contourSeconds = expansefx::reverb::contourDuration(alg[0] + 0.001f * alg[2],
                irStatus.response.seconds, blend);
        }
        else
        {
            shapeSettings.curve = expansefx::reverb::shapeCurveDefault;
            shapeSettings.gainDb = expansefx::reverb::shapeGainDefault;
        }
        const int rate = processor.getRoomResponseRate();
        const auto type = processor.getReverbType();
        // Hidden type-specific parameters cannot affect this measurement.
        // Canonicalise the graph request only, never the actual audio state.
        expansefx::reverb::canonicaliseResponseSettings(settings, type);
        const auto space = type == expansefx::reverb::Type::room ? processor.getRoomSpace() : expansefx::reverb::RoomSpace::standard;
        const auto hallSpace = type == expansefx::reverb::Type::hall ? processor.getHallSpace() : expansefx::reverb::HallSpace::concertHall;
        const auto chamberSpace = type == expansefx::reverb::Type::chamber ? processor.getChamberSpace() : expansefx::reverb::ChamberSpace::echoChamber;
        const auto plateSpace = type == expansefx::reverb::Type::plate ? processor.getPlateSpace() : expansefx::reverb::PlateSpace::classic;
        const auto ambienceSpace = type == expansefx::reverb::Type::ambience ? processor.getAmbienceSpace() : expansefx::reverb::AmbienceSpace::natural;
        const auto vintageSpace = type == expansefx::reverb::Type::vintage ? processor.getVintageSpace() : expansefx::reverb::VintageSpace::eighties;
        const auto springSpace = type == expansefx::reverb::Type::spring ? processor.getSpringSpace() : expansefx::reverb::SpringSpace::twinSpring;
        const auto shimmerSpace = type == expansefx::reverb::Type::shimmer ? processor.getShimmerSpace() : expansefx::reverb::ShimmerSpace::classic;
        const auto cloudSpace = type == expansefx::reverb::Type::cloud ? processor.getCloudSpace() : expansefx::reverb::CloudSpace::classic;
        const auto granularSpace = type == expansefx::reverb::Type::granular ? processor.getGranularSpace() : expansefx::reverb::GranularSpace::classic;
        const auto resonatorSpace = type == expansefx::reverb::Type::resonator ? processor.getResonatorSpace() : expansefx::reverb::ResonatorSpace::harmonic;
        responseRequestTicks = juce::jmin(3, responseRequestTicks + 1);
        if (shapeSettings != pendingResponseShape || settings != pendingResponseSettings || rate != pendingResponseRate || type != pendingResponseType || space != pendingResponseSpace || hallSpace != pendingResponseHallSpace || chamberSpace != pendingResponseChamberSpace || plateSpace != pendingResponsePlateSpace || ambienceSpace != pendingResponseAmbienceSpace || vintageSpace != pendingResponseVintageSpace || springSpace != pendingResponseSpringSpace || shimmerSpace != pendingResponseShimmerSpace || cloudSpace != pendingResponseCloudSpace || granularSpace != pendingResponseGranularSpace || resonatorSpace != pendingResponseResonatorSpace)
        {
            pendingResponseShape = shapeSettings; pendingResponseSettings = settings; pendingResponseRate = rate; pendingResponseType = type; pendingResponseSpace = space; pendingResponseHallSpace = hallSpace; pendingResponseChamberSpace = chamberSpace; pendingResponsePlateSpace = plateSpace; pendingResponseAmbienceSpace = ambienceSpace; pendingResponseVintageSpace = vintageSpace; pendingResponseSpringSpace = springSpace; pendingResponseShimmerSpace = shimmerSpace; pendingResponseCloudSpace = cloudSpace; pendingResponseGranularSpace = granularSpace; pendingResponseResonatorSpace = resonatorSpace; responseTicks = 0;
        }
        else responseTicks = juce::jmin(3, responseTicks + 1);
        const bool preview = responseTicks < 3 && lastResponseRate != 0 && rate > 32000;
        const int measurementRate = preview ? juce::jmin(rate, 32000) : rate;
        const bool responseTypeChanged = shapeSettings.mode != lastResponseShape.mode || type != lastResponseType || space != lastResponseSpace || hallSpace != lastResponseHallSpace || chamberSpace != lastResponseChamberSpace || plateSpace != lastResponsePlateSpace || ambienceSpace != lastResponseAmbienceSpace || vintageSpace != lastResponseVintageSpace || springSpace != lastResponseSpringSpace || shimmerSpace != lastResponseShimmerSpace || cloudSpace != lastResponseCloudSpace || granularSpace != lastResponseGranularSpace || resonatorSpace != lastResponseResonatorSpace;
        if ((lastResponseRate == 0 || responseTypeChanged || responseRequestTicks >= 3)
            && (shapeSettings != lastResponseShape || settings != lastResponseSettings || measurementRate != lastResponseRate || preview != lastResponsePreview || type != lastResponseType || space != lastResponseSpace || hallSpace != lastResponseHallSpace || chamberSpace != lastResponseChamberSpace || plateSpace != lastResponsePlateSpace || ambienceSpace != lastResponseAmbienceSpace || vintageSpace != lastResponseVintageSpace || springSpace != lastResponseSpringSpace || shimmerSpace != lastResponseShimmerSpace || cloudSpace != lastResponseCloudSpace || granularSpace != lastResponseGranularSpace || resonatorSpace != lastResponseResonatorSpace))
        {
            lastResponseShape = shapeSettings; lastResponseSettings = settings; lastResponseRate = measurementRate;
            lastResponsePreview = preview; lastResponseType = type; lastResponseSpace = space; lastResponseHallSpace = hallSpace; lastResponseChamberSpace = chamberSpace; lastResponsePlateSpace = plateSpace; lastResponseAmbienceSpace = ambienceSpace; lastResponseVintageSpace = vintageSpace; lastResponseSpringSpace = springSpace; lastResponseShimmerSpace = shimmerSpace; lastResponseCloudSpace = cloudSpace; lastResponseGranularSpace = granularSpace; lastResponseResonatorSpace = resonatorSpace; responseRequestTicks = 0;
            responseWorker.request(settings, measurementRate, preview, type, space, hallSpace, chamberSpace, plateSpace, ambienceSpace, vintageSpace, springSpace, shapeSettings, shimmerSpace, cloudSpace, granularSpace, resonatorSpace);
        }
        if (responseWorker.take(roomResponse) || responseTypeChanged)
        {
            const float scale = juce::jmin(static_cast<float>(getWidth()) / designWidth,
                                            static_cast<float>(getHeight()) / activeDesignHeight());
            const float x = 0.5f * (getWidth() - designWidth * scale);
            const float y = 0.5f * (getHeight() - activeDesignHeight() * scale);
            repaint(juce::Rectangle<float>(18.0f, 62.0f, 250.0f, 170.0f)
                .transformedBy(juce::AffineTransform::scale(scale).translated(x, y)).getSmallestIntegerContainer());
        }
    }

    const auto processorPresetFile = processor.getCurrentPresetFile();
    if (processorPresetFile != currentPresetFile)
    {
        const auto root = ExpanseAudioProcessor::getPresetsDirectory();
        const auto parent = processorPresetFile.getParentDirectory();
        if (processorPresetFile != juce::File()
            && (parent == root || parent.isAChildOf(root)))
        {
            currentPresetFile = processorPresetFile;
            selectedPresetFolder = parent;
        }
        else
            currentPresetFile = juce::File();
        if (presetBrowserOpen)
            rebuildPresetFolderTree();
        else
            updatePresetNavigationDisplay();
    }

    const int currentWidth = getWidth();
    const double currentTheme = themeDial != nullptr
        ? themeDial->slider.getValue() : 50.0;
    if (currentWidth != observedEditorWidth
        || std::abs(currentTheme - observedThemeValue) > 0.0001)
    {
        observedEditorWidth = currentWidth;
        observedThemeValue = currentTheme;
        stableSettingsTicks = 0;
        settingsDirty = true;
    }
    else if (settingsDirty && ++stableSettingsTicks >= 5)
    {
        saveInterfaceSettings();
        stableSettingsTicks = 0;
        settingsDirty = false;
    }
}

void ExpanseAudioProcessorEditor::saveInterfaceSettings() const
{
    const auto directory = ExpanseAudioProcessor::getSettingsDirectory();
    if (! directory.isDirectory() && directory.createDirectory().failed())
        return;
    juce::String text;
    text << "; Expanse interface settings\r\n"
         << "[GUI]\r\n"
         << "SequencerOpen=" << (sequencerOpen ? 1 : 0) << "\r\n"
         << "SequencerAnimate="
         << (sequencerPanel != nullptr && sequencerPanel->getAnimate()
                 ? 1 : 0)
         << "\r\n";
    directory.getChildFile("Settings.ini").replaceWithText(text);
}



