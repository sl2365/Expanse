#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
enum class HallSpace { arena, auditorium, cathedral, church, concertHall };
inline constexpr int hallSpaceCount = 5;
inline constexpr auto hallSpaceParameterId = "hallSpace";
inline constexpr std::array<const char*, hallSpaceCount> hallSpaceNames {{ "Arena", "Auditorium", "Cathedral", "Church", "Concert Hall" }};
struct HallProfile
{
    float scale, highRatio, diffusionScale, earlyScale, lateScale, brightness, wetTrim, densityExponent, widthScale;
    std::array<float, 16> lineScale;
    std::array<float, 10> taps, weights;
};
inline constexpr std::array<HallProfile, hallSpaceCount> hallProfiles {{
    {1.50f,1.24f,0.62f,0.75f,1.10f,1.25f,0.97f,2.9f,1.30f,{1.08f,0.94f,1.02f,0.91f,1.06f,0.96f,1.07f,0.93f,1.05f,0.95f,1.02f,0.97f,1.08f,0.91f,1.04f,0.96f},{0.015f,0.029f,0.041f,0.057f,0.071f,0.089f,0.103f,0.121f,0.142f,0.166f},{0.43f,0.28f,-0.24f,0.22f,-0.17f,0.14f,0.13f,-0.11f,0.1f,-0.08f}},
    {0.48f,0.30f,1.15f,0.90f,0.75f,0.32f,2.1f,0.42f,0.66f,{0.93f,1.05f,0.96f,1.09f,0.92f,1.04f,1.01f,0.97f,1.06f,0.94f,1.03f,0.98f,1.02f,0.96f,1.08f,0.93f},{0.005f,0.011f,0.017f,0.023f,0.031f,0.043f,0.051f,0.063f,0.075f,0.087f},{0.41f,0.27f,-0.21f,0.16f,-0.12f,0.11f,0.09f,-0.07f,0.06f,-0.04f}},
    {1.35f,0.68f,1.23f,0.23f,1.32f,0.65f,1.9f,0.28f,1.18f,{1.03f,0.94f,1.08f,0.98f,1.02f,0.92f,1.09f,0.95f,1.04f,0.97f,1.06f,0.93f,1.02f,0.96f,1.08f,0.94f},{0.013f,0.023f,0.037f,0.049f,0.061f,0.078f,0.093f,0.115f,0.135f,0.152f},{0.27f,0.22f,-0.18f,0.16f,-0.14f,0.13f,0.12f,-0.11f,0.09f,-0.08f}},
    {0.92f,1.05f,0.65f,1.55f,0.84f,1.08f,0.59f,1.85f,0.86f,{0.96f,1.03f,0.91f,1.07f,0.98f,1.09f,0.93f,1.05f,0.96f,1.04f,0.99f,1.08f,0.94f,1.03f,0.97f,1.02f},{0.009f,0.026f,0.038f,0.062f,0.071f,0.095f,0.108f,0.126f,0.145f,0.158f},{0.56f,0.20f,-0.32f,0.12f,-0.21f,0.16f,0.10f,-0.08f,0.05f,-0.04f}},
    {1.0f,0.82f,1.03f,1.0f,1.0f,0.9f,1.0f,1.0f,1.0f,{1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f},{0.0067f,0.0139f,0.0217f,0.0301f,0.0397f,0.0487f,0.0607f,0.0731f,0.0869f,0.1033f},{0.35f,0.29f,-0.25f,0.22f,-0.19f,0.16f,0.14f,-0.12f,0.1f,-0.08f}}
}};

