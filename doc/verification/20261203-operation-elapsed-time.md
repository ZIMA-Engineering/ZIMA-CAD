# Elapsed time in operation activity

The existing central activity overlay, compact confirmation indicator and status
progress bar display elapsed whole seconds. A monotonic timer starts with the
outer operation. Nested phases and message changes retain that origin; a new
operation resets it. Completion freezes the status duration before the existing
delayed hide. Existing percentage progress remains visible. This is measured
elapsed time, not an estimate of remaining work.

Overlay updates reuse the existing animation timer and only change time text
when the second changes. The status timer runs only during an active status
operation. No worker accesses widgets. As with the existing spinner, a blocked
GUI event loop cannot repaint during a synchronous phase; the next update uses
the true monotonic duration rather than counting timer callbacks.

The new shared translation key is present in Czech, English, German, French and
Russian. Activity tests cover timed updates, nested phase continuity, message
changes, parent retirement and reset; translation tests exercise the selected
language. The Windows build passed. Operation activity tests passed in 4.35 s,
the complete UI contract suite in 43.10 s and the five-language translation
contract in 23.21 s (`build/elapsed-activity-ctest.log` and
`build/elapsed-ui-ctest.log`). The real large-Assembly opening also passed the
status-bar end-to-end assertion (`placement-point-before-reference-entry`):
its completed localized message retained the measured 55-second duration.
No native document format or geometry behavior changes.

## December 4 release check

The fresh release FEM GUI gate still expected the indeterminate progress text
to equal the phase/iteration label alone. The elapsed-time suffix made that old
assertion fail even though the required translated label remained displayed.
The verifier now matches the complete localized phase/iteration plus a numeric
elapsed-seconds value, anchored at both ends. It does not merely accept an
arbitrary suffix or remove the translated iteration check. The existing loop
covers Czech, English, German, French and Russian in both light and dark themes.
Product progress rendering, geometry and persistence are unchanged; the
translation template is the existing five-language elapsed-time key.

The corrected full FEM Body GUI gate passed in 91.20 s, including the ten
language/theme progress-paint checks and the remaining FEM scenarios. The
three-test native/GUI FEM group passed in 97.87 s. Logs are retained under
`build/release-0401/preflight-fem.log`. Clean committed release acceptance is
still required; this diagnostic run temporarily used the corrected verifier.
The Czech dark-theme and English light-theme progress screenshots were also
visually inspected: phase, elapsed seconds and percentage remain readable.
Copies are retained under `build/release-0401/elapsed-progress-inspected/`.
