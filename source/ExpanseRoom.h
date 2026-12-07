#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace expansefx::reverb
{
using Settings = std::array<float, 8>;
enum class RoomSpace { bathroom, bedroom, garage, livingRoom, standard, studio };
inline constexpr int roomSpaceCount = 6;
inline constexpr auto roomSpaceParameterId = "roomSpace";
inline constexpr std::array<const char*, roomSpaceCount> roomSpaceNames {{ "Bathroom", "Bedroom", "Garage", "Living Room", "Standard", "Studio" }};
struct RoomProfile
{
    float scale, highRatio, diffusionScale, earlyScale, lateScale, brightness, wetTrim;
    std::array<float, 8> lineScale;
    std::array<float, 6> taps, weights;
};
// Acoustic geometries, surface absorption and reflection balance; not knob presets.
inline constexpr std::array<RoomProfile, roomSpaceCount> roomProfiles {{
    {0.34f, 1.0f, .60f, 1.45f, .74f, 1.0f, .80f, {1.0f,.88f,1.12f,.94f,1.02f,.91f,1.08f,.96f}, {.0021f,.0043f,.0065f,.0087f,.0111f,.0159f}, {.54f,.43f,.31f,-.25f,.21f,.16f}},
    {0.54f, 0.40f, 1.10f, .62f, .82f, .38f, 1.50f, {.92f,1.11f,.91f,1.04f,.96f,1.07f,.94f,1.01f}, {.0032f,.0069f,.0118f,.0185f,.0271f,.0383f}, {.40f,.23f,-.18f,.12f,-.08f,.05f}},
    {1.55f, 0.94f, .65f, 1.20f, 1.15f, .94f, .95f, {1.09f,.93f,1.06f,.87f,1.03f,.97f,1.09f,.96f}, {.0048f,.0121f,.0195f,.0327f,.0489f,.0741f}, {.47f,.37f,-.30f,.27f,-.21f,.17f}},
    {0.95f, 0.66f, .90f, .90f, .95f, .73f, 1.20f, {.98f,1.05f,.94f,1.09f,.91f,1.03f,1.02f,.96f}, {.0042f,.0093f,.0157f,.0249f,.0351f,.0467f}, {.44f,.29f,-.22f,.17f,-.12f,.09f}},
    {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, {1,1,1,1,1,1,1,1}, {.0031f,.0077f,.0133f,.0211f,.0343f,.0491f}, {.48f,.34f,-.26f,.22f,-.17f,.12f}},
    {0.76f, 0.48f, 1.28f, .38f, 1.05f, .58f, 1.35f, {1.04f,.96f,1.10f,.90f,1.07f,.93f,1.02f,.98f}, {.0037f,.0089f,.0149f,.0221f,.0307f,.0421f}, {.31f,.22f,-.16f,.12f,-.09f,.06f}}
}};
struct Stereo { float left = 0.0f, right = 0.0f; };

// All storage is allocated in prepare(). Logical reset invalidates old samples
// without clearing large buffers on the audio thread. Linear fractional reads
// are bounded interpolations (including at the beginning of a fresh buffer).
class DelayLine
{
public:
    void prepare(std::size_t maximum)
    {
        std::size_t n = 1;
        while (n < maximum + 2) n *= 2;
        data.assign(n, 0.0f); mask = n - 1; reset();
    }
    void reset() noexcept { write = valid = 0; }
    float read(float delay) const noexcept
    {
        const auto i = static_cast<std::size_t>(delay);
        const float fraction = delay - static_cast<float>(i);
        const float a = i <= valid ? data[(write - i) & mask] : 0.0f;
        const float b = i + 1 <= valid ? data[(write - i - 1) & mask] : 0.0f;
        return a + fraction * (b - a);
    }
    void push(float x) noexcept
    {
        data[write] = x; write = (write + 1) & mask;
        if (valid < mask) ++valid;
    }
private:
    std::vector<float> data;
    std::size_t mask = 0, write = 0, valid = 0;
};

// Eight-line stereo FDN, orthogonal butterfly feedback, four stereo output
// diffusion stages and independent stereo early reflections. No allocation,
// locks, transcendental functions or host access in the per-sample path.
class Room
{
public:
    void prepare(double sampleRate, const Settings& initial, RoomSpace space = RoomSpace::standard, float lowTime = 100.0f, float highTime = 100.0f)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * 0.500f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * 0.280f) + 4);
        for (std::size_t i = 0; i < lines.size(); ++i)
            lines[i].prepare(static_cast<std::size_t>(rate * lineSeconds[i] * 10.0f) + 4);
        for (std::size_t i = 0; i < diffusers.size(); ++i)
        {
            diffuserDelay[i] = std::max(1.0f, std::round(rate * diffuserSeconds[i]));
            diffusers[i].prepare(static_cast<std::size_t>(diffuserDelay[i]) + 4);
        }
        fast = 1.0f - std::exp(-1.0f / (0.020f * rate));
        slow = 1.0f - std::exp(-1.0f / (0.100f * rate));
        tonePole = 1.0f - std::exp(-6.283185307f * 1800.0f / rate);
        configured = false;
        setSettings(initial, space, lowTime, highTime);
        reset();
    }
    void reset() noexcept
    {
        for (auto& d : pre) d.reset();
        for (auto& d : early) d.reset();
        for (auto& d : lines) d.reset();
        for (auto& d : diffusers) d.reset();
        low.fill(0.0f);
        toneLowL = toneLowR = 0.0f;
        current = target;
        earlyMoving = false;
    }
    void setSettings(const Settings& values, RoomSpace space = RoomSpace::standard, float lowTime = 100.0f, float highTime = 100.0f) noexcept
    {
        space = static_cast<RoomSpace>(std::clamp(static_cast<int>(space), 0, roomSpaceCount - 1));
        const bool spaceChanged = space != previousSpace;
        lowTime = std::clamp(lowTime * 0.01f, 0.5f, 2.0f);
        highTime = std::clamp(highTime * 0.01f, 0.5f, 2.0f);
        const bool bandChanged = lowTime != previousLowTime || highTime != previousHighTime;
        if (configured && values == previous && !spaceChanged && !bandChanged) return;
        const bool first = !configured || spaceChanged;
        const auto& profile = roomProfiles[static_cast<std::size_t>(space)];
        auto percent = [&](std::size_t i) { return std::clamp(values[i] * 0.01f, 0.0f, 1.0f); };
        const float density = percent(4);
        if (first || bandChanged || values[0] != previous[0] || values[1] != previous[1] || values[4] != previous[4] || values[5] != previous[5])
        {
            const float size = (0.25f + 1.50f * percent(1)) * profile.scale;
            const float rt = std::clamp(values[0], 0.1f, 30.0f);
            // TIME is the base RT60; LO TIME and HI TIME scale the
            // band targets. DAMPING and SPACE determine high-band absorption.
            // Scale loss by the actual loop duration.
            const float damping = percent(5);
            const float highRtRatio = (1.0f - 0.90f * damping) * profile.highRatio;
            // Keep both band RT60 targets within the existing 30 s time envelope.
            // The high ratio still includes the space and damping absorption.
            const float lowRatio = std::min(lowTime, 30.0f / rt);
            const float highRatio = std::min(highRtRatio * highTime, 30.0f / rt);
            const float cutoff = 4200.0f - 3000.0f * damping;
            target.dampingPole = 1.0f - std::exp(-6.283185307f * cutoff / rate);
            // Also shape the reflected sound itself: audible even with short TIME.
            target.brightness = profile.brightness * (1.0f - 0.78f * damping * damping);
            target.size = size;
            for (std::size_t i = 0; i < lines.size(); ++i)
            {
                // Low density deliberately separates recurrences in time, not just
                // reduces the initial number of excited paths. Recalculate loss
                // using the real loop length so band RT60 targets remain meaningful.
                const float sparse = 1.0f - density;
                const float spacing = 1.0f + 2.2f * sparse * sparse * sparse;
                target.delay[i] = std::max(1.0f, std::round(rate * lineSeconds[i] * size * profile.lineScale[i] * spacing));
                const float seconds = static_cast<float>(target.delay[i]) / rate;
                const float loss = -6.907755279f * seconds / rt;
                target.gain[i] = std::exp(loss / lowRatio);
                target.highGain[i] = std::exp(loss / highRatio);
            }
        }
        if (first || values[2] != previous[2]) target.pre = rate * std::clamp(values[2], 0.0f, 500.0f) * 0.001f;
        if (first || values[3] != previous[3])
        {
            const float amount = percent(3);
            // Scatter the audible reflections themselves, rather than only
            // the excitation that is subsequently obscured by the tank.
            target.diffusionDirect = amount >= 1.0f ? 0.0f : std::cos(1.570796327f * amount);
            target.diffusionMix = std::sin(1.570796327f * amount);
            target.diffusion = std::clamp(0.56f * profile.diffusionScale, 0.40f, 0.69f);
        }
        if (first || values[4] != previous[4])
        {
            const float angle = 0.78539816f * density * density * density;
            target.cosine = std::cos(angle); target.sine = std::sin(angle);
            // Two sparse paths at zero, progressively excite the remaining six.
            // Normalize the injection vector so density is not just a gain knob.
            const float extra = density * density * density;
            const float norm = 1.0f / std::sqrt(2.0f + 6.0f * extra * extra);
            target.primaryInput = norm; target.extraInput = norm * extra;
        }
        if (first || values[6] != previous[6])
        {
            const float width = std::clamp(values[6] * 0.01f, 0.0f, 2.0f);
            target.width = width <= 1.0f ? width : 1.0f + 1.4f * (width - 1.0f);
            target.widthNorm = target.width > 1.0f ? std::sqrt(2.0f / (1.0f + target.width * target.width)) : 1.0f;
        }
        target.balance = percent(7);
        if (first || values[4] != previous[4])
        {
            earlyMoving = true;
            target.lateLevel = profile.lateScale;
            target.wetTrim = profile.wetTrim;
            // Density also applies to the early field. Keep two distinct first
            // reflections at zero and progressively introduce the other four.
            float fullEnergy = 0.0f, selectedEnergy = 0.0f;
            for (std::size_t i = 0; i < profile.taps.size(); ++i)
            {
                target.earlyTimes[i] = profile.taps[i];
                const float weight = profile.weights[i];
                const float selected = weight * (i < 2 ? 1.0f : density * density);
                target.earlyLevels[i] = selected;
                fullEnergy += weight * weight; selectedEnergy += selected * selected;
            }
            const float norm = profile.earlyScale * std::sqrt(fullEnergy / std::max(0.000001f, selectedEnergy));
            for (auto& level : target.earlyLevels) level *= norm;
        }
        previous = values; previousSpace = space;
        previousLowTime = lowTime; previousHighTime = highTime; configured = true;
    }
    Stereo process(float left, float right) noexcept
    {
        auto smooth = [](float& a, float b, float k) { a += (b - a) * k; };
        smooth(current.size, target.size, slow);
        // Bound read-head motion; abrupt large pre-delay changes cannot skip
        // through the delay buffer or cause a discontinuous tap jump.
        current.pre += std::clamp((target.pre - current.pre) * slow, -0.45f, 0.45f);
        smooth(current.diffusion, target.diffusion, fast);
        smooth(current.diffusionMix, target.diffusionMix, fast);
        smooth(current.diffusionDirect, target.diffusionDirect, fast);
        smooth(current.primaryInput, target.primaryInput, fast);
        smooth(current.extraInput, target.extraInput, fast);
        smooth(current.dampingPole, target.dampingPole, fast);
        smooth(current.brightness, target.brightness, fast);
        smooth(current.lateLevel, target.lateLevel, fast);
        smooth(current.cosine, target.cosine, fast); smooth(current.sine, target.sine, fast);
        smooth(current.width, target.width, fast);
        smooth(current.widthNorm, target.widthNorm, fast);
        smooth(current.wetTrim, target.wetTrim, fast);
        smooth(current.balance, target.balance, fast);
        const auto predelay = [&](DelayLine& d, float x)
        {
            const float result = current.pre < 1.0f ? x + current.pre * (d.read(1.0f) - x) : d.read(current.pre);
            d.push(x); return result;
        };
        const float pl = predelay(pre[0], left), pr = predelay(pre[1], right);
        float el = 0.0f, er = 0.0f;
        const float sizeSamples = rate * current.size;
        if (earlyMoving)
        {
            bool moving = false;
            for (std::size_t i = 0; i < current.earlyTimes.size(); ++i)
            {
                smooth(current.earlyTimes[i], target.earlyTimes[i], slow);
                smooth(current.earlyLevels[i], target.earlyLevels[i], fast);
                moving |= std::abs(current.earlyTimes[i] - target.earlyTimes[i]) > 0.000001f
                       || std::abs(current.earlyLevels[i] - target.earlyLevels[i]) > 0.00001f;
            }
            if (!moving) { current.earlyTimes = target.earlyTimes; current.earlyLevels = target.earlyLevels; earlyMoving = false; }
        }
        for (std::size_t i = 0; i < current.earlyTimes.size(); ++i)
        {
            const float t = current.earlyTimes[i] * sizeSamples;
            const float l = early[0].read(t), r = early[1].read(t * ((i & 1u) ? 0.87f : 1.16f));
            const float cross = (i & 1u) ? 0.24f : 0.08f;
            el += current.earlyLevels[i] * (l + cross * (r - l));
            er += current.earlyLevels[i] * (r + cross * (l - r));
        }
        early[0].push(pl); early[1].push(pr);
        auto allpass = [&](std::size_t i, float x)
        {
            const float delayed = diffusers[i].read(diffuserDelay[i]);
            const float y = delayed - current.diffusion * x;
            diffusers[i].push(x + current.diffusion * y); return y;
        };
        std::array<float, 8> v {};
        float ll = 0.0f, lr = 0.0f;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            // Use integral delays at rest to avoid unintended interpolation loss
            // on every feedback round trip. Move read heads smoothly on SIZE edits.
            const double delta = target.delay[i] - current.delay[i];
            if (std::abs(delta) < 0.002f) current.delay[i] = target.delay[i];
            else current.delay[i] += std::clamp(delta * slow, -0.45, 0.45);
            const float y = lines[i].read(static_cast<float>(current.delay[i]));
            ll += y * leftSigns[i]; lr += y * rightSigns[i];
            low[i] += current.dampingPole * (y - low[i]);
            smooth(current.gain[i], target.gain[i], fast);
            smooth(current.highGain[i], target.highGain[i], fast);
            // Complementary one-pole shelf: independent low/high feedback
            // gains, both below unity even when HI TIME exceeds LO TIME.
            v[i] = current.highGain[i] * y + (current.gain[i] - current.highGain[i]) * low[i];
        }
        // Three pairwise rotation stages: orthogonal at every static density.
        // Linear interpolation of the two rotation coefficients is contractive.
        for (std::size_t stride = 1; stride < 8; stride *= 2)
            for (std::size_t base = 0; base < 8; base += 2 * stride)
                for (std::size_t j = 0; j < stride; ++j)
                {
                    const auto a = base + j, b = a + stride;
                    const float x = v[a], y = v[b];
                    v[a] = current.cosine * x + current.sine * y;
                    v[b] = current.cosine * y - current.sine * x;
                }
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            const float input = 0.30f * (i >= 6 ? current.primaryInput : current.extraInput)
                              * (pl * leftSigns[i] + pr * rightSigns[i]);
            // Safety ceiling only for abnormal runaway/overload; unity below it.
            lines[i].push(std::clamp(v[i] + input, -32.0f, 32.0f));
        }
        ll *= 0.35355339f * current.lateLevel; lr *= 0.35355339f * current.lateLevel;
        const float directL = el + current.balance * (ll - el);
        const float directR = er + current.balance * (lr - er);
        // Output allpasses are outside the recirculating tank: both early
        // and late reflections are progressively smeared without altering
        // its feedback stability or excitation level.
        const float diffuseL = allpass(3, allpass(2, allpass(1, allpass(0, directL))));
        const float diffuseR = allpass(7, allpass(6, allpass(5, allpass(4, directR))));
        const float rawL = current.diffusionDirect * directL + current.diffusionMix * diffuseL;
        const float rawR = current.diffusionDirect * directR + current.diffusionMix * diffuseR;
        toneLowL += tonePole * (rawL - toneLowL);
        toneLowR += tonePole * (rawR - toneLowR);
        const float l = toneLowL + current.brightness * (rawL - toneLowL);
        const float r = toneLowR + current.brightness * (rawR - toneLowR);
        const float mid = (l + r) * 0.5f, side = (l - r) * 0.5f * current.width;
        // Fixed wet-level calibration (+6.02 dB), outside the feedback network.
        const float wetGain = 2.0f * current.widthNorm * current.wetTrim;
        return {wetGain * (mid + side), wetGain * (mid - side)};
    }
