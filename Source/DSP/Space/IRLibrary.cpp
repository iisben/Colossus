#include "IRLibrary.h"
#include "ColossusIRData.h"

namespace colossus
{
namespace
{
constexpr const char* kNames[IRLibrary::kNumChoices] = { "Cathedral", "Silo", "Tunnel", "Canyon", "Void", "User",
                                                         "Covered Slip", "Yarn Store", "Submarine", "Shelter" };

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
    return isFactory (index) ? kNames[index] : kNames[kUserIndex];
}

float IRLibrary::trim (int index) noexcept
{
    // Kernels have equal energy for white noise; on drums, voices and mixes the shelter and the submarine, strong in the
    // lows, came out 3 to 4 dB louder than the slip, and the yarn store 3 dB softer.
    static constexpr float db[4] = { -0.4f, 2.4f, -2.9f, -3.4f };
    return isRecorded (index) ? juce::Decibels::decibelsToGain (db[index - kUserIndex - 1]) : 1.0f;
}

bool IRLibrary::loadFactory (int index, juce::AudioBuffer<float>& out, double& sampleRate)
{
    if (! isFactory (index))
        return false;
    const juce::String resource = "IR_" + juce::String (kNames[index]).removeCharacters (" ") + "_wav";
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
