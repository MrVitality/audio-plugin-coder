#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;   // message manager for tests that need it

    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);

    const juce::String category = argc > 1 ? juce::String (argv[1]) : juce::String ("Mania");
    runner.runTestsInCategory (category);

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        if (auto* r = runner.getResult (i))
            failures += r->failures;

    std::printf ("\n%s: %d test group(s), %d failure(s)\n", failures == 0 ? "PASS" : "FAIL",
                 runner.getNumResults(), failures);
    return failures == 0 ? 0 : 1;
}
