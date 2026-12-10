#pragma once
#include "ExpanseReverbParameters.h"
#include <algorithm>
#include <cmath>

namespace expansefx::reverb
{
// Real quantiser bit counts, plus one explicit bypass position.
inline constexpr float irBitsMin = 4.0f, irBitsMax = 24.0f, irBitsOff = 25.0f;
// Retain the internal array slot so all existing control/target indices stay fixed.
inline constexpr std::size_t retiredFxModeIndex = 14;
inline constexpr std::size_t irDiffusionIndex = 21, irDensityIndex = 22;
inline constexpr std::size_t irPreDelayIndex = 23, irEarlyLateIndex = 24;
inline constexpr std::array<ParameterSpec, 25> irShapeParameters {{
    { "irLength", "IR Length", "LENGTH", "Retain this percentage of the original WAV duration.", "%", 1.0f, 100.0f, 0.1f, 100.0f, 50.0f, 1 },
    { "irAttack", "IR Attack", "ATTACK", "Fade in over this percentage of the retained response.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irRelease", "IR Release", "RELEASE", "Fade out over this percentage of the retained response.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irPitch", "IR Pitch", "PITCH", "Transpose the IR by resampling; also changes duration.", "st", -12.0f, 12.0f, 0.1f, 0.0f, 0.0f, 1 },
    { "irStretch", "IR Stretch", "STRETCH", "Change duration using pitch-preserving overlap-add.", "%", 50.0f, 200.0f, 0.1f, 100.0f, 100.0f, 1 },
    { "irReverse", "IR Reverse", "REVERSE", "Reverse the response before applying attack and release.", "", 0.0f, 1.0f, 1.0f, 0.0f, 0.5f, 0 },
    { "irLowCut", "IR Low Cut", "LO CUT", "Remove bass from the IR; 20 Hz bypasses the filter.", "Hz", 20.0f, 2000.0f, 1.0f, 20.0f, 200.0f, 0 },
    { "irHighCut", "IR High Cut", "HI CUT", "Remove treble from the IR; 20000 Hz bypasses the filter.", "Hz", 1000.0f, 20000.0f, 1.0f, 20000.0f, 5000.0f, 0 },
    { "irLowEq", "IR Low EQ", "LO EQ", "Boost or cut the IR bass with a 250 Hz shelf.", "dB", -12.0f, 12.0f, 0.1f, 0.0f, 0.0f, 1 },
    { "irHighEq", "IR High EQ", "HI EQ", "Boost or cut the IR treble with a 4 kHz shelf.", "dB", -12.0f, 12.0f, 0.1f, 0.0f, 0.0f, 1 },
    { "irChorus", "FX Chorus", "CHORUS", "Blend stereo chorus into the shared wet reverb after Hybrid balance; zero bypasses it.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irModRate", "FX Modulation Rate", "RATE", "Set the chorus modulation speed.", "Hz", 0.05f, 5.0f, 0.01f, 0.7f, 0.7f, 2 },
    { "irModDepth", "FX Modulation Depth", "DEPTH", "Set the chorus delay modulation depth.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "irWidth", "IR Width", "WIDTH", "Adjust stereo IR side level; 100% is unchanged.", "%", 0.0f, 200.0f, 0.1f, 100.0f, 100.0f, 1 },
    { "irChorusMode", "Retired FX Mode", "", "Unused legacy slot; not exposed as a parameter.", "", 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0 },
    { "irDrive", "FX Drive", "DRIVE", "Saturate the wet signal; zero bypasses saturation.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irBits", "FX Bits", "BITS", "Reduce wet-signal bit depth from 24 to 4 bits; OFF bypasses quantisation.", "bit", irBitsMin, irBitsOff, 1.0f, irBitsOff, 14.5f, 0 },
    { "irLoFi", "FX Lo-Fi", "LO-FI", "Reduce wet-signal sample rate; zero bypasses it.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irStart", "IR Start", "START", "Skip this percentage of the original WAV before retaining LENGTH.", "%", 0.0f, 99.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irCurve", "IR Curve", "CURVE", "Shape attack and release fades; zero is linear.", "%", -100.0f, 100.0f, 0.1f, 0.0f, 0.0f, 1 },
    { "irBlend", "IR Blend", "BLEND", "Mix WAV A and B before shared IR editing; -100% is A, 0% equal, +100% is B.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irDiffusion", "IR Diffusion", "DIFF", "Smooth the IR with short, progressively scattered reflections; zero preserves the original response.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irDensity", "IR Density", "DENS", "Fill sparse reflection gaps with a dense short reflection network; zero bypasses enhancement.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irPreDelay", "IR Pre-Delay", "PRE-DLY", "Add silence before the edited IR; 0 ms preserves its original timing.", "ms", 0.0f, 500.0f, 0.1f, 0.0f, 30.0f, 1 },
    { "irEarlyLate", "IR Early / Late", "ELY/LT", "Balance early reflections and the late tail of the edited IR; -100% early, 0% unchanged, +100% late.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 }
}};
// These six effects already have live wet-signal implementations. These shared FX
// controls are sequencer targets; never modulate the worker's kernel inputs.
inline constexpr std::array<std::size_t, 6> liveIrTargetIndices {{ 10, 11, 12, 15, 16, 17 }};
inline constexpr bool isLiveIrTargetIndex(std::size_t index) noexcept
{
    for (auto candidate : liveIrTargetIndices)
        if (candidate == index) return true;
    return false;
}
struct IrRandomRange { std::size_t index; float minimum, maximum; };
// Conservative one-shot ranges for the eighteen IR editing knobs. Exclude
// WAV selection, blend, reverse, shared shaping and output levels.
inline constexpr std::array<IrRandomRange, 18> irRandomRanges {{
    {0, 65.0f, 100.0f}, {1, 0.0f, 12.0f}, {2, 0.0f, 35.0f},
    {3, -3.0f, 3.0f}, {4, 85.0f, 115.0f}, {6, 20.0f, 250.0f},
    {7, 6000.0f, 20000.0f}, {8, -3.0f, 3.0f}, {9, -3.0f, 3.0f},
    {10, 0.0f, 35.0f}, {11, 0.15f, 1.5f}, {12, 15.0f, 65.0f},
    {13, 70.0f, 130.0f}, {15, 0.0f, 20.0f}, {16, 12.0f, irBitsOff},
    {17, 0.0f, 15.0f}, {18, 0.0f, 12.0f}, {19, -35.0f, 35.0f}
}};
using IrShape = std::array<float, irShapeParameters.size()>;
inline constexpr IrShape defaultIrShape {{ 100.0f, 0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 20.0f, 20000.0f, 0.0f, 0.0f, 0.0f, 0.7f, 50.0f, 100.0f, 1.0f, 0.0f, irBitsOff, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 50.0f }};
inline IrShape sanitiseIrShape(IrShape shape) noexcept
{
    for (std::size_t i = 0; i < shape.size(); ++i)
        shape[i] = std::isfinite(shape[i]) ? std::clamp(shape[i], irShapeParameters[i].minimum, irShapeParameters[i].maximum) : defaultIrShape[i];
    shape[5] = shape[5] >= 0.5f ? 1.0f : 0.0f;
    shape[retiredFxModeIndex] = 1.0f;
    shape[16] = std::round(shape[16]);
    return shape;
}
// Only edits that affect the convolution kernel participate in worker change detection.
inline IrShape kernelIrShape(IrShape shape) noexcept
{
    shape = sanitiseIrShape(shape);
    for (const auto index : liveIrTargetIndices) shape[index] = defaultIrShape[index];
    return shape;
}
struct IrEnvelope
{
    int start = 0, length = 0, attack = 0, release = 0;
    float exponent = 1.0f;
    IrEnvelope(int original, double rate, IrShape settings, int maximumLength = 2147483647) noexcept
    {
        if (original < 1) return;
        settings = sanitiseIrShape(settings);
        start = std::clamp(static_cast<int>(std::lround(double(original) * settings[18] * 0.01)), 0, original - 1);
        const int available = original - start;
        length = std::clamp(static_cast<int>(std::lround(double(available) * settings[0] * 0.01)), 1, available);
        length = std::min(length, std::max(1, maximumLength));
        exponent = std::exp2(settings[19] * 0.02f);
        const int span = length - 1;
        attack = static_cast<int>(std::lround(double(span) * settings[1] * 0.01));
        release = static_cast<int>(std::lround(double(span) * settings[2] * 0.01));
        // A cropped response gets a short end fade to avoid a hard cut.
        if (length < available && span > 1)
            release = std::max(release, std::min(span / 2, static_cast<int>(std::lround(rate * 0.005))));
        // Avoid silencing very short responses by overlapping both endpoints.
        if (length <= 2) attack = release = 0;
    }
    float gain(int sample) const noexcept
    {
        float g = 1.0f;
        if (attack > 0 && sample < attack) g = float(sample) / float(attack);
        const int end = length - 1 - sample;
        if (release > 0 && end < release) g *= float(end) / float(release);
        return exponent == 1.0f || g == 1.0f || g == 0.0f ? g : std::pow(g, exponent);
    }
};
}
