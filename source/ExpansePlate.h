#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
enum class PlateSpace { bright, classic, dark, metallic, smooth };
inline constexpr int plateSpaceCount = 5;
inline constexpr auto plateSpaceParameterId = "plateSpace";
inline constexpr std::array<const char*, plateSpaceCount> plateSpaceNames {{ "Bright", "Classic", "Dark", "Metallic", "Smooth" }};
struct PlateProfile
{
    float scaleA, scaleB, highRatio, scatter, brightness, earlyScale, lateScale, wetTrim;
};
inline constexpr std::array<PlateProfile, plateSpaceCount> plateProfiles {{
    {0.70f, 0.89f, 1.55f, 0.75f, 1.65f, 1.20f, 0.95f, 0.80f},
    {1.00f, 1.00f, 0.90f, 0.92f, 1.00f, 1.00f, 1.00f, 1.00f},
    {1.20f, 1.13f, 0.25f, 0.95f, 0.26f, 0.80f, 1.08f, 1.35f},
    {0.34f, 0.49f, 1.15f, 0.32f, 1.25f, 1.55f, 0.95f, 0.80f},
    {1.46f, 1.55f, 0.80f, 1.20f, 0.88f, 0.35f, 1.20f, 1.15f}
}};
// Coupled plate tank with in-loop allpasses, distributed stereo pickups,
// independent band losses and separate wet-output diffusion.
class Plate
{
public:
    void prepare(double sampleRate, const Settings& initial, PlateSpace space = PlateSpace::classic, float lowTime = 100.0f, float highTime = 100.0f)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        inputDiffusion.prepare(rate);
        levelControl.prepare(rate);
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * 0.500f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * 0.16f) + 4);
        for (std::size_t i = 0; i < tank.size(); ++i)
            tank[i].prepare(static_cast<std::size_t>(rate * tankSeconds[i] * 8.0f) + 4);
        for (std::size_t i = 0; i < allpasses.size(); ++i)
        {
            apDelay[i] = std::max(1.0f, std::round(rate * apSeconds[i]));
            allpasses[i].prepare(static_cast<std::size_t>(apDelay[i] * (i < 4 ? 4.0f : 1.0f)) + 4);
        }
        fast = 1.0f - std::exp(-1.0f / (0.020f * rate));
        slow = 1.0f - std::exp(-1.0f / (0.100f * rate));
        tonePole = 1.0f - std::exp(-6.283185307f * 1800.0f / rate);
        configured = false; setSettings(initial, space, lowTime, highTime); reset();
    }
    void reset() noexcept
    {
        inputDiffusion.reset();
        levelControl.reset();
        for (auto& d : pre) d.reset();
        for (auto& d : early) d.reset();
        for (auto& d : tank) d.reset();
        for (auto& d : allpasses) d.reset();
        low.fill(0.0f); toneLow.fill(0.0f); current = target;
    }
    void setSettings(const Settings& values, PlateSpace space = PlateSpace::classic, float lowTime = 100.0f, float highTime = 100.0f) noexcept
    {
        space = static_cast<PlateSpace>(std::clamp(static_cast<int>(space), 0, plateSpaceCount - 1));
        lowTime = std::clamp(lowTime * 0.01f, 0.5f, 2.0f);
        highTime = std::clamp(highTime * 0.01f, 0.5f, 2.0f);
        if (configured && values == previous && space == previousSpace && lowTime == previousLow && highTime == previousHigh) return;
        const auto& p = plateProfiles[static_cast<std::size_t>(space)];
        const auto percent = [&](std::size_t i) { return std::clamp(values[i] * 0.01f, 0.0f, 1.0f); };
        constexpr std::array<float, 5> densityExponent {{ 1.2f, 1.0f, 0.8f, 3.0f, 0.30f }};
        constexpr std::array<float, 5> widthScale {{ 1.05f, 1.0f, 0.80f, 0.65f, 1.30f }};
        const auto index = static_cast<std::size_t>(space);
        const float density = std::pow(percent(4), densityExponent[index]), damp = percent(5);
        target.size = acousticSize(percent(1)) * 0.5f * (p.scaleA + p.scaleB);
        target.pre = rate * std::clamp(values[2], 0.0f, 500.0f) * 0.001f;
        const float rt = std::clamp(values[0], 0.1f, 30.0f);
        const float rtLow = std::clamp(rt * lowTime, 0.05f, 30.0f);
        const float rtHigh = std::clamp(rt * highTime * p.highRatio * (1.0f - 0.80f*damp*damp), 0.04f, 30.0f);
        for (std::size_t i = 0; i < tank.size(); ++i)
        {
            const float scale = i == 0 ? p.scaleA : p.scaleB;
            target.delay[i] = std::max(1.0f, std::round(rate * tankSeconds[i] * acousticSize(percent(1)) * scale * (1.0f + 0.95f*(1.0f-density)*(1.0f-density))));
            const float seconds = target.delay[i]/rate + (apDelay[4+2*i]+apDelay[5+2*i])/rate;
            target.gain[i] = std::exp(-6.907755279f * seconds / rtLow);
            target.highGain[i] = std::exp(-6.907755279f * seconds / rtHigh);
        }
        target.excitation = acousticExcitation(target.gain, target.highGain, 0.025f, 0.015f);
        target.damping = 1.0f - std::exp(-6.283185307f * std::min(rate*0.4f, 9500.0f-8300.0f*damp) / rate);
        const float angle = 1.18f * density;
        target.cosine = std::cos(angle); target.sine = std::sin(angle);
        target.scatter = std::min(0.72f, 0.65f * p.scatter * density);
        target.pickups = density;
        target.pickupNorm = 1.0f / std::sqrt(1.0f + 1.6f*target.pickups*target.pickups);
        target.diffusion = std::min(0.70f, 0.60f*p.scatter);
        const float amount = percent(3);
        target.direct = std::cos(1.570796327f * amount); target.diffuse = std::sin(1.570796327f * amount);
        target.brightness = p.brightness * (1.0f - 0.45f*damp*damp);
        target.earlyLevel = p.earlyScale; target.lateLevel = 1.25f*p.lateScale; target.wetTrim = p.wetTrim;
        const float width = std::clamp(values[6] * 0.01f, 0.0f, 2.0f);
        target.width = (width <= 1.0f ? width : 1.0f + 1.4f*(width-1.0f)) * widthScale[index];
        target.widthNorm = target.width > 1.0f ? std::sqrt(2.0f/(1.0f+target.width*target.width)) : 1.0f;
        target.balance = percent(7);
        previous = values; previousSpace = space; previousLow = lowTime; previousHigh = highTime; configured = true;
    }
    Stereo process(float left, float right) noexcept
    {
        const auto smooth = [](float& a, float b, float k) { a += (b-a)*k; };
        smooth(current.size,target.size,slow);
        current.pre += std::clamp((target.pre-current.pre)*slow,-0.45f,0.45f);
        smooth(current.diffusion,target.diffusion,fast); smooth(current.direct,target.direct,fast); smooth(current.diffuse,target.diffuse,fast);
        smooth(current.scatter,target.scatter,fast); smooth(current.cosine,target.cosine,fast); smooth(current.sine,target.sine,fast);
        smooth(current.damping,target.damping,fast); smooth(current.width,target.width,fast); smooth(current.widthNorm,target.widthNorm,fast);
        smooth(current.balance,target.balance,fast); smooth(current.pickups,target.pickups,fast); smooth(current.pickupNorm,target.pickupNorm,fast);
        smooth(current.excitation,target.excitation,fast); smooth(current.brightness,target.brightness,fast); smooth(current.earlyLevel,target.earlyLevel,fast); smooth(current.lateLevel,target.lateLevel,fast); smooth(current.wetTrim,target.wetTrim,fast);
        for (std::size_t i=0;i<2;++i)
        {
            const float delta = target.delay[i]-current.delay[i];
            if (std::abs(delta)<0.002f) current.delay[i]=target.delay[i];
            else current.delay[i]+=std::clamp(delta*slow,-0.45f,0.45f);
            smooth(current.gain[i],target.gain[i],fast); smooth(current.highGain[i],target.highGain[i],fast);
        }
        const auto predelay = [&](DelayLine& d,float x) {
            const float y=current.pre<1.0f?x+current.pre*(d.read(1.0f)-x):d.read(current.pre); d.push(x); return y; };
        const float pl=predelay(pre[0],left), pr=predelay(pre[1],right);
        const auto excitation = inputDiffusion.process(pl, pr, current.diffuse, current.size);
        float el=0.0f, er=0.0f;
        for (std::size_t i=0;i<earlySeconds.size();++i)
        {
            const float t=earlySeconds[i]*rate*current.size;
            const float l=early[0].read(t), r=early[1].read(t*1.071f);
            const float w=earlyWeights[i]*(i<2?1.0f:current.pickups);
            el+=w*(0.8f*l+0.2f*r); er+=w*(0.8f*r+0.2f*l);
        }
        early[0].push(pl); early[1].push(pr);
        const auto allpass=[&](std::size_t i,float x,float g) {
            const float d=allpasses[i].read(i < 4 ? std::max(1.0f, apDelay[i] * (0.40f + 0.60f * current.size)) : apDelay[i]); const float y=d-g*x; allpasses[i].push(x+g*y); return y; };
        const float ta=current.delay[0],tb=current.delay[1],a=tank[0].read(ta),b=tank[1].read(tb);
        low[0]+=current.damping*(a-low[0]); low[1]+=current.damping*(b-low[1]);
        const float fa=current.highGain[0]*a+(current.gain[0]-current.highGain[0])*low[0];
        const float fb=current.highGain[1]*b+(current.gain[1]-current.highGain[1])*low[1];
        // Loss-aware input trim only; orthogonal feedback rotation is unchanged.
        const float xa=0.30f*current.excitation*levelControl.excitationGain()*(0.85f*excitation.left+0.15f*excitation.right)+current.cosine*fa+current.sine*fb;
        const float xb=0.30f*current.excitation*levelControl.excitationGain()*(0.85f*excitation.right-0.15f*excitation.left)-current.sine*fa+current.cosine*fb;
        const float g=current.scatter;
        const float ya=allpass(5,allpass(4,xa,-g),0.87f*g);
        const float yb=allpass(7,allpass(6,xb,-g),0.87f*g);
        const float ll=current.pickupNorm*(0.55f*a+current.pickups*(0.48f*tank[0].read(ta*0.23f)-0.36f*tank[1].read(tb*0.37f)+0.41f*tank[0].read(ta*0.71f)));
        const float lr=current.pickupNorm*(0.55f*b+current.pickups*(0.48f*tank[1].read(tb*0.19f)-0.36f*tank[0].read(ta*0.41f)+0.41f*tank[1].read(tb*0.67f)));
        tank[0].push(std::clamp(ya,-32.0f,32.0f)); tank[1].push(std::clamp(yb,-32.0f,32.0f));
        const float dl=(1.0f-current.balance)*el*current.earlyLevel+current.balance*ll*current.lateLevel;
        const float dr=(1.0f-current.balance)*er*current.earlyLevel+current.balance*lr*current.lateLevel;
        const float sl=allpass(1,allpass(0,dl,current.diffusion),-0.85f*current.diffusion);
        const float sr=allpass(3,allpass(2,dr,current.diffusion),-0.85f*current.diffusion);
        const float rawL=current.direct*dl+current.diffuse*sl,rawR=current.direct*dr+current.diffuse*sr;
        toneLow[0]+=tonePole*(rawL-toneLow[0]); toneLow[1]+=tonePole*(rawR-toneLow[1]);
        const float l=toneLow[0]+current.brightness*(rawL-toneLow[0]),r=toneLow[1]+current.brightness*(rawR-toneLow[1]);
        const float mid=0.5f*(l+r),side=0.5f*(l-r)*current.width;
        return levelControl.process(left, right, {3.15f*current.widthNorm*current.wetTrim*(mid+side),3.15f*current.widthNorm*current.wetTrim*(mid-side)});
    }
