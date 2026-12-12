#include "ProgressBar.h"

#include <chrono>
#include <cstdint>
#include <thread>

int main()
{
    constexpr std::uint64_t total = 400;
    progress::ProgressBar bar(total);

    for (std::uint64_t i = 0; i < total; ++i)
    {
        // Simulate a change in processing speed halfway through the run.
        std::this_thread::sleep_for(std::chrono::milliseconds(i < total / 2 ? 50 : 100));

        bar.advance();
    }
}
