#include "TestHelpers.h"
#include "Parameters.h"
#include "ParameterIDs.hpp"
#include "session/ManiaSession.h"

using namespace mania;

namespace
{
    /** Minimal processor that owns the real parameter layout (no editor). */
    struct TestProcessor : juce::AudioProcessor
    {
        juce::UndoManager um;
        juce::AudioProcessorValueTreeState apvts { *this, &um, "ManiaState", createParameterLayout() };

        TestProcessor() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true)) {}
        const juce::String getName() const override { return "Test"; }
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        using AudioProcessor::processBlock;
        double getTailLengthSeconds() const override { return 0; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}

        void setParam (const juce::String& id, float value)
        {
            auto* p = apvts.getParameter (id);
            p->setValueNotifyingHost (p->convertTo0to1 (value));
        }
    };

    bool pumpUntil (std::function<bool()> done, int timeoutMs = 20000)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
        while (juce::Time::getMillisecondCounter() < end)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            if (done())
                return true;
        }
        return done();
    }

    juce::var laneJson (ManiaSession& s, int i) { return s.getLanesJson()[i]; }
    juce::String loopName (ManiaSession& s, int i)
    {
        auto loop = laneJson (s, i)["loop"];
        return loop.isObject() ? loop["name"].toString() : juce::String();
    }
}

class SessionTests : public juce::UnitTest
{
public:
    SessionTests() : juce::UnitTest ("Session", "Mania") {}

    juce::File dir;

    void initialise() override
    {
        dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ManiaSessionTests");
        dir.deleteRecursively();
        const double sr = 44100;
        auto write = [&] (const char* fileName, double bpm, int bars, float tone = 0.0f)
        {
            test::writeWav (dir.getChildFile ("Pack A").getChildFile (fileName), test::makeClickLoop (sr, bpm, bars, tone), sr);
        };
        write ("Kick_126_Loop_01.wav", 126, 2);
        write ("Kick_124_Loop_02.wav", 124, 1);
        write ("Bass_126_Am_01.wav", 126, 2, 110);
        write ("Bass_126_G#m_02.wav", 126, 2, 104);
        write ("Bass_126_Dm_03.wav", 126, 2, 147);      // out of reach of A minor
        write ("HiHat_126_01.wav", 126, 1);
        write ("Clap_126_01.wav", 126, 1);
        write ("Perc_126_01.wav", 126, 1);
        write ("Perc_Conga_126_02.wav", 126, 2);
        write ("Perc_Bongo_126_F#_03.wav", 126, 1, 185);
        write ("TopLoop_126_01.wav", 126, 2);
        write ("Lead_Chords_126_Am_01.wav", 126, 4, 220);
        write ("Vocal_Chant_126_01.wav", 126, 2, 300);
        write ("Kick_One_Shot.wav", 126, 1);
    }

    void shutdown() override { dir.deleteRecursively(); }