// Independent sixteen-line Hall network, with large-space reflections,
// calibrated band decay, and stereo output diffusion.
class Hall
{
public:
    void prepare(double sampleRate, const Settings& initial, HallSpace space = HallSpace::concertHall, float lowTime = 100.0f, float highTime = 100.0f)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        inputDiffusion.prepare(rate);
        levelControl.prepare(rate);
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * 0.500f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * 0.80f) + 4);
        for (std::size_t i = 0; i < lines.size(); ++i)
            lines[i].prepare(static_cast<std::size_t>(rate * lineSeconds[i] * 11.0f) + 4);
        for (std::size_t i = 0; i < diffusers.size(); ++i)
        {
            diffuserDelay[i] = std::max(1.0f, std::round(rate * diffuserSeconds[i]));
            diffusers[i].prepare(static_cast<std::size_t>(diffuserDelay[i] * 4.0f) + 4);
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
        inputDiffusion.reset();
        levelControl.reset();
        for (auto& d : pre) d.reset();
        for (auto& d : early) d.reset();
        for (auto& d : lines) d.reset();
        for (auto& d : diffusers) d.reset();
        low.fill(0.0f);
        toneLowL = toneLowR = 0.0f;
        current = target;
        earlyMoving = false;
    }
    void setSettings(const Settings& values, HallSpace space = HallSpace::concertHall, float lowTime = 100.0f, float highTime = 100.0f) noexcept
    {
        space = static_cast<HallSpace>(std::clamp(static_cast<int>(space), 0, hallSpaceCount - 1));
        const bool spaceChanged = space != previousSpace;
        lowTime = std::clamp(lowTime * 0.01f, 0.5f, 2.0f);
        highTime = std::clamp(highTime * 0.01f, 0.5f, 2.0f);
        const bool bandChanged = lowTime != previousLowTime || highTime != previousHighTime;
        if (configured && values == previous && !spaceChanged && !bandChanged) return;
        const bool first = !configured || spaceChanged;
        const auto& profile = hallProfiles[static_cast<std::size_t>(space)];
        auto percent = [&](std::size_t i) { return std::clamp(values[i] * 0.01f, 0.0f, 1.0f); };
        // SPACE changes effective reflection scattering as well as geometry.
        const float density = profile.densityExponent == 1.0f ? percent(4) : std::pow(percent(4), profile.densityExponent);
        if (first || bandChanged || values[0] != previous[0] || values[1] != previous[1] || values[4] != previous[4] || values[5] != previous[5])
        {
            const float size = acousticSize(percent(1)) * profile.scale;
            const float rt = std::clamp(values[0], 0.1f, 30.0f);
            // TIME is the base RT60; LO TIME and HI TIME scale the
            // band targets. DAMPING and SPACE determine high-band absorption.
            // Scale loss by the actual loop duration.
            const float damping = percent(5);
            const float highRtRatio = (1.0f - 0.90f * damping * damping) * profile.highRatio;
            // Keep both band RT60 targets within the existing 30 s time envelope.
            // The high ratio still includes the space and damping absorption.
            const float lowRatio = std::min(lowTime, 30.0f / rt);
            const float highRatio = std::min(highRtRatio * highTime, 30.0f / rt);
            const float cutoff = 9500.0f - 8300.0f * damping;
            target.dampingPole = 1.0f - std::exp(-6.283185307f * cutoff / rate);
            // Also shape the reflected sound itself: audible even with short TIME.
            target.brightness = profile.brightness * (1.0f - 0.78f * damping * damping * damping);
            target.size = size;
            for (std::size_t i = 0; i < lines.size(); ++i)
            {
                // Low density deliberately separates recurrences in time, not just
                // reduces the initial number of excited paths. Recalculate loss
                // using the real loop length so band RT60 targets remain meaningful.
                const float sparse = 1.0f - density;
                const float spacing = 1.0f + 1.4f * sparse * sparse * sparse;
                target.delay[i] = std::max(1.0f, std::round(rate * lineSeconds[i] * size * profile.lineScale[i] * spacing));
                const float seconds = static_cast<float>(target.delay[i]) / rate;
                const float loss = -6.907755279f * seconds / rt;
                target.gain[i] = std::exp(loss / lowRatio);
                target.highGain[i] = std::exp(loss / highRatio);
            }
            target.excitation = acousticExcitation(target.gain, target.highGain, 0.025f, 0.015f);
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
            const float angle = 0.78539816f * density;
            target.cosine = std::cos(angle); target.sine = std::sin(angle);
            // Four sparse paths at zero, progressively excite the remaining twelve.
            // Normalize the injection vector so density is not just a gain knob.
            const float extra = density;
            const float norm = 1.0f / std::sqrt(4.0f + 12.0f * extra * extra);
            target.primaryInput = norm; target.extraInput = norm * extra;
        }
        if (first || values[6] != previous[6])
        {
            const float width = std::clamp(values[6] * 0.01f, 0.0f, 2.0f);
            target.width = (width <= 1.0f ? width : 1.0f + 1.4f * (width - 1.0f)) * profile.widthScale;
            target.widthNorm = target.width > 1.0f ? std::sqrt(2.0f / (1.0f + target.width * target.width)) : 1.0f;
        }
        target.balance = percent(7);
        if (first || values[4] != previous[4])
        {
            earlyMoving = true;
            target.lateLevel = 1.25f * profile.lateScale;
            target.wetTrim = profile.wetTrim;
            // Density also applies to the early field. Keep three distinct first
            // reflections at zero and progressively introduce the other seven.
            float fullEnergy = 0.0f, selectedEnergy = 0.0f;
            for (std::size_t i = 0; i < profile.taps.size(); ++i)
            {
                target.earlyTimes[i] = profile.taps[i];
                const float weight = profile.weights[i];
                const float selected = weight * (i < 3 ? 1.0f : density * density);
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
        smooth(current.excitation, target.excitation, fast);
        smooth(current.balance, target.balance, fast);
        const auto predelay = [&](DelayLine& d, float x)
        {
            const float result = current.pre < 1.0f ? x + current.pre * (d.read(1.0f) - x) : d.read(current.pre);
            d.push(x); return result;
        };
        const float pl = predelay(pre[0], left), pr = predelay(pre[1], right);
        const auto excitation = inputDiffusion.process(pl, pr, current.diffusionMix, current.size);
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
            const float delayed = diffusers[i].read(std::max(1.0f, diffuserDelay[i] * (0.40f + 0.60f * current.size)));
            const float y = delayed - current.diffusion * x;
            diffusers[i].push(x + current.diffusion * y); return y;
        };
        std::array<float, 16> v {};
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
        // Four pairwise rotation stages: orthogonal at every static density.
        // Linear interpolation of the two rotation coefficients is contractive.
        for (std::size_t stride = 1; stride < 16; stride *= 2)
            for (std::size_t base = 0; base < 16; base += 2 * stride)
                for (std::size_t j = 0; j < stride; ++j)
                {
                    const auto a = base + j, b = a + stride;
                    const float x = v[a], y = v[b];
                    v[a] = current.cosine * x + current.sine * y;
                    v[b] = current.cosine * y - current.sine * x;
                }
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            const float input = 0.24f * current.excitation * levelControl.excitationGain() * (i >= 12 ? current.primaryInput : current.extraInput)
                              * (excitation.left * leftSigns[i] + excitation.right * rightSigns[i]);
            // Safety ceiling only for abnormal runaway/overload; unity below it.
            lines[i].push(std::clamp(v[i] + input, -32.0f, 32.0f));
        }
        ll *= 0.25f * current.lateLevel; lr *= 0.25f * current.lateLevel;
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
        // Fixed wet-level calibration, outside the feedback network.
        const float wetGain = 3.15f * current.widthNorm * current.wetTrim;
        return levelControl.process(left, right, {wetGain * (mid + side), wetGain * (mid - side)});
    }
