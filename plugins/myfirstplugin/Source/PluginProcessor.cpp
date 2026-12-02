#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
MyfirstpluginAudioProcessor::MyfirstpluginAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       ),
#else
    :
#endif
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    formatManager.registerBasicFormats();

    // Initialize scanner with callbacks
    scanner = std::make_unique<SampleScanner> (sampleDatabase);

    scanner->setProgressCallback ([this] (int found, int analyzed, int total)
    {
        scanFilesFound.store (found);
        scanFilesAnalyzed.store (analyzed);
        scanTotalFiles.store (total);
        scanProgressDirty.store (true);
        triggerAsyncUpdate();
    });

    scanner->setSampleReadyCallback ([this] (const SampleInfo& /*info*/, int /*index*/)
    {
        sampleReadyDirty.store (true);
        triggerAsyncUpdate();
    });

    scanner->setScanCompleteCallback ([this] (int /*total*/)
    {
        scanCompleteDirty.store (true);
        triggerAsyncUpdate();

        // Save cache to disk
        auto cacheFile = getCacheFile();
        sampleDatabase.saveToFile (cacheFile);
    });

    // Try loading cached database
    auto cacheFile = getCacheFile();
    if (cacheFile.existsAsFile())
        sampleDatabase.loadFromFile (cacheFile);
}

MyfirstpluginAudioProcessor::~MyfirstpluginAudioProcessor()
{
    if (scanner)
        scanner->stopScan();
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MyfirstpluginAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Output
    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "master_gain", 1 }, "Master Gain",
        juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "preview_gain", 1 }, "Preview Gain",
        juce::NormalisableRange<float> (-60.0f, 12.0f, 0.1f), 0.0f));

    // Stem levels
    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "stem_drums", 1 }, "Drums Level",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "stem_bass", 1 }, "Bass Level",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "stem_vocals", 1 }, "Vocals Level",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "stem_other", 1 }, "Other Level",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    // Warp
    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "warp_pitch", 1 }, "Pitch Shift",
        juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "warp_stretch", 1 }, "Time Stretch",
        juce::NormalisableRange<float> (0.25f, 4.0f, 0.01f, 0.5f), 1.0f));

    // Dirty
    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "dirty_amount", 1 }, "Dirty Mode",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "dirty_bits", 1 }, "Bit Depth",
        juce::NormalisableRange<float> (4.0f, 24.0f, 1.0f), 24.0f));

    return { params.begin(), params.end() };
}

//==============================================================================
const juce::String MyfirstpluginAudioProcessor::getName() const { return JucePlugin_Name; }
bool MyfirstpluginAudioProcessor::acceptsMidi() const { return false; }
bool MyfirstpluginAudioProcessor::producesMidi() const { return false; }
bool MyfirstpluginAudioProcessor::isMidiEffect() const { return false; }
double MyfirstpluginAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int MyfirstpluginAudioProcessor::getNumPrograms() { return 1; }
int MyfirstpluginAudioProcessor::getCurrentProgram() { return 0; }
void MyfirstpluginAudioProcessor::setCurrentProgram (int) {}
const juce::String MyfirstpluginAudioProcessor::getProgramName (int) { return {}; }
void MyfirstpluginAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void MyfirstpluginAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    currentSampleRate = sampleRate;

    warpEngine.prepare (sampleRate, samplesPerBlock);

    smoothedMasterGain.reset (sampleRate, 0.050);
    smoothedPreviewGain.reset (sampleRate, 0.050);
    smoothedDirtyAmount.reset (sampleRate, 0.020);
    smoothedDirtyBits.reset (sampleRate, 0.020);
    smoothedStemDrums.reset (sampleRate, 0.050);
    smoothedStemBass.reset (sampleRate, 0.050);
    smoothedStemVocals.reset (sampleRate, 0.050);
    smoothedStemOther.reset (sampleRate, 0.050);
    smoothedWarpPitch.reset (sampleRate, 0.020);
    smoothedWarpStretch.reset (sampleRate, 0.020);
}

void MyfirstpluginAudioProcessor::releaseResources()
{
}

