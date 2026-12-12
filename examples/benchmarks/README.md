# Progress bar benchmarks and tests

**WSL Ubuntu · 12 December 2026 · Intel Core i7-14700F · GCC 11.4 · C++17**

The new library matched both reference estimates on all four timing schedules. It kept one visible line at all eight terminal widths. The largest speed improvement occurred in short loops because the original class wrote to the terminal every ten items.

On the longer workload, the median time change in nine pairs was **+0.30%** for the new version and **+11.80%** for the original class. The new version's measurements varied too much to confirm an overhead below 0.1%.

These tables show results from an earlier test. The numbered labels identify six older implementations. Their source code is outside this repository. The [test commands](#run-the-tests) use only the current library.

## Timed loops

All values in the three time columns are **median elapsed milliseconds for the complete loop**. The output column gives the median number of bytes for the light loop. Each program processed the same sequence of items. All checksums matched within each workload.

| Implementation | Light, 200k | Medium, 200k | Heavy, 120k | Light output, bytes |
|---|---:|---:|---:|---:|
| Loop alone | 0.304 | 151.59 | 1,297.57 | 0 |
| Early inline code | 27.625 | 180.54 | 1,303.70 | 93,035 |
| Legacy 1 | 4.554 | 152.96 | 1,313.61 | 97,629 |
| Legacy 2 | 4.614 | 153.97 | 1,222.34 | 97,629 |
| Legacy 3 | 4.361 | 152.73 | 1,227.08 | 88,871 |
| Legacy 4 | 4.466 | 155.35 | 1,238.32 | 97,629 |
| Legacy 5 | 4.786 | 155.78 | 1,217.56 | 97,629 |
| Legacy 6 | 4.426 | 155.37 | 1,295.48 | 97,629 |
| 2024 libProgressBar, default 10 items | 195.062 | 385.06 | 1,356.09 | 3,888,892 |
| 2024 libProgressBar, 10,000 items | 0.644 | 149.31 | 1,307.27 | 3,911 |
| **New library, default settings** | **0.339** | **149.60** | **1,370.09** | **214** |
| New library, display disabled | 0.313 | 150.52 | 1,255.99 | 0 |
| New library, profiling enabled | 6.242 | 157.88 | 1,208.58 | 214 |

The default 2024 loop took about 575 times as long as the new one in the light test. The same 2024 code with a 10,000-item interval took about 1.9 times as long. This comparison shows the effect of the update policy. The two short workloads finished within the new 0.25-second redraw interval. The new bar printed only the final state. The older functions also redraw on each of the final 500 items.

The light baseline took 0.304 ms. The new bar added approximately 0.036 ms, or 11.7% of this very short loop. The profiler had a much larger effect. Leave it off for normal use.

In the heavy workload, the new library wrote a median of 1,274 bytes. The 2024 default wrote 2,292,921 bytes. The new library had a higher median run time than the default 2024 version in these five trials. The time for the loop alone ranged from 1,181 to 1,458 ms. The next test compared adjacent runs to reduce the effects of this variation.

### Adjacent runs with and without progress reporting

Each version ran nine times with a separate baseline immediately before or after it. Each loop processed 75,000 items with 650 calculation rounds per item. The order within each pair alternated. The change for one pair is `100 × (time with bar / time without bar − 1)`. The table gives the median and full range of these nine percentage changes.

| Version | Median change | Minimum | Maximum |
|---|---:|---:|---:|
| Legacy 1 | +1.65% | −1.65% | +5.83% |
| 2024 default | +11.80% | −0.76% | +13.92% |
| New default | +0.30% | −3.14% | +7.74% |

A negative change can occur when the machine runs the baseline more slowly. The measurements cannot distinguish a small performance difference from normal run-to-run variation. These synthetic tests do not establish the overhead in a specific analysis or simulation.

### Procedure and raw data

- [Workload.h](Workload.h) generates a repeatable sequence. The light workload uses an integer recurrence and a floating-point sum. The medium and heavy workloads add 50 and 650 rounds of square root and sine calculations per item.
- Each version reported the completed count after each item. The historical programs used ROOT 6.30.02. The new version and the baseline used the standard library.
- GCC used `-O3 -DNDEBUG`. Each program ran in a separate process on logical CPU 2. The timer excluded compilation, process startup and bar construction. It included all work and progress calls in the loop. A separate reader drained a 200-column pseudo-terminal. This measures output to the terminal device. It excludes graphical display work.
- Each version ran once for warm-up. The program then varied the order with a fixed random seed. The [light and medium results](results/comparison.csv) contain seven trials per version per workload. The [heavy results](results/long-comparison.csv) contain five. The [paired results](results/paired.csv) contain nine pairs per version. The three files contain 301 timed loops in total.

## ETA checks

The table gives **overall / recent** time remaining in seconds. Each test used the same cumulative times from a controlled clock. This isolates the formulas from clock startup, operating system delays and real event costs. The early columns contain the values printed by the older code. The new column contains the calculated values before display rounding.

| Input schedule | Legacy 1 | Legacy 2 | 2024 | New | Reference |
|---|---:|---:|---:|---:|---:|
| Constant speed | 240 / 240 | 240 / 240 | 240 / 240 | 240 / 240 | 240 / 240 |
| Slow batch | 750 / 756 | 750 / 756 | 750 / 630 | 750 / 756 | 750 / 756 |
| Skipped update | 360 / 378 | 360 / 378 | 360 / 378 | 360 / 360 | 360 / 360 |
| Final single items | 300 / 0 | 300 / 0 | 300 / 300 | 300 / 300 | 300 / 300 |

The slow batch took 50 seconds after 20 batches of 10 seconds each. The 2024 class left the newest interval out of the recent estimate. In the skipped-update test, the older versions divided by an assumed item count. Near completion, the early headers treated single items as full batches of 10,000. Their recent estimate of 0.03 seconds appeared as 0.00 minutes. The new calculation uses the actual count change over the interval. See the [timing test output](results/eta.txt). The [C++ timing test](../tests/test_timing.cc) checks both estimates for all four schedules.

## Live terminal resize

The test used a private 24-row `tmux` 3.2a terminal. It set each width, waited for the terminal to report the new size, and requested a redraw. Each cell gives the number of visible rows with progress text after that redraw. The two early headers started after their initial messages.

| Version | 200 | 120 | 80 | 40 | 16 | 5 | 80 | 200 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Legacy 1 | 1 | 3 | 4 | 6 | 12 | 23 | 10 | 4 |
| Legacy 2 | 1 | 3 | 4 | 6 | 12 | 23 | 10 | 4 |
| 2024 | 1 | 2 | 2 | 2 | 2 | 1 | 2 | 2 |
| New | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 1 |

The new display recovered at each width. All versions preserved a marker printed before the bar. Four old fragments remained in the new version's scrollback at the end. The library avoids clearing terminal history. [Full resize log](results/resize.txt)

## Profiling example

The [example program](../main.cc) performed 400 simulated steps with a change in speed halfway through. The [profile](results/profile.txt) measured 1.172 ms inside the progress code during a 12.059 s run, or 0.00972% of wall time. It wrote 20 [batch checkpoints](results/batch-log.txt). The example spends most of its time asleep. This fraction measures the instrumented calls in this one example. Use paired runs to test application slowdown.

## Run the tests

Run these commands from the `examples/` directory with CMake 3.15 or later. The current benchmark requires no ROOT installation. The three arguments are the item count, calculation rounds per item and odd number of repeats. Redirect standard error to select batch output. Leave it attached to a terminal for live output.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPROGRESSBAR_BUILD_BENCHMARKS=ON
cmake --build build --parallel
(cd build && ctest --output-on-failure)
./build/progressbar_benchmark 200000 50 7 > build/benchmark.csv
```

On Linux, CTest runs the [terminal resize test](../tests/resize_terminal.py) if Python 3.9 or later and `tmux` are available. To see the captured lines, run `python3 tests/resize_terminal.py --verbose`.
