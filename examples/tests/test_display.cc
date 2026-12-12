#include "ProgressBar.h"

#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

using progress::DisplayMode;
using progress::Options;
using progress::Snapshot;
using progress::terminal::Display;

static void require(bool condition, const char* error) {
    if (!condition) throw std::runtime_error(error);
}

static void checkWidths(const Snapshot& s, Options opts) {
    for (const auto mode : {DisplayMode::Auto, DisplayMode::SingleLine, DisplayMode::MultiLine}) {
        opts.displayMode = mode;
        const auto initial = Display::layout(opts, s, 200);
        for (std::size_t width = 0; width <= 250; ++width) {
            const auto lines = Display::layout(opts, s, width);
            require(lines.empty() == (width <= 1), "Incorrect handling of a terminal with one or zero columns");
            require(lines.size() <= (mode == DisplayMode::MultiLine ? 2u : 1u), "Unexpected extra rows");
            for (const auto& line : lines) {
                require(!line.empty() && line.size() < width, "Keep the last column free to avoid a line wrap");
                for (char ch : line) require(ch >= ' ' && ch <= '~', "Measure plain text before styling the rows");
            }
        }
        require(Display::layout(opts, s, 200) == initial, "The original layout must return when the terminal expands");
    }
}

static void checkStableBar(const Options& opts, std::size_t columns) {
    const struct {
        Snapshot snapshot;
        const char* percentage;
    } cases[] = {
        {{0, 400, true, 0, 0, std::nullopt, std::nullopt}, "  0.00%"},
        {{26, 400, true, 0.001, 26000, 0.014, 0.013}, "  6.50%"},
        {{143, 400, true, 3661, 0.039, 6580, 12345}, " 35.75%"},
        {{400, 400, true, 9000, 0.044, 0, 0}, "100.00%"}
    };
    const auto end = Display::layout(opts, cases[0].snapshot, columns).front().find(']');
    require(end != std::string::npos, "The progress bar is missing");
    if (columns == 209) require(end == 103, "Use 104 columns for the bar, including the brackets");
    for (const auto& test : cases) {
        const auto lines = Display::layout(opts, test.snapshot, columns);
        const auto& bar = lines.front();
        require(bar.find('[') == 0 && bar.find(']') == end, "Keep the brackets in the same columns as the values change");
        require(bar.size() < columns, "Keep the last column free");
        if (opts.displayMode == DisplayMode::MultiLine) {
            require(bar.substr(end + 1) == std::string(" ") + test.percentage, "Align the percentage on the first line");
            require(lines.size() == 2 && lines.back().find("[ETA ") == 0, "Show the estimates together on the second line");
        } else {
            require(bar.find(std::string("] ") + test.percentage + " [ETA") == end, "Align the percentage and the start of the estimate group");
        }
    }
}

static void checkAlignment() {
    Options opts;
    require(opts.barWidthFraction == 0.50, "Use half of the available width by default");
    checkStableBar(opts, 209);
    checkStableBar(opts, 80);
    opts.displayMode = DisplayMode::SingleLine;
    opts.barWidthFraction = 0.95;
    checkStableBar(opts, 221);
    opts.displayMode = DisplayMode::MultiLine;
    opts.barWidthFraction = 1.0;
    checkStableBar(opts, 80);

    opts = Options{};
    const Snapshot s{100, 400, true, 1, 100, 3, 3};
    opts.decimalPlaces = 0;
    require(Display::layout(opts, s, 209).front().find("]  25% [ETA") == 103, "Allow three integer digits at zero decimal places");
    opts.decimalPlaces = 6;
    require(Display::layout(opts, s, 209).front().find("]  25.000000% [ETA") == 103, "Allow all six decimal places");
}