bool MyfirstpluginAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;

    return true;
}

//==============================================================================
void MyfirstpluginAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                                  juce::MidiBuffer& /*midiMessages*/)
{
    juce::ScopedNoDenormals noDenormals;

    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();
    auto numSamples = buffer.getNumSamples();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    if (numSamples == 0)
        return;

    // Read parameters
    smoothedMasterGain.setTargetValue (juce::Decibels::decibelsToGain (
        apvts.getRawParameterValue ("master_gain")->load()));
    smoothedPreviewGain.setTargetValue (juce::Decibels::decibelsToGain (
        apvts.getRawParameterValue ("preview_gain")->load()));
    smoothedDirtyAmount.setTargetValue (apvts.getRawParameterValue ("dirty_amount")->load());
    smoothedDirtyBits.setTargetValue (apvts.getRawParameterValue ("dirty_bits")->load());
    smoothedStemDrums.setTargetValue (apvts.getRawParameterValue ("stem_drums")->load());
    smoothedStemBass.setTargetValue (apvts.getRawParameterValue ("stem_bass")->load());
    smoothedStemVocals.setTargetValue (apvts.getRawParameterValue ("stem_vocals")->load());
    smoothedStemOther.setTargetValue (apvts.getRawParameterValue ("stem_other")->load());

    // Check if stems are available and any stem level differs from 1.0
    bool useStemMix = stemsReady.load() && stemData.valid;

    // Clear buffer - we're a sample player, not a pass-through effect
    buffer.clear();

    // Read warp parameters
    float warpPitchSemitones = apvts.getRawParameterValue ("warp_pitch")->load();
    float warpStretchVal = apvts.getRawParameterValue ("warp_stretch")->load();
    smoothedWarpPitch.setTargetValue (warpPitchSemitones);
    smoothedWarpStretch.setTargetValue (warpStretchVal);

    // Determine if warp engine should be active
    bool useWarp = warpEnabled.load()
                   && (std::abs (warpPitchSemitones) > 0.05f
                       || std::abs (warpStretchVal - 1.0f) > 0.01f);

    // Preview Engine: Read from loaded sample
    if (playing.load() && sampleLoaded)
    {
        const juce::SpinLock::ScopedTryLockType lock (sampleLock);

        if (lock.isLocked() && sampleBuffer.getNumSamples() > 0)
        {
            const int64_t totalSamples = sampleBuffer.getNumSamples();
            const bool isReversed = reversed.load();
            const bool isLooping = looping.load();

            if (useWarp)
            {
                // === WARP ENGINE PATH ===
                float currentPitch = smoothedWarpPitch.getCurrentValue();
                float currentStretch = smoothedWarpStretch.getCurrentValue();
                warpEngine.setPitchShift (currentPitch);
                warpEngine.setTimeStretch (currentStretch);
                warpEngine.setReversed (isReversed);

                warpEngine.processBlock (buffer, numSamples, true, isLooping, totalSamples);

                // Apply preview gain and dirty processing to warp output
                for (int i = 0; i < numSamples; ++i)
                {
                    float previewGain = smoothedPreviewGain.getNextValue();
                    float dirtyAmt = smoothedDirtyAmount.getNextValue();
                    float dirtyBits = smoothedDirtyBits.getNextValue();

                    for (int ch = 0; ch < totalNumOutputChannels; ++ch)
                    {
                        float sample = buffer.getSample (ch, i) * previewGain;

                        if (dirtyAmt > 0.001f)
                        {
                            float crushed = processBitCrush (sample, dirtyBits);
                            float saturated = processSaturation (sample, dirtyAmt);
                            float dirty = crushed * 0.5f + saturated * 0.5f;
                            sample = sample * (1.0f - dirtyAmt) + dirty * dirtyAmt;
                        }

                        buffer.setSample (ch, i, sample);
                    }
                }

                // Update playhead from warp engine position
                double warpPos = warpEngine.getReadPosition();
                if (totalSamples > 0)
                    playheadNormalized.store ((float) (warpPos / (double) totalSamples));

                // Check if warp engine has reached end
                if (warpPos < 0 || warpPos >= (double) totalSamples)
                {
                    if (!isLooping)
                    {
                        playing.store (false);
                        isCurrentlyPlaying.store (false);
                    }
                }
            }
            else
            {
                // === STANDARD PLAYBACK PATH (with optional stem mixing) ===
                const int sampleChannels = sampleBuffer.getNumChannels();
                const int soloStem = stemSolo.load();

                for (int i = 0; i < numSamples; ++i)
                {
                    int64_t pos = playPosition.load();

                    if (pos < 0 || pos >= totalSamples)
                    {
                        if (isLooping)
                        {
                            pos = isReversed ? totalSamples - 1 : 0;
                            playPosition.store (pos);
                        }
                        else
                        {
                            playing.store (false);
                            isCurrentlyPlaying.store (false);
                            break;
                        }
                    }

                    float previewGain = smoothedPreviewGain.getNextValue();
                    float dirtyAmt = smoothedDirtyAmount.getNextValue();
                    float dirtyBits = smoothedDirtyBits.getNextValue();

                    for (int ch = 0; ch < totalNumOutputChannels; ++ch)
                    {
                        int srcCh = (ch < sampleChannels) ? ch : 0;
                        float sample = 0.0f;

                        if (useStemMix && (int) pos < stemData.drums.getNumSamples())
                        {
                            // Stem mixing path
                            int stemCh = (srcCh < stemData.drums.getNumChannels()) ? srcCh : 0;
                            float drumsGain  = smoothedStemDrums.getCurrentValue();
                            float bassGain   = smoothedStemBass.getCurrentValue();
                            float vocalsGain = smoothedStemVocals.getCurrentValue();
                            float otherGain  = smoothedStemOther.getCurrentValue();

                            if (soloStem > 0)
                            {
                                // Solo mode: only play soloed stem
                                switch (soloStem)
                                {
                                    case 1: sample = stemData.drums.getSample (stemCh, (int) pos); break;
                                    case 2: sample = stemData.bass.getSample (stemCh, (int) pos); break;
                                    case 3: sample = stemData.vocals.getSample (stemCh, (int) pos); break;
                                    case 4: sample = stemData.other.getSample (stemCh, (int) pos); break;
                                }
                            }
                            else
                            {
                                // Mix all stems with individual gains
                                sample = stemData.drums.getSample (stemCh, (int) pos) * drumsGain
                                       + stemData.bass.getSample (stemCh, (int) pos) * bassGain
                                       + stemData.vocals.getSample (stemCh, (int) pos) * vocalsGain
                                       + stemData.other.getSample (stemCh, (int) pos) * otherGain;
                            }
                        }
                        else
                        {
                            // Direct playback (no stems)
                            sample = sampleBuffer.getSample (srcCh, (int) pos);
                        }

                        sample *= previewGain;

                        if (dirtyAmt > 0.001f)
                        {
                            float crushed = processBitCrush (sample, dirtyBits);
                            float saturated = processSaturation (sample, dirtyAmt);
                            float dirty = crushed * 0.5f + saturated * 0.5f;
                            sample = sample * (1.0f - dirtyAmt) + dirty * dirtyAmt;
                        }

                        buffer.addSample (ch, i, sample);
                    }

                    // Advance smoothed stem values
                    smoothedStemDrums.getNextValue();
                    smoothedStemBass.getNextValue();
                    smoothedStemVocals.getNextValue();
                    smoothedStemOther.getNextValue();

                    if (isReversed)
                        playPosition.store (pos - 1);
                    else
                        playPosition.store (pos + 1);
                }

                int64_t currentPos = playPosition.load();
                if (totalSamples > 0)
                    playheadNormalized.store ((float) currentPos / (float) totalSamples);
            }
        }
    }

    // Apply master gain
    float masterGainStart = smoothedMasterGain.getCurrentValue();
    smoothedMasterGain.skip (numSamples);
    float masterGainEnd = smoothedMasterGain.getCurrentValue();
    buffer.applyGainRamp (0, numSamples, masterGainStart, masterGainEnd);

    // Peak metering
    float peak = 0.0f;
    for (int ch = 0; ch < totalNumOutputChannels; ++ch)
        peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, numSamples));
    outputPeakLevel.store (peak);
}

