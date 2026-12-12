#include "ProgressBar.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
namespace fs = std::filesystem;
using progress::DisplayMode;
using progress::Options;

void require(bool ok, const std::string& reason) {
    if (!ok) throw std::runtime_error(reason);
}

void setConfigPath(const char* path) {
#ifdef _WIN32
    const int result = _putenv_s("LIBPROGRESSBAR_CONFIG", path);
#else
    const int result = *path ? setenv("LIBPROGRESSBAR_CONFIG", path, 1) : unsetenv("LIBPROGRESSBAR_CONFIG");
#endif
    require(result == 0, "Cannot set up the environment for the test.");
}

std::string readFile(const fs::path& path) {
    std::ifstream input(path);
    require(input.good(), "Cannot open " + path.string());
    std::string text;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        text += line + '\n';
    }
    return text;
}

bool sameOptions(const Options& a, const Options& b) {
    return a.enabled == b.enabled && a.refreshInterval == b.refreshInterval && a.barWidthFraction == b.barWidthFraction &&
        a.enableProfiling == b.enableProfiling && a.showPercentage == b.showPercentage && a.showElapsedTime == b.showElapsedTime &&
        a.showIterationCount == b.showIterationCount && a.showProcessingRate == b.showProcessingRate && a.showOverallETA == b.showOverallETA &&
        a.showMovingAverageETA == b.showMovingAverageETA && a.enableColors == b.enableColors && a.decimalPlaces == b.decimalPlaces &&
        a.completedCharacter == b.completedCharacter && a.remainingCharacter == b.remainingCharacter && a.currentCharacter == b.currentCharacter &&
        a.movingAverageWindow == b.movingAverageWindow && a.minimumSamples == b.minimumSamples && a.automaticResize == b.automaticResize &&
        a.displayMode == b.displayMode && a.detectBatchMode == b.detectBatchMode && a.batchCheckpoints == b.batchCheckpoints &&
        a.showTimestamp == b.showTimestamp && a.printSummary == b.printSummary;
}

void testTemplate(const std::string& sample) {
    Options::writeDefaultConfig("default.config");
    require(readFile("default.config") == sample, "The distributed and generated templates differ.");
    Options options;
    options.load("default.config");
    require(sameOptions(options, Options{}), "The template differs from the built-in defaults.");

    std::ofstream("personal.config") << "decimal_places = 5\n";
    bool refused = false;
    try {
        Options::writeDefaultConfig("personal.config");
    } catch (const std::system_error&) {
        refused = true;
    }
    require(refused && readFile("personal.config") == "decimal_places = 5\n", "A template must never overwrite an existing file.");
}

void testDiscovery() {
    setConfigPath("");
    require(sameOptions(Options::discover(), Options{}), "Use defaults when the local file is absent.");

    std::ofstream("progressbar.config") << "\xef\xbb\xbf[General]\r\nenabled = false\r\nbar_width_fraction = 0.4 # sample\r\n";
    const Options local = Options::discover();
    require(!local.enabled && local.barWidthFraction == 0.4, "Read the working directory configuration.");

    std::ofstream("env.config") << "enable_profiling = true\n";
    setConfigPath("env.config");
    Options chosen = Options::discover();
    require(chosen.enableProfiling && chosen.enabled && chosen.barWidthFraction == Options{}.barWidthFraction, "The environment file replaces the local file.");
    chosen.load("personal.config");
    require(!chosen.enableProfiling && chosen.decimalPlaces == 5, "An explicit file replaces all previous settings.");

    setConfigPath("missing.config");
    bool reported = false;
    try {
        Options::discover();
    } catch (const std::runtime_error& error) {
        reported = std::string(error.what()).find("missing.config") != std::string::npos;
    }
    require(reported, "Report an invalid explicit file path.");
    setConfigPath("");

    fs::create_directory("child");
    fs::current_path("child");
    require(sameOptions(Options::discover(), Options{}), "Do not search parent directories.");
    fs::current_path("..");
}

void testFields() {
    std::ofstream("all.config") << R"config([general]
Enabled = FALSE
refresh_interval = 0.1
bar_width_fraction = 1
enable_profiling = true
[Display]
show_percentage = false
show_elapsed_time = false
show_iteration_count = false
show_processing_rate = false
show_overall_eta = false
show_moving_average_eta = false
enable_colors = false
decimal_places = 6
completed_character = "#"  ; Keep the comment sign inside quotes.
remaining_character = "."
current_character = ';'
[Timing]
moving_average_window = 10
minimum_samples = 1
[Terminal]
automatic_resize = false
display_mode = multi_line
detect_batch_mode = false
[Batch]
checkpoint_count = 50
show_timestamp = false
[Profiling]
print_summary = false
)config";
    Options o;
    o.load("all.config");
    require(!o.enabled && o.refreshInterval == 0.1 && o.barWidthFraction == 1 && o.enableProfiling, "Incorrect general settings.");
    require(!o.showPercentage && !o.showElapsedTime && !o.showIterationCount && !o.showProcessingRate, "Incorrect display settings.");
    require(!o.showOverallETA && !o.showMovingAverageETA && !o.enableColors && o.decimalPlaces == 6, "Incorrect ETA display.");
    require(o.completedCharacter == '#' && o.remainingCharacter == '.' && o.currentCharacter == ';', "Incorrect quoted characters.");
    require(o.movingAverageWindow == 10 && o.minimumSamples == 1, "Incorrect timing settings.");
    require(!o.automaticResize && o.displayMode == DisplayMode::MultiLine && !o.detectBatchMode, "Incorrect terminal settings.");
    require(o.batchCheckpoints == 50 && !o.showTimestamp, "Incorrect batch settings.");
    require(!o.printSummary, "Incorrect profiling settings.");
    o.reset();
    require(sameOptions(o, Options{}), "A reset must restore all built-in settings.");
}

void testInvalidInputs() {
    Options original;
    original.enabled = false;
    for (const char* bad : {"[unknown]", "unknown = 1", "no_equals", "enabled = 0", "display_mode = bad", "print_summary = sometext",
                            "moving_average_window = 0", "minimum_samples = -1", "checkpoint_count = 1.5", "refresh_interval = inf",
                            "refresh_interval = 4 s", "bar_width_fraction = 1.2", "decimal_places = 7", "checkpoint_count = 0",
                            "current_character = \"ab\"", "remaining_character = \"", "current_character = '#'x"}) {
        std::ofstream("bad.config") << "enabled = true\n# comment\n" << bad << '\n';
        bool reported = false;
        try {
            original.load("bad.config");
        } catch (const std::invalid_argument& error) {
            reported = std::string(error.what()).find("bad.config:3:") != std::string::npos;
        }
        require(reported && !original.enabled, std::string("Invalid input was accepted or changed the settings: ") + bad);
    }
    original.refreshInterval = std::numeric_limits<double>::quiet_NaN();
    try {
        original.validate();
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("Validation accepted a nonfinite refresh interval.");
}

} // namespace

int main() {
    const auto original = fs::current_path();
    const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = fs::temp_directory_path() / ("progressbar-options-" + std::to_string(timestamp));
    if (!fs::create_directory(path)) return 1;
    int result = 0;
    try {
        const auto sourceRoot = fs::absolute(__FILE__).parent_path().parent_path().parent_path();
        const auto templatePath = sourceRoot / "include" / "progressbar.config";
        const std::string sample = readFile(templatePath);
        fs::current_path(path);
        testTemplate(sample);
        testDiscovery();
        testFields();
        testInvalidInputs();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        result = 1;
    }
    fs::current_path(original);
    fs::remove_all(path);
    return result;
}
