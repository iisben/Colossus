// Custom Catch2 main: brings up JUCE's message manager so processors, APVTS and
// editors can be created exactly as a host would.
#include <catch2/catch_session.hpp>
#include <juce_events/juce_events.h>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    return Catch::Session().run (argc, argv);
}
