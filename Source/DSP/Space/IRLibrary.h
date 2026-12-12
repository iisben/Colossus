#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

namespace colossus
{
// Impulse responses for SPACE's convolution engine, by their number in the
// c_ir choice list: five computed at build time (tools/IRGen), the user's own
// file (WAV / AIFF / FLAC), and four recorded spaces (Assets/Spaces, prepared
// by tools/Spaces).  Sessions store the number, so new ones go to the end.
// Decoding allocates: never call it on the audio thread.
struct IRLibrary
{
    static constexpr int kUserIndex = 5;        // "User": the computed spaces come before it, the recorded ones behind
    static constexpr int kNumChoices = 10;
    static constexpr bool isFactory (int index) noexcept { return index >= 0 && index < kNumChoices && index != kUserIndex; }
    static constexpr bool isRecorded (int index) noexcept { return index > kUserIndex && index < kNumChoices; }
    static const char* factoryName (int index) noexcept;
    static float trim (int index) noexcept;     // makes the recorded spaces equally loud on music
    static bool loadFactory (int index, juce::AudioBuffer<float>& out, double& sampleRate);
    static bool loadFile (const juce::File& file, juce::AudioBuffer<float>& out, double& sampleRate);
};
} // namespace colossus
