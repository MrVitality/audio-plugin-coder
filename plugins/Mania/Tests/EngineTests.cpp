#include "TestHelpers.h"
#include "library/LoopLibrary.h"
#include "engine/LoopRenderer.h"
#include "engine/LanePlayer.h"

using namespace mania;

class EngineTests : public juce::UnitTest
{
public:
    EngineTests() : juce::UnitTest ("Engine", "Mania") {}

    juce::File tempDir;

    void initialise() override
    {
        tempDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ManiaEngineTests");
        tempDir.deleteRecursively();
        tempDir.createDirectory();
    }

    void shutdown() override { tempDir.deleteRecursively(); }

    void runTest() override
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        //==========================================================================
        beginTest ("Scan folder pack: names decide, one-shots and unnamed files skipped");
        const auto pack = tempDir.getChildFile ("Test Pack");
        test::writeWav (pack.getChildFile ("Kick_126_Loop.wav"), test::makeClickLoop (44100, 126, 2), 44100);
        test::writeWav (pack.getChildFile ("Sub/Bass_124_G#m_01.wav"), test::makeClickLoop (48000, 124, 4, 110), 48000);
        test::writeWav (pack.getChildFile ("HiHat Loop.wav"), test::makeClickLoop (44100, 128, 1), 44100);   // tempo from length
        test::writeWav (pack.getChildFile ("Kick_One_Shot.wav"), test::makeClickLoop (44100, 126, 1), 44100);
        test::writeWav (pack.getChildFile ("Clap_Hit_126.wav"), test::makeClickLoop (44100, 126, 1), 44100);
        test::writeWav (pack.getChildFile ("Mystery_126.wav"), test::makeClickLoop (44100, 126, 2), 44100);
        juce::AudioBuffer<float> blip (2, 4410); blip.clear();
        test::writeWav (pack.getChildFile ("Perc_126_short.wav"), blip, 44100);                             // < 1 bar
        pack.getChildFile ("readme.txt").replaceWithText ("not audio");

        auto loops = LoopLibrary::scanPack (pack.getFullPathName(), formats);
        expectEquals ((int) loops.size(), 3, "kick, bass, hats");
        std::map<juce::String, LoopInfo> byName;
        for (auto& l : loops) byName[l.fileName] = l;
        expect (byName.count ("Kick_126_Loop.wav") == 1);
        expect (byName.count ("Bass_124_G#m_01.wav") == 1);
        expect (byName.count ("HiHat Loop.wav") == 1);
        if (byName.count ("Bass_124_G#m_01.wav"))
        {
            const auto& b = byName["Bass_124_G#m_01.wav"];
            expectEquals (b.bars, 4); expectWithinAbsoluteError (b.bpm, 124.0, 1e-9);
            expectEquals (b.key.toString(), juce::String ("G#m"));
            expect (b.type == LoopType::Bass);
        }
        if (byName.count ("HiHat Loop.wav"))
        {
            expectWithinAbsoluteError (byName["HiHat Loop.wav"].bpm, 128.0, 1e-6);
            expect (! byName["HiHat Loop.wav"].bpmFromName);
        }

        //==========================================================================
        beginTest ("Scan zip pack and read a zipped loop");
        const auto zipFile = tempDir.getChildFile ("Zipped Pack.zip");
        {
            juce::ZipFile::Builder builder;
            builder.addFile (pack.getChildFile ("Kick_126_Loop.wav"), 9, "Drums/Kick_126_Loop.wav");
            builder.addFile (pack.getChildFile ("Sub/Bass_124_G#m_01.wav"), 9, "Bass/Bass_124_G#m_01.wav");
            builder.addFile (pack.getChildFile ("Kick_One_Shot.wav"), 9, "Drums/Kick_One_Shot.wav");
            juce::FileOutputStream os (zipFile);
            expect (builder.writeToStream (os, nullptr));
        }
        auto zipped = LoopLibrary::scanPack (zipFile.getFullPathName(), formats);
        expectEquals ((int) zipped.size(), 2);
        for (auto& l : zipped)
        {
            expect (l.isZipEntry());
            auto reader = LoopLibrary::createReader (l.id, formats);
            expect (reader != nullptr, "zip entry readable: " + l.id);
        }