//==============================================================================
// Dirty Engine
//==============================================================================

float MyfirstpluginAudioProcessor::processBitCrush (float sample, float bits)
{
    if (bits >= 24.0f)
        return sample;

    float levels = std::pow (2.0f, bits);
    return std::round (sample * levels) / levels;
}

float MyfirstpluginAudioProcessor::processSaturation (float sample, float amount)
{
    float drive = 1.0f + amount * 10.0f;
    return std::tanh (sample * drive) / std::tanh (drive);
}

//==============================================================================
// Preview Engine - Public Interface
//==============================================================================

void MyfirstpluginAudioProcessor::loadSampleFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return;

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));

    if (reader == nullptr)
        return;

    juce::AudioBuffer<float> newBuffer ((int) reader->numChannels,
                                         (int) reader->lengthInSamples);
    reader->read (&newBuffer, 0, (int) reader->lengthInSamples, 0, true, true);

    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        sampleBuffer = std::move (newBuffer);
        sampleLength = sampleBuffer.getNumSamples();
        sampleLoaded = true;
    }

    loadedSampleDuration.store ((double) sampleLength / reader->sampleRate);
    loadedSampleRate.store ((int) reader->sampleRate);
    loadedChannels.store ((int) reader->numChannels);

    // Set warp engine source buffer and reset
    warpEngine.setSourceBuffer (&sampleBuffer);

    playPosition.store (0);
    playheadNormalized.store (0.0f);
}

