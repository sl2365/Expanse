#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "InterfaceStateLogic.h"
#include "ExpanseReverbParameters.h"
#include <cmath>
#include <algorithm>

#if JUCE_WINDOWS
 #include <windows.h>
#endif

namespace
{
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

// Released schema 51 presets and host states may predate these additive controls.
// Restore the original internal detector and neutral IR enhancement instead of
// inheriting the previous instance values. Leave saved controls untouched.
void ensureAdditiveDefaults(juce::ValueTree& state)
{
    // Ignore the removed mode in released presets; all remaining IDs retain their values.
    for (int i = state.getNumChildren(); --i >= 0;)
        if (state.getChild(i).getProperty("id").toString() == "irChorusMode")
            state.removeChild(i, nullptr);
    for (const auto* id : { expansefx::reverb::freezeTimeId, expansefx::reverb::freezeBufferId,
         expansefx::reverb::freezeSyncId, expansefx::reverb::duckSourceId,
         expansefx::reverb::shapeCurveId, expansefx::reverb::shapeGainId,
         "algorithmicFeedback", "convolutionFeedback",
         expansefx::reverb::irShapeParameters[expansefx::reverb::irDiffusionIndex].id,
         expansefx::reverb::irShapeParameters[expansefx::reverb::irDensityIndex].id,
         expansefx::reverb::irShapeParameters[expansefx::reverb::irPreDelayIndex].id,
         expansefx::reverb::irShapeParameters[expansefx::reverb::irEarlyLateIndex].id })
    {
        bool found = false;
        for (const auto& child : state)
            if (child.getProperty("id").toString() == id) { found = true; break; }
        if (found) continue;
        juce::ValueTree source("PARAM");
        source.setProperty("id", id, nullptr);
        source.setProperty("value", juce::String(id) == expansefx::reverb::freezeBufferId ? expansefx::reverb::freezeBufferMax
            : (juce::String(id) == "irEarlyLate" || juce::String(id) == expansefx::reverb::shapeCurveId) ? 50.0f : 0.0f, nullptr);
        state.appendChild(source, nullptr);
    }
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
    for (auto& value : sequencerAnimatedNormalised)
        value.store(-1.0f, std::memory_order_relaxed);
    parameters.state.setProperty("schemaVersion", stateSchemaVersion, nullptr);
    parameters.state.setProperty(expansefx::reverb::irPathProperty, juce::String(), nullptr);
    parameters.state.setProperty(expansefx::reverb::irPathBProperty, juce::String(), nullptr);
    setSavedParameterState(parameters.copyState());
    getSettingsDirectory().createDirectory();
    themeSettings = getSettingsDirectory();
    if (themeSettings.createDirectory().failed() || !themeSettings.hasWriteAccess())
        themeSettings = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("Dead Channel Audio").getChildFile(juce::String(JucePlugin_Name) + "_Data")
            .getChildFile("Settings");
    themeSettings.createDirectory();
    expanseTheme::readTheme(themeSettings.getChildFile("Theme.xml"), componentColours);
    initialiseInterfaceState();
    setSavedParameterState(parameters.copyState());
    getPresetsDirectory().createDirectory();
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
    for (const auto* id : colourIds) parameters.removeParameterListener(id, this);
}


void ExpanseAudioProcessor::initialiseInterfaceState()
{
    for (size_t i = 0; i < colourIds.size(); ++i) colourValues[i] = parameters.getRawParameterValue(colourIds[i]);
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
    const auto xml = juce::XmlDocument::parse(settings.getChildFile("SequencerColour.xml"));
    if (xml != nullptr && xml->hasTagName("SequencerColour"))
    {
        std::array<float, 3> values {};
        bool valid = true;
        for (size_t i = 0; i < values.size(); ++i)
        {
            const auto value = xml->getDoubleAttribute(colourIds[i], -1.0);
            valid = valid && std::isfinite(value) && value >= (i == 2 ? 0.2 : 0.0) && value <= 1.0;
            values[i] = static_cast<float>(value);
        }
        if (valid)
        {
            for (size_t i = 0; i < values.size(); ++i)
            {
                auto* param = parameters.getParameter(colourIds[i]);
                const auto normalised = param->convertTo0to1(values[i]);
                param->setValueNotifyingHost(normalised);
                defaultColour[i].store(param->convertFrom0to1(normalised));
            }
            hasDefaultColour.store(true);
            colourMatches.store(true);
            colourLocked.store(true);
        }
    }
    for (const auto* id : colourIds) parameters.addParameterListener(id, this);
}

void ExpanseAudioProcessor::saveDefaultZoom() const
{
    getSettingsDirectory().getChildFile("ZoomDefault.txt").replaceWithText(juce::String(getInstanceZoom()));
}

bool ExpanseAudioProcessor::matchesDefaultColour() const noexcept
{
    if (!hasDefaultColour.load()) return false;
    for (size_t i = 0; i < colourIds.size(); ++i)
        if (std::abs(colourValues[i]->load() - defaultColour[i].load()) > 0.00049f)
            return false;
    return true;
}

void ExpanseAudioProcessor::parameterChanged(const juce::String& changedId, float newValue)
{
    if (changedId == expansefx::reverb::freezeId)
    {
        freezeGeneration.fetch_add(1, std::memory_order_acq_rel);
        return;
    }
    if (restoringColour.load()) return;
    // APVTS does not guarantee a raw-value read for the changing parameter
    // inside its listener; use the callback value for that parameter.
    bool match = hasDefaultColour.load();
    for (size_t i = 0; i < colourIds.size() && match; ++i)
        match = std::abs((changedId == colourIds[i] ? newValue : colourValues[i]->load()) - defaultColour[i].load()) <= 0.00049f;
    const bool previous = colourMatches.exchange(match);
    colourLocked.store(dca::interfaceState::colourLockAfterChange(colourLocked.load(), previous, match));
}

void ExpanseAudioProcessor::toggleSequencerColourLock()
{
    if (colourLocked.load()) { colourLocked.store(false); return; }
    juce::XmlElement xml("SequencerColour");
    std::array<float, 3> values {};
    for (size_t i = 0; i < colourIds.size(); ++i)
    {
        values[i] = colourValues[i]->load();
        xml.setAttribute(colourIds[i], static_cast<double>(values[i]));
    }
    const juce::TemporaryFile file(getSettingsDirectory().getChildFile("SequencerColour.xml"));
    if (!file.getFile().replaceWithText(xml.toString()) || !file.overwriteTargetFileWithTemporary()) return;
    for (size_t i = 0; i < values.size(); ++i) defaultColour[i].store(values[i]);
    hasDefaultColour.store(true);
    colourMatches.store(true);
    colourLocked.store(true);
}

void ExpanseAudioProcessor::applyLockedColour(juce::ValueTree& state)
{
    // Presets never carry instance-only UI state, even if externally edited.
    state.removeProperty("instanceZoom", nullptr);
    state.removeProperty("sequencerColourLocked", nullptr);
    if (!colourLocked.load() || !hasDefaultColour.load()) return;
    for (int n = 0; n < state.getNumChildren(); ++n)
    {
        auto child = state.getChild(n);
        for (size_t i = 0; i < colourIds.size(); ++i)
            if (child.getProperty("id").toString() == colourIds[i])
                child.setProperty("value", defaultColour[i].load(), nullptr);
    }
}

namespace
{
bool isSequencerNudge(const juce::String& id)
{
    return id == "sequencerStepNudge" || id == "sequencerGateNudge";
}
}

bool ExpanseAudioProcessor::isMidiLearnTarget(const juce::String& id) const
{
    for (const auto* colourId : colourIds)
        if (id == colourId) return false;
    return id == "sequencerWaveform" || id == "sequencerUserSequence"
        || isSequencerNudge(id) || parameters.getParameter(id) != nullptr;
}

// Called only on the message thread, by either the editor arrows or MIDI.
void ExpanseAudioProcessor::nudgeSequencerPattern(bool gates, int displacement)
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
            : expansefx::sequencer::stepParameterId(i));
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

