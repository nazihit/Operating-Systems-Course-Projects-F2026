# Design and IPC protocol

## Process tree and pipe ownership

```text
main
├── Stage 1: parse + outlier mask
├── Stage 2: Min-Max normalization
└── Stage 3: windowing + worker scheduling
    ├── worker for chunk 0
    ├── worker for chunk 1
    └── ...
```

The four unnamed one-way pipes are created by `main` before the first `fork`:

| Pipe | Writer | Reader | Data |
|---|---|---|---|
| `path` | main | Stage 1 | path length and path bytes |
| `stage12` | Stage 1 | Stage 2 | sequence, count, values, outlier mask |
| `stage23` | Stage 2 | Stage 3 | sequence, count, normalized values, mask |
| `stage3main` | Stage 3 | main | ordered ROW/CHUNK results, END or ERROR |

All three Stage processes are direct children of `main`. Each worker has its own private pipe; only that worker writes its chunk identifier, sample count, and repaired values to that pipe. A worker never writes to the main result pipe. Each child closes pipe ends that it does not use. Stage 3 closes its worker-pipe write end in the parent and each worker closes all worker-pipe descriptors except its own write end. This prevents inherited write ends from delaying EOF.


### File descriptor ownership

The symbolic descriptors below represent the read (`[0]`) and write (`[1]`) ends returned by `pipe()`. After all three Stage processes are forked, each process keeps only the descriptors it needs:

| Process | Descriptors kept open | Unused descriptors closed |
|---|---|---|
| Main | `path[1]` until the path is sent; `stage3main[0]` until results are received | `path[0]`, both `stage12` ends, both `stage23` ends, and `stage3main[1]` |
| Stage 1 | `path[0]`, `stage12[1]` | `path[1]`, `stage12[0]`, both `stage23` ends, both `stage3main` ends |
| Stage 2 | `stage12[0]`, `stage23[1]` | both `path` ends, `stage12[1]`, `stage23[0]`, both `stage3main` ends |
| Stage 3 | `stage23[0]`, `stage3main[1]` | both `path` ends, both `stage12` ends, `stage23[1]`, `stage3main[0]` |
| Worker | Only its own private worker-pipe write end | Its private read end, all other worker-pipe ends, and inherited Stage 3 input/output descriptors |

During each worker batch, Stage 3 keeps the private read ends, closes each corresponding write end immediately after forking that worker, and closes each read end after receiving its complete response. The temporary output file is opened by `main` only after all three Stage processes have been forked, so its descriptor is not inherited by them.

## Message framing

Pipes carry byte streams, so every field is transferred with `read_all`/`write_all`; partial I/O and `EINTR` are handled. Scalar fields use fixed-width 32-bit or 64-bit integers, followed by native `double` arrays and one-byte mask entries. This protocol is local to processes of the same executable on the same Linux machine.

For Stage-to-Stage communication, each message begins with a 32-bit type:

- `DATA`: 64-bit sequence, 32-bit sample count, `count` doubles, then `count` mask bytes.
- `END`: 64-bit count of nonempty input lines processed.
- `ERROR`: 32-bit error code, 32-bit message length, and a short diagnostic string.

Stage 3 sends `ROW` to `main`: 64-bit sequence, chunk count, then for each chunk its identifier, sample count, and values. It finishes with `END` and the total row count, or propagates `ERROR`. The receiver verifies sequence numbers, chunk identifiers, sizes, counts, and finite numeric values. EOF by itself is never treated as success.

### Protocol design rationale

Anonymous one-way pipes were selected because the assignment requires communication between related processes running on the same Linux machine. Each communication channel has a fixed sender and receiver, making pipes suitable for this process pipeline.

A binary protocol was chosen instead of text-based messages because the communicating processes run the same executable on the same machine. Fixed-width integer fields, explicit message types, and length fields provide clear message boundaries and simplify validation. Binary arrays also avoid unnecessary text conversion and parsing overhead.

The protocol is not intended for network communication or cross-platform data exchange. Complete read/write helper functions handle partial transfers and interrupted system calls.

Worker responses use their private pipes and contain a 32-bit chunk identifier, a 32-bit sample count, and the corresponding repaired double values. Stage 3 validates the response and checks the worker's exit status using `waitpid`.

## Processing and worker scheduling

Stage 1 preserves original sample order. For `n < 50` it creates an all-zero mask. Otherwise it sorts a copy only to calculate the two percentile thresholds from the assignment; values strictly outside the thresholds are marked, and equality is retained. The original values and mask are sent unchanged to Stage 2.

Stage 2 calculates minimum and maximum over the entire line, including outliers and the incomplete tail. A constant line becomes all zeroes; otherwise it applies `(x-min)/(max-min)`, verifies finiteness, and permits only the specified tiny boundary correction.

Stage 3 calculates `K=n/W` and processes only `K*W` values. It creates exactly one worker per complete chunk. Workers in a batch are all forked before any are waited for. The batch size is at most `C`. Stage 3 drains each worker's private response pipe completely before calling `waitpid` for the batch. Thus a response larger than pipe capacity cannot block a worker while Stage 3 waits for its exit. Results are copied into chunk-indexed positions and emitted in ascending chunk order even if workers finish in another order.

Each worker searches for the nearest healthy sample on both sides within its own window, always using the original normalized values and mask. It averages two neighbors, copies the only available neighbor, or writes zero if the window contains no healthy sample. A repaired outlier is never used as a neighbor for another outlier.

## Failure handling and output publication

Input validation, pipe/fork/read/write failures, malformed messages, early EOF, worker failures, and output-file failures are reported through an ERROR message where possible and to `stderr` in `main`. `SIGPIPE` is ignored so a broken pipe becomes a checked write failure. Stage 3 drains and reaps launched workers before returning a worker error. `main` waits for all three Stage processes and accepts success only after a valid END, matching row counts, EOF after END, and zero exit status from every Stage.

`main` does not open or parse the input file. It sends the path to Stage 1. After creating the three Stage processes, it opens a unique temporary output file in the current directory. It publishes the file with `rename` only after all checks succeed; otherwise it removes the temporary file and leaves any previous `output.txt` untouched.
