#pragma once

#include "DSPCommon.h"
#include "SharedFft.h"
#include <memory>
#include <juce_dsp/juce_dsp.h>

namespace colossus::dsp
{
// Polyphonic pitch shifter: one input, up to four outputs at fixed ratios.
//
// Every partial is found as a peak of a short-time spectrum and moved on its
// own, together with the bins around it (Laroche & Dolson 1999), so a chord
// does not beat or warble as it does with a delay-line shifter.
//  * Two resolutions: 8192 points below 1.4 kHz, so that bass notes resolve,
//    and 2048 points above, so that attacks stay short (at 44.1 / 48 kHz).
//  * Asymmetric windows (long past, short future): the output is complete
//    1536 samples after the input, whatever the resolution.
//  * Attacks: when the level jumps, all phases are aligned at that instant,
//    so a drum hit or a click stays in one place.
//  * Formants: the spectral envelope can stay where it is (amount 1) or move
//    with the pitch (0).
// At 88.2 kHz and above it runs at half or a quarter of the rate, behind
// half-band filters.  The work of a frame is spread over several control
// ticks.  Nothing allocates after prepare().
class SpectralShifter
{
public:
    static constexpr int kLayers = 4;

    void prepare (double sampleRate);
    // fadeIn > 0 (samples): the input fades in, see kFeedFadeMs.
    void reset (int fadeIn = 0) noexcept;
    void resetLayer (int k) noexcept;   // an output that was not used starts from silence
    void setSemitones (int k, float st) noexcept;
    void setActive (int k, bool on) noexcept { layers[(size_t) k].active = on; }
    void setFormant (float amount) noexcept { formant = amount; }
    float getDelaySeconds() const noexcept { return delaySeconds; }

    // One input sample in, one sample per output.
    void process (float x, std::array<float, kLayers>& out) noexcept;

private:
    SharedFftPtr fftPool;
    static constexpr int kHop = 256, kSynth = 1536, kStep = 32;

    struct Band
    {
        int order = 0, n = 0, kLo = 0, kHi = 0;   // bins kLo..kHi-1 carry the band
        const juce::dsp::FFT* fft = nullptr;
        std::vector<float> window, synth, weight;       // analysis, synthesis (last kSynth samples), band edges
        std::vector<float> spec, mag, now, last;        // spectrum, magnitudes, the bins of this and the last frame
        std::vector<int> mark, peak, edge;              // peak bins; region j = edge[j] .. edge[j + 1]
        std::vector<float> freq, env;                   // per peak: radians / sample; log envelope
        int numPeaks = 0;
    };
    struct Layer
    {
        float ratio = 1.0f;
        bool active = false;
        std::array<std::vector<float>, 2> theta;        // per band and bin: rotation at the output centre
        std::vector<float> ola;
    };
    // 2:1 half-band filters for high sample rates.
    struct HalfBand
    {
        static constexpr int kTaps = 47;
        std::array<float, kTaps> c {}, z {};
        int w = 0;
        void design() noexcept;
        void reset() noexcept { z.fill (0.0f); }
        void push (float x) noexcept { w = w == 0 ? kTaps - 1 : w - 1; z[(size_t) w] = x; }
        float get() const noexcept;
    };

    void core (float x, std::array<float, kLayers>& out) noexcept;
    void prepareBand (Band& b, int order, float loHz, float hiHz);
    void runStep (int step) noexcept;
    void analyse (Band& b) noexcept;
    void updateEnvelope() noexcept;
    float envelopeAt (float bin) const noexcept;
    void shiftLayer (int k) noexcept;

    double fs = 48000.0;   // the rate it runs at
    int rateLog2 = 0;
    float delaySeconds = 0.0f, formant = 0.0f;
    Ramp feed;
    std::array<HalfBand, 2> down;
    std::array<std::array<HalfBand, kLayers>, 2> up;
    int downPos = 0;
    std::array<std::array<float, kLayers>, 3> held {};

    std::array<Band, 2> band;
    std::array<Layer, kLayers> layers;
    std::vector<float> ring, work;
    std::vector<float> envNow, envTmp, envRaw;          // log envelope over the bins of band 1
    int ringMask = 0, olaMask = 0;
    int64_t t = 0;                                      // samples since reset()
    int64_t frameEnd = 0;                               // the frame under way ends before this sample
    float slowEnergy = 0.0f, envSmooth = 0.0f;
    int jumpAt = -1;                                    // samples before the frame end, -1: none
    bool envValid = false, anyFrame = false;
};
} // namespace colossus::dsp
