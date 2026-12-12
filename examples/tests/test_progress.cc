#include "ProgressBar.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

static void require(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

int main()
{
    progress::Options options;
    options.showTimestamp = false;
    options.minimumSamples = 1;
    for (unsigned n = 0; n < 5; ++n) {
        progress::ProgressBar bar(n, options);
        bar.update(0);
        for (unsigned i = 0; i < n; ++i) bar.advance();
        bar.finish();
        const auto state = bar.snapshot();
        require(state.completed == n && state.overallETA == 0 && state.recentETA == 0, "Tiny loop did not complete");
    }

    progress::ProgressBar first(100, options);
    progress::ProgressBar second(1000, options);
    first.advance(5);
    first.refresh();
    second.update(800);
    first.update(10);
    first.finish();
    first.advance();
    require(first.snapshot().completed == 10 && second.snapshot().completed == 800, "Interleaved counts or early stop");
    require(first.snapshot().elapsed == first.snapshot().elapsed, "Elapsed time changed after finish");
    bool rejected = false;
    try { second.update(799); } catch (const std::out_of_range&) { rejected = true; }
    require(rejected, "Reversed count");
    rejected = false;
    try { second.advance(201); } catch (const std::out_of_range&) { rejected = true; }
    require(rejected, "Excess count");
    second.advance(200);

    progress::ProgressBar stream(options);
    stream.advance(15);
    stream.finish();
    require(!stream.snapshot().hasTotal && !stream.snapshot().overallETA && stream.snapshot().completed == 15, "Unknown total");
    options.enabled = false;
    progress::ProgressBar disabled(5000000000ULL, options);
    disabled.update(4999999999ULL);
    disabled.advance();
    require(disabled.snapshot().completed == 5000000000ULL, "Disabled counter");
    progress::ProgressBar large(options);
    large.update(UINT64_MAX - 2);
    rejected = false;
    try { large.advance(3); } catch (const std::overflow_error&) { rejected = true; }
    require(rejected, "Counter overflow");
    large.finish();

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto scratch = std::filesystem::temp_directory_path() / ("progressbar-api-" + std::to_string(stamp));
    require(std::filesystem::create_directory(scratch), "Cannot create test directory");
    const auto config = scratch / "explicit.config";
    std::ofstream(config) << "[General]\nenabled = false\n";
    progress::ProgressBar explicitConfig(42, config.string());
    explicitConfig.update(42);
    require(!explicitConfig.getPerformanceStats().enabled, "Unexpected profiling");

    options.enabled = true;
    options.enableProfiling = true;
    options.printSummary = false;
#ifdef PROGRESSBAR_DISABLE_PROFILING
    rejected = false;
    try { progress::ProgressBar bar(2, options); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "Build without profiling must reject an explicit request");
#else
    std::ostringstream output;
    auto* previous = std::cerr.rdbuf(output.rdbuf());
    progress::ProgressBar profiled(1000, options);
    for (unsigned i = 0; i < 1000; ++i) profiled.advance();
    profiled.finish();
    std::cerr.rdbuf(previous);
    const std::string heading = "libProgressBar performance report";
    require(output.str().find(heading) == std::string::npos, "Unexpected automatic summary");
    const auto stats = profiled.getPerformanceStats();
    require(stats.enabled && stats.calls == 1000 && stats.redraws > 0 && stats.bytesWritten > 0, "Incorrect profiling counts");
    if (!progress::terminal::Display{}.isTerminal()) require(stats.redraws == 20, "Unexpected checkpoint count");
    require(stats.elapsedSeconds >= stats.progressSeconds && stats.fraction() <= 1.0, "Incorrect wall times");
    std::ostringstream summary;
    profiled.printPerformanceReport(summary);
    const std::string text = summary.str();
    require(text.find(heading) != std::string::npos && text.find(heading) == text.rfind(heading), "Manual report missing or duplicated");
    require(text.find("Progress calls") != std::string::npos && text.find("Measured time in bar") != std::string::npos, "Incomplete report");
#endif
    std::filesystem::remove(config);
    std::filesystem::remove(scratch);
}
