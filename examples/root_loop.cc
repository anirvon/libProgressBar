#include "ProgressBar.h"

#include <TTree.h>

#include <chrono>
#include <cstdint>
#include <iostream>
#include <thread>

int main()
{
    // Make a small tree in memory so that the example needs no input file.
    int event = 0;
    TTree tree("events", "Example events");
    tree.Branch("event", &event, "event/I");
    for (event = 0; event < 400; ++event)
    {
        if (tree.Fill() < 0)
        {
            std::cerr << "Cannot write event " << event << '\n';
            return 1;
        }
    }

    const Long64_t entries = tree.GetEntries();
    progress::ProgressBar bar(static_cast<std::uint64_t>(entries));
    for (Long64_t entry = 0; entry < entries; ++entry)
    {
        if (tree.GetEntry(entry) < 0)
        {
            bar.finish();
            std::cerr << "Cannot read entry " << entry << '\n';
            return 1;
        }
        // Replace this delay with the event analysis.
        std::this_thread::sleep_for(std::chrono::milliseconds(75));
        bar.advance();
    }
    return 0;
}
