#pragma once

#include <array>
#include <memory>
#include <juce_dsp/juce_dsp.h>

namespace colossus
{
// One set of FFT tables for all modules and all instances of the plug-in: they
// are large, slow to make and never change.  The transforms themselves are
// const and may run on several threads at once.  get() may allocate: call it
// when preparing, not on the audio thread.
// Hold it through a juce::SharedResourcePointer; the tables go with the last
// one.
class SharedFft
{
public:
    const juce::dsp::FFT* get (int order)
    {
        const juce::ScopedLock sl (lock);
        auto& fft = all[(size_t) order];
        if (fft == nullptr)
            fft = std::make_unique<juce::dsp::FFT> (order);
        return fft.get();
    }

private:
    juce::CriticalSection lock;
    std::array<std::unique_ptr<juce::dsp::FFT>, 21> all;
};
using SharedFftPtr = juce::SharedResourcePointer<SharedFft>;
} // namespace colossus
