#include "ProgressBar.h"
#include "Workload.h"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

static benchmark::Result measure(const std::string& name, int events, int rounds)
{
    if (name == "baseline") {
        benchmark::NoBar noBar;
        return benchmark::run(noBar, events, rounds);
    }
    progress::Options options;
    options.enabled = name != "disabled";
    options.enableProfiling = name == "profiled";
    options.printSummary = false;
    progress::ProgressBar bar(static_cast<std::uint64_t>(events), options);
    return benchmark::run(bar, events, rounds);
}

int main(int argc, char** argv)
{
    try {
        const int events = argc > 1 ? std::stoi(argv[1]) : 200000;
        const int rounds = argc > 2 ? std::stoi(argv[2]) : 50;
        const int repeats = argc > 3 ? std::stoi(argv[3]) : 5;
        if (argc > 4 || events < 1 || rounds < 0 || repeats < 1 || repeats % 2 == 0)
            throw std::invalid_argument("Expected positive events, nonnegative rounds per event and a positive odd repeat count");

        std::vector<std::string> names{"baseline", "disabled", "enabled"};
#ifndef PROGRESSBAR_DISABLE_PROFILING
        names.push_back("profiled");
#endif
        std::vector<std::vector<double>> times(names.size());
        double checksum = 0;
        for (int trial = 0; trial < repeats; ++trial) {
            for (std::size_t i = 0; i < names.size(); ++i) {
                const auto k = (i + static_cast<std::size_t>(trial)) % names.size();
                const auto result = measure(names[k], events, rounds);
                if (trial == 0 && i == 0) checksum = result.checksum;
                if (checksum != result.checksum) throw std::runtime_error("Different workload checksums");
                times[k].push_back(result.seconds);
            }
        }
        std::cout << "mode,events,rounds,trials,median_seconds,delta_ns_per_event,checksum\n" << std::setprecision(12);
        double reference = 0;
        for (std::size_t i = 0; i < names.size(); ++i) {
            std::sort(times[i].begin(), times[i].end());
            const double median = times[i][times[i].size() / 2];
            if (i == 0) reference = median;
            std::cout << names[i] << ',' << events << ',' << rounds << ',' << repeats << ',' << median << ','
                << 1.e9 * (median - reference) / events << ',' << checksum << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
