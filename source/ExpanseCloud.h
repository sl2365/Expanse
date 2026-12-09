#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
enum class CloudSpace { classic, drift, mist, space };
inline constexpr int cloudSpaceCount = 4;
inline constexpr auto cloudSpaceParameterId = "cloudSpace";
inline constexpr std::array<const char*, cloudSpaceCount> cloudSpaceNames {{ "Classic", "Drift", "Mist", "Space" }};
struct CloudProfile
{
    float spacing, earlySpacing, motion, densityScale, diffusionBias, dampingScale, widthScale, earlyLevel, lateLevel, balanceBias, trim, toneHz, toneMix;
};
inline constexpr std::array<CloudProfile, cloudSpaceCount> cloudProfiles {{
    {1.f,1.f,1.f,1.f,0.f,1.f,1.f,1.f,1.f,0.f,1.f,1800.f,0.f},
    {.64f,.88f,1.85f,.48f,-.20f,1.9f,1.40f,1.55f,.82f,-.16f,.96f,10000.f,0.f},
    {1.20f,.82f,.52f,1.20f,.16f,.26f,.55f,.66f,1.12f,.10f,2.4f,1400.f,.75f},
    {1.75f,1.20f,1.18f,1.33f,.20f,1.35f,1.55f,.22f,1.22f,.23f,.68f,6500.f,0.f}
}};
// Two long cross-coupled recirculating diffusion loops, with a separate
// moving multi-tap pickup cloud. Modulated pickups are outside feedback:
// they create motion without modulating the loop gain or its pitch.
class Cloud
{
public:
    void prepare(double sampleRate, const Settings& settings, CloudSpace space = CloudSpace::classic, float loTime = 100.f, float hiTime = 100.f)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * 0.500f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * 0.41f) + 4);
        for (std::size_t i = 0; i < tank.size(); ++i)
            tank[i].prepare(static_cast<std::size_t>(rate * (loopTimes[i] * 2.5f * 1.75f + .006f)) + 4);
        for (std::size_t i = 0; i < ap.size(); ++i)
        {
            apDelay[i] = std::max(1.0f, std::round(rate * apTimes[i]));
            ap[i].prepare(static_cast<std::size_t>(apDelay[i] * 3.0f) + 4);
        }
        fast = 1.0f - std::exp(-1.0f / (0.020f * rate));
        slow = 1.0f - std::exp(-1.0f / (0.100f * rate));
        phaseStep = {{0.19f/rate, 0.37f/rate, 0.53f/rate}};
        bandPole = 1.f - std::exp(-6.283185307f * 700.f / rate);
        inputDiffusion.prepare(rate); levelControl.prepare(rate);
        configured = false; setSettings(settings, space, loTime, hiTime); reset();
    }
    void reset() noexcept
    {
        for (auto& d : pre) d.reset();
        for (auto& d : early) d.reset();
        for (auto& d : tank) d.reset();
        for (auto& d : ap) d.reset();
        inputDiffusion.reset(); levelControl.reset();
        low.fill(0.0f); bandLow.fill(0.0f); tone.fill(0.0f); phase = {{0.11f, 0.43f, 0.79f}}; current = target;
    }
    void setSettings(const Settings& values, CloudSpace space = CloudSpace::classic, float loTime = 100.f, float hiTime = 100.f) noexcept
    {
        const int nextSpace = std::clamp(static_cast<int>(space), 0, cloudSpaceCount - 1);
        const float loRatio = std::clamp(loTime * .01f, .5f, 2.f);
        const float hiRatio = std::clamp(hiTime * .01f, .5f, 2.f);
        const bool bandChanged = loRatio != previousLo || hiRatio != previousHi;
        const bool highChanged = hiRatio != previousHi;
        if (configured && values == previous && nextSpace == selectedSpace && !bandChanged) return;
        const bool first = !configured || nextSpace != selectedSpace;
        selectedSpace = nextSpace;
        const auto& profile = cloudProfiles[static_cast<std::size_t>(selectedSpace)];
        if (first) toneCoefficient = 1.f-std::exp(-6.283185307f*std::min(profile.toneHz, rate*.45f)/rate);
        const auto pct = [&](std::size_t i) { return std::clamp(values[i]*0.01f, 0.0f, 1.0f); };
        if (first || bandChanged || values[0] != previous[0] || values[1] != previous[1])
        {
            target.size = acousticSize(pct(1))*profile.spacing;
            const float rt = std::clamp(values[0], 0.1f, 30.0f);
            for (std::size_t i = 0; i < tank.size(); ++i)
            {
                const float period = loopTimes[i]*target.size + apTimes[3+i*5] + apTimes[4+i*5];
                // Separate feedback-band losses. Keep excitation tied to base TIME,
                // so band adjustments do not change the input level of the tank.
                const float loss = -6.907755279f * period;
                const float baseGain = std::exp(loss / rt);
                target.gain[i] = std::exp(loss / std::min(30.f, rt * loRatio));
                target.highGain[i] = std::exp(loss / std::min(30.f, rt * hiRatio));
                target.input[i] = 0.85f*std::sqrt(std::max(0.10f, 1.0f-baseGain*baseGain));
            }
        }
        target.pre = rate*std::clamp(values[2], 0.0f, 500.0f)*0.001f;
        // Alternating allpasses, with a nonzero baseline for a smooth cloud.
        target.diffusion = std::clamp(0.20f + 0.52f*pct(3) + profile.diffusionBias, 0.0f, 0.79f);
        if (first || values[4] != previous[4])
        {
            target.density = std::min(1.0f, (pct(4)+0.28f*pct(4)*(1.f-pct(4)))*profile.densityScale);
            const float extra = target.density;
            target.pickupGain = 0.76f/std::sqrt(2.0f+4.0f*extra*extra);
        }
        if (first || highChanged || values[5] != previous[5])
        {
            const float damping = pct(5);
            // The original absorption pole is part of the Cloud voicing. Scale
            // its bandwidth with HI TIME as well as the high-band loop gain;
            // otherwise repeated low-pass passes mask the high-band adjustment.
            const float cutoff = std::min(rate*0.45f, 16000.0f*std::pow(0.0625f,damping*damping)*profile.dampingScale * (hiRatio * hiRatio));
            target.damping = damping == 0.0f && profile.dampingScale == 1.0f && hiRatio >= 1.f ? 1.0f : 1.0f-std::exp(-6.283185307f*cutoff/rate);
        }
        target.width = std::clamp(values[6]*0.01f, 0.0f, 2.0f)*profile.widthScale;
        target.balance = std::clamp(pct(7) + profile.balanceBias*pct(7)*(1.f-pct(7))*4.f, 0.f, 1.f);
        previous = values; previousLo = loRatio; previousHi = hiRatio; configured = true;
    }
    Stereo process(float left, float right) noexcept
    {
        const auto& profile = cloudProfiles[static_cast<std::size_t>(selectedSpace)];
        const auto smooth = [](float& a, float b, float k) { a += (b-a)*k; };
        smooth(current.size,target.size,slow);
        current.pre += std::clamp((target.pre-current.pre)*slow,-0.45f,0.45f);
        smooth(current.diffusion,target.diffusion,fast); smooth(current.density,target.density,fast);
        smooth(current.pickupGain,target.pickupGain,fast); smooth(current.damping,target.damping,fast);
        smooth(current.width,target.width,fast); smooth(current.balance,target.balance,fast);
        const auto predelay = [&](DelayLine& d,float x) {
            const float y = current.pre < 1.0f ? x+current.pre*(d.read(1.0f)-x) : d.read(current.pre);
            d.push(x); return y;
        };
        const float pl = predelay(pre[0],left), pr = predelay(pre[1],right);
        const float sizeSamples = rate*current.size;
        float el=0.0f, er=0.0f;
        for (std::size_t i=0;i<earlyTimes.size();++i)
        {
            const float l=early[0].read(earlyTimes[i]*sizeSamples*profile.earlySpacing);
            const float r=early[1].read(earlyTimes[i]*sizeSamples*profile.earlySpacing*1.071f);
            const float w=earlyWeights[i]*(i<3 ? 1.0f : current.density);
            el+=w*(0.76f*l+0.24f*r); er+=w*(0.76f*r+0.24f*l);
        }
        early[0].push(pl); early[1].push(pr);
        const auto allpass = [&](std::size_t i,float x,float g) {
            const bool feedbackStage = i==3 || i==4 || i==8 || i==9;
            const float scale=feedbackStage?1.0f:(0.40f+0.60f*std::min(current.size,4.0f));
            const float d=ap[i].read(std::max(1.0f,apDelay[i]*scale)), y=d-g*x;
            ap[i].push(x+g*y); return y;
        };
        const float g=current.diffusion;
        const auto scattered=inputDiffusion.process(pl,pr,g,std::min(current.size,4.0f));
        const float xl=allpass(2,allpass(1,allpass(0,0.84f*scattered.left+0.16f*scattered.right,g),-g),0.87f*g);
        const float xr=allpass(7,allpass(6,allpass(5,0.84f*scattered.right+0.16f*scattered.left,-g),g),-0.87f*g);
        std::array<float,2> fb{}, cloud{};
        std::array<float,3> motion{};
        for(std::size_t i=0;i<phase.size();++i)
        {
            phase[i]+=phaseStep[i]; if(phase[i]>=1.0f) phase[i]-=1.0f;
            motion[i]=(1.0f-4.0f*std::abs(phase[i]-0.5f))*rate*0.0024f*profile.motion;
        }
        for(std::size_t ch=0;ch<2;++ch)
        {
            smooth(current.gain[ch],target.gain[ch],fast); smooth(current.highGain[ch],target.highGain[ch],fast); smooth(current.input[ch],target.input[ch],fast);
            const float period=loopTimes[ch]*sizeSamples;
            const float tail=tank[ch].read(period);
            low[ch]+=current.damping*(tail-low[ch]);
            bandLow[ch] += bandPole * (low[ch] - bandLow[ch]);
            // First-order feedback shelf after the absorption pole. Both endpoint
            // gains are below unity; equal gains are an exact neutral shelf.
            fb[ch] = current.highGain[ch] * low[ch] + (current.gain[ch] - current.highGain[ch]) * bandLow[ch];
            const auto& positions=ch==0 ? tapsL : tapsR;
            for(std::size_t i=0;i<positions.size();++i)
            {
                const float mod=motion[(i+ch)%3]*((i&1u)?-0.83f:1.0f);
                const float w=((i==1 || i==4)?-1.0f:1.0f)*(i<2?1.0f:current.density);
                cloud[ch]+=w*tank[ch].read(std::max(1.0f,period*positions[i]+std::clamp(mod,-0.10f*period,0.10f*period)));
            }
        }
        // Orthogonal rotation; each recirculation has loss and two allpasses.
        const float fl=0.6f*fb[0]+0.8f*fb[1], fr=0.6f*fb[1]-0.8f*fb[0];
        tank[0].push(std::clamp(levelControl.excitationGain()*current.input[0]*xl+allpass(4,allpass(3,fl,g),-0.91f*g),-32.0f,32.0f));
        tank[1].push(std::clamp(levelControl.excitationGain()*current.input[1]*xr+allpass(9,allpass(8,fr,-g),0.91f*g),-32.0f,32.0f));
        const float ll=allpass(10,current.pickupGain*(0.88f*cloud[0]+0.12f*cloud[1]),0.75f*g);
        const float lr=allpass(11,current.pickupGain*(0.88f*cloud[1]-0.12f*cloud[0]),-0.75f*g);
        const float earlyL=el*profile.earlyLevel, earlyR=er*profile.earlyLevel;
        const float l=earlyL+current.balance*(ll*profile.lateLevel-earlyL),r=earlyR+current.balance*(lr*profile.lateLevel-earlyR);
        const float mid=0.5f*(l+r),side=0.5f*(l-r)*current.width;
        const float widthNorm=current.width>1.f? 1.f/(0.5f+0.5f*current.width):1.f;
        Stereo result {3.60f*widthNorm*(mid+side)*profile.trim,3.60f*widthNorm*(mid-side)*profile.trim};
        if (profile.toneMix > 0.f)
        {
            tone[0] += toneCoefficient*(result.left-tone[0]);
            tone[1] += toneCoefficient*(result.right-tone[1]);
            result.left += profile.toneMix*(tone[0]-result.left);
            result.right += profile.toneMix*(tone[1]-result.right);
        }
        return levelControl.process(left,right,result);
    }