static void checkSeparators() {
    Options opts;
    opts.showTimestamp = false;
    const Snapshot s{400, 400, true, 12, 33.10, 0, 0};
    const std::string plain = "100.00% ETA 0s Recent 0s Elapsed 12s 400/400 33.10/s";
    const std::string separated = "100.00% [ETA 0s | Recent 0s]  Elapsed 12s | 400/400 | 33.10/s";
    for (const auto width : {80u, 209u}) {
        const auto line = Display::layout(opts, s, width).front();
        require(line.substr(line.find(']') + 2) == separated, "Separate the status fields when space permits");
    }
    const auto narrow = Display::layout(opts, s, 74).front();
    require(narrow.substr(narrow.find(']') + 2) == "100.00% [ETA 0s | Recent 0s] Elapsed 12s 400/400 33.10/s", "Give the estimates priority");
    require(Display::checkpoint(opts, s, true) == "Done " + plain + "\n", "Keep the plain text format for log files");

    opts.enableColors = false;
    require(Display::layout(opts, s, 209).front().substr(105) == separated, "Keep the group visible without color");
    opts.showPercentage = opts.showOverallETA = opts.showElapsedTime = opts.showProcessingRate = false;
    const auto partial = Display::layout(opts, s, 209).front();
    require(partial.substr(partial.find(']') + 2) == "Recent 0s  400/400", "Do not add brackets around a single estimate");
}

static void checkFields() {
    Options opts;
    Snapshot s{600000, 1000000, true, 3600, 166.6667, 2400, 4800};
    checkWidths(s, opts);
    const auto line = Display::layout(opts, s, 80).front();
    require(line.find("ETA 40m") != std::string::npos, "The overall estimate is missing");
    require(line.find("Recent 1h20m") != std::string::npos, "The recent estimate is missing");
    require(line.find("60.00%") != std::string::npos, "Missing percentage");
    require(Display::layout(opts, s, 16).front().find("ETA 40m") != std::string::npos, "Keep the first estimate where possible");

    opts.displayMode = DisplayMode::MultiLine;
    opts.barWidthFraction = 0.5;
    const auto multi = Display::layout(opts, s, 101);
    require(multi.size() == 2 && multi.front().find(']') == 49, "Use the requested fraction of the available width");
    require(multi.back().find("600000/1000000") != std::string::npos, "Missing iteration count");
    require(multi.back().find("166.67/s") != std::string::npos, "Missing rate");
    require(Display::layout(opts, s, 101, false).size() == 1, "A terminal with one row needs a single line");

    s.overallETA.reset();
    s.recentETA.reset();
    require(Display::layout(opts, s, 101).back().find("[ETA -- | Recent --]") == 0, "Unknown time must be distinct from zero");
    s.hasTotal = false;
    checkWidths(s, opts);
    const auto unknown = Display::layout(opts, s, 101).front();
    require(unknown.find("ETA") == std::string::npos && unknown.find('%') == std::string::npos, "Do not estimate an unknown total");
    require(unknown.find("600000") != std::string::npos, "Keep the completed count for an unknown total");

    s = {10000000000ULL, 10000000001ULL, true, 10, 1e9, 0.00001, 0.00001};
    checkWidths(s, opts);
    require(Display::layout(opts, s, 101).front().find("100.00%") == std::string::npos, "Do not round an unfinished run to 100 percent");
    ++s.completed;
    const auto complete = Display::layout(opts, s, 101).front();
    require(complete.find("100.00%") != std::string::npos && complete.find('>') == std::string::npos, "The bar must fill at completion");

    opts.showPercentage = opts.showOverallETA = opts.showMovingAverageETA = false;
    opts.showElapsedTime = opts.showIterationCount = opts.showProcessingRate = false;
    opts.completedCharacter = '#';
    opts.barWidthFraction = 1.0;
    checkWidths(s, opts);
    require(Display::layout(opts, s, 11).front() == "[########]", "The bar must support custom characters with no statistics");
    s.hasTotal = false;
    checkWidths(s, opts);
    checkWidths({0, 0, true, 0, 0, 0, 0}, Options{});
}

static void checkBatch() {
    Options opts;
    opts.showTimestamp = false;
    Snapshot s{9, 10, true, 1.0, 9.0, 0.1, 0.1};
    const auto row = Display::checkpoint(opts, s, false);
    require(row.find("Progress 90.00%") == 0 && row.find("9/10") != std::string::npos, "A checkpoint must show the correct progress");
    require(row.find_first_of("\r\033") == std::string::npos && row.find('\n') == row.size() - 1, "Use one plain line per checkpoint");
    require(Display::checkpoint(opts, s, true).find("Stopped") == 0, "An early exit is not a completed loop");
    s.completed = s.total;
    s.overallETA = s.recentETA = 0;
    require(Display::checkpoint(opts, s, true).find("Done 100.00%") == 0, "Show completion on the last checkpoint");
}

int main() {
    try {
        checkAlignment();
        checkSeparators();
        checkFields();
        checkBatch();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
