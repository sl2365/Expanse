#pragma once
#include "ExpanseIrShape.h"
#include <utility>

namespace expansefx::reverb
{
// Offline chorus: stereo-linked source, opposite modulation phase per channel.
// No extra duration; zero chorus and neutral width are exact no-ops.
template<class Buffer> void applyIrMod(Buffer& ir, double rate, const IrShape& s)
{
    const int n = ir.getNumSamples(), channels = ir.getNumChannels();
    if (n < 1 || !std::isfinite(rate) || rate < 8000.0) return;
    if (s[14] < 0.5f && s[10] > 0.0f)
    {
        Buffer out(2, n);
        constexpr double pi = 3.14159265358979323846;
        const double phaseStep = 2.0*pi*s[11]/rate;
        const double base = 0.018*rate, depth = 0.012*rate*s[12]*0.01;
        // Stronger fixed stereo texture, with two phase-offset voices.
        const float wet = 0.8f*s[10]*0.01f;
        auto* l = out.getWritePointer(0); auto* r = out.getWritePointer(1);
        const auto* a = ir.getWritePointer(0);
        const auto* b = ir.getWritePointer(channels-1);
        const auto sample = [n](const float* x, double position)
        {
            const int i = static_cast<int>(std::floor(position));
            const double t = position-i;
            const auto at = [x,n](int j) { return j >= 0 && j < n ? double(x[j]) : 0.0; };
            const double y0=at(i-1), y1=at(i), y2=at(i+1), y3=at(i+2);
            return static_cast<float>(y1+0.5*t*(y2-y0+t*(2*y0-5*y1+4*y2-y3+t*(3*(y1-y2)+y3-y0))));
        };
        for (int i=0; i<n; ++i)
        {
            const double d = depth*std::sin(phaseStep*i);
            const double q = depth*std::cos(phaseStep*i);
            l[i] = a[i]+wet*(0.65f*sample(a,i-base-d)+0.35f*sample(b,i-base-q)-a[i]);
            r[i] = b[i]+wet*(0.65f*sample(b,i-base+d)+0.35f*sample(a,i-base+q)-b[i]);
        }
        ir = std::move(out);
    }
    if (ir.getNumChannels() == 2 && s[13] != 100.0f)
    {
        auto* l = ir.getWritePointer(0); auto* r = ir.getWritePointer(1);
        const float width = s[13]*0.01f;
        for (int i=0; i<n; ++i)
        {
            const float mid = 0.5f*l[i]+0.5f*r[i], side = (0.5f*l[i]-0.5f*r[i])*width;
            l[i]=mid+side; r[i]=mid-side;
        }
    }
}
}