    void runTest() override
    {
        juce::SharedResourcePointer<LoopRatings> ratingsStore;
        ratingsStore->setFile (dir.getChildFile ("LoopRatings.xml"));   // keep the user's real ratings untouched

        TestProcessor proc;
        std::array<LanePlayer, numLanes> players;
        for (auto& p : players) p.prepare (48000, 512);
        auto session = std::make_unique<ManiaSession> (proc.apvts, proc.um, players);
        auto& s = *session;
        s.setHostFormat (124.0, 48000.0);

        auto renderedAll = [&]
        {
            if (! s.isRenderingIdle() || s.getLibrary().isScanning()) return false;
            for (int i = 0; i < numLanes; ++i)
            {
                const auto l = laneJson (s, i);
                if (l["rendering"]) return false;
                if (l["loop"].isObject() && l["loop"]["peaks"].size() != 512) return false;
            }
            return true;
        };

        //==========================================================================
        beginTest ("Add pack -> scan -> auto-spin fills all nine lanes");
        s.addPack (dir.getChildFile ("Pack A"));
        expect (pumpUntil ([&] { return loopName (s, 0).isNotEmpty() && renderedAll(); }), "lanes filled and rendered");
        expectEquals ((int) s.getSessionJson()["loops"], 13, "13 loops (one-shot skipped)");
        for (int i = 0; i < numLanes; ++i)
            expect (loopName (s, i).isNotEmpty(), "lane " + juce::String (i + 1) + " has a loop");
        expect (loopName (s, 4) != loopName (s, 5), "PERC 1 and PERC 2 get different loops");
        expect (loopName (s, 0).startsWith ("Kick"));
        expect (loopName (s, 8).startsWith ("Vocal"));
        expect (laneJson (s, 0)["loop"]["peaks"].size() == 512, "peaks for the UI");

        beginTest ("KEY: bass picks an in-reach loop and is retuned into A minor");
        {
            auto bass = laneJson (s, 1)["loop"];
            expect (bass["name"].toString() != "Bass_126_Dm_03.wav", "Dm is out of reach");
            if (bass["name"].toString() == "Bass_126_G#m_02.wav")
                expectEquals (bass["retuneText"].toString(), juce::String ("Am"));
        }

        //==========================================================================
        beginTest ("Playback: lanes make sound at the host tempo");
        {
            juce::AudioBuffer<float> out (2, 512);
            Transport t { true, 0.0, 124.0 / 60.0 / 48000.0 };
            LaneControls c;
            float peak = 0.0f;
            for (int blk = 0; blk < 200; ++blk)
            {
                out.clear();
                for (auto& p : players) p.process (out, 0, 512, t, c);
                peak = juce::jmax (peak, out.getMagnitude (0, 512));
                t.ppq += 512 * t.beatsPerSample;
            }
            expect (peak > 0.3f, "audible groove, peak " + juce::String (peak));
        }

        //==========================================================================
        beginTest ("LOCK + SPIN + UNDO / REDO");
        {
            proc.setParam (ParameterIDs::lane (0, ParameterIDs::laneLock), 1.0f);
            // The APVTS writes parameter changes into the undo history on its own timer; let that
            // happen before the spin so undo / redo below only involve the spin.
            pumpUntil ([] { return false; }, 300);
            proc.um.clearUndoHistory();
            juce::StringArray before;
            for (int i = 0; i < numLanes; ++i) before.add (loopName (s, i));

            s.spinAll();
            pumpUntil (renderedAll);
            expectEquals (loopName (s, 0), before[0], "locked lane kept its loop");
            int changedLanes = 0;
            for (int i = 1; i < numLanes; ++i)
                changedLanes += loopName (s, i) != before[i] ? 1 : 0;
            // Only BASS (2 in-key loops) and PERC 1 / PERC 2 (3 loops) have alternatives in this pack.
            expect (changedLanes >= 3, "lanes with alternatives changed (" + juce::String (changedLanes) + ")");

            juce::StringArray after;
            for (int i = 0; i < numLanes; ++i) after.add (loopName (s, i));

            proc.um.undo();
            pumpUntil (renderedAll);
            for (int i = 0; i < numLanes; ++i)
                expectEquals (loopName (s, i), before[i], "undo restores lane " + juce::String (i + 1));
            proc.um.redo();
            pumpUntil (renderedAll);
            for (int i = 0; i < numLanes; ++i)
                expectEquals (loopName (s, i), after[i], "redo re-applies lane " + juce::String (i + 1));
            proc.setParam (ParameterIDs::lane (0, ParameterIDs::laneLock), 0.0f);
        }

        //==========================================================================
        beginTest ("Crop / nudge / lane type, each undoable");
        {
            // Lead lane: 4-bar chords
            s.setCrop (7, 2, 1);
            pumpUntil (renderedAll);
            expectEquals ((int) laneJson (s, 7)["cropStart"], 2);
            expectEquals ((int) laneJson (s, 7)["cropLen"], 1);
            s.setNudge (7, 3);
            pumpUntil (renderedAll);
            expectEquals ((int) laneJson (s, 7)["nudge"], 3);
            proc.um.undo();
            pumpUntil (renderedAll);
            expectEquals ((int) laneJson (s, 7)["nudge"], 0, "undo nudge");

            s.setLaneType (8, LoopType::Kick);
            pumpUntil (renderedAll);
            expectEquals (laneJson (s, 8)["type"].toString(), juce::String ("KICK"));
            expect (loopName (s, 8).startsWith ("Kick"), "lane 9 now plays a kick loop");
            proc.um.undo();
            pumpUntil (renderedAll);
            expectEquals (laneJson (s, 8)["type"].toString(), juce::String ("VOCAL"));
        }

        //==========================================================================
        beginTest ("SPIN drums only / music only");
        {
            juce::StringArray before;
            for (int i = 0; i < numLanes; ++i) before.add (loopName (s, i));
            s.spinGroup (SpinGroup::music);
            pumpUntil (renderedAll);
            for (int i : { 0, 2, 3, 4, 5, 6 })
                expectEquals (loopName (s, i), before[i], "drum lane " + juce::String (i + 1) + " untouched by SPIN MUSIC");
            for (int i = 0; i < numLanes; ++i) before.set (i, loopName (s, i));
            s.spinGroup (SpinGroup::drums);
            pumpUntil (renderedAll);
            for (int i : { 1, 7, 8 })
                expectEquals (loopName (s, i), before[i], "music lane " + juce::String (i + 1) + " untouched by SPIN DRUMS");
        }

        beginTest ("Alternate loops for FILL swap on drum lanes");
        {
            expect (laneJson (s, 0)["loop"]["alt"].toString().startsWith ("Kick"), "kick lane has an alternate kick loop");
            expect (laneJson (s, 0)["loop"]["alt"].toString() != loopName (s, 0));
            expect (laneJson (s, 1)["loop"]["alt"].toString().isEmpty(), "music lanes have no alternate");
        }

        beginTest ("Favourite / ban");
        {
            const auto banned = loopName (s, 4);   // a PERC loop (3 in the pack)
            s.banAndRespin (4);
            pumpUntil (renderedAll);
            expect (loopName (s, 4) != banned, "banned loop replaced");
            for (int k = 0; k < 12; ++k)
            {
                s.respin (4); s.respin (5);
                pumpUntil (renderedAll);
                expect (loopName (s, 4) != banned && loopName (s, 5) != banned, "SPIN never picks a banned loop");
            }
            expectEquals ((int) s.getSessionJson()["banned"], 1);
            s.setFavourite (1, true);
            pumpUntil (renderedAll);
            expectEquals (laneJson (s, 1)["loop"]["rating"].toString(), juce::String ("fav"));
            s.setFavourite (1, false);
            s.clearBans();
            expectEquals ((int) s.getSessionJson()["banned"], 0);
            expect (dir.getChildFile ("LoopRatings.xml").existsAsFile(), "ratings saved");
        }

        beginTest ("MIDI: C1 spins, C2.. toggles mutes, C3.. re-spins a lane");
        {
            auto* mute1 = proc.apvts.getRawParameterValue (ParameterIDs::lane (0, ParameterIDs::laneMute));
            expectEquals (mute1->load(), 0.0f);
            s.queueMidiNote (midiMuteFirst);   // as the audio thread would
            pumpUntil ([&] { return mute1->load() > 0.5f; }, 2000);
            expectEquals (mute1->load(), 1.0f, "C2 mutes lane 1");
            s.handleMidiNote (midiMuteFirst);
            expectEquals (mute1->load(), 0.0f, "C2 again unmutes");

            const auto kick = loopName (s, 0);
            s.handleMidiNote (midiRespinFirst);   // C3: re-spin lane 1 (2 kick loops -> changes)
            pumpUntil (renderedAll);
            expect (loopName (s, 0) != kick, "C3 re-spins lane 1");

            juce::StringArray before;
            for (int i = 0; i < numLanes; ++i) before.add (loopName (s, i));
            s.handleMidiNote (midiSpinAll);
            pumpUntil (renderedAll);
            int changedLanes = 0;
            for (int i = 0; i < numLanes; ++i) changedLanes += loopName (s, i) != before[i] ? 1 : 0;
            expect (changedLanes >= 3, "C1 spins (" + juce::String (changedLanes) + " lanes changed)");
        }

        //==========================================================================
        beginTest ("DRAG export writes a WAV of exactly the cropped length");
        juce::Array<juce::File> exported;
        {
            s.setCrop (7, 2, 1);   // earlier spins reset the crop: set it here
            pumpUntil (renderedAll);
            exported = s.exportLanes ({ 7 }, false);
            expectEquals (exported.size(), 1);
            if (exported.size() == 1)
            {
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (exported[0]));
                expect (r != nullptr);
                if (r)
                {
                    expectEquals ((int) r->lengthInSamples, (int) std::lround (1 * 4 * 60.0 / 124.0 * 48000.0), "1 cropped bar @124");
                    expectEquals ((int) r->bitsPerSample, 24);
                }
                expect (exported[0].getFileName().startsWith ("LEAD_124_"), exported[0].getFileName());
                const auto again = s.exportLanes ({ 7 }, false);
                expect (again.size() == 1 && again[0] == exported[0], "same settings reuse the same file");
            }

            proc.setParam (ParameterIDs::lane (2, ParameterIDs::laneMute), 1.0f);
            const auto all = s.exportLanes ({ 0, 1, 2, 3, 4, 5, 6, 7, 8 }, true);
            expectEquals (all.size(), 8, "DRAG ALL skips the muted lane");
            proc.setParam (ParameterIDs::lane (2, ParameterIDs::laneMute), 0.0f);
        }

