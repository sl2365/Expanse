#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace expansefx::reverb
{
enum class ShapeMode { bloom = 0, gated, natural, reverse, swell, contour };
inline constexpr std::array<const char*, 6> shapeNames {{ "Bloom", "Gated", "Natural", "Reverse", "Swell", "Contour" }};
inline constexpr float shapeTimeMin = 0.01f;
inline constexpr float shapeTimeMax = 10.0f;
inline constexpr float shapeTimeDefault = 1.0f;
inline constexpr float shapeTimeStep = 0.001f;
// Logarithmic control mapping, shared by host automation and the slider.
inline float shapeTimeFromNormalised(float start, float end, float position) noexcept
{
    if (position <= 0.0f) return start;
    if (position >= 1.0f) return end;
    return start * std::pow(end / start, position);
}
inline float shapeTimeToNormalised(float start, float end, float seconds) noexcept
{
    if (seconds <= start) return 0.0f;
    if (seconds >= end) return 1.0f;
    return std::log(seconds / start) / std::log(end / start);
}
inline float snapShapeTime(float start, float end, float seconds) noexcept
{
    if (!std::isfinite(seconds)) return shapeTimeDefault;
    return std::clamp(std::round(seconds * 1000.0f) / 1000.0f, start, end);
}
inline constexpr auto shapeModeId = "wetShape";
inline constexpr auto shapeTimeId = "wetShapeTime";
inline constexpr auto shapeReleaseId = "wetShapeRelease";
inline constexpr auto shapeCurveId = "wetShapeCurve";
inline constexpr auto shapeGainId = "wetShapeGain";
inline constexpr float shapeCurveDefault = 50.0f, shapeGainDefault = 0.0f;
inline constexpr float shapeGainMin = -12.0f, shapeGainMax = 6.0f;
inline constexpr bool usesShapeTime(ShapeMode mode) noexcept
{ return mode != ShapeMode::natural && mode != ShapeMode::contour; }
// Reference duration for the shared envelope: nominal algorithmic TIME +
// pre-delay, edited IR duration, or a weighted combination in Hybrid.
inline float contourDuration(float algorithmic, float ir, float blend) noexcept
{
    algorithmic = std::isfinite(algorithmic) ? std::clamp(algorithmic, 0.01f, 120.0f) : 2.0f;
    if (!std::isfinite(ir) || ir <= 0.0f) return algorithmic;
    return std::clamp(algorithmic + (std::clamp(ir, 0.01f, 120.0f) - algorithmic)
        * std::clamp(blend, 0.0f, 1.0f), 0.01f, 120.0f);
}
// Relative wet envelope: attenuate the tail earlier at the sharp end;
// at the soft end add a broad, bounded lift that returns to unity.
inline float contourMultiplier(float curve, float phase) noexcept
{
    const float c = std::clamp((curve - 50.0f) * 0.02f, -1.0f, 1.0f);
    const float t = std::clamp(phase, 0.0f, 1.0f);
    const float sharp = t * (2.0f - t);
    return c < 0.0f ? 1.0f + c * 0.94f * sharp
                    : 1.0f + c * 1.5f * (4.0f * t * (1.0f - t));
}
inline constexpr float shapeReleaseDefault = 0.100f;
inline constexpr bool usesShapeRelease(ShapeMode mode) noexcept
{
    return mode == ShapeMode::gated || mode == ShapeMode::reverse || mode == ShapeMode::swell;
}
struct ShapeSettings
{
    ShapeMode mode = ShapeMode::natural;
    float timeSeconds = shapeTimeDefault;
    float releaseSeconds = shapeReleaseDefault;
    float curve = shapeCurveDefault;
    float gainDb = shapeGainDefault;
    float contourSeconds = 2.0f;
    bool neutralContour() const noexcept { return curve == shapeCurveDefault && gainDb == shapeGainDefault; }
    float seconds() const noexcept { return std::isfinite(timeSeconds) ? std::clamp(timeSeconds, shapeTimeMin, shapeTimeMax) : shapeTimeDefault; }
    float release() const noexcept { return std::isfinite(releaseSeconds) ? std::clamp(releaseSeconds, shapeTimeMin, shapeTimeMax) : shapeReleaseDefault; }
    bool operator==(const ShapeSettings& other) const noexcept { return mode == other.mode && timeSeconds == other.timeSeconds && releaseSeconds == other.releaseSeconds && curve == other.curve && gainDb == other.gainDb && contourSeconds == other.contourSeconds; }
    bool operator!=(const ShapeSettings& other) const noexcept { return !(*this == other); }
};

// Shared, causal output envelope. Driven by the original dry signal, after
// Hybrid balance, never inside feedback and never applied to the dry output.
// A rising tail is not a literal time reversal; no lookahead or buffering.
class WetShape
{
public:
    void prepare(double rate, ShapeSettings settings = {}) noexcept
    {
        sampleRate = std::max(1.0, rate);
        fastRelease = static_cast<float>(std::exp(-1.0 / (0.012 * sampleRate)));
        slowCoeff = static_cast<float>(1.0 - std::exp(-1.0 / (0.100 * sampleRate)));
        slew = static_cast<float>(1.0 / std::max(1.0, 0.005 * sampleRate));
        quietSamples = std::max(1, static_cast<int>(0.030 * sampleRate));
        cooldownSamples = std::max(1, static_cast<int>(0.060 * sampleRate));
        controls = settings; updateDuration(); reset();
    }
    void reset() noexcept
    {
        clearDetector();
        gain = controls.mode == ShapeMode::natural || controls.mode == ShapeMode::contour ? 1.0f : 0.0f;
        peakGain = 1.0f;
    }
    void set(ShapeSettings settings) noexcept
    {
        if (settings == controls) return;
        if (settings.mode != controls.mode) clearDetector();
        controls = settings; updateDuration();
    }
    bool needsProcessing() const noexcept { return controls.mode != ShapeMode::natural || gain != 1.0f || peakGain != 1.0f; }
    float next(float dryL, float dryR) noexcept
    {
        if (!needsProcessing()) return 1.0f;
        float target = 1.0f;
        if (controls.mode != ShapeMode::natural)
        {
            constexpr float threshold = 0.001f; // -60 dBFS fixed trigger threshold
            const float peak = std::max(std::isfinite(dryL) ? std::abs(dryL) : 0.0f,
                                        std::isfinite(dryR) ? std::abs(dryR) : 0.0f);
            fast = std::max(peak, fast * fastRelease);
            if (fast < threshold) quiet = std::min(quietSamples, quiet + 1);
            else if (peak >= threshold)
            {
                const bool onset = quiet >= quietSamples || !triggered || (cooldown == 0 && peak > 3.0f * std::max(slow, threshold));
                if (onset) { triggered = true; age = 0; cooldown = cooldownSamples; }
                quiet = 0;
            }
            slow += slowCoeff * (fast - slow);
            if (cooldown > 0) --cooldown;
            if (controls.mode == ShapeMode::gated && peak >= threshold) { triggered = true; age = 0; }
            if (controls.mode == ShapeMode::contour)
            {
                target = contourGain * contourMultiplier(controls.curve,
                    triggered ? static_cast<float>(age) * invContourDuration : 0.0f);
                if (age < maxAge) ++age;
            }
            else if (!triggered) target = 0.0f;
            else
            {
                const float phase = std::min(1.0f, static_cast<float>(age) * invDuration);
                const float releasePhase = std::clamp(static_cast<float>(age - duration) * invRelease, 0.0f, 1.0f);
                const float falling = 1.0f - releasePhase;
                const bool ended = age >= duration;
                switch (controls.mode)
                {
                    case ShapeMode::gated: target = falling; break;
                    case ShapeMode::reverse: target = ended ? falling : phase * phase; break;
                    case ShapeMode::bloom: target = phase * phase * (3.0f - 2.0f * phase); break;
                    case ShapeMode::swell: target = ended ? falling * falling * (3.0f - 2.0f * falling) : phase * phase * (3.0f - 2.0f * phase); break;
                    case ShapeMode::natural: case ShapeMode::contour: break;
                }
                if (age < maxAge) ++age;
            }
        }
        // Fixed maximum slew; settles exactly, including Natural bypass.
        const float delta = target - gain;
        gain = std::abs(delta) <= slew ? target : gain + std::copysign(slew, delta);
        return gain;
    }
    void apply(float dryL, float dryR, float& wetL, float& wetR) noexcept
    {
        if (!needsProcessing()) return;
        const float g = next(dryL, dryR);
        // Protect only contour-induced excess. Neutral/natural with settled
        // gain remain exact; never attenuate a pre-existing peak just for
        // entering Contour. Linked recovery avoids a stereo image shift.
        if ((controls.mode == ShapeMode::contour && g > 1.0f) || peakGain != 1.0f)
        {
            const float peak = std::max(std::abs(wetL), std::abs(wetR));
            const float ceiling = std::max(0.98f, peak);
            const float safe = peak > 0.0f && peak * g > ceiling ? ceiling / (peak * g) : 1.0f;
            peakGain = std::min(safe, peakGain + (1.0f - peakGain) * slowCoeff);
            if (peakGain > 0.99999f && safe == 1.0f) peakGain = 1.0f;
        }
        const float applied = g * peakGain;
        wetL *= applied; wetR *= applied;
    }
private:
    void clearDetector() noexcept
    {
        fast = slow = 0.0f; quiet = quietSamples; cooldown = 0; age = 0; triggered = false;
    }
    void updateDuration() noexcept
    {
        duration = std::max(1, static_cast<int>(std::round(sampleRate * controls.seconds())));
        invDuration = 1.0f / static_cast<float>(duration);
        const int releaseSamples = std::max(1, static_cast<int>(std::round(sampleRate * controls.release())));
        invRelease = 1.0f / static_cast<float>(releaseSamples);
        maxAge = std::max(duration + releaseSamples, static_cast<int>(sampleRate * (2.0f * shapeTimeMax)));
        if (controls.mode == ShapeMode::contour)
        {
            const float seconds = contourDuration(controls.contourSeconds, 0.0f, 0.0f);
            invContourDuration = static_cast<float>(1.0 / (sampleRate * seconds));
            contourGain = std::pow(10.0f, std::clamp(controls.gainDb, shapeGainMin, shapeGainMax) * 0.05f);
            maxAge = std::max(maxAge, static_cast<int>(std::ceil(sampleRate * seconds)));
        }
    }
    ShapeSettings controls {};
    double sampleRate = 44100.0;
    float fastRelease = 0.0f, slowCoeff = 0.0f, slew = 1.0f, invDuration = 1.0f, invRelease = 1.0f;
    float fast = 0.0f, slow = 0.0f, gain = 1.0f;
    float invContourDuration = 1.0f, contourGain = 1.0f, peakGain = 1.0f;
    int quietSamples = 1, cooldownSamples = 1, quiet = 1, cooldown = 0, age = 0, duration = 1, maxAge = 1;
    bool triggered = false;
};
}