private:
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    struct Coefficients
    {
        float size = 1, pre = 0, diffusion = 0, diffusionMix = 0, diffusionDirect = 1, cosine = 1, sine = 0, width = 1, balance = 0.7f;
        float excitation = 1.0f;
        float primaryInput = 0.25f, extraInput = 0.25f, dampingPole = 1, brightness = 1, lateLevel = 1, widthNorm = 1, wetTrim = 1;
        std::array<float, 16> gain {}, highGain {};
        std::array<float, 10> earlyTimes {}, earlyLevels {};
        std::array<double, 16> delay {};
    } current, target;
    static constexpr std::array<float, 16> lineSeconds {{ 0.0297f, 0.0331f, 0.0379f, 0.0413f, 0.0437f, 0.0479f, 0.0533f, 0.0593f, 0.0617f, 0.0671f, 0.0719f, 0.0773f, 0.0839f, 0.0893f, 0.0971f, 0.1031f }};
    static constexpr std::array<float, 8> diffuserSeconds {{ 0.0047f, 0.0091f, 0.0137f, 0.0193f, 0.0059f, 0.0109f, 0.0151f, 0.0211f }};
    static constexpr std::array<float, 16> leftSigns {{ 1, 1, -1, 1, -1, -1, 1, -1, -1, -1, 1, -1, 1, 1, -1, 1 }};
    static constexpr std::array<float, 16> rightSigns {{ 1, -1, 1, 1, 1, -1, -1, -1, 1, -1, 1, 1, 1, -1, -1, -1 }};
    std::array<DelayLine, 2> pre, early;
    std::array<DelayLine, 16> lines;
    std::array<DelayLine, 8> diffusers;
    std::array<float, 8> diffuserDelay {};
    std::array<float, 16> low {};
    Settings previous {};
    HallSpace previousSpace = HallSpace::concertHall;
    float previousLowTime = 1.0f, previousHighTime = 1.0f;
    bool configured = false, earlyMoving = false;
    float rate = 44100.0f, fast = 0.001f, slow = 0.0002f, tonePole = 1.0f, toneLowL = 0.0f, toneLowR = 0.0f;
};
}
