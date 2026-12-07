#pragma once
#include "ExpanseReverbParameters.h"
#include <algorithm>
#include <cmath>

namespace expansefx::reverb
{
// Real quantiser bit counts, plus one explicit bypass position.
inline constexpr float irBitsMin = 4.0f, irBitsMax = 24.0f, irBitsOff = 25.0f;
inline constexpr std::array<ParameterSpec, 21> irShapeParameters {{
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
    { "irChorus", "IR Chorus", "CHORUS", "Blend stereo chorus into the IR or live wet reverb; zero bypasses it.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irModRate", "IR Modulation Rate", "RATE", "Set the chorus modulation speed.", "Hz", 0.05f, 5.0f, 0.01f, 0.7f, 0.7f, 2 },
    { "irModDepth", "IR Modulation Depth", "DEPTH", "Set the chorus delay modulation depth.", "%", 0.0f, 100.0f, 0.1f, 50.0f, 50.0f, 1 },
    { "irWidth", "IR Width", "WIDTH", "Adjust stereo IR side level; 100% is unchanged.", "%", 0.0f, 200.0f, 0.1f, 100.0f, 100.0f, 1 },
    { "irChorusMode", "FX Mode", "FX MODE", "Choose fixed IR effects or live wet-signal chorus and character processing.", "", 0.0f, 1.0f, 1.0f, 1.0f, 0.5f, 0 },
    { "irDrive", "IR Drive", "DRIVE", "Saturate the IR or live wet signal; zero bypasses saturation.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irBits", "IR Bits", "BITS", "Reduce IR or live wet-signal bit depth from 24 to 4 bits; OFF bypasses quantisation.", "bit", irBitsMin, irBitsOff, 1.0f, irBitsOff, 10.0f, 0 },
    { "irLoFi", "IR Lo-Fi", "LO-FI", "Reduce IR or live wet-signal sample rate; zero bypasses it.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irStart", "IR Start", "START", "Skip this percentage of the original WAV before retaining LENGTH.", "%", 0.0f, 99.0f, 0.1f, 0.0f, 50.0f, 1 },
    { "irCurve", "IR Curve", "CURVE", "Shape attack and release fades; zero is linear.", "%", -100.0f, 100.0f, 0.1f, 0.0f, 0.0f, 1 },
    { "irBlend", "IR Blend", "BLEND", "Mix WAV A and B before shared IR editing; 0% is A, 100% is B.", "%", 0.0f, 100.0f, 0.1f, 0.0f, 50.0f, 1 }
}};
using IrShape = std::array<float, irShapeParameters.size()>;
inline constexpr IrShape defaultIrShape {{ 100.0f, 0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 20.0f, 20000.0f, 0.0f, 0.0f, 0.0f, 0.7f, 50.0f, 100.0f, 1.0f, 0.0f, irBitsOff, 0.0f, 0.0f, 0.0f, 0.0f }};
inline IrShape sanitiseIrShape(IrShape shape) noexcept
{
    for (std::size_t i = 0; i < shape.size(); ++i)
        shape[i] = std::isfinite(shape[i]) ? std::clamp(shape[i], irShapeParameters[i].minimum, irShapeParameters[i].maximum) : defaultIrShape[i];
    shape[5] = shape[5] >= 0.5f ? 1.0f : 0.0f;
    shape[14] = shape[14] >= 0.5f ? 1.0f : 0.0f;
    shape[16] = std::round(shape[16]);
    return shape;
}
// Only edits that affect the convolution kernel participate in worker change detection.
inline IrShape kernelIrShape(IrShape shape) noexcept
{
    shape = sanitiseIrShape(shape);
    if (shape[14] >= 0.5f)
    { shape[15] = 0.0f; shape[16] = irBitsOff; shape[17] = 0.0f; }
    if (shape[14] >= 0.5f || shape[10] == 0.0f)
    {
        shape[10] = 0.0f; shape[11] = defaultIrShape[11]; shape[12] = defaultIrShape[12]; shape[14] = 1.0f;
    }
    return shape;
}
struct IrEnvelope
{
    int start = 0, length = 0, attack = 0, release = 0;
    float exponent = 1.0f;
    IrEnvelope(int original, double rate, IrShape settings) noexcept
    {
        if (original < 1) return;
        settings = sanitiseIrShape(settings);
        start = std::clamp(static_cast<int>(std::lround(double(original) * settings[18] * 0.01)), 0, original - 1);
        const int available = original - start;
        length = std::clamp(static_cast<int>(std::lround(double(available) * settings[0] * 0.01)), 1, available);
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