        //==========================================================================
        beginTest ("State round trip (Live project save / reopen)");
        {
            proc.setParam (ParameterIDs::keyRoot, 2.0f);
            pumpUntil (renderedAll);
            auto xml = s.createStateXml();
            juce::StringArray names;
            for (int i = 0; i < numLanes; ++i) names.add (loopName (s, i));

            TestProcessor proc2;
            std::array<LanePlayer, numLanes> players2;
            for (auto& p : players2) p.prepare (48000, 512);
            ManiaSession s2 (proc2.apvts, proc2.um, players2);
            s2.setHostFormat (124.0, 48000.0);
            s2.restoreStateXml (*xml);
            expect (pumpUntil ([&] { return loopName (s2, 0).isNotEmpty() && s2.isRenderingIdle() && ! s2.getLibrary().isScanning(); }));
            for (int i = 0; i < numLanes; ++i)
                expectEquals (loopName (s2, i), names[i], "lane " + juce::String (i + 1) + " restored");
            expectEquals ((int) proc2.apvts.getRawParameterValue (ParameterIDs::keyRoot)->load(), 2, "parameters restored");
            expect (! proc2.um.canUndo(), "fresh undo history after load");

            // Session file
            const auto f = dir.getChildFile ("test.mania");
            expect (s.saveSessionFile (f));
            expect (s2.loadSessionFile (f));
            expect (! s2.loadSessionFile (dir.getChildFile ("Pack A/Kick_126_Loop_01.wav")), "rejects non-session files");
        }

