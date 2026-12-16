#pragma once
#include "SortedChoiceAttachment.h"

#include "PluginProcessor.h"
#include "ExpanseRoomResponse.h"
#include "CompactRadioStyle.h"
#include "ComponentThemeEditor.h"
#include <array>
#include <cmath>
#include <functional>

class ExpanseAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                       public juce::DragAndDropContainer,
                                       private juce::Timer,
                                       private juce::ListBoxModel
{
public:
    explicit ExpanseAudioProcessorEditor(ExpanseAudioProcessor&);
    ~ExpanseAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    using SliderAttachment =
        juce::AudioProcessorValueTreeState::SliderAttachment;

    class DetentedSlider final : public juce::Slider
    {
    public:
        std::function<bool()> onSavedStateReset;
        std::function<void()> onInitReset;
        void setCentreDetent(double value, double radius)
        {
            centreDetent = value;
            detentRadius = juce::jmax(0.0, radius);
            centreDetentEnabled = true;
            getProperties().set("hasCentreDetent", true);
            getProperties().set("centreDetentValue", value);
        }
        double snapValue(double attemptedValue, DragMode dragMode) override
        {
            if (centreDetentEnabled && dragMode != notDragging
                && std::abs(attemptedValue - centreDetent) <= detentRadius)
                return centreDetent;
            return attemptedValue;
        }
        void mouseDown(const juce::MouseEvent& event) override
        {
            middleResetGesture = event.mods.isMiddleButtonDown();
            if (middleResetGesture)
            {
                if (isEnabled() && onInitReset != nullptr)
                    onInitReset();
                return;
            }
            // Latch precision for the gesture: changing the native drag
            // sensitivity halfway through an absolute drag would jump the value.
            if (normalDragSensitivity > 0)
                setMouseDragSensitivity(normalDragSensitivity);
            normalDragSensitivity = 0;
            if (event.mods.isLeftButtonDown() && event.mods.isShiftDown())
            {
                normalDragSensitivity = getMouseDragSensitivity();
                setMouseDragSensitivity(normalDragSensitivity * 5);
            }
            juce::Slider::mouseDown(event);
        }
        void mouseDrag(const juce::MouseEvent& event) override
        {
            if (! middleResetGesture)
                juce::Slider::mouseDrag(event);
        }
        void mouseUp(const juce::MouseEvent& event) override
        {
            if (middleResetGesture)
            {
                middleResetGesture = false;
                return;
            }
            juce::Slider::mouseUp(event);
            if (normalDragSensitivity > 0)
            {
                setMouseDragSensitivity(normalDragSensitivity);
                normalDragSensitivity = 0;
            }
        }
        void mouseWheelMove(const juce::MouseEvent& event,
                            const juce::MouseWheelDetails& wheel) override
        {
            // Keep JUCE's native parameter gestures, range mapping and minimum
            // discrete increment; scale only the wheel movement.
            auto adjusted = wheel;
            if (event.mods.isShiftDown())
            {
                adjusted.deltaX *= 0.2f;
                adjusted.deltaY *= 0.2f;
            }
            juce::Slider::mouseWheelMove(event, adjusted);
        }
        void mouseDoubleClick(const juce::MouseEvent& event) override
        {
            if (!event.mods.isLeftButtonDown() || middleResetGesture || event.mods.isMiddleButtonDown() || event.mods.isRightButtonDown())
                return;
            if (onSavedStateReset != nullptr)
            {
                if (onSavedStateReset())
                    return;
                if (onInitReset != nullptr)
                {
                    onInitReset();
                    return;
                }
            }
            juce::Slider::mouseDoubleClick(event);
        }
    private:
        double centreDetent = 0.0;
        double detentRadius = 0.0;
        bool centreDetentEnabled = false;
        bool middleResetGesture = false;
        int normalDragSensitivity = 0;
    };

    class SteppedComboBox final : public juce::ComboBox
    {
    public:
        void mouseWheelMove(const juce::MouseEvent&,
                            const juce::MouseWheelDetails& wheel) override
        {
            if (! isEnabled() || getNumItems() <= 0
                || std::abs(wheel.deltaY) < 0.0001f)
                return;
            const int direction = wheel.deltaY > 0.0f ? -1 : 1;
            const auto now = juce::Time::getMillisecondCounter();
            if (direction == lastWheelDirection
                && now - lastWheelTimeMs < 100u)
                return;
            lastWheelDirection = direction;
            lastWheelTimeMs = now;
            const int current = getSelectedItemIndex();
            const int next = current < 0
                ? (direction > 0 ? 0 : getNumItems() - 1)
                : juce::jlimit(0, getNumItems() - 1, current + direction);
            if (next != getSelectedItemIndex())
                setSelectedItemIndex(next, juce::sendNotificationSync);
        }
    private:
        juce::uint32 lastWheelTimeMs = 0;
        int lastWheelDirection = 0;
    };

    class PresetDisplayLabel final : public juce::Label
    {
    public:
        std::function<void(int)> onStep;
        std::function<void()> onShowMenu;
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseWheelMove(const juce::MouseEvent&,
                            const juce::MouseWheelDetails&) override;
    private:
        juce::uint32 lastWheelTimeMs = 0;
        int lastWheelDirection = 0;
    };

    class PresetListBox final : public juce::ListBox
    {
    public:
        using juce::ListBox::ListBox;
        std::function<bool(int)> onHorizontalStep;
        bool keyPressed(const juce::KeyPress& key) override
        {
            int direction = 0;
            if (key.getKeyCode() == juce::KeyPress::leftKey)
                direction = -1;
            else if (key.getKeyCode() == juce::KeyPress::rightKey)
                direction = 1;
            if (direction != 0 && onHorizontalStep != nullptr
                && onHorizontalStep(direction))
                return true;
            return juce::ListBox::keyPressed(key);
        }
    };

    class ParameterDragLabel final : public juce::Label
    {
    public:
        std::function<juce::String()> parameterIdProvider;
        bool dragHandleOnly = false;
        bool dragHandleRight = false;
        bool headingRightAligned = false;
        void setTargetAppearance(bool assigned, juce::Colour accent);
        void refreshThemeColour();
        void paint(juce::Graphics&) override;
        int requiredHeadingWidth() const;
        void mouseDrag(const juce::MouseEvent&) override;
    private:
        bool targetAssigned = false;
        juce::Colour targetAccent { 0xff34d6c6 };
    };

    struct Dial
    {
        DetentedSlider slider;
        ParameterDragLabel label;
        std::unique_ptr<SliderAttachment> attachment;
        juce::String help;
        juce::String parameterId;
    };

    class SequencerPanel;
    class MidiLearnOverlay;
    class FolderTreeItem;
    class LookAndFeel final : public juce::LookAndFeel_V4, public expanseTheme::PaletteProvider
    {
    public:
        explicit LookAndFeel(bool compactPopupFont = false, bool zoomPopup = false);
        void setThemePalette(const expanseTheme::Palette& palette);
        const expanseTheme::Palette& getThemePalette() const noexcept override { return *componentPalette; }
        juce::Label* createSliderTextBox(juce::Slider&) override;
        void drawLabel(juce::Graphics&, juce::Label&) override;
        void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
        void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
        void drawComboBoxTextWhenNothingSelected(juce::Graphics&, juce::ComboBox&, juce::Label&) override;
        juce::Font getPopupMenuFont() override;
        void getIdealPopupMenuSectionHeaderSizeWithOptions(const juce::String&, int, int&, int&, const juce::PopupMenu::Options&) override;
        juce::Font getComboBoxFont(juce::ComboBox&) override;
        void drawRotarySlider(juce::Graphics&, int, int, int, int,
                              float, float, float, juce::Slider&) override;
        void drawLinearSlider(juce::Graphics&, int, int, int, int,
                              float, float, float,
                              juce::Slider::SliderStyle,
                              juce::Slider&) override;
        void drawToggleButton(juce::Graphics&, juce::ToggleButton&,
                              bool, bool) override;
        void drawPopupMenuItem(juce::Graphics&,
                               const juce::Rectangle<int>&,
                               bool, bool, bool, bool, bool,
                               const juce::String&, const juce::String&,
                               const juce::Drawable*,
                               const juce::Colour*) override;
        void drawPopupMenuBackground(juce::Graphics&, int, int) override;
        void drawPopupMenuSectionHeader(juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
        juce::PopupMenu::Options getOptionsForComboBoxPopupMenu(
            juce::ComboBox&, juce::Label&) override;
        void setPopupBorderColour(juce::Colour colour)
        {
            popupBorderColour = colour;
        }
        void setPopupBorderColourProvider(std::function<juce::Colour()> provider)
        {
            popupBorderColourProvider = std::move(provider);
        }
        juce::Colour getPopupBorderColour() const
        {
            return popupBorderColourProvider ? popupBorderColourProvider() : popupBorderColour;
        }
    private:
        expanseTheme::Palette initialPalette = expanseTheme::factoryPalette();
        const expanseTheme::Palette* componentPalette = &initialPalette;
        juce::Colour popupBorderColour;
        std::function<juce::Colour()> popupBorderColourProvider;
        bool useCompactPopupFont = false;
        bool useZoomPopup = false;
    };

    ExpanseAudioProcessor& processor;
    LookAndFeel lookAndFeel;
    LookAndFeel zoomLookAndFeel { false, true };
    juce::Component content;
    juce::ToggleButton componentThemeButton;
    std::unique_ptr<expanseTheme::ComponentThemeEditor> componentThemeEditor;
    std::vector<std::unique_ptr<Dial>> dials;
    std::array<Dial*, expansefx::reverb::parameters.size()> reverbDials {};
    std::array<Dial*, expansefx::reverb::irShapeParameters.size()> irDials {};
    expansefx::reverb::RoomResponse responseWorker;
    expansefx::reverb::Response roomResponse;
    expansefx::reverb::ShapeSettings pendingResponseShape {}, lastResponseShape {};
    float decayGraphRangeDb = 60.0f; // editor-only vertical zoom
    expansefx::reverb::AlgorithmicSettings lastResponseSettings {}, pendingResponseSettings {};
    bool algorithmicGraphWasVisible = false;
    int lastResponseRate = 0, pendingResponseRate = 0, responseTicks = 0, responseRequestTicks = 3;
    bool lastResponsePreview = false;
    expansefx::reverb::Type lastResponseType = expansefx::reverb::Type::room;
    expansefx::reverb::Type pendingResponseType = expansefx::reverb::Type::room;
    expansefx::reverb::RoomSpace lastResponseSpace = expansefx::reverb::RoomSpace::standard, pendingResponseSpace = expansefx::reverb::RoomSpace::standard;
    expansefx::reverb::HallSpace lastResponseHallSpace = expansefx::reverb::HallSpace::concertHall, pendingResponseHallSpace = expansefx::reverb::HallSpace::concertHall;
    expansefx::reverb::ChamberSpace lastResponseChamberSpace = expansefx::reverb::ChamberSpace::echoChamber, pendingResponseChamberSpace = expansefx::reverb::ChamberSpace::echoChamber;
    expansefx::reverb::PlateSpace lastResponsePlateSpace = expansefx::reverb::PlateSpace::classic, pendingResponsePlateSpace = expansefx::reverb::PlateSpace::classic;
    expansefx::reverb::AmbienceSpace lastResponseAmbienceSpace = expansefx::reverb::AmbienceSpace::natural, pendingResponseAmbienceSpace = expansefx::reverb::AmbienceSpace::natural;
    expansefx::reverb::VintageSpace lastResponseVintageSpace = expansefx::reverb::VintageSpace::eighties, pendingResponseVintageSpace = expansefx::reverb::VintageSpace::eighties;
    expansefx::reverb::SpringSpace lastResponseSpringSpace = expansefx::reverb::SpringSpace::twinSpring, pendingResponseSpringSpace = expansefx::reverb::SpringSpace::twinSpring;
    expansefx::reverb::ShimmerSpace lastResponseShimmerSpace = expansefx::reverb::ShimmerSpace::classic, pendingResponseShimmerSpace = expansefx::reverb::ShimmerSpace::classic;
    expansefx::reverb::CloudSpace lastResponseCloudSpace = expansefx::reverb::CloudSpace::classic, pendingResponseCloudSpace = expansefx::reverb::CloudSpace::classic;
    expansefx::reverb::GranularSpace lastResponseGranularSpace = expansefx::reverb::GranularSpace::classic, pendingResponseGranularSpace = expansefx::reverb::GranularSpace::classic;
    expansefx::reverb::ResonatorSpace lastResponseResonatorSpace = expansefx::reverb::ResonatorSpace::harmonic, pendingResponseResonatorSpace = expansefx::reverb::ResonatorSpace::harmonic;
    Dial* mixDial = nullptr;
    Dial* outputDial = nullptr;
    Dial* themeDial = nullptr;
    Dial* browserMixDial = nullptr;
    std::unique_ptr<juce::Drawable> logoDrawable;
    juce::Rectangle<float> logoVisibleFraction { 0.0f, 0.0f, 1.0f, 1.0f };
    juce::Image backgroundImage;
    juce::Label versionLabel;
    juce::Label logoHitArea;
    juce::Rectangle<float> logoDrawArea() const;
    dca::compactRadio::LedLabelToggle algorithmicEngineButton, convolutionEngineButton;
    dca::compactRadio::LedLabelToggle hybridEngineButton;
    Dial* hybridDial = nullptr;
    Dial* algorithmicFeedbackDial = nullptr;
    Dial* convolutionFeedbackDial = nullptr;
    Dial* freezeTimeDial = nullptr;
    Dial* freezeBufferDial = nullptr;
    dca::compactRadio::LedLabelToggle freezeSyncButton;
    std::unique_ptr<juce::ParameterAttachment> freezeSyncAttachment;
    SteppedComboBox wetShapeBox;
    juce::Label wetShapeLabel;
    Dial* wetShapeTimeDial = nullptr;
    Dial* wetShapeReleaseDial = nullptr;
    juce::Label wetShapeTimeValue, wetShapeReleaseValue;
    Dial* wetShapeCurveDial = nullptr;
    Dial* wetShapeGainDial = nullptr;
    juce::Label wetShapeCurveValue, wetShapeGainValue;
    std::array<Dial*, expansefx::reverb::duckParameters.size()> duckDials {};
    class FreezeGestureButton final : public juce::ToggleButton
    {
    public:
        void setToggleMode(bool toggle)
        {
            if (toggleMode == toggle) return;
            releaseMomentary();
            toggleMode = toggle;
            setClickingTogglesState(toggle);
        }
        void mouseDown(const juce::MouseEvent& event) override
        {
            if (!isEnabled() || !event.mods.isLeftButtonDown()) return;
            releaseMomentary();
            momentaryGesture = false;
            toggleMouseGesture = toggleMode;
            if (!toggleMode)
            {
                momentaryGesture = true;
                momentaryHeld = true;
                setToggleState(true, juce::sendNotificationSync);
                return;
            }
            juce::ToggleButton::mouseDown(event);
        }
        void mouseDrag(const juce::MouseEvent& event) override
        {
            if (toggleMouseGesture) juce::ToggleButton::mouseDrag(event);
        }
        void mouseUp(const juce::MouseEvent& event) override
        {
            if (momentaryGesture)
            {
                momentaryGesture = false;
                releaseMomentary();
                return;
            }
            if (toggleMouseGesture)
            {
                toggleMouseGesture = false;
                juce::ToggleButton::mouseUp(event);
            }
        }
        void releaseMomentary()
        {
            if (!momentaryHeld) return;
            momentaryHeld = false;
            setToggleState(false, juce::sendNotificationSync);
        }
        void checkMomentaryRelease()
        {
            if (momentaryHeld && (!isShowing() || !isEnabled()
                || !juce::ModifierKeys::getCurrentModifiersRealtime().isLeftButtonDown()))
                releaseMomentary();
        }
        void visibilityChanged() override
        {
            if (!isVisible()) releaseMomentary();
            juce::ToggleButton::visibilityChanged();
        }
        void enablementChanged() override
        {
            if (!isEnabled()) releaseMomentary();
            juce::ToggleButton::enablementChanged();
        }
    private:
        bool toggleMode = false;
        bool momentaryGesture = false;
        bool toggleMouseGesture = false;
        bool momentaryHeld = false;
    };
    FreezeGestureButton freezeButton;
    juce::ToggleButton freezeModeButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> freezeAttachment;
    std::unique_ptr<juce::ParameterAttachment> freezeModeAttachment;
    juce::ToggleButton duckViewButton { "DUCK" }, designerViewButton;
    juce::Label duckMeterLabel, duckMeterValue, duckSourceLabel;
    dca::compactRadio::LedLabelToggle duckInternalButton, duckExternalButton;
    std::unique_ptr<juce::ParameterAttachment> duckSourceAttachment;
    bool duckView = false, designerView = false, fxView = false;
    float displayedDuckReduction = 0.0f;
    std::unique_ptr<dca::SortedChoiceAttachment> wetShapeAttachment;
    SteppedComboBox reverbTypeBox, roomSpaceBox, hallSpaceBox, chamberSpaceBox, plateSpaceBox, ambienceSpaceBox, vintageSpaceBox, springSpaceBox, shimmerSpaceBox, cloudSpaceBox, granularSpaceBox, resonatorSpaceBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> reverbTypeAttachment, roomSpaceAttachment, hallSpaceAttachment, chamberSpaceAttachment, plateSpaceAttachment, ambienceSpaceAttachment, vintageSpaceAttachment, springSpaceAttachment, shimmerSpaceAttachment, cloudSpaceAttachment, granularSpaceAttachment, resonatorSpaceAttachment;
    std::unique_ptr<juce::ParameterAttachment> engineAttachment;
    juce::ToggleButton loadIrButton { "A" }, loadIrBButton { "B" }, clearIrButton { "X" }, clearIrBButton { "X" };
    juce::ToggleButton exportIrButton;
    bool hybridAlgorithmicPage = true;
    dca::compactRadio::LedLabelToggle irDecayButton, irWaveformsButton;
    juce::ToggleButton irFxButton { "FX" };
    int irView = 0; // 0: decay, 1: waveforms; FX is an independent panel toggle
    juce::ToggleButton irReverseButton { "REVERSE" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> irReverseAttachment;
    class IrFilenameLabel final : public juce::Label
    {
    public:
        void paint(juce::Graphics& g) override
        {
            g.setColour(findColour(juce::Label::textColourId));
            g.setFont(getFont());
            g.drawText(getText(), getLocalBounds().reduced(2, 0), juce::Justification::centredLeft, true);
        }
    };
    IrFilenameLabel irFileLabelA, irFileLabelB;
    juce::Label irStatusLabel;
    std::unique_ptr<juce::FileChooser> irChooser;
    expansefx::reverb::ConvolutionLoader::Status irStatus;
    expansefx::reverb::Response irDecayResponse;
    expansefx::reverb::ShapeSettings lastIrResponseShape {};
    bool irDecayDirty = true;
    int lastEngineSelection = -1;
    bool lastRoomType = false, lastHallType = false, lastChamberType = false, lastPlateType = false, lastAmbienceType = false, lastVintageType = false, lastSpringType = false, lastShimmerType = false, lastCloudType = false, lastGranularType = false, lastResonatorType = false, lastDesignerType = false;
    void chooseImpulseResponse(bool slotB);
    void chooseIrExport();
    juce::Label reverbTypeLabel, roomSpaceLabel, hallSpaceLabel, chamberSpaceLabel, plateSpaceLabel, ambienceSpaceLabel, vintageSpaceLabel, springSpaceLabel, shimmerSpaceLabel, cloudSpaceLabel, granularSpaceLabel, resonatorSpaceLabel;
    // Keep the larger paint bounds for the glow, but only the visible power
    // circle is interactive. Use the same diameter property as the renderer.
    class BypassToggle final : public juce::ToggleButton
    {
    public:
        bool hitTest(int x, int y) override
        {
            if (!juce::ToggleButton::hitTest(x, y))
                return false;
            const auto centre = getLocalBounds().toFloat().getCentre();
            const float radius = 0.5f * static_cast<float>(
                getProperties().getWithDefault("ledDiameter", 24.0f));
            const float dx = static_cast<float>(x) - centre.x;
            const float dy = static_cast<float>(y) - centre.y;
            return dx * dx + dy * dy <= radius * radius;
        }
    };
    BypassToggle bypassButton;
    std::unique_ptr<juce::ParameterAttachment> bypassAttachment;
    juce::ToggleButton mixLockButton;
    juce::ToggleButton presetBrowserButton;
    juce::ToggleButton previousPresetButton;
    juce::ToggleButton nextPresetButton;
    PresetDisplayLabel currentPresetLabel;
    juce::TreeView presetFolderTree;
    PresetListBox presetList { "Preset list", this };
    juce::Label presetFolderLabel;
    juce::Label presetListLabel;
    juce::ToggleButton presetSaveButton;
    juce::ToggleButton presetSaveAsButton;
    juce::ToggleButton presetOpenFolderButton;
    juce::ToggleButton midiLearnButton;
    juce::ToggleButton randomButton { "!!!" };
    juce::ToggleButton sequencerButton { "SEQ" };
    juce::ToggleButton sequencerPowerButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> sequencerPowerAttachment;
    std::array<std::unique_ptr<SequencerPanel>, expansefx::sequencer::bankCount> sequencerPanels;
    SequencerPanel* sequencerPanel = nullptr;
    std::unique_ptr<MidiLearnOverlay> midiLearnOverlay;
    void setMidiLearnOpen(bool);
    std::unique_ptr<FolderTreeItem> presetFolderRoot;
    std::unique_ptr<juce::FileChooser> presetFileChooser;
    std::unique_ptr<juce::AlertWindow> presetFolderNameWindow;
    std::unique_ptr<juce::AlertWindow> presetOverwriteWindow;
    std::unique_ptr<juce::AlertWindow> presetDeleteWindow;
    juce::Array<juce::File> visiblePresetFiles;
    juce::File selectedPresetFolder;
    juce::File currentPresetFile;
    juce::File copiedPresetFile;
    juce::StringArray favouritePresetPaths;
    class InformationLabel final : public juce::Label
    {
    public:
        void paint(juce::Graphics&) override;
    };
    InformationLabel information;

    static constexpr int designWidth = 926;
    static constexpr int collapsedDesignHeight = 276;
    static constexpr int expandedDesignHeight = 530;
    int activeDesignHeight() const noexcept
    {
        return sequencerOpen ? expandedDesignHeight : collapsedDesignHeight;
    }

    Dial* addDial(const char*, const char*, const char*,
                  bool attachToParameter = true);
    bool restoreDialFromSavedState(Dial&);
    void updateContextSensitiveHelp();
    juce::Colour themeAccent() const;
    juce::Colour colourBarColour() const;
    void refreshComponentTheme();
    void paintPanelSurround(juce::Graphics&, juce::Rectangle<float>, float globalY) const;
    void setPresetBrowserOpen(bool);
    void updatePresetBrowserVisibility();
    void updateShapeControls();
    void rebuildPresetFolderTree();
    void selectPresetFolder(const juce::File&);
    void selectFavouritePresets();
    void refreshPresetList();
    void updatePresetNavigationDisplay();
    void setSequencerOpen(bool);
    void showZoomMenu();
    void setZoomPercent(int);
    void updateZoomLimits();
    void updateSequencerTargetHighlights();
    void updateAnimatedParameterDisplays();
    void randomiseEffectParameters();
    bool handlePresetCursorKey(int direction);
    void stepPreset(int direction);
    void showPresetQuickMenu();
    void loadPresetFile(const juce::File&);
    void loadPresetAtBrowserCell(int row, int column);
    void showPresetContextMenu(const juce::File&, juce::Point<int>);
    void confirmDeletePreset(const juce::File&);
    void showPresetFolderContextMenu(const juce::File&, bool,
                                     juce::Point<int>);
    void copyPreset(const juce::File&);
    void pastePresetIntoFolder(const juce::File&);
    void showCreatePresetFolderDialog(const juce::File&);
    void confirmDeletePresetFolder(const juce::File&);
    juce::Array<juce::File> favouritePresetFiles() const;
    juce::Array<juce::File> navigationPresetFiles() const;
    bool isPresetFavourite(const juce::File&) const;
    void togglePresetFavourite(const juce::File&);
    void loadFavouritePresets();
    void saveFavouritePresets() const;
    void saveCurrentPreset();
    void requestPresetSave(const juce::File&, bool saveAs);
    void writePresetFile(const juce::File&, bool saveAs, bool overwriteConfirmed);
    void showPresetSaveAs();
    int getNumRows() override;
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked(int, const juce::MouseEvent&) override;
    void returnKeyPressed(int) override;
    void selectedRowsChanged(int) override;
    void timerCallback() override;
    void saveInterfaceSettings() const;

    bool zoomReady = false, zoomMenuOpen = false, closingEditor = false;
    bool presetChooserActive = false;
    int observedEditorWidth = designWidth;
    double observedThemeValue = 50.0;
    int stableSettingsTicks = 0;
    bool settingsDirty = false;
    bool restoringLockedMix = false;
    double lockedMixValue = 35.0;
    bool presetBrowserOpen = false;
    bool favouritesViewSelected = false;
    bool sequencerOpen = false;
    bool previousPresetKeyDown = false;
    bool nextPresetKeyDown = false;
    int selectedPresetBrowserColumn = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ExpanseAudioProcessorEditor)
};
