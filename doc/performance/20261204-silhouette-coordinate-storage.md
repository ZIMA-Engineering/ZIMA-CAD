# Silhouette coordinate-address storage experiment

Status: not integrated. Production remains unchanged.

## Trace and scope

The accepted Pattern measurement still spends seconds preparing a first scene.
`MeshView::upload_mesh()` constructs a temporary coordinate-address map for
silhouette connectivity. It rounds coordinates using the established expression,
assigns an address on first encounter, and uses those addresses for topology and
triangle adjacency. The coordinate vector already owns every unique key; the
current node-based hash map owns a second copy and allocates a node per key.

The candidate uses a temporary open-addressed array of indices into the existing
coordinate vector. It preserves exact equality, first-encounter address order,
coordinate bytes, the rounding expression, candidate sorting and source topology.
No cache survives this upload and no geometric/model reference is redefined.
The existing connectivity-reuse validation must still inspect its actual inputs.

## Acceptance plan

Compare every returned address and stored coordinate byte with the original
implementation, including duplicates, collisions/growth, signed zero, nonfinite
values and actual representative Assembly vertices/edge samples. First measure
alternating helper trials; integrate only if the experiment is promising. Then
run the established silhouette, viewer, appearance and command GUI contracts,
including forced rebuild versus retained connectivity. Compare complete scene
loading/first presentation in alternating fresh processes, memory and work counts,
and final navigation/selection identities and framebuffer checks. Reject the
candidate if it offers no repeatable complete-operation benefit.

No user-visible text or persisted format is proposed. Shared C++ is required;
Linux verification remains a separate release requirement. The frozen accepted
Pattern executable is the baseline (SHA-256
`DEB009EE5E6334E90E440C810B34102F1CC777D20F6B16152EFCD8517B504354`).

## Private experiment result

`build/silhouette-point-index-cpu-checks.log` passes 28 exact sequences and six
alternating trials on the native representative Assembly. Every trial checks
2,533,912 coordinate submissions and 553,869 unique keys against the old map;
addresses and stored coordinate bytes agree, with zero kernel calculation.
Baseline insertion times are 198.950 / 216.790 / 213.186 / 192.763 / 187.893 /
187.281 ms; candidate times are 148.760 / 141.632 / 140.070 / 129.766 / 135.053 /
125.420 ms. Medians are approximately 195.857 and 137.562 ms (58.295 ms saved).
These are lookup-construction timings; post-timing verification copies and map
destruction are excluded. They are not complete user-operation measurements.

The helper is faster but contributes only a small fraction of the remaining
multi-second first-scene preparation. The additional custom hash implementation
has not been integrated into production, and no whole-application speedup is
claimed. Investigate the larger triangle-adjacency construction cost first.
