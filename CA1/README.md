# One file copy, three kernel architectures

[Operating Systems](../) · CA1 · University of Tehran · Fall 2026 (پاییز ۱۴۰۵)

The same user program copies a file through a common API backed by a [monolithic kernel](1_monolithic/), a [strictly layered kernel](2_layered/) and a [modular kernel](3_modular/). The simulated hardware and tracing interface are shared. The modular version supports replacing a service while protecting open handles.

[Assignment](Assignment.pdf) · [Report](docs/REPORT.md)

**Skills practiced**  
C++ interfaces · Kernel architecture · Tracing · API testing

## Run the comparison

```sh
make run
```

The C++17 runner checks API behavior, failure paths, module lifecycle and trace accounting. The supplied suite reports **127 passed, 0 failed**.

## What the trace shows

The 65-byte example forces a second read after a full 64-byte buffer. All three implementations issue three disk reads, including the EOF check, and two writes. The layered implementation moves 450 modeled bytes internally, compared with 130 in each of the other two. These counters describe simulated transfers and calls. They do not measure elapsed time.

See the [test runner](test_runner.cpp), [tracer](platform/Tracer.cpp), [comparison report in Persian](docs/REPORT.md) and [notes on other architectures](OTHER_ARCHITECTURES.md).

The [original starter instructions](submission/README.md) describe the course template. This folder contains the completed implementation. Run the commands above directly from this folder.
