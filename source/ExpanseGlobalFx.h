#pragma once
#include "ExpanseLiveChorus.h"
#include "ExpanseLiveCharacter.h"
#include "ExpanseConvolutionLevel.h"

namespace expansefx::reverb
{
// One shared live wet FX path, after calibrated engine blending, before Freeze/SHAPE/DUCK.
class GlobalFx
{
public:
    void prepare(double rate) { chorus.prepare(rate); character.prepare(rate); protection.prepare(rate); }
    void reset() noexcept { chorus.reset(); character.reset(); protection.reset(); }
    void setControls(float mix, float rate, float depth, float drive, float bits, float lofi) noexcept
    { chorus.setControls(mix, rate, depth); character.setControls(drive, bits, lofi); }
    void process(float& left, float& right) noexcept
    {
        const bool mod = chorus.needsProcessing(), color = character.needsProcessing();
        if (!mod && !color) { protection.reset(); return; }
        if (mod) chorus.process(left, right);
        if (color) character.process(left, right);
        protection.process(left, right);
    }
private:
    LiveChorus chorus;
    LiveCharacter character;
    WetLevel<false> protection;
};
}