void ExpanseAudioProcessor::selectWaveform(int index, bool force)
{
    if (!juce::isPositiveAndBelow(index, 14) || (!force && selectedWaveform == index)) return;
    const bool bipolar = parameters.getRawParameterValue("sequencerBipolar")->load() >= 0.5f;
    const auto values = expansefx::sequencer::makeWaveform(static_cast<expansefx::sequencer::Waveform>(index), bipolar);
    for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
        if (auto* p = parameters.getParameter(expansefx::sequencer::stepParameterId(step)))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(values[static_cast<size_t>(step)]));
            p->endChangeGesture();
        }
    selectedWaveform = index;
}

bool ExpanseAudioProcessor::selectUserSequence(const juce::File& file, bool force)
{
    if (!force && file == selectedUserSequence) return true;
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
    for (auto* stepElement : xml->getChildWithTagNameIterator("Step"))
    {
        const int step = stepElement->getIntAttribute("index", -1);
        if (!juce::isPositiveAndBelow(step, expansefx::sequencer::stepCount)) continue;
        set(expansefx::sequencer::stepParameterId(step), stepElement->getDoubleAttribute("value", 1.0));
        if (stepElement->hasAttribute("gate")) set(expansefx::sequencer::gateStepParameterId(step), stepElement->getDoubleAttribute("gate", static_cast<int>(expansefx::sequencer::GateStepMode::rest)));
    }
    selectedUserSequence = file;
    return true;
}

