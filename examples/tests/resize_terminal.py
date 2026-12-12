#!/usr/bin/env python3
"""Resize a private tmux terminal. Optional comparisons need trusted legacy C++ sources and ROOT."""

import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import time
import tty
import zipfile


WIDTHS = (200, 120, 80, 40, 16, 5, 80, 200)
PROJECT = Path(__file__).resolve().parents[2]

DRIVER = r'''
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/ioctl.h>
#include <thread>
#include <unistd.h>
#ifdef LEGACY_FUNCTION
#include <TStopwatch.h>
#include <cmath>
#include <iomanip>
#include <list>
#include <numeric>
#endif
#include "ProgressBar.h"

int main(int argc, char** argv) {
#ifdef LEGACY_FUNCTION
    TStopwatch timer;
    int updates = 11;  // Skip the old function's startup messages and start with the live bar.
    std::list<double> history;
    double elapsed = 0;
#elif defined(LEGACY_CLASS)
    ProgressBar bar(100, 10);
#else
    progress::Options options;
    if (argc == 2 && std::string(argv[1]) == "--drag") {
        std::cerr << "OLD" << std::string(25, '\n') << "KEEP\n";
        progress::ProgressBar bar(400, options);
        for (int i = 0; i < 400; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(6));
            bar.advance();
        }
        struct winsize current{};
        if (ioctl(STDERR_FILENO, TIOCGWINSZ, &current)) return 1;
        std::ofstream("drag-result") << progress::terminal::Display::layout(options, bar.snapshot(), current.ws_col).front();
        std::cerr << "NEXT\n";
        std::this_thread::sleep_for(std::chrono::seconds(10));  // Keep the pane open for inspection.
        return 0;
    }
    options.refreshInterval = 3600;  // The stepped test uses explicit refreshes.
    progress::terminal::Display display;
    if (argc == 3 && std::string(argv[1]) == "--boundary") {
        options.enableColors = false;
        struct winsize size{24, 69, 0, 0};
        if (ioctl(STDERR_FILENO, TIOCSWINSZ, &size)) return 1;
        display.draw(options, {350, 400, true, 4, 99, 1, 1}, false, false);
        size.ws_col = std::stoi(argv[2]);
        if (ioctl(STDERR_FILENO, TIOCSWINSZ, &size)) return 1;
        display.draw(options, {400, 400, true, 4, 99, 0, 0}, false, true);
        return 0;
    }
    progress::ProgressBar bar(100, options);
    const bool checkHistory = argc == 2 && std::string(argv[1]) == "--history";
    if (checkHistory) std::cerr << "OLD" << std::string(25, '\n');
#endif
    std::cerr << "KEEP\n";
    int last = 0;
    for (int tick = 0; tick < 3000; ++tick) {
        int step = 0, width = 0;
        struct winsize current{};
        if (std::ifstream("step") >> step >> width && step > last && ioctl(STDERR_FILENO, TIOCGWINSZ, &current) == 0 && current.ws_col == width) {
#ifdef LEGACY_FUNCTION
            progressBar(step, 100, elapsed, history, timer, updates, true, 10);
#elif defined(LEGACY_CLASS)
            bar.update(step, true);
#else
            if (checkHistory) {
                const double eta = (400 - step) / 40.0;
                const progress::Snapshot state{static_cast<std::uint64_t>(step), 400, true, step / 40.0, 40.0, eta, eta};
                display.draw(options, state, false, step == 400);
                if (step == 400) std::cerr << "NEXT\n";
                std::ofstream("expected") << display.layout(options, state, width).front();
            } else {
                bar.update(step);
                bar.refresh();
            }
#endif
            last = step;
            std::ofstream("drawn") << step;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}
'''


def compile_driver(directory, kind, source, root_config):
    driver = directory / "driver.cc"
    driver.write_text(DRIVER)
    flags = []
    if kind == "current":
        flags += ["-I", str(PROJECT / "include")]
        if os.environ.get("PROGRESSBAR_DISABLE_PROFILING") == "ON":
            flags.append("-DPROGRESSBAR_DISABLE_PROFILING")
    else:
        if kind == "header":
            (directory / "ProgressBar.h").write_bytes(source.read_bytes())
            flags.append("-DLEGACY_FUNCTION")
        else:
            with zipfile.ZipFile(source) as archive:
                (directory / "ProgressBar.h").write_bytes(archive.read("include/ProgressBar.h"))
                (directory / "ProgressBar.cc").write_bytes(archive.read("src/ProgressBar.cc"))
            flags += ["-DLEGACY_CLASS", "ProgressBar.cc"]
        flags += shlex.split(subprocess.check_output([root_config, "--cflags", "--libs"], text=True))
        libdir = subprocess.check_output([root_config, "--libdir"], text=True).strip()
        flags += ["-Wl,-rpath," + libdir]
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", "-O2", driver.name, *flags, "-o", "driver"], cwd=directory, check=True)


