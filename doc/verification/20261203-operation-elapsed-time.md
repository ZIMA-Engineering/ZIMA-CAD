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