        //==========================================================================
        beginTest ("LoopLibrary background scan + pool");
        {
            LoopLibrary library;
            int changes = 0;
            library.onChange = [&] { ++changes; };
            library.setPacks ({ pack.getFullPathName(), zipFile.getFullPathName() });
            for (int i = 0; i < 200 && (library.isScanning() || library.getPool().size() < 5); ++i)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expectEquals ((int) library.getPool().size(), 5);
            expect (changes > 0, "onChange fired on the message thread");

            library.setPacks ({ zipFile.getFullPathName() });   // removing a pack shrinks the pool, no rescan
            expectEquals ((int) library.getPool().size(), 2);
            expect (library.findLoop (zipped[0].id).has_value());
        }

        //==========================================================================
        beginTest ("Render: exact length at host tempo and rate");
        {
            const auto& kick = byName["Kick_126_Loop.wav"];
            auto r = renderLoop (kick, 120.0, 48000.0, 0, formats);
            expect (r != nullptr);
            if (r)
            {
                expectEquals (r->length(), (int) std::lround (2 * 4 * 60.0 / 120.0 * 48000.0), "2 bars @120 @48k");
                expectEquals (r->bars, 2);
                // Onsets: one per beat (8), near the beat grid
                expect (r->onsets.size() >= 7 && r->onsets.size() <= 9, "onsets ~8, got " + juce::String ((int) r->onsets.size()));
                if (! r->onsets.empty())
                    expect (r->onsets[0] < (int) (0.02 * 48000) || r->onsets[0] > r->length() - (int) (0.02 * 48000),
                            "first hit at the loop start");
                expectEquals ((int) r->peaks.size(), 512);
                expect (r->audio.getMagnitude (0, r->length()) > 0.2f, "not silent");
            }
        }

        beginTest ("Render: KEY shift moves pitch by the right ratio");
        {
            // A pure 220 Hz tone loop, shifted +1 semitone, should come out near 233 Hz.
            const auto toneFile = tempDir.getChildFile ("Lead_120_Am_tone.wav");
            juce::AudioBuffer<float> tone (2, (int) (2 * 2.0 * 44100));   // 2 bars @120 = 4 s
            for (int i = 0; i < tone.getNumSamples(); ++i)
            {
                const float v = 0.5f * std::sin (2.0f * juce::MathConstants<float>::pi * 220.0f * (float) i / 44100.0f);
                tone.setSample (0, i, v); tone.setSample (1, i, v);
            }
            test::writeWav (toneFile, tone, 44100);
            auto info = LoopLibrary::scanPack (tempDir.getFullPathName(), formats);
            auto it = std::find_if (info.begin(), info.end(), [] (const LoopInfo& l) { return l.fileName == "Lead_120_Am_tone.wav"; });
            expect (it != info.end());
            if (it != info.end())
            {
                auto r = renderLoop (*it, 120.0, 44100.0, 1, formats);
                expect (r != nullptr);
                if (r)
                {
                    const double f = test::zeroCrossingFrequency (r->audio, 44100, 44100, 44100.0);
                    expectWithinAbsoluteError (f, 220.0 * std::pow (2.0, 1.0 / 12.0), 3.0);
                    expectEquals (r->length(), tone.getNumSamples(), "same tempo -> same length");
                }
                auto slower = renderLoop (*it, 100.0, 44100.0, 0, formats);   // 120 -> 100 BPM: longer, same pitch
                if (slower)
                {
                    expectEquals (slower->length(), (int) std::lround (8 * 60.0 / 100.0 * 44100.0));
                    expectWithinAbsoluteError (test::zeroCrossingFrequency (slower->audio, 44100, 44100, 44100.0), 220.0, 3.0);
                }
            }
        }

