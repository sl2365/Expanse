#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "InterfaceStateLogic.h"
#include "ExpanseReverbParameters.h"
#include "PresetStateCompatibility.h"
#include <cmath>
#include <algorithm>
#include <charconv>

#if JUCE_WINDOWS
 #include <windows.h>
#endif

namespace
{
float envelopeOnePoleCoefficient(float cutoffHz, double sampleRate) noexcept
{
    const auto safeRate = juce::jmax(1.0, sampleRate);
    const auto safeCutoff = juce::jlimit(
        1.0f, static_cast<float>(safeRate * 0.45), cutoffHz);
    return std::exp(-juce::MathConstants<float>::twoPi * safeCutoff
                    / static_cast<float>(safeRate));
}

namespace ParameterIds
{
constexpr auto mix = "mix";
constexpr auto output = "output";
constexpr auto bypass = "bypass";
}

constexpr float smoothingSeconds = 0.020f;

juce::NormalisableRange<float> smoothEndpointRange(float lo, float hi, float step, float scale)
{
    using namespace expansefx::reverb;
    auto range = juce::NormalisableRange<float>(lo, hi,
        [scale](float start, float end, float n) { return dialTravelFromNormalised(start, end, n, scale); },
        [scale](float start, float end, float v) { return dialTravelToNormalised(start, end, v, scale); },
        [step](float start, float end, float v) { return juce::jlimit(start, end, start + std::round((v - start) / step) * step); });
    range.interval = step;
    return range;
}
juce::AudioParameterFloatAttributes signedBalanceAttributes()
{
    return juce::AudioParameterFloatAttributes().withLabel("%")
        .withStringFromValueFunction([](float v, int) { return juce::String(expansefx::reverb::signedBalance(v), 1); })
        .withValueFromStringFunction([](const juce::String& t) { return expansefx::reverb::storedBalance(t.getFloatValue()); });
}


}

ExpanseAudioProcessor::ExpanseAudioProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "ExpanseParameters", createParameterLayout())
{
    bindParameterPointers();
    sequencerDisplaySteps.store(0, std::memory_order_relaxed);
    for (auto& value : sequencerAnimatedNormalised)
        value.store(-1.0f, std::memory_order_relaxed);
    parameters.state.setProperty("schemaVersion", stateSchemaVersion, nullptr);
    parameters.state.setProperty(expansefx::reverb::irPathProperty, juce::String(), nullptr);
    parameters.state.setProperty(expansefx::reverb::irPathBProperty, juce::String(), nullptr);
    for (int bank = 0; bank < expansefx::sequencer::bankCount; ++bank)
        parameters.state.setProperty("waveform" + juce::String(bank + 1),
            static_cast<int>(expansefx::sequencer::Waveform::sine), nullptr);
    factoryParameterState = parameters.copyState();
    setSavedParameterState(parameters.copyState());
    getSettingsDirectory().createDirectory();
    (void) sharedTheme();
    initialiseInterfaceState();
    setSavedParameterState(parameters.copyState());
    getPresetsDirectory().createDirectory();
    // Create the factory starting point only once. Loading it later resets the
    // current sound; existing user edits to INIT are never overwritten.
    const auto defaultFolder = getPresetsDirectory().getChildFile("Default");
    if (defaultFolder.isDirectory() || defaultFolder.createDirectory().wasOk())
    {
        const auto init = defaultFolder.getChildFile("INIT.expansepreset");
        if (!init.existsAsFile())
            if (const auto xml = factoryParameterState.createXml())
            {
                const juce::TemporaryFile temporary(init);
                if (temporary.getFile().replaceWithText(xml->toString()))
                    temporary.overwriteTargetFileWithTemporary();
            }
    }
    getSequencesDirectory().createDirectory();
    getImpulseDirectory().createDirectory();
    for (auto& event : midiIncoming) event.store(0, std::memory_order_relaxed);
    for (auto& first : midiFirstValue) first.store(0, std::memory_order_relaxed);
    parameters.addParameterListener(expansefx::reverb::freezeId, this);
    updateMidiCapture();
}

ExpanseAudioProcessor::~ExpanseAudioProcessor()
{
    midiCaptureEnabled.store(false, std::memory_order_release);
    stopTimer();
    parameters.removeParameterListener(expansefx::reverb::freezeId, this);
}

void ExpanseAudioProcessor::parameterChanged(const juce::String& changedId, float)
{
    if (changedId == expansefx::reverb::freezeId)
        freezeGeneration.fetch_add(1, std::memory_order_acq_rel);
}

expanseTheme::SharedThemeStore& ExpanseAudioProcessor::sharedTheme()
{
    static expanseTheme::SharedThemeStore theme([] {
        auto directory = getSettingsDirectory();
        if (directory.createDirectory().failed() || !directory.hasWriteAccess())
            directory = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                .getChildFile("Dead Channel Audio").getChildFile(juce::String(JucePlugin_Name) + "_Data")
                .getChildFile("Settings");
        directory.createDirectory();
        return directory;
    }());
    return theme;
}


void ExpanseAudioProcessor::initialiseInterfaceState()
{
    const auto settings = getSettingsDirectory();
    const auto zoomFile = settings.getChildFile("ZoomDefault.txt");
    if (zoomFile.existsAsFile())
    {
        const auto text = zoomFile.loadFileAsString().trim();
        if (text.containsOnly("0123456789") && text.isNotEmpty())
        {
            const int value = text.getIntValue();
            if (value >= 75 && value <= 300) setInstanceZoom(value);
        }
    }

}

void ExpanseAudioProcessor::saveDefaultZoom() const
{
    getSettingsDirectory().getChildFile("ZoomDefault.txt").replaceWithText(juce::String(getInstanceZoom()));
}

void ExpanseAudioProcessor::stripInstanceProperties(juce::ValueTree& state)
{
    // Presets never carry instance-only UI state, even if externally edited.
    state.removeProperty("editorLowerPanelState", nullptr);
    state.removeProperty("instanceZoom", nullptr);

}

namespace
{
bool isSequencerNudge(const juce::String& id)
{
    return expansefx::sequencer::baseId(id) == "sequencerStepNudge" || id == "sequencerGateNudge";
}
}

bool ExpanseAudioProcessor::isMidiLearnTarget(const juce::String& id) const
{
    if (expansefx::sequencer::isTargetAssignmentId(id)) return false;
    return expansefx::sequencer::baseId(id) == "sequencerWaveform" || expansefx::sequencer::baseId(id) == "sequencerUserSequence"
        || isSequencerNudge(id) || parameters.getParameter(id) != nullptr;
}

// Called only on the message thread, by either the editor arrows or MIDI.
void ExpanseAudioProcessor::nudgeSequencerPattern(bool gates, int displacement, int bank)
{
    constexpr int count = expansefx::sequencer::stepCount;
    if (displacement % count == 0) return;
    std::array<juce::RangedAudioParameter*, count> cells {};
    std::array<float, count> values {};
    for (int i = 0; i < count; ++i)
    {
        const auto index = static_cast<std::size_t>(i);
        cells[index] = parameters.getParameter(gates
            ? expansefx::sequencer::gateStepParameterId(i)
            : expansefx::sequencer::stepParameterId(i, bank));
        if (cells[index] == nullptr) return;
        values[index] = cells[index]->convertFrom0to1(cells[index]->getValue());
    }
    for (int i = 0; i < count; ++i)
    {
        auto* p = cells[static_cast<std::size_t>(i)];
        const auto source = static_cast<std::size_t>(
            dca::interfaceState::nudgeSourceIndex(i, displacement, count));
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(values[source]));
        p->endChangeGesture();
    }
}

juce::Array<juce::File> ExpanseAudioProcessor::listUserSequences()
{
    juce::Array<juce::File> files;
    getSequencesDirectory().findChildFiles(files, juce::File::findFiles, false, "*.expanseseq");
    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b)
    { return a.getFileNameWithoutExtension().compareNatural(b.getFileNameWithoutExtension(), true) < 0; });
    return files;
}

void ExpanseAudioProcessor::selectWaveform(int index, bool force, int bank)
{
    const juce::ScopedLock lock(midiStateLock);
    if (!juce::isPositiveAndBelow(index, 14) || (!force && selectedWaveforms[static_cast<size_t>(bank)] == index)) return;
    const bool bipolar = parameters.getRawParameterValue(expansefx::sequencer::bankId("sequencerBipolar", bank))->load() >= 0.5f;
    const auto values = expansefx::sequencer::makeWaveform(static_cast<expansefx::sequencer::Waveform>(index), bipolar);
    for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
        if (auto* p = parameters.getParameter(expansefx::sequencer::stepParameterId(step, bank)))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(values[static_cast<size_t>(step)]));
            p->endChangeGesture();
        }
    selectedWaveforms[static_cast<size_t>(bank)] = index;
    selectedUserSequences[static_cast<size_t>(bank)] = juce::File();
    parameters.state.setProperty("waveform" + juce::String(bank + 1), index, nullptr);
}

bool ExpanseAudioProcessor::selectUserSequence(const juce::File& file, bool force, int bank)
{
    const juce::ScopedLock lock(midiStateLock);
    if (!force && file == selectedUserSequences[static_cast<size_t>(bank)]) return true;
    if (!file.existsAsFile() || file.getParentDirectory() != getSequencesDirectory()) return false;
    const auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || !xml->hasTagName("ExpanseSequence")) return false;
    const auto set = [this](const juce::String& id, double value)
    {
        if (auto* p = parameters.getParameter(id); p != nullptr && std::isfinite(value))
        {
            const auto& range = p->getNormalisableRange();
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(range.start, range.end, static_cast<float>(value))));
            p->endChangeGesture();
        }
    };
    if (xml->hasAttribute("gateShort")) set("sequencerGateShortLength", xml->getDoubleAttribute("gateShort", 0.5));
    if (xml->hasAttribute("gateLong")) set("sequencerGateLongLength", xml->getDoubleAttribute("gateLong", 0.9));
    if (xml->hasAttribute("gateAttack")) set("sequencerGateAttack", xml->getDoubleAttribute("gateAttack", 2.0));
    if (xml->hasAttribute("gateRelease")) set("sequencerGateRelease", xml->getDoubleAttribute("gateRelease", 2.0));
    for (auto* stepElement : xml->getChildWithTagNameIterator("Step"))
    {
        const int step = stepElement->getIntAttribute("index", -1);
        if (!juce::isPositiveAndBelow(step, expansefx::sequencer::stepCount)) continue;
        set(expansefx::sequencer::stepParameterId(step, bank), stepElement->getDoubleAttribute("value", 1.0));
        if (stepElement->hasAttribute("gate")) set(expansefx::sequencer::gateStepParameterId(step), stepElement->getDoubleAttribute("gate", static_cast<int>(expansefx::sequencer::GateStepMode::rest)));
    }
    selectedUserSequences[static_cast<size_t>(bank)] = file;
    selectedWaveforms[static_cast<size_t>(bank)] = -1;
    parameters.state.setProperty("waveform" + juce::String(bank + 1), -1, nullptr);
    return true;
}

void ExpanseAudioProcessor::dispatchMidiValue(const juce::String& id, int value)
{
    if (expansefx::sequencer::isTargetAssignmentId(id)) return;
    const int bank = expansefx::sequencer::bankForId(id);
    const auto base = expansefx::sequencer::baseId(id);
    if (base == "sequencerWaveform") { selectWaveform(dca::interfaceState::ccIndex(value, 14), false, bank); return; }
    if (base == "sequencerUserSequence")
    {
        const auto files = listUserSequences();
        if (!files.isEmpty()) selectUserSequence(files[dca::interfaceState::ccIndex(value, files.size())], false, bank);
        else selectedUserSequences[static_cast<size_t>(bank)] = juce::File();
        return;
    }
    if (auto* p = parameters.getParameter(id))
    {
        const auto snapped = p->convertTo0to1(p->convertFrom0to1(static_cast<float>(value) / 127.0f));
        if (p->getValue() != snapped) p->setValueNotifyingHost(snapped);
    }
}

void ExpanseAudioProcessor::writeMidiMappingsToState(juce::ValueTree& state) const
{
    const juce::ScopedLock lock(midiStateLock);
    // Only the DAW state copy receives this child; it never enters APVTS.
    juce::ValueTree mappings { "MidiLearnMappings" };
    for (int cc = 0; cc < midiCCCount; ++cc)
    {
        const auto& id = midiMapping[static_cast<std::size_t>(cc)];
        if (id.isEmpty()) continue;
        juce::ValueTree entry { "Mapping" };
        entry.setProperty("cc", cc, nullptr);
        entry.setProperty("target", id, nullptr);
        mappings.appendChild(entry, nullptr);
    }
    state.appendChild(mappings, nullptr);
}

void ExpanseAudioProcessor::restoreMidiMappingsFromState(juce::ValueTree& state)
{
    const juce::ScopedLock lock(midiStateLock);
    const auto mappings = state.getChildWithName("MidiLearnMappings");
    // Replace, never merge. A project saved before this feature has no map.
    midiMapping.fill(juce::String());
    if (mappings.isValid())
    {
        for (int i = 0; i < mappings.getNumChildren(); ++i)
        {
            const auto entry = mappings.getChild(i);
            if (!entry.hasType("Mapping")) continue;
            const auto id = entry.getProperty("target").toString();
            const auto ccText = entry.getProperty("cc").toString();
            if (id.isEmpty() || !isMidiLearnTarget(id) || ccText.isEmpty()
                || ccText.length() > 3 || !ccText.containsOnly("0123456789")) continue;
            const int cc = ccText.getIntValue();
            if (cc < 0 || cc >= midiCCCount) continue;
            for (auto& mapped : midiMapping) if (mapped == id) mapped.clear();
            midiMapping[static_cast<std::size_t>(cc)] = id;
        }
    }
    // Strip all instance-only children before replacing the parameter tree.
    for (int i = state.getNumChildren(); --i >= 0;)
        if (state.getChild(i).hasType("MidiLearnMappings"))
            state.removeChild(i, nullptr);
    midiArmedId.clear();
    midiArmAfter = 0;
    midiLastDrained = 0;
    midiConsumed.fill(0);
    midiCaptureGeneration.fetch_add(1, std::memory_order_release);
    updateMidiCapture();
}

