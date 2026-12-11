#include "IRLibrary.h"

#if COLOSSUS_HAS_IRS
 #include "ColossusIRData.h"
#endif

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
    out.setSize ((int) std::min (2u, r->numChannels), len);
    r->read (&out, 0, len, 0, true, out.getNumChannels() > 1);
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
#if COLOSSUS_HAS_IRS
    if (index < 0 || index >= kNumFactory)
        return false;
    const juce::String resource = juce::String ("IR_") + kNames[index] + "_wav";
    int size = 0;
    const char* data = ColossusIRs::getNamedResource (resource.toRawUTF8(), size);
    if (data == nullptr || size <= 0)
        return false;
    juce::WavAudioFormat wav;
    return readAll (wav.createReaderFor (new juce::MemoryInputStream (data, (size_t) size, false), true), out, sampleRate);
#else
    juce::ignoreUnused (index, out, sampleRate);
    return false;
#endif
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
