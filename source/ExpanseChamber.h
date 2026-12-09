#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
enum class ChamberSpace { cave, echoChamber, smallChamber, tunnel };
inline constexpr int chamberSpaceCount = 4;
inline constexpr auto chamberSpaceParameterId = "chamberSpace";
inline constexpr std::array<const char*, chamberSpaceCount> chamberSpaceNames {{ "Cave", "Echo Chamber", "Small Chamber", "Tunnel" }};
struct ChamberProfile
{
    float scale, highRatio, diffusionScale, earlyScale, lateScale, brightness, wetTrim, densityExponent, widthScale;
    std::array<float, 6> lineScale;
    std::array<float, 12> taps, weights;
};
inline constexpr std::array<ChamberProfile, chamberSpaceCount> chamberProfiles {{
    {1.55f,0.35f,1.22f,0.34f,1.28f,0.38f,2.05f,0.75f,1.25f,{1.12f,0.92f,1.06f,0.94f,1.09f,0.96f},{0.009f,0.017f,0.028f,0.039f,0.045f,0.057f,0.064f,0.078f,0.091f,0.105f,0.119f,0.131f},{0.35f,-0.24f,0.19f,0.24f,-0.16f,0.13f,-0.14f,0.12f,0.1f,-0.08f,0.08f,-0.06f}},
    {1.0f,0.94f,0.92f,1.05f,1.0f,0.98f,1.0f,1.0f,1.0f,{1.0f,1.0f,1.0f,1.0f,1.0f,1.0f},{0.0041f,0.0067f,0.0093f,0.0143f,0.0161f,0.0187f,0.0269f,0.0307f,0.0331f,0.0439f,0.0473f,0.0521f},{0.32f,-0.23f,0.26f,0.21f,-0.18f,0.16f,-0.14f,0.15f,0.12f,-0.1f,0.085f,-0.07f}},
    {0.40f,0.25f,1.18f,1.35f,0.58f,0.48f,2.1f,0.35f,0.62f,{0.96f,1.04f,0.94f,1.05f,0.97f,1.02f},{0.002f,0.004f,0.0055f,0.007f,0.009f,0.012f,0.014f,0.017f,0.02f,0.024f,0.028f,0.034f},{0.39f,-0.25f,0.23f,0.18f,-0.14f,0.13f,-0.11f,0.1f,0.085f,-0.07f,0.06f,-0.05f}},
    {1.20f,1.20f,0.60f,1.55f,0.88f,1.30f,0.89f,3.2f,0.50f,{0.72f,1.28f,0.84f,1.19f,0.92f,1.17f},{0.010f,0.031f,0.054f,0.075f,0.098f,0.119f,0.131f,0.143f,0.154f,0.167f,0.179f,0.185f},{0.51f,-0.39f,0.32f,-0.26f,0.21f,-0.16f,0.11f,-0.09f,0.07f,-0.05f,0.04f,-0.03f}},
}};
// Six-line chamber with clustered reflections, Householder scattering and
// independent low/high feedback decay. Output diffusion is outside feedback.
class Chamber
{
public:
    void prepare(double sampleRate, const Settings& initial, ChamberSpace space = ChamberSpace::echoChamber, float lowTime = 100.0f, float highTime = 100.0f)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        inputDiffusion.prepare(rate);
        levelControl.prepare(rate);
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * 0.500f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * 0.80f) + 4);
        for (std::size_t i = 0; i < lines.size(); ++i)
            lines[i].prepare(static_cast<std::size_t>(rate * lineSeconds[i] * 14.0f) + 4);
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
    void setSettings(const Settings& values, ChamberSpace space = ChamberSpace::echoChamber, float lowTime = 100.0f, float highTime = 100.0f) noexcept
    {
        space = static_cast<ChamberSpace>(std::clamp(static_cast<int>(space), 0, chamberSpaceCount - 1));
        const bool spaceChanged = space != previousSpace;
        lowTime = std::clamp(lowTime * 0.01f, 0.5f, 2.0f);
        highTime = std::clamp(highTime * 0.01f, 0.5f, 2.0f);
        const bool bandChanged = lowTime != previousLowTime || highTime != previousHighTime;
        if (configured && values == previous && !spaceChanged && !bandChanged) return;
        const bool first = !configured || spaceChanged;
        const auto& profile = chamberProfiles[static_cast<std::size_t>(space)];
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
                const float spacing = 1.0f + 1.8f * sparse * sparse * sparse;
                target.delay[i] = std::max(1.0f, std::round(rate * lineSeconds[i] * size * profile.lineScale[i] * spacing));
                const float seconds = static_cast<float>(target.delay[i]) / rate;
                const float loss = -6.907755279f * seconds / rt;
                target.gain[i] = std::exp(loss / lowRatio);
                target.highGain[i] = std::exp(loss / highRatio);
            }
            target.excitation = acousticExcitation(target.gain, target.highGain, 0.035f, 0.025f);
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
            const float spread = density;
            const float axisNorm = 1.0f / std::sqrt(1.0f + 5.0f * spread * spread);
            target.axisFirst = axisNorm; target.axisRest = spread * axisNorm;
            // Two sparse paths at zero, progressively excite the remaining four.
            // Normalize the injection vector so density is not just a gain knob.
            const float extra = density;
            const float norm = 1.0f / std::sqrt(2.0f + 4.0f * extra * extra);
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
            // reflections at zero and progressively introduce the other nine.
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
        smooth(current.axisFirst, target.axisFirst, fast); smooth(current.axisRest, target.axisRest, fast);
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
        std::array<float, 6> v {};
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
        // Six-line Householder reflection; the smoothed axis has norm <= 1.
        float dot = current.axisFirst * v[0];
        for (std::size_t i = 1; i < v.size(); ++i) dot += current.axisRest * v[i];
        dot *= 2.0f;
        v[0] -= dot * current.axisFirst;
        for (std::size_t i = 1; i < v.size(); ++i) v[i] -= dot * current.axisRest;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            const float input = 0.35f * current.excitation * levelControl.excitationGain() * (i >= 4 ? current.primaryInput : current.extraInput)
                              * (excitation.left * leftSigns[i] + excitation.right * rightSigns[i]);
            // Safety ceiling only for abnormal runaway/overload; unity below it.
            lines[i].push(std::clamp(v[i] + input, -32.0f, 32.0f));
        }
        ll *= 0.40824829f * current.lateLevel; lr *= 0.40824829f * current.lateLevel;
        const float directL = el + current.balance * (ll - el);
        const float directR = er + current.balance * (lr - er);
        // Output allpasses are outside the recirculating tank: both early
        // and late reflections are progressively smeared without altering
        // its feedback stability or excitation level.
        const float diffuseL = allpass(2, allpass(1, allpass(0, directL)));
        const float diffuseR = allpass(5, allpass(4, allpass(3, directR)));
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
        float size = 1, pre = 0, diffusion = 0, diffusionMix = 0, diffusionDirect = 1, axisFirst = 1, axisRest = 0, width = 1, balance = 0.7f;
        float excitation = 1.0f;
        float primaryInput = 0.40824829f, extraInput = 0.40824829f, dampingPole = 1, brightness = 1, lateLevel = 1, widthNorm = 1, wetTrim = 1;
        std::array<float, 6> gain {}, highGain {};
        std::array<float, 12> earlyTimes {}, earlyLevels {};
        std::array<double, 6> delay {};
    } current, target;
    static constexpr std::array<float, 6> lineSeconds {{ 0.0179f, 0.0233f, 0.0311f, 0.0389f, 0.0437f, 0.0511f }};
    static constexpr std::array<float, 6> diffuserSeconds {{ 0.0031f, 0.0073f, 0.0119f, 0.0043f, 0.0089f, 0.0131f }};
    static constexpr std::array<float, 6> leftSigns {{ 1, 1, -1, 1, -1, -1 }};
    static constexpr std::array<float, 6> rightSigns {{ 1, -1, 1, 1, -1, 1 }};
    std::array<DelayLine, 2> pre, early;
    std::array<DelayLine, 6> lines;
    std::array<DelayLine, 6> diffusers;
    std::array<float, 6> diffuserDelay {};
    std::array<float, 6> low {};
    Settings previous {};
    ChamberSpace previousSpace = ChamberSpace::echoChamber;
    float previousLowTime = 1.0f, previousHighTime = 1.0f;
    bool configured = false, earlyMoving = false;
    float rate = 44100.0f, fast = 0.001f, slow = 0.0002f, tonePole = 1.0f, toneLowL = 0.0f, toneLowR = 0.0f;
};
}