        //==========================================================================
        beginTest ("Groove slots: store, spin, recall, undo");
        {
            pumpUntil (renderedAll);
            juce::StringArray stored;
            for (int i = 0; i < numLanes; ++i) stored.add (loopName (s, i));
            s.storeSlot (1);
            expect ((bool) s.getSessionJson()["slots"][1], "slot B stored");
            expect (! (bool) s.getSessionJson()["slots"][0], "slot A empty");
            s.spinAll();
            pumpUntil (renderedAll);
            expect (s.recallSlot (1));
            pumpUntil (renderedAll);
            for (int i = 0; i < numLanes; ++i)
                expectEquals (loopName (s, i), stored[i], "slot B lane " + juce::String (i + 1));
            expect (! s.recallSlot (0), "empty slot does nothing");
            s.clearSlot (1);
            expect (! s.isSlotStored (1));
        }

        //==========================================================================
        beginTest ("SPIN history: back and forward");
        {
            s.spinAll();
            pumpUntil (renderedAll);
            juce::StringArray first;
            for (int i = 0; i < numLanes; ++i) first.add (loopName (s, i));
            s.spinAll();
            pumpUntil (renderedAll);
            juce::StringArray second;
            for (int i = 0; i < numLanes; ++i) second.add (loopName (s, i));
            const int len = s.getHistoryLength();
            expect (len >= 2 && s.getHistoryPosition() == len - 1);
            expect (s.historyStep (-1));
            pumpUntil (renderedAll);
            for (int i = 0; i < numLanes; ++i) expectEquals (loopName (s, i), first[i], "back");
            expect (s.historyStep (1));
            pumpUntil (renderedAll);
            for (int i = 0; i < numLanes; ++i) expectEquals (loopName (s, i), second[i], "forward");
            expect (! s.historyStep (1), "nothing newer");
        }

