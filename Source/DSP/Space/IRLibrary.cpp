#include "IRLibrary.h"
#include "ColossusIRData.h"

namespace colossus
{
namespace
{
constexpr const char* kNames[IRLibrary::kNumFactory] = { "Cathedral", "Silo", "Tunnel", "Canyon", "Void" };

bool readAll (juce::AudioFormatReader* reader, juce::AudioBuffer<float>& out, double& sampleRate)
{
    std::unique_ptr<juce::AudioFormatReader> r (reader);
    if (r == nullptr || r->lengthInSamples <= 0 || r->numChannels < 1)
        return false;
    const auto len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 60.0));
    // Mono, stereo, or true stereo with four channels (L-L, L-R, R-L, R-R).
    const int channels = r->numChannels >= 4 ? 4 : (int) r->numChannels >= 2 ? 2 : 1;
    juce::AudioBuffer<float> all ((int) r->numChannels, len);
    r->read (all.getArrayOfWritePointers(), all.getNumChannels(), 0, len);
    out.setSize (channels, len);
    for (int c = 0; c < channels; ++c)
        out.copyFrom (c, 0, all, c, 0, len);
    sampleRate = r->sampleRate;
    return true;
}
} // namespace

const char* IRLibrary::factoryName (int index) noexcept
{
    return index >= 0 && index < kNumFactory ? kNames[index] : "User";
}

bool IRLibrary::loadFactory (int index, juce::AudioBuffer<float>& out, double& sampleRate)
{
    if (index < 0 || index >= kNumFactory)
        return false;
    const juce::String resource = juce::String ("IR_") + kNames[index] + "_wav";
    int size = 0;
    const char* data = ColossusIRs::getNamedResource (resource.toRawUTF8(), size);
    if (data == nullptr || size <= 0)
        return false;
    juce::WavAudioFormat wav;
    if (! readAll (wav.createReaderFor (new juce::MemoryInputStream (data, (size_t) size, false), true), out, sampleRate))
        return false;

    // Stored with the decay taken out (chunk "expd", dB per second): put it back.
    constexpr int kExpdAt = 36;   // right behind the format chunk
    if (size > kExpdAt + 12 && std::memcmp (data + kExpdAt, "expd", 4) == 0)
    {
        float dbPerSecond = 0.0f;
        std::memcpy (&dbPerSecond, data + kExpdAt + 8, 4);
        const double step = std::pow (10.0, -(double) dbPerSecond / 20.0 / sampleRate);
        for (int c = 0; c < out.getNumChannels(); ++c)
        {
            double g = 1.0;
            auto* x = out.getWritePointer (c);
            for (int i = 0; i < out.getNumSamples(); ++i, g *= step)
                x[i] = (float) (x[i] * g);
        }
    }
    return true;
}

bool IRLibrary::loadFile (const juce::File& file, juce::AudioBuffer<float>& out, double& sampleRate)
{
    if (! file.existsAsFile())
        return false;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    return readAll (fm.createReaderFor (file), out, sampleRate);
}
} // namespace colossus
