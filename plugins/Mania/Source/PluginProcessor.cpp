#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ParameterIDs.hpp"
#include "Parameters.h"

//==============================================================================
ManiaAudioProcessor::ManiaAudioProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, &undoManager, "ManiaState", createParameterLayout())
{
    namespace ID = ParameterIDs;
    for (int i = 0; i < mania::numLanes; ++i)
    {
        auto& lp = laneParams[(size_t) i];
        lp.vol    = apvts.getRawParameterValue (ID::lane (i, ID::laneVol));
        lp.pan    = apvts.getRawParameterValue (ID::lane (i, ID::lanePan));
        lp.filter = apvts.getRawParameterValue (ID::lane (i, ID::laneFilter));
        lp.mute   = apvts.getRawParameterValue (ID::lane (i, ID::laneMute));
        lp.solo   = apvts.getRawParameterValue (ID::lane (i, ID::laneSolo));
        lp.swing  = apvts.getRawParameterValue (ID::lane (i, ID::laneSwing));
        lp.chop   = apvts.getRawParameterValue (ID::lane (i, ID::laneChop));
        lp.verb   = apvts.getRawParameterValue (ID::lane (i, ID::laneVerb));
        lp.delay  = apvts.getRawParameterValue (ID::lane (i, ID::laneDelay));
    }
    masterVolParam  = apvts.getRawParameterValue (ID::masterVol);
    limiterParam    = apvts.getRawParameterValue (ID::limiterOn);
    transientsParam = apvts.getRawParameterValue (ID::transients);
    trimParam       = apvts.getRawParameterValue (ID::trim);
    fillEveryParam  = apvts.getRawParameterValue (ID::fillEvery);
    fillStyleParam  = apvts.getRawParameterValue (ID::fillStyle);
    energyParam     = apvts.getRawParameterValue (ID::energy);
    launchQParam    = apvts.getRawParameterValue (ID::launchQ);
    masterPlayParam = apvts.getRawParameterValue (ID::masterPlay);

    session = std::make_unique<mania::ManiaSession> (apvts, undoManager, lanePlayers);
}

juce::AudioProcessor::BusesProperties ManiaAudioProcessor::makeBuses()
{
    // Main stereo mix, plus one optional stereo output per lane (multi-out: off until the host enables it
    // AND the lane's OWN OUT is switched on).
    auto buses = BusesProperties().withOutput ("Mix", juce::AudioChannelSet::stereo(), true);
    for (int i = 0; i < mania::numLanes; ++i)
        buses = buses.withOutput ("Lane " + juce::String (i + 1), juce::AudioChannelSet::stereo(), false);
    return buses;
}

ManiaAudioProcessor::~ManiaAudioProcessor()
{
    session.reset();   // stops render jobs before the players go away
}

juce::AudioProcessorValueTreeState::ParameterLayout ManiaAudioProcessor::createParameterLayout()
{
    return mania::createParameterLayout();
}

//==============================================================================
void ManiaAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    for (auto& p : lanePlayers)
        p.prepare (sampleRate, samplesPerBlock);

    limiter.prepare (sampleRate);

    const int block = juce::jmax (32, samplesPerBlock);
    laneScratch.setSize (2, block);
    reverbBus.setSize (2, block);
    delayBus.setSize (2, block);
    sendFx.prepare (sampleRate, block);
    performanceFx.prepare (sampleRate, block);

    masterGain.reset (sampleRate, 0.02);
    masterGain.setCurrentAndTargetValue (0.5f * juce::Decibels::decibelsToGain (masterVolParam->load(), -59.9f));
    session->setHostFormat (hostInfo.bpm.load(), sampleRate);
}

bool ManiaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.inputBuses.isEmpty() && layouts.getMainInputChannelSet() != juce::AudioChannelSet::disabled())
        return false;
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        const auto& set = layouts.outputBuses.getReference (i);
        if (set != juce::AudioChannelSet::stereo() && set != juce::AudioChannelSet::disabled())
            return false;
    }
    return true;
}

void ManiaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0)
    {
        midi.clear();
        return;
    }

    // ---- Transport: follow the host; without one (standalone) run our own clock -------------
    double bpm = hostInfo.bpm.load (std::memory_order_relaxed);
    bool playing = true;
    double ppq = internalPpq;
    bool hostTransport = false;

    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            if (const auto b = pos->getBpm(); b && *b > 0.0)
                bpm = *b;
            if (const auto p = pos->getPpqPosition())
            {
                ppq = *p;
                playing = pos->getIsPlaying();
                hostTransport = true;
            }
        }
    }

    // PREVIEW: host stopped -> play on our own clock (from bar 1 each time it's switched on).
    bool previewing = false;
    if (hostTransport && ! playing && preview.load())
    {
        if (restartPreview.exchange (false))
            internalPpq = 0.0;
        ppq = internalPpq;
        playing = true;
        previewing = true;
    }

    const double beatsPerSample = bpm / 60.0 / currentSampleRate;
    if (! hostTransport || previewing)
        internalPpq += numSamples * beatsPerSample;

    hostInfo.bpm.store (bpm, std::memory_order_relaxed);
    hostInfo.ppq.store (ppq, std::memory_order_relaxed);
    hostInfo.playing.store (playing, std::memory_order_relaxed);
    hostInfo.previewing.store (previewing, std::memory_order_relaxed);
    session->setHostFormat (bpm, currentSampleRate);

    // ---- Launch quantise: lanes start / stop on the grid --------------------------------------
    const double grid = launchGridBeats (juce::roundToInt (launchQParam->load()));
    if (! launchReady)
    {
        bool anySolo = false;
        for (int i = 0; i < mania::numLanes; ++i)
        {
            lastMuteParam[(size_t) i] = laneParams[(size_t) i].mute->load();
            muteState[(size_t) i] = lastMuteParam[(size_t) i] > 0.5f;
            anySolo = anySolo || laneParams[(size_t) i].solo->load() > 0.5f;
        }
        lastMasterParam = masterPlayParam->load();
        masterState = lastMasterParam > 0.5f;
        for (int i = 0; i < mania::numLanes; ++i)
            launch.reset (i, laneTarget (i, anySolo));
        launch.reset (masterChannel, masterState);
        launchReady = true;
    }
    else if (playing && wasPlaying && std::abs (ppq - expectedPpq) > 0.25)
    {
        launch.rebase (ppq, grid);   // loop brace / relocate: wait for the next line from here
    }
    if (! playing)
        launch.settle();
    wasPlaying = playing;
    expectedPpq = ppq + numSamples * beatsPerSample;

    // ---- MIDI. Start / stop notes are scheduled at their own position, so a note on the bar
    // line starts or stops the lane on that bar (the parameter catches up on the message thread).
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        const int note = msg.getNoteNumber();
        const bool fxNote = note >= midiFxFirst && note < midiFxFirst + mania::PerformanceFX::numModes;
        if (msg.isNoteOn())
        {
            if (fxNote)
            {
                performanceFx.setHeld (note - midiFxFirst, true);     // held: real time, no delay
                continue;
            }
            const bool muteNote = note >= mania::midiMuteFirst && note < mania::midiMuteFirst + mania::numLanes;
            if (muteNote || note == mania::midiMasterPlay)
            {
                updateLaunchTargets (ppq, grid, playing);   // pick up any earlier parameter change first
                if (muteNote)
                    muteState[(size_t) (note - mania::midiMuteFirst)] = ! muteState[(size_t) (note - mania::midiMuteFirst)];
                else
                    masterState = ! masterState;
                updateLaunchTargets (ppq + juce::jlimit (0, numSamples, meta.samplePosition) * beatsPerSample, grid, playing);
            }
            session->queueMidiNote (note);
        }
        else if (msg.isNoteOff() && fxNote)
        {
            performanceFx.setHeld (note - midiFxFirst, false);
        }
    }
    midi.clear();

    // ---- Lanes, in chunks no bigger than the scratch buffers, split where a lane starts / stops ----
    const int chunk = laneScratch.getNumSamples();
    for (int start = 0; start < numSamples;)
    {
        int n = juce::jmin (chunk, numSamples - start);
        const double chunkPpq = ppq + start * beatsPerSample;
        updateLaunchTargets (chunkPpq, grid, playing);
        launch.advance (chunkPpq);

        double next = 0.0;
        if (playing && launch.nextSwitch (chunkPpq, chunkPpq + n * beatsPerSample, next))
        {
            const int k = (int) std::ceil ((next - chunkPpq) / beatsPerSample - 1.0e-6);
            if (k > 0 && k < n)
                n = k;
        }

        renderChunk (buffer, start, n, { playing, chunkPpq, beatsPerSample });
        start += n;
    }

    juce::uint32 playingBits = 0, waitingBits = 0;
    for (int i = 0; i <= mania::numLanes; ++i)
    {
        if (launch.isOn (i))      playingBits |= 1u << i;
        if (launch.isPending (i)) waitingBits |= 1u << i;
    }
    launchPlayingBits.store (playingBits, std::memory_order_relaxed);
    launchWaitingBits.store (waitingBits, std::memory_order_relaxed);

    // ---- Main mix: performance FX, master, safety limiter ------------------------------------
    auto main = getBusBuffer (buffer, false, 0);
    performanceFx.process (main, numSamples, 1.0 / beatsPerSample);

    // Nine full-scale loops summed would sit on the limiter, so the mix bus gets 6 dB of headroom.
    constexpr float mixHeadroom = 0.5f;
    masterGain.setTargetValue (mixHeadroom * juce::Decibels::decibelsToGain (masterVolParam->load(), -59.9f));
    masterGain.applyGain (main, numSamples);

    if (limiterParam->load() > 0.5f)
        limiter.process (main, numSamples);
    else
        limiter.reset();

    const float pl = main.getMagnitude (0, 0, numSamples), pr = main.getMagnitude (1, 0, numSamples);
    if (pl > masterPeakL.load()) masterPeakL.store (pl);
    if (pr > masterPeakR.load()) masterPeakR.store (pr);
}

