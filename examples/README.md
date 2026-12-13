# Run the examples

Use a C++17 compiler. Start in this directory (`examples/`). Each of the five examples below runs for about 30 seconds with the input shown.

## Loop with a known total

The [loop example](main.cc) takes 10 seconds for the first 200 steps and 20 seconds for the last 200 steps. Resize the terminal while it runs to see the bar change width.

```sh
mkdir -p build
c++ -O2 -std=c++17 -I"$PWD/../include" main.cc -o build/loop
./build/loop
```

## Input stream with an unknown total

The [stream example](stream.cc) counts nonempty lines. It uses the file size to spread the work over 30 seconds without counting the lines in advance. For a pipe or keyboard input, it processes each line as it arrives.

```sh
mkdir -p build
c++ -O2 -std=c++17 -I"$PWD/../include" stream.cc -o build/stream
./build/stream < main.cc
```

## Profile and time a loop

The [profiling example](profiling.cc) uses a short trial to select the number of events. It then runs the [same calculation](benchmarks/Workload.h) three times and checks the results. Each run takes about 10 seconds.

```sh
mkdir -p build
c++ -O2 -std=c++17 -I"$PWD/../include" "$PWD/profiling.cc" -o build/profiling
./build/profiling
```

1. **With profiling on**, the report shows the elapsed time, the time inside and outside the bar, and the time for ETA calculations, formatting and output. It also shows the number of calls, scheduled clock checks, redraws and bytes written.
2. **Without a bar**, the loop gives a reference time. The terminal stays quiet during this run.
3. **With profiling off**, the bar shows progress during the same calculation. Compare this time with the second run.

The program uses `bar.getPerformanceStats()` to calculate the mean time per call. A separate clock measures setup, the trial, all three runs and the first report. The percentage in the report includes the time for profiling. Use the [benchmark](benchmarks/README.md#run-the-tests) to compare repeated runs.

The example reads [profiling.config](profiling.config) beside the source file. You can change these settings without a new build. To use a different file, give its path as the last argument, for example, `./build/profiling --quick my.config`.

| Setting | Effect |
|---|---|
| `enable_profiling = true` | Measure the first loop. |
| `print_summary = false` | The example calls `bar.printPerformanceReport(std::cout)` after the loop. Set this to `true` for an automatic report on standard error. |

For a short test, skip the trial and use 200,000 events per loop.

```sh
./build/profiling --quick
```

To test a build without profiling support, use the commands below. The program must stop with `This build excludes progress profiling` when the configuration requests profiling.

```sh
cmake -S . -B build/no-profile -DPROGRESSBAR_DISABLE_PROFILING=ON
cmake --build build/no-profile --target progressbar_profiling
./build/no-profile/progressbar_profiling --quick
```

## CERN ROOT examples

Both examples require CERN ROOT with C++17 or later. Follow the [CERN ROOT installation guide](https://root.cern/install/) to install ROOT and set up your shell.
Run `root-config --version` to check the installation.

### Run the ROOT macro

The [macro](root_loop.C) takes a `TTree` as its argument. Run these commands from `examples/` to test it with a tree in memory.

```sh
root -l -b <<'ROOT'
.include ../include
.L root_loop.C
int event = 0;
TTree tree("events", "Example events");
tree.Branch("event", &event, "event/I");
for (event = 0; event < 400; ++event) tree.Fill();
root_loop(tree);
.q
ROOT
```

After about 30 seconds, check that the last line shows `100.00%` and `400/400`. Use `root_loop(tree, 0)` to read your own data without the simulated delay.

### Compile and run the standalone ROOT program

The [C++ program](root_loop.cc) creates its own tree in `main()`. It waits 75 ms after each read to simulate event analysis.

```sh
mkdir -p build
c++ -O2 $(root-config --cflags) -I"$PWD/../include" root_loop.cc -o build/root_loop $(root-config --libs)
./build/root_loop
```

The bar should reach `100.00%` and `400/400` after about 30 seconds.

## Build with CMake

Use CMake 3.15 or later. Configure once, then select a row in the table.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

To include the standalone ROOT program, add `-DPROGRESSBAR_BUILD_ROOT_EXAMPLE=ON` to the command above. The default build does not require ROOT.

| Task | Build | Run |
|---|---|---|
| Loop | `cmake --build build --target progressbar_example` | `./build/progressbar_example` |
| Stream | `cmake --build build --target progressbar_stream` | `./build/progressbar_stream < main.cc` |
| Profiling | `cmake --build build --target progressbar_profiling` | `./build/progressbar_profiling` |
| ROOT program | `cmake --build build --target progressbar_root_loop` | `./build/progressbar_root_loop` |
| Benchmark | `cmake --build build --target progressbar_benchmark` | `./build/progressbar_benchmark 200000 50 7` |
| Tests | `cmake --build build --parallel` | `(cd build && ctest --output-on-failure)` |

To build all targets, use `cmake --build build --parallel`. To install the library locally, use `cmake --install build --prefix "$PWD/build/install"`.

See the [benchmark report](benchmarks/README.md) for the arguments and measured loop times with and without progress updates.

## Test terminal resizing

On Linux, CTest includes `test_resize` if Python 3.9 or later and tmux are available when you configure the build. To inspect the captured output, run `python3 tests/resize_terminal.py --verbose` from this directory.

The test checks cursor movement at line boundaries and changes the terminal width during a running loop. It also checks the final line and the surrounding text after the terminal expands. A separate test starts near the top of the screen and reports how many rows moved into scrollback.

> [!WARNING]
> Continuous integration (CI) builds and tests the library only on Ubuntu with GCC. CI does not compile or test the Windows and macOS code in the header.
