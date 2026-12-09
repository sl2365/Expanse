#pragma once
#include "ExpanseIrShape.h"
#include <utility>

namespace expansefx::reverb
{
// Fixed stereo width edit, independent of the live effects. Neutral width is exact.
template<class Buffer> void applyIrWidth(Buffer& ir, double rate, const IrShape& s)
{
    const int n = ir.getNumSamples();
    if (n < 1 || !std::isfinite(rate) || rate < 8000.0) return;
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
