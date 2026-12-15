# CA1 · Project description

[Project overview](../) · [Assignment PDF · 15 pages](Assignment.pdf) · [Source](../Source/) · [Report](../Report/)

The assignment asks for three kernel designs that expose the same file and console services. Keep the user program, public API and tests fixed so that the comparison isolates how each kernel handles a request.

| Assignment pages | Task | Implementation |
| --- | --- | --- |
| 1–6 | Define the API contract, file handles, errors and virtual hardware shared by the three designs. | [Platform](../Source/platform/) · [User program](../Source/app/UserPrograms.hpp) |
| 7 | Dispatch calls through a monolithic kernel and maintain its file descriptor table. | [Monolithic kernel](../Source/1_monolithic/) |
| 8–9 | Route requests through adjacent layers and record transitions and data copies. | [Layered kernel](../Source/2_layered/) |
| 9–11 | Load and replace service modules while protecting open file handles. | [Modular kernel](../Source/3_modular/) |
| 12–15 | Compare the traces and explain the observed costs and architectural trade-offs. | [Comparison report](../Report/) · [Other architectures](../Report/OtherArchitectures.md) |

The [original starter instructions](StarterInstructions.md) refer to the course template. For the completed project, follow the [build instructions](../#run-the-comparison).