void ExpanseAudioProcessor::notifyMidiMappingChanged()
{
    // Mapping edits are non-parameter project changes, even when the learned
    // control value itself does not change. Let the host mark its state dirty.
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

int ExpanseAudioProcessor::getMidiLearnCC(const juce::String& id) const
{
    const juce::ScopedLock lock(midiStateLock);
    if (id.isEmpty()) return -1;
    for (int cc = 0; cc < midiCCCount; ++cc)
        if (midiMapping[static_cast<std::size_t>(cc)] == id) return cc;
    return -1;
}

void ExpanseAudioProcessor::updateMidiCapture()
{
    const bool needed = midiArmedId.isNotEmpty() || std::any_of(midiMapping.begin(), midiMapping.end(),
        [](const juce::String& id) { return id.isNotEmpty(); });
    midiCaptureEnabled.store(needed, std::memory_order_release);
    // Poll the one-shot Freeze acknowledgement even with the editor closed
    // and no MIDI mappings. No message posting or host notification on audio.
    if (!isTimerRunning()) startTimerHz(60);
}

void ExpanseAudioProcessor::armMidiLearn(const juce::String& id)
{
    const juce::ScopedLock lock(midiStateLock);
    if (!isMidiLearnTarget(id)) return;
    midiArmAfter = midiLatest.load(std::memory_order_acquire) >> 14;
    midiArmedId = id;
    updateMidiCapture();
}

void ExpanseAudioProcessor::cancelMidiLearn()
{
    const juce::ScopedLock lock(midiStateLock);
    midiArmedId.clear();
    updateMidiCapture();
}

void ExpanseAudioProcessor::clearMidiLearn(const juce::String& id)
{
    bool changed = false;
    {
        const juce::ScopedLock lock(midiStateLock);
        if (midiArmedId == id) midiArmedId.clear();
        const int cc = getMidiLearnCC(id);
        if (cc >= 0)
        {
            midiMapping[static_cast<std::size_t>(cc)].clear();
            changed = true;
        }
        updateMidiCapture();
    }
    if (changed) notifyMidiMappingChanged();
}

void ExpanseAudioProcessor::captureMidiCC(const juce::MidiBuffer& midi) noexcept
{
    if (!midiCaptureEnabled.load(std::memory_order_acquire)) return;
    const auto generation = midiCaptureGeneration.load(std::memory_order_acquire);
    if (midiCaptureAcknowledged.load(std::memory_order_relaxed) != generation)
    {
        // Only the producer resets its own mailboxes. Preserve the monotonic
        // serial so arming during a state restore also remains well defined.
        for (auto& event : midiIncoming) event.store(0, std::memory_order_relaxed);
        for (auto& first : midiFirstValue) first.store(0, std::memory_order_relaxed);
        midiLatest.store(0, std::memory_order_relaxed);
        midiCaptureAcknowledged.store(generation, std::memory_order_release);
    }
    for (const auto event : midi)
    {
        if (event.numBytes != 3 || (event.data[0] & 0xf0) != 0xb0) continue;
        const int cc = event.data[1] & 0x7f;
        if (cc >= midiCCCount) continue;
        const int value = event.data[2] & 0x7f;
        const auto index = static_cast<std::size_t>(cc);
        if (midiIncoming[index].load(std::memory_order_relaxed) == 0)
            midiFirstValue[index].store(value, std::memory_order_relaxed);
        const auto packed = (++midiSerial << 14) | (static_cast<std::uint64_t>(cc) << 7)
            | static_cast<std::uint64_t>(value);
        midiIncoming[static_cast<std::size_t>(cc)].store(packed, std::memory_order_release);
        midiLatest.store(packed, std::memory_order_release);
    }
}

void ExpanseAudioProcessor::timerCallback()
{
    const auto expired = freezeExpiredGeneration.exchange(0, std::memory_order_acq_rel);
    if (expired != 0 && expired == freezeGeneration.load(std::memory_order_acquire)
        && !freezeResetRequested.load(std::memory_order_acquire) && load(raw.wetFreeze) >= 0.5f)
        if (auto* parameter = parameters.getParameter(expansefx::reverb::freezeId))
            parameter->setValueNotifyingHost(0.0f);
    bool mappingChanged = false;
    {
        const juce::ScopedLock lock(midiStateLock);
        if (midiCaptureAcknowledged.load(std::memory_order_acquire)
            != midiCaptureGeneration.load(std::memory_order_acquire)) return;
        const auto latest = midiLatest.load(std::memory_order_acquire);
        if (latest == midiLastDrained) return;
        midiLastDrained = latest;
        if (midiArmedId.isNotEmpty() && (latest >> 14) > midiArmAfter)
        {
            const auto cc = static_cast<std::size_t>((latest >> 7) & 0x7f);
            if (cc < midiMapping.size())
            {
                for (std::size_t i = 0; i < midiMapping.size(); ++i)
                {
                    if (midiMapping[i] != midiArmedId) continue;
                    midiMapping[i].clear();
                }
                mappingChanged = true;
                midiMapping[cc] = midiArmedId;
                midiArmedId.clear();
                // The learning gesture sets the starting position without moving
                // the pattern. Subsequent messages use their exact signed change.
                if (isSequencerNudge(midiMapping[cc]))
                    midiConsumed[cc] = latest;
                else
                    // Preserve the existing behaviour for absolute controls.
                    dispatchMidiValue(midiMapping[cc], static_cast<int>(latest & 0x7f));
            }
        }
        for (std::size_t cc = 0; cc < midiIncoming.size(); ++cc)
        {
            const auto event = midiIncoming[cc].load(std::memory_order_acquire);
            const auto previous = midiConsumed[cc];
            if (event == previous) continue;
            midiConsumed[cc] = event;
            if (isSequencerNudge(midiMapping[cc]))
            {
                // Absolute differences telescope: intermediate positions can be
                // coalesced without losing any net circular displacement.
                const int before = previous == 0
                    ? midiFirstValue[cc].load(std::memory_order_relaxed)
                    : static_cast<int>(previous & 0x7f);
                const int shift = dca::interfaceState::absoluteNudgeDelta(
                    before, static_cast<int>(event & 0x7f));
                if (shift != 0)
                    nudgeSequencerPattern(midiMapping[cc] == "sequencerGateNudge", shift, expansefx::sequencer::bankForId(midiMapping[cc]));
                continue;
            }
            if (midiMapping[cc].isEmpty()) continue;
            dispatchMidiValue(midiMapping[cc], static_cast<int>(event & 0x7f));
        }
    }
    if (mappingChanged) notifyMidiMappingChanged();
}
juce::File ExpanseAudioProcessor::getDataDirectory()
{
#if JUCE_WINDOWS
    std::array<wchar_t, 32768> modulePath {};
    const auto moduleHandle = static_cast<HMODULE>(
        juce::Process::getCurrentModuleInstanceHandle());
    if (moduleHandle != nullptr)
    {
        const auto pathLength = ::GetModuleFileNameW(
            moduleHandle, modulePath.data(),
            static_cast<DWORD>(modulePath.size()));
        if (pathLength > 0 && pathLength < modulePath.size() - 1)
        {
            const juce::File moduleFile(juce::String(modulePath.data()));
            auto folder = moduleFile.getParentDirectory();
            for (int depth = 0; depth < 6; ++depth)
            {
                if (folder.hasFileExtension(".vst3"))
                    return folder.getParentDirectory().getChildFile(juce::String(JucePlugin_Name) + "_Data");
                const auto parent = folder.getParentDirectory();
                if (parent == folder)
                    break;
                folder = parent;
            }
            return moduleFile.getParentDirectory().getChildFile(juce::String(JucePlugin_Name) + "_Data");
        }
    }
#endif
    return juce::File::getSpecialLocation(juce::File::currentApplicationFile)
        .getParentDirectory().getChildFile(juce::String(JucePlugin_Name) + "_Data");
}

juce::File ExpanseAudioProcessor::getSettingsDirectory()
{
    return getDataDirectory().getChildFile("Settings");
}

juce::File ExpanseAudioProcessor::getPresetsDirectory()
{
    return getDataDirectory().getChildFile("Presets");
}

juce::File ExpanseAudioProcessor::getSequencesDirectory()
{
    return getDataDirectory().getChildFile("Sequences");
}

juce::Result ExpanseAudioProcessor::savePresetToFile(
    const juce::File& presetFile)
{
    if (presetFile == juce::File())
        return juce::Result::fail("No preset file was selected.");

    const auto parent = presetFile.getParentDirectory();
    const auto root = getPresetsDirectory();
    if (parent != root && ! parent.isAChildOf(root))
        return juce::Result::fail(
            "Presets must be saved inside the Expanse Presets folder.");
    if (! parent.isDirectory() && parent.createDirectory().failed())
        return juce::Result::fail("The preset folder could not be created.");

    const juce::ScopedLock lock(midiStateLock);
    auto state = parameters.copyState();
    if (!validateSequencerTargetState(state))
        return juce::Result::fail("Invalid sequencer targets: each parameter may be assigned only once.");
    state.setProperty("schemaVersion", stateSchemaVersion, nullptr);
    state.removeProperty("currentPresetPath", nullptr);
    const auto xml = state.createXml();
    if (xml == nullptr)
        return juce::Result::fail("The plugin state could not be encoded.");

    const juce::TemporaryFile temporaryFile(presetFile);
    if (! temporaryFile.getFile().replaceWithText(xml->toString())
        || ! temporaryFile.overwriteTargetFileWithTemporary())
        return juce::Result::fail("The preset could not be written safely.");

    parameters.state.setProperty(
        "currentPresetPath", presetFile.getFullPathName(), nullptr);
    setSavedParameterState(state);
    return juce::Result::ok();
}

juce::Result ExpanseAudioProcessor::completeCompatibleState(juce::ValueTree& state, bool hostState)
{
    using namespace expansefx::sequencer;
    const auto irA = state.getProperty(expansefx::reverb::irPathProperty, juce::String());
    const auto irB = state.getProperty(expansefx::reverb::irPathBProperty, juce::String());
    const auto result = dca::presetState::complete(state, factoryParameterState, parameters,
        stateSchemaVersion, bankCount, targetSlotCount, static_cast<int>(Waveform::sine),
        [](int schema)
        {
            if (schema == stateSchemaVersion) return static_cast<int>(targets.size());
            if (schema == 53) return 72;
            if (schema == 52) return 68; // Target catalogue before discrete selectors.
            if (schema == 51) return 54; // Verified prior target catalogue.

            return -1;
        },
        isTargetAssignmentId, targetParameterId, juce::Identifier("instanceZoom"), hostState);
    if (result.failed()) return result;
    // Legacy choice 3 stays reserved for old host automation. In saved states
    // migrate it to Forward + Played so the visible Direction list has no Played.
    for (int bank=0; bank<bankCount; ++bank)
    {
        juce::ValueTree dir, mode;
        for (int i=0; i<state.getNumChildren(); ++i)
        {
            auto child=state.getChild(i);
            const auto id=child.getProperty("id").toString();
            if(id==bankId("sequencerDirection",bank)) dir=child;
            if(id==bankId("sequencerDirectionMode",bank)) mode=child;
        }
        if(dir.isValid() && mode.isValid() && static_cast<int>(dir.getProperty("value"))==3)
        {
            dir.setProperty("value",0,nullptr);
            if(static_cast<int>(mode.getProperty("value"))==0) mode.setProperty("value",3,nullptr);
        }
    }
    state.setProperty(expansefx::reverb::irPathProperty, irA, nullptr);
    state.setProperty(expansefx::reverb::irPathBProperty, irB, nullptr);
    return result;
}

juce::Result ExpanseAudioProcessor::loadPresetFromFile(
    const juce::File& presetFile)
{
    if (! presetFile.existsAsFile())
        return juce::Result::fail("The preset file no longer exists.");
    const auto parent = presetFile.getParentDirectory();
    const auto root = getPresetsDirectory();
    if (parent != root && ! parent.isAChildOf(root))
        return juce::Result::fail(
            "Presets must be loaded from the Expanse Presets folder.");

    const auto xml = juce::XmlDocument::parse(presetFile);
    if (xml == nullptr || ! xml->hasTagName("ExpanseParameters"))
        return juce::Result::fail("This is not a Expanse preset.");
    auto restored = juce::ValueTree::fromXml(*xml);
    if (const auto completed = completeCompatibleState(restored, false); completed.failed())
        return completed;

    if (!validateSequencerTargetState(restored))
        return juce::Result::fail("Invalid sequencer targets: each parameter may be assigned only once.");

    restored.removeProperty("currentPresetPath", nullptr);
    for (int i = restored.getNumChildren(); --i >= 0;)
        if (restored.getChild(i).hasType("MidiLearnMappings"))
            restored.removeChild(i, nullptr);
    stripInstanceProperties(restored);
    const juce::ScopedLock lock(midiStateLock);
    setSavedParameterState(restored);
    parameters.replaceState(restored);
    for (int bank = 0; bank < expansefx::sequencer::bankCount; ++bank)
    {
        selectedWaveforms[static_cast<size_t>(bank)] = juce::jlimit(-1, 13, static_cast<int>(restored.getProperty("waveform" + juce::String(bank + 1), 4)));
        selectedUserSequences[static_cast<size_t>(bank)] = juce::File();
    }
    freezeGeneration.fetch_add(1, std::memory_order_acq_rel);
    freezeExpiredGeneration.store(0, std::memory_order_release);
    freezeResetRequested.store(true, std::memory_order_release);
    pendingModulationReset.store(true, std::memory_order_release);
    requestImpulseFromState();
    parameters.state.setProperty(
        "currentPresetPath", presetFile.getFullPathName(), nullptr);
    return juce::Result::ok();
}

juce::File ExpanseAudioProcessor::getCurrentPresetFile() const
{
    const auto path = parameters.state.getProperty(
        "currentPresetPath", juce::String()).toString();
    return path.isEmpty() ? juce::File() : juce::File(path);
}

void ExpanseAudioProcessor::setSavedParameterState(const juce::ValueTree& state)
{
    const juce::ScopedLock lock(savedParameterStateLock);
    savedParameterState = state.createCopy();
    savedParameterState.removeProperty("currentPresetPath", nullptr);
}

std::optional<float> ExpanseAudioProcessor::getSavedParameterValue(
    const juce::String& parameterId) const
{
    const juce::ScopedLock lock(savedParameterStateLock);
    for (int index = 0; index < savedParameterState.getNumChildren(); ++index)
    {
        const auto child = savedParameterState.getChild(index);
        if (child.getProperty("id").toString() != parameterId)
            continue;
        const float value = child.getProperty("value").toString()
            .getFloatValue();
        return std::isfinite(value) ? std::optional<float>(value)
                                    : std::nullopt;
    }
    return std::nullopt;
}

juce::AudioProcessorValueTreeState::ParameterLayout
ExpanseAudioProcessor::createParameterLayout()
{
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;
    using APC = juce::AudioParameterChoice;
    using API = juce::AudioParameterInt;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> layout;

    const auto percentageAttributes = juce::AudioParameterFloatAttributes()
        .withLabel("%");
    const auto targetDepthAttributes = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float value, int)
        {
            return juce::String(juce::roundToInt(value * 100.0f)) + "%";
        })
        .withValueFromStringFunction([](const juce::String& text)
        {
            return text.getFloatValue() * 0.01f;
        });
    const auto targetPhaseAttributes = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float value, int)
        {
            return juce::String(juce::roundToInt(value * 360.0f)) + juce::String::fromUTF8("\xc2\xb0");
        })
        .withValueFromStringFunction([](const juce::String& text)
        {
            return text.getFloatValue() / 360.0f;
        });
    const auto sequencerDepthOffsetAttributes = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float value, int)
        {
            const auto percent = value * 100.0f;
            return std::abs(percent) < 0.05f
                ? juce::String("0%")
                : juce::String(percent, 1) + "%";
        })
        .withValueFromStringFunction([](const juce::String& text)
        {
            return text.getFloatValue() * 0.01f;
        });
    auto outputRange = juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f);
    outputRange.setSkewForCentre(0.0f);

    for (const auto& spec : expansefx::reverb::parameters)
    {
        auto range = juce::NormalisableRange<float>(spec.minimum, spec.maximum, spec.interval);
        range.setSkewForCentre(spec.centre);
        const juce::String id(spec.id);
        if (id == "reverbTime") range = smoothEndpointRange(spec.minimum, spec.maximum, spec.interval, 0.5f);
        if (id == "reverbLowCut") range = smoothEndpointRange(spec.minimum, spec.maximum, spec.interval, 30.0f);
        if (id == "reverbBalance")
        {
            layout.push_back(std::make_unique<APF>(juce::ParameterID(spec.id, 1), spec.name, range, spec.initial, signedBalanceAttributes()));
            continue;
        }
        const bool cutControl = juce::String(spec.id) == "reverbLowCut" || juce::String(spec.id) == "reverbHighCut"
            || juce::String(spec.id) == "reverbModDepth";
        const auto attributes = juce::AudioParameterFloatAttributes()
            .withLabel(spec.unit)
            .withStringFromValueFunction([decimals = spec.decimals, cutControl, off = spec.initial](float value, int)
            {
                if (cutControl && value == off) return juce::String("Off");
                return juce::String(value, decimals);
            })
            .withValueFromStringFunction([cutControl, off = spec.initial](const juce::String& text)
            {
                return cutControl && text.trim().equalsIgnoreCase("Off") ? off : text.getFloatValue();
            });
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(spec.id, 1), spec.name, range, spec.initial, attributes));
    }
    for (std::size_t index = 0; index < expansefx::reverb::irDiffusionIndex; ++index)
    {
        const auto& spec = expansefx::reverb::irShapeParameters[index];
        if (index == expansefx::reverb::retiredFxModeIndex) continue;
        auto range = juce::NormalisableRange<float>(spec.minimum, spec.maximum, spec.interval);
        // BITS is a linear sequence of 4..24 and OFF (25): equal angular steps.
        if (juce::String(spec.id) != "irBits") range.setSkewForCentre(spec.centre);
        if (juce::String(spec.id) == "irLowCut") range = smoothEndpointRange(spec.minimum, spec.maximum, spec.interval, 30.0f);
        if (juce::String(spec.id) == "irBlend")
        {
            layout.push_back(std::make_unique<APF>(juce::ParameterID(spec.id, 1), spec.name, range, spec.initial, signedBalanceAttributes()));
            continue;
        }
        if (juce::String(spec.id) == "irBits")
        {
            layout.push_back(std::make_unique<APF>(juce::ParameterID(spec.id, 1), spec.name, range, spec.initial,
                juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction([](float value, int)
                    { return value >= expansefx::reverb::irBitsOff ? juce::String("OFF") : juce::String(value, 0) + " bit"; })
                    .withValueFromStringFunction([](const juce::String& text)
                    { return text.trim().equalsIgnoreCase("OFF") ? expansefx::reverb::irBitsOff : text.getFloatValue(); })));
            continue;
        }
        layout.push_back(std::make_unique<APF>(juce::ParameterID(spec.id, 1), spec.name, range, spec.initial,
            juce::AudioParameterFloatAttributes().withLabel(spec.unit)
                .withStringFromValueFunction([decimals = spec.decimals, unit = juce::String(spec.unit)](float value, int)
                { return unit.isEmpty() ? juce::String(value >= 0.5f ? "On" : "Off") : juce::String(value, decimals); })
                .withValueFromStringFunction([unit = juce::String(spec.unit)](const juce::String& text)
                { return unit.isEmpty() && text.trim().equalsIgnoreCase("On") ? 1.0f : text.getFloatValue(); })));
    }
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID(ParameterIds::mix, 1), "Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 35.0f,
        signedBalanceAttributes()));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID(ParameterIds::output, 1), "Output", outputRange,
        0.0f, juce::AudioParameterFloatAttributes().withLabel("dB")));
    layout.push_back(std::make_unique<APB>(
        juce::ParameterID(ParameterIds::bypass, 1), "Internal Bypass", false));

    layout.push_back(std::make_unique<APB>(juce::ParameterID("sequencerMasterEnabled", 1), "Sequencer Master Enabled", true));
    const auto defaultSteps = expansefx::sequencer::makeWaveform(expansefx::sequencer::Waveform::sine, false);
    for (int bank = 0; bank < expansefx::sequencer::bankCount; ++bank)
    {
        const auto bankName = "SEQ " + juce::String(bank + 1);
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerEnabled", bank), 1), bankName + " Enabled", bank == 0));
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerHostSync", bank), 1), bankName + " Host Sync", true));
        layout.push_back(std::make_unique<APC>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerRate", bank), 1), bankName + " Rate",
            juce::StringArray { "1/128", "1/64T", "1/64", "1/32T", "1/32",
                "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2T",
                "1/2", "1/1" }, 6));
        layout.push_back(std::make_unique<API>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerStart", bank), 1), bankName + " Start", 1,
            expansefx::sequencer::stepCount - 1, 1));
        layout.push_back(std::make_unique<API>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerEnd", bank), 1), bankName + " End", 2,
            expansefx::sequencer::stepCount, expansefx::sequencer::stepCount));
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerRangeLink", bank), 1),
            bankName + " Range Link", false));
        layout.push_back(std::make_unique<APC>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerDirection", bank), 1), bankName + " Direction",
            juce::StringArray { "Forward", "Bounce", "Reverse", "Played (Legacy)", "Random", "Once" },
            0));
        layout.push_back(std::make_unique<APC>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerDirectionMode", bank), 1), bankName + " Direction Mode",
            juce::StringArray { "Normal", "Env Played", "Env Step", "Played", "Step" }, 0));
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerBipolar", bank), 1), bankName + " Bipolar", false));
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerUnipolarNegative", bank), 1),
            bankName + " Unipolar Negative", false));
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerAttack", bank), 1), bankName + " Attack",
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f,
            targetDepthAttributes));
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerRelease", bank), 1), bankName + " Release",
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f,
            targetDepthAttributes));
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerPeak", bank), 1), bankName + " Depth",
            juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f,
            sequencerDepthOffsetAttributes));
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(expansefx::sequencer::bankId("sequencerMove", bank), 1), bankName + " Offset",
            juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f,
            sequencerDepthOffsetAttributes));
        for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
            layout.push_back(std::make_unique<APF>(
                juce::ParameterID(expansefx::sequencer::stepParameterId(step, bank), 1),
                bankName + " Step " + juce::String(step + 1),
                juce::NormalisableRange<float>(0.0f, 1.0f, 0.0001f), defaultSteps[static_cast<size_t>(step)]));

        juce::StringArray targetNames { "None" };
        for (const auto& target : expansefx::sequencer::targets)
            targetNames.add(target.displayName);
        for (int slot = 0; slot < expansefx::sequencer::targetSlotCount; ++slot)
        {
            layout.push_back(std::make_unique<APC>(
                juce::ParameterID(expansefx::sequencer::targetParameterId(slot, bank), 1),
                bankName + " Target " + juce::String(slot + 1), targetNames, 0,
                juce::AudioParameterChoiceAttributes().withAutomatable(false)));
            layout.push_back(std::make_unique<APB>(
                juce::ParameterID(
                    expansefx::sequencer::targetEnabledParameterId(slot, bank), 1),
                bankName + " Target " + juce::String(slot + 1) + " Enabled", true));
            layout.push_back(std::make_unique<APF>(
                juce::ParameterID(
                    expansefx::sequencer::targetDepthParameterId(slot, bank), 1),
                bankName + " Target " + juce::String(slot + 1) + " Depth",
                juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 1.0f,
                targetDepthAttributes));
            layout.push_back(std::make_unique<APF>(
                juce::ParameterID(expansefx::sequencer::targetPhaseParameterId(slot, bank), 1),
                bankName + " Target " + juce::String(slot + 1) + " Phase",
                juce::NormalisableRange<float>(0.0f, 1.0f, 1.0f / 360.0f), 0.0f,
                targetPhaseAttributes));
        }

    }

    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerGateShortLength", 1),
        "Sequencer Gate Short Length",
        juce::NormalisableRange<float>(0.10f, 0.60f, 0.01f), 0.50f,
        targetDepthAttributes));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerGateLongLength", 1),
        "Sequencer Gate Long Length",
        juce::NormalisableRange<float>(0.65f, 0.95f, 0.01f), 0.90f,
        targetDepthAttributes));
    for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
        layout.push_back(std::make_unique<APC>(
            juce::ParameterID(expansefx::sequencer::gateStepParameterId(step), 1),
            "Sequencer Gate Step " + juce::String(step + 1),
            juce::StringArray { "Off", "Short", "Long", "Rest" },
            static_cast<int>(expansefx::sequencer::GateStepMode::rest)));
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID("sequencerGateMode", 1), "Sequencer Gate Mode",
        juce::StringArray { "Input", "Effect", "Output", "Off" }, 0));

    juce::StringArray reverbTypes;
    for (const auto* name : expansefx::reverb::typeNames) reverbTypes.add(name);
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::typeParameterId, 1), "Reverb Type",
        reverbTypes, static_cast<int>(expansefx::reverb::Type::room)));
    juce::StringArray roomSpaces;
    for (const auto* name : expansefx::reverb::roomSpaceNames) roomSpaces.add(name);
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::roomSpaceParameterId, 1), "Room Space",
        roomSpaces, static_cast<int>(expansefx::reverb::RoomSpace::standard)));
    juce::StringArray hallSpaces;
    for (const auto* name : expansefx::reverb::hallSpaceNames) hallSpaces.add(name);
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::hallSpaceParameterId, 1), "Hall Space",
        hallSpaces, static_cast<int>(expansefx::reverb::HallSpace::concertHall)));
    juce::StringArray chamberSpaces;
    for (const auto* name : expansefx::reverb::chamberSpaceNames) chamberSpaces.add(name);
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::chamberSpaceParameterId, 1), "Chamber Space",
        chamberSpaces, static_cast<int>(expansefx::reverb::ChamberSpace::echoChamber)));
    juce::StringArray plateSpaces;
    for (const auto* name : expansefx::reverb::plateSpaceNames) plateSpaces.add(name);
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::plateSpaceParameterId, 1), "Plate Space",
        plateSpaces, static_cast<int>(expansefx::reverb::PlateSpace::classic)));
    juce::StringArray ambienceSpaces;
    for (const auto* name : expansefx::reverb::ambienceSpaceNames) ambienceSpaces.add(name);
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::ambienceSpaceParameterId, 1), "Ambience Space",
        ambienceSpaces, static_cast<int>(expansefx::reverb::AmbienceSpace::natural)));
    juce::StringArray vintageSpaces;
    for (const auto* name : expansefx::reverb::vintageSpaceNames) vintageSpaces.add(name);
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::vintageSpaceParameterId, 1), "Vintage Space",
        vintageSpaces, static_cast<int>(expansefx::reverb::VintageSpace::eighties)));
    juce::StringArray springSpaces;
    for (const auto* name : expansefx::reverb::springSpaceNames) springSpaces.add(name);
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::springSpaceParameterId, 1), "Spring Space",
        springSpaces, static_cast<int>(expansefx::reverb::SpringSpace::twinSpring)));
    juce::StringArray shimmerSpaces;
    for (const auto* name : expansefx::reverb::shimmerSpaceNames) shimmerSpaces.add(name);
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::shimmerSpaceParameterId, 1), "Shimmer Space",
        shimmerSpaces, static_cast<int>(expansefx::reverb::ShimmerSpace::classic)));
    juce::StringArray cloudSpaces;
    for (const auto* name : expansefx::reverb::cloudSpaceNames) cloudSpaces.add(name);
    layout.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(expansefx::reverb::cloudSpaceParameterId, 1), "Cloud Space",
        cloudSpaces, static_cast<int>(expansefx::reverb::CloudSpace::classic)));
    juce::StringArray granularSpaces;
    for (const auto* name : expansefx::reverb::granularSpaceNames) granularSpaces.add(name);
    layout.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(expansefx::reverb::granularSpaceParameterId, 1), "Granular Space",
        granularSpaces, static_cast<int>(expansefx::reverb::GranularSpace::classic)));
    juce::StringArray resonatorSpaces;
    for (const auto* name : expansefx::reverb::resonatorSpaceNames) resonatorSpaces.add(name);
    layout.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(expansefx::reverb::resonatorSpaceParameterId, 1), "Resonator Space",
        resonatorSpaces, static_cast<int>(expansefx::reverb::ResonatorSpace::harmonic)));

    layout.push_back(std::make_unique<APC>(
        juce::ParameterID(expansefx::reverb::engineParameterId, 1), "Reverb Engine",
        juce::StringArray { "Algorithmic", "Convolution", "Hybrid" }, 0));
    layout.push_back(std::make_unique<APF>(juce::ParameterID("hybridBalance", 1), "Hybrid Balance",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 50.0f, signedBalanceAttributes()));
    juce::StringArray wetShapes;
    for (const auto* name : expansefx::reverb::shapeNames) wetShapes.add(name);
    layout.push_back(std::make_unique<APC>(juce::ParameterID(expansefx::reverb::shapeModeId, 1), "Reverb Shape", wetShapes, static_cast<int>(expansefx::reverb::ShapeMode::natural)));
    using namespace expansefx::reverb;
    auto shapeRange = juce::NormalisableRange<float>(shapeTimeMin, shapeTimeMax,
        shapeTimeFromNormalised, shapeTimeToNormalised, snapShapeTime);
    shapeRange.interval = shapeTimeStep;
    const auto shapeTimeAttributes = juce::AudioParameterFloatAttributes()
        .withStringFromValueFunction([](float value, int)
        {
            return value < 1.0f ? juce::String(juce::roundToInt(value * 1000.0f)) + " ms"
                                : juce::String(value, 3) + " s";
        })
        .withValueFromStringFunction([](const juce::String& text)
        {
            return text.trim().endsWithIgnoreCase("ms") ? text.getFloatValue() * 0.001f : text.getFloatValue();
        });
    layout.push_back(std::make_unique<APF>(juce::ParameterID(shapeTimeId, 1), "Shape Time", shapeRange, shapeTimeDefault, shapeTimeAttributes));
    layout.push_back(std::make_unique<APF>(juce::ParameterID(shapeReleaseId, 1), "Shape Release", shapeRange, shapeReleaseDefault, shapeTimeAttributes));
    for (const auto& spec : duckParameters)
    {
        auto range = juce::NormalisableRange<float>(spec.minimum, spec.maximum, spec.interval);
        range.setSkewForCentre(spec.centre);
        const auto attributes = juce::AudioParameterFloatAttributes()
            .withLabel(spec.unit)
            .withStringFromValueFunction([decimals = spec.decimals](float value, int) { return juce::String(value, decimals); })
            .withValueFromStringFunction([](const juce::String& text) { return text.getFloatValue(); });
        layout.push_back(std::make_unique<APF>(juce::ParameterID(spec.id, 1), spec.name, range, spec.initial, attributes));
    }
    layout.push_back(std::make_unique<APB>(juce::ParameterID(freezeId, 1), "Freeze", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID(freezeModeId, 1), "Freeze Toggle Mode", false));
    // Append the new choice without changing any existing parameter ID/order.
    layout.push_back(std::make_unique<APC>(juce::ParameterID(duckSourceId, 1), "Ducking Source",
        juce::StringArray { "Internal", "External" }, 0));
    // Append optional IR edits after all existing host parameters.
    for (std::size_t index = expansefx::reverb::irDiffusionIndex; index < expansefx::reverb::irShapeParameters.size(); ++index)
    {
        const auto& spec = expansefx::reverb::irShapeParameters[index];
        layout.push_back(std::make_unique<APF>(juce::ParameterID(spec.id, 1), spec.name,
            juce::NormalisableRange<float>(spec.minimum, spec.maximum, spec.interval), spec.initial,
            index == irEarlyLateIndex ? signedBalanceAttributes() : juce::AudioParameterFloatAttributes().withLabel(spec.unit)));
    }
    auto freezeRange = smoothEndpointRange(0.0f, freezeTimeMax, 0.1f, 1.5f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID(freezeTimeId, 1), "Freeze Time", freezeRange, 0.0f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([](float value, int) { return value <= 0.0f ? juce::String("INF") : juce::String(value, 1) + " s"; })
            .withValueFromStringFunction([](const juce::String& text) { return text.trim().equalsIgnoreCase("INF") ? 0.0f : text.getFloatValue(); })));
    auto bufferRange = juce::NormalisableRange<float>(freezeBufferMin, freezeBufferMax, 1.0f);
    bufferRange.setSkewForCentre(200.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID(freezeBufferId, 1), "Freeze Buffer", bufferRange, freezeBufferMax,
        juce::AudioParameterFloatAttributes().withLabel("ms")));
    layout.push_back(std::make_unique<APB>(juce::ParameterID(freezeSyncId, 1), "Freeze Sync", false));
    layout.push_back(std::make_unique<APF>(juce::ParameterID(shapeCurveId, 1), "Shape Curve",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), shapeCurveDefault, percentageAttributes));
    auto contourGainRange = juce::NormalisableRange<float>(shapeGainMin, shapeGainMax, 0.1f);
    contourGainRange.setSkewForCentre(0.0f);
    layout.push_back(std::make_unique<APF>(juce::ParameterID(shapeGainId, 1), "Shape Gain",
        contourGainRange, shapeGainDefault, juce::AudioParameterFloatAttributes().withLabel("dB")));
    for (const auto& spec : { std::pair<const char*, const char*>{"algorithmicFeedback", "Algorithmic Feedback"},
                              std::pair<const char*, const char*>{"convolutionFeedback", "Convolution Feedback"} })
        layout.push_back(std::make_unique<APF>(juce::ParameterID(spec.first, 1), spec.second,
            juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f, percentageAttributes));
    const auto gateTimeAttributes = juce::AudioParameterFloatAttributes()
        .withLabel("ms")
        .withStringFromValueFunction([](float value, int) { return juce::String(value, 1) + " ms"; })
        .withValueFromStringFunction([](const juce::String& text) { return text.getFloatValue(); });
    for (const auto* id : { "sequencerGateAttack", "sequencerGateRelease" })
        layout.push_back(std::make_unique<APF>(juce::ParameterID(id, 1),
            juce::String(id) == "sequencerGateAttack" ? "Gate Attack" : "Gate Release",
            juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 2.0f, gateTimeAttributes));

    // Envelope follower is independent of the three sequencer banks and Gate.
    const auto envFloat = [&](const char* id, const char* name, float lo, float hi, float interval, float def,
                              const char* unit, int decimals, bool skew)
    {
        auto range = juce::NormalisableRange<float>(lo, hi, interval);
        if (skew) range.setSkewForCentre(std::sqrt(lo * hi));
        const juce::String suffix(unit);
        auto attrs = juce::AudioParameterFloatAttributes().withLabel(suffix)
            .withStringFromValueFunction([suffix, decimals](float v, int) { return juce::String(v, v==0.0f?0:decimals) + suffix; })
            .withValueFromStringFunction([](const juce::String& text) { return text.getFloatValue(); });
        layout.push_back(std::make_unique<APF>(juce::ParameterID(id, 1), name, range, def, attrs));
    };
    envFloat("envSensitivity", "Envelope Sensitivity", -24, 24, 0.1f, 0, " dB", 1, false);
    envFloat("envAttack", "Envelope Attack", 1, 500, 0.1f, 10, " ms", 1, true);
    envFloat("envRelease", "Envelope Release", 1, 2000, 0.1f, 80, " ms", 1, true);
    envFloat("envHP", "Envelope Detection HP", 20, 20000, 1, 20, " Hz", 0, true);
    envFloat("envLP", "Envelope Detection LP", 20, 20000, 1, 20000, " Hz", 0, true);
    envFloat("envDepth", "Envelope Depth", -100, 100, 0.1f, 100, "%", 1, false);
    layout.push_back(std::make_unique<APB>(juce::ParameterID("envEnabled", 1), "Envelope On", false));
    layout.push_back(std::make_unique<APB>(juce::ParameterID("envExternal", 1), "Envelope External", false));
    juce::StringArray envTargetNames { "None" };
    for (int choice = 1; choice <= static_cast<int>(expansefx::sequencer::targets.size()); ++choice)
        envTargetNames.add(expansefx::sequencer::targetName(choice));
    for (int slot = 0; slot < expansefx::envelope::slotCount; ++slot)
    {
        using namespace expansefx::sequencer;
        layout.push_back(std::make_unique<APC>(juce::ParameterID(envTargetId(slot), 1),
            "Envelope Target " + juce::String(slot+1), envTargetNames, 0,
            juce::AudioParameterChoiceAttributes().withAutomatable(false)));
        layout.push_back(std::make_unique<APB>(juce::ParameterID(envTargetEnabledId(slot), 1),
            "Envelope Target " + juce::String(slot+1) + " Enabled", true));
        layout.push_back(std::make_unique<APF>(juce::ParameterID(envTargetDepthId(slot), 1),
            "Envelope Target " + juce::String(slot+1) + " Depth",
            juce::NormalisableRange<float>(0, 1, 0.0005f), 1.0f,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction([](float v, int) { return juce::String(v*200.0f-100.0f, v==0.5f?0:1)+"%"; })
                .withValueFromStringFunction([](const juce::String& v) { return (v.getFloatValue()+100.0f)/200.0f; })));
    }
    return { layout.begin(), layout.end() };
}

