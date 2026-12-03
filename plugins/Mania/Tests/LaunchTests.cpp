// Tests for launch quantise: lanes starting / stopping on the beat or bar grid.
#include "TestHelpers.h"
#include "engine/LaunchQuantiser.h"

using namespace mania;

class LaunchTests : public juce::UnitTest
{
public:
    LaunchTests() : juce::UnitTest ("Launch quantise", "Mania") {}

    void runTest() override
    {
        using Q = LaunchQuantiser<3>;
        constexpr double bar = 4.0;

        beginTest ("Grid lines");
        {
            expectWithinAbsoluteError (Q::nextLine (5.3, bar), 8.0, 1e-12);
            expectWithinAbsoluteError (Q::nextLine (8.0, bar), 8.0, 1e-12, "on the line: that line");
            expectWithinAbsoluteError (Q::nextLine (8.0 + 1e-9, bar), 8.0, 1e-12, "a hair after the line still belongs to it");
            expectWithinAbsoluteError (Q::nextLine (8.0 + 5e-5, bar), 8.0, 1e-12, "one sample late (126 BPM, 48 kHz) still belongs to it");
            expectWithinAbsoluteError (Q::nextLine (8.01, bar), 12.0, 1e-12, "clearly after the line: the next one");
            expectWithinAbsoluteError (Q::nextLine (7.999, bar), 8.0, 1e-12);
            expectWithinAbsoluteError (Q::nextLine (5.3, 1.0), 6.0, 1e-12, "1 beat grid");
            expectWithinAbsoluteError (Q::nextLine (5.3, 16.0), 16.0, 1e-12, "4 bar grid");
            expectWithinAbsoluteError (Q::nextLine (5.3, 0.0), 5.3, 1e-12, "grid off: straight away");
            expectWithinAbsoluteError (Q::nextLine (-1.5, bar), 0.0, 1e-12, "pre-roll");
        }

        beginTest ("Stop waits for the next bar, then happens on it");
        {
            Q q;
            q.reset (0, true);
            q.request (0, false, 5.3, bar, true);
            expect (q.isOn (0) && q.isPending (0) && ! q.wants (0));

            double at = 0.0;
            expect (q.nextSwitch (5.3, 9.0, at));
            expectWithinAbsoluteError (at, 8.0, 1e-12);
            expect (! q.nextSwitch (5.3, 8.0, at), "the line itself is not inside (5.3, 8.0)");

            q.advance (7.99);
            expect (q.isOn (0), "still playing before the bar");
            q.advance (8.0);
            expect (! q.isOn (0) && ! q.isPending (0), "stopped on the bar");
        }

        beginTest ("Changing your mind before the line cancels it");
        {
            Q q;
            q.reset (0, true);
            q.request (0, false, 5.3, bar, true);
            q.request (0, true, 6.0, bar, true);
            expect (! q.isPending (0));
            q.advance (8.5);
            expect (q.isOn (0), "never stopped");
        }

        beginTest ("Transport stopped or grid off");
        {
            Q q;
            q.reset (0, false);
            q.request (0, true, 5.3, bar, false);
            expect (q.isOn (0), "stopped transport: at once");

            Q g;
            g.reset (1, true);
            g.request (1, false, 5.3, 0.0, true);
            expect (g.isOn (1) && g.isPending (1), "grid off: due at its own position");
            g.advance (5.3);
            expect (! g.isOn (1));

            Q s;
            s.reset (2, true);
            s.request (2, false, 5.3, bar, true);
            s.settle();
            expect (! s.isOn (2) && ! s.isPending (2), "settle applies pending switches");
        }

        beginTest ("Several lanes share the line; earliest switch wins");
        {
            Q q;
            for (int i = 0; i < Q::size; ++i)
                q.reset (i, true);
            q.request (0, false, 1.2, 1.0, true);    // next beat: 2.0
            q.request (1, false, 1.2, bar, true);    // next bar: 4.0
            double at = 0.0;
            expect (q.nextSwitch (1.2, 10.0, at));
            expectWithinAbsoluteError (at, 2.0, 1e-12);
            q.advance (2.0);
            expect (! q.isOn (0) && q.isOn (1) && q.isOn (2));
            expect (q.nextSwitch (2.0, 10.0, at));
            expectWithinAbsoluteError (at, 4.0, 1e-12);
        }

        beginTest ("Transport jump re-aims a pending switch");
        {
            Q q;
            q.reset (0, false);
            q.request (0, true, 61.0, bar, true);   // due at 64
            q.rebase (1.0, bar);                     // loop brace jumped back to beat 1
            double at = 0.0;
            expect (q.nextSwitch (1.0, 100.0, at));
            expectWithinAbsoluteError (at, 4.0, 1e-12, "next bar after the jump, not bar 17");
        }
    }
};

static LaunchTests launchTests;
