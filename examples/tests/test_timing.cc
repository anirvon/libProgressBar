#include "ProgressBar.h"

#include <cmath>
#include <cstdint>
#include <stdexcept>

static void expect(std::optional<double> value, double expected)
{
    if (!value || !std::isfinite(*value) || std::abs(*value - expected) > 1e-8) throw std::runtime_error("Incorrect estimate");
}

static void checkBenchmarkSchedules()
{
    // Use the four input schedules in the benchmark report.
    progress::timing::Estimator steady(20, 3);
    for (std::uint64_t batch = 1; batch <= 20; ++batch) steady.record(batch * 10000, batch * 10.0);
    auto state = steady.snapshot(440000, 200000, 200);
    expect(state.overallETA, 240);
    expect(state.recentETA, 240);

    auto slow = steady;
    slow.record(210000, 250);
    state = slow.snapshot(840000, 210000, 250);
    expect(state.overallETA, 750);
    expect(state.recentETA, 756);

    auto skipped = steady;
    skipped.record(220000, 220);
    skipped.record(230000, 230);
    state = skipped.snapshot(590000, 230000, 230);
    expect(state.overallETA, 360);
    expect(state.recentETA, 360);

    progress::timing::Estimator tail(20, 3);
    for (std::uint64_t count = 10000; count <= 200000; count += 10000) tail.record(count, static_cast<double>(count));
    for (std::uint64_t count = 209801; count <= 210000; ++count) tail.record(count, static_cast<double>(count));
    state = tail.snapshot(210300, 210000, 210000);
    expect(state.overallETA, 300);
    expect(state.recentETA, 300);
}

int main()
{
    checkBenchmarkSchedules();

    progress::timing::Estimator clock(2, 3);
    auto state = clock.snapshot(100, 0, 1);
    if (state.overallETA || state.recentETA || state.rate != 0) throw std::runtime_error("Invalid start");
    clock.record(0, 0);
    clock.record(10, 0);
    clock.record(10, 1);
    clock.record(10, 1);  // A duplicate redraw cannot count as a measurement.
    clock.record(20, 2);
    if (clock.snapshot(100, 20, 2).overallETA) throw std::runtime_error("Insufficient history");

    // The third interval is short in count and long in time.
    clock.record(25, 5);
    state = clock.snapshot(100, 25, 5);
    expect(state.rate, 5);
    expect(state.overallETA, 15);
    expect(state.recentETA, 20);
    expect(clock.snapshot(100, 40, 6).recentETA, 12);
    expect(clock.snapshot(100, 25, 5).recentETA, 20);
    clock.record(40, 6);
    clock.record(50, 7);
    expect(clock.snapshot(100, 50, 7).recentETA, 4);
    state = clock.snapshot(std::nullopt, 50, 7);
    if (state.hasTotal || state.overallETA || state.recentETA) throw std::runtime_error("Stream has no known total");
    expect(clock.snapshot(50, 50, 7).recentETA, 0);
    expect(clock.snapshot(0, 0, 0).overallETA, 0);

    progress::timing::Estimator one(1, 1);
    one.record(400000, 1200);
    one.record(600000, 3600);
    state = one.snapshot(1000000, 600000, 3600);
    expect(state.overallETA, 2400);
    expect(state.recentETA, 4800);

    progress::timing::Estimator wide(20, 1);
    wide.record(4000000000ULL, 40.0);
    expect(wide.snapshot(5000000000ULL, 4000000000ULL, 40.0).overallETA, 10.0);
    for (std::uint64_t i = 1; i <= 500; ++i) wide.record(4000000000ULL + i, 40.0 + static_cast<double>(i) / 10);
    expect(wide.snapshot(4000001000ULL, 4000000500ULL, 90).recentETA, 50);
}
