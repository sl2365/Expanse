#pragma once
#include "ExpanseAlgorithmic.h"
#include "ExpanseWetShape.h"
#include "ExpanseBackgroundWork.h"
#include <chrono>
#include <memory>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <cstdint>

namespace expansefx::reverb
{
struct Response
{
    static constexpr std::size_t bins = 207;
    static constexpr float maximumSeconds = 35.0f;
    static constexpr float timeOffset = 0.05f;
    static float fractionAtTime(float seconds, float axisSeconds = maximumSeconds) noexcept
    {
        return std::log1p(std::clamp(seconds, 0.0f, axisSeconds) / timeOffset)
             / std::log1p(axisSeconds / timeOffset);
    }
    static float timeAtFraction(float fraction, float axisSeconds = maximumSeconds) noexcept
    {
        return timeOffset * std::expm1(fraction * std::log1p(axisSeconds / timeOffset));
    }
    std::array<float, bins> db {};
    float seconds = 0.0f;
    bool preview = false;
    Type type = Type::room;
    RoomSpace space = RoomSpace::standard;
    HallSpace hallSpace = HallSpace::concertHall;
    ChamberSpace chamberSpace = ChamberSpace::echoChamber;
    PlateSpace plateSpace = PlateSpace::classic;
    AmbienceSpace ambienceSpace = AmbienceSpace::natural;
    VintageSpace vintageSpace = VintageSpace::eighties;
    SpringSpace springSpace = SpringSpace::twinSpring;
    ShimmerSpace shimmerSpace = ShimmerSpace::classic;
    CloudSpace cloudSpace = CloudSpace::classic;
    GranularSpace granularSpace = GranularSpace::classic;
    ResonatorSpace resonatorSpace = ResonatorSpace::harmonic;
};

// Keep inactive contextual controls out of the graph's change detection.
inline void canonicaliseResponseSettings(AlgorithmicSettings& settings, Type type) noexcept
{
    for (std::size_t i = 14; i < settings.size(); ++i)
    {
        const bool used = (i < 16 && type == Type::shimmer)
            || (i >= 16 && i < 18 && type == Type::granular)
            || (i >= 18 && i < 20 && type == Type::spring)
            || (i >= 20 && type == Type::designer);
        if (!used) settings[i] = parameters[i].initial;
    }
}

// Editor-owned worker: one independent algorithmic engine, latest pending request.
// Preview renders finish even if a newer preview arrives, preventing starvation
// during continuous movement. A superseded full-rate render can be cancelled.
class RoomResponse
{
public:
    RoomResponse() : worker([this] { run(); }) {}
    ~RoomResponse()
    {
        { std::lock_guard<std::mutex> lock(mutex); stopping.store(true); }
        wake.notify_one(); worker.join();
    }
    void request(const AlgorithmicSettings& settings, int sampleRate, bool preview = false, Type type = Type::room, RoomSpace space = RoomSpace::standard, HallSpace hallSpace = HallSpace::concertHall, ChamberSpace chamberSpace = ChamberSpace::echoChamber, PlateSpace plateSpace = PlateSpace::classic, AmbienceSpace ambienceSpace = AmbienceSpace::natural, VintageSpace vintageSpace = VintageSpace::eighties, SpringSpace springSpace = SpringSpace::twinSpring, ShapeSettings shapeSettings = {}, ShimmerSpace shimmerSpace = ShimmerSpace::classic, CloudSpace cloudSpace = CloudSpace::classic, GranularSpace granularSpace = GranularSpace::classic, ResonatorSpace resonatorSpace = ResonatorSpace::harmonic)
    {
        { std::lock_guard<std::mutex> lock(mutex);
          pendingSettings = settings; pendingRate = sampleRate; pendingPreview = preview; pendingType = type; pendingSpace = space; pendingHallSpace = hallSpace; pendingChamberSpace = chamberSpace; pendingPlateSpace = plateSpace; pendingAmbienceSpace = ambienceSpace; pendingVintageSpace = vintageSpace; pendingSpringSpace = springSpace; pendingShimmerSpace = shimmerSpace; pendingCloudSpace = cloudSpace; pendingGranularSpace = granularSpace; pendingResonatorSpace = resonatorSpace; pendingShape = shapeSettings;
          generation.fetch_add(1); pending = true; }
        wake.notify_one();
    }
    void cancel()
    {
        std::lock_guard<std::mutex> lock(mutex);
        cancellation.fetch_add(1, std::memory_order_relaxed);
        pending = ready = false;
    }
    bool take(Response& response)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!ready) return false;
        response = result; ready = false; return true;
    }
