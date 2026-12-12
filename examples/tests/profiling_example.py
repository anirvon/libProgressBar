"""Check that both summary modes print one report and create no files."""

from pathlib import Path
import re
import subprocess
import sys
import tempfile


def check_example(directory, executable, profiling_removed):
    config = directory / "settings.config"
    heading = "libProgressBar performance report"

    for automatic in (False, True):
        summary = "true" if automatic else "false"
        config.write_text(f"enable_profiling = true\nprint_summary = {summary}\n")
        result = subprocess.run([executable, "--quick", config], cwd=directory, capture_output=True, text=True, timeout=30)
        if set(directory.iterdir()) != {config}:
            raise AssertionError("The profiling example created a file")
        if profiling_removed:
            if result.returncode == 0 or "This build excludes progress profiling" not in result.stderr:
                raise AssertionError("The build without profiling must reject the request")
            return

        if result.returncode:
            raise AssertionError(result.stderr)
        output, other = (result.stderr, result.stdout) if automatic else (result.stdout, result.stderr)
        if output.count(heading) != 1 or heading in other or not re.search(r"Progress calls\s+200000\b", output):
            raise AssertionError("Expected one report for 200,000 calls on the selected stream")
        for label in ("Mean time per call", "Without a bar", "Bar, profiling off", "Setup and all runs"):
            if label not in result.stdout:
                raise AssertionError(f"Missing measurement: {label}")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        check_example(Path(work), Path(sys.argv[1]).resolve(), sys.argv[2] == "1")
