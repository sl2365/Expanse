#pragma once
#include "ExpanseRoom.h"

namespace expansefx::reverb
{
// User-designed eight-path feedback network. GEOM controls the relative
// lengths (not the overall size); COUPLE rotates energy between paths.
// The rotation network is orthogonal and the interpolated coefficients
// contractive. Feedback loss is independently calibrated per delay and band.
class Designer
{
public:
    void prepare(double sampleRate, const Settings& values, float lowTime, float highTime, float geometry, float coupling, float reflectionShape, float reflectionWidth, float colour, float dispersion)
    {
        rate = static_cast<float>(std::max(8000.0, sampleRate));
        for (auto& d : pre) d.prepare(static_cast<std::size_t>(rate * .5f) + 4);
        for (auto& d : early) d.prepare(static_cast<std::size_t>(rate * .48f) + 4);
        for (auto& d : tank) d.prepare(static_cast<std::size_t>(rate * .48f) + 4);
        for (std::size_t i = 0; i < diffusion.size(); ++i)
        {
            diffuserDelay[i] = std::max(1.0f, std::round(rate * diffusionTimes[i]));
            diffusion[i].prepare(static_cast<std::size_t>(diffuserDelay[i] * 4.0f) + 4);
        }
        for (std::size_t i = 0; i < feedbackDiffusion.size(); ++i)
        {
            feedbackDelay[i] = std::max(1.0f, std::round(rate * feedbackTimes[i]));
            feedbackDiffusion[i].prepare(static_cast<std::size_t>(feedbackDelay[i]) + 4);
        }
        inputDiffusion.prepare(rate); levelControl.prepare(rate);
        // Fixed second-order allpass: its complementary sum/difference
        // with the input form unity-bounded notch and bandpass filters.
        const float omega = 6.283185307f * 1350.0f / rate;
        const float alpha = std::sin(omega) / 1.2f;
        colourA1 = -2.0f * std::cos(omega) / (1.0f + alpha);
        colourA2 = (1.0f - alpha) / (1.0f + alpha);
        fast = 1.0f - std::exp(-1.0f / (.025f * rate));
        slow = 1.0f - std::exp(-1.0f / (.10f * rate));
        configured = false;
        setSettings(values, lowTime, highTime, geometry, coupling, reflectionShape, reflectionWidth, colour, dispersion);
        reset();
    }
    void reset() noexcept
    {
        for (auto& d : pre) d.reset();
        for (auto& d : early) d.reset();
        for (auto& d : tank) d.reset();
        for (auto& d : diffusion) d.reset();
        for (auto& d : feedbackDiffusion) d.reset();
        colourZ1.fill(0.0f); colourZ2.fill(0.0f);
        colourActive = dispersionActive = false;
        inputDiffusion.reset(); levelControl.reset();
        low.fill(0.0f); current = target;
    }
    void setSettings(const Settings& values, float lowTime, float highTime, float geometry, float coupling, float reflectionShape, float reflectionWidth, float colour, float dispersion) noexcept
    {
        if (configured && previous == values && prevLow == lowTime && prevHigh == highTime && prevGeom == geometry && prevCouple == coupling && prevShape == reflectionShape && prevWidth == reflectionWidth && prevColour == colour && prevDisp == dispersion) return;
        previous = values; prevLow = lowTime; prevHigh = highTime; prevGeom = geometry; prevCouple = coupling; prevShape = reflectionShape; prevWidth = reflectionWidth; prevColour = colour; prevDisp = dispersion; configured = true;
        const auto pct = [](float x) { return std::clamp(x * .01f, 0.0f, 1.0f); };
        const float g = pct(geometry), c = pct(coupling), density = pct(values[4]), damp = pct(values[5]);
        const float size = 1.175f * acousticSize(pct(values[1]));
        target.size = size;
        const float spacing = 1.0f + 1.4f * (1.0f-density) * (1.0f-density);
        const float rt = std::clamp(values[0], .1f, 30.0f);
        const float lo = std::clamp(rt * std::clamp(lowTime * .01f, .5f, 2.0f), .05f, 30.0f);
        const float hi = std::clamp(rt * std::clamp(highTime * .01f, .5f, 2.0f) * (1.0f-.68f*damp), .03f, 30.0f);
        target.earlyWidth = 2.0f * pct(reflectionWidth);
        target.earlyGain = target.earlyWidth > 1.0f ? std::sqrt(2.0f/(1.0f+target.earlyWidth*target.earlyWidth)) : 1.0f;
        target.colour = std::clamp((colour-50.0f)*.02f,-1.0f,1.0f)*.90f;
        target.dispersion = pct(dispersion);
        target.pre = rate * std::clamp(values[2], 0.0f, 500.0f) * .001f;
        target.pole = 1.0f - std::exp(-6.283185307f * (6400.0f-4400.0f*damp) / rate);
        target.balance = pct(values[7]);
        target.width = std::clamp(values[6]*.01f, 0.0f, 2.0f);
        target.widthGain = target.width > 1.0f ? std::sqrt(2.0f/(1.0f+target.width*target.width)) : 1.0f;
        const float amount = pct(values[3]);
        // Coupling sweeps from individual combs through a dense, mixed field.
        // Anchor the previous voicing at 65%. Below it, progressively
        // isolate the paths; above it, approach complete mixing sooner.
        const float isolated = std::clamp((65.0f-coupling)/65.0f, 0.0f, 1.0f);
        const float connected = std::clamp((coupling-65.0f)/35.0f, 0.0f, 1.0f);
        float mix = c;
        if (isolated > 0.0f) mix = c * (1.0f-isolated) * (1.0f-isolated);
        else if (connected > 0.0f) mix = c + (1.0f-c)*connected;
        // Preserve DIFF endpoints; coupling also shapes how much of the
        // intermediate scattering is heard, reinforcing the comb-to-cloud
        // contrast without adding another feedback stage.
        float scattering = amount;
        if (isolated > 0.0f) scattering -= 2.6f*isolated*amount*(1.0f-amount)*amount;
        else if (connected > 0.0f) scattering += .95f*connected*amount*(1.0f-amount);
        target.scatter = .55f * scattering;
        target.direct = 1.0f-scattering; target.diffuse = scattering;
        target.ap = .35f + .30f*scattering;
        const float angle = .785398163f * mix;
        const float clustered = std::clamp((50.0f-geometry)/50.0f, 0.0f, 1.0f);
        const float spread = std::clamp((geometry-50.0f)/50.0f, 0.0f, 1.0f);
        target.cosine = std::cos(angle); target.sine = std::sin(angle);
        float norm = 0.0f;
        for (std::size_t i = 0; i < tank.size(); ++i)
        {
            // Low GEOM clusters delays around a common length, high GEOM
            // creates widely different path ratios and asymmetrical reflections.
            float ratio = compactRatios[i] + g * (wideRatios[i] - compactRatios[i]);
            if (clustered > 0.0f) ratio += clustered * (tightRatios[i]-compactRatios[i]);
            else if (spread > 0.0f) ratio += spread * (extremeRatios[i]-wideRatios[i]);
            const float seconds = .032f * size * spacing * ratio;
            target.delay[i] = std::max(1.0, std::round(static_cast<double>(seconds * rate)));
            // Nominal extra travel through the dispersive allpass. Preserve
            // the original feedback loss arithmetic exactly when bypassed.
            float loss = -6.907755279f * static_cast<float>(target.delay[i]) / rate;
            if (target.dispersion > 0.0f)
                loss -= 6.907755279f * feedbackDelay[i] * target.dispersion / rate;
            target.gain[i] = std::exp(loss / lo); target.highGain[i] = std::exp(loss / hi);
            target.input[i] = i < 2 ? 1.0f : density*(.55f+.45f*density);
            // With isolated paths, concentrate excitation into the stereo
            // pair instead of exciting eight parallel combs at once. At high
            // coupling, distribute excitation throughout the connected tank.
            if (i >= 2)
            {
                if (isolated > 0.0f) target.input[i] *= 1.0f-.985f*isolated;
                else if (connected > 0.0f) target.input[i] += connected * density * (1.0f-target.input[i]);
            }
            norm += target.input[i]*target.input[i];
            float tap = .004f + .0055f * static_cast<float>(i) + g * irregularTaps[i];
            if (clustered > 0.0f) tap += clustered * (tightTaps[i]-(.004f+.0055f*static_cast<float>(i)));
            else if (spread > 0.0f) tap += spread * (extremeTaps[i]-(.004f+.0055f*static_cast<float>(i)+irregularTaps[i]));
            target.tap[i] = rate * size * tap;
            target.tapGain[i] = tapWeights[i] * (i < 2 ? 1.0f : density);
        }
        // Shape the actual arrival-time envelope independently of GEOM.
        // Preserve total squared tap weights (not subjective loudness).
        const float shape = std::clamp((reflectionShape-50.0f)*.02f,-1.0f,1.0f);
        if (shape != 0.0f)
        {
            const auto limits = std::minmax_element(target.tap.begin(), target.tap.end());
            const float span = std::max(1.0f, *limits.second-*limits.first);
            float before = 0.0f, after = 0.0f;
            for (std::size_t i=0; i<target.tap.size(); ++i)
            {
                const float position = (target.tap[i]-*limits.first)/span;
                const float w = target.tapGain[i];
                before += w*w;
                target.tapGain[i] *= std::exp(4.5f*shape*(position-.5f));
                after += target.tapGain[i]*target.tapGain[i];
            }
            const float trim = std::sqrt(before/std::max(1.0e-12f, after));
            for (auto& w : target.tapGain) w *= trim;
        }
        float scale = .43f / std::sqrt(norm);
        // Concentrated excitation and extreme geometry can produce large
        // coherent peaks with very long feedback times. Trim only the new
        // extremes, progressively above the normal 2-second decay; retain
        // the existing default voicing and do not shorten the tail.
        const float longTime = std::clamp((rt-2.0f)/28.0f, 0.0f, 1.0f);
        if (longTime > 0.0f && (isolated > 0.0f || clustered > 0.0f || spread > 0.0f))
            scale *= (1.0f-.50f*isolated*longTime) * (1.0f-.35f*(clustered+spread)*longTime);
        scale *= acousticExcitation(target.gain, target.highGain, .018f, .010f);
        for (auto& v : target.input) v *= scale;
    }
    Stereo process(float l, float r) noexcept
    {
        const auto sm = [&](float& a, float b) { a += (b-a)*fast; };
        const auto move = [&](double& a, double b) { const double d = b-a; if (std::abs(d)<.002) a=b; else a+=std::clamp(d*slow,-.35,.35); };
        const auto moveFloat = [&](float& a, float b) { const float d=b-a; if (std::abs(d)<.002f) a=b; else a+=std::clamp(d*slow,-.35f,.35f); };
        moveFloat(current.pre,target.pre);
        sm(current.size,target.size); sm(current.scatter,target.scatter);
        sm(current.pole,target.pole); sm(current.balance,target.balance); sm(current.width,target.width); sm(current.widthGain,target.widthGain);
        sm(current.direct,target.direct); sm(current.diffuse,target.diffuse); sm(current.ap,target.ap);
        sm(current.cosine,target.cosine); sm(current.sine,target.sine);
        const auto smoothOptional = [&](float& a, float b) { sm(a,b); if (std::abs(a-b)<1.0e-6f) a=b; };
        smoothOptional(current.earlyWidth,target.earlyWidth); smoothOptional(current.earlyGain,target.earlyGain);
        smoothOptional(current.colour,target.colour); smoothOptional(current.dispersion,target.dispersion);
        const bool useColour = current.colour != 0.0f || target.colour != 0.0f;
        const bool useDispersion = current.dispersion != 0.0f || target.dispersion != 0.0f;
        if (colourActive && !useColour) { colourZ1.fill(0.0f); colourZ2.fill(0.0f); }
        if (dispersionActive && !useDispersion) for (auto& d : feedbackDiffusion) d.reset();
        colourActive = useColour; dispersionActive = useDispersion;
        const auto pd = [&](DelayLine& d, float x) { const float y=current.pre<1.0f? x+current.pre*(d.read(1.0f)-x):d.read(current.pre); d.push(x); return y; };
        const float pl=pd(pre[0],l), pr=pd(pre[1],r);
        float el=0.0f, er=0.0f, ll=0.0f, lr=0.0f;
        std::array<float,8> v {};
        for (std::size_t i=0;i<tank.size();++i)
        {
            moveFloat(current.tap[i],target.tap[i]); sm(current.tapGain[i],target.tapGain[i]);
            const float a=early[0].read(current.tap[i]), b=early[1].read(current.tap[i]*((i&1u)?.83f:1.17f));
            el+=current.tapGain[i]*(.85f*a+.15f*b); er+=current.tapGain[i]*(.85f*b+.15f*a);
            move(current.delay[i],target.delay[i]); sm(current.gain[i],target.gain[i]); sm(current.highGain[i],target.highGain[i]); sm(current.input[i],target.input[i]);
            const float y=tank[i].read(static_cast<float>(current.delay[i]));
            ll+=y*leftSigns[i]; lr+=y*rightSigns[i];
            low[i]+=current.pole*(y-low[i]);
            v[i]=current.highGain[i]*y+(current.gain[i]-current.highGain[i])*low[i];
            if (useColour)
            {
                const float x = v[i];
                const float allpassColour = colourA2*x+colourZ1[i];
                colourZ1[i] = colourA1*(x-allpassColour)+colourZ2[i];
                colourZ2[i] = x-colourA2*allpassColour;
                const float filtered = .5f*(x+(current.colour < 0.0f ? allpassColour : -allpassColour));
                v[i] = x+std::abs(current.colour)*(filtered-x);
            }
            if (useDispersion)
            {
                // Fixed coefficient allpass, with contractive dry/wet blend.
                // Different short delays create frequency-dependent travel.
                constexpr float coefficient = .78f;
                const float x = v[i];
                const float dispersed = feedbackDiffusion[i].read(feedbackDelay[i])-coefficient*x;
                feedbackDiffusion[i].push(x+coefficient*dispersed);
                v[i] = x+current.dispersion*(dispersed-x);
            }
        }
        early[0].push(pl); early[1].push(pr);
        for (std::size_t stride=1;stride<8;stride*=2)
            for (std::size_t base=0;base<8;base+=2*stride)
                for (std::size_t j=0;j<stride;++j)
                {
                    const auto a=base+j,b=a+stride; const float x=v[a],y=v[b];
                    v[a]=current.cosine*x+current.sine*y; v[b]=current.cosine*y-current.sine*x;
                }
        const auto scattered = inputDiffusion.process(pl,pr,current.scatter,current.size);
        const float drive = levelControl.excitationGain();
        for (std::size_t i=0;i<tank.size();++i)
            tank[i].push(std::clamp(v[i]+drive*current.input[i]*(scattered.left*leftSigns[i]+scattered.right*rightSigns[i]),-16.0f,16.0f));
        if (current.earlyWidth != 1.0f || current.earlyGain != 1.0f)
        {
            const float mid = .5f*(el+er), side = .5f*(el-er)*current.earlyWidth;
            el = current.earlyGain*(mid+side); er = current.earlyGain*(mid-side);
        }
        const float dl=el+current.balance*(.35355339f*ll-el), dr=er+current.balance*(.35355339f*lr-er);
        const auto ap = [&](std::size_t i,float x) { const float y=diffusion[i].read(std::max(1.0f,diffuserDelay[i]*(.4f+.6f*current.size)))-current.ap*x; diffusion[i].push(x+current.ap*y); return y; };
        const float wl=current.direct*dl+current.diffuse*ap(2,ap(1,ap(0,dl)));
        const float wr=current.direct*dr+current.diffuse*ap(5,ap(4,ap(3,dr)));
        const float mid=.5f*(wl+wr), side=.5f*(wl-wr)*current.width;
        return levelControl.process(l,r,{4.1f*current.widthGain*(mid+side),4.1f*current.widthGain*(mid-side)});
    }
private:
    struct Coefficients
    {
        float size=1.175f,scatter=0,pre=0,pole=1,balance=.7f,width=1,widthGain=1,direct=1,diffuse=0,ap=.5f,cosine=1,sine=0;
        float earlyWidth=1,earlyGain=1,colour=0,dispersion=0;
        std::array<double,8> delay {};
        std::array<float,8> gain {},highGain {},input {},tap {},tapGain {};
    } current,target;
    static constexpr std::array<float,8> compactRatios {{.94f,1.03f,.97f,1.07f,.91f,1.01f,1.10f,.99f}};
    static constexpr std::array<float,8> wideRatios {{.38f,.61f,.79f,.93f,1.17f,1.39f,1.64f,1.89f}};
    // Maximum path .032 * 2.9375 * 2.4 * 2.06 < .48 seconds.
    // Early taps including stereo spread also fit.
    static constexpr std::array<float,8> tightRatios {{.998f,1.002f,.996f,1.004f,.994f,1.006f,1.008f,.992f}};
    static constexpr std::array<float,8> extremeRatios {{.12f,.25f,.46f,.72f,1.15f,1.53f,1.87f,2.06f}};
    static constexpr std::array<float,8> tightTaps {{.015f,.016f,.014f,.017f,.013f,.018f,.012f,.019f}};
    static constexpr std::array<float,8> extremeTaps {{.002f,.007f,.018f,.031f,.052f,.073f,.096f,.125f}};
    static constexpr std::array<float,8> irregularTaps {{.001f,.003f,.010f,.007f,.023f,.014f,.031f,.043f}};
    static constexpr std::array<float,8> tapWeights {{.38f,.29f,-.24f,.19f,-.15f,.12f,-.10f,.08f}};
    static constexpr std::array<float,8> leftSigns {{1,1,-1,1,-1,-1,1,-1}},rightSigns {{1,-1,1,1,1,-1,-1,-1}};
    static constexpr std::array<float,6> diffusionTimes {{.0037f,.0091f,.0187f,.0049f,.0127f,.0211f}};
    static constexpr std::array<float,8> feedbackTimes {{.0021f,.0037f,.0053f,.0067f,.0043f,.0079f,.0091f,.0029f}};
    std::array<DelayLine,8> feedbackDiffusion;
    std::array<float,8> feedbackDelay {}, colourZ1 {}, colourZ2 {};
    float colourA1=0,colourA2=0;
    bool colourActive=false,dispersionActive=false;
    std::array<DelayLine,2> pre,early;
    std::array<DelayLine,8> tank;
    std::array<DelayLine,6> diffusion;
    std::array<float,6> diffuserDelay {};
    std::array<float,8> low {};
    LateInputDiffusion inputDiffusion;
    AcousticLevelControl levelControl;
    Settings previous {};
    float rate=44100,fast=.001f,slow=.0002f,prevLow=0,prevHigh=0,prevGeom=0,prevCouple=0,prevShape=50,prevWidth=50,prevColour=50,prevDisp=0;
    bool configured=false;
};
}
