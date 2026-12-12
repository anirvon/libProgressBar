#pragma once

#include <chrono>
#include <cmath>
#include <cstdint>

// Every reporter sees the same input and returns the same checksum for the same workload.
namespace benchmark {

struct Result {
    double seconds;
    double checksum;
};

struct NoBar {
    void advance() {}
};

template <class Reporter>
Result run(Reporter& reporter, int events, int rounds)
{
    using Clock = std::chrono::steady_clock;
    double checksum = 0;
    std::uint32_t seed = 42;
    const auto start = Clock::now();
    for (int i = 0; i < events; ++i) {
        seed = seed * 1664525u + 1013904223u;
        double momentum = static_cast<double>(seed) * 1.e-9;
        for (int j = 0; j < rounds; ++j) momentum = std::sqrt(momentum * momentum + 0.88) + 0.01 * std::sin(momentum);
        checksum += momentum;
        reporter.advance();
    }
    const auto end = Clock::now();
    return {std::chrono::duration<double>(end - start).count(), checksum};
}

} // namespace benchmark