void ExpanseAudioProcessor::dispatchMidiValue(const juce::String& id, int value)
{
    if (id == "sequencerWaveform") { selectWaveform(dca::interfaceState::ccIndex(value, 14)); return; }
    if (id == "sequencerUserSequence")
    {
        const auto files = listUserSequences();
        if (!files.isEmpty()) selectUserSequence(files[dca::interfaceState::ccIndex(value, files.size())]);
        else selectedUserSequence = juce::File();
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
                    nudgeSequencerPattern(midiMapping[cc] == "sequencerGateNudge", shift);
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

    auto state = parameters.copyState();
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
    if (static_cast<int>(restored.getProperty("schemaVersion", 0))
        != stateSchemaVersion || !restored.hasProperty(expansefx::reverb::irPathProperty)
        || !restored.hasProperty(expansefx::reverb::irPathBProperty))
        return juce::Result::fail(
            "This preset does not use the current Expanse schema.");

    ensureAdditiveDefaults(restored);
    restored.removeProperty("currentPresetPath", nullptr);
    applyLockedColour(restored);
    const bool wasLocked = colourLocked.load();
    const bool previouslyMatched = colourMatches.load();
    restoringColour.store(true);
    setSavedParameterState(restored);
    parameters.replaceState(restored);
    freezeGeneration.fetch_add(1, std::memory_order_acq_rel);
    freezeExpiredGeneration.store(0, std::memory_order_release);
    freezeResetRequested.store(true, std::memory_order_release);
    requestImpulseFromState();
    const bool nowMatches = matchesDefaultColour();
    colourMatches.store(nowMatches);
    colourLocked.store(wasLocked || (nowMatches && !previouslyMatched));
    restoringColour.store(false);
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

    layout.push_back(std::make_unique<APB>(
        juce::ParameterID("sequencerEnabled", 1), "Sequencer Enabled", true));
    layout.push_back(std::make_unique<APB>(
        juce::ParameterID("sequencerHostSync", 1), "Sequencer Host Sync", true));
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID("sequencerRate", 1), "Sequencer Rate",
        juce::StringArray { "1/128", "1/64T", "1/64", "1/32T", "1/32",
            "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2T",
            "1/2", "1/1" }, 6));
    layout.push_back(std::make_unique<API>(
        juce::ParameterID("sequencerStart", 1), "Sequencer Start", 1,
        expansefx::sequencer::stepCount - 1, 1));
    layout.push_back(std::make_unique<API>(
        juce::ParameterID("sequencerEnd", 1), "Sequencer End", 2,
        expansefx::sequencer::stepCount, expansefx::sequencer::stepCount));
    layout.push_back(std::make_unique<APB>(
        juce::ParameterID("sequencerRangeLink", 1),
        "Sequencer Range Link", false));
    layout.push_back(std::make_unique<APC>(
        juce::ParameterID("sequencerDirection", 1), "Sequencer Direction",
        juce::StringArray { "Loop", "Bounce", "Reverse", "Played", "Random", "Once" },
        0));
    layout.push_back(std::make_unique<APB>(
        juce::ParameterID("sequencerBipolar", 1), "Sequencer Bipolar", false));
    layout.push_back(std::make_unique<APB>(
        juce::ParameterID("sequencerUnipolarNegative", 1),
        "Sequencer Unipolar Negative", false));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerAttack", 1), "Sequencer Attack",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f,
        targetDepthAttributes));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerRelease", 1), "Sequencer Release",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f,
        targetDepthAttributes));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerPeak", 1), "Sequencer Depth",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f,
        sequencerDepthOffsetAttributes));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerMove", 1), "Sequencer Offset",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.001f), 0.0f,
        sequencerDepthOffsetAttributes));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerHue", 1), "Sequencer Hue",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.5f));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerSaturation", 1), "Sequencer Saturation",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.5f));
    layout.push_back(std::make_unique<APF>(
        juce::ParameterID("sequencerLuminance", 1), "Sequencer Luminance",
        juce::NormalisableRange<float>(0.2f, 1.0f, 0.001f), 0.5f));

    for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(expansefx::sequencer::stepParameterId(step), 1),
            "Sequencer Step " + juce::String(step + 1),
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.0001f), 1.0f));

    juce::StringArray targetNames { "None" };
    for (const auto& target : expansefx::sequencer::targets)
        targetNames.add(target.displayName);
    for (int slot = 0; slot < expansefx::sequencer::targetSlotCount; ++slot)
    {
        layout.push_back(std::make_unique<APC>(
            juce::ParameterID(expansefx::sequencer::targetParameterId(slot), 1),
            "Sequencer Target " + juce::String(slot + 1), targetNames, 0));
        layout.push_back(std::make_unique<APB>(
            juce::ParameterID(
                expansefx::sequencer::targetEnabledParameterId(slot), 1),
            "Sequencer Target " + juce::String(slot + 1) + " Enabled", true));
        layout.push_back(std::make_unique<APF>(
            juce::ParameterID(
                expansefx::sequencer::targetDepthParameterId(slot), 1),
            "Sequencer Target " + juce::String(slot + 1) + " Depth",
            juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 1.0f,
            targetDepthAttributes));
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
    raw.sequencerEnabled = bind("sequencerEnabled");
    raw.sequencerHostSync = bind("sequencerHostSync");
    raw.sequencerRate = bind("sequencerRate");
    raw.sequencerStart = bind("sequencerStart");
    raw.sequencerEnd = bind("sequencerEnd");
    raw.sequencerDirection = bind("sequencerDirection");
    raw.sequencerBipolar = bind("sequencerBipolar");
    raw.sequencerUnipolarNegative = bind("sequencerUnipolarNegative");
    raw.sequencerAttack = bind("sequencerAttack");
    raw.sequencerRelease = bind("sequencerRelease");
    raw.sequencerPeak = bind("sequencerPeak");
    raw.sequencerMove = bind("sequencerMove");
    raw.sequencerGateShortLength = bind("sequencerGateShortLength");
    raw.sequencerGateLongLength = bind("sequencerGateLongLength");
    raw.sequencerGateMode = bind("sequencerGateMode");
    for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
    {
        const auto index = static_cast<size_t>(step);
        raw.sequencerSteps[index] = bind(
            expansefx::sequencer::stepParameterId(step));
        raw.sequencerGateSteps[index] = bind(
            expansefx::sequencer::gateStepParameterId(step));
    }
    for (int slot = 0; slot < expansefx::sequencer::targetSlotCount; ++slot)
    {
        const auto index = static_cast<size_t>(slot);
        raw.sequencerTargets[index] = bind(
            expansefx::sequencer::targetParameterId(slot));
        raw.sequencerTargetEnabled[index] = bind(
            expansefx::sequencer::targetEnabledParameterId(slot));
        raw.sequencerTargetDepth[index] = bind(
            expansefx::sequencer::targetDepthParameterId(slot));
    }
    for (size_t target = 0; target < expansefx::sequencer::targets.size(); ++target)
        sequencerTargetParameters[target] = parameters.getParameter(
            expansefx::sequencer::targets[target].parameterId);
}

