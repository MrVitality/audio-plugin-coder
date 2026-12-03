// ManiaHostTest: loads the built Mania.vst3 like a DAW would (no editor), points it at a sample
// pack through its saved state, runs audio with a moving transport and checks what comes out.
//   ManiaHostTest <path to Mania.vst3> <pack folder or zip>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>

namespace
{
    struct TestPlayHead : juce::AudioPlayHead
    {
        double bpm = 126.0, ppq = 0.0;
        bool playing = true;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setBpm (bpm);
            p.setPpqPosition (ppq);
            p.setIsPlaying (playing);
            p.setTimeSignature (TimeSignature { 4, 4 });
            return p;
        }
    };

    int failures = 0;
    void check (bool ok, const juce::String& what)
    {
        std::printf ("  [%s] %s\n", ok ? " OK " : "FAIL", what.toRawUTF8());
        if (! ok) ++failures;
    }

    juce::MemoryBlock makeState (const juce::String& packPath)
    {
        juce::XmlElement root ("MANIA");
        auto* session = root.createNewChildElement ("SESSION");
        session->setAttribute ("name", "HostTest");
        session->setAttribute ("seed", "12345");
        session->createNewChildElement ("PACKS")->createNewChildElement ("PACK")->setAttribute ("path", packPath);
        auto* lanes = session->createNewChildElement ("LANES");
        for (auto* t : { "KICK", "BASS", "HATS", "CLAP", "PERC", "PERC", "TOPS", "LEAD", "VOCAL" })
        {
            auto* l = lanes->createNewChildElement ("LANE");
            l->setAttribute ("type", t);
            l->setAttribute ("loop", "");
            l->setAttribute ("cropStart", 0);
            l->setAttribute ("cropLen", 0);
            l->setAttribute ("nudge", 0);
        }
        juce::MemoryBlock pluginState;
        juce::AudioProcessor::copyXmlToBinary (root, pluginState);

        // JUCE's VST3 host wraps the plugin's own bytes (IComponent state) in a VST3PluginState XML.
        juce::XmlElement wrapper ("VST3PluginState");
        wrapper.createNewChildElement ("IComponent")->addTextElement (pluginState.toBase64Encoding());
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (wrapper, mb);
        return mb;
    }

    /** The plugin's own state XML (MANIA) out of the JUCE host's VST3PluginState wrapper. */
    std::unique_ptr<juce::XmlElement> unwrapState (const juce::MemoryBlock& hostState)
    {
        auto wrapper = juce::AudioProcessor::getXmlFromBinary (hostState.getData(), (int) hostState.getSize());
        if (wrapper == nullptr)
            return nullptr;
        auto* comp = wrapper->getChildByName ("IComponent");
        if (comp == nullptr)
            return nullptr;
        juce::MemoryBlock pluginState;
        if (! pluginState.fromBase64Encoding (comp->getAllSubText()))
            return nullptr;
        return juce::AudioProcessor::getXmlFromBinary (pluginState.getData(), (int) pluginState.getSize());
    }

    void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3)
    {
        std::printf ("usage: ManiaHostTest <Mania.vst3> <pack>\n");
        return 2;
    }

    const juce::String pluginPath (argv[1]), packPath (argv[2]);
    const int expectedLanes = argc > 3 ? juce::String (argv[3]).getIntValue() : 9;   // lanes the pack can fill
    constexpr double sr = 48000.0;
    constexpr int block = 512;

    juce::VST3PluginFormat vst3;
    juce::OwnedArray<juce::PluginDescription> types;
    vst3.findAllTypesForFile (types, pluginPath);
    check (types.size() == 1, "VST3 found: " + (types.isEmpty() ? juce::String ("none") : types[0]->name + " by " + types[0]->manufacturerName));
    if (types.isEmpty())
        return 1;
    check (types[0]->isInstrument, "registers as an instrument");

    juce::String error;
    auto plugin = vst3.createInstanceFromDescription (*types[0], sr, block, error);
    check (plugin != nullptr, "instance created " + error);
    if (plugin == nullptr)
        return 1;

    check (plugin->getParameters().size() >= 100 && plugin->getParameters().size() < 110,
           "parameters exposed: " + juce::String (plugin->getParameters().size()));
    check (plugin->getBusCount (false) == 10, "outputs: main mix + 9 lane outputs (" + juce::String (plugin->getBusCount (false)) + ")");
    check (plugin->getBus (false, 0)->isEnabled() && ! plugin->getBus (false, 1)->isEnabled(), "lane outputs off by default");

    TestPlayHead playHead;
    plugin->setPlayHead (&playHead);
    plugin->setPlayConfigDetails (0, 2, sr, block);
    plugin->prepareToPlay (sr, block);

    const auto state = makeState (packPath);
    plugin->setStateInformation (state.getData(), (int) state.getSize());

    juce::AudioBuffer<float> buffer (2, block);
    juce::MidiBuffer midi;
    bool sawNonFinite = false;
    auto runSeconds = [&] (double seconds, float& peak)
    {
        peak = 0.0f;
        const int blocks = (int) (seconds * sr / block);
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            plugin->processBlock (buffer, midi);
            peak = juce::jmax (peak, buffer.getMagnitude (0, 0, block), buffer.getMagnitude (1, 0, block));
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < block; ++i)
                    if (! std::isfinite (buffer.getSample (ch, i)))
                    {
                        if (! sawNonFinite)
                            std::printf ("    !! non-finite sample (block %d, ch %d, i %d)\n", b, ch, i);
                        sawNonFinite = true;
                    }
            if (playHead.playing)
                playHead.ppq += block * playHead.bpm / 60.0 / sr;
            if (b % 4 == 0)
                pump (1);
        }
    };

    // Scan + auto-spin + render happen in the background; keep audio and the message loop running.
    // Audio here runs faster than real time, so give the background threads real (wall-clock) time.
    float peak = 0.0f;
    const auto t0 = juce::Time::getMillisecondCounter();
    while (peak < 0.05f && juce::Time::getMillisecondCounter() - t0 < 30000)
    {
        pump (50);
        runSeconds (0.25, peak);
    }
    std::printf ("  (first sound after %.1f s)\n", (juce::Time::getMillisecondCounter() - t0) / 1000.0);
    check (peak > 0.05f, "pack scanned, spun and audible (peak " + juce::String (peak, 3) + ")");

    runSeconds (3.0, peak);
    check (peak > 0.1f && peak < 0.98f, "steady groove below the safety limiter ceiling (peak " + juce::String (peak, 3) + ")");

    // CPU: process 10 s of audio with every lane playing and compare to real time
    {
        const int blocks = (int) (10.0 * sr / block);
        const auto start = juce::Time::getHighResolutionTicks();
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            plugin->processBlock (buffer, midi);
            playHead.ppq += block * playHead.bpm / 60.0 / sr;
        }
        const double secs = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
        const double cpu = 100.0 * secs / 10.0;
        check (cpu < 5.0, "CPU with all lanes playing: " + juce::String (cpu, 2) + " % of one core (48 kHz, " + juce::String (block) + " samples)");
    }

    // Saved state names a loop on every lane
    {
        juce::MemoryBlock saved;
        plugin->getStateInformation (saved);
        auto xml = unwrapState (saved);
        check (xml != nullptr && xml->hasTagName ("MANIA"), "plugin state readable (MANIA)");
        int filled = 0;
        juce::StringArray names;
        if (xml != nullptr)
            if (auto* lanes = xml->getChildByName ("SESSION") != nullptr ? xml->getChildByName ("SESSION")->getChildByName ("LANES") : nullptr)
                for (auto* l : lanes->getChildIterator())
                {
                    const auto id = l->getStringAttribute ("loop");
                    filled += id.isNotEmpty() ? 1 : 0;
                    names.add (id.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("::", false, false));
                }
        check (filled == expectedLanes, "state has a loop on " + juce::String (expectedLanes) + " lanes (" + juce::String (filled) + ")");
        std::printf ("    lanes: %s\n", names.joinIntoString (", ").toRawUTF8());
    }

    // MIDI: C2 (48) toggles lane 1's mute; C1 (36) spins
    {
        auto laneNames = [&]
        {
            juce::MemoryBlock saved;
            plugin->getStateInformation (saved);
            juce::StringArray names;
            if (auto xml = unwrapState (saved))
                if (auto* sess = xml->getChildByName ("SESSION"))
                    if (auto* lanes = sess->getChildByName ("LANES"))
                        for (auto* l : lanes->getChildIterator())
                            names.add (l->getStringAttribute ("loop"));
            return names;
        };
        auto sendNote = [&] (int note)
        {
            midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
            buffer.clear();
            plugin->processBlock (buffer, midi);
            midi.clear();
            for (int k = 0; k < 10; ++k) { pump (20); runSeconds (0.05, peak); }
        };
        juce::AudioProcessorParameter* mute1 = nullptr;
        for (auto* prm : plugin->getParameters())
            if (prm->getName (32) == "L1 Mute")
                mute1 = prm;

        sendNote (48);
        check (mute1 != nullptr && mute1->getValue() > 0.5f, "MIDI C2 mutes lane 1");
        sendNote (48);
        check (mute1 != nullptr && mute1->getValue() < 0.5f, "MIDI C2 again unmutes lane 1");

        const auto before = laneNames();
        sendNote (36);
        const auto after = laneNames();
        int changedLanes = 0;
        for (int i = 0; i < juce::jmin (before.size(), after.size()); ++i)
            changedLanes += before[i] != after[i] ? 1 : 0;
        if (expectedLanes == 9)   // packs with one loop per type can only spin to the same loops
            check (changedLanes > 0, "MIDI C1 spins (" + juce::String (changedLanes) + " lanes changed)");
        juce::String windows;
        for (int k = 0; k < 20; ++k) { pump (50); runSeconds (0.25, peak); if (k >= 12) windows << juce::String (peak, 2) << " "; }
        std::printf ("    peaks after MIDI spin, still 126 BPM: %s\n", windows.toRawUTF8());
        check (peak <= 0.967f, "LIMIT keeps peaks at -0.3 dBFS (" + juce::String (peak, 3) + ")");
    }

    // Launch quantise (1 bar): a master stop mid-bar waits for the bar line; MIDI A2 on a later bar
    // line starts every lane on that exact sample.
    if (std::getenv ("SKIP_LAUNCH") == nullptr)
    {
        juce::AudioProcessorParameter *masterPlay = nullptr, *quant = nullptr;
        for (auto* prm : plugin->getParameters())
        {
            const auto name = prm->getName (64);
            if (name == "Master Start/Stop")   masterPlay = prm;
            if (name == "Start/Stop Quantise") quant = prm;
        }
        check (masterPlay != nullptr && quant != nullptr, "start / stop parameters exposed");
        if (masterPlay != nullptr && quant != nullptr)
        {
            quant->setValueNotifyingHost (2.0f / 4.0f);   // "1 Bar"
            const double bps = playHead.bpm / 60.0 / sr;
            const double rampBeats = 0.003 * playHead.bpm / 60.0;

            // Process until 'untilPpq', noting where the output is loud. 'noteAt' >= 0 puts a MIDI
            // A2 note-on on the exact sample of that beat position.
            auto record = [&] (double untilPpq, double& firstLoud, double& lastLoud, double noteAt)
            {
                firstLoud = lastLoud = -1.0;
                while (playHead.ppq < untilPpq)
                {
                    midi.clear();
                    if (noteAt >= 0.0)
                    {
                        const int k = (int) std::ceil ((noteAt - playHead.ppq) / bps - 1.0e-6);
                        if (k >= 0 && k < block)
                            midi.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), k);
                    }
                    buffer.clear();
                    plugin->processBlock (buffer, midi);
                    for (int i = 0; i < block; ++i)
                        if (std::abs (buffer.getSample (0, i)) > 1.0e-6f || std::abs (buffer.getSample (1, i)) > 1.0e-6f)
                        {
                            const double p = playHead.ppq + i * bps;
                            if (firstLoud < 0.0) firstLoud = p;
                            lastLoud = p;
                        }
                    playHead.ppq += block * bps;
                }
                midi.clear();
            };

            double first = 0.0, last = 0.0;
            playHead.ppq = 401.3;                  // jump to the middle of the bar 400..404
            record (401.8, first, last, -1.0);
            check (last > 401.7, "playing before the stop");

            masterPlay->setValueNotifyingHost (0.0f);   // master stop at ~401.8: due on 404
            record (407.0, first, last, -1.0);
            std::printf ("    master stop asked at beat 401.8, last sound at beat %.4f\n", last);
            check (last > 403.9 && last < 404.0 + rampBeats + 1.0e-3, "master stop waits for the bar line, then stops on it");

            record (409.0, first, last, 408.0);   // MIDI A2 exactly on bar line 408
            std::printf ("    MIDI A2 on beat 408.0000, first sound at beat %.4f\n", first);
            check (first >= 408.0 - 1.0e-9 && first < 408.0 + 1.0e-3, "MIDI A2 on the bar starts the lanes on that sample");

            for (int k = 0; k < 10; ++k) { pump (20); runSeconds (0.05, peak); }
            check (masterPlay->getValue() > 0.5f, "MIDI A2 switches the Master Start/Stop parameter back on");
        }
    }

    // Performance FX by MIDI (held notes): C4 stutter. Still sound while held; normal again after.
    if (std::getenv ("SKIP_FX") == nullptr)
    {
        midi.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 100), 0);
        runSeconds (1.0, peak);
        midi.clear();
        // (a repeated 16th can be a quiet one, so only "plays, below the ceiling" is checked)
        check (peak > 0.0f && peak < 0.99f, "MIDI C4 held: stutter plays (peak " + juce::String (peak, 3) + ")");
        midi.addEvent (juce::MidiMessage::noteOff (1, 72), 0);
        runSeconds (0.2, peak);
        midi.clear();
        runSeconds (1.0, peak);
        check (peak > 0.05f, "released: groove continues (peak " + juce::String (peak, 3) + ")");
    }

    // ENERGY at 0: only the kick lane remains (quieter, still sounding)
    if (std::getenv ("SKIP_ENERGY") == nullptr)
    {
        juce::AudioProcessorParameter* energy = nullptr;
        for (auto* p : plugin->getParameters())
            if (p->getName (32) == "Energy")
                energy = p;
        check (energy != nullptr, "Energy parameter");
        if (energy != nullptr)
        {
            float full = 0.0f, low = 0.0f;
            runSeconds (2.0, full);
            energy->setValueNotifyingHost (0.0f);
            runSeconds (0.2, low);
            runSeconds (2.0, low);
            if (expectedLanes == 9)
                check (low > 0.02f && low < full, "Energy 0: kick only (" + juce::String (low, 3) + " < " + juce::String (full, 3) + ")");
            else
                check (low < full, "Energy 0: quieter (" + juce::String (low, 3) + " < " + juce::String (full, 3) + ")");
            energy->setValueNotifyingHost (1.0f);
            runSeconds (0.2, low);
        }
    }

    // Tempo change: keeps playing, re-renders in the background (debounced 250 ms)
    playHead.bpm = 100.0;
    juce::String windows;
    float worst = 0.0f;
    for (int w = 0; w < 16; ++w)
    {
        runSeconds (0.25, peak);
        worst = juce::jmax (worst, peak);
        windows << juce::String (peak, 2) << " ";
        pump (100);
    }
    std::printf ("    peaks after tempo change (0.25 s windows): %s\n", windows.toRawUTF8());
    if (std::getenv ("DUMP_STATE") != nullptr)
    {
        juce::MemoryBlock saved;
        plugin->getStateInformation (saved);
        if (auto xml = unwrapState (saved))
            if (auto* sess = xml->getChildByName ("SESSION"))
                std::printf ("%s\n", sess->toString().toRawUTF8());
        for (auto* p : plugin->getParameters())
            if (std::abs (p->getValue() - p->getDefaultValue()) > 1e-4f)
                std::printf ("    param %s = %s\n", p->getName (32).toRawUTF8(), p->getCurrentValueAsText().toRawUTF8());
    }
    runSeconds (3.0, peak);
    check (peak > 0.1f, "tempo change 126 -> 100: still playing (peak " + juce::String (peak, 3) + ")");

    // Master volume parameter works
    for (auto* p : plugin->getParameters())
        if (p->getName (32) == "Master")
            p->setValueNotifyingHost (0.0f);   // -60 dB = silent
    runSeconds (0.2, peak);                     // let the 20 ms gain ramp finish
    runSeconds (1.0, peak);
    check (peak < 0.01f, "Master at -inf silences the output (peak " + juce::String (peak, 4) + ")");
    for (auto* p : plugin->getParameters())
        if (p->getName (32) == "Master")
            p->setValueNotifyingHost (p->getDefaultValue());

    // Transport stop -> silence (after a 10 ms fade)
    playHead.playing = false;
    runSeconds (0.1, peak);
    runSeconds (1.0, peak);
    check (peak < 1e-5f, "silent when the transport stops (peak " + juce::String (peak, 6) + ")");

    check (! sawNonFinite, "output always finite (no NaN / inf)");
    plugin->releaseResources();
    plugin.reset();
    std::printf ("\n%s: %d failure(s)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