        beginTest ("Render: stretching to another tempo keeps the level");
        {
            const auto& kick = byName["Kick_126_Loop.wav"];
            auto at126 = renderLoop (kick, 126.0, 48000.0, 0, formats);
            auto at100 = renderLoop (kick, 100.0, 48000.0, 0, formats);
            auto at150 = renderLoop (kick, 150.0, 48000.0, 0, formats);
            expect (at126 && at100 && at150);
            if (at126 && at100 && at150)
            {
                const float p126 = at126->audio.getMagnitude (0, at126->length());
                const float p100 = at100->audio.getMagnitude (0, at100->length());
                const float p150 = at150->audio.getMagnitude (0, at150->length());
                logMessage ("peaks: 126 " + juce::String (p126, 3) + "  100 " + juce::String (p100, 3) + "  150 " + juce::String (p150, 3));
                expect (p100 < p126 * 1.42f && p150 < p126 * 1.42f, "within +3 dB of the unstretched loop");
            }
        }

        //==========================================================================
        beginTest ("Playback maths: crop and nudge");
        {
            auto loop = makeRenderedLoop (test::makeClickLoop (48000, 120, 4), 48000, 120, 4, 0, "x");
            const double spb = loop->samplesPerBeat();   // 24000
            LaneSnapshot s; s.loop = loop; s.cropStart = 0; s.cropLen = 4;
            expectWithinAbsoluteError (LanePlayer::readPosition (s, 0.0), 0.0, 1e-6);
            expectWithinAbsoluteError (LanePlayer::readPosition (s, 17.0), 1.0 * spb, 1e-6);   // wraps after 16 beats

            s.cropStart = 2; s.cropLen = 1;                                                      // bar 3 only
            expectWithinAbsoluteError (LanePlayer::readPosition (s, 0.0), 8.0 * spb, 1e-6);
            expectWithinAbsoluteError (LanePlayer::readPosition (s, 5.0), 9.0 * spb, 1e-6);   // 1 beat into the repeat

            s.cropStart = 0; s.cropLen = 4; s.nudge = 2;                                         // +2/16: audio arrives later
            expectWithinAbsoluteError (LanePlayer::readPosition (s, 1.0), 0.5 * spb, 1e-6);
            s.nudge = -15;
            expectWithinAbsoluteError (LanePlayer::readPosition (s, 0.0), 3.75 * spb, 1e-6);
        }

        beginTest ("Transient gate");
        {
            auto loop = makeRenderedLoop (test::makeClickLoop (48000, 120, 1), 48000, 120, 1, 0, "g");
            LaneSnapshot s; s.loop = loop; s.cropLen = 1; s.gateAllowed = true;
            const float hold = LanePlayer::holdSecondsFor (1, 50);   // S, 60 ms
            expectWithinAbsoluteError (hold, 0.06f, 1e-6f);
            expect (! loop->onsets.empty());
            if (! loop->onsets.empty())
            {
                const double hit = loop->onsets[0];
                expectEquals (LanePlayer::gateGain (s, hit + 0.03 * 48000, hold), 1.0f);
                expectEquals (LanePlayer::gateGain (s, hit + 0.10 * 48000, hold), 0.0f);
            }
            s.gateAllowed = false;   // KICK/BASS/LEAD/VOCAL lanes
            expectEquals (LanePlayer::gateGain (s, 0.10 * 48000, hold), 1.0f);
            expectEquals (LanePlayer::gateGain (s, 0.10 * 48000, LanePlayer::holdSecondsFor (0, 50)), 1.0f);
            expect (neverGated (LoopType::Kick) && neverGated (LoopType::Vocal) && ! neverGated (LoopType::Hats));
        }

