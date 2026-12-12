// Offline renderer for measurements and listening tests.  Each line on stdin is
// one job; the key=value pairs are parameter IDs with plain values:
//   in.wav out.wav [preset="Name"] [tail=2.0] [block=256] [m_size=40 s_on=1 ...]
// Parameters start from the defaults, or from the preset.  The output keeps
// the plug-in's latency.
#include "PluginProcessor.h"
#include "Presets/PresetManager.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

namespace
{
juce::AudioBuffer<float> readWav (const juce::File& f, double& fs)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr)
        return {};
    fs = r->sampleRate;
    juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    return b;
}

bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double fs)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    if (os == nullptr)
        return false;
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions()
                                          .withSampleRate (fs)
                                          .withNumChannels (2)
                                          .withBitsPerSample (32)
                                          .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

juce::String runJob (const juce::StringArray& words)
{
    double fs = 48000.0;
    auto in = readWav (juce::File (words[0].unquoted()), fs);
    if (in.getNumSamples() == 0)
        return "cannot read " + words[0];
    double tail = 0.0;
    int block = 256;
    juce::String preset;
    juce::StringPairArray params;
    for (int i = 2; i < words.size(); ++i)
    {
        const auto key = words[i].upToFirstOccurrenceOf ("=", false, false);
        const auto value = words[i].fromFirstOccurrenceOf ("=", false, false).unquoted();
        if (key == "tail")
            tail = value.getDoubleValue();
        else if (key == "block")
            block = value.getIntValue();
        else if (key == "preset")
            preset = value;
        else
            params.set (key, value);
    }

    ColossusAudioProcessor p;
    if (preset.isNotEmpty())
    {
        const auto& all = colossus::factoryPresets();
        int at = -1;
        for (int i = 0; i < (int) all.size(); ++i)
            if (preset == juce::String (all[(size_t) i].name))
                at = i;
        if (at < 0)
            return "no preset " + preset;
        p.presets.loadFactory (at);
    }
    for (const auto& key : params.getAllKeys())
    {
        auto* param = p.apvts.getParameter (key);
        if (param == nullptr)
            return "no parameter " + key;
        param->setValueNotifyingHost (param->convertTo0to1 (params[key].getFloatValue()));
    }
    const int n = in.getNumSamples() + (int) (tail * fs);
    in.setSize (2, n, true, true, false);
    p.setPlayConfigDetails (2, 2, fs, block);
    p.prepareToPlay (fs, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < n; pos += block)
    {
        juce::AudioBuffer<float> view (in.getArrayOfWritePointers(), 2, pos, juce::jmin (block, n - pos));
        p.processBlock (view, midi);
    }
    return writeWav (juce::File (words[1].unquoted()), in, fs) ? juce::String() : "cannot write " + words[1];
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    int failed = 0;
    for (std::string line; std::getline (std::cin, line);)
    {
        juce::StringArray words;
        words.addTokens (juce::String (line), " ", "\"");
        words.removeEmptyStrings();
        if (words.size() < 2)
            continue;
        const auto error = runJob (words);
        if (error.isNotEmpty())
        {
            std::cerr << error << "\n";
            ++failed;
        }
    }
    return failed == 0 ? 0 : 1;
}
