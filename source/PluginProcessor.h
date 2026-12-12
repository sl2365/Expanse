#pragma once

#include <JuceHeader.h>
#include "ExpanseSequencer.h"
#include "ExpanseAlgorithmic.h"
#include "ExpanseWetShape.h"
#include "ExpanseDucking.h"
#include "ExpanseWetFreeze.h"
#include <limits>
#include "ExpanseConvolution.h"
#include "ExpanseConvolutionLevel.h"
#include "ExpanseBranchFeedback.h"
#include "ExpanseGlobalFx.h"
#include "ThemePalette.h"
#include <array>
#include <cstdint>
#include <optional>

class ExpanseAudioProcessor final : public juce::AudioProcessor, private juce::Timer, private juce::AudioProcessorValueTreeState::Listener
{
public:
    ExpanseAudioProcessor();
    ~ExpanseAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // Internal power is an ordinary automatable parameter, not the VST3
    // host bypass flag. JUCE supplies the separate native bypass parameter.
    // Keep CC capture in both audio callbacks, including host bypass.
    // Conservative upper bound for all algorithmic settings, including pre-delay.
    double getTailLengthSeconds() const override { return (load(raw.wetFreeze) >= 0.5f || load(raw.algorithmicFeedback) > 0.0f
        || load(raw.convolutionFeedback) > 0.0f
        || (load(raw.sequencerEnabled) >= 0.5f && (isSequencerTargetAssigned(expansefx::sequencer::algorithmicFeedbackTargetChoice)
            || isSequencerTargetAssigned(expansefx::sequencer::convolutionFeedbackTargetChoice))))
        ? std::numeric_limits<double>::infinity() : 35.0; }
    expansefx::reverb::AlgorithmicSettings getRoomSettings() const noexcept;
    expansefx::reverb::Type getReverbType() const noexcept;
    expansefx::reverb::RoomSpace getRoomSpace() const noexcept;
    expansefx::reverb::HallSpace getHallSpace() const noexcept;
    expansefx::reverb::ChamberSpace getChamberSpace() const noexcept;
    expansefx::reverb::PlateSpace getPlateSpace() const noexcept;
    expansefx::reverb::AmbienceSpace getAmbienceSpace() const noexcept;
    expansefx::reverb::VintageSpace getVintageSpace() const noexcept;
    expansefx::reverb::SpringSpace getSpringSpace() const noexcept;
    expansefx::reverb::ShimmerSpace getShimmerSpace() const noexcept;
    expansefx::reverb::CloudSpace getCloudSpace() const noexcept;
    expansefx::reverb::GranularSpace getGranularSpace() const noexcept;
    expansefx::reverb::ResonatorSpace getResonatorSpace() const noexcept;
    expansefx::reverb::ShapeSettings getWetShapeSettings() const noexcept;
    float getDuckingReductionDb() const noexcept { return duckingReduction.load(std::memory_order_relaxed); }
    int getEngineSelection() const noexcept;
    bool isConvolutionSelected() const noexcept;
    void selectImpulseResponse(const juce::File&, bool slotB);
    static juce::File getImpulseDirectory();
    void setImpulsePreviewVisible(bool visible) noexcept { convolution.setPreviewVisible(visible); }
    expansefx::reverb::ConvolutionLoader::Status getImpulseStatus() const { return convolution.getStatus(); }
    juce::Result exportImpulseResponse(const juce::File& file) { return convolution.requestExport(file); }
    int getRoomResponseRate() const noexcept { return responseRate.load(std::memory_order_relaxed); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // MIDI learn is independent of preset state. All mapping edits and host
    // notifications run on the message thread; audio only captures CC bytes.
    int getInstanceZoom() const noexcept { return instanceZoom.load(); }
    void setInstanceZoom(int value) noexcept { instanceZoom.store(juce::jlimit(75, 300, value)); }
    void saveDefaultZoom() const;
    // Message-thread-only component palette, never serialized with host/preset state.
    expanseTheme::Palette& componentPalette() noexcept { return componentColours; }
    juce::File& componentThemeFile() noexcept { return associatedThemeFile; }
    const juce::File& componentThemeSettings() const noexcept { return themeSettings; }
    bool isSequencerColourLocked() const noexcept { return colourLocked.load(); }
    void toggleSequencerColourLock();
    bool isMidiLearnTarget(const juce::String& id) const;
    void nudgeSequencerPattern(bool gates, int displacement);
    static juce::Array<juce::File> listUserSequences();
    int getSelectedWaveform() const noexcept { return selectedWaveform; }
    juce::File getSelectedUserSequence() const { return selectedUserSequence; }
    void selectWaveform(int index, bool force = false);
    bool selectUserSequence(const juce::File&, bool force = false);
    void armMidiLearn(const juce::String& id);
    void cancelMidiLearn();
    void clearMidiLearn(const juce::String& id);
    int getMidiLearnCC(const juce::String& id) const;
    juce::String getArmedMidiLearn() const
    {
        const juce::ScopedLock lock(midiStateLock);
        return midiArmedId;
    }
    juce::AudioProcessorValueTreeState parameters;
    static juce::AudioProcessorValueTreeState::ParameterLayout
        createParameterLayout();
    static juce::File getDataDirectory();
    static juce::File getSettingsDirectory();
    static juce::File getPresetsDirectory();
    static juce::File getSequencesDirectory();
    juce::Result savePresetToFile(const juce::File&);
    juce::Result loadPresetFromFile(const juce::File&);
    juce::File getCurrentPresetFile() const;
    std::optional<float> getSavedParameterValue(
        const juce::String& parameterId) const;
    int getActiveSequencerStep() const noexcept
    {
        return activeSequencerStep.load(std::memory_order_relaxed);
    }
    std::optional<float> getSequencerAnimatedNormalised(
        const juce::String& parameterId) const noexcept;

private:
    expanseTheme::Palette componentColours = expanseTheme::factoryPalette();
    juce::File associatedThemeFile, themeSettings;
    static constexpr std::array<const char*, 3> colourIds {{ "sequencerHue", "sequencerSaturation", "sequencerLuminance" }};
    std::atomic<int> instanceZoom { 100 };
    std::array<std::atomic<float>, 3> defaultColour {};
    std::array<std::atomic<float>*, 3> colourValues {};
    std::atomic<bool> hasDefaultColour { false }, colourLocked { false }, colourMatches { false }, restoringColour { false };
    void initialiseInterfaceState();
    bool matchesDefaultColour() const noexcept;
    void parameterChanged(const juce::String&, float) override;
    void applyLockedColour(juce::ValueTree&);
    void dispatchMidiValue(const juce::String&, int);
    int selectedWaveform = -1;
    juce::File selectedUserSequence;
    static constexpr int midiCCCount = 120; // Channel-mode CCs 120–127 are reserved.
    std::array<std::atomic<std::uint64_t>, midiCCCount> midiIncoming {};
    // First captured position for a restored mapping, even if several CCs
    // arrive before the first timer update. Published before midiIncoming.
    static_assert(std::atomic<int>::is_always_lock_free, "MIDI capture must be lock-free");
    std::array<std::atomic<int>, midiCCCount> midiFirstValue {};
    std::array<std::uint64_t, midiCCCount> midiConsumed {};
    // Mapping state is per processor instance, never shared on disk. Host state
    // callbacks can run outside the message thread; capture never takes this lock.
    mutable juce::CriticalSection midiStateLock;
    std::array<juce::String, midiCCCount> midiMapping {};
    // The audio producer acknowledges a restore before publishing fresh CCs.
    // Old pending events must not reach newly restored assignments.
    std::atomic<unsigned int> midiCaptureGeneration { 0 };
    std::atomic<unsigned int> midiCaptureAcknowledged { 0 };
    static_assert(std::atomic<unsigned int>::is_always_lock_free, "MIDI capture must be lock-free");
    std::atomic<std::uint64_t> midiLatest { 0 };
    std::atomic<bool> midiCaptureEnabled { false };
    std::uint64_t midiSerial = 0; // Audio thread only.
    std::uint64_t midiArmAfter = 0;
    std::uint64_t midiLastDrained = 0;
    juce::String midiArmedId;
    void captureMidiCC(const juce::MidiBuffer&) noexcept;
    void timerCallback() override;
    void updateMidiCapture();
    void writeMidiMappingsToState(juce::ValueTree&) const;
    void restoreMidiMappingsFromState(juce::ValueTree&);
    void notifyMidiMappingChanged();
    static constexpr int stateSchemaVersion = 51;
    using LinearSmoother = juce::SmoothedValue<
        float, juce::ValueSmoothingTypes::Linear>;

    struct ParameterPointers
    {
        std::array<std::atomic<float>*, expansefx::reverb::parameters.size()> room {};
        std::array<std::atomic<float>*, expansefx::reverb::irShapeParameters.size()> irShape {};
        std::atomic<float>* reverbType = nullptr;
        std::atomic<float>* roomSpace = nullptr;
        std::atomic<float>* hallSpace = nullptr;
        std::atomic<float>* chamberSpace = nullptr;
        std::atomic<float>* plateSpace = nullptr;
        std::atomic<float>* ambienceSpace = nullptr;
        std::atomic<float>* vintageSpace = nullptr;
        std::atomic<float>* springSpace = nullptr;
        std::atomic<float>* shimmerSpace = nullptr;
        std::atomic<float>* cloudSpace = nullptr;
        std::atomic<float>* granularSpace = nullptr;
        std::atomic<float>* resonatorSpace = nullptr;
        std::atomic<float>* reverbEngine = nullptr;
        std::atomic<float>* hybridBalance = nullptr;
        std::atomic<float>* algorithmicFeedback = nullptr;
        std::atomic<float>* convolutionFeedback = nullptr;
        std::atomic<float>* wetFreeze = nullptr;
        std::atomic<float>* wetFreezeTime = nullptr;
        std::atomic<float>* wetFreezeBuffer = nullptr;
        std::atomic<float>* wetFreezeSync = nullptr;
        std::atomic<float>* wetShape = nullptr;
        std::atomic<float>* wetShapeTime = nullptr;
        std::atomic<float>* wetShapeRelease = nullptr;
        std::atomic<float>* wetShapeCurve = nullptr;
        std::atomic<float>* wetShapeGain = nullptr;
        std::array<std::atomic<float>*, expansefx::reverb::duckParameters.size()> duck {};
        std::atomic<float>* duckSource = nullptr;
        std::atomic<float>* mix = nullptr;
        std::atomic<float>* output = nullptr;
        std::atomic<float>* bypass = nullptr;
        std::atomic<float>* sequencerEnabled = nullptr;
        std::atomic<float>* sequencerHostSync = nullptr;
        std::atomic<float>* sequencerRate = nullptr;
        std::atomic<float>* sequencerStart = nullptr;
        std::atomic<float>* sequencerEnd = nullptr;
        std::atomic<float>* sequencerDirection = nullptr;
        std::atomic<float>* sequencerBipolar = nullptr;
        std::atomic<float>* sequencerUnipolarNegative = nullptr;
        std::atomic<float>* sequencerAttack = nullptr;
        std::atomic<float>* sequencerRelease = nullptr;
        std::atomic<float>* sequencerPeak = nullptr;
        std::atomic<float>* sequencerMove = nullptr;
        std::atomic<float>* sequencerGateShortLength = nullptr;
        std::atomic<float>* sequencerGateLongLength = nullptr;
        std::atomic<float>* sequencerGateMode = nullptr;
        std::array<std::atomic<float>*, expansefx::sequencer::stepCount>
            sequencerSteps {};
        std::array<std::atomic<float>*, expansefx::sequencer::stepCount>
            sequencerGateSteps {};
        std::array<std::atomic<float>*, expansefx::sequencer::targetSlotCount>
            sequencerTargets {};
        std::array<std::atomic<float>*, expansefx::sequencer::targetSlotCount>
            sequencerTargetEnabled {};
        std::array<std::atomic<float>*, expansefx::sequencer::targetSlotCount>
            sequencerTargetDepth {};
    } raw;

    void bindParameterPointers();
    void setSavedParameterState(const juce::ValueTree&);
    static float load(const std::atomic<float>*) noexcept;
    bool isSequencerTargetAssigned(int targetChoice) const noexcept;
    float sequencerModulatedValue(
        int targetChoice, float baseValue, float canonicalSequenceValue,
        bool bipolar, bool unipolarNegative,
        const expansefx::sequencer::TargetDepths& targetDepths) const noexcept;

    static float sanitiseSample(float sample, float limit) noexcept;

    std::atomic<int> activeSequencerStep { -1 };
    double sequencerFreePhase = 0.0;
    int sequencerHeldNotes = 0;
    bool sequencerOnceRunning = false;
    float previousSequencerCanonical = 1.0f;
    float sequencerGateGain = 1.0f, gateSmoothing = 1.0f;
    std::array<juce::RangedAudioParameter*, expansefx::sequencer::targets.size()>
        sequencerTargetParameters {};
    mutable std::array<std::atomic<float>, expansefx::sequencer::targets.size()>
        sequencerAnimatedNormalised {};

    double currentSampleRate = 44100.0;
    std::atomic<int> responseRate { 44100 };
    expansefx::reverb::Algorithmic reverb;
    expansefx::reverb::WetShape wetShape;
    expansefx::reverb::WetFreeze wetFreeze;
    expansefx::reverb::FreezeDuration freezeDuration;
    // Generation-tagged message-thread acknowledgement of an audio-thread expiry.
    std::atomic<std::uint32_t> freezeGeneration { 1 }, freezeExpiredGeneration { 0 };
    std::atomic<bool> freezeResetRequested { false };
    expansefx::reverb::WetDucking wetDucking;
    std::atomic<float> duckingReduction { 0.0f };
    expansefx::reverb::ConvolutionLoader convolution;
    expansefx::reverb::ConvolutionLevel convolutionLevel;
    expansefx::reverb::BranchFeedback algorithmicFeedback, convolutionFeedback;
    expansefx::reverb::GlobalFx globalFx;
    void requestImpulseFromState();
    // Active routing: 0 algorithmic, 1 convolution, 2 dry, 3 hybrid.
    int activeEngine = 0;
    bool convolutionAwake = false;
    LinearSmoother engineFade;
    LinearSmoother hybridBalance;
    std::atomic<int> convolutionBlock { 0 };
    std::atomic<double> convolutionRate { 0.0 };
    LinearSmoother mixValue;
    LinearSmoother outputGainValue;
    LinearSmoother bypassValue;

    mutable juce::CriticalSection savedParameterStateLock;
    juce::ValueTree savedParameterState;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ExpanseAudioProcessor)
};
