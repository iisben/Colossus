#include "MotionModule.h"

namespace colossus
{
using namespace dsp;

namespace
{
constexpr float kMaxDopplerS = 0.005f;
} // namespace

void MotionModule::prepare (double sampleRate)
{
    fs = sampleRate;
    enable.prepare (fs, 20.0f);
    dopL.prepare ((int) std::ceil (2.0 * kMaxDopplerS * fs) + 8);
    dopR.prepare ((int) std::ceil (2.0 * kMaxDopplerS * fs) + 8);
    gCur = gTarget = std::tan (kPi * 8000.0f / (float) fs);
    reset();
}

void MotionModule::reset()
{
    enable.snap();
    wasIdle = ! enable.active();
    for (auto& f : svf)
        f.reset();
    dopL.reset();
    dopR.reset();
    rearLp[0] = rearLp[1] = 0.0f;
    brPhase = panPhase = 0.0;
    for (auto* r : { &wDry, &wLp, &wBp, &wHp, &brAmt, &panDepth, &rotAmt, &dopDepth, &mix })
        r->reset (r->target);
    gCur = gTarget;
    gStep = 0.0f;
}

void MotionModule::updateControl (const ParamEngine& pe, bool engaged)
{
    enable.setTarget (engaged);

    // Filter: tap weights per type, cutoff interpolated across the tick.
    const int type = pe.choice (P::moFiltType);
    wDry.set (type == 0 ? 1.0f : 0.0f, (int) (0.02 * fs));
    wLp.set (type == 1 ? 1.0f : 0.0f, (int) (0.02 * fs));
    wBp.set (type == 2 ? 1.0f : 0.0f, (int) (0.02 * fs));
    wHp.set (type == 3 ? 1.0f : 0.0f, (int) (0.02 * fs));
    const float fc = std::min (pe.get (P::moFiltCut), 0.45f * (float) fs);
    gCur = gTarget;   // where the last tick's ramp ended
    gTarget = std::tan (kPi * fc / (float) fs);
    gStep = (gTarget - gCur) / (float) kTick;
    const float res = pe.get (P::moFiltRes) * 0.01f;
    kRes = 1.0f / (0.5f + 9.5f * res * res);

    brInc = (double) pe.get (P::moBreatheRate) / fs;
    brAmt.set (pe.get (P::moBreathe) * 0.01f, kTick);

    const float rate = pe.get (P::moPanRate);
    panInc = (double) rate / fs;
    const bool rotary = pe.choice (P::moPanMode) == 1;
    const float depth = pe.get (P::moPanDepth) * 0.01f;
    panDepth.set (depth, kTick);
    // Rotary on / off glides (30 ms): the rear colour is 3 dB and a low-pass,
    // and switching it in at a "behind" position used to step.
    const float rotT = rotary ? depth : 0.0f;
    if (rotT != rotAmt.target)
        rotAmt.set (rotT, (int) (0.03 * fs));
    const float w = kTwoPi * rate;
    dopDepth.set (pe.get (P::moDoppler) * 0.01f * std::min (kMaxDopplerS, 0.017f / w) * (float) fs, kTick);

    mix.set (pe.get (P::moMix) * 0.01f, kTick);

    // Rotary front/back colour, once per tick (pan position at tick start).
    const float back = rotAmt.cur * 0.5f * (1.0f - std::cos (kTwoPi * (float) panPhase));
    rearA = std::min (1.0f, 4.0f * back) * std::exp (-kTwoPi * 20000.0f * std::pow (0.15f, back) / (float) fs);
    rearG = 1.0f - 0.3f * back;
}

void MotionModule::process (float* L, float* R, int n) noexcept
{
    if (enable.idle())
    {
        wasIdle = true;
        return;
    }
    if (wasIdle)
    {
        const auto e = enable;
        reset();
        enable = e;
        wasIdle = false;
    }

    for (int i = 0; i < n; ++i)
    {
        const float xl = L[i], xr = R[i];

        // Filter (all taps from one SVF tick per channel).
        gCur += gStep;
        const float wd = wDry.next(), wl = wLp.next(), wb = wBp.next(), wh = wHp.next();
        float y[2] = { xl, xr };
        if (wd < 1.0f)
            for (int c = 0; c < 2; ++c)
            {
                auto& f = svf[c];
                f.g = gCur;
                f.k = kRes;
                f.a1 = 1.0f / (1.0f + gCur * (gCur + kRes));
                f.a2 = gCur * f.a1;
                f.a3 = gCur * f.a2;
                f.tick (y[c]);
                y[c] = wd * y[c] + wl * f.lp + wb * kRes * f.bp + wh * f.hp;
            }

        // Breathing side gain.
        const float ba = brAmt.next();
        brPhase += brInc;
        if (brPhase >= 1.0)
            brPhase -= 1.0;
        if (ba > 0.0f)
        {
            const float m = 0.5f * (y[0] + y[1]), s = 0.5f * (y[0] - y[1]);
            const float sg = 1.0f + 0.6f * ba * std::sin (kTwoPi * (float) brPhase);
            y[0] = m + sg * s;
            y[1] = m - sg * s;
        }

        // Pan / rotary / Doppler.
        panPhase += panInc;
        if (panPhase >= 1.0)
            panPhase -= 1.0;
        const float th = kTwoPi * (float) panPhase;
        const float pd = panDepth.next(), ra = rotAmt.next(), dd = dopDepth.next();
        dopL.push (y[0]);
        dopR.push (y[1]);
        if (dd > 0.0f)
        {
            const float d = dd * (1.0f - std::cos (th));
            y[0] = d < 1.0f ? y[0] + d * (dopL.read (1) - y[0]) : dopL.readHermite (d);
            y[1] = d < 1.0f ? y[1] + d * (dopR.read (1) - y[1]) : dopR.readHermite (d);
        }
        if (pd > 0.0f)
        {
            const float p = pd * std::sin (th);
            y[0] *= std::sqrt (1.0f - p);
            y[1] *= std::sqrt (1.0f + p);
        }
        if (ra > 0.0f)
        {
            // Behind the listener: darker (3 kHz at full) and 3 dB quieter.
            for (int c = 0; c < 2; ++c)
            {
                rearLp[c] = y[c] + rearA * (rearLp[c] - y[c]);
                y[c] = rearG * rearLp[c];
            }
        }
        else
        {
            rearLp[0] = y[0];
            rearLp[1] = y[1];
        }

        const float m = mix.next() * enable.next();
        L[i] = xl + m * (y[0] - xl);
        R[i] = xr + m * (y[1] - xr);
    }
}
} // namespace colossus
