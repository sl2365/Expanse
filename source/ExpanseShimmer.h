#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
enum class ShimmerSpace { classic, ethereal, luminous, shadow };
inline constexpr int shimmerSpaceCount = 4;
inline constexpr auto shimmerSpaceParameterId = "shimmerSpace";
inline constexpr std::array<const char*, shimmerSpaceCount> shimmerSpaceNames {{ "Classic", "Ethereal", "Luminous", "Shadow" }};
struct ShimmerProfile
{
    float spacing, earlySpacing, highRatio, diffusionBias, earlyLevel, lateLevel, widthScale, pitchLevel, pitchReturn, wetTrim, toneHz, toneMix;
};
inline constexpr std::array<ShimmerProfile, shimmerSpaceCount> shimmerProfiles {{
    {1.f,1.f,1.f,0.f,1.f,1.f,1.f,1.f,1.f,1.f,1800.f,0.f},
    {1.55f,1.38f,1.20f,.22f,.24f,1.10f,1.55f,1.35f,1.08f,1.60f,5500.f,.20f},
    {.58f,.62f,2.20f,-.28f,1.65f,.78f,1.18f,1.15f,.70f,.70f,10000.f,0.f},
    {1.23f,.92f,.22f,.10f,.52f,1.15f,.48f,.72f,.82f,3.50f,2400.f,.70f}
}};
// Eight-line diffuse tank with a separate four-path pitched recirculation network.
// Four overlapping, complementary windows per pitch voice; no direct shifted
// output, no allocation or transcendental functions in the sample loop.
class Shimmer
{
    struct PitchVoice
    {
        DelayLine history;
        float span=1.f, phase=0.f, initial=0.f, lp=1.f, hp=1.f;
        std::array<float,4> low {};
        float dc=0.f;
        void prepare(float rate, float seconds, float offset)
        {
            span=std::max(8.f,std::round(rate*seconds)); initial=offset;
            lp=1.f-std::exp(-6.283185307f*std::min(6500.f,rate*.135f)/rate);
            hp=1.f-std::exp(-6.283185307f*75.f/rate);
            history.prepare(static_cast<std::size_t>(span)+8); reset();
        }
        void reset() noexcept { history.reset(); phase=initial; low.fill(0.f); dc=0.f; }
        float process(float x,float speed) noexcept
        {
            for(auto& s:low) { s+=lp*(x-s); x=s; }
            dc+=hp*(x-dc); x-=dc;
            float y=0.f;
            for(int j=0;j<4;++j)
            {
                float p=phase+.25f*static_cast<float>(j); if(p>=1.f) p-=1.f;
                const float t=1.f-std::abs(2.f*p-1.f);
                const float w=t*t*t*(10.f+t*(-15.f+6.f*t));
                y+=w*history.read(2.f+span*p);
            }
            history.push(x);
            phase+=(1.f-speed)/span;
            if(phase>=1.f) phase-=1.f; else if(phase<0.f) phase+=1.f;
            return .5f*y;
        }
    };
public:
    void prepare(double sampleRate,const Settings& initial,float loTime=100.f,float hiTime=100.f,float shift=12.f,float amount=45.f, ShimmerSpace space=ShimmerSpace::classic)
    {
        rate=static_cast<float>(std::max(8000.0,sampleRate));
        for(auto& d:pre) d.prepare(static_cast<std::size_t>(rate*.5f)+4);
        for(auto& d:early) d.prepare(static_cast<std::size_t>(rate*.34f)+4);
        for(std::size_t i=0;i<lines.size();++i)
            lines[i].prepare(static_cast<std::size_t>(rate*times[i]*11.f)+4);
        for(std::size_t i=0;i<pitch.size();++i)
        {
            pitch[i].prepare(rate,pitchSpans[i],.17f*static_cast<float>(i));
            shimmerLines[i].prepare(static_cast<std::size_t>(rate*times[i*2]*11.f)+4);
        }
        for(std::size_t i=0;i<diffusers.size();++i)
        {
            diffuserDelay[i]=std::max(1.f,std::round(rate*diffuserTimes[i]));
            diffusers[i].prepare(static_cast<std::size_t>(diffuserDelay[i]*3.f)+4);
        }
        fast=1.f-std::exp(-1.f/(.020f*rate)); slow=1.f-std::exp(-1.f/(.100f*rate));
        inputDiffusion.prepare(rate); levelControl.prepare(rate);
        configured=false; setSettings(initial,loTime,hiTime,shift,amount,space); reset();
    }
    void reset() noexcept
    {
        for(auto& d:pre) d.reset();
        for(auto& d:early) d.reset();
        for(auto& d:lines) d.reset();
        for(auto& d:diffusers) d.reset();
        for(auto& p:pitch) p.reset();
        for(auto& d:shimmerLines) d.reset();
        inputDiffusion.reset(); levelControl.reset();
        low.fill(0.f); outputLow.fill(0.f); outputLow2.fill(0.f); current=target;
        pitchAwake=false;
    }
    void setSettings(const Settings& values,float loTime=100.f,float hiTime=100.f,float shift=12.f,float amount=45.f, ShimmerSpace space=ShimmerSpace::classic) noexcept
    {
        if(configured && values==previous && loTime==previousLo && hiTime==previousHi && shift==previousShift && amount==previousAmount && space==previousSpace) return;
        const auto& profile=shimmerProfiles[static_cast<std::size_t>(std::clamp(static_cast<int>(space),0,shimmerSpaceCount-1))];
        const auto pct=[&](std::size_t i){return std::clamp(values[i]*.01f,0.f,1.f);};
        const float density=pct(4)+.30f*pct(4)*(1.f-pct(4)),diff=pct(3),damp=pct(5);
        const float size=acousticSize(pct(1)), rt=std::clamp(values[0],.1f,30.f);
        const float lowRt=std::clamp(rt*loTime*.01f,.05f,30.f);
        const float highRt=std::clamp(rt*hiTime*.01f*(1.f-.82f*damp*damp)*profile.highRatio,.05f,30.f);
        const float mix=std::clamp(amount*.01f,0.f,1.f);
        target.pitchMix=std::abs(shift)<.01f?0.f:mix;
        target.speed=std::pow(2.f,std::clamp(shift,-12.f,12.f)/12.f);
        target.size=size*profile.earlySpacing; target.pre=rate*std::clamp(values[2],0.f,500.f)*.001f;
        target.density=density;
        const float angle=.20f+.585398163f*density;
        target.cosine=std::cos(angle); target.sine=std::sin(angle);
        target.damp=1.f-std::exp(-6.283185307f*std::min(rate*.4f,5200.f-4100.f*damp*damp)/rate);
        const float diffusion=std::clamp(diff+profile.diffusionBias*4.f*diff*(1.f-diff),0.f,1.f);
        target.direct=std::cos(1.570796327f*diffusion); target.diffuse=std::sin(1.570796327f*diffusion);
        const float width=std::clamp(values[6]*.01f*profile.widthScale,0.f,2.f);
        target.width=width; target.widthNorm=width>1.f?std::sqrt(2.f/(1.f+width*width)):1.f;
        target.balance=pct(7);
        target.earlyLevel=profile.earlyLevel; target.lateLevel=1.12f*profile.lateLevel;
        target.pitchLevel=profile.pitchLevel; target.pitchReturn=profile.pitchReturn; target.wetTrim=profile.wetTrim;
        target.tonePole=1.f-std::exp(-6.283185307f*std::min(rate*.4f,profile.toneHz)/rate); target.toneMix=profile.toneMix;
        for(std::size_t i=0;i<lines.size();++i)
        {
            target.delay[i]=std::max(1.f,std::round(rate*times[i]*size*(1.f+1.75f*(1.f-density)*(1.f-density))*profile.spacing));
            const float seconds=target.delay[i]/rate;
            target.gain[i]=std::exp(-6.907755279f*seconds/lowRt);
            target.highGain[i]=std::exp(-6.907755279f*seconds/highRt);
            target.excite[i]=.20f*(i<2?1.f:(i<4?.4f+.6f*density:.15f+.85f*density));
        }
        target.excitation=acousticExcitation(target.gain,target.highGain,.025f,.015f);
        previous=values; previousLo=loTime; previousHi=hiTime; previousShift=shift; previousAmount=amount; previousSpace=space; configured=true;
    }
    Stereo process(float left,float right) noexcept
    {
        const auto smooth=[](float& x,float y,float k){x+=(y-x)*k;};
        smooth(current.size,target.size,slow);
        smooth(current.excitation,target.excitation,fast);
        current.pre+=std::clamp((target.pre-current.pre)*slow,-.45f,.45f);
        smooth(current.density,target.density,fast); smooth(current.cosine,target.cosine,fast); smooth(current.sine,target.sine,fast);
        smooth(current.damp,target.damp,fast); smooth(current.direct,target.direct,fast); smooth(current.diffuse,target.diffuse,fast);
        smooth(current.width,target.width,fast); smooth(current.widthNorm,target.widthNorm,fast); smooth(current.balance,target.balance,fast);
        smooth(current.earlyLevel,target.earlyLevel,fast); smooth(current.lateLevel,target.lateLevel,fast);
        smooth(current.pitchLevel,target.pitchLevel,fast); smooth(current.pitchReturn,target.pitchReturn,fast); smooth(current.wetTrim,target.wetTrim,fast);
        smooth(current.tonePole,target.tonePole,fast); smooth(current.toneMix,target.toneMix,fast);
        if(target.toneMix==0.f && current.toneMix<1.e-5f) current.toneMix=0.f;
        smooth(current.pitchMix,target.pitchMix,fast); smooth(current.speed,target.speed,fast);
        if(target.pitchMix==0.f && current.pitchMix<1.e-5f) current.pitchMix=0.f;
        const bool shifting=current.pitchMix>0.f || target.pitchMix>0.f;
        if(shifting!=pitchAwake)
        {
            for(auto& p:pitch) p.reset();
            for(auto& d:shimmerLines) d.reset();
            pitchAwake=shifting;
        }
        const auto predelay=[&](DelayLine& d,float x){const float y=current.pre<1.f?x+current.pre*(d.read(1.f)-x):d.read(current.pre);d.push(x);return y;};
        const float l=predelay(pre[0],left),r=predelay(pre[1],right);
        const float scale=rate*current.size;
        float el=0.f,er=0.f;
        for(std::size_t i=0;i<earlyTimes.size();++i)
        {
            const float a=early[0].read(earlyTimes[i]*scale),b=early[1].read(earlyTimes[i]*scale*1.07f);
            const float w=earlyWeights[i]*(i<2?1.f:current.density);
            el+=w*(.8f*a+.2f*b); er+=w*(.8f*b+.2f*a);
        }
        early[0].push(l); early[1].push(r);
        const auto scattered=inputDiffusion.process(l,r,current.diffuse,std::min(current.size,4.f));
        std::array<float,8> v {};
        std::array<float,4> pitchedFeedback {};
        float ll=0.f,lr=0.f;
        for(std::size_t i=0;i<lines.size();++i)
        {
            const float delta=target.delay[i]-current.delay[i];
            if(std::abs(delta)<.002f) current.delay[i]=target.delay[i]; else current.delay[i]+=std::clamp(delta*slow,-.45f,.45f);
            smooth(current.gain[i],target.gain[i],fast); smooth(current.highGain[i],target.highGain[i],fast); smooth(current.excite[i],target.excite[i],fast);
            const float y=lines[i].read(current.delay[i]);
            ll+=leftSigns[i]*y; lr+=rightSigns[i]*y;
            low[i]+=current.damp*(y-low[i]);
            const float fb=current.highGain[i]*y+(current.gain[i]-current.highGain[i])*low[i];
            v[i]=fb;
            // One-way excitation from the main tank. No shifted energy can
            // destabilise or shorten its ordinary feedback decay.
            if(shifting && i%2==0)
            {
                const auto j=i/2;
                const float returned=shimmerLines[j].read(current.delay[i]);
                const float injection=.75f*current.pitchMix*fb*current.pitchLevel;
                pitchedFeedback[j]=pitch[j].process(injection+current.gain[i]*((.35f+.50f*current.pitchMix)*current.pitchReturn)*returned,current.speed);
                ll+=leftSigns[i]*returned; lr+=rightSigns[i]*returned;
            }
        }
        for(std::size_t stride=1;stride<8;stride*=2)
            for(std::size_t base=0;base<8;base+=2*stride)
                for(std::size_t j=0;j<stride;++j)
                {
                    const auto a=base+j,b=a+stride; const float x=v[a],y=v[b];
                    v[a]=current.cosine*x+current.sine*y; v[b]=current.cosine*y-current.sine*x;
                }
        for(std::size_t i=0;i<lines.size();++i)
            lines[i].push(std::clamp(v[i]+current.excite[i]*current.excitation*levelControl.excitationGain()*(scattered.left*leftSigns[i]+scattered.right*rightSigns[i])*.5f,-32.f,32.f));
        if(shifting)
        {
            // Normalised four-way Hadamard, with fixed signs to decorrelate the
            // octave recurrences. Recirculation gain is at most 0.918.
            const float a=pitchedFeedback[0],b=pitchedFeedback[1],c=pitchedFeedback[2],d=pitchedFeedback[3];
            shimmerLines[0].push(.5f*(a+b+c+d));
            shimmerLines[1].push(.5f*(a-b+c-d));
            shimmerLines[2].push(.5f*(a+b-c-d));
            shimmerLines[3].push(.5f*(a-b-c+d));
        }
        ll*=.353553391f; lr*=.353553391f;
        el*=current.earlyLevel; er*=current.earlyLevel; ll*=current.lateLevel; lr*=current.lateLevel;
        const float wl=el+current.balance*(ll-el),wr=er+current.balance*(lr-er);
        const auto allpass=[&](std::size_t i,float x){const float d=diffusers[i].read(std::max(1.f,diffuserDelay[i]*(.40f+.60f*std::min(current.size,4.f))));const float y=d-.64f*x;diffusers[i].push(x+.64f*y);return y;};
        float dl=wl,dr=wr;
        for(std::size_t i=0;i<4;++i) {dl=allpass(i,dl);dr=allpass(i+4,dr);}
        const float ol=current.direct*wl+current.diffuse*dl,orr=current.direct*wr+current.diffuse*dr;
        const float mid=.5f*(ol+orr),side=.5f*(ol-orr)*current.width;
        Stereo out {3.15f*current.widthNorm*(mid+side)*current.wetTrim,3.15f*current.widthNorm*(mid-side)*current.wetTrim};
        if(current.toneMix>0.f)
        {
            const auto colour=[&](std::size_t i,float x){outputLow[i]+=current.tonePole*(x-outputLow[i]);outputLow2[i]+=current.tonePole*(outputLow[i]-outputLow2[i]);return x+current.toneMix*(outputLow2[i]-x);};
            out.left=colour(0,out.left); out.right=colour(1,out.right);
        }
        else { outputLow.fill(0.f); outputLow2.fill(0.f); }
        return levelControl.process(left,right,out);
    }
private:
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    struct Coefficients
    {
        float excitation=1.f,size=1.f,pre=0.f,density=.75f,cosine=1.f,sine=0.f,damp=1.f,direct=1.f,diffuse=0.f,width=1.f,widthNorm=1.f,balance=.7f,pitchMix=0.f,speed=2.f;
        float earlyLevel=1.f,lateLevel=1.f,pitchLevel=1.f,pitchReturn=1.f,wetTrim=1.f,tonePole=1.f,toneMix=0.f;
        std::array<float,8> delay {},gain {},highGain {},excite {};
    } current,target;
    static constexpr std::array<float,8> times {{.0311f,.0413f,.0497f,.0613f,.0719f,.0833f,.0971f,.1139f}};
    static constexpr std::array<float,8> leftSigns {{1,1,-1,1,-1,-1,1,-1}},rightSigns {{1,-1,1,1,1,-1,-1,-1}};
    static constexpr std::array<float,4> pitchSpans {{.061f,.073f,.089f,.101f}};
    static constexpr std::array<float,8> diffuserTimes {{.0047f,.0097f,.0151f,.0233f,.0061f,.0113f,.0179f,.0269f}};
    static constexpr std::array<float,6> earlyTimes {{.0071f,.0137f,.0239f,.0391f,.0571f,.0793f}};
    static constexpr std::array<float,6> earlyWeights {{.35f,-.27f,.21f,.17f,-.13f,.09f}};
    std::array<DelayLine,2> pre,early;
    std::array<DelayLine,8> lines,diffusers;
    std::array<DelayLine,4> shimmerLines;
    std::array<PitchVoice,4> pitch;
    std::array<float,8> diffuserDelay {},low {};
    std::array<float,2> outputLow {},outputLow2 {};
    Settings previous {};
    ShimmerSpace previousSpace=ShimmerSpace::classic;
    float previousLo=100.f,previousHi=100.f,previousShift=12.f,previousAmount=45.f;
    float rate=44100.f,fast=.001f,slow=.0002f;
    bool configured=false,pitchAwake=false;
};
}