        //==========================================================================
        beginTest ("Lane arrows step through the lane's loops");
        {
            // Bass with KEY on in A minor: Am and G#m reach the key, Dm doesn't -> two loops to step through
            proc.setParam (ParameterIDs::keyRoot, 9.0f);
            pumpUntil (renderedAll);
            auto step = [&] (int dir) { s.stepLoop (1, dir); pumpUntil (renderedAll); return loopName (s, 1); };
            const auto first = step (1);
            const auto second = step (1);
            expect (first != second && first.startsWith ("Bass") && second.startsWith ("Bass"), first + " -> " + second);
            expect (first != "Bass_126_Dm_03.wav" && second != "Bass_126_Dm_03.wav", "only loops that reach the KEY");
            expectEquals (step (1), first, "wraps around");
            expectEquals (step (-1), second, "and back");
            proc.um.undo();
            pumpUntil (renderedAll);
            expectEquals (loopName (s, 1), first, "undoable");
        }

        //==========================================================================
        beginTest ("REVERSE + OCTAVE per lane, OWN OUT flag");
        {
            s.setCrop (7, 0, 1);
            pumpUntil (renderedAll);
            auto pitchOf = [&]
            {
                const auto files = s.exportLanes ({ 7 }, false);
                if (files.isEmpty()) return 0.0;
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (files[0]));
                juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
                r->read (&b, 0, b.getNumSamples(), 0, true, true);
                const int beat = (int) (60.0 / 124.0 * 48000.0);
                return test::zeroCrossingFrequency (b, beat + 7000, 9000, 48000.0);
            };
            const double f0 = pitchOf();
            s.setOctave (7, 1);
            expect (pumpUntil ([&] { return (int) laneJson (s, 7)["oct"] == 1 && renderedAll(); }));
            const double f1 = pitchOf();
            expectWithinAbsoluteError (f1 / f0, 2.0, 0.1, "octave up: " + juce::String (f0) + " -> " + juce::String (f1));
            s.setOctave (7, 0);
            s.setReverse (7, true);
            expect (pumpUntil ([&] { return (bool) laneJson (s, 7)["rev"] && renderedAll(); }));
            proc.um.undo();
            expect (pumpUntil ([&] { return ! (bool) laneJson (s, 7)["rev"] && renderedAll(); }), "undo reverse");

