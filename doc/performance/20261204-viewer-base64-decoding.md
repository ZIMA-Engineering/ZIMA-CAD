# Viewer binary decoding experiment

Status: rejected; the production decoder is restored. The accepted native-source
retention queues remain unchanged. No persisted format or UI text changed.

The candidate used a static alphabet table, pre-sized output and a full-quartet
loop, handling only the last quartet's optional padding separately. It retained
the existing noncanonical padding-bit acceptance, invalid-input rejection and
diagnostic strings. A private comparison checked 617,273 inputs, including all
byte substitutions in lengths below 68, 30,000 random malformed inputs, every
valid decoded length through 4,096 and explicit padding cases. Decoded bytes and
errors matched the original implementation exactly.

A serial A/B/B/A/A/B helper test decoded 96 MiB per sample. Baseline times were
109.223, 115.508 and 118.345 ms; candidate times were 86.5686, 73.3887 and
77.3971 ms. The median helper improvement was 33.0%. This did not establish a
useful complete-operation benefit.

Six fresh application processes used the representative isolated ZE0064
Assembly, serially, with no concurrent build or second benchmark. The accepted
source-retention executable was the baseline. All runs used the same viewport
and exact scene counts; all exited successfully. Raw samples, executable hashes
and memory measurements are in `build/viewer-base64-comparison.json`.

| Complete/phase measurement | Baseline median ms | Candidate median ms |
| --- | ---: | ---: |
| Open to first complete frame | 32,442.5 | 32,187.9 |
| Source hydration | 23,019.760 | 22,781.141 |
| Part loading | 16,442.660 | 16,179.929 |
| Typed final Body packets | 6,560.720 | 6,393.357 |
| Cache expansion, outside the changed decoder | 5,570.101 | 5,495.248 |
| Display adjacency, outside the changed decoder | 2,818.594 | 2,829.271 |

The first baseline sample took 40,326 ms, including slower unchanged phases;
it is retained in the data. The other baseline samples were 32,162.4 and
32,442.5 ms; candidates were 32,069.5, 32,280.0 and 32,187.9 ms. The 254.6 ms
median difference (0.78%) overlaps observed variation and does not justify
retaining this additional decoder path. No application-wide speedup is claimed.
No additional GUI or Linux campaign was run for the rejected candidate.
