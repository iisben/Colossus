#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

namespace colossus
{
// Impulse responses for SPACE's convolution engine: the five factory IRs
// generated at build time (tools/IRGen) and embedded as binary data, or a
// user file (WAV / AIFF / FLAC).  Decoding allocates: never call it on the
// audio thread.
struct IRLibrary
{
    static constexpr int kNumFactory = 5;
    static constexpr int kUserIndex = 5;   // "User" in the c_ir choice list
    static const char* factoryName (int index) noexcept;
    static bool loadFactory (int index, juce::AudioBuffer<float>& out, double& sampleRate);
    static bool loadFile (const juce::File& file, juce::AudioBuffer<float>& out, double& sampleRate);
};
} // namespace colossus