private:
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    struct Coefficients
    {
        float size=1,pre=0,diffusion=0,direct=1,diffuse=0,scatter=0,cosine=1,sine=0,damping=1,width=1,widthNorm=1,balance=0.7f;
        float excitation=1,pickups=1,pickupNorm=1,brightness=1,earlyLevel=1,lateLevel=1,wetTrim=1;
        std::array<float,2> gain{},highGain{},delay{};
    } current,target;
    static constexpr std::array<float,2> tankSeconds{{0.0617f,0.0739f}};
    static constexpr std::array<float,8> apSeconds{{0.0017f,0.0049f,0.0023f,0.0059f,0.0113f,0.0179f,0.0137f,0.0193f}};
    static constexpr std::array<float,8> earlySeconds{{0.0013f,0.0029f,0.0047f,0.0061f,0.0083f,0.0119f,0.0157f,0.0203f}};
    static constexpr std::array<float,8> earlyWeights{{0.31f,-0.24f,0.26f,-0.20f,0.18f,0.14f,-0.11f,0.09f}};
    std::array<DelayLine,2> pre,early,tank;
    std::array<DelayLine,8> allpasses;
    std::array<float,8> apDelay{};
    std::array<float,2> low{},toneLow{};
    Settings previous{};
    PlateSpace previousSpace=PlateSpace::classic;
    float previousLow=1.0f,previousHigh=1.0f;
    bool configured=false;
    float rate=44100.0f,fast=0.001f,slow=0.0002f,tonePole=1.0f;
};
}