void MyfirstpluginAudioProcessor::startPlayback()
{
    if (sampleLoaded)
    {
        playing.store (true);
        isCurrentlyPlaying.store (true);
    }
}

void MyfirstpluginAudioProcessor::stopPlayback()
{
    playing.store (false);
    isCurrentlyPlaying.store (false);
    playPosition.store (0);
    playheadNormalized.store (0.0f);
}

void MyfirstpluginAudioProcessor::setPlayheadPosition (double normalizedPosition)
{
    if (sampleLength > 0)
    {
        int64_t newPos = (int64_t) (normalizedPosition * (double) sampleLength);
        playPosition.store (juce::jlimit ((int64_t) 0, sampleLength - 1, newPos));
    }
}

void MyfirstpluginAudioProcessor::setLooping (bool shouldLoop)
{
    looping.store (shouldLoop);
}

void MyfirstpluginAudioProcessor::setReverse (bool shouldReverse)
{
    reversed.store (shouldReverse);
}

//==============================================================================
// Scanner & Analyzer
//==============================================================================

void MyfirstpluginAudioProcessor::startScan (const juce::String& directoryPath)
{
    juce::File dir (directoryPath);
    if (! dir.isDirectory())
        return;

    sampleDatabase.clear();
    scanner->startScan (dir);
}

void MyfirstpluginAudioProcessor::stopScan()
{
    if (scanner)
        scanner->stopScan();
}

bool MyfirstpluginAudioProcessor::isScanActive() const
{
    return scanner && scanner->isScanActive();
}

std::vector<float> MyfirstpluginAudioProcessor::getWaveformPeaks (int numPoints) const
{
    std::vector<float> peaks ((size_t) numPoints, 0.0f);

    const juce::SpinLock::ScopedTryLockType lock (sampleLock);
    if (!lock.isLocked() || !sampleLoaded || sampleBuffer.getNumSamples() == 0)
        return peaks;

    const int totalSamples = sampleBuffer.getNumSamples();
    const float samplesPerPoint = (float) totalSamples / (float) numPoints;

    for (int i = 0; i < numPoints; ++i)
    {
        int start = (int) ((float) i * samplesPerPoint);
        int end = (int) ((float) (i + 1) * samplesPerPoint);
        end = juce::jmin (end, totalSamples);

        float maxVal = 0.0f;
        for (int s = start; s < end; ++s)
        {
            for (int ch = 0; ch < sampleBuffer.getNumChannels(); ++ch)
            {
                float abs = std::abs (sampleBuffer.getSample (ch, s));
                if (abs > maxVal) maxVal = abs;
            }
        }
        peaks[(size_t) i] = maxVal;
    }

    return peaks;
}