private:
    void run()
    {
        const BackgroundWorkScope background;
        struct Cache { std::unique_ptr<Algorithmic> engine; int rate = 0; Type type = Type::room; };
        std::array<Cache, 2> caches;
        WetShape wetShape;
        for (;;)
        {
            AlgorithmicSettings settings; int rate; bool preview; Type type; RoomSpace space; HallSpace hallSpace; ChamberSpace chamberSpace; PlateSpace plateSpace; AmbienceSpace ambienceSpace; VintageSpace vintageSpace; SpringSpace springSpace; ShimmerSpace shimmerSpace; CloudSpace cloudSpace; GranularSpace granularSpace; ResonatorSpace resonatorSpace; ShapeSettings shapeSettings; std::uint64_t ticket, cancelTicket;
            { std::unique_lock<std::mutex> lock(mutex);
              wake.wait(lock, [this] { return pending || stopping.load(); });
              if (stopping.load()) return;
              settings = pendingSettings; rate = pendingRate; preview = pendingPreview; type = pendingType; space = pendingSpace; hallSpace = pendingHallSpace; chamberSpace = pendingChamberSpace; plateSpace = pendingPlateSpace; ambienceSpace = pendingAmbienceSpace; vintageSpace = pendingVintageSpace; springSpace = pendingSpringSpace; shimmerSpace = pendingShimmerSpace; cloudSpace = pendingCloudSpace; granularSpace = pendingGranularSpace; resonatorSpace = pendingResonatorSpace; shapeSettings = pendingShape;
              ticket = generation.load(); cancelTicket = cancellation.load(); pending = false; }
            auto& cache = caches[preview ? 0u : 1u];
            if (!cache.engine || cache.rate != rate || cache.type != type)
            {
                cache.engine.reset();
                cache.engine = std::make_unique<Algorithmic>();
                cache.engine->prepare(rate, settings, type, space, hallSpace, chamberSpace, plateSpace, ambienceSpace, vintageSpace, springSpace, shimmerSpace, cloudSpace, granularSpace, resonatorSpace, true);
                cache.rate = rate; cache.type = type;
            }
            else { cache.engine->sleep(); cache.engine->setSettings(settings, type, space, hallSpace, chamberSpace, plateSpace, ambienceSpace, vintageSpace, springSpace, shimmerSpace, cloudSpace, granularSpace, resonatorSpace); }
            auto& engine = *cache.engine;
            wetShape.prepare(rate, shapeSettings);
            Response measured;
            measured.preview = preview; measured.type = type; measured.space = space; measured.hallSpace = hallSpace; measured.chamberSpace = chamberSpace; measured.plateSpace = plateSpace; measured.ambienceSpace = ambienceSpace; measured.vintageSpace = vintageSpace; measured.springSpace = springSpace; measured.shimmerSpace = shimmerSpace; measured.cloudSpace = cloudSpace; measured.granularSpace = granularSpace; measured.resonatorSpace = resonatorSpace;
            // Allow the extended band target to decay before reverse integration.
            const float baseTime = settings[0];
            const float spaceHighRatio = type == Type::plate ? plateProfiles[static_cast<std::size_t>(std::clamp(static_cast<int>(plateSpace), 0, plateSpaceCount - 1))].highRatio
                : type == Type::hall ? std::max(1.0f, hallProfiles[static_cast<std::size_t>(std::clamp(static_cast<int>(hallSpace), 0, hallSpaceCount - 1))].highRatio)
                : type == Type::chamber ? std::max(1.0f, chamberProfiles[static_cast<std::size_t>(std::clamp(static_cast<int>(chamberSpace), 0, chamberSpaceCount - 1))].highRatio)
                : type == Type::ambience ? std::max(1.0f, ambienceProfiles[static_cast<std::size_t>(std::clamp(static_cast<int>(ambienceSpace), 0, ambienceSpaceCount - 1))].highRatio)
                : type == Type::vintage ? std::max(1.0f, vintageProfiles[static_cast<std::size_t>(std::clamp(static_cast<int>(vintageSpace), 0, vintageSpaceCount - 1))].highRatio)
                : type == Type::spring ? std::max(1.0f, springProfiles[static_cast<std::size_t>(std::clamp(static_cast<int>(springSpace), 0, springSpaceCount - 1))].highRatio)
                : type == Type::shimmer ? std::max(1.0f, shimmerProfiles[static_cast<std::size_t>(std::clamp(static_cast<int>(shimmerSpace), 0, shimmerSpaceCount - 1))].highRatio)
                : 1.0f;
            const float renderTime = std::min(30.0f, baseTime * std::max({1.0f, settings[12] * 0.01f, settings[13] * 0.01f * spaceHighRatio}));
            measured.seconds = std::min(Response::maximumSeconds,
                std::max(0.20f, settings[2] * 0.001f + renderTime * 1.15f + (type == Type::granular ? 1.20f : (type == Type::designer || type == Type::cloud || type == Type::hall || type == Type::vintage || type == Type::spring || type == Type::shimmer) ? 0.50f : type == Type::chamber ? 0.20f : type == Type::plate ? 0.50f : type == Type::ambience ? 0.50f : 0.12f)));
            if (usesShapeRelease(shapeSettings.mode))
                measured.seconds = std::min(Response::maximumSeconds, std::max(measured.seconds, shapeSettings.seconds() + shapeSettings.release() + 0.10f));
            const auto total = static_cast<std::size_t>(std::ceil(measured.seconds * rate));
            std::array<double, Response::bins> energy {};
            std::array<std::size_t, Response::bins> boundaries {};
            for (std::size_t i = 0; i < boundaries.size(); ++i)
                boundaries[i] = static_cast<std::size_t>(std::ceil(rate * Response::timeAtFraction(
                    float(i) / float(Response::bins - 1))));
            std::size_t bin = 0;
            bool cancelled = false;
            auto burstStart = std::chrono::steady_clock::now();
            for (std::size_t i = 0; i < total; ++i)
            {
                if ((i & 1023u) == 0)
                {
                    if (stopping.load(std::memory_order_relaxed)
                        || cancellation.load(std::memory_order_relaxed) != cancelTicket
                        || (!preview && generation.load(std::memory_order_relaxed) != ticket))
                    { cancelled = true; break; }
                    // Bound uninterrupted offline bursts. Sleep only after a
                    // real work interval, not per sample or on the audio thread.
                    if (std::chrono::steady_clock::now() - burstStart >= std::chrono::milliseconds(8))
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                        burstStart = std::chrono::steady_clock::now();
                    }
                }
                while (bin + 1 < Response::bins && i >= boundaries[bin + 1]) ++bin;
                const float impulse = i == 0 ? 1.0f : 0.0f;
                auto wet = engine.process(impulse, impulse);
                wetShape.apply(impulse, impulse, wet.left, wet.right);
                energy[bin] += 0.5 * (double(wet.left) * wet.left + double(wet.right) * wet.right);
            }
            if (cancelled) continue;
            // Schroeder-style reverse integration: remaining energy at each
            // fixed time, not a peak-relative RMS whose bins change with decay.
            double remaining = 0.0;
            for (std::size_t i = energy.size(); i-- > 0;)
            { remaining += energy[i]; energy[i] = remaining; }
            const double reference = std::max(1.0e-30, energy[0]);
            for (std::size_t i = 0; i < energy.size(); ++i)
                measured.db[i] = static_cast<float>(std::clamp(10.0 * std::log10(
                    std::max(1.0e-30, energy[i]) / reference), -60.0, 0.0));
            { std::lock_guard<std::mutex> lock(mutex);
              if (!stopping.load() && cancellation.load() == cancelTicket && (preview || generation.load() == ticket))
              { result = measured; ready = true; } }
        }
    }
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic<std::uint64_t> generation { 0 }, cancellation { 0 };
    std::atomic<bool> stopping { false };
    AlgorithmicSettings pendingSettings {};
    int pendingRate = 44100;
    bool pending = false, pendingPreview = false, ready = false;
    Type pendingType = Type::room;
    RoomSpace pendingSpace = RoomSpace::standard;
    HallSpace pendingHallSpace = HallSpace::concertHall;
    ChamberSpace pendingChamberSpace = ChamberSpace::echoChamber;
    PlateSpace pendingPlateSpace = PlateSpace::classic;
    AmbienceSpace pendingAmbienceSpace = AmbienceSpace::natural;
    VintageSpace pendingVintageSpace = VintageSpace::eighties;
    SpringSpace pendingSpringSpace = SpringSpace::twinSpring;
    ShimmerSpace pendingShimmerSpace = ShimmerSpace::classic;
    CloudSpace pendingCloudSpace = CloudSpace::classic;
    GranularSpace pendingGranularSpace = GranularSpace::classic;
    ResonatorSpace pendingResonatorSpace = ResonatorSpace::harmonic;
    ShapeSettings pendingShape {};
    Response result;
    std::thread worker;
};
}
