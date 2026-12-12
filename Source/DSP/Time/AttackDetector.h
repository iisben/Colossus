#pragma once

#include "../Common/DSPCommon.h"

namespace colossus
{
// Finds sudden starts: the energy of the last 4 ms against that of the last
// 120 ms.  Checked every 16 samples.
class AttackDetector
{
public:
    void prepare (double fs) noexcept
    {
        quickCoef = 1.0f - dsp::onePoleCoeff (0.004f, fs / 16.0);
        slowCoef = 1.0f - dsp::onePoleCoeff (0.12f, fs / 16.0);
        before = (int) (0.003 * fs);
        reset();
    }
    void reset() noexcept
    {
        energy = quick = slow = loudest = 0.0f;
        count = 0;
        wait = 0;
    }
    // square: l^2 + r^2.  True when an attack has begun, `lookBack()` samples
    // ago.  The next one is found `pause` samples later at the earliest.
    bool push (float square, int pause) noexcept
    {
        energy += square;
        wait -= wait > 0 ? 1 : 0;
        if (++count < 16)
            return false;
        const float e = energy * (1.0f / 32.0f);
        energy = 0.0f;
        count = 0;
        quick += quickCoef * (e - quick);
        const bool found = wait == 0 && quick > 4.0f * slow + 1.0e-9f;
        if (found)
        {
            slow = quick;
            loudest = 0.0f;
            wait = pause;
        }
        loudest = std::max (loudest, quick);
        slow += slowCoef * (e - slow);
        return found;
    }
    int lookBack() const noexcept { return before; }
    // Level now against the loudest moment since the attack (0..1).
    float stillThere() const noexcept { return loudest > 0.0f ? quick / loudest : 0.0f; }

private:
    float energy = 0.0f, quick = 0.0f, slow = 0.0f, loudest = 0.0f, quickCoef = 1.0f, slowCoef = 1.0f;
    int count = 0, wait = 0, before = 0;
};
} // namespace colossus