void ManiaAudioProcessor::renderChunk (juce::AudioBuffer<float>& buffer, int start, int n, const mania::Transport& transport)
{
    const int transients = juce::roundToInt (transientsParam->load());
    const float trim = trimParam->load();
    static constexpr int fillBars[] = { 0, 4, 8 };
    const int fillEvery = fillBars[juce::jlimit (0, 2, juce::roundToInt (fillEveryParam->load()))];
    const int fillStyle = juce::jlimit (0, 2, juce::roundToInt (fillStyleParam->load()));
    const float energy = energyParam->load();

    auto main = getBusBuffer (buffer, false, 0);
    reverbBus.clear (0, n);
    delayBus.clear (0, n);
    bool anySend = false;

    for (int i = 0; i < mania::numLanes; ++i)
    {
        const auto& lp = laneParams[(size_t) i];
        mania::LaneControls c;
        c.gainDb = lp.vol->load();
        c.pan = lp.pan->load();
        c.filter = lp.filter->load();
        c.audible = launch.isOn (i);   // mute / solo / master, after launch quantise
        c.transients = transients;
        c.trim = trim;
        c.swing = lp.swing->load() / 100.0f;
        c.fillEvery = fillEvery;
        c.fillStyle = fillStyle;
        c.chop = lp.chop->load() / 100.0f;
        c.energy = energy;

        auto& player = lanePlayers[(size_t) i];
        laneScratch.clear (0, n);
        player.process (laneScratch, 0, n, transport, c);

        // OWN OUT: the lane's own output when the host has it enabled, else the main mix.
        auto* dest = &main;
        juce::AudioBuffer<float> own;
        const int bus = i + 1;
        if (player.hasOwnOutput() && bus < getBusCount (false))
            if (auto* b = getBus (false, bus); b != nullptr && b->isEnabled() && b->getNumberOfChannels() == 2)
            {
                own = getBusBuffer (buffer, false, bus);
                dest = &own;
            }
        for (int ch = 0; ch < 2; ++ch)
            dest->addFrom (ch, start, laneScratch, ch, 0, n);

        // Sends (post fader, pan and ENERGY)
        const float verb = lp.verb->load() / 100.0f, delay = lp.delay->load() / 100.0f;
        for (int ch = 0; ch < 2; ++ch)
        {
            if (verb > 0.0f)  reverbBus.addFrom (ch, 0, laneScratch, ch, 0, n, verb);
            if (delay > 0.0f) delayBus.addFrom (ch, 0, laneScratch, ch, 0, n, delay);
        }
        anySend = anySend || verb > 0.0f || delay > 0.0f;
    }

    // Returns into the main mix. Keep running for a while after the sends stop so tails ring out.
    if (anySend)
        fxTailSamples = (int) (currentSampleRate * 8.0);
    if (fxTailSamples > 0)
    {
        sendFx.process (reverbBus, delayBus, main, start, n, 1.0 / transport.beatsPerSample);
        fxTailSamples -= n;
    }
}

//==============================================================================
bool ManiaAudioProcessor::laneTarget (int i, bool anySolo) const noexcept
{
    return masterState && ! muteState[(size_t) i]
        && (! anySolo || laneParams[(size_t) i].solo->load() > 0.5f);
}

void ManiaAudioProcessor::updateLaunchTargets (double ppq, double grid, bool playing)
{
    // A parameter edge (UI click, automation, the echo of a MIDI toggle) sets the state. The echo
    // of a MIDI toggle matches what the audio thread already did, so it changes nothing.
    bool anySolo = false;
    for (int i = 0; i < mania::numLanes; ++i)
    {
        const auto& lp = laneParams[(size_t) i];
        const float m = lp.mute->load();
        if (m != lastMuteParam[(size_t) i])
        {
            lastMuteParam[(size_t) i] = m;
            muteState[(size_t) i] = m > 0.5f;
        }
        anySolo = anySolo || lp.solo->load() > 0.5f;
    }
    if (const float mp = masterPlayParam->load(); mp != lastMasterParam)
    {
        lastMasterParam = mp;
        masterState = mp > 0.5f;
    }

    for (int i = 0; i < mania::numLanes; ++i)
        launch.request (i, laneTarget (i, anySolo), ppq, grid, playing);
    launch.request (masterChannel, masterState, ppq, grid, playing);
}

//==============================================================================
juce::AudioProcessorEditor* ManiaAudioProcessor::createEditor()
{
    return new ManiaAudioProcessorEditor (*this);
}

void ManiaAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Parameters + session (packs, lanes, crop/nudge, seed). Must run on the message thread.
    if (auto xml = session->createStateXml())
        copyXmlToBinary (*xml, destData);
}

void ManiaAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::shared_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes).release());
    if (xml == nullptr)
        return;

    if (juce::MessageManager::existsAndIsCurrentThread())
        session->restoreStateXml (*xml);
    else
        juce::MessageManager::callAsync ([this, xml] { session->restoreStateXml (*xml); });
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ManiaAudioProcessor();
}
