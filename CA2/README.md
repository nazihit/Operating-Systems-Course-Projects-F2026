# Ordered signal processing with Linux processes

[Operating Systems](../) · CA2 · University of Tehran · Fall 2026 (پاییز ۱۴۰۵)

A C++17 pipeline reads one signal per line, marks outliers, normalizes each row and repairs complete windows in child processes. Workers may finish out of order. The parent still publishes chunks in input order and preserves the previous output if a stage fails.

[Assignment](Assignment.pdf) · [Design](DESIGN.md) · [Experiments](LEARNING.md) · [Notebooks](notebooks/) · [Results](results/) · [Complete submission (ZIP)](Submission.zip)

**Skills practiced**  
Linux processes · Pipe protocols · Bounded concurrency · Failure recovery

```text
Input → Parse and flag → Normalize → Window workers → Ordered output
```

The parent sets up four pipes before forking. The scheduler bounds the number of workers awaiting collection. Each worker repairs a flagged value from the nearest healthy neighbors within its own window.

## Run on Linux

```sh
make
./os_project2 demo.txt 4 2
cat output.txt
make test
```

The arguments after the path are the window size (2–44,100) and worker limit (1–4). They default to 44,100 and 4. In [the demo](demo.txt), the first row has no complete window and the second yields two all-zero chunks after normalization. Incomplete tails contribute to the row's minimum and maximum.

`make test` uses Python 3 to run eight groups of checks, a repair test and three process experiments. See the [IPC protocol](DESIGN.md), [experiments and development notes](LEARNING.md), [stage implementation](src/stages.cpp) and [tests](tests/).
