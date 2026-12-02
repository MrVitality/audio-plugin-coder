#include "LoopNaming.h"
#include <cmath>
#include <cstring>

namespace mania
{
namespace
{
    const char* const typeNames[] = { "KICK", "BASS", "HATS", "CLAP", "PERC", "TOPS", "LEAD", "VOCAL", "NONE" };

    // Splits "BassLine_126bpm-F#m (Loop)" into lowercase word tokens: bass line 126 bpm f# m loop.
    // camelCase and letter/digit boundaries split; '#' stays attached so "F#m" survives.
    juce::StringArray tokenise (const juce::String& raw)
    {
        juce::String spaced;
        juce::juce_wchar prev = 0;

        for (auto c : raw)
        {
            const bool isAlnum = juce::CharacterFunctions::isLetterOrDigit (c) || c == '#';

            if (! isAlnum)
            {
                spaced << ' ';
            }
            else
            {
                const bool boundary = prev != 0
                    && ((juce::CharacterFunctions::isLowerCase (prev) && juce::CharacterFunctions::isUpperCase (c))
                        || (juce::CharacterFunctions::isDigit (prev) != juce::CharacterFunctions::isDigit (c) && c != '#' && prev != '#'));
                if (boundary)
                    spaced << ' ';
                spaced << c;
            }
            prev = isAlnum ? c : 0;
        }

        juce::StringArray tokens;
        tokens.addTokens (spaced.toLowerCase(), " ", "");
        tokens.removeEmptyStrings();
        return tokens;
    }

    bool isNumber (const juce::String& t) { return t.isNotEmpty() && t.containsOnly ("0123456789"); }

    bool has (const juce::StringArray& tokens, std::initializer_list<const char*> words)
    {
        for (auto* w : words)
            if (tokens.contains (w))
                return true;
        return false;
    }

    bool hasPair (const juce::StringArray& tokens, const char* a, const char* b)
    {
        for (int i = 0; i + 1 < tokens.size(); ++i)
            if (tokens[i] == a && tokens[i + 1] == b)
                return true;
        return false;
    }

    std::optional<int> noteToPc (juce::juce_wchar letter, const juce::String& accidental)
    {
        static const int base[] = { 9, 11, 0, 2, 4, 5, 7 };   // a b c d e f g
        if (letter < 'a' || letter > 'g')
            return std::nullopt;
        int pc = base[letter - 'a'];
        if (accidental == "#" || accidental == "sharp") pc += 1;
        if (accidental == "b" || accidental == "flat")  pc += 11;
        return pc % 12;
    }

    std::optional<bool> modeWord (const juce::String& t)   // true = minor
    {
        if (t == "m" || t == "min" || t == "minor") return true;
        if (t == "maj" || t == "major")             return false;
        return std::nullopt;
    }

    // Camelot wheel: number -> pitch class for A (minor) and B (major)
    const int camelotMinor[] = { 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6, 1 };   // 1A=G#m ... 12A=C#m
    const int camelotMajor[] = { 11, 6, 1, 8, 3, 10, 5, 0, 7, 2, 9, 4 };   // 1B=B  ... 12B=E

    std::optional<KeyInfo> parseCamelot (const juce::StringArray& tokens, int i)
    {
        // tokens are split at letter/digit boundaries: "8a" -> "8" "a"
        if (i + 1 >= tokens.size() || ! isNumber (tokens[i]))
            return std::nullopt;
        const int n = tokens[i].getIntValue();
        const auto& l = tokens[i + 1];
        if (n < 1 || n > 12 || (l != "a" && l != "b"))
            return std::nullopt;
        return KeyInfo { l == "a" ? camelotMinor[n - 1] : camelotMajor[n - 1], l == "a" };
    }

    bool isBpmNumber (const juce::String& t)
    {
        if (! isNumber (t)) return false;
        const int v = t.getIntValue();
        return v >= 60 && v <= 200;
    }

