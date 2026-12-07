#pragma once
#include "ExpanseIrShape.h"

namespace expansefx::reverb
{
// Offline, second-order Butterworth cuts and broad unity-slope shelves.
// Coefficients are computed once per edit; each channel has independent state.
struct IrToneBiquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    static IrToneBiquad normalised(double b0, double b1, double b2,
                                    double a0, double a1, double a2) noexcept
    { return { b0/a0, b1/a0, b2/a0, a1/a0, a2/a0 }; }

    static IrToneBiquad cut(double rate, double hz, bool highPass) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        const double w = 2.0*pi*hz/rate, c = std::cos(w), alpha = std::sin(w)*0.7071067811865475;
        const double b = highPass ? (1+c)*0.5 : (1-c)*0.5;
        return normalised(b, highPass ? -2*b : 2*b, b, 1+alpha, -2*c, 1-alpha);
    }

    static IrToneBiquad shelf(double rate, double hz, double db, bool high) noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        const double A = std::pow(10.0, db/40.0), w = 2*pi*hz/rate;
        const double c = std::cos(w), beta = std::sqrt(2*A)*std::sin(w);
        const double p = A+1, m = A-1;
        if (high)
            return normalised(A*(p+m*c+beta), -2*A*(m+p*c), A*(p+m*c-beta),
                              p-m*c+beta, 2*(m-p*c), p-m*c-beta);
        return normalised(A*(p-m*c+beta), 2*A*(m-p*c), A*(p-m*c-beta),
                          p+m*c+beta, -2*(m+p*c), p+m*c-beta);
    }
};

template<class Buffer> void applyIrTone(Buffer& ir, double rate, const IrShape& s)
{
    if (s[6] <= 20.0f && s[7] >= 20000.0f && s[8] == 0.0f && s[9] == 0.0f) return;
    if (!std::isfinite(rate) || rate < 8000.0) return;
    std::array<IrToneBiquad, 4> filters {};
    std::size_t count = 0;
    if (s[6] > 20.0f) filters[count++] = IrToneBiquad::cut(rate, s[6], true);
    if (s[7] < 20000.0f && s[7] < rate*0.49) filters[count++] = IrToneBiquad::cut(rate, s[7], false);
    if (s[8] != 0.0f) filters[count++] = IrToneBiquad::shelf(rate, 250.0, s[8], false);
    if (s[9] != 0.0f) filters[count++] = IrToneBiquad::shelf(rate, std::min(4000.0, rate*0.4), s[9], true);
    // Stage-major processing avoids a variable inner loop and skips inactive bands.
    for (int c = 0; c < ir.getNumChannels(); ++c)
    {
        auto* data = ir.getWritePointer(c);
        for (std::size_t k = 0; k < count; ++k)
        {
            const auto f = filters[k];
            double z1 = 0, z2 = 0;
            for (int i = 0; i < ir.getNumSamples(); ++i)
            {
                const double x = data[i], y = f.b0*x + z1;
                z1 = f.b1*x - f.a1*y + z2;
                z2 = f.b2*x - f.a2*y;
                if (std::abs(z1) < 1e-30) z1 = 0;
                if (std::abs(z2) < 1e-30) z2 = 0;
                data[i] = static_cast<float>(y);
            }
        }
    }
}
}
