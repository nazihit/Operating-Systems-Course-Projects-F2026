# Operating Systems

**University of Tehran** · Fall 2026 (پاییز ۱۴۰۵)

Where should work happen, and how much data must move between stages? Two C++17 projects explore these questions in a kernel simulator and a Linux pipeline.

## Projects

| Project | What it does | Key skills |
| --- | --- | --- |
| [CA1 · Kernel architecture simulator](CA1/) | Trace a 65-byte copy through monolithic, layered and modular kernels and compare internal transfers. | C++ interfaces, Kernel architecture |
| [CA2 · Multiprocess signal pipeline](https://github.com/nazihit/Linux-Signal-Pipeline) | Repair signal windows in parallel and write the results in their original order. | Linux processes, Pipe protocols |

## Where to start

For a 65-byte copy, the layered design moves **450 modeled bytes** internally. The other two move **130** each. [The trace](CA1/) explains how to reproduce these counts with `make run`.

## Running the examples

Build with Make and a C++17 compiler. The pipeline needs Linux and uses Python 3 for its test suite.

The [xv6 labs](https://github.com/nazihit/Operating-Systems-Lab-Course-Projects-F2026) apply related ideas inside a teaching kernel.