    std::optional<KeyInfo> findKey (const juce::StringArray& tokens)
    {
        for (int i = 0; i < tokens.size(); ++i)
            if (auto k = parseCamelot (tokens, i))
                return k;

        for (int i = 0; i < tokens.size(); ++i)
        {
            const auto& t = tokens[i];
            if (t.isEmpty() || t.length() > 7)
                continue;

            const auto letter = t[0];
            if (letter < 'a' || letter > 'g')
                continue;

            // letter [accidental] [mode]  e.g. "a", "f#", "bb", "am", "f#m", "ebmin", "cmaj"
            auto rest = t.substring (1);
            juce::String accidental;
            if (rest.startsWith ("#"))
            {
                accidental = "#";
                rest = rest.substring (1);
            }
            else if (rest == "b")                                                   // "eb", "bb"
            {
                accidental = "b";
                rest = {};
            }
            else if (rest.startsWith ("b") && modeWord (rest.substring (1)).has_value())   // "ebm", "bbmin"
            {
                accidental = "b";
                rest = rest.substring (1);
            }

            std::optional<bool> mode;
            if (rest.isNotEmpty())
            {
                mode = modeWord (rest);
                if (! mode.has_value())
                    continue;   // e.g. "bass", "dub", "chords"
            }

            if (! mode.has_value() && i + 1 < tokens.size())
                if (auto m = modeWord (tokens[i + 1]))
                    mode = m;

            // A bare letter ("a", "e") only counts next to a mode word or a BPM number.
            if (! mode.has_value() && accidental.isEmpty())
            {
                const bool nearBpm = (i > 0 && isBpmNumber (tokens[i - 1]))
                                  || (i + 1 < tokens.size() && isBpmNumber (tokens[i + 1]));
                if (! nearBpm)
                    continue;
            }

            if (auto pc = noteToPc (letter, accidental))
                return KeyInfo { *pc, mode.value_or (false) };
        }
        return std::nullopt;
    }

    std::optional<double> findBpm (const juce::StringArray& tokens)
    {
        std::optional<double> candidate;
        for (int i = 0; i < tokens.size(); ++i)
        {
            if (! isBpmNumber (tokens[i]))
                continue;
            if (i + 1 < tokens.size() && (tokens[i + 1] == "a" || tokens[i + 1] == "b") && tokens[i].getIntValue() <= 12)
                continue;   // Camelot
            if (i + 1 < tokens.size() && tokens[i + 1] == "bpm")
                return (double) tokens[i].getIntValue();
            if (! candidate)
                candidate = (double) tokens[i].getIntValue();
        }
        return candidate;
    }

    bool isExcluded (const juce::StringArray& t)
    {
        if (has (t, { "oneshot", "hit", "hits", "shot", "shots", "fx", "sfx", "riser", "uplifter", "downlifter",
                      "sweep", "impact", "crash", "texture", "textures", "atmos", "atmosphere", "ambience", "ambient",
                      "pad", "pads", "drone", "fill", "fills", "full", "drums", "drumloop", "beat", "beats", "kit" }))
            return true;
        if (hasPair (t, "one", "shot") || hasPair (t, "full", "mix"))
            return true;
        for (int i = 0; i + 1 < t.size(); ++i)   // "drum loop", but not "bass drum loop" (a kick)
            if (t[i] == "drum" && t[i + 1] == "loop" && (i == 0 || t[i - 1] != "bass"))
                return true;
        if (t.contains ("stem") && t.contains ("mix"))
            return true;
        return false;
    }

