# CA2 · Design, experiments and results

[Project overview](../) · [Source](../Source/) · [Description](../Description/)

The pipeline separates work across processes while keeping one writer responsible for the final output. The [design report](Design.md) documents pipe ownership, message layouts, scheduling and failure handling. The [experiment notes](Experiments.md) record the predictions and observations behind those decisions.

## Reproducing the results

Build with `make` in [`CA2/Source`](../Source/), then run each command there. A successful run replaces `output.txt` in the working directory.

| Command | Observed result | Evidence |
| --- | --- | --- |
| `./os_project2 demo.txt 4 2` | Two rows, with zero chunks in the first and two in the second. | [Saved output](Results/output.txt) · [Demo screenshot](Results/demo.png) |
| `./os_project2 input.txt` | Ten rows and six complete chunks at the default window size. | [Row and chunk counts](Results/input.png) |
| `make test` | The repair check, eight test groups and three process experiments passed. | [Test output](Results/make-test.png) |

## Why the order of operations matters

| Experiment | Observation | Effect on the pipeline |
| --- | --- | --- |
| [Memory after `fork`](../Source/experiments/fork_memory.cpp) | The child changes its copy of a variable to 99. The parent still reads 10. | Workers send repaired samples back through pipes. |
| [Delayed end of file](../Source/experiments/missing_eof.cpp) | A single inherited write descriptor keeps the reader waiting. | Each process closes unused pipe ends. |
| [An 8 MiB response](../Source/experiments/large_pipe_wait.cpp) | Waiting for the child first times out. Reading first allows the writer to finish. | The scheduler drains response pipes before calling `waitpid`. |

The timeout in the last experiment is deliberate. An alarm interrupts the blocked wait so the test can demonstrate the working order in the same run.

## Original notebooks

[Build and usage](Notebooks/README.ipynb) · [IPC design](Notebooks/DESIGN.ipynb) · [Experiments and development notes](Notebooks/LEARNING.ipynb)
