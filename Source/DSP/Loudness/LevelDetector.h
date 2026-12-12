#pragma once

#include "../Common/DSPCommon.h"

namespace colossus
{
// Level of a band (dB) for a compressor, worked out every kEvery samples.
//  * Mean square over two box averages in a row.  Their length is chosen so
//    that the ripple of a low note cancels: the gain stands still within a
//    cycle, and the note is not distorted.
//  * A sudden hit does not wait for them: a plain average that starts to rise
//    with the first sample catches it.  It reads a few dB lower, so on a held
//    note its ripple does not count.
//  * Attack and release run in dB.  A big jump is followed faster than a small
//    one.  The release is fast after something short and slow after something
//    that lasted (two followers, the higher one counts).
class LevelDetector
{
public:
    static constexpr int kEvery = 2;

    // longestWindow: of one box (s).
    void prepare (double sampleRate, double longestWindow)
    {
        fs = sampleRate;
        const auto longest = (size_t) std::ceil (longestWindow * fs / kEvery) + 2;
        for (auto& b : box)
            b.ring.assign (longest, 0.0);
        reset();
    }
    void reset() noexcept
    {
        for (auto& b : box)
        {
            std::fill (b.ring.begin(), b.ring.end(), 0.0);
            b.sum = 0.0;
            b.pos = 0;
        }
        count = 0;
        acc = hit = 0.0;
        fast = slow = kSilence;
    }
    // window: of one box (s); attack, release: time constants (s).
    void set (double window, double attack, double release) noexcept
    {
        const int n = std::clamp ((int) std::lround (window * fs / kEvery), 1, (int) box[0].ring.size() - 1);
        if (n != length)
        {
            length = n;
            for (auto& b : box)
            {
                b.sum = 0.0;
                for (int i = 0; i < n; ++i)
                    b.sum += b.at (i);
            }
        }
        const double rate = fs / kEvery;
        att = 1.0f - dsp::onePoleCoeff ((float) attack, rate);
        relFast = 1.0f - dsp::onePoleCoeff ((float) (0.4 * release), rate);
        relSlow = 1.0f - dsp::onePoleCoeff ((float) (2.0 * release), rate);
        // After a hit the level falls in a straight line (dB), so the gain is not
        // back up before the next one.
        fallFast = (float) (1.6 * 4.343 / (release * rate));
        fallSlow = (float) (0.7 * 4.343 / (release * rate));
        attSlow = 1.0f - dsp::onePoleCoeff ((float) (6.0 * attack + 0.5 * release), rate);
        hitCoeff = 1.0 - std::exp (-1.0 / (attack * rate));
    }
    // square: of the louder side.  True when there is a new level.
    bool push (float square) noexcept
    {
        acc += (double) square;
        if (++count < kEvery)
            return false;
        const double mean = box[1].push (box[0].push (acc / kEvery, length), length);
        hit += hitCoeff * (acc / kEvery - hit);
        count = 0;
        acc = 0.0;

        // (A sine reads 2 dB over its RMS value, 1 dB under its peak.)
        const float now = 10.0f * std::log10 (std::max (1.585f * (float) mean, 1.0e-12f));
        const float jump = now - fast;
        fast += jump > 0.0f ? std::min (1.0f, att * (1.0f + 0.25f * jump)) * jump : std::max (relFast * jump, -fallFast);
        fast = std::max (fast, 10.0f * std::log10 (0.8f * (float) hit + 1.0e-12f));
        slow += now > slow ? attSlow * (now - slow) : std::max (relSlow * (now - slow), -fallSlow);
        return true;
    }
    float level() const noexcept { return std::max (fast, slow); }

private:
    static constexpr float kSilence = -120.0f;
    struct Box
    {
        std::vector<double> ring;
        double sum = 0.0;
        int pos = 0;
        double at (int ago) const noexcept { return ring[(size_t) ((pos - 1 - ago + 2 * (int) ring.size()) % (int) ring.size())]; }
        double push (double v, int n) noexcept
        {
            sum += v - at (n - 1);
            ring[(size_t) pos] = v;
            pos = pos + 1 < (int) ring.size() ? pos + 1 : 0;
            return std::max (0.0, sum / n);
        }
    };

    double fs = 48000.0, acc = 0.0, hit = 0.0, hitCoeff = 1.0;
    Box box[2];
    int length = 1, count = 0;
    float fast = kSilence, slow = kSilence;
    float att = 1.0f, relFast = 1.0f, relSlow = 1.0f, attSlow = 1.0f, fallFast = 1.0f, fallSlow = 1.0f;
};
} // namespace colossus
