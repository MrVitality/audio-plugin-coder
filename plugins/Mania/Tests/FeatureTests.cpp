// Tests for the v0.2 features: key detection, REVERSE / OCTAVE renders, CHOP, ENERGY, send effects
// and the performance FX.
#include "TestHelpers.h"
#include "library/LoopLibrary.h"
#include "library/KeyDetect.h"
#include "engine/LoopRenderer.h"
#include "engine/LanePlayer.h"
#include "engine/MasterFX.h"

using namespace mania;

namespace
{
    int family (KeyInfo k) { return k.minor ? (k.pitchClass + 3) % 12 : k.pitchClass; }
}

class FeatureTests : public juce::UnitTest
{
public:
    FeatureTests() : juce::UnitTest ("Features", "Mania") {}

    void runTest() override
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const double sr = 48000.0;

        //==========================================================================
        beginTest ("Key detection from audio");
        {
            // A minor: A2 C3 E3 A3 / D minor: D3 F3 A3 D4 / G major: G2 B2 D3 G3
            const auto am = detectKey (test::makeArpeggio (sr, 120, 4, { 45, 48, 52, 57, 45, 52, 48, 57 }), sr);
            expect (am.key.isValid(), "A minor loop gives a key (r " + juce::String (am.correlation, 2) + ")");
            expectEquals (family (am.key), family ({ 9, true }), "A minor (or its relative C major): got " + am.key.toString());

            const auto dm = detectKey (test::makeArpeggio (sr, 120, 4, { 50, 53, 57, 62, 50, 57, 53, 50 }), sr);
            expectEquals (family (dm.key), family ({ 2, true }), "D minor family: got " + dm.key.toString());

            const auto g = detectKey (test::makeArpeggio (sr, 120, 4, { 43, 47, 50, 55, 43, 50, 47, 43 }), sr);
            expectEquals (family (g.key), family ({ 7, false }), "G major family: got " + g.key.toString());

            juce::AudioBuffer<float> silence (2, (int) sr * 4);
            silence.clear();
            expect (! detectKey (silence, sr).key.isValid(), "silence: no key");
        }

        beginTest ("Scanner hears the key of a bass loop with none in its name");
        {
            auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ManiaFeatureTests");
            dir.deleteRecursively();
            test::writeWav (dir.getChildFile ("Bass_Groove_120.wav"), test::makeArpeggio (sr, 120, 2, { 45, 48, 52, 45 }), sr);
            test::writeWav (dir.getChildFile ("Bass_120_Fm.wav"), test::makeArpeggio (sr, 120, 2, { 45, 48, 52, 45 }), sr);
            auto loops = LoopLibrary::scanPack (dir.getFullPathName(), formats);
            expectEquals ((int) loops.size(), 2);
            for (auto& l : loops)
            {
                if (l.fileName == "Bass_120_Fm.wav")
                {
                    expect (! l.keyDetected && l.key == KeyInfo { 5, true }, "a key in the name wins");
                }
                else
                {
                    expect (l.keyDetected, "detected");
                    expectEquals (family (l.key), family ({ 9, true }), "heard A minor: " + l.key.toString());
                }
            }

            // A single file is a pack of its own ("Build around my loop"); unnamed -> LEAD, never excluded
            const auto mine = dir.getChildFile ("My Idea Full.wav");
            test::writeWav (mine, test::makeArpeggio (sr, 120, 2, { 45, 48, 52, 45 }), sr);
            expect (LoopLibrary::isSingleFilePack (mine));
            auto single = LoopLibrary::scanPack (mine.getFullPathName(), formats);
            expectEquals ((int) single.size(), 1);
            if (! single.empty())
            {
                expect (single[0].userLoop);
                expect (single[0].type == LoopType::Lead, "unnamed user loop goes on LEAD");
                expectEquals (single[0].bars, 2);
                expect (single[0].key.isValid(), "user loop key heard");
            }
            dir.deleteRecursively();
        }