void ExpanseAudioProcessor::bindParameterPointers()
{
    const auto bind = [this](const juce::String& id)
    {
        auto* value = parameters.getRawParameterValue(id);
        jassert(value != nullptr);
        return value;
    };
    for (std::size_t i = 0; i < raw.room.size(); ++i)
        raw.room[i] = bind(expansefx::reverb::parameters[i].id);
    raw.reverbType = bind(expansefx::reverb::typeParameterId);
    raw.roomSpace = bind(expansefx::reverb::roomSpaceParameterId);
    raw.hallSpace = bind(expansefx::reverb::hallSpaceParameterId);
    raw.chamberSpace = bind(expansefx::reverb::chamberSpaceParameterId);
    raw.plateSpace = bind(expansefx::reverb::plateSpaceParameterId);
    raw.ambienceSpace = bind(expansefx::reverb::ambienceSpaceParameterId);
    raw.vintageSpace = bind(expansefx::reverb::vintageSpaceParameterId);
    raw.springSpace = bind(expansefx::reverb::springSpaceParameterId);
    raw.shimmerSpace = bind(expansefx::reverb::shimmerSpaceParameterId);
    raw.cloudSpace = bind(expansefx::reverb::cloudSpaceParameterId);
    raw.granularSpace = bind(expansefx::reverb::granularSpaceParameterId);
    raw.resonatorSpace = bind(expansefx::reverb::resonatorSpaceParameterId);
    raw.reverbEngine = bind(expansefx::reverb::engineParameterId);
    raw.hybridBalance = bind("hybridBalance");
    raw.algorithmicFeedback = bind("algorithmicFeedback");
    raw.convolutionFeedback = bind("convolutionFeedback");
    raw.wetFreeze = bind(expansefx::reverb::freezeId);
    raw.wetFreezeTime = bind(expansefx::reverb::freezeTimeId);
    raw.wetFreezeBuffer = bind(expansefx::reverb::freezeBufferId);
    raw.wetFreezeSync = bind(expansefx::reverb::freezeSyncId);
    raw.wetShape = bind(expansefx::reverb::shapeModeId);
    raw.wetShapeTime = bind(expansefx::reverb::shapeTimeId);
    raw.wetShapeRelease = bind(expansefx::reverb::shapeReleaseId);
    raw.wetShapeCurve = bind(expansefx::reverb::shapeCurveId);
    raw.wetShapeGain = bind(expansefx::reverb::shapeGainId);
    for (std::size_t i = 0; i < raw.duck.size(); ++i)
        raw.duck[i] = bind(expansefx::reverb::duckParameters[i].id);
    raw.duckSource = bind(expansefx::reverb::duckSourceId);
    for (std::size_t i = 0; i < raw.irShape.size(); ++i)
        if (i != expansefx::reverb::retiredFxModeIndex)
            raw.irShape[i] = bind(expansefx::reverb::irShapeParameters[i].id);
    convolution.bindShape(raw.irShape, raw.reverbEngine);
    raw.mix = bind(ParameterIds::mix);
    raw.output = bind(ParameterIds::output);
    raw.bypass = bind(ParameterIds::bypass);
    masterSequencerEnabled = bind("sequencerMasterEnabled");
    for (int bank = 0; bank < expansefx::sequencer::bankCount; ++bank)
    {
        auto& bankRaw = bank == 0 ? raw : extraBanks[static_cast<size_t>(bank - 1)];
        bankRaw.sequencerEnabled = bind(expansefx::sequencer::bankId("sequencerEnabled", bank));
        bankRaw.sequencerHostSync = bind(expansefx::sequencer::bankId("sequencerHostSync", bank));
        bankRaw.sequencerRate = bind(expansefx::sequencer::bankId("sequencerRate", bank));
        bankRaw.sequencerStart = bind(expansefx::sequencer::bankId("sequencerStart", bank));
        bankRaw.sequencerEnd = bind(expansefx::sequencer::bankId("sequencerEnd", bank));
        bankRaw.sequencerDirection = bind(expansefx::sequencer::bankId("sequencerDirection", bank));
        bankRaw.sequencerDirectionMode = bind(expansefx::sequencer::bankId("sequencerDirectionMode", bank));
        bankRaw.sequencerBipolar = bind(expansefx::sequencer::bankId("sequencerBipolar", bank));
        bankRaw.sequencerUnipolarNegative = bind(expansefx::sequencer::bankId("sequencerUnipolarNegative", bank));
        bankRaw.sequencerAttack = bind(expansefx::sequencer::bankId("sequencerAttack", bank));
        bankRaw.sequencerRelease = bind(expansefx::sequencer::bankId("sequencerRelease", bank));
        bankRaw.sequencerPeak = bind(expansefx::sequencer::bankId("sequencerPeak", bank));
        bankRaw.sequencerMove = bind(expansefx::sequencer::bankId("sequencerMove", bank));
        for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
        {
            const auto index = static_cast<size_t>(step);
            bankRaw.sequencerSteps[index] = bind(
                expansefx::sequencer::stepParameterId(step, bank));
        }
        for (int slot = 0; slot < expansefx::sequencer::targetSlotCount; ++slot)
        {
            const auto index = static_cast<size_t>(slot);
            bankRaw.sequencerTargets[index] = bind(
                expansefx::sequencer::targetParameterId(slot, bank));
            bankRaw.sequencerTargetEnabled[index] = bind(
                expansefx::sequencer::targetEnabledParameterId(slot, bank));
            bankRaw.sequencerTargetDepth[index] = bind(
                expansefx::sequencer::targetDepthParameterId(slot, bank));
            bankRaw.sequencerTargetPhase[index] = bind(expansefx::sequencer::targetPhaseParameterId(slot, bank));
        }
    }
    raw.sequencerGateShortLength = bind("sequencerGateShortLength");
    raw.sequencerGateLongLength = bind("sequencerGateLongLength");
    raw.sequencerGateAttack = bind("sequencerGateAttack");
    raw.sequencerGateRelease = bind("sequencerGateRelease");
    raw.sequencerGateMode = bind("sequencerGateMode");
    for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
        raw.sequencerGateSteps[static_cast<size_t>(step)] = bind(expansefx::sequencer::gateStepParameterId(step));
    const std::array<const char*, 8> envIds { "envSensitivity","envAttack","envRelease","envHP","envLP","envDepth","envEnabled","envExternal" };
    for (size_t i=0; i<envIds.size(); ++i) envControls[i] = bind(envIds[i]);
    for (int i=0; i<expansefx::envelope::slotCount; ++i)
    {
        envChoices[static_cast<size_t>(i)] = bind(expansefx::sequencer::envTargetId(i));
        envDepths[static_cast<size_t>(i)] = bind(expansefx::sequencer::envTargetDepthId(i));
        envEnabledSlots[static_cast<size_t>(i)] = bind(expansefx::sequencer::envTargetEnabledId(i));
    }
    for (size_t target = 0; target < expansefx::sequencer::targets.size(); ++target)
    {
        const auto& info = expansefx::sequencer::targets[target];
        auto* parameter = parameters.getParameter(info.parameterId);
        sequencerTargetParameters[target] = parameter;
        using Response = expansefx::sequencer::TargetResponse;
        const bool mirrored = info.response == Response::mirrored ||
            (info.response == Response::automatic &&
                (dynamic_cast<juce::AudioParameterBool*>(parameter) != nullptr ||
                 dynamic_cast<juce::AudioParameterChoice*>(parameter) != nullptr));
        if (mirrored && parameter != nullptr)
        {
            if (dynamic_cast<juce::AudioParameterBool*>(parameter) != nullptr)
                sequencerSelectorChoiceCounts[target] = 2;
            else if (dynamic_cast<juce::AudioParameterChoice*>(parameter) != nullptr)
                sequencerSelectorChoiceCounts[target] = parameter->getNumSteps();
            else
            {
                const auto& range = parameter->getNormalisableRange();
                sequencerSelectorChoiceCounts[target] = range.interval > 0.0f
                    ? juce::jmax(1, juce::roundToInt((range.end-range.start)/range.interval)+1) : 0;
            }
        }
    }
}