        //==========================================================================
        beginTest ("LanePlayer: plays in time, swaps on the bar line, silent when stopped");
        {
            const double sr = 48000.0;
            auto a = makeRenderedLoop (test::makeClickLoop (sr, 120, 1), sr, 120, 1, 0, "a");
            juce::AudioBuffer<float> silentAudio (2, a->length()); silentAudio.clear();
            auto b = makeRenderedLoop (std::move (silentAudio), sr, 120, 1, 0, "b");

            LanePlayer p;
            p.prepare (sr, 512);
            auto snapA = std::make_shared<LaneSnapshot>(); snapA->loop = a; snapA->cropLen = 1;
            auto snapB = std::make_shared<LaneSnapshot>(); snapB->loop = b; snapB->cropLen = 1;
            std::vector<LaneSnapshotPtr> keepAlive { snapA, snapB };   // the publisher's graveyard

            LaneControls c;
            Transport t; t.playing = true; t.beatsPerSample = 120.0 / 60.0 / sr;
            juce::AudioBuffer<float> out (2, 512);

            p.publish (snapA);
            double ppq = 0.0;
            float loudA = 0.0f;
            for (int blk = 0; blk < 200; ++blk)   // ~2.1 s
            {
                out.clear(); t.ppq = ppq; p.process (out, 0, 512, t, c);
                loudA = juce::jmax (loudA, out.getMagnitude (0, 512));
                ppq += 512 * t.beatsPerSample;
            }
            expect (loudA > 0.3f, "lane A audible");

            // Publish B mid-bar: A must keep playing until the next bar line (ppq multiple of 4).
            ppq = 4.0 + 0.5; // half a beat into bar 2 (silent B would show immediately otherwise)
            p.publish (snapB);
            float beforeBar = 0.0f, afterBar = 1.0f;
            while (ppq < 8.0 - 512 * t.beatsPerSample)
            {
                out.clear(); t.ppq = ppq; p.process (out, 0, 512, t, c);
                beforeBar = juce::jmax (beforeBar, out.getMagnitude (0, 512));
                ppq += 512 * t.beatsPerSample;
            }
            for (int blk = 0; blk < 20; ++blk) { out.clear(); t.ppq = ppq; p.process (out, 0, 512, t, c); ppq += 512 * t.beatsPerSample; }
            out.clear(); t.ppq = ppq; p.process (out, 0, 512, t, c);
            afterBar = out.getMagnitude (0, 512);
            expect (beforeBar > 0.3f, "old loop keeps playing until the bar line");
            expect (afterBar < 1e-4f, "new (silent) loop after the bar line");

            p.publish (snapA);
            t.playing = false;
            float stopped = 0.0f;
            for (int blk = 0; blk < 5; ++blk) { out.clear(); t.ppq = 0; p.process (out, 0, 512, t, c); if (blk > 0) stopped = juce::jmax (stopped, out.getMagnitude (0, 512)); }
            expect (stopped < 1e-6f, "silent when the transport is stopped");
        }

        //==========================================================================
        beginTest ("Swing: off-beat 16ths start later, pitch untouched");
        {
            const double spb = 0.5;   // 120 BPM
            float g = 0.0f;
            expectWithinAbsoluteError (LanePlayer::applySwing (0.30, 0.0f, spb, g), 0.30, 1e-12);
            expectEquals (g, 1.0f);

            // 100 % swing: the off-beat 16th (normally at beat 0.25) starts at 0.25 + 1/12
            LanePlayer::applySwing (0.28, 1.0f, spb, g);
            expectEquals (g, 0.0f, "gap before the delayed off-beat");
            const double mapped = LanePlayer::applySwing (0.25 + 1.0 / 12.0 + 0.02, 1.0f, spb, g);
            expectWithinAbsoluteError (mapped, 0.25 + 0.02, 1e-9, "off-beat slice plays from its start, same speed");
            expectEquals (g, 1.0f);
            LanePlayer::applySwing (0.10, 0.5f, spb, g);
            expectEquals (g, 1.0f, "on-beat slice untouched");
            expectWithinAbsoluteError (LanePlayer::applySwing (0.10, 0.5f, spb, g), 0.10, 1e-12);
        }