def check_boundary(directory):
    # The 350/400 line fills 68 cells, including the gap. The Windows Terminal cursor occupies cell 69.
    env = os.environ.copy()
    for key in ("WT_SESSION", "WSL_DISTRO_NAME", "TMUX", "TERM_PROGRAM", "VTE_VERSION", "SSH_TTY"):
        env.pop(key, None)
    env["TERM"] = "xterm-256color"
    cases = [
        ({"WT_SESSION": "test"}, 69, 0),
        ({"WT_SESSION": "test"}, 68, 1),
        ({"WT_SESSION": "test"}, 67, 1),
        ({"WT_SESSION": "test"}, 34, 2),
        ({"WSL_DISTRO_NAME": "Ubuntu"}, 68, 1),
        ({"WT_SESSION": "test", "TMUX": "test"}, 68, 0),
        ({"TMUX": "test"}, 67, 1),
        ({}, 67, 0),
    ]
    for variables, width, up in cases:
        master, slave = os.openpty()
        try:
            tty.setraw(slave)
            subprocess.run(["./driver", "--boundary", str(width)], cwd=directory, stderr=slave, env={**env, **variables}, check=True, timeout=5)
            os.set_blocking(master, False)
            data = os.read(master, 4096)
        finally:
            os.close(slave)
            os.close(master)
        clear = b"\r\x1b[K"
        first, rest = data.removeprefix(clear).split(clear, 1)
        expected = (b"\x1b[A" + clear) * up
        if len(first) != 68 or not first.endswith(b"350/400 ") or not rest.startswith(expected + b"[") or rest.count(b"%") != 1:
            raise RuntimeError(f"Incorrect redraw at 69 to {width} columns with {variables}: {data!r}")
    print("Cursor and wrap boundaries passed")


def redraw(directory, tmux, step, width):
    (directory / "next").write_text(f"{step} {width}")
    (directory / "next").replace(directory / "step")
    deadline = time.monotonic() + 5
    while not (directory / "drawn").exists() or (directory / "drawn").read_text() != str(step):
        if time.monotonic() > deadline:
            raise RuntimeError("Driver timed out.\n" + tmux("capture-pane", "-p"))
        time.sleep(0.01)


def check_history(directory, tmux, verbose):
    # Start at the bottom of a fresh pane. OLD is in scrollback and KEEP is the preceding prompt.
    (directory / "step").unlink()
    tmux("new-window", "-n", "history", "exec ./driver --history")
    tmux("kill-window", "-t", "test:0")
    expected = []
    for step, widths in ((300, (340,)), (350, (270, 209)), (400, (170, 130, 100, 80)), (None, (32,)), (None, (209,))):
        for width in widths:
            tmux("resize-window", "-x", str(width), "-y", "24")
        if step is not None:
            redraw(directory, tmux, step, width)
            expected = ["OLD", "KEEP", (directory / "expected").read_text()]
            if step == 400:
                expected.append("NEXT")
        # Join wrapped rows and include the full history. Ignore only blank lines and padding on the right.
        deadline = time.monotonic() + 2
        while True:
            capture = tmux("capture-pane", "-p", "-J", "-S", "-")
            actual = [line.rstrip() for line in capture.splitlines() if line.strip()]
            if actual == expected:
                break
            if time.monotonic() > deadline:
                print(f"Unexpected terminal history at {width} columns.\nExpected {expected!r}\nFound    {actual!r}")
                return False
            time.sleep(0.01)
        if verbose:
            print(f"History {width}: {actual}")
        if step == 400:
            time.sleep(0.05)  # Resize after completion, with no further writes from the driver.
    return True


