#pragma once
#include <array>

namespace expansefx::reverb
{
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
inline constexpr std::array<ParameterSpec, 16> parameters {{
    { "reverbTime", "Time", "TIME", "Target duration of the reverberation tail; Refined algorithms use TIME as a nominal low-frequency decay target.", "s", 0.1f, 30.0f, 0.01f, 2.0f, 2.0f, 2 },
    { "reverbSize", "Size", "SIZE", "Relative size of the virtual acoustic space.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "reverbPreDelay", "Pre-Delay", "PRE-DLY", "Time before the first reverberant sound.", "ms", 0.0f, 500.0f, 0.1f, 20.0f, 30.0f, 1 },
    { "reverbDiffusion", "Diffusion", "DIFF", "Smoothness and scattering of reflections.", "%", 0.0f, 100.0f, 0.1f, 75.0f, 50.0f, 1 },
    { "reverbDensity", "Density", "DENSITY", "Concentration of reflections in the tail.", "%", 0.0f, 100.0f, 0.1f, 75.0f, 50.0f, 1 },
    { "reverbDamping", "Damping", "DAMP", "Amount of high-frequency absorption during decay.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "reverbWidth", "Width", "WIDTH", "Stereo spread of the reverberant signal.", "%", 0.0f, 200.0f, 0.1f, 100.0f, 100.0f, 1 },
    { "reverbBalance", "Early / Late", "ERLY/LT", "Balance between early reflections and the late tail; 0% early, 100% late.", "%", 0.0f, 100.0f, 0.1f, 70.0f, 50.0f, 1 },
    { "reverbLowCut", "Low Cut", "LO CUT", "Remove low frequencies from the algorithmic wet signal; 20 Hz is off.", "Hz", 20.0f, 2000.0f, 1.0f, 20.0f, 200.0f, 0 },
    { "reverbHighCut", "High Cut", "HI CUT", "Remove high frequencies from the algorithmic wet signal; 20000 Hz is off.", "Hz", 1000.0f, 20000.0f, 1.0f, 20000.0f, 6000.0f, 0 },
    { "reverbModRate", "Modulation Rate", "MD RTE", "Speed of the algorithmic wet modulation.", "Hz", 0.05f, 5.0f, 0.01f, 0.35f, 0.7f, 2 },
    { "reverbModDepth", "Modulation Depth", "MD DPTH", "Amount of moving delay on the algorithmic wet signal; zero is off.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "reverbLowTime", "Low Time", "LO TIME", "Low-band decay relative to TIME; 100% is unchanged, maximum 30 seconds.", "%", 50.0f, 200.0f, 0.1f, 100.0f, 100.0f, 1 },
    { "reverbHighTime", "High Time", "HI TIME", "High-band decay relative to TIME, Damping and Space; 100% is unchanged, maximum 30 seconds.", "%", 50.0f, 200.0f, 0.1f, 100.0f, 100.0f, 1 },
    { "shimmerShift", "Shimmer Pitch Shift", "SHIFT", "Pitch interval of the recirculating shimmer signal; zero disables pitch shifting.", "st", -12.0f, 12.0f, 1.0f, 12.0f, 0.0f, 0 },
    { "shimmerAmount", "Shimmer Amount", "SHIM", "Amount of pitch-shifted feedback in the reverb tail; zero disables pitch shifting.", "%", 0.0f, 100.0f, 0.1f, 45.0f, 50.0f, 1 }
}};
using AlgorithmicSettings = std::array<float, parameters.size()>;
}
