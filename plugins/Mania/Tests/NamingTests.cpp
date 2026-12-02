#include <juce_core/juce_core.h>
#include "library/LoopInfo.h"

using namespace mania;

class NamingTests : public juce::UnitTest
{
public:
    NamingTests() : juce::UnitTest ("Loop naming", "Mania") {}

    void expectType (const char* fileName, LoopType t)
    {
        const auto p = parseFileName (fileName);
        expect (! p.excluded, juce::String ("should not be excluded: ") + fileName);
        expectEquals (juce::String (toString (p.type)), juce::String (toString (t)), fileName);
    }

    void expectExcluded (const char* fileName)
    {
        expect (parseFileName (fileName).excluded, juce::String ("should be excluded: ") + fileName);
    }

    void expectKey (const char* fileName, const char* key)
    {
        expectEquals (parseFileName (fileName).key.toString(), juce::String (key), fileName);
    }

    void expectBpm (const char* fileName, double bpm)
    {
        const auto p = parseFileName (fileName);
        expect (p.bpm.has_value(), juce::String ("no bpm: ") + fileName);
        if (p.bpm) expectWithinAbsoluteError (*p.bpm, bpm, 0.001, fileName);
    }

    void runTest() override
    {
        beginTest ("Lane types");
        expectType ("Kick_126_Loop_01.wav", LoopType::Kick);
        expectType ("WARE_Kick_126_02.wav", LoopType::Kick);
        expectType ("BassDrum Loop 124.wav", LoopType::Kick);
        expectType ("808_Kick_Loop_128.wav", LoopType::Kick);
        expectType ("Bass_126_Am_Loop.wav", LoopType::Bass);
        expectType ("OPEN_Sub_126_Am_09.wav", LoopType::Bass);
        expectType ("Reese Bassline 174 Fm.wav", LoopType::Bass);
        expectType ("Synth_Bass_124_Gm.wav", LoopType::Bass);
        expectType ("HiHat_126_03.wav", LoopType::Hats);
        expectType ("OpenHat Loop 125.wav", LoopType::Hats);
        expectType ("Shaker_Loop_124.wav", LoopType::Hats);
        expectType ("Clap_Loop_125.wav", LoopType::Clap);
        expectType ("Snare Roll Loop 128.wav", LoopType::Clap);
        expectType ("Perc_Shaker_124.wav", LoopType::Perc);
        expectType ("Conga Loop 122 F.wav", LoopType::Perc);
        expectType ("LATE_Rim_124_02.wav", LoopType::Clap);
        expectType ("TopLoop_124_04.wav", LoopType::Tops);
        expectType ("Ride_Loop_126.wav", LoopType::Tops);
        expectType ("Chords_126_C#m.wav", LoopType::Lead);
        expectType ("Pluck Melody 128 F Major.wav", LoopType::Lead);
        expectType ("Arp_Loop_8A_124.wav", LoopType::Lead);
        expectType ("Vox_Chant_126_A.wav", LoopType::Vocal);
        expectType ("Acapella_Hook_124_Gm.wav", LoopType::Vocal);  // vocal words win over "hook"
        expectType ("Vox_Riff_126_Am.wav", LoopType::Vocal);
        expect (parseFileName ("Texture_Swirl.wav").type == LoopType::None || parseFileName ("Texture_Swirl.wav").excluded);
        expectEquals (juce::String (toString (parseFileName ("Mystery_Sound_01.wav").type)), juce::String ("NONE"));

        beginTest ("Exclusions");
        expectExcluded ("Kick_One_Shot_01.wav");
        expectExcluded ("Kick_OneShot.wav");
        expectExcluded ("Snare_Hit_05.wav");
        expectExcluded ("FX_Riser_126.wav");
        expectExcluded ("Pad_Am_120.wav");
        expectExcluded ("Drum_Loop_126_Full.wav");
        expectExcluded ("Drums_126_Groove.wav");
        expectExcluded ("Tom_Fill_124.wav");
        expectExcluded ("Crash_Cymbal_128.wav");
        expectExcluded ("Atmos_Texture_90.wav");

        beginTest ("BPM from name");
        expectBpm ("Kick_126_Loop.wav", 126);
        expectBpm ("Bass_126bpm_Am.wav", 126);
        expectBpm ("Bass 128 BPM Am.wav", 128);
        expectBpm ("Arp_8A_124.wav", 124);
        expectBpm ("Perc_Loop_01_122.wav", 122);
        expect (! parseFileName ("Kick_Loop_01.wav").bpm.has_value());
        expect (! parseFileName ("808_Kick_Loop.wav").bpm.has_value(), "808 is not a tempo");

        beginTest ("Key from name");
        expectKey ("Bass_126_Am_Loop.wav", "Am");
        expectKey ("Chords_126_C#m.wav", "C#m");
        expectKey ("Lead_F#min_124.wav", "F#m");
        expectKey ("Bass_Ebm_126.wav", "D#m");
        expectKey ("Keys_Bb_120.wav", "A#");
        expectKey ("Pluck Melody 128 F Major.wav", "F");
        expectKey ("Lead C Minor 126.wav", "Cm");
        expectKey ("Arp_8A_124.wav", "Am");
        expectKey ("Arp_8B_124.wav", "C");
        expectKey ("Pad_1A.wav", "G#m");
        expectKey ("Vox_126_A.wav", "A");           // bare letter next to a BPM number
        expectKey ("Kick_A_Loop.wav", "");          // bare letter without context is not a key
        expectKey ("Bass_Loop_126.wav", "");
        expectKey ("Dub_Chords_Gm_122.wav", "Gm");

        beginTest ("Tempo resolution");
        {
            auto t = resolveTempo (240.0 / 126.0 * 2, 126.0);
            expect (t.has_value()); expectEquals (t->bars, 2); expectWithinAbsoluteError (t->bpm, 126.0, 1e-9);

            t = resolveTempo (240.0 / 126.0 * 16, 126.0);   // 16 bars -> capped to 8
            expect (t.has_value()); expectEquals (t->bars, 8);

            expect (! resolveTempo (0.4, 126.0).has_value(), "shorter than a bar is a one-shot");

            t = resolveTempo (240.0 / 128.0 * 4, std::nullopt);   // 4 bars @128 from length
            expect (t.has_value()); expectWithinAbsoluteError (t->bpm, 128.0, 1e-6); expectEquals (t->bars, 4);

            t = resolveTempo (240.0 / 124.0 * 2 * 1.002, std::nullopt);   // slightly long bounce, still 124
            expect (t.has_value()); expectWithinAbsoluteError (t->bpm, 124.0, 1e-6);

            t = resolveTempo (240.0 / 174.0 * 8, std::nullopt);   // DnB 8 bars
            expect (t.has_value()); expectWithinAbsoluteError (t->bpm, 174.0, 1e-6); expectEquals (t->bars, 8);
        }

        beginTest ("Key distance");
        expectEquals (keyDistance ({ 9, true }, 9, true), 0);     // Am -> Am
        expectEquals (keyDistance ({ 0, false }, 9, true), 0);    // C -> Am (relative)
        expectEquals (keyDistance ({ 8, true }, 9, true), 1);     // G#m -> Am
        expectEquals (keyDistance ({ 10, true }, 9, true), -1);   // A#m -> Am
        expectEquals (keyDistance ({ 2, true }, 9, true), -5);    // Dm -> Am
        expectEquals (keyDistance ({ 3, true }, 9, true), 6 - 12); // tritone

        beginTest ("KEY shift rules");
        {
            KeySettings am { true, 9, true };
            LoopInfo bass; bass.type = LoopType::Bass; bass.key = { 8, true };          // G#m
            expectEquals (keyShiftFor (bass, LoopType::Bass, am), 1);
            bass.key = { 7, true };                                                       // Gm: 2 away -> untouched
            expectEquals (keyShiftFor (bass, LoopType::Bass, am), 0);

            LoopInfo vox; vox.type = LoopType::Vocal; vox.key = { 8, true };
            expectEquals (keyShiftFor (vox, LoopType::Vocal, am), 0);                    // vocals never

            LoopInfo perc; perc.type = LoopType::Perc; perc.key = { 6, false };           // F# -> E (fifth of A) = -2
            expectEquals (keyShiftFor (perc, LoopType::Perc, am), -2);
            perc.key = { 11, false };                                                     // B -> A = -2, B -> E = +5
            expectEquals (keyShiftFor (perc, LoopType::Perc, am), -2);

            KeySettings off { false, 9, true };
            bass.key = { 8, true };
            expectEquals (keyShiftFor (bass, LoopType::Bass, off), 0);
        }

        beginTest ("Spin candidates");
        {
            std::vector<LoopInfo> pool (4);
            pool[0].type = LoopType::Bass; pool[0].key = { 9, true };    // Am
            pool[1].type = LoopType::Bass; pool[1].key = { 2, true };    // Dm (out of reach)
            pool[2].type = LoopType::Bass;                               // unknown key
            pool[3].type = LoopType::Kick;
            auto c = spinCandidates (pool, LoopType::Bass, { true, 9, true });
            expectEquals ((int) c.size(), 1); expectEquals (c[0], 0);
            c = spinCandidates (pool, LoopType::Bass, { false, 9, true });
            expectEquals ((int) c.size(), 3);
            c = spinCandidates (pool, LoopType::Bass, { true, 7, false });   // G major: Am(=C) is 5 away, Dm(=F) 2 -> all
            expectEquals ((int) c.size(), 3);
            c = spinCandidates (pool, LoopType::Kick, { true, 9, true });
            expectEquals ((int) c.size(), 1);
        }
    }
};

static NamingTests namingTests;
