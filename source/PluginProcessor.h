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
#include "SequencerTrigger.h"
#include "ExpanseEnvelope.h"
#include "SharedThemeStore.h"
#include <array>
#include <cstdint>
#include <optional>

class ExpanseAudioProcessor final : public juce::AudioProcessor,
                                    private juce::Timer,
                                    private juce::AudioProcessorValueTreeState::Listener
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
        || (load(masterSequencerEnabled) >= 0.5f && (isSequencerTargetAssigned(expansefx::sequencer::freezeSwitchTargetChoice)
            || isSequencerTargetAssigned(expansefx::sequencer::algorithmicFeedbackTargetChoice)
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
    // Instance-only UI flags: bit 0 = open, bit 1 = ENV, bits 2–3 = bank.
    int getEditorLowerPanelState() const noexcept { return editorLowerPanelState.load(std::memory_order_relaxed); }
    void setEditorLowerPanelState(int state) noexcept
    {
        if (state >= 0 && state < 4 * expansefx::sequencer::bankCount)
            editorLowerPanelState.store(state, std::memory_order_relaxed);
    }
    void saveDefaultZoom() const;
    // Message-thread-only component palette, never serialized with host/preset state.
    expanseTheme::Palette& componentPalette() noexcept { return sharedTheme().palette; }
    juce::File& componentThemeFile() noexcept { return sharedTheme().association; }
    const juce::File& componentThemeSettings() const noexcept { return sharedTheme().settings; }
    void componentThemeChanged() { sharedTheme().changed(); }
    void flushComponentTheme() { sharedTheme().flush(); }
    void serviceComponentTheme(bool forcePoll=false) { sharedTheme().service(forcePoll); }
    std::uint64_t componentThemeRevision() const noexcept { return sharedTheme().revision(); }
    bool isMidiLearnTarget(const juce::String& id) const;
    void nudgeSequencerPattern(bool gates, int displacement, int bank = 0);
    static juce::Array<juce::File> listUserSequences();
    int getSelectedWaveform(int bank = 0) const { const juce::ScopedLock lock(midiStateLock); return selectedWaveforms[static_cast<size_t>(bank)]; }
    juce::File getSelectedUserSequence(int bank = 0) const { const juce::ScopedLock lock(midiStateLock); return selectedUserSequences[static_cast<size_t>(bank)]; }
    void selectWaveform(int index, bool force = false, int bank = 0);
    bool selectUserSequence(const juce::File&, bool force = false, int bank = 0);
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
    struct SequencerDisplaySteps { int sequence; int gate; };
    SequencerDisplaySteps getSequencerDisplaySteps(int bank) const noexcept
    {
        const auto snapshot = sequencerDisplaySteps.load(std::memory_order_relaxed);
        return { static_cast<int>((snapshot >> (6 * bank)) & 63u) - 1,
                 static_cast<int>((snapshot >> 18) & 63u) - 1 };
    }
    int assignedSequencerBank(int targetChoice) const noexcept;
    dca::targetOwnership::DropPlan planSequencerTargetDrop(int targetChoice, int bank) const noexcept;
    bool commitSequencerTargetDrop(int targetChoice, int bank, dca::targetOwnership::Location expectedOwner);
    void randomiseSequencerTargets(int bank);
    void removeSequencerTarget(int bank, int slot);
    bool addEnvelopeTarget(int choice);
    void removeEnvelopeTarget(int slot);
    bool isEnvelopeTargetAssigned(int choice) const noexcept;
    juce::Colour envelopeColour() const noexcept { return expanseTheme::colour(sharedTheme().palette, expanseTheme::envelopeTrace); }
    std::array<std::uint32_t, expansefx::envelope::historySize> envelopeDisplay() const noexcept;
    bool isEnvelopeEffective() const noexcept
    {
        const auto stamp=lastProcessBlockMs.load(std::memory_order_relaxed);
        return !lastCallbackWasBypassed.load(std::memory_order_relaxed) && envEffective.load(std::memory_order_relaxed) && stamp!=0
            && juce::Time::getMillisecondCounter()-stamp<=250u;
    }
    bool isEnvelopeExternalSelected() const noexcept
    {
        const auto stamp = lastProcessBlockMs.load(std::memory_order_relaxed);
        if (stamp == 0 || juce::Time::getMillisecondCounter() - stamp > 250u
            || lastCallbackWasBypassed.load(std::memory_order_relaxed))
            return load(envControls[7]) >= 0.5f;
        return envExternalSelected.load(std::memory_order_relaxed);
    }
    bool isEnvelopeExternalAvailable() const noexcept { return envExternalAvailable.load(std::memory_order_relaxed); }
    juce::Colour sequencerColour(int bank) const noexcept
    { return expanseTheme::colour(sharedTheme().palette, expanseTheme::sequencerRole(bank)); }
    std::optional<float> getSequencerAnimatedNormalised(
        const juce::String& parameterId) const noexcept;
    std::optional<float> getSequencerAnimatedNormalised(int choice) const noexcept;
    struct TargetHighlights
    {
        expansefx::sequencer::TargetLayout::Owners sequencerOwners {};
        std::array<bool, expansefx::sequencer::targets.size()+1> envelopeOwners {};
    };
    TargetHighlights getTargetHighlights() const noexcept;

private:
    static expanseTheme::SharedThemeStore& sharedTheme();
    std::atomic<int> instanceZoom { 100 };
    std::atomic<int> editorLowerPanelState { -1 };
    void initialiseInterfaceState();
    void stripInstanceProperties(juce::ValueTree&);
    void dispatchMidiValue(const juce::String&, int);
    std::array<int, expansefx::sequencer::bankCount> selectedWaveforms { 4, 4, 4 };
    std::array<juce::File, expansefx::sequencer::bankCount> selectedUserSequences;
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
    void parameterChanged(const juce::String&, float) override;
    void updateMidiCapture();
    void writeMidiMappingsToState(juce::ValueTree&) const;
    void restoreMidiMappingsFromState(juce::ValueTree&);
    void notifyMidiMappingChanged();
    static constexpr int stateSchemaVersion = 54;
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
        std::atomic<float>* sequencerDirectionMode = nullptr;
        std::atomic<float>* sequencerBipolar = nullptr;
        std::atomic<float>* sequencerUnipolarNegative = nullptr;
        std::atomic<float>* sequencerAttack = nullptr;
        std::atomic<float>* sequencerRelease = nullptr;
        std::atomic<float>* sequencerPeak = nullptr;
        std::atomic<float>* sequencerMove = nullptr;
        std::atomic<float>* sequencerGateShortLength = nullptr;
        std::atomic<float>* sequencerGateLongLength = nullptr;
        std::atomic<float>* sequencerGateAttack = nullptr;
        std::atomic<float>* sequencerGateRelease = nullptr;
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
        std::array<std::atomic<float>*, expansefx::sequencer::targetSlotCount> sequencerTargetPhase {};
    } raw;
    std::array<ParameterPointers, expansefx::sequencer::bankCount - 1> extraBanks {};
    std::atomic<float>* masterSequencerEnabled = nullptr;
    const ParameterPointers& bankPointers(int bank) const noexcept
    { return bank == 0 ? raw : extraBanks[static_cast<size_t>(bank - 1)]; }

    void bindParameterPointers();
    expansefx::sequencer::TargetLayout sequencerTargetLayout() const noexcept;
    static bool validateSequencerTargetState(const juce::ValueTree&);
    void setSequencerTargetValue(const juce::String& id, float value);
    void setSavedParameterState(const juce::ValueTree&);
    static float load(const std::atomic<float>*) noexcept;
    bool isSequencerTargetAssigned(int targetChoice) const noexcept;
    float applySequencerFrames(int targetChoice, float baseValue,
        const std::array<expansefx::sequencer::ModulationFrame, expansefx::sequencer::bankCount>& frames) const noexcept;

    static float sanitiseSample(float sample, float limit) noexcept;

    using BankClock = dca::sequencerTrigger::Clock;
    dca::sequencerTrigger::MidiPhraseTracker midiPhrases;
    dca::sequencerTrigger::EnvelopeEdges envTriggerEdges;
    std::array<BankClock, expansefx::sequencer::bankCount> bankClocks {};
    // Four six-bit fields (three banks and Gate); zero denotes no active step.
    std::atomic<std::uint32_t> lastProcessBlockMs { 0 };
    std::atomic<bool> lastCallbackWasBypassed { false };
    std::atomic<std::uint32_t> sequencerDisplaySteps { 0 };
    std::array<expansefx::sequencer::ModulationFrame, expansefx::sequencer::bankCount> previousFrames {};
    expansefx::sequencer::GateRouteEnvelopes sequencerGateEnvelopes;
    std::array<juce::RangedAudioParameter*, expansefx::sequencer::targets.size()>
        sequencerTargetParameters {};
    std::array<int, expansefx::sequencer::targets.size()>
        sequencerSelectorChoiceCounts {};
    // Audio-thread state; GUI reads only the atomic graph and status snapshots.
    expansefx::envelope::Detector envDetector;
    std::array<std::atomic<float>*, 8> envControls {};
    std::array<std::atomic<float>*, expansefx::envelope::slotCount> envChoices {}, envDepths {}, envEnabledSlots {};
    std::array<float, expansefx::sequencer::targets.size()+1> envAmounts {};
    std::array<std::atomic<std::uint32_t>, expansefx::envelope::historySize> envHistory {};
    std::atomic<unsigned> envHistoryWrite { 0 };
    std::atomic<bool> envEffective { false }, envExternalAvailable { false }, envExternalSelected { false };
    unsigned envHistoryCounter = 0;
    float envBlockLevel = 0.0f, envDetectedPeak = 0.0f;
    // Audio-thread-only cache; invalidated on processing reset/sample rate change.
    std::array<float, 5> envCoefficientSettings { -1000, -1, -1, -1, -1 };
    float envGain = 1, envAttackCoefficient = 0, envReleaseCoefficient = 0;
    float envHPCoefficient = 0, envLPCoefficient = 0;
    bool envLastExternal = false, envWasActive = false;
    void resetEnvelopeState() noexcept;
    std::atomic<bool> pendingModulationReset { false };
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
    juce::ValueTree factoryParameterState; // Immutable after construction.
    juce::Result completeCompatibleState(juce::ValueTree&, bool hostState);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ExpanseAudioProcessor)
};