def check_drag(directory, tmux, verbose):
    # Do not wait for TIOCGWINSZ or a redraw between resizes. The two clocks are independent.
    tmux("new-window", "-n", "drag", "exec ./driver --drag")
    deadline = time.monotonic() + 6
    while "%" not in tmux("capture-pane", "-p"):
        if time.monotonic() > deadline:
            raise RuntimeError("No initial progress line")
        time.sleep(0.02)
    for width in range(208, 67, -2):
        tmux("resize-window", "-x", str(width), "-y", "24")
        time.sleep(0.015)
    while "NEXT" not in tmux("capture-pane", "-p"):
        if time.monotonic() > deadline:
            raise RuntimeError("The loop did not finish during the resize test")
        time.sleep(0.02)
    tmux("resize-window", "-x", "209", "-y", "24")
    capture = tmux("capture-pane", "-p", "-J", "-S", "-")
    actual = [line.rstrip() for line in capture.splitlines() if line.strip()]
    final = (directory / "drag-result").read_text()
    valid = actual == ["OLD", "KEEP", final, "NEXT"] and "100.00%" in final and "400/400" in final
    if verbose or not valid:
        print(f"Continuous drag {actual}")
    return valid


def measure(directory, label, current, verbose):
    env = os.environ.copy()
    env.pop("TMUX", None)
    server = ["tmux", "-f", "/dev/null", "-S", str(directory / "test.sock")]

    def tmux(*args):
        return subprocess.check_output(server + list(args), cwd=directory, env=env, text=True, timeout=5)

    rows = []
    history = []
    valid = True
    try:
        tmux("new-session", "-d", "-s", "test", "-x", str(WIDTHS[0]), "-y", "24", "exec ./driver")
        for i, width in enumerate(WIDTHS, 1):
            tmux("resize-window", "-x", str(width), "-y", "24")
            step = str(i * 10)
            redraw(directory, tmux, step, width)

            time.sleep(0.05)  # Let tmux process the last write to the pseudoterminal.
            lines = [line for line in tmux("capture-pane", "-p").splitlines() if line.strip()]
            all_rows = [line for line in tmux("capture-pane", "-p", "-S", "-").splitlines() if line.strip()]
            marker_ok = all_rows[:1] == ["KEEP"]
            frame = [line for line in lines if line != "KEEP"]
            rows.append(str(len(frame)) + ("" if marker_ok else "!"))
            history.append(len(all_rows) - len(lines) - int(marker_ok and "KEEP" not in lines))
            one_progress = len(frame) == 1 and frame[0].count("%") == 1 and (step + "%" in frame[0] or step + ".00%" in frame[0])
            if current and (not marker_ok or not one_progress):
                valid = False
                print(f"Unexpected frame at {width} columns: {lines}")
            elif current and int(tmux("display-message", "-p", "#{cursor_x}")) != min(width - 1, len(frame[0].rstrip()) + 4):
                valid = False
                print(f"Incorrect cursor gap at {width} columns: {frame[0]}")
            elif verbose:
                print(f"{label} {width}: {lines}")
        if current:
            history_ok = check_history(directory, tmux, verbose)
            drag_ok = check_drag(directory, tmux, verbose)
            valid &= history_ok and drag_ok
    finally:
        subprocess.run([*server, "kill-server"], cwd=directory, env=env, check=False, stderr=subprocess.DEVNULL)
    print(f"{label:24}", "".join(f"{entry:>6}" for entry in rows))
    print(f"{'  In scrollback':24}", "".join(f"{entry:6}" for entry in history))
    if current:
        print("Bottom of terminal and full history after completion", "PASS" if history_ok else "FAIL")
        print("Continuous resize during scheduled updates", "PASS" if drag_ok else "FAIL")
    return valid


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--legacy-header", type=Path, action="append", default=[], help="Header with progressBar(). Repeat for each variant.")
    parser.add_argument("--legacy-zip", type=Path, help="Archive with include/ProgressBar.h and src/ProgressBar.cc")
    parser.add_argument("--root-config", default="root-config", help="Path to root-config for the legacy comparisons")
    parser.add_argument("--verbose", action="store_true", help="Print captured terminal lines")
    args = parser.parse_args()
    versions = [("Current", "current", None)]
    for i, header in enumerate(args.legacy_header, 1):
        versions.append((f"Legacy header {i}", "header", header))
    if args.legacy_zip:
        versions.append(("Original class", "class", args.legacy_zip))

    print("Top of terminal. Check visible progress rows and report rows in scrollback. A ! indicates a missing KEEP marker.")
    print(f"{'Width in columns':24}", "".join(f"{width:6}" for width in WIDTHS))
    valid = True
    for label, kind, source in versions:
        with tempfile.TemporaryDirectory(prefix="resize-") as scratch:
            directory = Path(scratch)
            compile_driver(directory, kind, source, args.root_config)
            if kind == "current":
                check_boundary(directory)
            valid &= measure(directory, label, kind == "current", args.verbose)
    return 0 if valid else 1


if __name__ == "__main__":
    raise SystemExit(main())
