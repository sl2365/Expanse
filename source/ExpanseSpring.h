#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
enum class SpringSpace { dub, guitar, singleSpring, twinSpring };
inline constexpr int springSpaceCount = 4;
inline constexpr auto springSpaceParameterId = "springSpace";
inline constexpr std::array<const char*, springSpaceCount> springSpaceNames {{ "Dub", "Guitar", "Single Spring", "Twin Spring" }};
struct SpringProfile
{
    float scale, highRatio, bandwidth, dispersion, width, earlyLevel, lateLevel, trim;
    std::array<float,3> path, pickup;
};
// Independent dispersive tank configurations, not emulations of named hardware.
inline constexpr std::array<SpringProfile,springSpaceCount> springProfiles {{
    {1.55f,.68f,4600.f,.78f,1.20f,.35f,1.10f,1.266f, {1.12f,1.37f,1.55f}, {1.f,.65f,.48f}},
    {.52f,.42f,2800.f,.50f,.25f,1.25f,.86f,1.574f, {.88f,1.12f,1.04f}, {1.f,.40f,.13f}},
    {.87f,1.05f,8400.f,.70f,.12f,.85f,1.f,.987f, {1.f,1.08f,1.19f}, {1.f,.12f,.08f}},
    {1.f,1.f,7200.f,.59f,1.f,.75f,1.f,.843f, {1.f,1.f,1.13f}, {1.f,1.f,.65f}}
}};
// Three independent dispersive waveguides with continuous pickup weighting.
// Frequency-dependent feedback gain, independent excitation and output scattering.
class Spring
{
public:
    void prepare(double sampleRate, const Settings& initial, SpringSpace space = SpringSpace::twinSpring, float lowTime = 100.f, float highTime = 100.f, float tension = 50.f, float dispersionAmount = 50.f)
    {
        rate = static_cast<float>(std::max(8000.0,sampleRate));
        for(auto& d:pre) d.prepare(static_cast<std::size_t>(rate*.5f)+4);
        for(auto& d:early) d.prepare(static_cast<std::size_t>(rate*.18f)+4);
        for(std::size_t i=0;i<lines.size();++i)
        {
            lines[i].prepare(static_cast<std::size_t>(rate*travel[i]*21.f)+4);
            for(std::size_t j=0;j<stages;++j)
            {
                const auto k=i*stages+j;
                dispersionTime[k]=std::max(1.f,std::round(rate*dispersionSeconds[j]*(1.f+.13f*static_cast<float>(i))));
                dispersion[k].prepare(static_cast<std::size_t>(3.f*dispersionTime[k])+4);
            }
        }
        for(std::size_t i=0;i<outputAP.size();++i)
        {
            outputTime[i]=std::max(1.f,std::round(rate*outputSeconds[i]));
            outputAP[i].prepare(static_cast<std::size_t>(outputTime[i]*3.f)+4);
        }
        fast=1.f-std::exp(-1.f/(.020f*rate)); slow=1.f-std::exp(-1.f/(.100f*rate));
        dcCoeff=1.f-std::exp(-6.283185307f*90.f/rate);
        inputDiffusion.prepare(rate); levelControl.prepare(rate);
        configured=false; setSettings(initial,space,lowTime,highTime,tension,dispersionAmount); reset();
    }
    void reset() noexcept
    {
        for(auto& d:pre) d.reset();
        for(auto& d:early) d.reset();
        for(auto& d:lines) d.reset();
        for(auto& d:dispersion) d.reset();
        for(auto& d:outputAP) d.reset();
        inputDiffusion.reset(); levelControl.reset();
        low.fill(0.f); dc.fill(0.f); inputLow.fill(0.f); current=target;
    }
    void setSettings(const Settings& values, SpringSpace space = SpringSpace::twinSpring, float lowTime = 100.f, float highTime = 100.f, float tension = 50.f, float dispersionAmount = 50.f) noexcept
    {
        space=static_cast<SpringSpace>(std::clamp(static_cast<int>(space),0,springSpaceCount-1));
        lowTime=std::clamp(lowTime*.01f,.5f,2.f); highTime=std::clamp(highTime*.01f,.5f,2.f);
        tension=std::clamp(tension,0.f,100.f); dispersionAmount=std::clamp(dispersionAmount,0.f,100.f);
        if(configured && values==previous && space==previousSpace && lowTime==previousLow && highTime==previousHigh && tension==previousTension && dispersionAmount==previousDispersion) return;
        const float travelScale=1.f+.0044f*(50.f-tension);
        // Vary both the allpass coefficient and the spacing of its poles.
        // The upper half lengthens the chirp rather than only approaching unity.
        const float dispersionScale=dispersionAmount<=50.f?1.f+.01f*(dispersionAmount-50.f):1.f+.04f*(dispersionAmount-50.f);
        const auto& p=springProfiles[static_cast<std::size_t>(space)];
        const auto percent=[&](std::size_t i){return std::clamp(values[i]*.01f,0.f,1.f);};
        const float damp=percent(5), density=std::pow(percent(4),.8f), diff=percent(3);
        target.size=acousticSize(percent(1))*p.scale;
        const float rt=std::clamp(values[0],.1f,30.f);
        const float rtLow=std::clamp(rt*lowTime,.05f,30.f), rtHigh=std::clamp(rt*highTime*p.highRatio*(1.f-.83f*damp*damp),.05f,30.f);
        target.density=density;
        float norm=0.f;
        for(std::size_t i=0;i<lines.size();++i)
        {
            target.delay[i]=std::max(1.f,std::round(rate*travel[i]*target.size*p.path[i]*(1.f+1.75f*(1.f-density)*(1.f-density))*travelScale));
            float loop=target.delay[i]/rate;
            for(std::size_t j=0;j<stages;++j) loop+=std::max(1.f,dispersionTime[i*stages+j]*dispersionScale)/rate;
            target.gain[i]=std::exp(-6.907755279f*loop/rtLow);
            target.highGain[i]=std::exp(-6.907755279f*loop/rtHigh);
            target.pickup[i]=p.pickup[i]*(i==0?1.f:(i==1?.22f+.78f*density:density*density));
            norm+=target.pickup[i]*target.pickup[i];
        }
        target.excitation=acousticExcitation(target.gain,target.highGain,.025f,.015f);
        target.scatter=diff;
        target.norm=.55f/std::sqrt(std::max(.01f,norm));
        target.pre=rate*std::clamp(values[2],0.f,500.f)*.001f;
        target.dispersion=dispersionAmount<=50.f?p.dispersion*(dispersionAmount*.02f):p.dispersion+(.94f-p.dispersion)*((dispersionAmount-50.f)*.02f);
        target.dispersionScale=dispersionScale;
        target.direct=std::cos(1.570796327f*diff); target.diffuse=std::sin(1.570796327f*diff);
        target.damping=1.f-std::exp(-6.283185307f*std::min(rate*.4f,6200.f-5000.f*damp*damp)/rate);
        target.inputCoeff=1.f-std::exp(-6.283185307f*std::min(rate*.42f,p.bandwidth*(1.f-.5f*damp*damp))/rate);
        const float width=std::clamp(values[6]*.01f,0.f,2.f);
        target.width=(width<=1.f?width:1.f+1.4f*(width-1.f))*p.width;
        target.widthNorm=target.width>1.f?std::sqrt(2.f/(1.f+target.width*target.width)):1.f;
        target.balance=percent(7); target.earlyLevel=p.earlyLevel; target.lateLevel=p.lateLevel; target.trim=p.trim;
        previous=values; previousSpace=space; previousLow=lowTime; previousHigh=highTime; previousTension=tension; previousDispersion=dispersionAmount; configured=true;
    }
    Stereo process(float left,float right) noexcept
    {
        const auto smooth=[](float& a,float b,float k){a+=(b-a)*k;};
        smooth(current.size,target.size,slow);
        smooth(current.excitation,target.excitation,fast); smooth(current.scatter,target.scatter,fast);
        current.pre+=std::clamp((target.pre-current.pre)*slow,-.45f,.45f);
        smooth(current.dispersion,target.dispersion,fast); smooth(current.dispersionScale,target.dispersionScale,slow); smooth(current.density,target.density,fast);
        smooth(current.damping,target.damping,fast); smooth(current.width,target.width,fast);
        smooth(current.widthNorm,target.widthNorm,fast); smooth(current.balance,target.balance,fast);
        smooth(current.direct,target.direct,fast); smooth(current.diffuse,target.diffuse,fast);
        smooth(current.norm,target.norm,fast); smooth(current.inputCoeff,target.inputCoeff,fast);
        smooth(current.earlyLevel,target.earlyLevel,fast); smooth(current.lateLevel,target.lateLevel,fast); smooth(current.trim,target.trim,fast);
        const auto predelay=[&](DelayLine& d,float x){const float y=current.pre<1.f?x+current.pre*(d.read(1.f)-x):d.read(current.pre);d.push(x);return y;};
        const float pl=predelay(pre[0],left),pr=predelay(pre[1],right);
        inputLow[0]+=current.inputCoeff*(pl-inputLow[0]); inputLow[1]+=current.inputCoeff*(pr-inputLow[1]);
        for(std::size_t i=0;i<2;++i) dc[i]+=dcCoeff*(inputLow[i]-dc[i]);
        const float xl=inputLow[0]-dc[0],xr=inputLow[1]-dc[1];
        const float timeScale=current.size*rate;
        float el=0.f,er=0.f;
        for(std::size_t i=0;i<earlyTimes.size();++i)
        {
            const float a=early[0].read(timeScale*earlyTimes[i]),b=early[1].read(timeScale*earlyTimes[i]*1.07f);
            const float w=earlyWeights[i]*(i<2?1.f:current.density);
            el+=w*(.82f*a+.18f*b); er+=w*(.82f*b+.18f*a);
        }
        early[0].push(xl); early[1].push(xr);
        const auto scattered=inputDiffusion.process(xl,xr,.60f*current.scatter,std::min(current.size,4.f));
        const float slIn=scattered.left,srIn=scattered.right;
        const std::array<float,3> excitation {{.85f*slIn+.15f*srIn,.15f*slIn+.85f*srIn,.5f*(slIn+srIn)}};
        std::array<float,3> wave{};
        for(std::size_t i=0;i<lines.size();++i)
        {
            smooth(current.gain[i],target.gain[i],fast); smooth(current.highGain[i],target.highGain[i],fast); smooth(current.pickup[i],target.pickup[i],fast);
            const float delta=target.delay[i]-current.delay[i];
            if(std::abs(delta)<.002f) current.delay[i]=target.delay[i]; else current.delay[i]+=std::clamp(delta*slow,-.45f,.45f);
            const float returned=lines[i].read(current.delay[i]);
            low[i]+=current.damping*(returned-low[i]);
            float x=.29f*current.excitation*levelControl.excitationGain()*excitation[i]+current.highGain[i]*returned+(current.gain[i]-current.highGain[i])*low[i];
            for(std::size_t j=0;j<stages;++j)
            {
                const auto k=i*stages+j; const float delayed=dispersion[k].read(std::max(1.f,dispersionTime[k]*current.dispersionScale));
                const float y=delayed-current.dispersion*x; dispersion[k].push(x+current.dispersion*y); x=y;
            }
            lines[i].push(std::clamp(x,-32.f,32.f)); wave[i]=returned*current.pickup[i];
        }
        const float ll=current.norm*(wave[0]+.22f*wave[1]+.55f*wave[2]);
        const float lr=current.norm*(.22f*wave[0]+wave[1]-.55f*wave[2]);
        const float dl=(1.f-current.balance)*el*current.earlyLevel+current.balance*ll*current.lateLevel;
        const float dr=(1.f-current.balance)*er*current.earlyLevel+current.balance*lr*current.lateLevel;
        const auto ap=[&](std::size_t i,float x,float g){const float d=outputAP[i].read(std::max(1.f,outputTime[i]*(.40f+.60f*std::min(current.size,4.f))));const float y=d-g*x;outputAP[i].push(x+g*y);return y;};
        const float sl=ap(1,ap(0,dl,.69f),-.62f),sr=ap(3,ap(2,dr,.69f),-.62f);
        const float l=current.direct*dl+current.diffuse*sl,r=current.direct*dr+current.diffuse*sr;
        const float mid=.5f*(l+r),side=.5f*(l-r)*current.width;
        return levelControl.process(left,right,{3.15f*current.trim*current.widthNorm*(mid+side),3.15f*current.trim*current.widthNorm*(mid-side)});
    }
private:
    static constexpr std::size_t stages=8;
    static constexpr std::array<float,3> travel {{.0273f,.0359f,.0431f}};
    static constexpr std::array<float,stages> dispersionSeconds {{.00009f,.00015f,.00021f,.00029f,.00037f,.00047f,.00061f,.00079f}};
    static constexpr std::array<float,4> earlyTimes {{.0053f,.0107f,.0169f,.0241f}},earlyWeights {{.29f,-.19f,.13f,-.08f}},outputSeconds {{.0047f,.0113f,.0053f,.0127f}};
    struct Coefficients
    {
        float excitation=1,scatter=0,size=1,pre=0,dispersion=.5f,dispersionScale=1.f,density=.75f,damping=1,width=1,widthNorm=1,balance=.7f,direct=1,diffuse=0,norm=1,inputCoeff=1,earlyLevel=1,lateLevel=1,trim=1;
        std::array<float,3> gain{},highGain{},delay{},pickup{};
    } current,target;
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    std::array<DelayLine,2> pre,early;
    std::array<DelayLine,3> lines;
    std::array<DelayLine,3*stages> dispersion;
    std::array<DelayLine,4> outputAP;
    std::array<float,3*stages> dispersionTime{};
    std::array<float,4> outputTime{};
    std::array<float,3> low{};
    std::array<float,2> dc{},inputLow{};
    Settings previous{}; SpringSpace previousSpace=SpringSpace::twinSpring;
    float previousLow=1,previousHigh=1,previousTension=50,previousDispersion=50;
    bool configured=false;
    float rate=44100.f,fast=.001f,slow=.0002f,dcCoeff=.01f;
};
}