            s.setOwnOutput (3, true);
            expect (pumpUntil ([&] { return players[3].hasOwnOutput(); }), "lane 4 to its own output");
            s.setOwnOutput (3, false);
            expect (pumpUntil ([&] { return ! players[3].hasOwnOutput(); }));
        }

        //==========================================================================
        beginTest ("DRAG MIX: one WAV of the audible groove");
        {
            pumpUntil (renderedAll);
            const auto mix = s.exportMix();
            expect (mix.existsAsFile(), "mix written");
            if (mix.existsAsFile())
            {
                expect (mix.getFileName().startsWith ("MIX_124_"), mix.getFileName());
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (mix));
                int longest = 0;
                for (int i = 0; i < numLanes; ++i)
                    longest = juce::jmax (longest, (int) laneJson (s, i)["cropLen"]);
                expectEquals ((int) r->lengthInSamples, (int) std::lround (longest * 4 * 60.0 / 124.0 * 48000.0), "longest crop");
                juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
                r->read (&b, 0, b.getNumSamples(), 0, true, true);
                const float peak = b.getMagnitude (0, b.getNumSamples());
                expect (peak > 0.1f && peak <= 0.99f, "audible, never clipping (" + juce::String (peak) + ")");
                expect (s.exportMix() == mix, "same groove reuses the file");

                proc.setParam (ParameterIDs::energy, 30.0f);
                const auto quieter = s.exportMix();
                expect (quieter != mix, "ENERGY changes the mix");
                proc.setParam (ParameterIDs::energy, 100.0f);
                mix.getParentDirectory().deleteRecursively();
            }
        }

        //==========================================================================
        beginTest ("Banned list: unban one loop");
        {
            pumpUntil (renderedAll);
            const auto clap = laneJson (s, 3)["loop"]["name"].toString();
            s.banAndRespin (3);
            auto banned = s.getBannedJson();
            expectEquals (banned.size(), 1);
            if (banned.size() == 1)
            {
                expectEquals (banned[0]["name"].toString(), clap);
                s.unban (banned[0]["id"].toString());
            }
            expectEquals (s.getBannedJson().size(), 0, "unbanned");
        }

        //==========================================================================
        beginTest ("Build around my loop: own lane, LOCKed, KEY from the loop, rest spun");
        {
            const auto mine = dir.getChildFile ("Mine").getChildFile ("My Bassline Idea 124.wav");
            // D minor arpeggio, named BASS so it lands on the bass lane
            test::writeWav (mine, test::makeArpeggio (44100, 124, 2, { 38, 41, 45, 38, 50, 45, 41, 38 }), 44100);
            proc.setParam (ParameterIDs::keyRoot, 9.0f);
            s.buildAround (mine);
            expect (pumpUntil ([&] { return loopName (s, 1) == mine.getFileName() && renderedAll(); }), "on the bass lane");
            expect (proc.apvts.getRawParameterValue (ParameterIDs::lane (1, ParameterIDs::laneLock))->load() > 0.5f, "locked");
            const int root = juce::roundToInt (proc.apvts.getRawParameterValue (ParameterIDs::keyRoot)->load());
            const bool minor = proc.apvts.getRawParameterValue (ParameterIDs::keyScale)->load() < 0.5f;
            const int fam = minor ? (root + 3) % 12 : root;
            expectEquals (fam, 5, "KEY set to D minor (or F major), got root " + juce::String (root) + (minor ? "m" : ""));
            expect ((bool) laneJson (s, 1)["loop"]["user"]);
            s.spinAll();
            pumpUntil (renderedAll);
            expectEquals (loopName (s, 1), mine.getFileName(), "SPIN keeps my loop");
            proc.setParam (ParameterIDs::lane (1, ParameterIDs::laneLock), 0.0f);
        }

        //==========================================================================
        beginTest ("NEW clears everything, UNDO brings it back");
        {
            const auto lead = loopName (s, 7);
            s.newSession();
            pumpUntil (renderedAll);
            expectEquals ((int) s.getSessionJson()["packs"], 0);
            expect (loopName (s, 7).isEmpty());
            proc.um.undo();
            expect (pumpUntil ([&] { return loopName (s, 7).isNotEmpty() && renderedAll(); }));
            expectEquals (loopName (s, 7), lead);
        }

        //==========================================================================
        beginTest ("Missing pack on reopen: no crash, lanes empty");
        {
            auto xml = s.createStateXml();
            auto* sess = xml->getChildByName ("SESSION");
            for (auto* packs : sess->getChildWithTagNameIterator ("PACKS"))
                for (auto* pack : packs->getChildIterator())
                    pack->setAttribute ("path", dir.getChildFile ("Moved Away").getFullPathName());
            s.restoreStateXml (*xml);
            pumpUntil ([&] { return ! s.getLibrary().isScanning() && renderedAll(); }, 3000);
            expectEquals ((int) s.getSessionJson()["loops"], 0);
            expect (loopName (s, 0).isEmpty());
        }

        for (auto& f : exported)
            f.getParentDirectory().deleteRecursively();
        session.reset();
    }
};

static SessionTests sessionTests;
