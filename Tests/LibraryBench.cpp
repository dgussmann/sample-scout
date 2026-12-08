// Times the operations the UI runs on the message thread against a 104,000-entry library,
// while the scanner thread is adding and analysing files.
#include <juce_events/juce_events.h>
#include "Library.h"
using namespace juce;
int main()
{
    ScopedJuceInitialiser_GUI init;
    Library lib;
    while (lib.size() < 100000) Thread::sleep (100);     // wait for the saved library to load
    Thread::sleep (500);
    double worst = 0, worstSort = 0, worstGet = 0;
    for (int round = 0; round < 20; ++round)
    {
        Filter f; f.search = round % 2 ? "pack 12 kick" : "";
        const double t0 = Time::getMillisecondCounterHiRes();
        auto rows = lib.filter (f);
        const double t1 = Time::getMillisecondCounterHiRes();
        lib.sort (rows, 1 + round % 6, true);
        const double t2 = Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 40 && i < (int) rows.size(); ++i) { auto e = lib.get (rows[(size_t) i]); (void) e; }
        const double t3 = Time::getMillisecondCounterHiRes();
        worst = jmax (worst, t1 - t0); worstSort = jmax (worstSort, t2 - t1); worstGet = jmax (worstGet, t3 - t2);
        Thread::sleep (100);
    }
    printf ("entries %d  scanning %d  analysed %d\n", lib.size(), (int) lib.scanning.load(), lib.analysedCount.load());
    printf ("worst filter %.1f ms, worst sort %.1f ms, worst 40-row paint fetch %.2f ms\n", worst, worstSort, worstGet);
    return 0;
}