        //==========================================================================
        beginTest ("Zipped loops render at other tempos (not silent)");
        {
            auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ManiaFeatureZip");
            dir.deleteRecursively();
            const auto wavFile = dir.getChildFile ("src").getChildFile ("HiHat_126_Loop.wav");
            test::writeWav (wavFile, test::makeClickLoop (sr, 126, 1, 300.0f), sr);
            juce::ZipFile::Builder zb;
            zb.addFile (wavFile, 9, "Drums/HiHat_126_Loop.wav");
            const auto zip = dir.getChildFile ("Pack.zip");
            {
                juce::FileOutputStream os (zip);
                zb.writeToStream (os, nullptr);
            }
            auto fromFolder = LoopLibrary::scanPack (wavFile.getParentDirectory().getFullPathName(), formats);
            auto fromZip = LoopLibrary::scanPack (zip.getFullPathName(), formats);
            expect (fromFolder.size() == 1 && fromZip.size() == 1);
            if (fromFolder.size() == 1 && fromZip.size() == 1)
                for (double bpm : { 126.0, 100.0, 140.0 })
                {
                    auto a = renderLoop (fromFolder[0], bpm, sr, 0, formats);
                    auto b = renderLoop (fromZip[0], bpm, sr, 0, formats);
                    const float pa = a ? a->audio.getMagnitude (0, a->length()) : 0.0f;
                    const float pb = b ? b->audio.getMagnitude (0, b->length()) : 0.0f;
                    expect (pa > 0.1f && pb > 0.1f, "at " + juce::String (bpm) + " BPM: folder " + juce::String (pa) + ", zip " + juce::String (pb));
                }
            dir.deleteRecursively();
        }

        //==========================================================================
        beginTest ("REVERSE renders the loop backwards; OCTAVE shifts 12 semitones");
        {
            auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ManiaFeatureTests2");
            dir.deleteRecursively();
            test::writeWav (dir.getChildFile ("Lead_120_Am.wav"), test::makeClickLoop (sr, 120, 1, 220.0f), sr);
            auto loops = LoopLibrary::scanPack (dir.getFullPathName(), formats);
            expectEquals ((int) loops.size(), 1);
            if (! loops.empty())
            {
                auto fwd = renderLoop (loops[0], 120.0, sr, 0, formats, false);
                auto rev = renderLoop (loops[0], 120.0, sr, 0, formats, true);
                expect (fwd != nullptr && rev != nullptr && rev->reversed);
                if (fwd && rev)
                {
                    const int n = fwd->length();
                    float maxDiff = 0.0f;
                    for (int i = 0; i < n; i += 97)
                        maxDiff = juce::jmax (maxDiff, std::abs (fwd->audio.getSample (0, i) - rev->audio.getSample (0, n - 1 - i)));
                    expect (maxDiff < 1e-4f, "sample-exact mirror (max diff " + juce::String (maxDiff) + ")");
                }

                auto up = renderLoop (loops[0], 120.0, sr, 12, formats, false);
                if (fwd && up)
                {
                    // Tone only (between the clicks): beat 2, 150 ms in, 200 ms long
                    const int start = (int) (sr * 0.5 + sr * 0.15), len = (int) (sr * 0.2);
                    const double f0 = test::zeroCrossingFrequency (fwd->audio, start, len, sr);
                    const double f1 = test::zeroCrossingFrequency (up->audio, start, len, sr);
                    expectWithinAbsoluteError (f1 / f0, 2.0, 0.08, "octave up: " + juce::String (f0) + " -> " + juce::String (f1));
                }
            }
            dir.deleteRecursively();
        }

