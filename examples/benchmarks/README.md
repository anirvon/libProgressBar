# Progress bar benchmarks and tests

Use the [benchmark](benchmark.cc) to measure the same loop with and without progress updates. Use the [profiling example](../README.md#profile-and-time-a-loop) to see how much time the bar spends on estimates, formatting and output. Both programs use C++17 and the standard library.

## Run the tests

Start in `examples/`. Use CMake 3.15 or later.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPROGRESSBAR_BUILD_BENCHMARKS=ON
cmake --build build --parallel
(cd build && ctest --output-on-failure)
```

Run the three workloads below. The arguments give the number of events, the number of calculation rounds per event and the number of trials per mode. Use an odd number of trials.

```sh
./build/progressbar_benchmark 200000 0 7 > build/light.csv 2> build/light.log
./build/progressbar_benchmark 200000 50 7 > build/medium.csv 2> build/medium.log
./build/progressbar_benchmark 120000 650 5 > build/heavy.csv 2> build/heavy.log
```

The commands send progress updates to log files. To see the live bar, omit the `2>` redirection and its file name.

## Loop times

Each cell gives the **median time for one complete loop in milliseconds**. The links in the column headings open the CSV files from the run on 12 December 2026. The test used Ubuntu 22.04.5 under WSL2, GCC 11.4 and an Intel Core i7-14700F.

| Mode | [Light](results/light.csv) | [Medium](results/medium.csv) | [Heavy](results/heavy.csv) |
|---|---:|---:|---:|
| `baseline` — loop alone | 0.295 | 145.023 | 1175.212 |
| `disabled` — count events with the display off | 0.291 | 143.514 | 1175.181 |
| `enabled` — default progress settings | 0.362 | 143.987 | 1154.681 |
| `profiled` — progress and profiling on | 6.363 | 153.553 | 1173.413 |

The [calculation](Workload.h) uses the same input for each mode. The benchmark changes the order of the modes between trials and checks that all four checksums agree. The timer starts before the first event and stops after the last update.

Compare `enabled` with `baseline` to estimate the cost of progress updates. The CSV column `delta_ns_per_event` gives the difference between the two median times in nanoseconds per event for each mode relative to `baseline`. A negative value can result from variation between runs. Repeat the test on your machine before you draw conclusions about small differences.

## Profile the 30-second loop

The [loop example](../main.cc) waits 50 ms for each of the first 200 events and 100 ms for each of the last 200. To measure this example, enable profiling in a separate configuration file.

```sh
printf 'enable_profiling = true\n' > build/measure.config
LIBPROGRESSBAR_CONFIG="$PWD/build/measure.config" ./build/progressbar_example 2> build/loop.log
```

The log contains the [20 progress checkpoints](results/batch-log.txt) and the [profiling report](results/profile.txt). In this run, the loop took **30.063 s**. The bar used **1.797 ms** across 400 calls, or **0.00598%** of the elapsed time. The waits account for most of the elapsed time. The measured fraction includes the cost of profiling.

## Check the time estimates and terminal output

The [timing test](../tests/test_timing.cc) checks the [overall and recent estimates](results/eta.txt) for four input schedules. For example, after 20 batches of 10 seconds each and one batch of 50 seconds, the overall estimate is 750 seconds. The recent estimate is 756 seconds.

On Linux, CTest includes the [resize test](../tests/resize_terminal.py) when Python 3.9 or later and `tmux` are available. The [test log](results/resize.txt) shows one visible progress row at each of eight width settings. The test also checks the cursor position and the text above and below the bar during continuous resizing. To see the captured lines, run `python3 tests/resize_terminal.py --verbose`.
