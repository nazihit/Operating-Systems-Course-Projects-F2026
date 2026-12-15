# Operating Systems

**University of Tehran** · Fall 2026 (پاییز ۱۴۰۵) · C++17

The first project follows a file copy through three simulated kernels. The second uses Linux processes and pipes to repair signal samples while preserving their order.

| Project | Source | Description | Report |
| --- | --- | --- | --- |
| [CA1 · Kernel architecture simulator](CA1/) | [Three kernels and tests](CA1/Source/) | [Project brief](CA1/Description/) · [PDF](CA1/Description/Assignment.pdf) | [Trace comparison](CA1/Report/) |
| [CA2 · Multiprocess signal pipeline](CA2/) | [Pipeline and tests](CA2/Source/) | [Project brief](CA2/Description/) · [PDF](CA2/Description/Assignment.pdf) | [Design, experiments and results](CA2/Report/) |

## Run the projects

Use GNU Make and a C++17 compiler. CA2 also needs Linux and Python 3 for the test suite. Run these commands from the repository root.

```sh
make -C CA1/Source run
make -C CA2/Source test
```

## Results to explore

- **CA1** · Copying 65 bytes produces the same three disk reads and two writes in all three kernels. The [trace](CA1/Report/comparison_output.png) shows why the layered design accounts for 320 extra bytes of internal transfers.
- **CA2** · A worker can fill its pipe and block while its parent waits for it to exit. The [8 MiB experiment](CA2/Report/Experiments.md) reproduces this problem and shows why the pipeline reads before calling `waitpid`.

The separate [Operating Systems Laboratory](https://github.com/nazihit/Operating-Systems-Lab-Course-Projects-F2026) covers shell and kernel changes in x86 xv6.