float ExpanseAudioProcessor::load(const std::atomic<float>* value) noexcept
{
    const float loaded = value != nullptr
        ? value->load(std::memory_order_relaxed) : 0.0f;
    return std::isfinite(loaded) ? loaded : 0.0f;
}

expansefx::sequencer::TargetLayout ExpanseAudioProcessor::sequencerTargetLayout() const noexcept
{
    expansefx::sequencer::TargetLayout layout;
    for (int bank = 0; bank < expansefx::sequencer::bankCount; ++bank)
    {
        const auto& bankRaw = bankPointers(bank);
        for (size_t slot = 0; slot < bankRaw.sequencerTargets.size(); ++slot)
            layout.choices[static_cast<size_t>(bank)][slot] = juce::roundToInt(load(bankRaw.sequencerTargets[slot]));
    }
    return layout;
}

bool ExpanseAudioProcessor::validateSequencerTargetState(const juce::ValueTree& state)
{
    using namespace expansefx::sequencer;
    TargetLayout layout;
    for (int bank = 0; bank < bankCount; ++bank)
        for (int slot = 0; slot < targetSlotCount; ++slot)
        {
            const auto id = targetParameterId(slot, bank);
            int matches = 0;
            for (int i = 0; i < state.getNumChildren(); ++i)
            {
                const auto child = state.getChild(i);
                if (child.getProperty("id").toString() != id) continue;
                if (++matches != 1 || !child.hasProperty("value")) return false;
                const auto valueText = child.getProperty("value").toString();
                const auto* begin = valueText.toRawUTF8();
                const auto* end = begin + valueText.getNumBytesAsUTF8();
                double value = 0.0;
                const auto parsed = std::from_chars(begin, end, value);
                if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(value) || value < 0.0
                    || value > static_cast<double>(targets.size()) || std::floor(value) != value) return false;
                layout.choices[static_cast<size_t>(bank)][static_cast<size_t>(slot)] = static_cast<int>(value);
            }
            if (matches != 1) return false;
        }
    if (!layout.valid()) return false;
    std::array<bool, targets.size()+1> envOwned {};
    for (int slot=0; slot<expansefx::envelope::slotCount; ++slot)
    {
        int matches=0;
        for (int i=0; i<state.getNumChildren(); ++i)
        {
            const auto field=state.getChild(i);
            if (field.getProperty("id").toString()!=envTargetId(slot)) continue;
            double value=0;
            if (++matches != 1 || !dca::presetState::number(field.getProperty("value"), value)
                || value<0 || value>static_cast<double>(targets.size()) || std::floor(value)!=value) return false;
            const int choice=static_cast<int>(value);
            if (choice!=0 && (!isEnvelopeDestination(choice) || envOwned[static_cast<size_t>(choice)])) return false;
            envOwned[static_cast<size_t>(choice)]=true;
        }
        if (matches != 1) return false;
    }
    return true;
}

int ExpanseAudioProcessor::assignedSequencerBank(int targetChoice) const noexcept
{
    if (!expansefx::sequencer::TargetLayout::validChoice(targetChoice)) return -1;
    // Label colour follows ownership, not enabled state.
    for (int bank = 0; bank < expansefx::sequencer::bankCount; ++bank)
        for (auto* choice : bankPointers(bank).sequencerTargets)
            if (juce::roundToInt(load(choice)) == targetChoice) return bank;
    return -1;
}

dca::targetOwnership::DropPlan ExpanseAudioProcessor::planSequencerTargetDrop(int choice, int bank) const noexcept
{
    return sequencerTargetLayout().plan(choice, bank);
}

void ExpanseAudioProcessor::setSequencerTargetValue(const juce::String& id, float value)
{
    if (auto* parameter = parameters.getParameter(id))
    {
        const auto normalised = parameter->convertTo0to1(value);
        if (parameter->getValue() == normalised) return;
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(normalised);
        parameter->endChangeGesture();
    }
}

