#include "ParamLayout.h"
#include <cmath>

namespace colossus
{
namespace
{
float skewFor (const ParamSpec& s) noexcept
{
    // JUCE's setSkewForCentre formula.
    return std::log (0.5f) / std::log ((s.aux - s.minValue) / (s.maxValue - s.minValue));
}
} // namespace

float toNormalised (const ParamSpec& s, float v) noexcept
{
    v = juce::jlimit (s.minValue, s.maxValue, v);
    switch (s.curve)
    {
        case Curve::Log:  return std::log (v / s.minValue) / std::log (s.maxValue / s.minValue);
        case Curve::Skew: return std::pow ((v - s.minValue) / (s.maxValue - s.minValue), skewFor (s));
        case Curve::Lin:
        default:          return (v - s.minValue) / (s.maxValue - s.minValue);
    }
}

float fromNormalised (const ParamSpec& s, float n) noexcept
{
    n = juce::jlimit (0.0f, 1.0f, n);
    switch (s.curve)
    {
        case Curve::Log:  return s.minValue * std::exp (n * std::log (s.maxValue / s.minValue));
        case Curve::Skew: return s.minValue + (s.maxValue - s.minValue) * (n > 0.0f ? std::exp (std::log (n) / skewFor (s)) : 0.0f);
        case Curve::Lin:
        default:          return s.minValue + n * (s.maxValue - s.minValue);
    }
}

float noteDivisionBeats (int i) noexcept
{
    static constexpr float beats[] = { 1.0f / 16, 1.0f / 8, 1.0f / 6, 1.0f / 4, 3.0f / 8, 1.0f / 3, 1.0f / 2,
                                       3.0f / 4, 2.0f / 3, 1.0f, 1.5f, 2.0f, 4.0f };
    return beats[juce::jlimit (0, 12, i)];
}

// Double: a synced LFO's phase is the song position divided by this length.
double lfoDivisionBeats (int i) noexcept
{
    static constexpr double beats[] = { 64.0, 32.0, 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3.0, 1.0 / 3.0 };
    return beats[juce::jlimit (0, 10, i)];
}

juce::StringArray choiceNames (const ParamSpec& s)
{
    return juce::StringArray::fromTokens (s.choices, "|", "");
}

juce::String noteName (int midiNote)
{
    return juce::MidiMessage::getMidiNoteName (midiNote, true, true, 3);
}

juce::NormalisableRange<float> makeRange (const ParamSpec& s)
{
    if (s.kind != Kind::Float)
        return { s.minValue, s.maxValue, 1.0f };

    if (s.curve == Curve::Lin)
        return { s.minValue, s.maxValue };

    const ParamSpec copy = s;
    juce::NormalisableRange<float> r (
        s.minValue, s.maxValue,
        [copy] (float, float, float n) { return fromNormalised (copy, n); },
        [copy] (float, float, float v) { return toNormalised (copy, v); },
        [copy] (float, float, float v) { return juce::jlimit (copy.minValue, copy.maxValue, v); });
    return r;
}

juce::String formatValue (const ParamSpec& s, float v, int maxChars)
{
    juce::String out;
    const juce::String unit (s.unit);
    // juce::String (value, 0) prints every digit it has: whole numbers are rounded here instead.
    auto fixed = [] (float value, int places) { return places > 0 ? juce::String (value, places) : juce::String (juce::roundToInt (value)); };
    if (s.kind == Kind::Bool)
        out = v >= 0.5f ? "On" : "Off";
    else if (s.kind == Kind::Choice)
        out = choiceNames (s)[juce::roundToInt (v)];
    else if (unit == "note")
        out = noteName (juce::roundToInt (v));
    else if (unit == "Hz")
        out = v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz"
                           : fixed (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " Hz";
    else if (unit == "ms")
        out = v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : fixed (v, v < 10.0f ? 1 : 0) + " ms";
    else if (unit == "s")
        out = juce::String (v, v < 10.0f ? 2 : 1) + " s";
    else if (unit == "dB")
        out = (v > 0.049f ? "+" : "") + juce::String (v, 1) + " dB";
    else if (unit == "%")
        out = juce::String (juce::roundToInt (v)) + " %";
    else if (unit == "x")
        out = juce::String (v, 2) + "x";
    else if (unit == "st")
        out = (v > 0.0f ? "+" : "") + juce::String (s.kind == Kind::Int ? juce::String (juce::roundToInt (v)) : juce::String (v, 1)) + " st";
    else if (unit == "ct")
        out = juce::String (v, 1) + " ct";
    else if (s.kind == Kind::Int)
        out = juce::String (juce::roundToInt (v));
    else
        out = juce::String (v, 2) + (unit.isEmpty() ? "" : " " + unit);

    if (maxChars > 0 && out.length() > maxChars)
        out = out.substring (0, maxChars);
    return out;
}

// "C1", "F#2", "Bb0" (as displayed: middle C = C3) -> MIDI note; -1 if the
// text is not a note name.
static int parseNoteName (const juce::String& text)
{
    const auto t = text.removeCharacters (" ");
    if (t.isEmpty())
        return -1;
    static constexpr int kPitch[7] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
    const auto c0 = juce::CharacterFunctions::toUpperCase (t[0]);
    if (c0 < 'A' || c0 > 'G')
        return -1;
    int note = kPitch[c0 - 'A'];
    int i = 1;
    if (t[i] == '#' || t[i] == (juce::juce_wchar) 0x266f)
    {
        ++note;
        ++i;
    }
    else if (t[i] == 'b' || t[i] == (juce::juce_wchar) 0x266d)
    {
        --note;
        ++i;
    }
    const auto octave = t.substring (i);
    if (octave.isEmpty() || ! octave.containsOnly ("-0123456789"))
        return -1;
    return note + 12 * (octave.getIntValue() + 2);
}

float parseValue (const ParamSpec& s, const juce::String& text)
{
    const auto t = text.trim();
    if (juce::String (s.unit) == "note")
        if (const int n = parseNoteName (t); n >= 0)
            return juce::jlimit (s.minValue, s.maxValue, (float) n);
    if (s.kind == Kind::Bool)
        return (t.equalsIgnoreCase ("on") || t.getFloatValue() >= 0.5f) ? 1.0f : 0.0f;
    if (s.kind == Kind::Choice)
    {
        const auto names = choiceNames (s);
        const int i = names.indexOf (t, true);
        return (float) (i >= 0 ? i : juce::jlimit (0, names.size() - 1, t.getIntValue()));
    }
    float v = t.getFloatValue();
    const juce::String lower = t.toLowerCase();
    if (lower.endsWith ("khz") || lower.endsWith ("k"))
        v *= 1000.0f;
    else if (juce::String (s.unit) == "ms" && lower.endsWith (" s"))
        v *= 1000.0f;
    return juce::jlimit (s.minValue, s.maxValue, v);
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < kNumParams; ++i)
    {
        const ParamSpec& s = kParamSpecs[i];
        const juce::ParameterID pid { s.key, 1 };
        auto toText = [s] (float v, int maxLen) { return formatValue (s, v, maxLen); };
        auto fromText = [s] (const juce::String& t) { return parseValue (s, t); };

        switch (s.kind)
        {
            case Kind::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (
                    pid, s.name, s.defaultValue >= 0.5f,
                    juce::AudioParameterBoolAttributes().withStringFromValueFunction (
                        [s] (bool b, int len) { return formatValue (s, b ? 1.0f : 0.0f, len); })));
                break;
            case Kind::Choice:
                layout.add (std::make_unique<juce::AudioParameterChoice> (
                    pid, s.name, choiceNames (s), juce::roundToInt (s.defaultValue)));
                break;
            case Kind::Int:
                layout.add (std::make_unique<juce::AudioParameterInt> (
                    pid, s.name, (int) s.minValue, (int) s.maxValue, juce::roundToInt (s.defaultValue),
                    juce::AudioParameterIntAttributes()
                        .withStringFromValueFunction ([s] (int v, int len) { return formatValue (s, (float) v, len); })
                        .withValueFromStringFunction ([s] (const juce::String& t) { return juce::roundToInt (parseValue (s, t)); })));
                break;
            case Kind::Float:
            default:
                layout.add (std::make_unique<juce::AudioParameterFloat> (
                    pid, s.name, makeRange (s), s.defaultValue,
                    juce::AudioParameterFloatAttributes()
                        .withStringFromValueFunction (toText)
                        .withValueFromStringFunction (fromText)));
                break;
        }
    }
    return layout;
}
} // namespace colossus
