# CA1 · One file copy, three kernel architectures

[Operating Systems](../) · University of Tehran · Fall 2026 (پاییز ۱۴۰۵)

[Source](Source/) · [Description](Description/) · [Assignment PDF](Description/Assignment.pdf) · [Comparison report in Persian](Report/)

How does kernel structure affect the work behind a single file copy? This C++17 simulator runs the same [`copy_file` program](Source/app/UserPrograms.hpp) on three implementations of a [shared API](Source/platform/OSApi.hpp). Each uses the same virtual disk and file engine.

## Run the comparison

Run this command from the repository root.

```sh
make -C CA1/Source run
```

The [test runner](Source/test_runner.cpp) checks file operations, boundary cases, error handling, module replacement and trace accounting. The supplied suite reports **127 passed, 0 failed**.

## Read the trace

A 65-byte file just exceeds the 64-byte buffer. The program copies a full block, then one more byte. The [tracer](Source/platform/Tracer.cpp) counts data transfers along each path.

| Architecture | How a request travels | Transfers | Modeled bytes |
| --- | --- | ---: | ---: |
| [Monolithic](Source/1_monolithic/MonolithicKernel.cpp) | A system call table dispatches the request to a kernel handler. | 4 | 130 |
| [Strictly layered](Source/2_layered/) | Requests pass through the API, filesystem, drivers and hardware. | 9 | 450 |
| [Modular](Source/3_modular/ModularKernel.cpp) | The kernel selects an active service and protects modules with open handles from removal. | 4 | 130 |

The 130 bytes come from reading 65 bytes into the user buffer and writing them back out. The layered driver also records five 64-byte block transfers, adding 320 bytes. These counters describe data movement in the simulator. They do not measure elapsed time.

**Why three disk reads?** Two fetch the source blocks. The last write changes just one byte, so the [file engine](Source/platform/SimpleFileEngine.hpp) reads the destination block before updating it. The final API read that detects end of file returns zero without accessing the disk.

[Full report](Report/) · [Captured output](Report/comparison_output.png) · [Other kernel architectures](Report/OtherArchitectures.md)

**Skills practiced** · C++ interfaces, kernel design, tracing, resource management and API testing
