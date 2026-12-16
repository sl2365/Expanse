#pragma once
#include <JuceHeader.h>
#include <juce_dsp/juce_dsp.h>
#include "ExpanseRoomResponse.h"
#include "ExpanseBackgroundWork.h"
#include "ExpanseConvolutionHandoff.h"
#include "ExpanseConvolutionWorkBudget.h"
#include "ExpanseIrDecay.h"
#include "ExpanseIrTransform.h"
#include "ExpanseIrWaveform.h"
#include "ExpanseIrExport.h"
#include <chrono>
#include <memory>
#include <filesystem>
#include <fstream>
#include "ExpanseIrImport.h"
#include <vector>
#include <array>

namespace expansefx::reverb
{
inline constexpr auto engineParameterId = "reverbEngine";
inline constexpr auto irPathProperty = "impulseResponsePath";
inline constexpr auto irPathBProperty = "impulseResponsePathB";

// Own a complete prepared, zero-latency partitioned convolution engine per IR.
// File I/O, FFT preparation, and destruction of replaced engines are off audio.
class ConvolutionLoader
{
public:
    struct Kernel
    {
        Kernel(int block, std::uint64_t id, int head)
            : dsp(juce::dsp::Convolution::NonUniform { head }), wet(2, block), gate(static_cast<std::size_t>(block)), ticket(id) {}
        juce::dsp::Convolution dsp;
        juce::AudioBuffer<float> wet;
        std::vector<std::array<float, 3>> gate;
        std::uint64_t ticket;
        float durationSeconds = 0.0f;
    };
    struct Status
    {
        juce::String name, nameB, message { "Choose a WAV file to begin." };
        Response response;
        std::shared_ptr<const IrDecayEnergy> decayEnergy;
        IrWaveform originalWaveform, editedWaveform;
        std::uint64_t ticket = 0, revision = 0;
        bool canExport = false, preview = false;
        juce::String exportMessage;
    };
    static_assert(std::atomic<Kernel*>::is_always_lock_free, "IR handoff must be lock-free");
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "IR generation must be lock-free");
    ~ConvolutionLoader()
    {
        { std::lock_guard<std::mutex> lock(mutex); stopping = true; }
        wake.notify_one();
        if (worker.joinable()) worker.join();
    }
    // Bound once before any worker starts; APVTS owns these atomics longer than this loader.
    void bindShape(const std::array<std::atomic<float>*, irShapeParameters.size()>& values,
                   const std::atomic<float>* engine) noexcept
    { shapeValues = values; engineValue = engine; }
    void suspend() noexcept { suspended.store(true, std::memory_order_release); }
    void setPreviewVisible(bool visible) noexcept { previewVisible.store(visible, std::memory_order_relaxed); }
    // Called only by UI/state restoration and host preparation, never processBlock.
    void request(const juce::File& file, const juce::File& fileB, double rate, int block)
    {
        std::lock_guard<std::mutex> lock(mutex);
        const auto id = generation.fetch_add(1, std::memory_order_acq_rel) + 1;
        desiredFile = file; desiredFileB = fileB; desiredRate = rate; desiredBlock = block;
        suspended.store(rate <= 0 || block <= 0, std::memory_order_release);
        handoff.publish(nullptr);
        status = {}; previewStatus = {}; previewPending = false; preparedValid = false; status.ticket = id; status.name = file.getFileName(); status.nameB = fileB.getFileName();
        if (file == juce::File{} && fileB == juce::File{}) { pending = false; return; }
        status.message = rate > 0 && block > 0 ? "Preparing impulse response..." : "Waiting for audio engine...";
        pending = rate > 0 && block > 0;
        if (pending && !worker.joinable()) worker = std::thread([this] { run(); });
        wake.notify_one();
    }
    Status getStatus() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        auto result = previewStatus.preview && previewVisible.load(std::memory_order_relaxed) ? previewStatus : status;
        result.canExport = canExportLocked();
        result.exportMessage = exportMessage;
        return result;
    }
    juce::Result requestExport(const juce::File& destination)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!canExportLocked()) return juce::Result::fail("Wait for the current IR edits to finish preparing.");
        if (destination == juce::File{} || !destination.hasFileExtension("wav")
            || destination == desiredFile || destination == desiredFileB || destination.exists())
            return juce::Result::fail("Choose a new WAV filename; existing files are not overwritten.");
        exportFile = destination; exportTicket = generation.load(); exportShape = preparedShape; exportRate = desiredRate;
        const auto fx = readBaseShape();
        for (const auto index : liveIrTargetIndices) exportShape[index] = fx[index];
        exportBusy = true; exportMessage = "Exporting IR...";
        wake.notify_one();
        return juce::Result::ok();
    }
    std::uint64_t requestedTicket() const noexcept { return generation.load(std::memory_order_acquire); }
    // Audio/lifecycle thread only; worker publication and collection remain separate.
    void adoptReady() noexcept { handoff.adoptReady(); }
    void beginEditTransition(std::uint64_t ticket, double rate) noexcept { handoff.beginEdit(ticket, rate); }
    void cancelTransition() noexcept { handoff.cancelTransition(); }
    Kernel* current() const noexcept { return handoff.current(); }
    Kernel* outgoing() const noexcept { return handoff.outgoing(); }
    int transitionRemaining() const noexcept { return handoff.remaining(); }
    void noteTransitionChunk() noexcept { handoff.noteProcessedChunk(); }
    void blendTransition(float& left, float& right, float oldLeft, float oldRight) noexcept
    { handoff.blend(left, right, oldLeft, oldRight); }
