#include "PresetManager.h"

namespace colossus
{
PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s, UndoHistory& h)
    : apvts (s), history (h), userFolder (defaultUserFolder())
{
}

juce::File PresetManager::defaultUserFolder()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
        .getChildFile ("Library/Audio/Presets/Benerator Audio/Colossus");
}

juce::Array<PresetManager::Entry> PresetManager::entries() const
{
    juce::Array<Entry> list;
    const auto& fp = factoryPresets();
    for (const char* cat : kPresetCategories)
        for (int i = 0; i < (int) fp.size(); ++i)
            if (juce::String (fp[(size_t) i].category) == cat)
                list.add ({ fp[(size_t) i].name, cat, i, {} });
    if (userFolder.isDirectory())
    {
        auto files = userFolder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExtension);
        files.sort();
        for (auto& f : files)
            list.add ({ f.getFileNameWithoutExtension(), "User", -1, f });
    }
    return list;
}

void PresetManager::applyPlain (const std::map<juce::String, float>& plain, const juce::String& name, const juce::String& userIR)
{
    UndoHistory::State s;
    for (auto* p : apvts.processor.getParameters())
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p);
        float v = p->getDefaultValue();
        if (rp != nullptr)
            if (auto it = plain.find (rp->getParameterID()); it != plain.end())
                v = rp->convertTo0to1 (it->second);
        s.values.push_back (v);
    }
    s.name = name;
    s.userIR = userIR;
    history.push (history.capture());
    history.apply (s);
    loaded = history.capture();
    hasLoaded = true;
}

void PresetManager::loadFactory (int index)
{
    const auto& fp = factoryPresets();
    if (index < 0 || index >= (int) fp.size())
        return;
    std::map<juce::String, float> plain;
    for (auto& [k, v] : fp[(size_t) index].values)
        plain[k] = v;
    applyPlain (plain, fp[(size_t) index].name, {});
}

void PresetManager::loadInit()
{
    applyPlain ({}, "Init", {});
}

bool PresetManager::loadFile (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("ColossusPreset"))
        return false;
    std::map<juce::String, float> plain;
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        plain[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
    applyPlain (plain, xml->getStringAttribute ("name", f.getFileNameWithoutExtension()), xml->getStringAttribute ("userIR"));
    return true;
}

void PresetManager::load (const Entry& e)
{
    if (e.factoryIndex >= 0)
        loadFactory (e.factoryIndex);
    else
        loadFile (e.file);
}

bool PresetManager::saveUser (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty() || ! userFolder.createDirectory())
        return false;
    juce::XmlElement xml ("ColossusPreset");
    xml.setAttribute ("name", name);
    xml.setAttribute ("version", 1);
    xml.setAttribute ("userIR", history.stateProps().userIR());
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p); rp != nullptr && ! UndoHistory::isSessionParameter (*p))
        {
            auto* e = xml.createNewChildElement ("PARAM");
            e->setAttribute ("id", rp->getParameterID());
            e->setAttribute ("value", rp->convertFrom0to1 (rp->getValue()));
        }
    if (! xml.writeTo (userFolder.getChildFile (name + kExtension)))
        return false;
    history.stateProps().setPresetName (name);
    loaded = history.capture();
    hasLoaded = true;
    return true;
}

void PresetManager::step (int delta)
{
    const auto list = entries();
    if (list.isEmpty())
        return;
    const auto cur = currentName();
    int at = -1;
    for (int i = 0; i < list.size(); ++i)
        if (list[i].name == cur)
            at = i;
    const int next = at < 0 ? (delta > 0 ? 0 : list.size() - 1) : (at + delta + list.size()) % list.size();
    load (list[next]);
}

juce::String PresetManager::currentName() const
{
    return history.stateProps().presetName();
}

bool PresetManager::isModified() const
{
    return hasLoaded && ! history.capture().sameAs (loaded);
}

void PresetManager::selectSlot (int newSlot)
{
    newSlot = juce::jlimit (0, 1, newSlot);
    if (newSlot == slot)
        return;
    slots[slot] = history.capture();
    slotUsed[slot] = true;
    if (slotUsed[newSlot])
    {
        history.push (history.capture());
        history.apply (slots[newSlot]);
    }
    else
    {
        slots[newSlot] = slots[slot];
        slotUsed[newSlot] = true;
    }
    slot = newSlot;
}

void PresetManager::copyActiveToOther()
{
    slots[1 - slot] = history.capture();
    slotUsed[1 - slot] = true;
}
} // namespace colossus