bool ExpanseAudioProcessor::commitSequencerTargetDrop(int choice, int bank, dca::targetOwnership::Location expectedOwner)
{
    using namespace expansefx::sequencer;
    using dca::targetOwnership::DropKind;
    {
        const juce::ScopedLock lock(midiStateLock);
        // Recheck ownership and capacity after the asynchronous confirmation.
        const auto plan = sequencerTargetLayout().plan(choice, bank);
        if (!(plan.source == expectedOwner)) return false;
        if (plan.kind == DropKind::unchanged) return true;
        if (plan.kind != DropKind::add && plan.kind != DropKind::move) return false;
        const int slot = plan.destination.slot;
        if (plan.kind == DropKind::move)
        {
            const auto& source = bankPointers(plan.source.bank);
            const auto index = static_cast<size_t>(plan.source.slot);
            const auto depth = load(source.sequencerTargetDepth[index]);
            const auto phase = load(source.sequencerTargetPhase[index]);
            const auto enabled = load(source.sequencerTargetEnabled[index]);
            // Clear source before publishing destination; no duplicate exists during the edit.
            setSequencerTargetValue(targetParameterId(plan.source.slot, plan.source.bank), 0.0f);
            setSequencerTargetValue(targetDepthParameterId(slot, bank), depth);
            setSequencerTargetValue(targetPhaseParameterId(slot, bank), phase);
            setSequencerTargetValue(targetEnabledParameterId(slot, bank), enabled);
        }
        else
        {
            setSequencerTargetValue(targetPhaseParameterId(slot, bank), 0.0f);
            setSequencerTargetValue(targetEnabledParameterId(slot, bank), 1.0f);
        }
        setSequencerTargetValue(targetParameterId(slot, bank), static_cast<float>(choice));
    }
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
    return true;
}

