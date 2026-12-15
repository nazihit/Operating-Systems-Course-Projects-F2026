import math
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path


EXE = Path(sys.argv[1] if len(sys.argv) > 1 else "./os_project2").resolve()
TIMEOUT = 25


def run_program(directory: Path, input_text: str, *args: str, keep_output: bool = False):
    (directory / "input.txt").write_text(input_text, encoding="ascii")
    result = subprocess.run(
        [str(EXE), "input.txt", *args],
        cwd=directory,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=TIMEOUT,
    )
    output_path = directory / "output.txt"
    output = output_path.read_text(encoding="ascii") if output_path.exists() else None
    if not keep_output and output_path.exists():
        output_path.unlink()
    return result, output


def reference(rows, window):
    records = []
    for sequence, original in enumerate(rows):
        n = len(original)
        mask = [0] * n
        if n >= 50:
            ordered = sorted(original)
            lo = (n - 1) // 50
            hi = (49 * (n - 1) + 49) // 50
            lower, upper = ordered[lo], ordered[hi]
            mask = [int(x < lower or x > upper) for x in original]

        minimum, maximum = min(original), max(original)
        if minimum == maximum:
            normalized = [0.0] * n
        else:
            normalized = [(x - minimum) / (maximum - minimum) for x in original]

        chunks = []
        for start in range(0, (n // window) * window, window):
            values = normalized[start : start + window]
            bits = mask[start : start + window]
            fixed = list(values)
            for i, bit in enumerate(bits):
                if not bit:
                    continue
                left = next((j for j in range(i - 1, -1, -1) if bits[j] == 0), None)
                right = next((j for j in range(i + 1, window) if bits[j] == 0), None)
                if left is not None and right is not None:
                    fixed[i] = (values[left] + values[right]) / 2.0
                elif left is not None:
                    fixed[i] = values[left]
                elif right is not None:
                    fixed[i] = values[right]
                else:
                    fixed[i] = 0.0
            chunks.append(fixed)
        records.append((sequence, chunks))
    return records


def compare_output(actual, rows, window):
    assert actual is not None, "output.txt was not created"
    actual_lines = actual.splitlines()
    expected = reference(rows, window)
    cursor = 0
    for sequence, chunks in expected:
        assert cursor < len(actual_lines), "missing ROW record"
        assert actual_lines[cursor] == f"ROW {sequence} {len(chunks)}", (
            f"wrong ROW record: {actual_lines[cursor]!r}"
        )
        cursor += 1
        for chunk_id, values in enumerate(chunks):
            assert cursor < len(actual_lines), "missing CHUNK record"
            parts = actual_lines[cursor].split()
            assert len(parts) == window + 2, f"CHUNK {chunk_id} has wrong field count"
            assert parts[0] == "CHUNK" and parts[1] == str(chunk_id), "wrong chunk order/id"
            assert all(re.fullmatch(r"-?\d+\.\d{6}", token) for token in parts[2:]), (
                "values must use exactly six digits after the decimal point"
            )
            actual_values = [float(token) for token in parts[2:]]
            for got, want in zip(actual_values, values):
                assert math.isclose(got, want, rel_tol=0.0, abs_tol=1.000001e-6), (
                    f"numeric mismatch: got {got}, expected {want}"
                )
            cursor += 1
    assert cursor == len(actual_lines), "unexpected extra output records"
    assert actual.endswith("\n") if actual else True, "nonempty output must end with newline"


def expect_success(directory, text, window, workers):
    rows = []
    for raw in text.splitlines():
        tokens = raw.split()
        if tokens:
            rows.append([float(token) for token in tokens])
    result, output = run_program(directory, text, str(window), str(workers))
    assert result.returncode == 0, f"program failed: {result.stderr}"
    compare_output(output, rows, window)


def expect_failure(directory, text, *args):
    (directory / "input.txt").write_text(text, encoding="ascii")
    (directory / "output.txt").write_text("KEEP_OLD_OUTPUT\n", encoding="ascii")
    result = subprocess.run(
        [str(EXE), "input.txt", *args], cwd=directory,
        text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=TIMEOUT
    )
    assert result.returncode != 0, "invalid input unexpectedly succeeded"
    assert (directory / "output.txt").read_text(encoding="ascii") == "KEEP_OLD_OUTPUT\n", (
        "failure replaced the previously published output.txt"
    )
    assert result.stderr.strip(), "error should be reported on stderr"
    assert not list(directory.glob(".output.txt.tmp.*")), "temporary output was not removed"


def main():
    with tempfile.TemporaryDirectory(prefix="os-project2-tests-") as temp:
        root = Path(temp)

        # Group 1: empty/blank input, signs, decimals, scientific notation, malformed values.
        d = root / "g1"
        d.mkdir()
        expect_success(d, "", 4, 2)
        expect_success(d, "  \t\n\n", 4, 2)
        expect_success(d, "-2.5 0 .25 1.2e-3 4E+1\n", 2, 1)
        expect_success(d, "-1e100 1e100\n", 2, 1)
        # Supplying W alone must retain the default C=4; omitting both uses W=44100, C=4.
        (d / "input.txt").write_text("1 2 3 4 5 6 7 8\n", encoding="ascii")
        only_w = subprocess.run([str(EXE), "input.txt", "4"], cwd=d,
                                text=True, capture_output=True, timeout=TIMEOUT)
        assert only_w.returncode == 0, f"W-only invocation failed: {only_w.stderr}"
        compare_output((d / "output.txt").read_text(encoding="ascii"),
                       [[1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0]], 4)
        (d / "input.txt").write_text("1 2 3 4 5 6 7 8\n", encoding="ascii")
        defaults = subprocess.run([str(EXE), "input.txt"], cwd=d,
                                  text=True, capture_output=True, timeout=TIMEOUT)
        assert defaults.returncode == 0, f"default invocation failed: {defaults.stderr}"
        compare_output((d / "output.txt").read_text(encoding="ascii"),
                       [[1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0]], 44100)
        for invalid in ["12abc\n", "0x10\n", "NaN\n", "Infinity\n", "1e-9999\n", "1e101\n"]:
            expect_failure(d, invalid, "4", "2")
        expect_failure(d, " ".join(["1"] * 100001) + "\n", "44100", "1")
        (d / "output.txt").unlink(missing_ok=True)
        missing = subprocess.run([str(EXE), "does-not-exist.txt", "4", "1"], cwd=d,
                                 text=True, capture_output=True, timeout=TIMEOUT)
        assert missing.returncode != 0 and not (d / "output.txt").exists()
        for arguments in [[], ["input.txt", "1"], ["input.txt", "44101"],
                          ["input.txt", "4", "5"], ["input.txt", "4", "2", "extra"], [""]]:
            bad_cli = subprocess.run([str(EXE), *arguments], cwd=d,
                                     text=True, capture_output=True, timeout=TIMEOUT)
            assert bad_cli.returncode != 0, f"invalid CLI accepted: {arguments}"

        # Group 2: percentile cutoffs at sizes 49, 50, 51 and 100, plus ties.
        d = root / "g2"
        d.mkdir()
        rows = [list(map(float, range(n))) for n in (49, 50, 51, 100)]
        rows.append([0.0] * 25 + [1.0] * 25 + [2.0] * 50)
        text = "\n".join(" ".join(map(str, row)) for row in rows) + "\n"
        expect_success(d, text, 100, 4)

        # Group 3: constant rows, negative/positive values, and incomplete tail in Min-Max.
        d = root / "g3"
        d.mkdir()
        expect_success(d, "5 5 5 5 5 5 5 5\n-5 0 10 5 100\n", 4, 2)

        # Group 4: W-1, W, W+1 and 2W boundaries.
        d = root / "g4"
        d.mkdir()
        rows = [list(map(float, range(n))) for n in (3, 4, 5, 8, 7)]
        text = "\n".join(" ".join(map(str, row)) for row in rows) + "\n"
        expect_success(d, text, 4, 2)

        # Group 5: exact repair edge cases are checked by tests/test_repair.cpp.

        # Group 6: more windows than C; results must remain in chunk order.
        d = root / "g6"
        d.mkdir()
        expect_success(d, " ".join(str(i) for i in range(64)) + "\n", 2, 4)

        # Group 7: one 100000-value row; its binary IPC payload is larger than a pipe buffer.
        d = root / "g7"
        d.mkdir()
        large = [str((i * 37) % 1000) for i in range(100000)]
        large_text = " ".join(large) + "\n"
        expect_success(d, large_text, 10000, 4)

        # Group 8: controlled failure preserves the old result and removes temporary files.
        d = root / "g8"
        d.mkdir()
        expect_failure(d, "1 2 bad 4\n", "4", "2")

        print("PASS: 8 mandatory test groups completed")


if __name__ == "__main__":
    main()
