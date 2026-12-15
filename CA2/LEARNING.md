# OS behavior experiments and AI-use note

## 1. Memory after `fork`

**Prediction:** The child receives a logically separate address space. Changing an ordinary variable in the child should not change the parent's copy.

**Observation:** The child changes its copy from 10 to 99 and exits. After `waitpid`, the parent still prints `parent value=10`; the child exits successfully.

**Explanation:** `fork` initially gives parent and child equivalent memory contents, commonly implemented with copy-on-write. A later write by the child affects its private view, not the parent's variable.

## 2. Delayed EOF from an inherited write end

**Prediction:** The reader sees EOF only after every open descriptor referring to the pipe's write end has been closed.

**Observation:** The child writes one byte, keeps its inherited write end open for roughly 0.9 seconds, and then closes it. The parent reads the byte immediately, but receives EOF only after the child closes its write end, approximately one second after the experiment starts.

**Explanation:** Closing the parent's write descriptor is insufficient because the child still owns another reference to the same pipe write end. This is why every process must close unused descriptors after `fork`.

## 3. Large response and wait order

**Prediction:** Waiting for a writer before draining a response larger than the pipe capacity can deadlock: the writer waits for buffer space while its parent waits for the writer to exit.

**Observation:** The first subtest writes 8 MiB and uses an alarm to bound the incorrect wait-before-read order; it times out as expected. The second subtest drains the 8 MiB response first and then successfully collects the child with `waitpid`.

**Explanation:** Pipe capacity is finite. Reading the response while the writer runs releases buffer space and allows it to finish. Stage 3 follows this order for every worker batch.

## Use of AI tools

- AI tools (ChatGPT) were used to understand the project requirements and learn the operating-system concepts related to the assignment.
- They were used to clarify C++17 syntax and programming language constructs encountered during development.
- AI assistance helped clarify the responsibilities and data flow between Stage 1, Stage 2, and Stage 3.
- AI tools were used to discuss and resolve issues related to dividing the processing tasks among the three stages.
- They were also used to design test scenarios, review test cases, and understand test results.
- The explanations and suggestions were checked against the assignment PDF and the project was compiled and tested to verify correctness.