void ExpanseAudioProcessor::removeSequencerTarget(int bank, int slot)
{
    using namespace expansefx::sequencer;
    if (!juce::isPositiveAndBelow(bank, bankCount) || !juce::isPositiveAndBelow(slot, targetSlotCount)) return;
    {
        const juce::ScopedLock lock(midiStateLock);
        setSequencerTargetValue(targetParameterId(slot, bank), 0.0f);
    }
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

void ExpanseAudioProcessor::randomiseSequencerTargets(int bank)
{
    using namespace expansefx::sequencer;
    if (!juce::isPositiveAndBelow(bank, bankCount)) return;
    {
        const juce::ScopedLock lock(midiStateLock);
        const auto layout = sequencerTargetLayout();
        if (!layout.valid()) return;
        juce::Random random;
        const auto replacement = layout.randomBank(bank, [&random](int count) { return random.nextInt(count); });
        // Clear the whole edited bank before reassigning, so slot permutations cannot duplicate targets.
        for (int slot = 0; slot < targetSlotCount; ++slot)
            setSequencerTargetValue(targetParameterId(slot, bank), 0.0f);
        for (int slot = 0; slot < targetSlotCount; ++slot)
        {
            setSequencerTargetValue(targetEnabledParameterId(slot, bank), random.nextBool() ? 1.0f : 0.0f);
            setSequencerTargetValue(targetDepthParameterId(slot, bank), random.nextFloat());
            setSequencerTargetValue(targetParameterId(slot, bank), static_cast<float>(replacement[static_cast<size_t>(slot)]));
        }
    }
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

ExpanseAudioProcessor::TargetHighlights ExpanseAudioProcessor::getTargetHighlights() const noexcept
{
    using namespace expansefx::sequencer;
    TargetHighlights result;
    result.sequencerOwners = sequencerTargetLayout().owners();
    for (auto* target : envChoices)
    {
        const auto choice = juce::roundToInt(load(target));
        if (isEnvelopeDestination(choice))
            result.envelopeOwners[static_cast<size_t>(canonicalTargetChoice(choice))] = true;
    }
    return result;
}

bool ExpanseAudioProcessor::isEnvelopeTargetAssigned(int choice) const noexcept
{
    using namespace expansefx::sequencer;
    if (!isEnvelopeDestination(choice)) return false;
    const int canonical=canonicalTargetChoice(choice);
    for (auto* target : envChoices)
        if (canonicalTargetChoice(juce::roundToInt(load(target)))==canonical) return true;
    return false;
}

bool ExpanseAudioProcessor::addEnvelopeTarget(int choice)
{
    using namespace expansefx::sequencer;
    const juce::ScopedLock lock(midiStateLock);
    if (!isEnvelopeDestination(choice) || isEnvelopeTargetAssigned(choice)) return false;
    for (int slot=0;slot<expansefx::envelope::slotCount;++slot)
        if (load(envChoices[static_cast<size_t>(slot)])==0)
        {
            setSequencerTargetValue(envTargetDepthId(slot),1);
            setSequencerTargetValue(envTargetEnabledId(slot),1);
            setSequencerTargetValue(envTargetId(slot),static_cast<float>(choice));
            updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
            return true;
        }
    return false;
}

void ExpanseAudioProcessor::removeEnvelopeTarget(int slot)
{
    if (slot<0 || slot>=expansefx::envelope::slotCount) return;
    {
        const juce::ScopedLock lock(midiStateLock);
        setSequencerTargetValue(expansefx::sequencer::envTargetId(slot),0);
    }
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

std::array<std::uint32_t, expansefx::envelope::historySize> ExpanseAudioProcessor::envelopeDisplay() const noexcept
{
    std::array<std::uint32_t, expansefx::envelope::historySize> result {};
    if (!isEnvelopeEffective()) return result;
    auto write=envHistoryWrite.load(std::memory_order_acquire);
    for (size_t i=0;i<result.size();++i)
        result[i]=envHistory[(write+i)%result.size()].load(std::memory_order_relaxed);
    return result;
}

bool ExpanseAudioProcessor::isSequencerTargetAssigned(int targetChoice) const noexcept
{ return assignedSequencerBank(targetChoice) >= 0; }
float ExpanseAudioProcessor::applySequencerFrames(int targetChoice, float baseValue,
    const std::array<expansefx::sequencer::ModulationFrame, expansefx::sequencer::bankCount>& frames) const noexcept
{
    if (targetChoice <= 0 || targetChoice > static_cast<int>(sequencerTargetParameters.size())) return baseValue;
    auto* parameter = sequencerTargetParameters[static_cast<size_t>(targetChoice - 1)];
    if (parameter == nullptr) return baseValue;
    const int frameChoice = expansefx::sequencer::canonicalTargetChoice(targetChoice);
    bool assigned = false;
    for (const auto& frame : frames) assigned = assigned || frame[static_cast<size_t>(frameChoice)].assigned;
    auto& animated = sequencerAnimatedNormalised[static_cast<size_t>(targetChoice - 1)];
    const float envAmount = envAmounts[static_cast<size_t>(frameChoice)];
    const bool envAssigned = envAmount != 0.0f;
    if (!assigned && !envAssigned) { animated.store(-1.0f, std::memory_order_relaxed); return baseValue; }
    const float base = juce::jlimit(0.0f, 1.0f, parameter->convertTo0to1(baseValue));
    const int selectorChoiceCount = sequencerSelectorChoiceCounts[static_cast<size_t>(targetChoice - 1)];
    float value = targetChoice == expansefx::sequencer::bypassTargetChoice
        ? expansefx::sequencer::combineBypassAsPower(base, frames)
        : expansefx::sequencer::combineModulation(base, frames, frameChoice, selectorChoiceCount);
    if (envAssigned)
    {
        if (selectorChoiceCount == 0)
            value = expansefx::envelope::modulate(value,envBlockLevel,envAmount);
        else if (std::abs(envAmount)>=0.5f)
        {
            const bool on=(envBlockLevel>=0.5f)==(envAmount>0.0f);
            value=(on != (targetChoice==expansefx::sequencer::bypassTargetChoice)) ? 1.0f : 0.0f;
        }
    }
    const float actual = parameter->convertFrom0to1(value);
    animated.store(selectorChoiceCount > 0 ? parameter->convertTo0to1(actual) : value, std::memory_order_relaxed);
    return actual;
}
std::optional<float> ExpanseAudioProcessor::getSequencerAnimatedNormalised(const juce::String& parameterId) const noexcept
{
    return getSequencerAnimatedNormalised(expansefx::sequencer::targetChoiceForParameter(parameterId));
}

std::optional<float> ExpanseAudioProcessor::getSequencerAnimatedNormalised(int choice) const noexcept
{
    if (choice <= 0 || choice > static_cast<int>(sequencerAnimatedNormalised.size())) return std::nullopt;
    // Most controls are not modulated. Avoid ownership scans for those
    // whose audio-thread animation snapshot is already inactive.
    const float value = sequencerAnimatedNormalised[static_cast<size_t>(choice - 1)].load(std::memory_order_relaxed);
    if (!std::isfinite(value) || value < 0.0f) return std::nullopt;
    if ((!(load(masterSequencerEnabled) >= 0.5f && isSequencerTargetAssigned(choice))
            && !(isEnvelopeEffective() && isEnvelopeTargetAssigned(choice)))
        || lastCallbackWasBypassed.load(std::memory_order_relaxed)) return std::nullopt;
    const auto lastCallback = lastProcessBlockMs.load(std::memory_order_relaxed);
    if (lastCallback == 0 || juce::Time::getMillisecondCounter() - lastCallback > 250u) return std::nullopt;
    return juce::jlimit(0.0f, 1.0f, value);
}

bool ExpanseAudioProcessor::isBusesLayoutSupported(
    const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();
    const auto sidechain = layouts.getChannelSet(true, 1);
    return input == output
        && (output == juce::AudioChannelSet::mono()
            || output == juce::AudioChannelSet::stereo())
        && (sidechain.isDisabled() || sidechain == juce::AudioChannelSet::mono()
            || sidechain == juce::AudioChannelSet::stereo());
}

expansefx::reverb::AlgorithmicSettings ExpanseAudioProcessor::getRoomSettings() const noexcept
{
    expansefx::reverb::AlgorithmicSettings values {};
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = load(raw.room[i]);
    return values;
}

expansefx::reverb::Type ExpanseAudioProcessor::getReverbType() const noexcept
{
    return static_cast<expansefx::reverb::Type>(juce::jlimit(0, expansefx::reverb::typeCount - 1, juce::roundToInt(load(raw.reverbType))));
}

expansefx::reverb::RoomSpace ExpanseAudioProcessor::getRoomSpace() const noexcept
{
    return static_cast<expansefx::reverb::RoomSpace>(juce::jlimit(0, expansefx::reverb::roomSpaceCount - 1, juce::roundToInt(load(raw.roomSpace))));
}

expansefx::reverb::HallSpace ExpanseAudioProcessor::getHallSpace() const noexcept
{
    return static_cast<expansefx::reverb::HallSpace>(juce::jlimit(0, expansefx::reverb::hallSpaceCount - 1, juce::roundToInt(load(raw.hallSpace))));
}
expansefx::reverb::ChamberSpace ExpanseAudioProcessor::getChamberSpace() const noexcept
{
    return static_cast<expansefx::reverb::ChamberSpace>(juce::jlimit(0, expansefx::reverb::chamberSpaceCount - 1, juce::roundToInt(load(raw.chamberSpace))));
}
expansefx::reverb::PlateSpace ExpanseAudioProcessor::getPlateSpace() const noexcept
{
    return static_cast<expansefx::reverb::PlateSpace>(juce::jlimit(0, expansefx::reverb::plateSpaceCount - 1, juce::roundToInt(load(raw.plateSpace))));
}
expansefx::reverb::AmbienceSpace ExpanseAudioProcessor::getAmbienceSpace() const noexcept
{
    return static_cast<expansefx::reverb::AmbienceSpace>(juce::jlimit(0, expansefx::reverb::ambienceSpaceCount - 1, juce::roundToInt(load(raw.ambienceSpace))));
}
expansefx::reverb::VintageSpace ExpanseAudioProcessor::getVintageSpace() const noexcept
{
    return static_cast<expansefx::reverb::VintageSpace>(juce::jlimit(0, expansefx::reverb::vintageSpaceCount - 1, juce::roundToInt(load(raw.vintageSpace))));
}
expansefx::reverb::SpringSpace ExpanseAudioProcessor::getSpringSpace() const noexcept
{
    return static_cast<expansefx::reverb::SpringSpace>(juce::jlimit(0, expansefx::reverb::springSpaceCount - 1, juce::roundToInt(load(raw.springSpace))));
}
expansefx::reverb::ShimmerSpace ExpanseAudioProcessor::getShimmerSpace() const noexcept
{
    return static_cast<expansefx::reverb::ShimmerSpace>(juce::jlimit(0, expansefx::reverb::shimmerSpaceCount - 1, juce::roundToInt(load(raw.shimmerSpace))));
}

expansefx::reverb::CloudSpace ExpanseAudioProcessor::getCloudSpace() const noexcept
{
    return static_cast<expansefx::reverb::CloudSpace>(juce::jlimit(0, expansefx::reverb::cloudSpaceCount - 1, juce::roundToInt(load(raw.cloudSpace))));
}

expansefx::reverb::GranularSpace ExpanseAudioProcessor::getGranularSpace() const noexcept
{
    return static_cast<expansefx::reverb::GranularSpace>(juce::jlimit(0, expansefx::reverb::granularSpaceCount - 1, juce::roundToInt(load(raw.granularSpace))));
}

expansefx::reverb::ResonatorSpace ExpanseAudioProcessor::getResonatorSpace() const noexcept
{
    return static_cast<expansefx::reverb::ResonatorSpace>(juce::jlimit(0, expansefx::reverb::resonatorSpaceCount - 1, juce::roundToInt(load(raw.resonatorSpace))));
}

expansefx::reverb::ShapeSettings ExpanseAudioProcessor::getWetShapeSettings() const noexcept
{
    using namespace expansefx::reverb;
    return { static_cast<ShapeMode>(juce::jlimit(0, static_cast<int>(shapeNames.size()) - 1, juce::roundToInt(load(raw.wetShape)))),
             juce::jlimit(shapeTimeMin, shapeTimeMax, load(raw.wetShapeTime)),
             juce::jlimit(shapeTimeMin, shapeTimeMax, load(raw.wetShapeRelease)),
             juce::jlimit(0.0f, 100.0f, load(raw.wetShapeCurve)),
             juce::jlimit(shapeGainMin, shapeGainMax, load(raw.wetShapeGain)) };
}

int ExpanseAudioProcessor::getEngineSelection() const noexcept
{
    return juce::jlimit(0, 2, juce::roundToInt(load(raw.reverbEngine)));
}

bool ExpanseAudioProcessor::isConvolutionSelected() const noexcept
{
    return getEngineSelection() != 0;
}

juce::File ExpanseAudioProcessor::getImpulseDirectory()
{
    return getDataDirectory().getChildFile("IRs");
}

void ExpanseAudioProcessor::selectImpulseResponse(const juce::File& file, bool slotB)
{
    const auto root = getImpulseDirectory();
    const auto path = file == juce::File{} ? juce::String() :
        (file.isAChildOf(root) ? file.getRelativePathFrom(root) : file.getFullPathName());
    parameters.state.setProperty(slotB ? expansefx::reverb::irPathBProperty : expansefx::reverb::irPathProperty, path, nullptr);
    requestImpulseFromState();
}

void ExpanseAudioProcessor::requestImpulseFromState()
{
    const auto resolve = [this](const char* key)
    {
        const auto path = parameters.state.getProperty(key).toString();
        return path.isEmpty() ? juce::File{} : (juce::File::isAbsolutePath(path)
            ? juce::File(path) : getImpulseDirectory().getChildFile(path));
    };
    convolution.request(resolve(expansefx::reverb::irPathProperty), resolve(expansefx::reverb::irPathBProperty),
                        convolutionRate.load(), convolutionBlock.load());
}

void ExpanseAudioProcessor::resetEnvelopeState() noexcept
{
    envDetector.reset();
    envTriggerEdges.reset();
    envCoefficientSettings.fill(-1000.0f);
    envAmounts.fill(0);
    envBlockLevel=0;
    envWasActive=false;
    envEffective.store(false,std::memory_order_relaxed);
    envExternalSelected.store(load(envControls[7])>=0.5f,std::memory_order_relaxed);
    envHistoryCounter=0;
    envDetectedPeak=0;
    for(auto& cell:envHistory) cell.store(0,std::memory_order_relaxed);
    envHistoryWrite.store(0,std::memory_order_release);
}

void ExpanseAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = juce::jmax(1.0, sampleRate);
    responseRate.store(juce::roundToInt(currentSampleRate), std::memory_order_relaxed);
    reverb.prepare(currentSampleRate, getRoomSettings(), getReverbType(), getRoomSpace(), getHallSpace(), getChamberSpace(), getPlateSpace(), getAmbienceSpace(), getVintageSpace(), getSpringSpace(), getShimmerSpace(), getCloudSpace(), getGranularSpace(), getResonatorSpace());
    wetShape.prepare(currentSampleRate, getWetShapeSettings());
    wetFreeze.prepare(currentSampleRate);
    freezeDuration.reset();
    freezeExpiredGeneration.store(0, std::memory_order_release);
    expansefx::reverb::DuckSettings initialDuck {};
    for (std::size_t i = 0; i < initialDuck.size(); ++i) initialDuck[i] = load(raw.duck[i]);
    wetDucking.prepare(currentSampleRate, initialDuck);
    duckingReduction.store(0.0f, std::memory_order_relaxed);
    convolutionLevel.prepare(currentSampleRate);
    algorithmicFeedback.prepare(currentSampleRate);
    convolutionFeedback.prepare(currentSampleRate);
    globalFx.prepare(currentSampleRate);
    const auto resetSmoother = [this](LinearSmoother& smoother, float value)
    {
        smoother.reset(currentSampleRate, smoothingSeconds);
        smoother.setCurrentAndTargetValue(value);
    };
    convolution.cancelTransition();
    convolutionRate.store(currentSampleRate);
    convolutionBlock.store(juce::jmax(1, samplesPerBlock));
    activeEngine = getEngineSelection() == 1 ? 2 : 0;
    convolutionAwake = false;
    resetSmoother(engineFade, activeEngine == 0 ? 1.0f : 0.0f);
    resetSmoother(hybridBalance, juce::jlimit(0.0f, 1.0f, load(raw.hybridBalance) * 0.01f));
    requestImpulseFromState();
    if (activeEngine != 0) reverb.sleep();
    resetSmoother(mixValue,
        juce::jlimit(0.0f, 1.0f, load(raw.mix) * 0.01f));
    resetSmoother(outputGainValue,
        juce::Decibels::decibelsToGain(load(raw.output)));
    resetSmoother(bypassValue, load(raw.bypass) >= 0.5f ? 1.0f : 0.0f);
    bankClocks = {};
    midiPhrases.reset(); resetEnvelopeState();
    previousFrames = {};
    sequencerDisplaySteps.store(0, std::memory_order_relaxed);
    sequencerGateEnvelopes.reset();
}

void ExpanseAudioProcessor::releaseResources()
{
    midiPhrases.reset(); bankClocks = {}; resetEnvelopeState();
    wetFreeze.reset();
    freezeDuration.reset();
    wetDucking.reset();
    duckingReduction.store(0.0f, std::memory_order_relaxed);
    sequencerDisplaySteps.store(0, std::memory_order_relaxed);
    convolutionRate.store(0.0); convolutionBlock.store(0);
    convolution.suspend();
    convolution.cancelTransition();
    convolutionLevel.reset();
    globalFx.reset();
    algorithmicFeedback.reset();
    convolutionFeedback.reset();
}

float ExpanseAudioProcessor::sanitiseSample(float sample, float limit) noexcept
{
    if (! std::isfinite(sample))
        return 0.0f;
    return juce::jlimit(-limit, limit, sample);
}

void ExpanseAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    lastProcessBlockMs.store(juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
    lastCallbackWasBypassed.store(true, std::memory_order_relaxed);
    midiPhrases.reset(); bankClocks = {}; resetEnvelopeState();
    sequencerDisplaySteps.store(0, std::memory_order_relaxed);
    captureMidiCC(midi);
    reverb.sleep();
    wetShape.reset();
    wetFreeze.reset();
    freezeDuration.reset();
    wetDucking.reset();
    duckingReduction.store(0.0f, std::memory_order_relaxed);
    if (convolutionAwake && convolution.current() != nullptr) convolution.current()->dsp.reset();
    convolution.cancelTransition();
    convolutionAwake = false;
    globalFx.reset(); convolutionLevel.reset();
    algorithmicFeedback.reset(); convolutionFeedback.reset();
    for (std::size_t i = 0; i < expansefx::reverb::liveIrTargetIndices.size(); ++i)
        sequencerAnimatedNormalised[static_cast<std::size_t>(expansefx::sequencer::irLiveFirstTargetChoice - 1) + i].store(-1.0f, std::memory_order_relaxed);
    juce::AudioProcessor::processBlockBypassed(buffer, midi);
}

void ExpanseAudioProcessor::processBlock(
    juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    lastProcessBlockMs.store(juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
    lastCallbackWasBypassed.store(false, std::memory_order_relaxed);
    captureMidiCC(midi);
    juce::ScopedNoDenormals noDenormals;
    const int sampleCount = buffer.getNumSamples();
    // JUCE's process buffer contains both main and auxiliary input buses.
    // Never clear or process auxiliary input channels as main outputs.
    auto main = getBusBuffer(buffer, false, 0);
    const int activeChannels = main.getNumChannels();
    if (sampleCount <= 0 || activeChannels <= 0)
        return;
    for (std::size_t i = 0; i < expansefx::reverb::liveIrTargetIndices.size(); ++i)
        sequencerAnimatedNormalised[static_cast<std::size_t>(expansefx::sequencer::irLiveFirstTargetChoice - 1) + i].store(-1.0f, std::memory_order_relaxed);
    if (pendingModulationReset.exchange(false, std::memory_order_acq_rel))
    {
        resetEnvelopeState();
        bankClocks = {}; midiPhrases.reset(); previousFrames = {};
        sequencerGateEnvelopes.reset();
    }
    using namespace expansefx::sequencer;
    envAmounts.fill(0.0f);
    using dca::sequencerTrigger::Mode;
    using dca::sequencerTrigger::isStep;
    using dca::sequencerTrigger::isPlayed;
    using dca::sequencerTrigger::usesEnvelope;
    const bool midiInitiallyHeld = midiPhrases.held>0;
    int midiRises=0, lastPhraseOffset=0, lastNoteOffset=-1, lastReleaseOffset=sampleCount;
    for (const auto metadata : midi)
    {
        const auto message=metadata.getMessage();
        const int offset=juce::jlimit(0,sampleCount-1,metadata.samplePosition);
        if(message.isNoteOn())
        {
            lastNoteOffset=offset;
            if(midiPhrases.noteOn(message.getChannel(),message.getNoteNumber()))
            { ++midiRises; lastPhraseOffset=offset; lastReleaseOffset=sampleCount; }
        }
        else if(message.isNoteOff() || message.isAllNotesOff() || message.isAllSoundOff())
        {
            const bool wasHeld=midiPhrases.held>0;
            if(message.isNoteOff()) midiPhrases.noteOff(message.getChannel(),message.getNoteNumber());
            else midiPhrases.allOff(message.getChannel());
            if(wasHeld && midiPhrases.held==0) lastReleaseOffset=offset;
        }
    }
    // Detector runs after current sequencer frames: consume the previous
    // callback's complete envelope-edge summary to avoid a modulation cycle.
    const int envRises=envTriggerEdges.rises;
    const bool envelopeHigh=envTriggerEdges.high;
    const bool masterEnabled = load(masterSequencerEnabled) >= 0.5f;
    const int gateMode = juce::jlimit(
        0, 3, juce::roundToInt(load(raw.sequencerGateMode)));
    const bool gateEnabled = gateMode != 3;
    struct GateClock { bool enabled=false, once=false, running=false, stepped=false; double phase=0.0, increment=0.0, stepBase=0.0; int length=32, first=0, last=31, from=0, until=0; Direction direction=Direction::loop; } gateClock;
    std::array<int, bankCount> displaySteps { -1, -1, -1 };
    // Snapshot all slot choices once per block, including disabled banks/targets.
    // Even if a host writes a structural choice directly, only one owner may modulate.
    const auto targetLayout = masterEnabled ? sequencerTargetLayout() : TargetLayout {};
    const auto owners = targetLayout.owners();
    auto priorFrames = previousFrames;
    for (int bank = 0; bank < bankCount; ++bank)
        if (!masterEnabled || load(bankPointers(bank).sequencerEnabled) < 0.5f) priorFrames[static_cast<size_t>(bank)] = {};
    // Discard a previous-block modulation sample if its target has moved or been removed.
    for (int bank = 0; bank < bankCount; ++bank)
        for (size_t choice = 1; choice < owners.size(); ++choice)
            if (priorFrames[static_cast<size_t>(bank)][choice].assigned && owners[choice].bank != bank)
                priorFrames[static_cast<size_t>(bank)][choice] = {};
    std::array<ModulationFrame, bankCount> frames {};
    std::array<bool, targets.size()+1> hardTargets {};
    for (int bank = 0; bank < bankCount; ++bank)
    {
        const auto& bankRaw = bankPointers(bank);
        auto& clock = bankClocks[static_cast<size_t>(bank)];
        const bool sequenceEnabled = masterEnabled && load(bankRaw.sequencerEnabled) >= 0.5f;
        // Bank 1 supplies the shared Gate clock even with modulation disabled.
        const bool clockEnabled = sequenceEnabled || (bank == 0 && gateEnabled);
        if (!clockEnabled)
        {
            clock.suspend();
            continue;
        }
        const bool hostSync=load(bankRaw.sequencerHostSync)>=0.5f;
        auto direction=static_cast<Direction>(juce::jlimit(0,5,juce::roundToInt(load(bankRaw.sequencerDirection))));
        auto mode=static_cast<Mode>(juce::jlimit(0,4,juce::roundToInt(load(bankRaw.sequencerDirectionMode))));
        if(direction==Direction::played)
        {
            // Legacy host automation can still address the reserved old index.
            direction=Direction::loop;
            if(mode==Mode::normal) mode=Mode::played;
        }
        const bool changed=clock.select(mode,static_cast<int>(direction));
        const bool onceMode=direction==Direction::once;
        const bool stepMode=isStep(mode);
        const bool playedMode=isPlayed(mode);
        const bool envMode=usesEnvelope(mode);
        juce::Optional<juce::AudioPlayHead::PositionInfo> hostPosition;
        if(hostSync)
            if(auto* playhead=getPlayHead()) hostPosition=playhead->getPosition();
        double bpm=120.0;
        if(hostPosition.hasValue())
            if(const auto hostBpm=hostPosition->getBpm())
                if(std::isfinite(*hostBpm) && *hostBpm>0.0) bpm=juce::jlimit(10.0,1000.0,*hostBpm);
        const bool sourceHigh=envMode?envelopeHigh:midiPhrases.held>0;
        const int rises=envMode?envRises:midiRises;
        const int triggerOffset=envMode?0:lastPhraseOffset;
        const bool phraseTriggered=playedMode && (rises>0 || (changed && sourceHigh));
        const bool normalOnceTriggered=mode==Mode::normal && onceMode && lastNoteOffset>=0;
        if(normalOnceTriggered || phraseTriggered) clock.onceRunning=true;
        if(!onceMode) clock.onceRunning=false;
        const auto previousTick=clock.stepTick;
        const double previousElapsed=clock.stepElapsed;
        if(stepMode) clock.advanceSteps(rises);
        const bool playedDuring=sourceHigh || (!envMode && (midiInitiallyHeld || rises>0))
            || (envMode && rises>0);
        const bool clockRunning=stepMode ? clock.stepTick>=0
            : playedMode ? playedDuring && (!onceMode || clock.onceRunning)
            : !onceMode || clock.onceRunning;
        clock.sourceHeld=sourceHigh;

        std::array<float, expansefx::sequencer::stepCount> steps {};
        const bool bipolar = sequenceEnabled && load(bankRaw.sequencerBipolar) >= 0.5f;
        const bool unipolarNegative = sequenceEnabled && ! bipolar
            && load(bankRaw.sequencerUnipolarNegative) >= 0.5f;
        const bool sequenceModulating = sequenceEnabled && clockRunning;
        const auto modulatedPrevious = [this, bank, sequenceModulating, &priorFrames](int target, const std::atomic<float>* parameter)
        {
            const float base = load(parameter);
            return sequenceModulating ? applySequencerFrames(expansefx::sequencer::bankControlChoice(target, bank), base, priorFrames) : base;
        };
        if (sequenceEnabled)
        {
            float sequenceMinimum = 1.0f;
            float sequenceMaximum = 0.0f;
            for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
            {
                const auto index = static_cast<size_t>(step);
                steps[index] = juce::jlimit(
                    0.0f, 1.0f, load(bankRaw.sequencerSteps[index]));
                sequenceMinimum = juce::jmin(sequenceMinimum, steps[index]);
                sequenceMaximum = juce::jmax(sequenceMaximum, steps[index]);
            }
            const float peak = juce::jlimit(-1.0f, 1.0f, modulatedPrevious(
                expansefx::sequencer::sequencerDepthTargetChoice, bankRaw.sequencerPeak));
            const float move = juce::jlimit(-1.0f, 1.0f, modulatedPrevious(
                expansefx::sequencer::sequencerOffsetTargetChoice, bankRaw.sequencerMove));
            if (std::abs(peak) > 0.000001f || std::abs(move) > 0.000001f)
                for (auto& value : steps)
                    value = expansefx::sequencer::applyDepthOffset(
                        value, sequenceMinimum, sequenceMaximum,
                        peak, move, bipolar);
        }

        const int rate = juce::jlimit(
            0, expansefx::sequencer::rateChoiceCount - 1,
            static_cast<int>(std::lround(load(bankRaw.sequencerRate))));
        const double beatsPerStep = expansefx::sequencer::beatsForRate(rate);
        const double phaseIncrement = bpm / (
            60.0 * beatsPerStep * currentSampleRate);
        if(normalOnceTriggered || phraseTriggered)
            clock.freePhase=-static_cast<double>(normalOnceTriggered?lastNoteOffset:triggerOffset)*phaseIncrement;
        double clockPhaseAtBlockStart=clock.freePhase;
        double sequencePhase=clock.freePhase+0.5*static_cast<double>(sampleCount)*phaseIncrement;
        int activeFrom=0, activeUntil=sampleCount;
        if(playedMode)
        {
            if(phraseTriggered) activeFrom=triggerOffset;
            if(!envMode && !sourceHigh) activeUntil=lastReleaseOffset;
            if(activeUntil>activeFrom)
                sequencePhase=clock.freePhase+0.5*static_cast<double>(activeFrom+activeUntil)*phaseIncrement;
        }
        if(mode==Mode::normal && hostSync && !onceMode && hostPosition.hasValue())
            if(const auto ppq=hostPosition->getPpqPosition())
                if(std::isfinite(*ppq)){sequencePhase=*ppq/beatsPerStep; clockPhaseAtBlockStart=sequencePhase;}
        if(clockRunning && !stepMode)
            clock.freePhase+=static_cast<double>(playedMode?activeUntil:sampleCount)*phaseIncrement;
        if(!onceMode && clock.freePhase>1048576.0)
            clock.freePhase=std::fmod(clock.freePhase,static_cast<double>(stepCount*8));

        const int firstStep = juce::jlimit(
            1, expansefx::sequencer::stepCount - 1,
            static_cast<int>(std::lround(modulatedPrevious(
                expansefx::sequencer::sequencerStartTargetChoice,
                bankRaw.sequencerStart)))) - 1;
        const int lastStep = juce::jlimit(
            firstStep + 2, expansefx::sequencer::stepCount,
            static_cast<int>(std::lround(modulatedPrevious(
                expansefx::sequencer::sequencerEndTargetChoice,
                bankRaw.sequencerEnd)))) - 1;
        const float attack = juce::jlimit(0.0f, 1.0f, modulatedPrevious(
            expansefx::sequencer::sequencerAttackTargetChoice, bankRaw.sequencerAttack));
        const float release = juce::jlimit(0.0f, 1.0f, modulatedPrevious(
            expansefx::sequencer::sequencerReleaseTargetChoice,
            bankRaw.sequencerRelease));
        const int onceLength = lastStep - firstStep + 1;
        double stepBase=0.0;
        if(stepMode && clock.stepTick>=0)
        {
            const int cycle=direction==Direction::bounce?2*(onceLength-1):direction==Direction::random?8*onceLength:onceLength;
            clock.constrainStep(onceLength,cycle,onceMode);
            const bool finishedOnce=onceMode && previousTick>=onceLength-1;
            if(finishedOnce) clock.stepElapsed=previousElapsed;
            stepBase=static_cast<double>(clock.stepTick);
            sequencePhase=stepBase;
            if(rises>0 && !finishedOnce) activeFrom=triggerOffset;
            clockPhaseAtBlockStart=stepBase+clock.stepElapsed-static_cast<double>(activeFrom)*phaseIncrement;
            clock.stepElapsed=(std::min)(0.999999,clock.stepElapsed+static_cast<double>(sampleCount-activeFrom)*phaseIncrement);
        }
        const bool onceBlockRunning=onceMode && clock.onceRunning;
        const bool inRange=!onceMode || stepMode || (onceBlockRunning && oncePhaseActive(sequencePhase,onceLength));
        const bool sequenceActive=sequenceEnabled && clockRunning && inRange && activeUntil>activeFrom;
        if(onceBlockRunning && !stepMode && clock.freePhase>=onceLength) clock.onceRunning=false;
        if(playedMode && !sourceHigh) clock.onceRunning=false;
        float canonical=onceMode?0.5f:1.0f;
        if(sequenceActive)
            canonical=expansefx::sequencer::evaluate(steps,sequencePhase,firstStep,lastStep,direction,
                stepMode?0.0f:attack,stepMode?0.0f:release);
        auto& frame = frames[static_cast<size_t>(bank)];
        if (sequenceActive)
            for (size_t slot = 0; slot < bankRaw.sequencerTargets.size(); ++slot)
            {
                if (load(bankRaw.sequencerTargetEnabled[slot]) < 0.5f) continue;
                const int choice = targetLayout.choices[static_cast<size_t>(bank)][slot];
                if (!TargetLayout::validChoice(choice)) continue;
                if (!(owners[static_cast<size_t>(choice)] == dca::targetOwnership::Location { bank, static_cast<int>(slot) })) continue;
                auto& destination = frame[static_cast<size_t>(choice)];
                if (destination.assigned) continue;
                float value = canonical;
                const float phase = load(bankRaw.sequencerTargetPhase[slot]);
                if (phase > 0.0f && phase < 1.0f)
                    value = expansefx::sequencer::evaluate(steps, expansefx::sequencer::phaseWithTargetOffset(sequencePhase, onceLength, direction, phase), firstStep, lastStep, direction, stepMode?0.0f:attack, stepMode?0.0f:release);
                destination = { value, load(bankRaw.sequencerTargetDepth[slot]), true, bipolar, unipolarNegative };
                hardTargets[static_cast<size_t>(choice)] = hardStepModulation(destination, stepMode, attack, release);
            }
        // Display every bank at the final sample, like Gate, independently of
        // the block-rate modulation evaluation. Each bank retains its own clock.
        const double displayPhase=stepMode?stepBase:clockPhaseAtBlockStart+static_cast<double>(sampleCount-1)*phaseIncrement;
        const bool displayActive=sequenceEnabled && clockRunning && (!playedMode || sourceHigh)
            && (!onceMode || stepMode || oncePhaseActive(displayPhase,onceLength));
        displaySteps[static_cast<size_t>(bank)]=displayActive?firstStep+expansefx::sequencer::positionForPhase(displayPhase,onceLength,direction).current:-1;
        if(bank==0)
            gateClock={gateEnabled,onceMode&&!stepMode,clockRunning,stepMode,clockPhaseAtBlockStart,phaseIncrement,stepBase,
                onceLength,firstStep,lastStep,activeFrom,activeUntil,direction};
    }
    previousFrames = frames;
    for (size_t target = 1; target <= sequencerAnimatedNormalised.size(); ++target)
    {
        bool assigned = false;
        for (const auto& frame : frames) assigned = assigned || frame[target].assigned;
        if (!assigned) sequencerAnimatedNormalised[target - 1].store(-1.0f, std::memory_order_relaxed);
    }
    const auto sequenced = [this, &frames](int target, const std::atomic<float>* parameter)
    { return applySequencerFrames(target, load(parameter), frames); };
    // Evaluate envelope controls AFTER the sequencer, then scan only the
    // chosen input bus before writing any output. Never feed ENV back to
    // sequencer or ENV controls. Effect destinations combine in that order.
    envAmounts.fill(0.0f);
    envTriggerEdges.beginBlock();
    const bool envOn=sequenced(envEnabledTargetChoice,envControls[6])>=0.5f;
    const bool external=sequenced(envExternalTargetChoice,envControls[7])>=0.5f;
    const bool sideAvailable=getBusCount(true)>1 && getChannelCountOfBus(true,1)>0;
    envExternalAvailable.store(sideAvailable,std::memory_order_relaxed);
    envExternalSelected.store(external,std::memory_order_relaxed);
    const bool envActive=envOn && (!external || sideAvailable);
    envEffective.store(envActive,std::memory_order_relaxed);
    const float sens=sequenced(envSensitivityTargetChoice,envControls[0]);
    const float att=sequenced(envAttackTargetChoice,envControls[1]);
    const float rel=sequenced(envReleaseTargetChoice,envControls[2]);
    const float hp=sequenced(envHPTargetChoice,envControls[3]);
    const float lp=sequenced(envLPTargetChoice,envControls[4]);
    const float depth=sequenced(envDepthTargetChoice,envControls[5])*0.01f;
    if (envActive)
    {
        if (!envWasActive || external!=envLastExternal) { envDetector.reset(); envTriggerEdges.reset(); envDetectedPeak=0; envHistoryCounter=0; }
        if (sens != envCoefficientSettings[0]) envGain = juce::Decibels::decibelsToGain(sens);
        if (att != envCoefficientSettings[1]) envAttackCoefficient = expansefx::envelope::timeCoefficient(att,currentSampleRate);
        if (rel != envCoefficientSettings[2]) envReleaseCoefficient = expansefx::envelope::timeCoefficient(rel,currentSampleRate);
        if (hp != envCoefficientSettings[3]) envHPCoefficient = envelopeOnePoleCoefficient(hp,currentSampleRate);
        if (lp != envCoefficientSettings[4]) envLPCoefficient = envelopeOnePoleCoefficient(lp,currentSampleRate);
        envCoefficientSettings = { sens, att, rel, hp, lp };
        const bool highPass = hp > 20, lowPass = lp < 20000;
        const auto input=getBusBuffer(buffer,true,external?1:0);
        const auto* inL=input.getReadPointer(0);
        const auto* inR=input.getNumChannels()>1?input.getReadPointer(1):inL;
        const unsigned graphPeriod=static_cast<unsigned>(juce::jmax(1.0,currentSampleRate/100.0));
        for(int sample=0;sample<sampleCount;++sample)
        {
            float detected=0;
            envBlockLevel=envDetector.step(inL[sample], inR[sample], envHPCoefficient, envLPCoefficient,
                highPass, lowPass, envGain, envAttackCoefficient, envReleaseCoefficient, detected);
            envTriggerEdges.observe(envBlockLevel);
            envDetectedPeak=juce::jmax(envDetectedPeak,detected);
            if (++envHistoryCounter>=graphPeriod)
            {
                envHistoryCounter=0;
                const auto write=envHistoryWrite.load(std::memory_order_relaxed);
                envHistory[write % envHistory.size()].store(expansefx::envelope::pack(envDetectedPeak,envBlockLevel),std::memory_order_relaxed);
                envHistoryWrite.store((write+1)%static_cast<unsigned>(envHistory.size()),std::memory_order_release);
                envDetectedPeak=0;
            }
        }
        std::array<bool,expansefx::sequencer::targets.size()+1> envOwned {};
        for (size_t slot=0;slot<envChoices.size();++slot)
        {
            const int choice=juce::roundToInt(load(envChoices[slot]));
            if (!isEnvelopeDestination(choice) || load(envEnabledSlots[slot])<0.5f) continue;
            const auto key=static_cast<size_t>(canonicalTargetChoice(choice));
            if (!envOwned[key]) { envOwned[key]=true; envAmounts[key]=depth*(2.0f*load(envDepths[slot])-1.0f); }
        }
    }
    else
    {
        envBlockLevel=0;
        envTriggerEdges.reset();
        if (envWasActive)
        {
            envDetector.reset();
            for (auto& cell:envHistory) cell.store(0,std::memory_order_relaxed);
        }
    }
    envWasActive=envActive;
    envLastExternal=external;

    const auto hard = [&hardTargets](int choice) noexcept
    { return hardTargets[static_cast<size_t>(canonicalTargetChoice(choice))]; };
    setModulatedTarget(mixValue, juce::jlimit(
        0.0f, 1.0f, sequenced(mixTargetChoice, raw.mix) * 0.01f), hard(mixTargetChoice));
    setModulatedTarget(outputGainValue, juce::Decibels::decibelsToGain(
        sequenced(outputTargetChoice, raw.output)), hard(outputTargetChoice));
    setModulatedTarget(bypassValue, sequenced(bypassTargetChoice, raw.bypass) >= 0.5f ? 1.0f : 0.0f,
        hard(bypassTargetChoice));

    const bool freezeSync = load(raw.wetFreezeSync) >= 0.5f;
    double hostTempo = 120.0, freezeBeatsPerBar = 4.0;
    if (freezeSync)
        if (auto* playhead = getPlayHead())
            if (const auto position = playhead->getPosition())
            {
                if (const auto bpm = position->getBpm())
                    if (std::isfinite(*bpm) && *bpm > 0.0)
                        hostTempo = juce::jlimit(10.0, 1000.0, *bpm);
                if (const auto signature = position->getTimeSignature())
                    if (signature->numerator > 0 && signature->denominator > 0)
                        freezeBeatsPerBar = 4.0 * signature->numerator / signature->denominator;
            }
    std::array<expansefx::sequencer::GateStepMode,
               expansefx::sequencer::stepCount> gateSteps {};
    if (gateEnabled)
        for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
            gateSteps[static_cast<size_t>(step)] =
                expansefx::sequencer::gateStepModeFromChoice(
                    load(raw.sequencerGateSteps[static_cast<size_t>(step)]));
    const float shortLength = juce::jlimit(0.10f, 0.60f, sequenced(
        expansefx::sequencer::sequencerGateShortTargetChoice,
        raw.sequencerGateShortLength));
    const float longLength = juce::jlimit(0.65f, 0.95f, sequenced(
        expansefx::sequencer::sequencerGateLongTargetChoice,
        raw.sequencerGateLongLength));
    const bool gateProcessing = gateEnabled || !sequencerGateEnvelopes.open();
    const double gateAttack = gateProcessing ? expansefx::sequencer::gateSmoothingCoefficient(
        juce::jlimit(0.0f, 100.0f, sequenced(expansefx::sequencer::sequencerGateAttackTargetChoice,
            raw.sequencerGateAttack)), currentSampleRate) : 0.0f;
    const double gateRelease = gateProcessing ? expansefx::sequencer::gateSmoothingCoefficient(
        juce::jlimit(0.0f, 100.0f, sequenced(expansefx::sequencer::sequencerGateReleaseTargetChoice,
            raw.sequencerGateRelease)), currentSampleRate) : 0.0f;
    int gateActiveStep = -1;

    // File/generation and routing changes still fade through dry. Within a
    // valid IR generation, edits use a bounded wet-to-wet crossfade instead.
    const auto ticket = convolution.requestedTicket();
    const int selectedEngine = getEngineSelection();
    if ((activeEngine != 1 && activeEngine != 3) || engineFade.getCurrentValue() == 0.0f)
    {
        if (convolutionAwake && convolution.current() != nullptr) convolution.current()->dsp.reset();
        convolution.cancelTransition();
        convolutionAwake = false;
        convolutionLevel.reset();
        convolutionFeedback.reset();
        convolution.adoptReady();
    }
    else if ((activeEngine == 1 && selectedEngine == 1) || (activeEngine == 3 && selectedEngine == 2))
    {
        if (convolution.current() != nullptr && convolution.current()->ticket == ticket)
        {
            if (convolutionAwake) convolution.beginEditTransition(ticket, currentSampleRate);
            else convolution.adoptReady();
        }
    }
    auto* kernel = convolution.current();
    const bool kernelUsable = kernel != nullptr && kernel->ticket == ticket;
    // With no usable IR, Hybrid still provides algorithmic reverb.
    const int desired = selectedEngine == 0 ? 0 : selectedEngine == 1
        ? (kernelUsable ? 1 : 2) : (kernelUsable ? 3 : 0);
    if (desired != activeEngine && engineFade.getCurrentValue() == 0.0f)
    {
        if (!reverb.isSleeping()) reverb.sleep();
        algorithmicFeedback.reset();
        activeEngine = desired;
    }
    engineFade.setTargetValue(desired == activeEngine && activeEngine != 2 ? 1.0f : 0.0f);
    hybridBalance.setTargetValue(juce::jlimit(0.0f, 1.0f, load(raw.hybridBalance) * 0.01f));
    const bool hybrid = activeEngine == 3;
    const bool runningWet = bypassValue.getTargetValue() < 1.0f || bypassValue.getCurrentValue() < 1.0f;
    if (freezeResetRequested.exchange(false, std::memory_order_acq_rel))
    {
        wetFreeze.reset();
        freezeDuration.reset();
        freezeExpiredGeneration.store(0, std::memory_order_release);
    }
    const auto freezeRequestGeneration = freezeGeneration.load(std::memory_order_acquire);
    const bool freezeRequested = sequenced(expansefx::sequencer::freezeSwitchTargetChoice, raw.wetFreeze) >= 0.5f;
    const bool freezeAvailable = runningWet && activeEngine != 2;
    const float freezeSeconds = sequenced(expansefx::sequencer::freezeTimeTargetChoice, raw.wetFreezeTime);
    if (!freezeAvailable) { wetFreeze.reset(); freezeDuration.reset(); }
    wetFreeze.setBufferMilliseconds(sequenced(expansefx::sequencer::freezeBufferTargetChoice, raw.wetFreezeBuffer));
    freezeDuration.beginBlock(freezeRequested, freezeSeconds, currentSampleRate, freezeRequestGeneration, freezeSync, hostTempo, freezeBeatsPerBar);
    auto shapeSettings = getWetShapeSettings();
    shapeSettings.mode = static_cast<expansefx::reverb::ShapeMode>(juce::jlimit(0,
        static_cast<int>(expansefx::reverb::shapeNames.size()) - 1,
        juce::roundToInt(sequenced(expansefx::sequencer::shapeModeTargetChoice, raw.wetShape))));
    shapeSettings.timeSeconds = juce::jlimit(expansefx::reverb::shapeTimeMin, expansefx::reverb::shapeTimeMax,
        sequenced(expansefx::sequencer::shapeTimeTargetChoice, raw.wetShapeTime));
    shapeSettings.releaseSeconds = juce::jlimit(expansefx::reverb::shapeTimeMin, expansefx::reverb::shapeTimeMax,
        sequenced(expansefx::sequencer::shapeReleaseTargetChoice, raw.wetShapeRelease));
    if (shapeSettings.mode == expansefx::reverb::ShapeMode::contour)
    {
        using namespace expansefx::reverb;
        shapeSettings.curve = sequenced(expansefx::sequencer::shapeCurveTargetChoice, raw.wetShapeCurve);
        shapeSettings.gainDb = sequenced(expansefx::sequencer::shapeGainTargetChoice, raw.wetShapeGain);
        const float algorithmicSeconds = sequenced(expansefx::sequencer::algorithmicTargetChoice(0), raw.room[0])
            + 0.001f * sequenced(expansefx::sequencer::algorithmicTargetChoice(2), raw.room[2]);
        const float blend = activeEngine == 1 ? 1.0f : hybrid ? hybridBalance.getTargetValue() : 0.0f;
        shapeSettings.contourSeconds = contourDuration(algorithmicSeconds,
            kernelUsable ? kernel->durationSeconds : 0.0f, blend);
    }
    wetShape.set(shapeSettings);
    if (!runningWet) wetShape.reset();
    expansefx::reverb::DuckSettings duckSettings {};
    for (std::size_t i = 0; i < duckSettings.size(); ++i)
        duckSettings[i] = sequenced(expansefx::sequencer::duckFirstTargetChoice + static_cast<int>(i), raw.duck[i]);
    wetDucking.set(duckSettings);
    const bool duckAvailable = runningWet && activeEngine != 2;
    if (!duckAvailable) wetDucking.reset();
    const bool roomNeeded = runningWet && (activeEngine == 0 || (hybrid &&
        (hybridBalance.getCurrentValue() < 1.0f || hybridBalance.getTargetValue() < 1.0f)));
    const bool convNeeded = runningWet && (!hybrid ||
        hybridBalance.getCurrentValue() > 0.0f || hybridBalance.getTargetValue() > 0.0f);
    if (roomNeeded)
    {
        expansefx::reverb::AlgorithmicSettings settings {};
        for (std::size_t i = 0; i < settings.size(); ++i)
            settings[i] = sequenced(expansefx::sequencer::algorithmicTargetChoice(i), raw.room[i]);
        reverb.setSettings(settings, getReverbType(), getRoomSpace(), getHallSpace(), getChamberSpace(), getPlateSpace(), getAmbienceSpace(), getVintageSpace(), getSpringSpace(), getShimmerSpace(), getCloudSpace(), getGranularSpace(), getResonatorSpace());
    }
    else if (!reverb.isSleeping()) reverb.sleep();
    algorithmicFeedback.beginBlock(sequenced(expansefx::sequencer::algorithmicFeedbackTargetChoice, raw.algorithmicFeedback), roomNeeded);
    convolutionFeedback.beginBlock(sequenced(expansefx::sequencer::convolutionFeedbackTargetChoice, raw.convolutionFeedback),
        convNeeded && (activeEngine == 1 || hybrid) && kernel != nullptr);
    const auto processAlgorithmic = [&](float inL, float inR)
    {
        algorithmicFeedback.add(inL, inR);
        auto wet = reverb.process(inL, inR);
        algorithmicFeedback.write(wet.left, wet.right);
        return wet;
    };
    auto* left = main.getWritePointer(0);
    auto* right = activeChannels > 1 ? main.getWritePointer(1) : nullptr;
    const bool externalDuck = sequenced(expansefx::sequencer::duckSourceTargetChoice, raw.duckSource) >= 0.5f;
    const float* sideL = nullptr;
    const float* sideR = nullptr;
    if (externalDuck && duckAvailable && getBus(true, 1)->isEnabled())
    {
        const auto sidechain = getBusBuffer(buffer, true, 1);
        if (sidechain.getNumChannels() > 0)
        {
            sideL = sidechain.getReadPointer(0);
            sideR = sidechain.getNumChannels() > 1 ? sidechain.getReadPointer(1) : sideL;
        }
    }
    const auto advanceGate = [&](int sample)
    {
        float gateTarget = 1.0f;
        gateActiveStep = -1;
            const double rawPhase=gateClock.phase+static_cast<double>(sample)*gateClock.increment;
            const double gatePhase=gateClock.stepped?juce::jlimit(gateClock.stepBase,gateClock.stepBase+0.999999,rawPhase):rawPhase;
            if(gateClock.enabled && gateClock.running && sample>=gateClock.from && sample<gateClock.until
                && (!gateClock.once || expansefx::sequencer::oncePhaseActive(gatePhase,gateClock.length)))
            {
                const auto position=expansefx::sequencer::positionForPhase(gatePhase,
                    gateClock.last-gateClock.first+1,gateClock.direction);
                gateActiveStep = gateClock.first + position.current;
                gateTarget = expansefx::sequencer::gateStepTarget(
                    gateSteps[static_cast<size_t>(gateActiveStep)],
                    position.fraction, shortLength, longLength);
            }
        return gateProcessing
            ? sequencerGateEnvelopes.advance(gateMode, gateTarget, gateAttack, gateRelease)
            : std::array<float, 3> { 1.0f, 1.0f, 1.0f };
    };
    const auto effectiveBypass = [&]()
    {
        const float bypass = bypassValue.getNextValue();
        const float fade = engineFade.getNextValue();
        return fade == 1.0f ? bypass : 1.0f - (1.0f - bypass) * fade;
    };
    // Set global live FX once per block, independently of the selected/awake branch.
    const bool fxAvailable = runningWet && activeEngine != 2;
    if (fxAvailable)
    {
        const auto liveValue = [&](std::size_t slot)
        {
            const auto index = expansefx::reverb::liveIrTargetIndices[slot];
            return sequenced(expansefx::sequencer::irLiveFirstTargetChoice + static_cast<int>(slot), raw.irShape[index]);
        };
        globalFx.setControls(liveValue(0), liveValue(1), liveValue(2), liveValue(3), liveValue(4), liveValue(5));
    }
    else globalFx.reset();
    const auto finishSample = [&](int sample, float wetL, float wetR, const std::array<float, 3>& gateGains, float bypass)
    {
        const float dryL = left[sample];
        const float dryR = right != nullptr ? right[sample] : dryL;
        if (fxAvailable) globalFx.process(wetL, wetR);
        if (freezeAvailable && freezeDuration.process(wetFreeze, wetL, wetR))
            freezeExpiredGeneration.store(freezeRequestGeneration, std::memory_order_release);
        if (bypass < 1.0f)
        {
            wetShape.apply(dryL, dryR, wetL, wetR);
            // Fixed playback calibration after all existing wet protection.
            // Outside both feedback loops; no second limiter to cancel the boost.
            expansefx::reverb::calibrateWetPlayback(wetL, wetR);
            if (duckAvailable && wetDucking.needsProcessing())
            {
                // External without an active bus is silence, not an internal
                // fallback. Use the existing attack/release gain smoothing.
                const float detectorL = externalDuck ? (sideL != nullptr ? sideL[sample] : 0.0f) : dryL;
                const float detectorR = externalDuck ? (sideR != nullptr ? sideR[sample] : 0.0f) : dryR;
                wetDucking.apply(detectorL, detectorR, wetL, wetR);
            }
        }
        else wetDucking.reset();
        if (right == nullptr) wetL = wetR = 0.5f * (wetL + wetR);
        wetL *= gateGains[1]; wetR *= gateGains[1];
        const float mix = mixValue.getNextValue();
        const float gain = outputGainValue.getNextValue();
        const auto mixGains = expansefx::reverb::equalPowerMix(mix);
        float processedL = gain * (dryL * mixGains.dry + wetL * mixGains.wet);
        float processedR = gain * (dryR * mixGains.dry + wetR * mixGains.wet);
        processedL *= gateGains[2]; processedR *= gateGains[2];
        left[sample] = sanitiseSample(processedL + (dryL - processedL) * bypass, 64.0f);
        if (right != nullptr) right[sample] = sanitiseSample(processedR + (dryR - processedR) * bypass, 64.0f);
    };
    if ((activeEngine == 1 || hybrid) && kernel != nullptr)
    {
        if (!hybrid) hybridBalance.skip(sampleCount);
        const bool running = convNeeded;
        if (!running)
        {
            convolution.cancelTransition();
            if (convolutionAwake) { kernel->dsp.reset(); convolutionAwake = false; convolutionLevel.reset(); }
        }
        // Split oversized host blocks without allocating. Preserve per-sample
        // input/effect/output gate routing and MIX/OUT/bypass smoothing.
        for (int offset = 0; offset < sampleCount;)
        {
            auto* outgoing = running ? convolution.outgoing() : nullptr;
            int n = juce::jmin(kernel->wet.getNumSamples(), sampleCount - offset);
            if (outgoing != nullptr)
                n = juce::jmin(n, juce::jmin(outgoing->wet.getNumSamples(), convolution.transitionRemaining()));
            n = convolutionFeedback.maxChunk(n);
            for (int i = 0; i < n; ++i)
            {
                const int sample = offset + i;
                const auto gateGains = advanceGate(sample);
                kernel->gate[static_cast<std::size_t>(i)] = gateGains;
                if (running)
                {
                    const float g = gateGains[0];
                    float inL = sanitiseSample(left[sample] * g, 64.0f);
                    float inR = sanitiseSample((right != nullptr ? right[sample] : left[sample]) * g, 64.0f);
                    convolutionFeedback.add(inL, inR, i);
                    kernel->wet.setSample(0, i, inL);
                    kernel->wet.setSample(1, i, inR);
                    if (outgoing != nullptr)
                    {
                        outgoing->wet.setSample(0, i, inL);
                        outgoing->wet.setSample(1, i, inR);
                    }
                }
            }
            if (running)
            {
                auto block = juce::dsp::AudioBlock<float>(kernel->wet).getSubBlock(0, static_cast<std::size_t>(n));
                juce::dsp::ProcessContextReplacing<float> context(block);
                kernel->dsp.process(context);
                if (outgoing != nullptr)
                {
                    auto oldBlock = juce::dsp::AudioBlock<float>(outgoing->wet).getSubBlock(0, static_cast<std::size_t>(n));
                    juce::dsp::ProcessContextReplacing<float> oldContext(oldBlock);
                    outgoing->dsp.process(oldContext);
                    auto* wetL = kernel->wet.getWritePointer(0);
                    auto* wetR = kernel->wet.getWritePointer(1);
                    const auto* oldL = outgoing->wet.getReadPointer(0);
                    const auto* oldR = outgoing->wet.getReadPointer(1);
                    // The last blend may retire the outgoing engine. No accesses
                    // to its samples are made after that final blend.
                    for (int i = 0; i < n; ++i)
                        convolution.blendTransition(wetL[i], wetR[i], oldL[i], oldR[i]);
                    convolution.noteTransitionChunk();
                }
                convolutionAwake = true;

            }
            for (int i = 0; i < n; ++i)
            {
                const int sample = offset + i;
                const auto& gateGains = kernel->gate[static_cast<std::size_t>(i)];
                float wetL = running ? kernel->wet.getSample(0, i) : 0.0f;
                float wetR = running ? kernel->wet.getSample(1, i) : 0.0f;
                // Only the convolution wet branch is calibrated/protected.
                if (running)
                {
                    convolutionLevel.process(wetL, wetR);
                    convolutionFeedback.write(wetL, wetR);
                }
                if (hybrid)
                {
                    const float balance = hybridBalance.getNextValue();
                    if (roomNeeded)
                    {
                        const float g = gateGains[0];
                        const auto wet = processAlgorithmic(sanitiseSample(left[sample] * g, 64.0f),
                            sanitiseSample((right != nullptr ? right[sample] : left[sample]) * g, 64.0f));
                        wetL = wet.left * (1.0f - balance) + wetL * balance;
                        wetR = wet.right * (1.0f - balance) + wetR * balance;
                    }
                    else { wetL *= balance; wetR *= balance; }
                }
                finishSample(sample, wetL, wetR, gateGains, effectiveBypass());
            }
            offset += n;
        }
    }
    else
    {
        hybridBalance.skip(sampleCount);
        for (int sample = 0; sample < sampleCount; ++sample)
        {
            const auto gateGains = advanceGate(sample);
            const float bypass = effectiveBypass();
            float wetL = 0.0f, wetR = 0.0f;
            if (activeEngine == 0 && bypass < 1.0f)
            {
                const float dryL = left[sample], dryR = right != nullptr ? right[sample] : dryL;
                const float g = gateGains[0];
                const auto wet = processAlgorithmic(sanitiseSample(dryL * g, 64.0f), sanitiseSample(dryR * g, 64.0f));
                wetL = wet.left; wetR = wet.right;
            }
            else if (!reverb.isSleeping()) { reverb.sleep(); algorithmicFeedback.reset(); }
            finishSample(sample, wetL, wetR, gateGains, bypass);
        }
    }
    duckingReduction.store(wetDucking.reductionDb(), std::memory_order_relaxed);
    std::uint32_t displaySnapshot = static_cast<std::uint32_t>(gateActiveStep + 1) << 18;
    for (int bank = 0; bank < bankCount; ++bank)
        displaySnapshot |= static_cast<std::uint32_t>(displaySteps[static_cast<size_t>(bank)] + 1) << (6 * bank);
    sequencerDisplaySteps.store(displaySnapshot, std::memory_order_relaxed);
}

void ExpanseAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    const juce::ScopedLock lock(midiStateLock);
    auto state = parameters.copyState();
    state.setProperty("schemaVersion", stateSchemaVersion, nullptr);
    if (const int lowerPanel = getEditorLowerPanelState(); lowerPanel >= 0)
        state.setProperty("editorLowerPanelState", lowerPanel, nullptr);
    state.setProperty("instanceZoom", getInstanceZoom(), nullptr);
    writeMidiMappingsToState(state);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destination);
}

void ExpanseAudioProcessor::setStateInformation(const void* data, int size)
{
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || ! xml->hasTagName("ExpanseParameters"))
        return;
    auto state = juce::ValueTree::fromXml(*xml);
    // Read optional UI metadata before completing the parameter schema.
    double lowerPanel = -1.0;
    const bool validLowerPanel = state.hasProperty("editorLowerPanelState")
        && dca::presetState::number(state.getProperty("editorLowerPanelState"), lowerPanel)
        && lowerPanel >= 0.0 && lowerPanel < 4 * expansefx::sequencer::bankCount
        && std::floor(lowerPanel) == lowerPanel;
    state.removeProperty("editorLowerPanelState", nullptr);
    if (completeCompatibleState(state, true).failed()) return;
    if (!validateSequencerTargetState(state)) return;
    const juce::ScopedLock lock(midiStateLock);
    restoreMidiMappingsFromState(state);
    if (validLowerPanel) setEditorLowerPanelState(static_cast<int>(lowerPanel));
    setInstanceZoom(static_cast<int>(state.getProperty("instanceZoom", getInstanceZoom())));
    state.removeProperty("instanceZoom", nullptr);
    setSavedParameterState(state);
    parameters.replaceState(state);
    for (int bank = 0; bank < expansefx::sequencer::bankCount; ++bank)
    {
        selectedWaveforms[static_cast<size_t>(bank)] = juce::jlimit(-1, 13, static_cast<int>(state.getProperty("waveform" + juce::String(bank + 1), 4)));
        selectedUserSequences[static_cast<size_t>(bank)] = juce::File();
    }
    freezeGeneration.fetch_add(1, std::memory_order_acq_rel);
    freezeExpiredGeneration.store(0, std::memory_order_release);
    freezeResetRequested.store(true, std::memory_order_release);
    pendingModulationReset.store(true, std::memory_order_release);
    requestImpulseFromState();
}

juce::AudioProcessorEditor* ExpanseAudioProcessor::createEditor()
{
    return new ExpanseAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ExpanseAudioProcessor();
}
