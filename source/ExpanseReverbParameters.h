#pragma once
#include <array>
#include <algorithm>
#include <cmath>

namespace expansefx::reverb
{
// Offset-log travel gives a finite slope at the minimum, including Off/INF.
inline float dialTravelFromNormalised(float start, float end, float position, float scale) noexcept
{
    if (position <= 0.0f) return start;
    if (position >= 1.0f) return end;
    return start + scale * std::expm1(position * std::log1p((end - start) / scale));
}
inline float dialTravelToNormalised(float start, float end, float value, float scale) noexcept
{
    if (value <= start) return 0.0f;
    if (value >= end) return 1.0f;
    return std::log1p((value - start) / scale) / std::log1p((end - start) / scale);
}
inline constexpr float signedBalance(float value) noexcept { return 2.0f * value - 100.0f; }
inline constexpr float storedBalance(float value) noexcept { return 0.5f * (value + 100.0f); }

// Shared parameter metadata for all algorithmic reverb engines.
struct ParameterSpec
{
    const char* id;
    const char* name;
    const char* caption;
    const char* help;
    const char* unit;
    float minimum, maximum, interval, initial, centre;
    int decimals;
};
inline constexpr std::array<ParameterSpec, 26> parameters {{
    { "reverbTime", "Time", "TIME", "Target duration of the reverberation tail; Refined algorithms use TIME as a nominal low-frequency decay target.", "s", 0.1f, 30.0f, 0.01f, 2.0f, 2.0f, 2 },
    { "reverbSize", "Size", "SIZE", "Relative size of the virtual acoustic space.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "reverbPreDelay", "Pre-Delay", "PRE-DLY", "Time before the first reverberant sound.", "ms", 0.0f, 500.0f, 0.1f, 20.0f, 30.0f, 1 },
    { "reverbDiffusion", "Diffusion", "DIFF", "Smoothness and scattering of reflections.", "%", 0.0f, 100.0f, 0.1f, 75.0f, 50.0f, 1 },
    { "reverbDensity", "Density", "DENS", "Concentration of reflections in the tail.", "%", 0.0f, 100.0f, 0.1f, 75.0f, 50.0f, 1 },
    { "reverbDamping", "Damping", "DAMP", "Amount of high-frequency absorption during decay.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "reverbWidth", "Width", "WIDTH", "Stereo spread of the reverberant signal.", "%", 0.0f, 200.0f, 0.1f, 100.0f, 100.0f, 1 },
    { "reverbBalance", "Early / Late", "ELY/LT", "Balance between early reflections and the late tail; -100% early, 0% balanced, +100% late.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "reverbLowCut", "Low Cut", "LO CUT", "Remove low frequencies from the algorithmic wet signal; 20 Hz is off.", "Hz", 20.0f, 2000.0f, 1.0f, 20.0f, 200.0f, 0 },
    { "reverbHighCut", "High Cut", "HI CUT", "Remove high frequencies from the algorithmic wet signal; 20000 Hz is off.", "Hz", 1000.0f, 20000.0f, 1.0f, 20000.0f, 6000.0f, 0 },
    { "reverbModRate", "Modulation Rate", "MD RTE", "Speed of the algorithmic wet modulation.", "Hz", 0.05f, 5.0f, 0.01f, 0.35f, 0.7f, 2 },
    { "reverbModDepth", "Modulation Depth", "MD DPTH", "Amount of moving delay on the algorithmic wet signal; zero is off.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "reverbLowTime", "Low Time", "LO TIME", "Low-band decay relative to TIME; 100% is unchanged, maximum 30 seconds.", "%", 50.0f, 200.0f, 0.1f, 100.0f, 100.0f, 1 },
    { "reverbHighTime", "High Time", "HI TIME", "High-band decay relative to TIME, Damping and Space; 100% is unchanged, maximum 30 seconds.", "%", 50.0f, 200.0f, 0.1f, 100.0f, 100.0f, 1 },
    { "shimmerShift", "Shimmer Pitch Shift", "SHIFT", "Pitch interval of the recirculating shimmer signal; zero disables pitch shifting.", "st", -12.0f, 12.0f, 1.0f, 12.0f, 0.0f, 0 },
    { "shimmerAmount", "Shimmer Amount", "SHIM", "Amount of pitch-shifted feedback in the reverb tail; zero disables pitch shifting.", "%", 0.0f, 100.0f, 0.1f, 45.0f, 50.0f, 1 },
    { "granularGrainSize", "Granular Grain Size", "G SIZE", "Length of the individual grains relative to the selected Granular space; 50% preserves its normal length.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "granularScatter", "Granular Scatter", "SCAT", "Variation of grain playback speed and history position; 50% preserves the selected space.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "springTension", "Spring Tension", "TENS", "Effective spring travel time; greater tension shortens the waveguide and raises its resonant frequencies.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "springDispersion", "Spring Dispersion", "DISP", "Frequency-dependent spreading through the spring waveguide; 50% preserves the selected spring voicing.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "designerGeometry", "Designer Geometry", "GEOM", "Relative path lengths and reflection timing; low gives tightly tuned metallic clusters, high gives widely spread irregular echoes.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "designerCoupling", "Designer Coupling", "COUPLE", "Feedback path exchange, excitation and scattering; low isolates comb-like repeats, high produces a connected diffuse field.", "%", 0.0f, 100.0f, 0.1f, 65.0f, 50.0f, 1 },
    { "designerReflectionShape", "Designer Reflection Shape", "ER SHP", "Early-reflection envelope; low concentrates energy at the first arrivals, high builds towards the later arrivals. 50% is unchanged.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "designerReflectionWidth", "Designer Reflection Width", "ER WID", "Stereo width of the early reflections alone; 0% mono, 50% unchanged, 100% expanded stereo.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "designerFeedbackColour", "Designer Feedback Colour", "COLOUR", "Frequency-selective feedback losses; low produces a hollow mid-scooped tail, high concentrates the tail around the midrange. 50% is unchanged.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "designerFeedbackDispersion", "Designer Feedback Dispersion", "DISP", "Frequency-dependent phase spreading inside the feedback network; increases chirping and smearing on each circulation. 0% is off.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 }
}};
using AlgorithmicSettings = std::array<float, parameters.size()>;
}
