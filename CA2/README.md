# CA2 · Ordered signal processing with Linux processes

[Operating Systems](../) · University of Tehran · Fall 2026 (پاییز ۱۴۰۵)

[Source](Source/) · [Description](Description/) · [Assignment PDF](Description/Assignment.pdf) · [Report and results](Report/)

Each input line contains a separate signal. This C++17 program uses child processes to flag outliers, normalize samples and repair complete windows. Workers can finish in any order. Each output row preserves the original order of its windows.

## Run the demo

On Linux, start at the repository root. The build uses GNU Make and `g++`. The tests also require Python 3.

```sh
cd CA2/Source
make
./os_project2 demo.txt 4 2
cat output.txt
make test
```

The [demo](Source/demo.txt) has two rows. With a window size of four, the first row has only three samples and produces no chunks. The second has eight identical samples, so normalization produces two all-zero chunks.

```text
ROW 0 0
ROW 1 2
CHUNK 0 0.000000 0.000000 0.000000 0.000000
CHUNK 1 0.000000 0.000000 0.000000 0.000000
```

Run `./os_project2 input.txt` from the same directory for the [full input](Source/input.txt). The optional window size ranges from 2 to 44,100 and defaults to 44,100. The worker limit ranges from 1 to 4 and defaults to 4.

## Follow one row

1. [The parent](Source/src/main.cpp) creates four pipes and starts three child processes. It sends the input path to the first stage.
2. [The processing stages](Source/src/stages.cpp) mark outliers, then normalize the whole row, including any incomplete tail. Only complete windows go to workers.
3. [The repair algorithm](Source/include/algorithms.hpp) looks for the nearest unflagged samples on either side within the same window. It uses the original mask so one repair cannot influence the next.
4. Stage 3 reads the workers’ results before waiting for them to exit. It places each result at its chunk index. The parent publishes `output.txt` only after validating the messages and child exit statuses.

## Check the results

`make test` runs a [repair test](Source/tests/test_repair.cpp), [eight test groups](Source/tests/run_tests.py) and [three process experiments](Source/experiments/). The [report](Report/) includes the expected output, screenshots, design notes and original notebooks.

**Skills practiced** · Linux process management, interprocess communication, bounded concurrency and failure recovery