//==============================================================================
// Warp Engine - Public Interface
//==============================================================================

void MyfirstpluginAudioProcessor::setWarpMode (int modeIndex)
{
    switch (modeIndex)
    {
        case 0:  warpEngine.setMode (WarpEngine::Mode::Repitch);   break;
        case 1:  warpEngine.setMode (WarpEngine::Mode::Granular);  break;
        case 2:  warpEngine.setMode (WarpEngine::Mode::Elastique); break;
        default: warpEngine.setMode (WarpEngine::Mode::Repitch);   break;
    }
}

void MyfirstpluginAudioProcessor::generateTransientSlices (float sensitivity)
{
    const juce::SpinLock::ScopedTryLockType lock (sampleLock);
    if (lock.isLocked() && sampleLoaded && sampleBuffer.getNumSamples() > 0)
    {
        // Use mono mix (channel 0) for transient detection
        warpEngine.generateTransientSlices (
            sampleBuffer.getReadPointer (0),
            sampleBuffer.getNumSamples(),
            juce::jlimit (0.0f, 1.0f, sensitivity));
    }
}

void MyfirstpluginAudioProcessor::generateGridSlices (double bpm, int division)
{
    const juce::SpinLock::ScopedTryLockType lock (sampleLock);
    if (lock.isLocked() && sampleLoaded && sampleBuffer.getNumSamples() > 0)
    {
        warpEngine.generateGridSlices (sampleBuffer.getNumSamples(), bpm, division);
    }
}

void MyfirstpluginAudioProcessor::clearSlices()
{
    warpEngine.clearSlices();
}

std::vector<int64_t> MyfirstpluginAudioProcessor::getSliceMarkers() const
{
    return std::vector<int64_t> (warpEngine.getSliceMarkers().begin(),
                                  warpEngine.getSliceMarkers().end());
}

//==============================================================================
// Stem Separator
//==============================================================================

void MyfirstpluginAudioProcessor::startStemSeparation()
{
    if (stemSeparationRunning.load() || !sampleLoaded)
        return;

    stemSeparationRunning.store (true);
    stemSeparationProgress.store (0.0f);
    stemsReady.store (false);

    // Run separation on a background thread via juce::Thread::launch
    juce::Thread::launch ([this]()
    {
        StemSeparator::StemBuffers newStems;

        {
            const juce::SpinLock::ScopedTryLockType lock (sampleLock);
            if (!lock.isLocked() || !sampleLoaded)
            {
                stemSeparationRunning.store (false);
                return;
            }

            bool success = stemSeparator.separate (
                sampleBuffer, currentSampleRate, newStems,
                [this] (float progress)
                {
                    stemSeparationProgress.store (progress);
                    triggerAsyncUpdate();
                });

            if (!success)
            {
                stemSeparationRunning.store (false);
                return;
            }
        }

        // Store results
        {
            const juce::SpinLock::ScopedLockType stemWriteLock (stemLock);
            stemData = std::move (newStems);
        }

        stemsReady.store (true);
        stemSeparationRunning.store (false);
        stemSeparationProgress.store (1.0f);
        triggerAsyncUpdate();
    });
}

//==============================================================================
void MyfirstpluginAudioProcessor::handleAsyncUpdate()
{
    if (onScanUpdate)
        onScanUpdate();
}

juce::File MyfirstpluginAudioProcessor::getCacheFile() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("myfirstplugin")
        .getChildFile ("sample_cache.json");
}

//==============================================================================
juce::AudioProcessorEditor* MyfirstpluginAudioProcessor::createEditor()
{
    return new MyfirstpluginAudioProcessorEditor (*this);
}

bool MyfirstpluginAudioProcessor::hasEditor() const { return true; }

//==============================================================================
void MyfirstpluginAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void MyfirstpluginAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));

    if (xmlState.get() != nullptr)
        if (xmlState->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MyfirstpluginAudioProcessor();
}
