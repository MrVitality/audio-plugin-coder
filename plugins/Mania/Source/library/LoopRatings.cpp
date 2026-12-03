#include "LoopRatings.h"

namespace mania
{
juce::File LoopRatings::defaultFile()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    dir = dir.getChildFile ("Application Support");   // ~/Library on macOS; settings belong one level down
   #endif
    return dir.getChildFile ("Mania").getChildFile ("LoopRatings.xml");
}

LoopRatings::LoopRatings() : file (defaultFile())
{
    load();
}

void LoopRatings::setFile (const juce::File& f)
{
    file = f;
    load();
}

LoopRatings::Rating LoopRatings::get (const juce::String& loopId) const
{
    const auto it = ratings.find (loopId);
    return it == ratings.end() ? Rating::none : it->second;
}

void LoopRatings::set (const juce::String& loopId, Rating r)
{
    if (loopId.isEmpty())
        return;
    if (r == Rating::none)
        ratings.erase (loopId);
    else
        ratings[loopId] = r;
    save();
}

int LoopRatings::clearBans()
{
    int n = 0;
    for (auto it = ratings.begin(); it != ratings.end();)
    {
        if (it->second == Rating::banned) { it = ratings.erase (it); ++n; }
        else ++it;
    }
    if (n > 0)
        save();
    return n;
}

int LoopRatings::getNumBanned() const
{
    int n = 0;
    for (auto& [id, r] : ratings)
        n += r == Rating::banned ? 1 : 0;
    return n;
}

std::vector<juce::String> LoopRatings::getBanned() const
{
    std::vector<juce::String> ids;
    for (auto& [id, r] : ratings)
        if (r == Rating::banned)
            ids.push_back (id);
    return ids;
}

void LoopRatings::load()
{
    ratings.clear();
    if (auto xml = juce::XmlDocument::parse (file))
        for (auto* e : xml->getChildWithTagNameIterator ("LOOP"))
        {
            const auto r = e->getStringAttribute ("rating");
            if (r == "favourite") ratings[e->getStringAttribute ("id")] = Rating::favourite;
            if (r == "banned")    ratings[e->getStringAttribute ("id")] = Rating::banned;
        }
}

void LoopRatings::save() const
{
    juce::XmlElement root ("MANIA_LOOP_RATINGS");
    for (auto& [id, r] : ratings)
    {
        auto* e = root.createNewChildElement ("LOOP");
        e->setAttribute ("id", id);
        e->setAttribute ("rating", r == Rating::favourite ? "favourite" : "banned");
    }
    file.getParentDirectory().createDirectory();
    root.writeTo (file);
}
}
