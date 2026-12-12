#include "ProgressBar.h"
#include "benchmarks/Workload.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv)
{
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    try
    {
        const bool quick = argc > 1 && std::string(argv[1]) == "--quick";
        const int configArg = quick ? 2 : 1;
        if (argc > configArg + 1) throw std::invalid_argument("Usage: profiling [--quick] [configuration file]");
        const auto defaultConfig = std::filesystem::path(__FILE__).parent_path() / "profiling.config";
        progress::Options options;
        options.load(argc > configArg ? argv[configArg] : defaultConfig.string());

        // Use a short trial to select about 10 seconds of work for each of the three runs.
        benchmark::NoBar noBar;
        constexpr int rounds = 50;
        constexpr int trialEvents = 200000;
        int events = trialEvents;
        if (!quick)
        {
            const auto trial = benchmark::run(noBar, trialEvents, rounds);
            const double eventsPerSecond = trialEvents / std::max(trial.seconds, 0.001);
            events = static_cast<int>(std::clamp(10.0 * eventsPerSecond, 1.0, 100000000.0));
        }

        std::cerr << "1/3  Loop with profiling " << (options.enableProfiling ? "on" : "off") << " (" << events << " events)\n";
        const auto totalEvents = static_cast<std::uint64_t>(events);
        progress::ProgressBar bar(totalEvents, options);
        const auto measured = benchmark::run(bar, events, rounds);

        // The last advance() ends the measurement.
        const auto stats = bar.getPerformanceStats();
        if (!options.printSummary) bar.printPerformanceReport(std::cout);
        std::cout << std::fixed << std::setprecision(6);
        if (stats.enabled && stats.calls > 0)
        {
            std::cout << "Mean time per call (ns)   " << 1.e9 * stats.progressSeconds / stats.calls << '\n';
        }

        // Compare the same calculation with and without progress updates. Leave profiling off in both runs.
        std::cerr << "\n2/3  Loop without a progress bar" << (quick ? "\n" : " (about 10 seconds)\n");
        const auto baseline = benchmark::run(noBar, events, rounds);
        std::cerr << "3/3  Loop with a progress bar and profiling off\n";
        options.enableProfiling = false;
        progress::ProgressBar ordinary(totalEvents, options);
        const auto withBar = benchmark::run(ordinary, events, rounds);
        if (baseline.checksum != withBar.checksum || baseline.checksum != measured.checksum) throw std::runtime_error("The loop checksums differ");

        const double total = std::chrono::duration<double>(Clock::now() - start).count();
        std::cout << "\nLoop times for " << events << " events (one run each)\n";
        std::cout << "1  Configured bar (s)     " << measured.seconds << '\n';
        std::cout << "2  Without a bar (s)      " << baseline.seconds << '\n';
        std::cout << "3  Bar, profiling off (s) " << withBar.seconds << '\n';
        std::cout << "Setup and all runs (s)    " << total << '\n';
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
