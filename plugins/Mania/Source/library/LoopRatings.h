#pragma once

#include <juce_core/juce_core.h>
#include <map>
#include <vector>

namespace mania
{
    /** Favourite / banned loops, shared by every Mania instance and kept across sessions in
        <user app data>/Mania/LoopRatings.xml. Message thread only. */
    class LoopRatings
    {
    public:
        enum class Rating { none, favourite, banned };

        LoopRatings();   // loads the file

        Rating get (const juce::String& loopId) const;
        void set (const juce::String& loopId, Rating);
        int clearBans();   // returns how many were cleared
        int getNumBanned() const;
        std::vector<juce::String> getBanned() const;   // loop ids, sorted

        /** For tests: use a different file (and reload it). */
        void setFile (const juce::File&);

        static juce::File defaultFile();

    private:
        void load();
        void save() const;

        juce::File file;
        std::map<juce::String, Rating> ratings;
    };
}