        beginTest ("Fills: swap / drop / roll on the last bar of the phrase");
        {
            const double sr = 48000;
            auto a = makeRenderedLoop (test::makeClickLoop (sr, 120, 1), sr, 120, 1, 0, "main");
            auto b = makeRenderedLoop (test::makeClickLoop (sr, 120, 2), sr, 120, 2, 0, "alt");
            LaneSnapshot s; s.loop = a; s.altLoop = b; s.cropLen = 1; s.isDrum = true;
            LaneControls c; c.fillEvery = 4; c.fillStyle = (int) LanePlayer::FillStyle::swap;

            auto m = LanePlayer::map (s, c, 1.0, 0.5, true);            // bar 1: main loop
            expect (m.loop == a.get());
            m = LanePlayer::map (s, c, 12.5, 0.5, true);                // bar 4 (index 3): alt loop
            expect (m.loop == b.get(), "swap in the phrase's last bar");
            m = LanePlayer::map (s, c, 12.5, 0.5, false);               // export: no fills
            expect (m.loop == a.get());
            c.fillEvery = 8;
            expect (LanePlayer::map (s, c, 12.5, 0.5, true).loop == a.get(), "8-bar phrase: bar 4 is normal");
            expect (LanePlayer::map (s, c, 28.5, 0.5, true).loop == b.get(), "8-bar phrase: bar 8 swaps");

            c.fillEvery = 4; c.fillStyle = (int) LanePlayer::FillStyle::drop;
            s.isKick = true;
            expectEquals (LanePlayer::map (s, c, 13.0, 0.5, true).gain, 0.0f, "kick dropped");
            expectEquals (LanePlayer::map (s, c, 9.0, 0.5, true).gain, 1.0f, "kick plays outside the fill");
            s.isKick = false;
            expectEquals (LanePlayer::map (s, c, 13.0, 0.5, true).gain, 1.0f, "only the kick drops");

            c.fillStyle = (int) LanePlayer::FillStyle::roll;
            m = LanePlayer::map (s, c, 12.0 + 3.1, 0.5, true);          // beat 4 of the fill bar: 16th roll
            expectWithinAbsoluteError (m.position, LanePlayer::readPosition (s, 12.0 + 3.0 + 0.1), 1e-6);
            m = LanePlayer::map (s, c, 12.0 + 3.35, 0.5, true);         // repeats: 3.35 -> 3.10
            expectWithinAbsoluteError (m.position, LanePlayer::readPosition (s, 12.0 + 3.0 + 0.1), 1e-6);
            m = LanePlayer::map (s, c, 12.0 + 2.7, 0.5, true);          // beat 3: 8th roll, 2.7 -> 2.2
            expectWithinAbsoluteError (m.position, LanePlayer::readPosition (s, 12.0 + 2.2), 1e-6);

            s.isDrum = false;   // music lanes never take part
            c.fillStyle = (int) LanePlayer::FillStyle::swap;
            expect (LanePlayer::map (s, c, 12.5, 0.5, true).loop == a.get());
        }

        //==========================================================================
        beginTest ("Offline render (DRAG export) length and gain");
        {
            auto loop = makeRenderedLoop (test::makeClickLoop (48000, 125, 4), 48000, 125, 4, 0, "e");
            LaneSnapshot s; s.loop = loop; s.cropStart = 1; s.cropLen = 2;
            LaneControls c; c.gainDb = -6.0f;
            auto out = LanePlayer::renderOffline (s, c);
            expectEquals (out.getNumSamples(), (int) std::lround (8 * 60.0 / 125.0 * 48000.0));
            const float full = loop->audio.getMagnitude (0, loop->length());
            expectWithinAbsoluteError (out.getMagnitude (0, out.getNumSamples()), full * 0.501f, 0.02f);
            c.audible = false;   // a muted lane still exports
            expect (LanePlayer::renderOffline (s, c).getMagnitude (0, out.getNumSamples()) > 0.1f);
        }
    }
};

static EngineTests engineTests;
