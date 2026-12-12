# libProgressBar

Estimate how long a C++ loop will take. The bar shows the time remaining (ETA) with two different calculations: at the average speed of the full run and at the speed of recent work.
I started this project during long physics analyses and simulations. I wanted to know when each run would finish. I also wanted to know how many games of League of Legends I could play before I had to check the results.

**Copy [ProgressBar.h](include/ProgressBar.h) into your project.** Use a C++17 compiler. The header works on its own. For custom settings, put [progressbar.config](include/progressbar.config) beside it.

```text
[======================>               ]  60.00% [ETA 40m | Recent 1h20m]  Elapsed 1h | 600000/1000000 | 166.67/s
```

> [!WARNING]
> Continuous integration (CI) builds and tests the library only on Ubuntu with GCC. CI does not compile or test the Windows and macOS code in the header.

## Add progress to a loop

```cpp
#include "ProgressBar.h"

void analyze(std::uint64_t totalEvents)
{
    progress::ProgressBar bar(totalEvents);
    for (std::uint64_t i = 0; i < totalEvents; ++i)
    {
        processEvent(i);
        bar.advance();
    }
}
```

Create the bar immediately before the loop. Call `advance()` after each item. If the total includes rejected events, count those events too. The bar finishes when the count reaches the total. A total of zero finishes immediately.

To run the [30-second loop example](examples/main.cc) from the project directory, use these commands.

```sh
mkdir -p examples/build
c++ -O2 -std=c++17 -I"$PWD/include" examples/main.cc -o examples/build/loop
./examples/build/loop
```

If you do not know the total, omit it. The bar shows the count, elapsed time and rate. It leaves out the percentage and both time estimates.

```cpp
progress::ProgressBar bar;
while (readNextEvent())
{
    processEvent();
    bar.advance();
}
bar.finish();
```

| Operation | Use |
|---|---|
| `bar.advance(n)` | Add a batch of `n` completed items. |
| `bar.update(completed)` | Set the cumulative count. For a zero-based loop, pass `i + 1` after the work. |
| `bar.refresh()` | Redraw now. Use this after a large change in processing speed or between slow steps. |
| `bar.snapshot()` | Read the count, elapsed seconds, rate, and optional `overallETA` and `recentETA` in seconds. |
| `bar.finish()` | End the output once. An interrupted loop retains its actual count. |

Counts use 64-bit unsigned integers. The library rejects counts that decrease, exceed the total, or overflow. An update after completion has no effect. The destructor finishes any open bar. Each instance has its own clock. Use one writer per live terminal area. For parallel loops, send the aggregate count to one reporting thread.

See the [input stream example](examples/stream.cc), [ROOT macro](examples/root_loop.C) and [standalone ROOT program](examples/root_loop.cc). To migrate from the 2024 class, remove `src/ProgressBar.cc` from your build and use `progress::ProgressBar`. The old step interval and per-call display switch are now project settings.

## Examples, tests and benchmarks

Use the [commands in the examples directory](examples/README.md) to build and run each program separately. All generated files go in `examples/build/`.

### Optional CMake installation

Install the header and settings together under a local prefix.

```sh
cmake -S examples -B examples/build -DCMAKE_BUILD_TYPE=Release
cmake --install examples/build --prefix "$PWD/examples/build/install"
```

Set `CMAKE_PREFIX_PATH` to that prefix when you configure the consuming project. Add these lines after you create the application target.

```cmake
find_package(ProgressBar CONFIG REQUIRED)
target_link_libraries(myAnalysis PRIVATE ProgressBar::ProgressBar)
```

If you keep a copy of the repository in your project, use `add_subdirectory(libProgressBar/examples)` in place of `find_package`. This defines only the library target. Keep the same `target_link_libraries` command.

## Project configuration

Edit [progressbar.config](include/progressbar.config) beside the header. The most common settings come first. Changes apply the next time you create a bar. You can also put a file in the working directory to override shared settings for one project. The library does not search parent or home directories.

For example, use this short file to display two rows.

```ini
[General]
refresh_interval = 0.25
bar_width_fraction = 0.50

[Terminal]
display_mode = multi_line

[Timing]
moving_average_window = 20
minimum_samples = 3
```

The constructor selects at most one file. It reads that file once.

1. An explicit file in `progress::ProgressBar bar(total, "run.config");` takes priority.
2. Otherwise, a nonempty `LIBPROGRESSBAR_CONFIG` environment variable selects the file.
3. Otherwise, the library checks for `progressbar.config` in the current working directory.
4. Next, it checks for `progressbar.config` beside `ProgressBar.h` at the path the compiler recorded.
5. If neither file exists, the library uses its built-in defaults.