        //==========================================================================
        beginTest ("CHOP: deterministic, amount-controlled, stays inside the crop");
        {
            int src = 0;
            int hits = 0;
            for (int step = 0; step < 3200; ++step)
            {
                expect (! LanePlayer::chopStep (1234u, step, 0.0f, 16, src) || step < 0, "0 % never chops");
                hits += LanePlayer::chopStep (1234u, step, 0.5f, 16, src) ? 1 : 0;
                expect (juce::isPositiveAndBelow (src, 16));
            }
            expectWithinAbsoluteError (hits / 3200.0, 0.5, 0.08, "about half the 16ths at 50 %");
            int a = 0, b = 0;
            expect (LanePlayer::chopStep (77u, 5, 0.4f, 32, a) == LanePlayer::chopStep (77u, 5 + 32, 0.4f, 32, b), "repeats every 2 bars");
            expectEquals (a, b);

            auto loop = makeRenderedLoop (test::makeClickLoop (sr, 120, 2), sr, 120, 2, 0, "c");
            LaneSnapshot s; s.loop = loop; s.cropStart = 1; s.cropLen = 1; s.chopSeed = 99u;
            LaneControls c; c.chop = 1.0f;
            for (double ppq = 0.01; ppq < 8.0; ppq += 0.37)
            {
                const auto m = LanePlayer::map (s, c, ppq, 0.5, false);
                const double bar1Start = 4.0 * loop->samplesPerBeat();
                expect (m.position >= bar1Start - 1 && m.position < 2 * bar1Start + 1, "chopped slices come from the cropped bar");
            }
            expectEquals (LanePlayer::map (s, c, 1.0, 0.5, false).gain, 0.0f, "faded at the slice edge");
            c.chop = 0.0f;
            expectWithinAbsoluteError (LanePlayer::map (s, c, 1.1, 0.5, false).position, LanePlayer::readPosition (s, 1.1), 1e-9);
        }

        //==========================================================================
        beginTest ("ENERGY: lanes drop out from the top, the kick never");
        {
            expectEquals (LanePlayer::energyGain (0.0f, 0.0f), 1.0f, "kick at zero energy");
            expectEquals (LanePlayer::energyGain (100.0f, 77.0f), 1.0f, "everything at 100");
            expectEquals (LanePlayer::energyGain (50.0f, 77.0f), 0.0f, "vocal gone at 50");
            expectEquals (LanePlayer::energyGain (50.0f, 11.0f), 1.0f, "bass still in at 50");
            expectWithinAbsoluteError (LanePlayer::energyGain (14.0f, 11.0f), 0.5f, 1e-6f, "6-point fade");
        }

        //==========================================================================
        beginTest ("LIMIT: holds peaks at -0.3 dBFS and never adds gain");
        {
            SafetyLimiter lim;
            lim.prepare (sr);
            juce::AudioBuffer<float> b (2, 4800);
            for (int i = 0; i < 4800; ++i)
            {
                const float v = (i % 480 < 10 ? 1.8f : 0.3f) * std::sin ((float) i * 0.05f);
                b.setSample (0, i, v);
                b.setSample (1, i, -v);
            }
            lim.process (b, 4800);
            expect (b.getMagnitude (0, 4800) <= SafetyLimiter::ceiling + 1e-6f, "peak " + juce::String (b.getMagnitude (0, 4800)));

            juce::AudioBuffer<float> quiet (2, 4800);
            for (int i = 0; i < 4800; ++i) { quiet.setSample (0, i, 0.25f * std::sin ((float) i * 0.05f)); quiet.setSample (1, i, 0.0f); }
            SafetyLimiter lim2;
            lim2.prepare (sr);
            const float before = quiet.getMagnitude (0, 4800);
            lim2.process (quiet, 4800);
            expectEquals (quiet.getMagnitude (0, 4800), before, "quiet audio untouched");
        }

