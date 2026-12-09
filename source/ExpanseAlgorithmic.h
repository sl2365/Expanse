#pragma once
#include "ExpanseRoom.h"
#include "ExpanseReverbParameters.h"
#include "ExpanseAlgorithmicTone.h"
#include "ExpanseAlgorithmicModulation.h"
#include "ExpanseHall.h"
#include "ExpanseChamber.h"
#include "ExpansePlate.h"
#include "ExpanseAmbience.h"
#include "ExpanseVintage.h"
#include "ExpanseSpring.h"
#include "ExpanseShimmer.h"
#include "ExpanseCloud.h"
#include "ExpanseGranular.h"
#include "ExpanseResonator.h"
#include "ExpanseDesigner.h"

namespace expansefx::reverb
{
enum class Type { ambience = 0, chamber, cloud, designer, granular, hall, plate, resonator, room, shimmer, spring, vintage };
inline constexpr int typeCount = 12;
inline constexpr std::array<const char*, typeCount> typeNames {{ "Ambience", "Chamber", "Cloud", "Designer", "Granular", "Hall", "Plate", "Resonator", "Room", "Shimmer", "Spring", "Vintage" }};
inline constexpr auto typeParameterId = "reverbType";

// All networks are preallocated. A selection starts a 30 ms transition from
// the current mixture, including interrupted transitions, to the new engine.
// Only selected/outgoing engines process; inactive tails are logically reset.
class Algorithmic
{
public:
    void prepare(double rate, const AlgorithmicSettings& values, Type type, RoomSpace space = RoomSpace::standard, HallSpace hallSpace = HallSpace::concertHall, ChamberSpace chamberSpace = ChamberSpace::echoChamber, PlateSpace plateSpace = PlateSpace::classic, AmbienceSpace ambienceSpace = AmbienceSpace::natural, VintageSpace vintageSpace = VintageSpace::eighties, SpringSpace springSpace = SpringSpace::twinSpring, ShimmerSpace shimmerSpace = ShimmerSpace::classic, CloudSpace cloudSpace = CloudSpace::classic, GranularSpace granularSpace = GranularSpace::classic, ResonatorSpace resonatorSpace = ResonatorSpace::harmonic, bool responseOnly = false)
    {
        const auto settings = coreSettings(values);
        tone.prepare(rate); modulation.prepare(rate);
        // Offline measurement needs only the selected network; live audio still preallocates every type.
        if (!responseOnly || type == Type::room) room.prepare(rate, settings, space, values[12], values[13]);
        if (!responseOnly || type == Type::hall) hall.prepare(rate, settings, hallSpace, values[12], values[13]);
        if (!responseOnly || type == Type::chamber) chamber.prepare(rate, settings, chamberSpace, values[12], values[13]);
        if (!responseOnly || type == Type::plate) plate.prepare(rate, settings, plateSpace, values[12], values[13]);
        if (!responseOnly || type == Type::ambience) ambience.prepare(rate, settings, ambienceSpace, values[12], values[13]);
        if (!responseOnly || type == Type::vintage) vintage.prepare(rate, settings, vintageSpace, values[12], values[13]);
        if (!responseOnly || type == Type::spring) spring.prepare(rate, settings, springSpace, values[12], values[13], values[18], values[19]);
        if (!responseOnly || type == Type::shimmer) shimmer.prepare(rate, settings, values[12], values[13], values[14], values[15], shimmerSpace);
        if (!responseOnly || type == Type::cloud) cloud.prepare(rate, settings, cloudSpace, values[12], values[13]);
        if (!responseOnly || type == Type::granular) granular.prepare(rate, settings, granularSpace, values[12], values[13], values[16], values[17]);
        if (!responseOnly || type == Type::resonator) resonator.prepare(rate, settings, resonatorSpace, values[12], values[13]);
        if (!responseOnly || type == Type::designer) designer.prepare(rate, settings, values[12], values[13], values[20], values[21], values[22], values[23], values[24], values[25]);
        fadeLength = std::max(1, static_cast<int>(rate * 0.030));
        spaceFadeDownStep = 1.0f / static_cast<float>(std::max(1, static_cast<int>(rate * 0.025)));
        spaceFadeUpStep = 1.0f / static_cast<float>(std::max(1, static_cast<int>(rate * 0.100)));
        sleep();
        setSettings(values, type, space, hallSpace, chamberSpace, plateSpace, ambienceSpace, vintageSpace, springSpace, shimmerSpace, cloudSpace, granularSpace, resonatorSpace);
    }
    void sleep() noexcept
    {
        for (int i = 0; i < typeCount; ++i) deactivate(i);
        weights.fill(0.0f); remaining = 0; target = -1; tone.reset(); modulation.reset();
    }
    void setSettings(const AlgorithmicSettings& values, Type type, RoomSpace space = RoomSpace::standard, HallSpace hallSpace = HallSpace::concertHall, ChamberSpace chamberSpace = ChamberSpace::echoChamber, PlateSpace plateSpace = PlateSpace::classic, AmbienceSpace ambienceSpace = AmbienceSpace::natural, VintageSpace vintageSpace = VintageSpace::eighties, SpringSpace springSpace = SpringSpace::twinSpring, ShimmerSpace shimmerSpace = ShimmerSpace::classic, CloudSpace cloudSpace = CloudSpace::classic, GranularSpace granularSpace = GranularSpace::classic, ResonatorSpace resonatorSpace = ResonatorSpace::harmonic) noexcept
    {
        tone.set(values[8], values[9]);
        modulation.set(values[10], values[11], values[6]);
        const int next = std::clamp(static_cast<int>(type), 0, typeCount - 1);
        if (target < 0)
        {
            target = next; weights[next] = 1.0f; remaining = 0; tone.reset(); modulation.reset();
        }
        else if (target != next)
        {
            target = next; start = weights; remaining = fadeLength;
        }
        // Keep the old geometry until its output is inaudible. A request is
        // coalesced to the newest profile; ordinary knob changes still use
        // the engine's own parameter smoothing. No additional tanks/buffers.
        const std::array<int, typeCount> requested {{
            static_cast<int>(ambienceSpace), static_cast<int>(chamberSpace), static_cast<int>(cloudSpace), 0, static_cast<int>(granularSpace),
            static_cast<int>(hallSpace), static_cast<int>(plateSpace), static_cast<int>(resonatorSpace), static_cast<int>(space),
            static_cast<int>(shimmerSpace), static_cast<int>(springSpace), static_cast<int>(vintageSpace) }};
        pendingValues = values;
        for (int i = 0; i < typeCount; ++i)
        {
            if (i != target && weights[i] == 0.0f)
            { deactivate(i); continue; }
            auto& transition = spaceTransitions[i];
            transition.requested = requested[i];
            if (!awake[i])
            {
                transition.active = transition.requested;
                transition.gain = 1.0f;
                configure(i, transition.active, values);
                resetType(i);
                awake[i] = true;
            }
            else configure(i, transition.active, values);
        }
    }
    Stereo process(float l, float r) noexcept
    {
        if (target < 0) return {};
        if (remaining == 0) return modulation.process(tone.process(processType(target, l, r)));
        const float t = static_cast<float>(fadeLength - --remaining) / static_cast<float>(fadeLength);
        Stereo result {};
        for (int i = 0; i < typeCount; ++i)
        {
            weights[i] = start[i] * (1.0f - t) + (i == target ? t : 0.0f);
            if (!awake[i]) continue;
            const auto wet = processType(i, l, r);
            result.left += weights[i] * wet.left;
            result.right += weights[i] * wet.right;
        }
        if (remaining == 0)
            for (int i = 0; i < typeCount; ++i) if (i != target) deactivate(i);
        return modulation.process(tone.process(result));
    }
    bool isSleeping() const noexcept { return target < 0; }
private:
    static Settings coreSettings(const AlgorithmicSettings& values) noexcept
    {
        Settings result {};
        std::copy_n(values.begin(), result.size(), result.begin());
        return result;
    }
    void configure(int i, int profile, const AlgorithmicSettings& values) noexcept
    {
        const auto settings = coreSettings(values);
        switch (static_cast<Type>(i))
        {
            case Type::ambience: ambience.setSettings(settings, static_cast<AmbienceSpace>(profile), values[12], values[13]); break;
            case Type::chamber: chamber.setSettings(settings, static_cast<ChamberSpace>(profile), values[12], values[13]); break;
            case Type::cloud: cloud.setSettings(settings, static_cast<CloudSpace>(profile), values[12], values[13]); break;
            case Type::designer: designer.setSettings(settings, values[12], values[13], values[20], values[21], values[22], values[23], values[24], values[25]); break;
            case Type::granular: granular.setSettings(settings, static_cast<GranularSpace>(profile), values[12], values[13], values[16], values[17]); break;
            case Type::hall: hall.setSettings(settings, static_cast<HallSpace>(profile), values[12], values[13]); break;
            case Type::plate: plate.setSettings(settings, static_cast<PlateSpace>(profile), values[12], values[13]); break;
            case Type::resonator: resonator.setSettings(settings, static_cast<ResonatorSpace>(profile), values[12], values[13]); break;
            case Type::room: room.setSettings(settings, static_cast<RoomSpace>(profile), values[12], values[13]); break;
            case Type::shimmer: shimmer.setSettings(settings, values[12], values[13], values[14], values[15], static_cast<ShimmerSpace>(profile)); break;
            case Type::spring: spring.setSettings(settings, static_cast<SpringSpace>(profile), values[12], values[13], values[18], values[19]); break;
            case Type::vintage: vintage.setSettings(settings, static_cast<VintageSpace>(profile), values[12], values[13]); break;
        }
    }
    Stereo processType(int i, float l, float r) noexcept
    {
        auto& transition = spaceTransitions[i];
        if (transition.active != transition.requested)
        {
            transition.gain = std::max(0.0f, transition.gain - spaceFadeDownStep);
            if (transition.gain == 0.0f)
            {
                // Reset the outgoing history before using a different delay
                // geometry. The new tail starts at zero gain, not at old taps.
                transition.active = transition.requested;
                configure(i, transition.active, pendingValues);
                resetType(i);
            }
        }
        else if (transition.gain < 1.0f)
            transition.gain = std::min(1.0f, transition.gain + spaceFadeUpStep);
        auto wet = renderType(i, l, r);
        if (transition.gain != 1.0f)
        {
            // Smoothstep avoids abrupt changes in fade slope at either end.
            const float g = transition.gain * transition.gain * (3.0f - 2.0f * transition.gain);
            wet.left *= g; wet.right *= g;
        }
        return wet;
    }
    Stereo renderType(int i, float l, float r) noexcept
    {
        switch (static_cast<Type>(i)) {
            case Type::ambience: return ambience.process(l,r);
            case Type::chamber: return chamber.process(l,r);
            case Type::cloud: return cloud.process(l,r);
            case Type::designer: return designer.process(l,r);
            case Type::granular: return granular.process(l,r);
            case Type::hall: return hall.process(l,r);
            case Type::plate: return plate.process(l,r);
            case Type::resonator: return resonator.process(l,r);
            case Type::room: return room.process(l,r);
            case Type::shimmer: return shimmer.process(l,r);
            case Type::spring: return spring.process(l,r);
            case Type::vintage: return vintage.process(l,r);
        }
        return {};
    }
    void resetType(int i) noexcept
    {
        switch (static_cast<Type>(i)) {
            case Type::ambience: ambience.reset(); break;
            case Type::chamber: chamber.reset(); break;
            case Type::cloud: cloud.reset(); break;
            case Type::designer: designer.reset(); break;
            case Type::granular: granular.reset(); break;
            case Type::hall: hall.reset(); break;
            case Type::plate: plate.reset(); break;
            case Type::resonator: resonator.reset(); break;
            case Type::room: room.reset(); break;
            case Type::shimmer: shimmer.reset(); break;
            case Type::spring: spring.reset(); break;
            case Type::vintage: vintage.reset(); break;
        }
    }
    void deactivate(int i) noexcept
    {
        if (!awake[i]) return;
        resetType(i);
        awake[i] = false;
        spaceTransitions[i] = {};
    }
    struct SpaceTransition { int active = 0, requested = 0; float gain = 1.0f; };
    std::array<SpaceTransition, typeCount> spaceTransitions {};
    AlgorithmicSettings pendingValues {};
    float spaceFadeDownStep = 1.0f, spaceFadeUpStep = 1.0f;
    AlgorithmicTone tone;
    AlgorithmicModulation modulation;
    Room room;
    Hall hall;
    Chamber chamber;
    Plate plate;
    Ambience ambience;
    Vintage vintage;
    Spring spring;
    Shimmer shimmer;
    Cloud cloud;
    Granular granular;
    Designer designer;
    Resonator resonator;
    std::array<float, typeCount> weights {}, start {};
    std::array<bool, typeCount> awake {};
    int fadeLength = 1, remaining = 0, target = -1;
};
}
