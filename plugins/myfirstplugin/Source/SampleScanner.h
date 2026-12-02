#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "SampleDatabase.h"
#include "AudioAnalyzer.h"
#include <functional>

//==============================================================================
/**
 * SampleScanner - Background directory scanner and analysis coordinator
 *
 * 1. Recursively walks a directory for audio files
 * 2. Reads basic metadata (duration, sample rate, channels)
 * 3. Queues each file for analysis via AudioAnalyzer on thread pool
 * 4. Reports progress to callback (for WebView UI updates)
 *
 * Thread model:
 * - Scanner runs on its own juce::Thread
 * - Analysis jobs run on juce::ThreadPool workers
 * - Callbacks fire on background threads (use MessageManager for UI)
 */
class SampleScanner : public juce::Thread
{
public:
    //==========================================================================
    // Callback types
    using ProgressCallback = std::function<void (int filesFound, int filesAnalyzed, int totalFiles)>;
    using SampleReadyCallback = std::function<void (const SampleInfo& info, int index)>;
    using ScanCompleteCallback = std::function<void (int totalAnalyzed)>;

    //==========================================================================
    SampleScanner (SampleDatabase& db)
        : juce::Thread ("SampleScanner"),
          database (db),
          threadPool (4)  // 4 analysis workers
    {
        formatManager.registerBasicFormats();
    }

    ~SampleScanner() override
    {
        stopScan();
    }

    //==========================================================================
    // Configure callbacks
    void setProgressCallback (ProgressCallback cb)    { onProgress = std::move (cb); }
    void setSampleReadyCallback (SampleReadyCallback cb) { onSampleReady = std::move (cb); }
    void setScanCompleteCallback (ScanCompleteCallback cb) { onScanComplete = std::move (cb); }

    //==========================================================================
    // Start scanning a directory
    void startScan (const juce::File& directory)
    {
        if (isThreadRunning())
            stopScan();

        scanDirectory = directory;
        filesFound.store (0);
        filesAnalyzed.store (0);
        totalFiles.store (0);
        scanActive.store (true);

        startThread (juce::Thread::Priority::background);
    }

    // Stop scanning
    void stopScan()
    {
        scanActive.store (false);
        signalThreadShouldExit();
        threadPool.removeAllJobs (true, 5000);
        stopThread (5000);
    }

    bool isScanActive() const { return scanActive.load(); }
    int getFilesFound() const { return filesFound.load(); }
    int getFilesAnalyzed() const { return filesAnalyzed.load(); }
    int getTotalFiles() const { return totalFiles.load(); }

private:
    //==========================================================================
    void run() override
    {
        // Phase 1: Discover all audio files
        std::vector<juce::File> audioFiles;
        findAudioFiles (scanDirectory, audioFiles);

        if (threadShouldExit())
            return;

        totalFiles.store ((int) audioFiles.size());
        filesFound.store ((int) audioFiles.size());

        if (onProgress)
            onProgress (0, 0, (int) audioFiles.size());

        // Phase 2: Read basic metadata and queue analysis
        for (int i = 0; i < (int) audioFiles.size(); ++i)
        {
            if (threadShouldExit() || !scanActive.load())
                break;

            const auto& file = audioFiles[(size_t) i];

            // Check if already in database (from cache)
            int existing = database.findByPath (file.getFullPathName());
            if (existing >= 0)
            {
                auto existingInfo = database.getSample (existing);
                if (existingInfo.analyzed)
                {
                    filesAnalyzed.fetch_add (1);
                    if (onProgress)
                        onProgress (filesFound.load(), filesAnalyzed.load(), totalFiles.load());
                    continue;
                }
            }

            // Read basic file info
            SampleInfo basicInfo = readBasicInfo (file);
            if (basicInfo.sampleRate == 0)
                continue;

            // Add to database with basic info
            database.addSample (basicInfo);
            int dbIndex = database.getNumSamples() - 1;

            // Queue analysis job
            threadPool.addJob ([this, basicInfo, dbIndex]()
            {
                if (!scanActive.load())
                    return;

                AudioAnalyzer analyzer;
                SampleInfo analyzed = analyzer.analyze (basicInfo);

                database.updateSample (dbIndex, analyzed);

                filesAnalyzed.fetch_add (1);

                if (onSampleReady)
                    onSampleReady (analyzed, dbIndex);

                if (onProgress)
                    onProgress (filesFound.load(), filesAnalyzed.load(), totalFiles.load());

                // Check if all done
                if (filesAnalyzed.load() >= totalFiles.load())
                {
                    scanActive.store (false);
                    if (onScanComplete)
                        onScanComplete (filesAnalyzed.load());
                }
            });
        }

        // Wait for all analysis jobs to complete
        while (!threadShouldExit() && scanActive.load()
               && filesAnalyzed.load() < totalFiles.load())
        {
            juce::Thread::sleep (100);
        }
    }

    //==========================================================================
    void findAudioFiles (const juce::File& dir, std::vector<juce::File>& results)
    {
        if (threadShouldExit() || !scanActive.load())
            return;

        for (const auto& entry : juce::RangedDirectoryIterator (dir, false))
        {
            if (threadShouldExit() || !scanActive.load())
                return;

            const auto& file = entry.getFile();

            if (file.isDirectory())
            {
                findAudioFiles (file, results);
            }
            else if (isAudioFile (file))
            {
                results.push_back (file);
            }
        }
    }

    static bool isAudioFile (const juce::File& file)
    {
        auto ext = file.getFileExtension().toLowerCase();
        return ext == ".wav" || ext == ".aiff" || ext == ".aif"
            || ext == ".flac" || ext == ".mp3" || ext == ".ogg";
    }

    SampleInfo readBasicInfo (const juce::File& file)
    {
        SampleInfo info;
        info.path = file.getFullPathName();
        info.filename = file.getFileName();

        std::unique_ptr<juce::AudioFormatReader> reader (
            formatManager.createReaderFor (file));

        if (reader != nullptr)
        {
            info.duration = (double) reader->lengthInSamples / reader->sampleRate;
            info.sampleRate = (int) reader->sampleRate;
            info.channels = (int) reader->numChannels;
            info.bitDepth = (int) reader->bitsPerSample;
        }

        return info;
    }

    //==========================================================================
    SampleDatabase& database;
    juce::File scanDirectory;
    juce::AudioFormatManager formatManager;
    juce::ThreadPool threadPool;

    std::atomic<int> filesFound { 0 };
    std::atomic<int> filesAnalyzed { 0 };
    std::atomic<int> totalFiles { 0 };
    std::atomic<bool> scanActive { false };

    ProgressCallback onProgress;
    SampleReadyCallback onSampleReady;
    ScanCompleteCallback onScanComplete;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SampleScanner)
};