        //==========================================================================
        beginTest ("Sends: ping-pong delay lands on the dotted 8th, reverb rings");
        {
            SendFX fx;
            fx.prepare (sr, 512);
            const double spb = sr * 60.0 / 120.0;
            juce::AudioBuffer<float> verb (2, 512), delay (2, 512), out (2, 512);
            const int total = (int) (spb * 2.0);
            int firstL = -1, firstR = -1;
            float verbEnergy = 0.0f;
            for (int pos = 0; pos < total; pos += 512)
            {
                verb.clear(); delay.clear(); out.clear();
                if (pos == 0) delay.setSample (0, 0, 1.0f);
                fx.process (verb, delay, out, 0, 512, spb);
                for (int i = 0; i < 512; ++i)
                {
                    if (firstL < 0 && std::abs (out.getSample (0, i)) > 0.1f) firstL = pos + i;
                    if (firstR < 0 && std::abs (out.getSample (1, i)) > 0.05f) firstR = pos + i;
                }
            }
            expectWithinAbsoluteError (firstL, (int) (0.75 * spb), 3, "first repeat (left) after 3/16");
            expectWithinAbsoluteError (firstR, (int) (1.5 * spb), 30, "second repeat crosses to the right");

            SendFX fx2;
            fx2.prepare (sr, 512);
            for (int blk = 0; blk < 40; ++blk)
            {
                verb.clear(); delay.clear(); out.clear();
                if (blk == 0) { verb.setSample (0, 0, 1.0f); verb.setSample (1, 0, 1.0f); }
                fx2.process (verb, delay, out, 0, 512, spb);
                if (blk > 10) verbEnergy += out.getRMSLevel (0, 0, 512);
            }
            expect (verbEnergy > 0.001f, "reverb tail after 100 ms");
        }

        //==========================================================================
        beginTest ("Performance FX: stutter repeats, reverse runs backwards, tape stop halts, release returns");
        {
            const double spb = sr * 60.0 / 120.0;
            PerformanceFX fx;
            fx.prepare (sr, 512);
            juce::int64 clock = 0;
            // Input: a ramp that rises 1/48000 per sample and wraps every second (easy to read back).
            auto valueAt = [&] (juce::int64 t) { return (float) ((t % 48000) / 48000.0); };
            auto run = [&] (int blocks, std::vector<float>& rec)
            {
                juce::AudioBuffer<float> b (2, 480);
                for (int k = 0; k < blocks; ++k)
                {
                    for (int i = 0; i < 480; ++i) { b.setSample (0, i, valueAt (clock + i)); b.setSample (1, i, valueAt (clock + i)); }
                    fx.process (b, 480, spb);
                    for (int i = 0; i < 480; ++i) rec.push_back (b.getSample (0, i));
                    clock += 480;
                }
            };

            std::vector<float> rec;
            run (20, rec);                                  // 200 ms of normal play
            expectWithinAbsoluteError (rec.back(), valueAt (clock - 1), 1e-6f, "dry when idle");

            fx.setHeld (PerformanceFX::stutter, true);
            rec.clear();
            run (40, rec);                                  // 400 ms held: a 16th = 6000 samples at 120 BPM
            const int len = (int) (spb / 4.0);
            const int probe = 1000 + 2 * len;               // past the 10 ms fade-in
            expectWithinAbsoluteError (rec[(size_t) probe], rec[(size_t) (probe + len)], 1e-4f, "repeats every 16th");
            expect (fx.getActiveMode() == PerformanceFX::stutter);
            fx.setHeld (PerformanceFX::stutter, false);
            rec.clear();
            run (10, rec);
            expectWithinAbsoluteError (rec.back(), valueAt (clock - 1), 1e-6f, "back to live after release");

            fx.setHeld (PerformanceFX::reverse, true);
            rec.clear();
            run (20, rec);
            expect (rec[2000] > rec[3000], "reverse: the ramp now runs downwards");
            fx.setHeld (PerformanceFX::reverse, false);
            run (5, rec);

            fx.setHeld (PerformanceFX::tapeStop, true);
            rec.clear();
            run (200, rec);                                 // 2 s: well past 1.5 beats
            float tail = 0.0f;
            for (size_t i = rec.size() - 4800; i < rec.size(); ++i) tail = juce::jmax (tail, std::abs (rec[i]));
            expect (tail < 1e-3f, "tape stop ends in silence (" + juce::String (tail) + ")");
            fx.setHeld (PerformanceFX::tapeStop, false);
            rec.clear();
            run (5, rec);
            expectWithinAbsoluteError (rec.back(), valueAt (clock - 1), 1e-6f, "live again");
            expectEquals (fx.getActiveMode(), -1);
        }
    }
};

static FeatureTests featureTests;
