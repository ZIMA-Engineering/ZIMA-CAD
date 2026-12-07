# Component insertion render preparation

## Completed shading prefix reuse

The representative ZE0064 Assembly contains 1,228,282 display triangles.
Inserting the verification Part adds 20 triangles. A retained input scene already
owns the completed float positions and corner normals of referenced triangles.
Recalculating those unchanged normals is unnecessary.

`shaded_triangle_vertices_with_prefix` reuses that data only after exact triangle,
bitwise double-coordinate and complete face/occurrence identity comparisons.
Appended referenced faces must have independent identities. Unreferenced facets
in both the prefix and suffix are calculated together using their original
vertex-index incidence and order. The ordinary shading implementation handles
those facets. Invalid or incomplete retained data takes the ordinary full path.
No additional persistent cache, precision change or native format change exists.

The native matrix passes 42 focused reuse/invalidation cases, 60 curved,
mirrored, duplicate-vertex and mixed-identity prefix comparisons, and the 150
preceding normal-fan cases. Five viewer/GPU gates pass (25.52 s), including
silhouette connectivity, normal bounds, authored source wires and translation.
The strengthened native matrix passes separately in 2.16 s.

The large GUI check compares complete GPU data with a forced full upload, then
checks the three source/target reference pairs, native identities, supports,
metadata and Cancel restoration. GPU bytes match exactly; maximum framebuffer
channel difference is one 8-bit level. Maximum reference coordinate difference
is 3.9968e-14 mm. No material calculation occurs. With diagnostics enabled,
shading preparation is 275.330 ms versus 632.671 ms for the forced complete
calculation; these phases are not complete user-operation timings.

### Serial ordinary A/B measurements

Windows Release, same machine and private fixtures, warmed files, profiling and
the additional forced-full oracle disabled. Builds and other large tests were
not running concurrently. Baseline is the accepted 05:37 local runtime; the
candidate additionally contains test-only stock verification updates.

| Sample | Baseline open | Candidate open | Baseline Cancel | Candidate Cancel |
| --- | ---: | ---: | ---: | ---: |
| 1 | 7,651.73 ms | 7,311.76 ms | 444.847 ms | 415.840 ms |
| 2 | 7,748.74 ms | 7,267.25 ms | 431.470 ms | 494.710 ms |

The mean complete opening changes from 7,700.235 to 7,289.505 ms (5.33%). This
is a modest verified improvement; insertion opening still exceeds the target.
Cancel variability does not establish a speedup there. Each run passes exact
reference and zero-material-calculation checks, and fixture/executable hashes
remain unchanged. Full fixture durations include expensive independent test
oracles and are not ordinary insertion latency.

Private evidence under `build/verification/toyota-step-20261205`:

- `shading-prefix-mixed-gates.log`, `shading-prefix-matrix.log`
- `component-shading-prefix-mixed-large.log`
- `shading-prefix-comparison/receipt.json` and four corresponding logs

## Omit unused smooth-face adjacency

The renderer draws native smooth-face silhouettes from its smooth triangle
normals. Its separate triangulation-side adjacency candidates are consumed only
for unreferenced faceted geometry. Source tracing found no picking consumer of
the unused smooth-face candidate records. A follow-up candidate omits these
records and topological exclusions that cannot affect a faceted candidate.
It retains the complete old calculation as a forced verification oracle.

The 86-case connectivity matrix compares all actual rendering inputs and the
framebuffer against the complete previous adjacency calculation. It covers all
five display modes, native/faceted mixtures, topology/owner/identity changes,
coordinate-class splits and merges, nonmanifold and invalid triangles, retained
prefixes, exclusions and overlays. GPU inputs match exactly; the maximum
framebuffer channel difference is one 8-bit level. The final matrix passes in
12.75 s. Four related viewer gates also pass. An initial image mismatch exposed
an inconsistent camera-center setup in the comparison fixture; both views now
receive the same mesh-fit transition. No image tolerance was relaxed.

The large Assembly check also passes exact GPU inputs, framebuffer, all three
reference pairs, zero material calculations and full Cancel restoration. The
maximum native coordinate difference remains 3.9968e-14 mm. Diagnostic adjacency
preparation takes 304.023 ms for insertion; the forced complete calculation takes
2,974.004 ms. These diagnostic phases are not complete user-operation timings.

### Serial ordinary A/B after both changes

Using the same protocol and accepted 05:37 baseline as above, with both renderer
changes enabled in the candidate:

| Sample | Baseline open | Candidate open | Baseline Cancel | Candidate Cancel |
| --- | ---: | ---: | ---: | ---: |
| 1 | 7,727.39 ms | 6,139.88 ms | 425.197 ms | 460.679 ms |
| 2 | 7,552.87 ms | 6,073.91 ms | 491.680 ms | 479.851 ms |

Mean complete opening changes from 7,640.130 to 6,106.895 ms (20.07% reduction).
This remains above the desired insertion latency. No Cancel speedup is claimed.
All four runs pass native reference, zero-calculation and Cancel checks; both
fixtures and both executable hashes remain unchanged during comparison.
Candidate GUI SHA-256:
`fa6630c649718f677ba97e908f767d3b21f647a5309106db8280bfd01868233a`.

Additional private evidence under `build/verification/toyota-step-20261205`:

- `faceted-adjacency-gates.log`, `faceted-adjacency-mixed.log`
- `component-faceted-adjacency-large.log`
- `faceted-adjacency-comparison/receipt.json` and four corresponding logs

No user-visible text changed; all five language catalogues remain applicable.
The separate final dialog/localization/FORM/template/surface-source matrix passes
5/5 in 244.61 s (`final-ui-contracts.log`). Linux has not been executed. No new
public release, commit or push accompanies this record.