private:
    struct Coefficients
    {
        float size = 1, pre = 0, diffusion = 0, diffusionMix = 0, diffusionDirect = 1, cosine = 1, sine = 0, width = 1, balance = 0.7f;
        float primaryInput = 0.35355339f, extraInput = 0.35355339f, dampingPole = 1, brightness = 1, lateLevel = 1, widthNorm = 1, wetTrim = 1;
        std::array<float, 8> gain {}, highGain {};
        std::array<float, 6> earlyTimes {}, earlyLevels {};
        std::array<double, 8> delay {};
    } current, target;
    static constexpr std::array<float, 8> lineSeconds {{ 0.0131f, 0.0179f, 0.0217f, 0.0269f, 0.0313f, 0.0371f, 0.0419f, 0.0473f }};
    static constexpr std::array<float, 8> diffuserSeconds {{ 0.0043f, 0.0097f, 0.0173f, 0.0271f, 0.0053f, 0.0113f, 0.0191f, 0.0293f }};
    static constexpr std::array<float, 8> leftSigns {{ 1, 1, -1, 1, -1, -1, 1, -1 }};
    static constexpr std::array<float, 8> rightSigns {{ 1, -1, 1, 1, 1, -1, -1, -1 }};
    std::array<DelayLine, 2> pre, early;
    std::array<DelayLine, 8> lines;
    std::array<DelayLine, 8> diffusers;
    std::array<float, 8> diffuserDelay {};
    std::array<float, 8> low {};
    Settings previous {};
    RoomSpace previousSpace = RoomSpace::standard;
    float previousLowTime = 1.0f, previousHighTime = 1.0f;
    bool configured = false, earlyMoving = false;
    float rate = 44100.0f, fast = 0.001f, slow = 0.0002f, tonePole = 1.0f, toneLowL = 0.0f, toneLowR = 0.0f;
};
}
