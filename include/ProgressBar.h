// libProgressBar for C++17. Copy this file into your project.
// To change the defaults, put progressbar.config beside this header.
// SPDX-License-Identifier: MIT
/*
MIT License

Copyright (c) 2024-2026 Anirvan Shukla

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
#pragma once

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <io.h>
#ifndef NOMINMAX
#define NOMINMAX
#define LIBPROGRESSBAR_UNDEF_NOMINMAX
#endif
#include <windows.h>
#ifdef LIBPROGRESSBAR_UNDEF_NOMINMAX
#undef LIBPROGRESSBAR_UNDEF_NOMINMAX
#undef NOMINMAX
#endif
#elif defined(__unix__) || defined(__APPLE__)
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace progress {

namespace config {

enum class DisplayMode { Auto, SingleLine, MultiLine };

struct Options {
    bool enabled = true;
    double refreshInterval = 0.25;
    double barWidthFraction = 0.50;
    bool enableProfiling = false;

    bool showPercentage = true;
    bool showElapsedTime = true;
    bool showIterationCount = true;
    bool showProcessingRate = true;
    bool showOverallETA = true;
    bool showMovingAverageETA = true;
    bool enableColors = true;
    int decimalPlaces = 2;
    char completedCharacter = '=';
    char remainingCharacter = ' ';
    char currentCharacter = '>';

    std::size_t movingAverageWindow = 20;
    std::size_t minimumSamples = 3;

    bool automaticResize = true;
    DisplayMode displayMode = DisplayMode::Auto;
    bool detectBatchMode = true;
    unsigned batchCheckpoints = 20;
    bool showTimestamp = true;

    bool printSummary = true;

    void reset() { *this = Options{}; }

    void validate() const {
        if (!(refreshInterval >= 0.000001 && refreshInterval <= 86400.0))
            throw std::invalid_argument("refresh_interval must be between 0.000001 and 86400 seconds");
        if (!(barWidthFraction > 0.0 && barWidthFraction <= 1.0))
            throw std::invalid_argument("bar_width_fraction must be greater than 0 and at most 1");
        if (decimalPlaces < 0 || decimalPlaces > 6)
            throw std::invalid_argument("decimal_places must be between 0 and 6");
        if (movingAverageWindow == 0 || movingAverageWindow > 100000)
            throw std::invalid_argument("moving_average_window must be between 1 and 100000");
        if (minimumSamples == 0 || minimumSamples > 100000)
            throw std::invalid_argument("minimum_samples must be between 1 and 100000");
        if (batchCheckpoints == 0 || batchCheckpoints > 1000000)
            throw std::invalid_argument("checkpoint_count must be between 1 and 1000000");
        if (displayMode != DisplayMode::Auto && displayMode != DisplayMode::SingleLine && displayMode != DisplayMode::MultiLine)
            throw std::invalid_argument("display_mode must be auto, single_line or multi_line");
        for (char c : {completedCharacter, remainingCharacter, currentCharacter}) {
            if (c < ' ' || c > '~') throw std::invalid_argument("use printable ASCII characters for the bar");
        }
    }

    // Load one complete set of settings. Keep the previous settings if any line is invalid.
    void load(const std::string& path) {
        std::ifstream input(path);
        if (!input) throw std::runtime_error(path + ": cannot open configuration file");

        Options parsed;
        std::set<std::string> keys;
        std::string line;
        std::size_t lineNumber = 0;
        while (std::getline(input, line)) {
            ++lineNumber;
            if (lineNumber == 1 && line.compare(0, 3, "\xef\xbb\xbf") == 0) line.erase(0, 3);
            line = trim(line);
            if (line.empty() || line.front() == '#' || line.front() == ';') continue;
            try {
                if (line.front() == '[') {
                    const std::string section = lower(trim(line.substr(0, line.find_first_of("#;"))));
                    if (section != "[general]" && section != "[display]" && section != "[timing]" && section != "[terminal]" &&
                        section != "[batch]" && section != "[profiling]") throw std::invalid_argument("unknown section " + section);
                    continue;
                }
                const auto separator = line.find('=');
                if (separator == std::string::npos) throw std::invalid_argument("expected key = value");
                const std::string key = lower(trim(line.substr(0, separator)));
                if (!keys.insert(key).second) throw std::invalid_argument("duplicate key " + key);
                parsed.assign(key, readValue(line.substr(separator + 1)));
                parsed.validate();
            } catch (const std::invalid_argument& error) {
                throw std::invalid_argument(path + ":" + std::to_string(lineNumber) + ": " + error.what());
            }
        }
        if (input.bad()) throw std::runtime_error(path + ": cannot read configuration file");
        *this = std::move(parsed);
    }

    static Options discover() {
        Options options;
        const char* path = std::getenv("LIBPROGRESSBAR_CONFIG");
        if (path && *path) {
            options.load(path);
        } else {
            // A project can override the settings beside a shared header.
            constexpr const char* filename = "progressbar.config";
            if (std::filesystem::exists(filename)) {
                options.load(filename);
            } else {
                const auto directory = std::filesystem::path(__FILE__).parent_path();
                const auto adjacent = directory / filename;
                if (!directory.empty() && std::filesystem::exists(adjacent)) options.load(adjacent.string());
            }
        }
        return options;
    }

    // Create a new template. Exclusive creation protects existing project settings.
    static void writeDefaultConfig(const std::string& path) {
        static constexpr char text[] = R"config(# libProgressBar project settings
# Omit a key or put # before it to use its built-in default.
# This file shows all settings and their defaults. No file is required.
# Specify true or false for switches. Use a decimal point for numbers.

# Common settings
[General]
enabled                 = true
refresh_interval        = 0.25       # Minimum seconds between redraws (0.000001 to 86400).
bar_width_fraction      = 0.50       # Preferred fraction of the terminal width (above 0 to 1).
enable_profiling        = false      # Measure the time that the bar uses.

# Display details
[Display]
show_percentage         = true
show_elapsed_time       = true
show_iteration_count    = true
show_processing_rate    = true
show_overall_eta        = true       # Use all completed work.
show_moving_average_eta = true       # Use recent work.
enable_colors           = true
decimal_places          = 2          # 0 to 6.

# Use one printable ASCII character per setting. Put spaces and comment signs in quotes.
completed_character     = "="
remaining_character     = " "
current_character       = ">"

[Timing]
moving_average_window   = 20         # Number of recent sample intervals (1 to 100000).
minimum_samples         = 3          # Number of samples before the first estimate (1 to 100000).

[Terminal]
automatic_resize        = true
display_mode            = auto       # auto, single_line or multi_line.
detect_batch_mode       = true       # Use plain text when the output goes to a file or pipe.

[Batch]
checkpoint_count        = 20         # Number of progress checkpoints (1 to 1000000).
show_timestamp          = true

# This setting applies only when enable_profiling is true.
[Profiling]
print_summary           = true
)config";
        std::FILE* output = std::fopen(path.c_str(), "wx");
        if (!output) throw std::system_error(errno, std::generic_category(), path + ": cannot create the configuration file");
        const auto written = std::fwrite(text, 1, sizeof(text) - 1, output);
        if (std::fclose(output) != 0 || written != sizeof(text) - 1)
            throw std::runtime_error(path + ": cannot write the complete configuration file");
    }

private:
    static std::string trim(const std::string& text) {
        const auto start = text.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) return {};
        return text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
    }

    static std::string lower(std::string text) {
        for (char& c : text) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        }
        return text;
    }

    static std::string readValue(const std::string& raw) {
        const std::string text = trim(raw);
        if (text.empty()) throw std::invalid_argument("missing value");
        if (text.front() != '"' && text.front() != '\'') return trim(text.substr(0, text.find_first_of("#;")));

        const auto end = text.find(text.front(), 1);
        if (end == std::string::npos) throw std::invalid_argument("missing closing quote");
        const std::string tail = trim(text.substr(end + 1));
        if (!tail.empty() && tail.front() != '#' && tail.front() != ';') throw std::invalid_argument("unexpected text after the closing quote");
        return text.substr(1, end - 1);
    }

    static bool boolean(const std::string& text) {
        const std::string value = lower(text);
        if (value == "true" || value == "1") return true;
        if (value == "false" || value == "0") return false;
        throw std::invalid_argument("expected true or false");
    }

    template <typename T>
    static T number(const std::string& text) {
        std::istringstream input(text);
        input.imbue(std::locale::classic());
        T value{};
        if (text.empty() || text.front() == '-' || !(input >> value) || !input.eof())
            throw std::invalid_argument("expected a nonnegative number, found '" + text + "'");
        return value;
    }

    static char character(const std::string& text) {
        if (text.size() != 1) throw std::invalid_argument("expected one printable ASCII character");
        return text.front();
    }

    void assign(const std::string& key, const std::string& value) {
        if (key == "enabled") enabled = boolean(value);
        else if (key == "refresh_interval") refreshInterval = number<double>(value);
        else if (key == "bar_width_fraction") barWidthFraction = number<double>(value);
        else if (key == "enable_profiling") enableProfiling = boolean(value);
        else if (key == "show_percentage") showPercentage = boolean(value);
        else if (key == "show_elapsed_time") showElapsedTime = boolean(value);
        else if (key == "show_iteration_count") showIterationCount = boolean(value);
        else if (key == "show_processing_rate") showProcessingRate = boolean(value);
        else if (key == "show_overall_eta") showOverallETA = boolean(value);
        else if (key == "show_moving_average_eta") showMovingAverageETA = boolean(value);
        else if (key == "enable_colors") enableColors = boolean(value);
        else if (key == "decimal_places") decimalPlaces = number<int>(value);
        else if (key == "completed_character") completedCharacter = character(value);
        else if (key == "remaining_character") remainingCharacter = character(value);
        else if (key == "current_character") currentCharacter = character(value);
        else if (key == "moving_average_window") movingAverageWindow = number<std::size_t>(value);
        else if (key == "minimum_samples") minimumSamples = number<std::size_t>(value);
        else if (key == "automatic_resize") automaticResize = boolean(value);
        else if (key == "detect_batch_mode") detectBatchMode = boolean(value);
        else if (key == "checkpoint_count") batchCheckpoints = number<unsigned>(value);
        else if (key == "show_timestamp") showTimestamp = boolean(value);
        else if (key == "print_summary") printSummary = boolean(value);
        else if (key == "display_mode") {
            const std::string mode = lower(value);
            if (mode == "auto") displayMode = DisplayMode::Auto;
            else if (mode == "single_line") displayMode = DisplayMode::SingleLine;
            else if (mode == "multi_line") displayMode = DisplayMode::MultiLine;
            else throw std::invalid_argument("display_mode must be auto, single_line or multi_line");
        } else {
            throw std::invalid_argument("unknown option " + key);
        }
    }
};

} // namespace config

using config::DisplayMode;
using config::Options;

namespace timing {

// Times are in seconds. A missing estimate means that there is too little information.
struct Snapshot {
    std::uint64_t completed = 0;
    std::uint64_t total = 0;
    bool hasTotal = false;
    double elapsed = 0;
    double rate = 0;
    std::optional<double> overallETA;
    std::optional<double> recentETA;
};

// Store cumulative counts and times. The oldest sample gives the exact span of the last N intervals.
class Estimator {
    struct Sample {
        std::uint64_t count = 0;
        double seconds = 0;
    };

    std::vector<Sample> history_;
    std::size_t next_ = 0;
    std::uint64_t samples_ = 0;
    std::size_t minimum_;
    Sample latest_;
    Sample base_;

public:
    Estimator(std::size_t window, std::size_t minimum) : history_(window), minimum_(minimum) {
        if (window == 0 || minimum == 0) throw std::invalid_argument("The sample window and minimum must be positive");
    }

    void record(std::uint64_t count, double elapsed) {
        if (count <= latest_.count || elapsed <= latest_.seconds) return;
        base_ = history_[next_];
        latest_ = {count, elapsed};
        history_[next_] = latest_;
        next_ = (next_ + 1) % history_.size();
        ++samples_;
    }

    Snapshot snapshot(std::optional<std::uint64_t> total, std::uint64_t count, double elapsed) const {
        Snapshot result;
        result.hasTotal = total.has_value();
        result.total = total.value_or(0);
        result.completed = count;
        result.elapsed = elapsed;
        if (elapsed > 0) result.rate = static_cast<double>(count) / elapsed;
        if (!total) return result;
        if (count >= *total) {
            result.overallETA = 0.0;
            result.recentETA = 0.0;
            return result;
        }

        // A query between redraws can include new work without changing the sample history.
        const bool newWork = count > latest_.count && elapsed > latest_.seconds;
        if (samples_ + newWork < minimum_ || !count || elapsed <= 0) return result;
        const auto& start = newWork ? history_[next_] : base_;
        const double remaining = static_cast<double>(*total - count);
        result.overallETA = remaining * elapsed / static_cast<double>(count);
        if (count > start.count && elapsed > start.seconds)
            result.recentETA = remaining * (elapsed - start.seconds) / static_cast<double>(count - start.count);
        return result;
    }
};

} // namespace timing

using timing::Snapshot;

namespace profiling {

struct PerformanceStats{
    bool enabled = false;
    std::uint64_t calls = 0;
    std::uint64_t clockChecks = 0;
    std::uint64_t redraws = 0;
    std::uint64_t bytesWritten = 0;
    double elapsedSeconds = 0;
    double progressSeconds = 0;
    double estimationSeconds = 0;
    double renderingSeconds = 0;
    double outputSeconds = 0;

    double fraction() const { return elapsedSeconds > 0 ? progressSeconds / elapsedSeconds : 0.0; }
    double outsideSeconds() const { return elapsedSeconds > progressSeconds ? elapsedSeconds - progressSeconds : 0.0; }
};

} // namespace profiling

using profiling::PerformanceStats;

namespace terminal {

class Display {
    struct Size {
        std::size_t columns = 80;
        std::size_t rows = 24;
    };

    // Both offsets count visible columns. Add terminal styling only after layout.
    struct Row {
        std::string text;
        std::size_t barEnd = 0;
        std::size_t primaryEnd = 0;
    };

    static bool terminal() {
#if defined(_WIN32)
        return ::_isatty(::_fileno(stderr)) != 0;
#elif defined(__unix__) || defined(__APPLE__)
        const char* term = std::getenv("TERM");
        return ::isatty(STDERR_FILENO) && (!term || std::strcmp(term, "dumb") != 0);
#else
        return false;
#endif
    }

    static bool supportsAnsi() {
#if defined(_WIN32)
        DWORD mode = 0;
        return ::GetConsoleMode(::GetStdHandle(STD_ERROR_HANDLE), &mode) && (mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
        return true;
#endif
    }

    static Size terminalSize() {
#if defined(_WIN32)
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (::GetConsoleScreenBufferInfo(::GetStdHandle(STD_ERROR_HANDLE), &info)) {
            return {std::size_t(info.srWindow.Right - info.srWindow.Left + 1), std::size_t(info.srWindow.Bottom - info.srWindow.Top + 1)};
        }
#elif defined(TIOCGWINSZ)
        struct winsize ws{};
        if (::ioctl(STDERR_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col != 0) {
            return {ws.ws_col, ws.ws_row ? std::size_t(ws.ws_row) : 24u};
        }
#endif
        return {};
    }

    enum class Reflow { None, Text, Cursor };

    static Reflow terminalReflow() {
        // A multiplexer or editor owns the pane even if it inherited WT_SESSION.
        const char* program = std::getenv("TERM_PROGRAM");
        if (std::getenv("TMUX") || std::getenv("VTE_VERSION") ||
            (program && (!std::strcmp(program, "tmux") || !std::strcmp(program, "iTerm.app") || !std::strcmp(program, "WezTerm"))))
            return Reflow::Text;
        if (program && !std::strcmp(program, "vscode")) return Reflow::None;
        if (std::getenv("WT_SESSION")) return Reflow::Cursor;
        // Direct WSL sessions do not always receive WT_SESSION from Windows.
        const char* term = std::getenv("TERM");
        if (!program && std::getenv("WSL_DISTRO_NAME") && !std::getenv("SSH_TTY") && term && !std::strcmp(term, "xterm-256color"))
            return Reflow::Cursor;
        return Reflow::None;
    }

    static std::string timestamp() {
        std::time_t now = std::time(nullptr);
        std::tm local{};
#if defined(_WIN32)
        if (::localtime_s(&local, &now) != 0) return {};
#elif defined(__unix__) || defined(__APPLE__)
        if (!::localtime_r(&now, &local)) return {};
#else
        const auto* value = std::localtime(&now);
        if (!value) return {};
        local = *value;
#endif
        char buffer[32]{};
        std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S ", &local);
        return buffer;
    }

    static std::string number(double value, int decimals) {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << std::fixed << std::setprecision(decimals) << value;
        return out.str();
    }

    static std::string duration(double seconds, bool compact = false) {
        if (!std::isfinite(seconds) || seconds < 0.0) return "--";
        if (seconds >= 3600000000.0) return "999999h+";
        if (seconds > 0 && seconds < 0.5) return "<1s";
        const auto n = static_cast<unsigned long>(seconds + 0.5);
        std::string text;
        if (n >= 3600) text = std::to_string(n / 3600) + "h";
        if (n / 60 % 60) text += std::to_string(n / 60 % 60) + "m";
        if (text.empty() || (!compact && n % 60)) text += std::to_string(n % 60) + "s";
        return text;
    }

    static long double fraction(const Snapshot& s) {
        if (!s.total || s.completed >= s.total) return 1;
        return static_cast<long double>(s.completed) / s.total;
    }

    static std::size_t decimalWidth(int digits) {
        return digits == 0 ? 0u : 1u + static_cast<std::size_t>(digits);  // Decimal point and digits.
    }

    static std::size_t percentageWidth(int digits) {
        return 4u + decimalWidth(digits);  // 100% or 100.00%
    }

    static std::string percentage(const Options& opts, const Snapshot& s, int digits, bool align = true) {
        if (!s.hasTotal || !opts.showPercentage) return {};
        double value = static_cast<double>(100 * fraction(s));
        if (s.completed < s.total) value = (std::min)(value, 100.0 - std::pow(10.0, -digits));
        auto text = number(value, digits) + "%";
        if (align && text.size() < percentageWidth(digits)) text.insert(0, percentageWidth(digits) - text.size(), ' ');
        return text;
    }

    static void append(std::string& dest, const std::string& part, const char* separator = " ") {
        if (part.empty()) return;
        if (!dest.empty()) dest += separator;
        dest += part;
    }

    static std::string compactEstimates(const Options& opts, const Snapshot& s, std::size_t limit, const std::string& pct) {
        std::string text = pct;
        if (opts.showOverallETA) {
            append(text, "ETA " + duration(s.overallETA.value_or(-1), true));
            if (text.size() > limit) return pct;
        }
        if (opts.showMovingAverageETA) {
            const char* label = opts.showOverallETA ? "| " : "Recent ";
            const auto recent = label + duration(s.recentETA.value_or(-1), true);
            if (text.size() + !text.empty() + recent.size() <= limit) append(text, recent);
        }
        return text;
    }

    static Row details(const Options& opts, const Snapshot& s, std::size_t limit, const std::string& pct = {}) {
        const bool terminalRow = limit != std::string::npos;
        Row row{pct};
        std::string estimates;
        if (s.hasTotal && opts.showOverallETA) estimates = "ETA " + duration(s.overallETA.value_or(-1));
        if (s.hasTotal && opts.showMovingAverageETA) {
            const auto recent = "Recent " + duration(s.recentETA.value_or(-1));
            const auto pairWidth = estimates.size() + recent.size() + sizeof("[ | ]") - 1;
            if (terminalRow && !estimates.empty() && pct.size() + !pct.empty() + pairWidth <= limit) {
                estimates = "[" + estimates + " | " + recent + "]";
            } else {
                append(estimates, recent);
            }
        }
        append(row.text, estimates);
        if (row.text.size() > limit) {
            row.text = compactEstimates(opts, s, limit, pct);
            row.primaryEnd = row.text.size();
            return row;
        }
        row.primaryEnd = row.text.size();

        std::string elapsed, count, rate;
        if (opts.showElapsedTime) elapsed = "Elapsed " + duration(s.elapsed);
        if (opts.showIterationCount) {
            count = std::to_string(s.completed);
            if (s.hasTotal) count += "/" + std::to_string(s.total);
        }
        if (opts.showProcessingRate) rate = (s.rate > 0.0 && std::isfinite(s.rate) ? number(s.rate, opts.decimalPlaces) : "--") + std::string("/s");

        // Keep the same statistics when there is only room for single spaces.
        std::string plain, separated;
        const auto available = limit - row.primaryEnd;
        const auto gap = row.primaryEnd ? 1u : 0u;
        for (const auto* field : {&elapsed, &count, &rate}) {
            if (gap + plain.size() + !plain.empty() + field->size() > available) continue;
            append(plain, *field);
            if (terminalRow) append(separated, *field, " | ");
        }
        const bool extraSpace = terminalRow && gap && gap + plain.size() < available;
        const bool useDividers = terminalRow && gap + extraSpace + separated.size() <= available;
        append(row.text, useDividers ? separated : plain, extraSpace ? "  " : " ");
        return row;
    }

    static std::size_t barLength(const Options& opts, const Snapshot& s, std::size_t width, bool multiLine) {
        const auto preferred = (std::max)(std::size_t{1}, std::size_t(static_cast<double>(width) * opts.barWidthFraction));
        // Each sizeof includes one column for the separator before the field.
        // Only the settings, the total and the terminal size can change the bar length.
        std::size_t fields = opts.showPercentage ? percentageWidth(opts.decimalPlaces) + 1 : 0;
        if (!multiLine) {
            if (opts.showOverallETA) fields += sizeof("ETA 99h59m59s");
            if (opts.showMovingAverageETA) fields += sizeof("Recent 99h59m59s");
            if (opts.showElapsedTime) fields += sizeof("Elapsed 99h59m59s");
            if (opts.showIterationCount) fields += 2 * std::to_string(s.total).size() + 2;
            if (opts.showProcessingRate) fields += sizeof("999999/s") + decimalWidth(opts.decimalPlaces);
        }
        if (!fields) return preferred;
        // On narrow terminals, shorten the text before giving up the last few cells of the bar.
        const auto minimum = (std::min)(std::size_t{16}, width / 4);
        const auto available = (std::max)(minimum, width - (std::min)(fields, width));
        const auto length = (std::min)(available, preferred);
        return length < 4 ? 0 : length;
    }

    static Row withBar(const Options& opts, const Snapshot& s, std::size_t length, Row row) {
        if (length < 3) {
            if (!row.text.empty()) return row;
            return {std::string(1, s.completed < s.total ? opts.currentCharacter : opts.completedCharacter), 1, 1};
        }
        const auto count = length - 2;
        const auto done = s.completed < s.total ? (std::min)(count - 1, std::size_t(count * fraction(s))) : count;
        std::string result(length, opts.remainingCharacter);
        result.front() = '[';
        result.back() = ']';
        result.replace(1, done, done, opts.completedCharacter);
        if (done < count) result[1 + done] = opts.currentCharacter;
        row.barEnd = length;
        row.primaryEnd = row.primaryEnd ? length + 1 + row.primaryEnd : length;
        if (!row.text.empty()) result += ' ';
        row.text.insert(0, result);
        return row;
    }

    bool isTty_ = terminal();
    bool ansi_ = isTty_ && supportsAnsi();
    Reflow reflow_ = ansi_ ? terminalReflow() : Reflow::None;
    Size size_{};
    bool measured_ = false;
    std::size_t lastDecrease_ = 0;
    std::vector<std::size_t> previous_;

    std::size_t occupiedRows(std::size_t columns) const {
        std::size_t rows = previous_.size();
        if (reflow_ != Reflow::None) {
            for (std::size_t i = 0; i < previous_.size(); ++i) {
                // Windows Terminal also wraps the cursor cell after the last space.
                // Earlier rows end with a hard newline and only wrap their text.
                const bool cursor = reflow_ == Reflow::Cursor && i + 1 == previous_.size();
                const auto cells = previous_[i] + cursor;
                if (cells) rows += (cells - 1) / columns;
            }
        }
        return (std::min)(rows, size_.rows);
    }

    std::string erase() const {
        if (!ansi_) return "\r";
        const auto rows = occupiedRows(size_.columns);
        std::string out = "\r\033[K";
        for (std::size_t i = 1; i < rows; ++i) out += "\033[A\r\033[K";
        return out;
    }

    std::string frame(const Options& opts, const Snapshot& s, bool final, bool scheduled) {
        std::size_t margin = 0;
        if (isTty_ && (opts.automaticResize || !measured_)) {
            const auto current = terminalSize();
            if (scheduled && measured_ && current.columns <= size_.columns) {
                // A terminal can report the same width twice during a continuous drag.
                const auto decrease = size_.columns - current.columns;
                margin = (std::max)(lastDecrease_, decrease);
                lastDecrease_ = decrease;
            } else {
                lastDecrease_ = 0;
            }
            size_ = current;
            measured_ = true;
        }
        auto columns = size_.columns;
        if (margin && !final && !previous_.empty()) {
            // Allow for a pending size change and one more step before the next redraw.
            // Keep the last good frame if we cannot tell which rows to erase.
            if (margin >= columns || occupiedRows(columns) != occupiedRows(columns - margin)) return {};
            columns -= (std::min)(columns / 2, 2 * margin);
        }
        auto lines = rows(opts, s, columns, ansi_ && size_.rows > 1);
        if (isTty_ && !final && !lines.empty()) {
            // Leave a gap before the cursor and keep the last terminal column free.
            auto& last = lines.back().text;
            last.append((std::min)(std::size_t{4}, columns - 1 - last.size()), ' ');
        }
        std::string out = erase();
        const std::size_t lastWidth = previous_.empty() ? 0 : previous_.front();
        previous_.clear();
        const bool completed = final && (!s.hasTotal || s.completed == s.total);
        for (const auto& line : lines) {
            if (!previous_.empty()) out += "\r\n";
            if (ansi_ && opts.enableColors && line.primaryEnd) {
                out += completed ? "\033[32m" : "\033[36m";
                out.append(line.text, 0, line.barEnd);
                if (line.primaryEnd > line.barEnd) {
                    out += "\033[1m";
                    out.append(line.text, line.barEnd, line.primaryEnd - line.barEnd);
                }
                out += "\033[0m";
                out.append(line.text, line.primaryEnd);
            } else {
                out += line.text;
            }
            previous_.push_back(line.text.size());
            if (!ansi_ && lastWidth > line.text.size()) out.append((std::min)(lastWidth, size_.columns - 1) - line.text.size(), ' ');
        }
        if (final) {
            out += '\n';
            previous_.clear();
        }
        return out;
    }

    static std::vector<Row> rows(const Options& opts, const Snapshot& s, std::size_t columns, bool allowMultiLine) {
        if (columns <= 1) return {};
        const auto width = columns - 1;
        if (!s.hasTotal) {
            auto info = details(opts, s, width);
            if (info.text.empty()) info.text = std::string("Working").substr(0, width);
            return {info};
        }
        const bool multiLine = allowMultiLine && opts.displayMode == DisplayMode::MultiLine;
        const auto length = barLength(opts, s, width, multiLine);
        const auto limit = length == 0 ? width : width - (std::min)(width, length + 1);
        // Choose the precision from the available columns, independent of the current estimates.
        const auto firstEstimate = opts.showOverallETA ? sizeof("ETA 99h59m") : (opts.showMovingAverageETA ? sizeof("Recent 99h59m") : 0);
        const int digits = percentageWidth(opts.decimalPlaces) + (multiLine ? 0 : firstEstimate) <= limit ? opts.decimalPlaces : 0;
        const auto pct = percentageWidth(digits) <= limit ? percentage(opts, s, digits) : "";
        if (multiLine) {
            const auto bar = withBar(opts, s, length, {pct, 0, pct.size()});
            const auto info = details(opts, s, width);
            if (!info.text.empty()) return {bar, info};
            return {bar};
        }
        return {withBar(opts, s, length, details(opts, s, limit, pct))};
    }

public:
    bool isTerminal() const { return isTty_; }

    static std::vector<std::string> layout(const Options& opts, const Snapshot& s, std::size_t columns, bool allowMultiLine = true) {
        std::vector<std::string> lines;
        for (auto& row : rows(opts, s, columns, allowMultiLine)) lines.push_back(std::move(row.text));
        return lines;
    }

    static std::string checkpoint(const Options& opts, const Snapshot& s, bool final) {
        std::string text;
        if (opts.showTimestamp) text = timestamp();
        if (!final) text += "Progress";
        else text += s.hasTotal && s.completed < s.total ? "Stopped" : "Done";
        append(text, details(opts, s, std::string::npos, percentage(opts, s, opts.decimalPlaces, false)).text);
        text += '\n';
        return text;
    }

    std::size_t draw(const Options& opts, const Snapshot& s, bool batch, bool final, double* outputSeconds = nullptr, bool scheduled = false) {
        const auto text = batch ? checkpoint(opts, s, final) : frame(opts, s, final, scheduled);
        if (text.empty()) return 0;

#ifndef PROGRESSBAR_DISABLE_PROFILING
        using Clock = std::chrono::steady_clock;
        const auto start = outputSeconds ? Clock::now() : Clock::time_point{};
#else
        (void)outputSeconds;
#endif
        const auto written = std::fwrite(text.data(), 1, text.size(), stderr);
        std::fflush(stderr);
#ifndef PROGRESSBAR_DISABLE_PROFILING
        if (outputSeconds) *outputSeconds = std::chrono::duration<double>(Clock::now() - start).count();
#endif
        return written;
    }
};

} // namespace terminal

// Public interface for loops with a known count or an input stream.
class ProgressBar {
    using Clock = std::chrono::steady_clock;
    using Count = std::uint64_t;
    using Time = Clock::time_point;
    static constexpr Count maxCount = (std::numeric_limits<Count>::max)();

public:
    ProgressBar() : ProgressBar(std::nullopt, Options::discover()) {}
    explicit ProgressBar(Options options) : ProgressBar(std::nullopt, std::move(options)) {}
    explicit ProgressBar(Count total) : ProgressBar(total, Options::discover()) {}
    ProgressBar(Count total, const std::string& path) : ProgressBar(total, fromFile(path)) {}
    ProgressBar(Count total, Options options) : ProgressBar(std::optional<Count>(total), std::move(options)) {}

    ProgressBar(const ProgressBar&) = delete;
    ProgressBar& operator=(const ProgressBar&) = delete;

    ~ProgressBar() noexcept {
        // An early return must leave the terminal clean.
        try {
            finish();
        } catch (const std::exception& error) {
            std::fprintf(stderr, "libProgressBar: %s\n", error.what());
        }
    }

    void advance(Count amount = 1) {
        if (finished_) return;
        if (amount > maxCount - completed_) throw std::overflow_error("Progress count overflow");
        update(completed_ + amount);
    }

    // Supply the number of items already processed, including skipped or rejected events.
    void update(Count completed) {
        if (finished_) return;
        if (completed < completed_ || (total_ && completed > *total_)) throw std::out_of_range("Invalid completed count");
#ifndef PROGRESSBAR_DISABLE_PROFILING
        if (stats_.enabled) {
            profiledUpdate(completed);
            return;
        }
#endif
        completed_ = completed;
        if (completed_ >= nextCheck_) check(Clock::now(), false, false);
    }

    // Force a redraw after a long operation or a terminal resize. This does not advance the count.
    void refresh() {
        if (!finished_) force(false);
    }

    // End a stream or an interrupted loop at its actual count.
    void finish() {
        if (!finished_) force(true);
    }

    Snapshot snapshot() const {
        const auto now = finished_ ? stop_ : Clock::now();
        return timing_.snapshot(total_, completed_, seconds(now - start_));
    }

    PerformanceStats getPerformanceStats() const {
        PerformanceStats result = stats_;
        result.elapsedSeconds = seconds((finished_ ? stop_ : Clock::now()) - start_);
        return result;
    }

    void printPerformanceReport(std::ostream& out = std::cerr) const {
        const auto stats = getPerformanceStats();
        if (!stats.enabled) {
            out << "libProgressBar profiling is disabled.\n";
            return;
        }
        std::ostringstream text;
        text.imbue(std::locale::classic());
        text << "\nlibProgressBar performance report\n"
            << "Completed items           " << completed_ << '\n'
            << "Progress calls            " << stats.calls << '\n'
            << "Scheduled clock checks    " << stats.clockChecks << '\n'
            << "Redraws                   " << stats.redraws << '\n'
            << "Bytes written             " << stats.bytesWritten << '\n'
            << std::fixed << std::setprecision(9)
            << "Elapsed seconds           " << stats.elapsedSeconds << '\n'
            << "Outside bar (s)           " << stats.outsideSeconds() << '\n'
            << "Inside bar (s)            " << stats.progressSeconds << '\n'
            << "  ETA calculation (s)     " << stats.estimationSeconds << '\n'
            << "  Layout and format (s)   " << stats.renderingSeconds << '\n'
            << "  Write and flush (s)     " << stats.outputSeconds << '\n'
            << "Measured time in bar (%)  " << 100 * stats.fraction() << '\n';
        out << text.str();
    }

private:
    static double seconds(Clock::duration duration) { return std::chrono::duration<double>(duration).count(); }

    static Options fromFile(const std::string& path) {
        Options options;
        options.load(path);
        return options;
    }

    static Options checked(Options options) {
        options.validate();
#ifdef PROGRESSBAR_DISABLE_PROFILING
        if (options.enableProfiling) throw std::invalid_argument("This build excludes progress profiling");
#endif
        return options;
    }

    ProgressBar(std::optional<Count> total, Options options)
        : options_(checked(std::move(options))), total_(total), timing_(options_.movingAverageWindow, options_.minimumSamples) {
        stats_.enabled = options_.enableProfiling;
        batch_ = options_.detectBatchMode && !display_.isTerminal();
        if (!options_.enabled) nextCheck_ = total_.value_or(maxCount);
        else if (total_ && batch_) nextBatch_ = nextCheckpoint();
        start_ = Clock::now();
        if (total_ && *total_ == 0) finish();
    }

    // Compute ceil(total * k / checkpoints) without overflowing a 64-bit product.
    Count nextCheckpoint() const {
        const Count steps = options_.batchCheckpoints;
        if (*total_ <= steps) return completed_ < *total_ ? completed_ + 1 : *total_;
        const Count k = 1 + static_cast<Count>(static_cast<long double>(completed_) * steps / *total_);
        const Count target = (*total_ / steps) * k + ((*total_ % steps) * k + steps - 1) / steps;
        return (std::min)(*total_, (std::max)(target, completed_ + 1));
    }

    void schedule(double elapsed) {
        // Check the clock more often than we redraw. Limit growth when the workload changes.
        const double dt = elapsed - lastCheckTime_;
        const double left = (std::max)(0.0, options_.refreshInterval - (elapsed - lastSampleTime_));
        const auto count = completed_ - lastCheckCount_;
        double skip = dt > 0 ? 0.5 * left * static_cast<double>(count) / dt : 1.0;
        skip = (std::clamp)(skip, 1.0, (std::min)(4096.0, 4.0 * static_cast<double>(count) + 1.0));
        nextCheck_ = completed_ + (std::min)(static_cast<Count>(skip), total_.value_or(maxCount) - completed_);
        if (batch_ && total_) nextCheck_ = (std::min)(nextCheck_, nextBatch_);
        lastCheckTime_ = elapsed;
        lastCheckCount_ = completed_;
    }

    void check(Time now, bool forced, bool final) {
        final = final || (total_ && completed_ == *total_);
        const double elapsed = seconds(now - start_);
        const bool sampleDue = elapsed - lastSampleTime_ >= options_.refreshInterval;
        const bool checkpoint = total_ ? completed_ >= nextBatch_ : elapsed - lastDrawTime_ >= (std::max)(10.0, options_.refreshInterval);
        const bool draw = forced || final || (batch_ ? checkpoint : sampleDue);
        if (options_.enabled && (sampleDue || draw)) {
            measure(elapsed, draw, final, forced);
            lastSampleTime_ = elapsed;
            if (draw) lastDrawTime_ = elapsed;
            if (batch_ && total_ && checkpoint && !final) nextBatch_ = nextCheckpoint();
        }
        if (final) {
            stop_ = now;
            finished_ = true;
        } else if (options_.enabled) {
            schedule(elapsed);
        }
    }

    void measure(double elapsed, bool draw, bool final, bool forced) {
#ifndef PROGRESSBAR_DISABLE_PROFILING
        const auto begin = stats_.enabled ? Clock::now() : Time{};
#endif
        timing_.record(completed_, elapsed);
        if (!draw) {
#ifndef PROGRESSBAR_DISABLE_PROFILING
            if (stats_.enabled) stats_.estimationSeconds += seconds(Clock::now() - begin);
#endif
            return;
        }
        const Snapshot current = timing_.snapshot(total_, completed_, elapsed);
#ifndef PROGRESSBAR_DISABLE_PROFILING
        if (stats_.enabled) {
            const auto drawStart = Clock::now();
            double output = 0;
            const auto written = display_.draw(options_, current, batch_, final, &output, !forced);
            stats_.bytesWritten += written;
            stats_.renderingSeconds += (std::max)(0.0, seconds(Clock::now() - drawStart) - output);
            stats_.outputSeconds += output;
            stats_.estimationSeconds += seconds(drawStart - begin);
            if (written) ++stats_.redraws;
            return;
        }
#endif
        display_.draw(options_, current, batch_, final, nullptr, !forced);
    }

    void force(bool final) {
        const Time begin = Clock::now();
        check(begin, true, final);
#ifndef PROGRESSBAR_DISABLE_PROFILING
        if (stats_.enabled) account(begin);
#endif
    }

#ifndef PROGRESSBAR_DISABLE_PROFILING
    void profiledUpdate(Count completed) {
        const Time begin = Clock::now();
        ++stats_.calls;
        completed_ = completed;
        if (completed_ >= nextCheck_) {
            ++stats_.clockChecks;
            check(begin, false, false);
        }
        account(begin);
    }

    void account(Time begin) {
        const Time end = Clock::now();
        stats_.progressSeconds += seconds(end - begin);
        if (!finished_) return;
        stop_ = end;
        if (options_.printSummary) printPerformanceReport();
    }
#endif

    Options options_;
    std::optional<Count> total_;
    timing::Estimator timing_;
    terminal::Display display_;
    PerformanceStats stats_;
    Count completed_ = 0;
    Count nextCheck_ = 1;
    Count nextBatch_ = maxCount;
    Count lastCheckCount_ = 0;
    double lastCheckTime_ = 0;
    double lastSampleTime_ = 0;
    double lastDrawTime_ = 0;
    Time start_{};
    Time stop_{};
    bool batch_ = false;
    bool finished_ = false;
};

} // namespace progress