float ExpanseAudioProcessor::load(const std::atomic<float>* value) noexcept
{
    const float loaded = value != nullptr
        ? value->load(std::memory_order_relaxed) : 0.0f;
    return std::isfinite(loaded) ? loaded : 0.0f;
}

bool ExpanseAudioProcessor::isSequencerTargetAssigned(int targetChoice) const noexcept
{
    if (targetChoice <= 0)
        return false;
    for (size_t slot = 0; slot < raw.sequencerTargets.size(); ++slot)
        if (load(raw.sequencerTargetEnabled[slot]) >= 0.5f
            && static_cast<int>(std::lround(load(raw.sequencerTargets[slot])))
                   == targetChoice)
            return true;
    return false;
}

float ExpanseAudioProcessor::sequencerModulatedValue(
    int targetChoice, float baseValue, float canonicalSequenceValue,
    bool bipolar, bool unipolarNegative,
    const expansefx::sequencer::TargetDepths& targetDepths) const noexcept
{
    if (targetChoice <= 0 || targetChoice > static_cast<int>(targetDepths.size()))
        return baseValue;
    const auto index = static_cast<std::size_t>(targetChoice - 1);
    const float depth = targetDepths[index];
    if (depth < 0.0f) return baseValue;
    auto* parameter = sequencerTargetParameters[index];
    if (parameter == nullptr)
        return baseValue;

    canonicalSequenceValue = expansefx::sequencer::applyTargetDepth(
        canonicalSequenceValue, bipolar, depth);
    const float baseNormalised = juce::jlimit(
        0.0f, 1.0f, parameter->convertTo0to1(baseValue));
    float modulatedNormalised = baseNormalised;
    if (bipolar)
    {
        const float deviation = 2.0f * canonicalSequenceValue - 1.0f;
        const float radius = juce::jmin(
            baseNormalised, 1.0f - baseNormalised);
        modulatedNormalised = baseNormalised + deviation * radius;
    }
    else
    {
        const float amount = juce::jlimit(
            0.0f, 1.0f, 2.0f * canonicalSequenceValue - 1.0f);
        modulatedNormalised = unipolarNegative
            ? baseNormalised - amount * baseNormalised
            : baseNormalised + amount * (1.0f - baseNormalised);
    }
    modulatedNormalised = juce::jlimit(
        0.0f, 1.0f, modulatedNormalised);
    sequencerAnimatedNormalised[static_cast<size_t>(targetChoice - 1)].store(
        modulatedNormalised, std::memory_order_relaxed);
    return parameter->convertFrom0to1(modulatedNormalised);
}