    LoopType classify (const juce::StringArray& t)
    {
        if (has (t, { "kick", "kik", "bd", "bassdrum", "kicks" }) || hasPair (t, "bass", "drum"))  return LoopType::Kick;
        if (has (t, { "clap", "claps", "snare", "snares", "snr", "sd", "rim", "rimshot" }))      return LoopType::Clap;
        if (has (t, { "hat", "hats", "hihat", "hihats", "hh", "openhat", "oh", "ch", "closedhat" })
            || (t.contains ("shaker") && ! t.contains ("perc")))                                   return LoopType::Hats;
        if (has (t, { "top", "tops", "toploop", "ride", "rides", "cymbal", "cym" }))             return LoopType::Tops;
        if (has (t, { "perc", "percs", "percussion", "conga", "congas", "bongo", "bongos", "tom", "toms",
                      "tambourine", "tamb", "clave", "claves", "cowbell", "block", "bell", "bells", "shaker" }))
                                                                                                    return LoopType::Perc;
        if (has (t, { "bass", "bassline", "sub", "808", "reese" }))                               return LoopType::Bass;
        // VOCAL before LEAD: "Vocal Hook" / "Vox Riff" are vocals.
        if (has (t, { "vocal", "vocals", "vox", "voice", "acapella", "chant", "spoken", "adlib", "adlibs" }))
                                                                                                    return LoopType::Vocal;
        if (has (t, { "lead", "leads", "synth", "synths", "melody", "melodic", "chord", "chords", "stab", "stabs",
                      "arp", "arps", "pluck", "plucks", "keys", "piano", "organ", "hook", "riff" }))
                                                                                                    return LoopType::Lead;
        return LoopType::None;
    }
}

//==============================================================================
const char* toString (LoopType t)       { return typeNames[juce::jlimit (0, numLoopTypes, (int) t)]; }

LoopType loopTypeFromString (const juce::String& s)
{
    for (int i = 0; i < numLoopTypes; ++i)
        if (s.equalsIgnoreCase (typeNames[i]))
            return (LoopType) i;
    return LoopType::None;
}

bool neverGated (LoopType t)
{
    return t == LoopType::Kick || t == LoopType::Bass || t == LoopType::Lead || t == LoopType::Vocal;
}

juce::String KeyInfo::toString() const
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return isValid() ? juce::String (names[pitchClass]) + (minor ? "m" : "") : juce::String();
}

ParsedName parseFileName (const juce::String& fileName)
{
    auto base = fileName;
    for (auto* ext : { ".wav", ".wave", ".aif", ".aiff", ".mp3", ".flac", ".ogg" })
        if (base.endsWithIgnoreCase (ext))
            base = base.dropLastCharacters ((int) std::strlen (ext));

    const auto tokens = tokenise (base);

    ParsedName p;
    p.excluded = isExcluded (tokens);
    p.type = classify (tokens);
    p.bpm = findBpm (tokens);
    if (auto k = findKey (tokens))
        p.key = *k;
    return p;
}

std::optional<Tempo> resolveTempo (double lengthSeconds, std::optional<double> bpmFromName)
{
    if (lengthSeconds <= 0.05)
        return std::nullopt;

    if (bpmFromName && *bpmFromName > 0.0)
    {
        const double barsExact = lengthSeconds * *bpmFromName / 240.0;
        const int bars = (int) std::lround (barsExact);
        if (bars < 1)
            return std::nullopt;   // shorter than a bar: a one-shot
        return Tempo { *bpmFromName, juce::jmin (bars, 8) };
    }

    // From the length: whole bars of 4/4 between 70 and 180 BPM, closest to a whole number
    // (ties - e.g. 87 vs 174 for the same file - prefer the tempo nearest 125 BPM by ratio).
    std::optional<Tempo> best;
    double bestScore = 1e9;
    for (int bars : { 1, 2, 4, 8, 16 })
    {
        const double bpm = bars * 240.0 / lengthSeconds;
        if (bpm < 70.0 || bpm > 180.0)
            continue;
        const double score = std::abs (bpm - std::round (bpm)) + std::abs (std::log (bpm / 125.0)) * 1e-3;
        if (score < bestScore)
        {
            bestScore = score;
            const double rounded = std::round (bpm);
            best = Tempo { std::abs (bpm - rounded) / rounded <= 0.005 ? rounded : bpm, juce::jmin (bars, 8) };
        }
    }
    return best;
}

int keyDistance (KeyInfo loopKey, int targetRoot, bool targetMinor)
{
    if (! loopKey.isValid())
        return 0;
    int pc = loopKey.pitchClass;
    if (loopKey.minor != targetMinor)
        pc = targetMinor ? (pc + 9) % 12 : (pc + 3) % 12;   // relative minor / major
    int d = ((targetRoot - pc) % 12 + 12) % 12;
    return d >= 6 ? d - 12 : d;   // -6 .. +5
}
}