private:
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    struct Coefficients
    {
        float size=1,pre=0,diffusion=0.2f,density=0,pickupGain=0.48f,damping=1,width=1,balance=0.7f;
        std::array<float,2> gain{},highGain{},input{};
    } current,target;
    static constexpr std::array<float,2> loopTimes {{0.0973f,0.1319f}};
    static constexpr std::array<float,6> tapsL {{0.31f,0.73f,0.19f,0.48f,0.86f,0.59f}};
    static constexpr std::array<float,6> tapsR {{0.27f,0.67f,0.16f,0.42f,0.81f,0.54f}};
    static constexpr std::array<float,6> earlyTimes {{0.0071f,0.0157f,0.0283f,0.0439f,0.0571f,0.0697f}};
    static constexpr std::array<float,6> earlyWeights {{0.27f,-0.20f,0.16f,0.13f,-0.10f,0.08f}};
    static constexpr std::array<float,12> apTimes {{0.0067f,0.0119f,0.0193f,0.0179f,0.0293f,0.0083f,0.0143f,0.0231f,0.0211f,0.0337f,0.0037f,0.0053f}};
    std::array<DelayLine,2> pre,early,tank;
    std::array<DelayLine,12> ap;
    std::array<float,12> apDelay{};
    std::array<float,2> low{},bandLow{},tone{};
    float toneCoefficient=1.f, bandPole=1.f;
    std::array<float,3> phase{},phaseStep{};
    Settings previous{};
    float previousLo=1.f, previousHi=1.f;
    int selectedSpace=0;
    bool configured=false;
    float rate=44100.0f,fast=0.001f,slow=0.0002f;
};
}