private:
    bool canExportLocked() const noexcept
    {
        return preparedValid && !previewPending && !exportBusy && !pending && !suspended.load(std::memory_order_acquire)
            && status.ticket == generation.load() && preparedShape == readShape();
    }
    IrShape readBaseShape() const noexcept
    {
        auto result = defaultIrShape;
        for (std::size_t i = 0; i < result.size(); ++i)
            if (shapeValues[i] != nullptr) result[i] = shapeValues[i]->load(std::memory_order_relaxed);
        // The blend has no effect with only one selected WAV.
        if (desiredFile == juce::File{} || desiredFileB == juce::File{}) result[20] = 0.0f;
        return sanitiseIrShape(result);
    }
    IrShape readShape() const noexcept { return kernelIrShape(readBaseShape()); }
    void run()
    {
        const BackgroundWorkScope background;
        ConvolutionWorkBudget workBudget;
        juce::AudioBuffer<float> source, sourceB, resampledA, resampledB, composite;
        double sourceRate = 0.0, sourceRateB = 0.0;
        bool filesValid = false;
        juce::String fileError, importNotice;
        float cachedBlend = -1.0f;
        IrWaveform originalWaveform;
        std::uint64_t sourceTicket = 0, revision = 0;
        IrShape attempted = defaultIrShape, observed = defaultIrShape;
        int stablePolls = 0;
        // One exact, display-only edit at a time. Reuse its samples for the
        // settled kernel when possible, rather than repeating the IR transform.
        juce::AudioBuffer<float> previewIr;
        Status previewMeasured;
        IrShape previewShape = defaultIrShape;
        std::uint64_t previewTicket = 0;
        for (;;)
        {
            juce::File file, fileB; double rate = 0; int block = 0; std::uint64_t ticket = 0;
            bool newFile = false, previewOnly = false;
            juce::File exportDestination;
            std::uint64_t requestedExportTicket = 0;
            double desiredExportRate = 0;
            IrShape requestedExportShape = defaultIrShape;
            IrShape shape = defaultIrShape;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait_for(lock, std::chrono::milliseconds(100), [this] { return pending || exportFile != juce::File{} || stopping; });
                if (stopping) return;
                if (exportFile != juce::File{})
                {
                    exportDestination = exportFile; exportFile = juce::File{};
                    requestedExportTicket = exportTicket; requestedExportShape = exportShape; desiredExportRate = exportRate;
                }
                else if (pending)
                {
                    newFile = true; pending = false;
                    file = desiredFile; fileB = desiredFileB; rate = desiredRate; block = desiredBlock; ticket = generation.load();
                    shape = readShape(); observed = attempted = shape; stablePolls = 0;
                }
                else if (!suspended.load(std::memory_order_acquire) && sourceTicket == generation.load() && filesValid && (source.getNumSamples() > 0 || sourceB.getNumSamples() > 0)
                    && desiredRate > 0 && desiredBlock > 0 && engineValue != nullptr
                    && engineValue->load(std::memory_order_relaxed) >= 0.5f)
                {
                    shape = readShape();
                    if (shape != observed) { observed = shape; stablePolls = 0; }
                    else stablePolls = std::min(2, stablePolls + 1);
                    const bool needsEdit = shape != attempted || previewPending;
                    const bool settled = stablePolls >= 2;
                    const bool freshPreview = previewTicket != sourceTicket || previewShape != shape;
                    const bool workAllowed = workBudget.mayStart(ConvolutionWorkBudget::Clock::now(),
                        handoff.busyForWorker(), handoff.workerProgress());
                    if (workAllowed && needsEdit && (settled || (freshPreview && previewVisible.load(std::memory_order_relaxed))))
                    {
                        file = desiredFile; fileB = desiredFileB; rate = desiredRate; block = desiredBlock; ticket = sourceTicket;
                        previewOnly = !settled;
                        if (previewOnly) previewPending = true;
                        else attempted = shape;
                    }
                }
            }
            handoff.collect();
            if (exportDestination != juce::File{})
            {
                juce::String message = "IR export cancelled: response changed. Try again when ready.";
                try
                {
                    // The worker owns all cached samples. Service export before any new file
                    // or edit request can mutate them; the accepted shape is a fixed snapshot.
                    if (filesValid && sourceTicket == requestedExportTicket && cachedBlend == requestedExportShape[20])
                    {
                        const auto* selected = &source;
                        double selectedRate = sourceRate;
                        const auto blend = requestedExportShape[20];
                        if (source.getNumSamples() == 0 || (sourceB.getNumSamples() > 0 && blend >= 100.0f))
                        { selected = &sourceB; selectedRate = sourceRateB; }
                        else if (sourceB.getNumSamples() > 0 && blend > 0.0f)
                        { selected = &composite; selectedRate = std::max(sourceRate, sourceRateB); }
                        auto edited = editIr(*selected, selectedRate, kernelIrShape(requestedExportShape), irFrameLimit(selectedRate, desiredExportRate));
                        renderIrExportFx(edited, selectedRate, requestedExportShape);
                        message = saveExport(exportDestination, edited, selectedRate)
                            ? "IR exported: " + exportDestination.getFileName()
                            : juce::String("IR export failed. Choose a new writable WAV filename.");
                    }
                }
                catch (...) { message = "Unable to export this IR."; }
                { std::lock_guard<std::mutex> lock(mutex); exportBusy = false; exportMessage = message; }
                continue;
            }
            if (ticket == 0) continue;
            const auto workStart = ConvolutionWorkBudget::Clock::now();
            Status next; next.ticket = ticket; next.name = file.getFileName(); next.nameB = fileB.getFileName();
            std::unique_ptr<Kernel> kernel;
            try
            {
                if (newFile)
                {
                    source.setSize(0, 0); sourceB.setSize(0, 0);
                    resampledA.setSize(0, 0); resampledB.setSize(0, 0); composite.setSize(0, 0);
                    sourceRate = sourceRateB = 0.0; sourceTicket = ticket; cachedBlend = -1.0f;
                    filesValid = false; fileError.clear(); importNotice.clear(); originalWaveform = {};
                    previewIr.setSize(0, 0); previewMeasured = {}; previewTicket = 0;
                    const auto loadSlot = [&](const juce::File& chosen, auto& samples, double& sampleRate, const char* slot)
                    {
                        if (chosen == juce::File{}) return;
                        juce::String detail;
                        if (!decode(chosen, samples, sampleRate, rate, detail))
                        {
                            samples.setSize(0, 0); sampleRate = 0.0;
                            if (fileError.isNotEmpty()) fileError += " | ";
                            fileError += juce::String(slot) + ": " + detail;
                        }
                        else if (detail.isNotEmpty())
                        {
                            if (importNotice.isNotEmpty()) importNotice += " | ";
                            importNotice += juce::String(slot) + ": " + detail;
                        }
                    };
                    loadSlot(file, source, sourceRate, "A");
                    loadSlot(fileB, sourceB, sourceRateB, "B");
                    filesValid = source.getNumSamples() > 0 || sourceB.getNumSamples() > 0;
                }
                if (filesValid)
                {
                    const auto* selected = &source;
                    double selectedRate = sourceRate;
                    const float blend = shape[20];
                    if (source.getNumSamples() == 0 || (sourceB.getNumSamples() > 0 && blend >= 100.0f))
                    { selected = &sourceB; selectedRate = sourceRateB; }
                    else if (sourceB.getNumSamples() > 0 && blend > 0.0f)
                    {
                        selectedRate = std::max(sourceRate, sourceRateB);
                        if (cachedBlend != blend)
                        {
                            const auto* a = &source; const auto* b = &sourceB;
                            if (sourceRate != selectedRate)
                            {
                                if (resampledA.getNumSamples() == 0)
                                {
                                    const double requested = source.getNumSamples() * selectedRate / sourceRate;
                                    const int limit = irFrameLimit(selectedRate, rate);
                                    resampledA = resampleIr(source, std::max(1, static_cast<int>(std::lround(std::min(requested, double(limit))))), sourceRate / selectedRate);
                                    if (requested > limit) fadeIrEnd(resampledA, selectedRate);
                                }
                                a = &resampledA;
                            }
                            if (sourceRateB != selectedRate)
                            {
                                if (resampledB.getNumSamples() == 0)
                                {
                                    const double requested = sourceB.getNumSamples() * selectedRate / sourceRateB;
                                    const int limit = irFrameLimit(selectedRate, rate);
                                    resampledB = resampleIr(sourceB, std::max(1, static_cast<int>(std::lround(std::min(requested, double(limit))))), sourceRateB / selectedRate);
                                    if (requested > limit) fadeIrEnd(resampledB, selectedRate);
                                }
                                b = &resampledB;
                            }
                            composite = blendIr(*a, *b, blend * 0.01f);
                        }
                        selected = &composite;
                    }
                    if (cachedBlend != blend)
                    { originalWaveform = IrWaveform::measure(*selected, selectedRate); cachedBlend = blend; }
                    next.originalWaveform = originalWaveform;
                    if (selected->getNumSamples() > 0)
                    {
                        if (previewOnly)
                        {
                            previewIr.setSize(0, 0);
                            previewMeasured = {};
                            previewTicket = ticket; previewShape = shape;
                            previewIr = measureEdit(*selected, selectedRate, rate, shape, next);
                            previewMeasured = next;
                        }
                        else
                        {
                            juce::AudioBuffer<float> ir;
                            if (previewTicket == ticket && previewShape == shape && previewIr.getNumSamples() > 0)
                            {
                                ir = std::move(previewIr);
                                next = previewMeasured;
                            }
                            else
                            {
                                previewIr.setSize(0, 0);
                                ir = measureEdit(*selected, selectedRate, rate, shape, next);
                            }
                            previewMeasured = {}; previewTicket = 0;
                            if (ir.getNumSamples() > 0)
                            {
                                // A long transform may finish after another knob move.
                                // Keep its measured preview but avoid an already-obsolete
                                // FFT build. The final publication check below still handles
                                // changes that occur during the actual FFT preparation.
                                if (!newFile)
                                {
                                    std::lock_guard<std::mutex> lock(mutex);
                                    if (stopping) return;
                                    if (ticket != generation.load() || suspended.load(std::memory_order_acquire))
                                    {
                                        workBudget.completed(workStart, ConvolutionWorkBudget::Clock::now());
                                        continue;
                                    }
                                    if (shape != readShape())
                                    {
                                        previewIr = std::move(ir);
                                        previewMeasured = next;
                                        previewTicket = ticket; previewShape = shape;
                                        previewPending = true;
                                        attempted = shape; attempted[0] = -1.0f; stablePolls = 0;
                                        if (previewVisible.load(std::memory_order_relaxed))
                                        {
                                            next.revision = ++revision;
                                            next.preview = true;
                                            previewStatus = next;
                                        }
                                        workBudget.completed(workStart, ConvolutionWorkBudget::Clock::now());
                                        continue;
                                    }
                                }
                                kernel = build(std::move(ir), selectedRate, rate, block, ticket, next);
                            }
                        }
                    }
                    if (kernel || (previewOnly && previewIr.getNumSamples() > 0))
                    {
                        if (importNotice.isNotEmpty()) next.message += " | " + importNotice;
                        if (source.getNumSamples() > 0 && sourceB.getNumSamples() > 0 && blend > 0.0f && blend < 100.0f
                            && (source.getNumSamples() * selectedRate / sourceRate > irFrameLimit(selectedRate, rate) + 0.5
                                || sourceB.getNumSamples() * selectedRate / sourceRateB > irFrameLimit(selectedRate, rate) + 0.5))
                            next.message += " | Blend cropped to safe duration.";
                        if (fileError.isNotEmpty()) next.message += " | Using valid slot only: " + fileError;
                    }
                }
                else next.message = fileError;
            }
            catch (...)
            {
                if (newFile) filesValid = false;
                next.message = "Unable to prepare this impulse response."; next.response = {};
            }
            workBudget.completed(workStart, ConvolutionWorkBudget::Clock::now());
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (stopping) return;
                if (ticket != generation.load() || suspended.load(std::memory_order_acquire)) continue;
                // A preview is display data only. Publish the latest completed
                // measurement even during movement, never replace the audio kernel.
                if (previewOnly)
                {
                    if (previewIr.getNumSamples() > 0 && next.response.seconds > 0.0f
                        && previewVisible.load(std::memory_order_relaxed))
                    {
                        next.revision = ++revision;
                        next.preview = true;
                        previewStatus = next;
                    }
                    continue;
                }
                // Do not publish outdated kernels when the user resumes moving a control.
                if (!newFile && shape != readShape())
                { attempted = shape; attempted[0] = -1.0f; stablePolls = 0; continue; }
                previewPending = false;
                previewStatus = {};
                next.revision = ++revision;
                if (!kernel && !newFile && status.response.seconds > 0.0f)
                { next.response = status.response; next.decayEnergy = status.decayEnergy; next.originalWaveform = status.originalWaveform;
                  next.editedWaveform = status.editedWaveform; next.message += " Previous IR retained."; }
                preparedValid = kernel != nullptr;
                if (preparedValid) preparedShape = shape;
                status = next;
                if (kernel || newFile)
                    handoff.publish(kernel.release());
            }
        }
    }
    static bool saveExport(const juce::File& destination, const juce::AudioBuffer<float>& ir, double rate)
    {
        if (destination.exists() || !destination.getParentDirectory().isDirectory()) return false;
        juce::TemporaryFile temporary(destination);
        auto stream = temporary.getFile().createOutputStream();
        if (!stream || !stream->getStatus().wasOk() || !writeIrWav(*stream, ir, rate)) return false;
        stream->flush();
        if (!stream->getStatus().wasOk()) return false;
        stream.reset();
        // copy_options::none refuses an existing target, including one created
        // while rendering. Never replace either source WAV or any other file.
        std::error_code ec;
        return std::filesystem::copy_file(
            std::filesystem::u8path(temporary.getFile().getFullPathName().toStdString()),
            std::filesystem::u8path(destination.getFullPathName().toStdString()),
            std::filesystem::copy_options::none, ec) && !ec;
    }
    static bool decode(const juce::File& file, juce::AudioBuffer<float>& source,
                       double& sourceRate, double hostRate, juce::String& detail)
    {
        if (!file.existsAsFile()) { detail = "WAV file missing or inaccessible."; return false; }
        if (!file.hasFileExtension("wav;wave;rf64;bw64")) { detail = "Not a WAV filename."; return false; }
        const auto import = [&](std::uint64_t frames, unsigned channels, double fileRate, auto read)
        {
            const IrImportPlan plan(frames, fileRate, hostRate);
            if (plan.readFrames < 1 || channels < 1 || channels > irChannelBudget) return false;
            if (!readIrSamples(source, plan.readFrames, channels, read)) return false;
            if (plan.rate != fileRate)
                source = resampleIr(source, plan.outputFrames, fileRate / plan.rate);
            sourceRate = plan.rate;
            detail.clear();
            if (channels > 2) detail = "Multichannel WAV folded to stereo";
            if (plan.rate != fileRate)
                detail += (detail.isNotEmpty() ? " | " : "") + juce::String("Resampled to ") + juce::String(plan.rate, 0) + " Hz";
            if (plan.cropped)
            {
                fadeIrEnd(source, sourceRate);
                detail += (detail.isNotEmpty() ? " | " : "") + juce::String("WAV cropped to first ")
                    + juce::String(source.getNumSamples() / sourceRate, 2) + " s (memory limit)";
            }
            return true;
        };
        juce::AudioFormatManager formats; formats.registerFormat(new juce::WavAudioFormat(), true);
        // Stream detection avoids depending on the exact filename extension.
        auto streamForJuce = file.createInputStream();
        std::unique_ptr<juce::AudioFormatReader> reader;
        if (streamForJuce && streamForJuce->getStatus().wasOk())
            reader.reset(formats.createReaderFor(std::move(streamForJuce)));
        if (reader && reader->lengthInSamples > 0 && reader->bitsPerSample <= 32
            && import(static_cast<std::uint64_t>(reader->lengthInSamples), reader->numChannels, reader->sampleRate,
                [&](float* const* dest, int channels, int start, int count) { return reader->read(dest, channels, start, count); })) return true;
        reader.reset();
        std::ifstream stream(std::filesystem::u8path(file.getFullPathName().toStdString()), std::ios::binary);
        IrWaveReader fallback(stream);
        if (fallback.valid && import(fallback.frames, fallback.channels, fallback.rate,
                [&](float* const* dest, int channels, int start, int count) { return fallback.read(dest, channels, start, count); })) return true;
        detail = "Cannot decode WAV. File may be damaged, empty, inaccessible or use an unsupported codec. Try PCM or IEEE float WAV.";
        return false;
    }
    static juce::AudioBuffer<float> measureEdit(const juce::AudioBuffer<float>& source, double sourceRate,
                                                double rate, IrShape shape, Status& status)
    {
        const IrEnvelope envelope(source.getNumSamples(), sourceRate, shape);
        const int limit = irFrameLimit(sourceRate, rate);
        const bool cropped = transformedIrLength(envelope.length, shape) > limit - irPreDelayFrames(sourceRate, shape, limit);
        auto ir = editIr(source, sourceRate, shape, limit);
        const int length = ir.getNumSamples(), channels = ir.getNumChannels();
        std::array<double, Response::bins> energy {};
        auto decayEnergy = std::make_shared<IrDecayEnergy>(length, sourceRate);
        std::array<int, Response::bins> boundaries {};
        for (std::size_t i = 0; i < boundaries.size(); ++i)
            boundaries[i] = static_cast<int>(std::ceil(sourceRate * Response::timeAtFraction(float(i) / float(Response::bins - 1), std::max(Response::maximumSeconds, static_cast<float>(length / sourceRate)))));
        std::size_t bin = 0;
        for (int i = 0; i < length; ++i)
        {
            while (bin + 1 < energy.size() && i >= boundaries[bin + 1]) ++bin;
            for (int c = 0; c < channels; ++c)
            {
                const float x = ir.getSample(c, i);
                if (!std::isfinite(x)) { status.message = "WAV contains invalid audio samples."; return {}; }
                const double sampleEnergy = double(x) * x / channels;
                energy[bin] += sampleEnergy;
                decayEnergy->add(i, sampleEnergy);
            }
        }
        double remaining = 0;
        for (std::size_t i = energy.size(); i-- > 0;) { remaining += energy[i]; energy[i] = remaining; }
        const bool silent = remaining == 0.0;
        Response measured; measured.seconds = static_cast<float>(length / sourceRate);
        if (silent) measured.db.fill(-60.0f);
        else for (std::size_t i = 0; i < energy.size(); ++i)
            measured.db[i] = static_cast<float>(std::clamp(10.0 * std::log10(remaining >= 1.0e-20 ? std::max(1.0e-30, energy[i]) / remaining : std::max(1.0e-6, energy[i] / remaining)), -60.0, 0.0));
        status.response = measured;
        status.decayEnergy = std::move(decayEnergy);
        status.editedWaveform = IrWaveform::measure(ir, sourceRate);
        status.message = juce::String(measured.seconds, 2) + " s | " + (channels == 2 ? "Stereo" : "Mono") + (silent ? " | Silent IR" : " | Normalised");
        if (cropped) status.message += " | Edited IR cropped to safe duration.";
        return ir;
    }
    static std::unique_ptr<Kernel> build(juce::AudioBuffer<float> ir, double sourceRate,
                                        double rate, int block, std::uint64_t ticket, const Status& status)
    {
        const int length = ir.getNumSamples(), channels = ir.getNumChannels();
        const auto& waveform = status.editedWaveform;
        const bool silent = waveform.peak == 0.0f;
        // Short IRs keep uniform partitioning. For long tails use a larger
        // FFT partition for the delayed portion, retaining zero latency.
        const int head = std::max(1024, 4 * block);
        const int partitionHead = length * rate / sourceRate >= std::max(4096, 4 * head) ? head : 0;
        auto result = std::make_unique<Kernel>(block, ticket, partitionHead);
        result->durationSeconds = static_cast<float>(length / sourceRate);
        // Loading BEFORE prepare makes the first requested IR available when
        // prepare returns. No trim: leading silence and deliberate tails survive.
        using C = juce::dsp::Convolution;
        // Avoid float energy underflow/overflow in JUCE normalisation for unusual
        // but finite floating-point files. Preserve the normal input path exactly.
        if (!silent && (waveform.peak < 1.0e-12f || waveform.peak > 1.0e12f))
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < length; ++i)
                    ir.getWritePointer(c)[i] = static_cast<float>(double(ir.getReadPointer(c)[i]) / waveform.peak);
        result->dsp.loadImpulseResponse(std::move(ir), sourceRate,
            channels == 2 ? C::Stereo::yes : C::Stereo::no, C::Trim::no, silent ? C::Normalise::no : C::Normalise::yes);
        result->dsp.prepare({ rate, static_cast<juce::uint32>(block), 2 });
        return result;
    }
    std::array<std::atomic<float>*, irShapeParameters.size()> shapeValues {};
    const std::atomic<float>* engineValue = nullptr;
    mutable std::mutex mutex;
    std::condition_variable wake;
    bool stopping = false, pending = false;
    juce::File desiredFile, desiredFileB;
    double desiredRate = 0;
    int desiredBlock = 0;
    Status status, previewStatus;
    bool previewPending = false;
    std::atomic<bool> previewVisible { false };
    bool preparedValid = false, exportBusy = false;
    IrShape preparedShape = defaultIrShape, exportShape = defaultIrShape;
    juce::File exportFile;
    std::uint64_t exportTicket = 0;
    double exportRate = 0;
    juce::String exportMessage;
    std::atomic<std::uint64_t> generation { 0 };
    std::atomic<bool> suspended { true };
    ConvolutionHandoff<Kernel> handoff;
    std::thread worker;
};
}
