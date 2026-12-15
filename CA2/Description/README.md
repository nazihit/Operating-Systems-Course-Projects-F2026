# CA2 · Project description

[Project overview](../) · [Assignment PDF · 13 pages](Assignment.pdf) · [Source](../Source/) · [Report](../Report/)

The assignment models a city sound-monitoring system. Each nonempty line contains one independent sequence of numeric samples. The objective is to distribute the work across Linux processes, preserve sample order and handle errors without replacing a valid output file.

| Assignment pages | Task | Implementation |
| --- | --- | --- |
| 1–3 | Set up three processing stages as children of the main process. Give the third stage responsibility for its own workers. | [Process setup](../Source/src/main.cpp) |
| 4–7 | Validate samples, mark percentile outliers, normalize each line and repair complete windows. | [Processing stages](../Source/src/stages.cpp) · [Repair algorithm](../Source/include/algorithms.hpp) |
| 8–10 | Define the output format, frame pipe messages and handle partial reads, errors and early end of file. | [Protocol](../Source/src/protocol.cpp) · [Design notes](../Report/Design.md) |
| 11–13 | Exercise boundary cases, oversized pipe transfers, controlled failures and the three process experiments. | [Tests](../Source/tests/) · [Experiments](../Report/Experiments.md) |

The [two-row demo](../Source/demo.txt) reproduces the example on page 8. The [larger input](../Source/input.txt) includes rows just below, at and above the default window size.