If you run from a different directory, use an absolute include path when you compile, as in the example above. The compiler can record a relative header path, which the program resolves from its working directory. If you move the program to another machine, you can specify a file directly.

```sh
LIBPROGRESSBAR_CONFIG="$PWD/include/progressbar.config" ./examples/build/loop
```

You can also supply an options object. Use `Options::discover()` to apply overrides to the selected file. Start with `progress::Options options;` to use only the built-in defaults.

```cpp
auto options = progress::Options::discover();
options.barWidthFraction = 0.65;
options.displayMode = progress::DisplayMode::MultiLine;
progress::ProgressBar bar(totalEvents, options);
```

To reset one setting in a file, remove the key or put `#` before it. Use `options.reset()` to restore all built-in values in memory. A bar copies its options at construction. Use `progress::Options::writeDefaultConfig("fresh.config")` to create a new template. It refuses to overwrite a file. A missing explicitly selected file, an unknown key or an invalid value raises an exception.

## How the ETA/estimates work

Both estimates use `std::chrono::steady_clock`. Each sample records the elapsed time and the completed count. The recent estimate includes the newest sample.

- **ETA** = remaining items × elapsed time / completed items.
- **Recent** = remaining items × time in the recent window / items completed in that window.

With the default settings, the bar waits for three valid sample intervals. A dash pair (`--`) means that an estimate is unavailable. Both results are zero at completion. Until the window fills, the recent estimate uses all the available intervals. The default window contains 20 intervals. The estimates can differ when event complexity or I/O speed changes. Neither gives a guaranteed completion time.

## Terminal and batch output

The bar writes to standard error. By default, the bar uses up to half of the available columns, including the brackets. Set `bar_width_fraction` to change this limit. The bar keeps the same width while the values change.

The percentage stays in a fixed column. Brackets group the two time estimates, as in `[ETA 5s | Recent 3s]`. Terminals that support color show the percentage and estimates in bold. The elapsed time, count and rate use regular text. Set `enable_colors = false` to turn off color and bold text.

The library checks the terminal width on each redraw and leaves the last column free. It separates the status fields with vertical bars when there is enough space. If you make the terminal narrower, the library shortens the bar and omits fields as necessary. In a very narrow terminal, it can show only the percentage or one character. Use `multi_line` to put the time estimates and other statistics on a second row. The `auto` and `single_line` modes use one row.

While you narrow the window, the terminal can report an old width. The bar temporarily leaves more space on the right. If the old line can wrap onto a different row, the library can skip a scheduled redraw. The loop and time estimates continue. Use `bar.refresh()` to force a redraw at the current reported width. Some terminals move old text into scrollback during a resize. The library leaves scrollback intact. Avoid printing unrelated messages over a live bar.

Ordinary updates usually increment a count and check a threshold. The library adjusts the next clock check to the observed speed. It checks after at most 4,096 more items. The default minimum redraw interval is 0.25 seconds. There is no background thread.

For redirected output, the default is plain text with up to 20 checkpoints for a known total. For an unknown total the default interval is 10 seconds. Completion always produces a final line when output is enabled. Set `enabled = false` to suppress progress output.

## Benchmarking or profiling your for loop

Run the [profiling example](examples/README.md#profile-and-time-a-loop) to see a complete report. The [program](examples/profiling.cc) runs the same calculation with profiling on, without a bar and with profiling off. It checks that all three results agree.

Set `enable_profiling = true` in the configuration file. The default is false. The report gives wall time, call counts, scheduled clock checks, redraws, bytes written, and time spent on estimates, formatting and output. The bar prints the summary on standard error. Set `print_summary = false` to suppress the automatic summary.

Use `bar.getPerformanceStats()` or `bar.printPerformanceReport()` after the loop. The measurement covers the lifetime of the active bar through its last update. It excludes setup and report generation. Time outside the bar includes I/O and scheduling delays. To measure a larger scope such as `main()`, time that scope separately.

Profiling reads the clock on each call. Its reported fraction includes instrumentation and cannot establish the slowdown of the ordinary build. Use the [benchmarks and comparison results](examples/benchmarks/README.md) for that purpose. To remove the profiling hooks, set `-DPROGRESSBAR_DISABLE_PROFILING=ON` in CMake or define `PROGRESSBAR_DISABLE_PROFILING` consistently in all translation units. That build rejects requests to enable profiling.