std::optional<float> ExpanseAudioProcessor::getSequencerAnimatedNormalised(
    const juce::String& parameterId) const noexcept
{
    const int choice = expansefx::sequencer::targetChoiceForParameter(parameterId);
    if (choice <= 0
        || choice > static_cast<int>(sequencerAnimatedNormalised.size())
        || load(raw.sequencerEnabled) < 0.5f
        || ! isSequencerTargetAssigned(choice))
        return std::nullopt;
    const float value = sequencerAnimatedNormalised[
        static_cast<size_t>(choice - 1)].load(std::memory_order_relaxed);
    if (! std::isfinite(value) || value < 0.0f)
        return std::nullopt;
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

void ExpanseAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = juce::jmax(1.0, sampleRate);
    gateSmoothing = 1.0f - std::exp(-1.0f / static_cast<float>(0.002 * currentSampleRate));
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
    sequencerFreePhase = 0.0;
    sequencerHeldNotes = 0;
    sequencerOnceRunning = false;
    previousSequencerCanonical = 1.0f;
    sequencerGateGain = 1.0f;
}

void ExpanseAudioProcessor::releaseResources()
{
    wetFreeze.reset();
    freezeDuration.reset();
    wetDucking.reset();
    duckingReduction.store(0.0f, std::memory_order_relaxed);
    activeSequencerStep.store(-1, std::memory_order_relaxed);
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
    const bool sequenceEnabled = load(raw.sequencerEnabled) >= 0.5f;
    expansefx::sequencer::TargetDepths targetDepths;
    targetDepths.fill(-1.0f);
    if (sequenceEnabled)
        for (std::size_t slot = 0; slot < raw.sequencerTargets.size(); ++slot)
            if (load(raw.sequencerTargetEnabled[slot]) >= 0.5f)
                expansefx::sequencer::assignFirstTargetDepth(targetDepths,
                    static_cast<int>(std::lround(load(raw.sequencerTargets[slot]))),
                    load(raw.sequencerTargetDepth[slot]));
    const bool hostSync = load(raw.sequencerHostSync) >= 0.5f;
    const auto direction = static_cast<expansefx::sequencer::Direction>(
        juce::jlimit(0, 5, static_cast<int>(std::lround(
            load(raw.sequencerDirection)))));

    juce::Optional<juce::AudioPlayHead::PositionInfo> hostPosition;
    const bool freezeSync = load(raw.wetFreezeSync) >= 0.5f;
    const bool sequenceReadsHost = sequenceEnabled && hostSync
        && direction != expansefx::sequencer::Direction::played;
    if (sequenceReadsHost || freezeSync)
        if (auto* playhead = getPlayHead())
            hostPosition = playhead->getPosition();
    double hostTempo = 120.0;
    if (hostPosition.hasValue())
        if (const auto hostBpm = hostPosition->getBpm())
            if (std::isfinite(*hostBpm) && *hostBpm > 0.0)
                hostTempo = juce::jlimit(10.0, 1000.0, *hostBpm);
    const double bpm = sequenceReadsHost ? hostTempo : 120.0;
    double freezeBeatsPerBar = 4.0;
    if (freezeSync && hostPosition.hasValue())
        if (const auto signature = hostPosition->getTimeSignature())
            if (signature->numerator > 0 && signature->denominator > 0)
                freezeBeatsPerBar = 4.0 * static_cast<double>(signature->numerator) / static_cast<double>(signature->denominator);

    const bool onceMode = direction == expansefx::sequencer::Direction::once;
    int onceTriggerOffset = 0;
    bool phraseTriggered = false;
    if (! sequenceEnabled || ! onceMode)
        sequencerOnceRunning = false;
    if (sequenceEnabled && onceMode)
    {
        for (const auto metadata : midi)
            if (metadata.getMessage().isNoteOn())
            {
                phraseTriggered = true;
                onceTriggerOffset = juce::jlimit(0, sampleCount - 1, metadata.samplePosition);
            }
        if (phraseTriggered)
        {
            sequencerOnceRunning = true;
            previousSequencerCanonical = 0.5f;
        }
    }
    if (sequenceEnabled && direction == expansefx::sequencer::Direction::played)
    {
        for (const auto metadata : midi)
        {
            const auto message = metadata.getMessage();
            if (message.isNoteOn())
            {
                if (sequencerHeldNotes == 0)
                    phraseTriggered = true;
                ++sequencerHeldNotes;
            }
            else if (message.isNoteOff())
                sequencerHeldNotes = juce::jmax(0, sequencerHeldNotes - 1);
            else if (message.isAllNotesOff() || message.isAllSoundOff())
                sequencerHeldNotes = 0;
        }
    }
    else
        sequencerHeldNotes = 0;

    std::array<float, expansefx::sequencer::stepCount> steps {};
    float sequenceMinimum = 1.0f;
    float sequenceMaximum = 0.0f;
    for (int step = 0; step < expansefx::sequencer::stepCount; ++step)
    {
        const auto index = static_cast<size_t>(step);
        steps[index] = juce::jlimit(
            0.0f, 1.0f, load(raw.sequencerSteps[index]));
        sequenceMinimum = juce::jmin(sequenceMinimum, steps[index]);
        sequenceMaximum = juce::jmax(sequenceMaximum, steps[index]);
    }
    const bool bipolar = load(raw.sequencerBipolar) >= 0.5f;
    const bool unipolarNegative = ! bipolar
        && load(raw.sequencerUnipolarNegative) >= 0.5f;
    const bool sequenceModulating = sequenceEnabled && (! onceMode || sequencerOnceRunning);
    const auto modulatedPrevious = [this, sequenceModulating, bipolar,
                                    unipolarNegative, &targetDepths](
        int target, const std::atomic<float>* parameter)
    {
        const float base = load(parameter);
        return sequenceModulating
            ? sequencerModulatedValue(target, base,
                previousSequencerCanonical, bipolar, unipolarNegative, targetDepths)
            : base;
    };
    const float peak = juce::jlimit(-1.0f, 1.0f, modulatedPrevious(
        expansefx::sequencer::sequencerDepthTargetChoice, raw.sequencerPeak));
    const float move = juce::jlimit(-1.0f, 1.0f, modulatedPrevious(
        expansefx::sequencer::sequencerOffsetTargetChoice, raw.sequencerMove));
    if (sequenceEnabled
        && (std::abs(peak) > 0.000001f || std::abs(move) > 0.000001f))
        for (auto& value : steps)
            value = expansefx::sequencer::applyDepthOffset(
                value, sequenceMinimum, sequenceMaximum,
                peak, move, bipolar);

    const int rate = juce::jlimit(
        0, expansefx::sequencer::rateChoiceCount - 1,
        static_cast<int>(std::lround(load(raw.sequencerRate))));
    const double beatsPerStep = expansefx::sequencer::beatsForRate(rate);
    const double phaseIncrement = bpm / (
        60.0 * beatsPerStep * currentSampleRate);
    if (phraseTriggered)
        sequencerFreePhase = onceMode ? -static_cast<double>(onceTriggerOffset) * phaseIncrement : 0.0;
    double gatePhaseAtBlockStart = sequencerFreePhase;
    double sequencePhase = sequencerFreePhase
        + 0.5 * static_cast<double>(sampleCount) * phaseIncrement;
    if (sequenceEnabled && hostSync
        && direction != expansefx::sequencer::Direction::played && ! onceMode
        && hostPosition.hasValue())
        if (const auto ppq = hostPosition->getPpqPosition())
            if (std::isfinite(*ppq))
            {
                sequencePhase = *ppq / beatsPerStep;
                gatePhaseAtBlockStart = sequencePhase;
            }
    if (sequenceModulating)
        sequencerFreePhase += static_cast<double>(sampleCount) * phaseIncrement;
    if (! onceMode && sequencerFreePhase > 1048576.0)
        sequencerFreePhase = std::fmod(
            sequencerFreePhase,
            static_cast<double>(expansefx::sequencer::stepCount * 8));

    const int firstStep = juce::jlimit(
        1, expansefx::sequencer::stepCount - 1,
        static_cast<int>(std::lround(modulatedPrevious(
            expansefx::sequencer::sequencerStartTargetChoice,
            raw.sequencerStart)))) - 1;
    const int lastStep = juce::jlimit(
        firstStep + 2, expansefx::sequencer::stepCount,
        static_cast<int>(std::lround(modulatedPrevious(
            expansefx::sequencer::sequencerEndTargetChoice,
            raw.sequencerEnd)))) - 1;
    const float attack = juce::jlimit(0.0f, 1.0f, modulatedPrevious(
        expansefx::sequencer::sequencerAttackTargetChoice, raw.sequencerAttack));
    const float release = juce::jlimit(0.0f, 1.0f, modulatedPrevious(
        expansefx::sequencer::sequencerReleaseTargetChoice,
        raw.sequencerRelease));
    const int onceLength = lastStep - firstStep + 1;
    const bool onceBlockRunning = onceMode && sequencerOnceRunning;
    const bool sequenceActive = sequenceEnabled && (! onceMode ||
        (onceBlockRunning && expansefx::sequencer::oncePhaseActive(sequencePhase, onceLength)));
    if (onceBlockRunning && sequencerFreePhase >= onceLength)
        sequencerOnceRunning = false;
    int activeStep = -1;
    float canonical = onceMode ? 0.5f : 1.0f;
    if (sequenceActive)
        canonical = expansefx::sequencer::evaluate(
            steps, sequencePhase, firstStep, lastStep, direction,
            attack, release, &activeStep);
    previousSequencerCanonical = canonical;
    activeSequencerStep.store(activeStep, std::memory_order_relaxed);

    const auto sequenced = [this, sequenceActive, canonical, bipolar,
                            unipolarNegative, &targetDepths](
        int target, const std::atomic<float>* parameter)
    {
        const float base = load(parameter);
        return sequenceActive
            ? sequencerModulatedValue(target, base, canonical,
                bipolar, unipolarNegative, targetDepths)
            : base;
    };
    mixValue.setTargetValue(juce::jlimit(
        0.0f, 1.0f, sequenced(expansefx::sequencer::mixTargetChoice,
            raw.mix) * 0.01f));
    outputGainValue.setTargetValue(juce::Decibels::decibelsToGain(
        sequenced(expansefx::sequencer::outputTargetChoice, raw.output)));
    bypassValue.setTargetValue(load(raw.bypass) >= 0.5f ? 1.0f : 0.0f);

    std::array<expansefx::sequencer::GateStepMode,
               expansefx::sequencer::stepCount> gateSteps {};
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
    const int gateMode = juce::jlimit(
        0, 3, juce::roundToInt(load(raw.sequencerGateMode)));
    const bool gateActive = sequenceEnabled && gateMode != 3 && (! onceMode || onceBlockRunning);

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
    const bool freezeRequested = load(raw.wetFreeze) >= 0.5f;
    const bool freezeAvailable = runningWet && activeEngine != 2;
    const float freezeSeconds = sequenced(expansefx::sequencer::freezeTimeTargetChoice, raw.wetFreezeTime);
    if (!freezeAvailable) { wetFreeze.reset(); freezeDuration.reset(); }
    wetFreeze.setBufferMilliseconds(sequenced(expansefx::sequencer::freezeBufferTargetChoice, raw.wetFreezeBuffer));
    freezeDuration.beginBlock(freezeRequested, freezeSeconds, currentSampleRate, freezeRequestGeneration, freezeSync, hostTempo, freezeBeatsPerBar);
    auto shapeSettings = getWetShapeSettings();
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
    const bool externalDuck = load(raw.duckSource) >= 0.5f;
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
        if (!gateActive && sequencerGateGain == 1.0f) return 1.0f;
        float gateTarget = 1.0f;
        if (gateActive && (! onceMode || (onceBlockRunning
            && expansefx::sequencer::oncePhaseActive(gatePhaseAtBlockStart
                + static_cast<double>(sample) * phaseIncrement, onceLength))))
        {
            const auto position = expansefx::sequencer::positionForPhase(
                gatePhaseAtBlockStart + static_cast<double>(sample) * phaseIncrement,
                lastStep - firstStep + 1, direction);
            gateTarget = expansefx::sequencer::gateStepTarget(
                gateSteps[static_cast<size_t>(firstStep + position.current)],
                position.fraction, shortLength, longLength);
        }
        sequencerGateGain += gateSmoothing * (gateTarget - sequencerGateGain);
        sequencerGateGain = juce::jlimit(0.0f, 1.0f, sequencerGateGain);
        return sequencerGateGain;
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
    const auto finishSample = [&](int sample, float wetL, float wetR, float gate, float bypass)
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
        if (gateMode == 1) { wetL *= gate; wetR *= gate; }
        const float mix = mixValue.getNextValue();
        const float gain = outputGainValue.getNextValue();
        const auto mixGains = expansefx::reverb::equalPowerMix(mix);
        float processedL = gain * (dryL * mixGains.dry + wetL * mixGains.wet);
        float processedR = gain * (dryR * mixGains.dry + wetR * mixGains.wet);
        if (gateMode == 2) { processedL *= gate; processedR *= gate; }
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
                const float gate = advanceGate(sample);
                kernel->gate[static_cast<std::size_t>(i)] = gate;
                if (running)
                {
                    const float g = gateMode == 0 ? gate : 1.0f;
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
                const float gate = kernel->gate[static_cast<std::size_t>(i)];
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
                        const float g = gateMode == 0 ? gate : 1.0f;
                        const auto wet = processAlgorithmic(sanitiseSample(left[sample] * g, 64.0f),
                            sanitiseSample((right != nullptr ? right[sample] : left[sample]) * g, 64.0f));
                        wetL = wet.left * (1.0f - balance) + wetL * balance;
                        wetR = wet.right * (1.0f - balance) + wetR * balance;
                    }
                    else { wetL *= balance; wetR *= balance; }
                }
                finishSample(sample, wetL, wetR, gate, effectiveBypass());
            }
            offset += n;
        }
    }
    else
    {
        hybridBalance.skip(sampleCount);
        for (int sample = 0; sample < sampleCount; ++sample)
        {
            const float gate = advanceGate(sample);
            const float bypass = effectiveBypass();
            float wetL = 0.0f, wetR = 0.0f;
            if (activeEngine == 0 && bypass < 1.0f)
            {
                const float dryL = left[sample], dryR = right != nullptr ? right[sample] : dryL;
                const float g = gateMode == 0 ? gate : 1.0f;
                const auto wet = processAlgorithmic(sanitiseSample(dryL * g, 64.0f), sanitiseSample(dryR * g, 64.0f));
                wetL = wet.left; wetR = wet.right;
            }
            else if (!reverb.isSleeping()) { reverb.sleep(); algorithmicFeedback.reset(); }
            finishSample(sample, wetL, wetR, gate, bypass);
        }
    }
    duckingReduction.store(wetDucking.reductionDb(), std::memory_order_relaxed);
}

void ExpanseAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    const juce::ScopedLock lock(midiStateLock);
    auto state = parameters.copyState();
    state.setProperty("schemaVersion", stateSchemaVersion, nullptr);
    state.setProperty("instanceZoom", getInstanceZoom(), nullptr);
    state.setProperty("sequencerColourLocked", isSequencerColourLocked(), nullptr);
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
    if (static_cast<int>(state.getProperty("schemaVersion", 0))
        != stateSchemaVersion || !state.hasProperty(expansefx::reverb::irPathProperty)
        || !state.hasProperty(expansefx::reverb::irPathBProperty))
        return;
    const juce::ScopedLock lock(midiStateLock);
    restoreMidiMappingsFromState(state);
    ensureAdditiveDefaults(state);
    setInstanceZoom(static_cast<int>(state.getProperty("instanceZoom", getInstanceZoom())));
    const bool savedLock = static_cast<bool>(state.getProperty("sequencerColourLocked", false));
    state.removeProperty("instanceZoom", nullptr);
    state.removeProperty("sequencerColourLocked", nullptr);
    restoringColour.store(true);
    setSavedParameterState(state);
    parameters.replaceState(state);
    freezeGeneration.fetch_add(1, std::memory_order_acq_rel);
    freezeExpiredGeneration.store(0, std::memory_order_release);
    freezeResetRequested.store(true, std::memory_order_release);
    requestImpulseFromState();
    // If the project is moved to a machine without the separate default file,
    // retain its saved locked colour as the in-memory reference, without
    // changing the user's global default on disk.
    if (savedLock && !hasDefaultColour.load())
    {
        for (size_t i = 0; i < colourIds.size(); ++i) defaultColour[i].store(colourValues[i]->load());
        hasDefaultColour.store(true);
    }
    colourMatches.store(matchesDefaultColour());
    colourLocked.store(savedLock);
    restoringColour.store(false);
}

juce::AudioProcessorEditor* ExpanseAudioProcessor::createEditor()
{
    return new ExpanseAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ExpanseAudioProcessor();
}
