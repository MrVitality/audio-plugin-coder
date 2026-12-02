#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include <mutex>

//==============================================================================
/**
 * SampleInfo - Metadata for a single audio sample
 * Populated by SampleScanner (basic info) and AudioAnalyzer (analysis data)
 */
struct SampleInfo
{
    // File info (populated by Scanner)
    juce::String path;
    juce::String filename;
    double duration { 0.0 };
    int sampleRate { 0 };
    int channels { 0 };
    int bitDepth { 0 };

    // Analysis results (populated by AudioAnalyzer)
    float bpm { 0.0f };
    juce::String key { "?" };
    float spectralCentroid { 0.0f };
    float transientDensity { 0.0f };
    float rmsLevel { -100.0f };
    float brightness { 0.0f };         // Normalized 0-1 for scatter plot
    juce::String category { "Unknown" };

    // State
    bool analyzed { false };
    bool stemsCached { false };
    juce::String scanDate;

    //==========================================================================
    // JSON serialization for cache
    juce::var toVar() const
    {
        auto obj = new juce::DynamicObject();
        obj->setProperty ("path", path);
        obj->setProperty ("filename", filename);
        obj->setProperty ("duration", duration);
        obj->setProperty ("sampleRate", sampleRate);
        obj->setProperty ("channels", channels);
        obj->setProperty ("bitDepth", bitDepth);
        obj->setProperty ("bpm", (double) bpm);
        obj->setProperty ("key", key);
        obj->setProperty ("spectralCentroid", (double) spectralCentroid);
        obj->setProperty ("transientDensity", (double) transientDensity);
        obj->setProperty ("rmsLevel", (double) rmsLevel);
        obj->setProperty ("brightness", (double) brightness);
        obj->setProperty ("category", category);
        obj->setProperty ("analyzed", analyzed);
        obj->setProperty ("stemsCached", stemsCached);
        obj->setProperty ("scanDate", scanDate);
        return juce::var (obj);
    }

    static SampleInfo fromVar (const juce::var& v)
    {
        SampleInfo info;
        if (auto* obj = v.getDynamicObject())
        {
            info.path             = obj->getProperty ("path").toString();
            info.filename         = obj->getProperty ("filename").toString();
            info.duration         = (double) obj->getProperty ("duration");
            info.sampleRate       = (int) obj->getProperty ("sampleRate");
            info.channels         = (int) obj->getProperty ("channels");
            info.bitDepth         = (int) obj->getProperty ("bitDepth");
            info.bpm              = (float) (double) obj->getProperty ("bpm");
            info.key              = obj->getProperty ("key").toString();
            info.spectralCentroid = (float) (double) obj->getProperty ("spectralCentroid");
            info.transientDensity = (float) (double) obj->getProperty ("transientDensity");
            info.rmsLevel         = (float) (double) obj->getProperty ("rmsLevel");
            info.brightness       = (float) (double) obj->getProperty ("brightness");
            info.category         = obj->getProperty ("category").toString();
            info.analyzed         = (bool) obj->getProperty ("analyzed");
            info.stemsCached      = (bool) obj->getProperty ("stemsCached");
            info.scanDate         = obj->getProperty ("scanDate").toString();
        }
        return info;
    }

    // Convert to JS-friendly format matching what the WebView expects
    juce::var toJSVar() const
    {
        auto obj = new juce::DynamicObject();
        obj->setProperty ("name", filename);
        obj->setProperty ("path", path);
        obj->setProperty ("bpm", (int) std::round (bpm));
        obj->setProperty ("key", key);
        obj->setProperty ("category", category);
        obj->setProperty ("duration", juce::String (duration, 2).getFloatValue());
        obj->setProperty ("brightness", (double) brightness);
        obj->setProperty ("transientDensity", (double) transientDensity);
        obj->setProperty ("sampleRate", sampleRate);
        obj->setProperty ("bitDepth", bitDepth);
        obj->setProperty ("channels", channels);
        return juce::var (obj);
    }
};

//==============================================================================
/**
 * SampleDatabase - Thread-safe in-memory sample store with JSON cache
 *
 * Thread model:
 * - Scanner/Analyzer threads call addSample() / updateSample()
 * - UI thread calls getSamples() / getFilteredSamples()
 * - All access guarded by mutex
 */
class SampleDatabase
{
public:
    SampleDatabase() = default;

    //==========================================================================
    // Modifiers (called from background threads)

    void addSample (const SampleInfo& info)
    {
        std::lock_guard<std::mutex> lock (dbMutex);
        samples.push_back (info);
    }

    void updateSample (int index, const SampleInfo& info)
    {
        std::lock_guard<std::mutex> lock (dbMutex);
        if (index >= 0 && index < (int) samples.size())
            samples[(size_t) index] = info;
    }

    void clear()
    {
        std::lock_guard<std::mutex> lock (dbMutex);
        samples.clear();
    }

    //==========================================================================
    // Accessors (called from any thread)

    int getNumSamples() const
    {
        std::lock_guard<std::mutex> lock (dbMutex);
        return (int) samples.size();
    }

    SampleInfo getSample (int index) const
    {
        std::lock_guard<std::mutex> lock (dbMutex);
        if (index >= 0 && index < (int) samples.size())
            return samples[(size_t) index];
        return {};
    }

    std::vector<SampleInfo> getAllSamples() const
    {
        std::lock_guard<std::mutex> lock (dbMutex);
        return samples;
    }

    // Find sample by path, returns index or -1
    int findByPath (const juce::String& path) const
    {
        std::lock_guard<std::mutex> lock (dbMutex);
        for (int i = 0; i < (int) samples.size(); ++i)
            if (samples[(size_t) i].path == path)
                return i;
        return -1;
    }

    //==========================================================================
    // JSON cache persistence

    bool saveToFile (const juce::File& file) const
    {
        std::lock_guard<std::mutex> lock (dbMutex);

        juce::Array<juce::var> arr;
        for (const auto& s : samples)
            arr.add (s.toVar());

        auto root = new juce::DynamicObject();
        root->setProperty ("version", 1);
        root->setProperty ("samples", arr);

        auto json = juce::JSON::toString (juce::var (root));
        return file.replaceWithText (json);
    }

    bool loadFromFile (const juce::File& file)
    {
        if (! file.existsAsFile())
            return false;

        auto parsed = juce::JSON::parse (file.loadFileAsString());
        if (parsed.isVoid())
            return false;

        auto* root = parsed.getDynamicObject();
        if (root == nullptr)
            return false;

        auto samplesArray = root->getProperty ("samples");
        if (! samplesArray.isArray())
            return false;

        std::lock_guard<std::mutex> lock (dbMutex);
        samples.clear();

        for (int i = 0; i < samplesArray.getArray()->size(); ++i)
            samples.push_back (SampleInfo::fromVar ((*samplesArray.getArray())[i]));

        return true;
    }

    //==========================================================================
    // Convert entire database to JS array for WebView
    juce::String toJSArrayString() const
    {
        std::lock_guard<std::mutex> lock (dbMutex);

        juce::Array<juce::var> arr;
        for (const auto& s : samples)
            arr.add (s.toJSVar());

        return juce::JSON::toString (juce::var (arr), true);
    }

    // Convert a single sample to JS object string
    static juce::String sampleToJSString (const SampleInfo& info)
    {
        return juce::JSON::toString (info.toJSVar(), true);
    }

private:
    std::vector<SampleInfo> samples;
    mutable std::mutex dbMutex;
};
