// Add the installed include directory to the ROOT include path before loading this macro.
#include "ProgressBar.h"

#include <TTree.h>
#include <chrono>
#include <cstdint>
#include <thread>

void root_loop(TTree& tree, double demoSeconds = 30.0)
{
    const Long64_t entries = tree.GetEntries();
    if (entries <= 0) return;

    const auto start = std::chrono::steady_clock::now();
    progress::ProgressBar bar(static_cast<std::uint64_t>(entries));

    for (Long64_t entry = 0; entry < entries; ++entry)
    {
        if (tree.GetEntry(entry) < 0) break;
        // Analyze the event here.
        if (demoSeconds > 0) std::this_thread::sleep_until(start + std::chrono::duration<double>(demoSeconds * (entry + 1) / entries));

        bar.advance();
    }
}
