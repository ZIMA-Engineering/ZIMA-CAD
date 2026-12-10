# Bend attachment to a Flat side

## Report and cause

On the user's `GERGERG.prtz`, attaching a Bend to the side of the second Flat
reported that no planar joining face was available. A second unchanged OK did
not retain the unresolved definition.

The current side face retains its oldest authored ancestry. Resolving this
attachment only against the original face packet selected the base Flat's
historic face instead of the current extended wall. Sheet attachment now reads
the exact current boundary packet, keeping its reference identity. This does
not rebuild topology or use presentation tessellation as a reference.

Preparation failures retain the previous placement and owned profile and flow
through the shared modeling-confirmation lifecycle: first OK reports a private
failure; second unchanged OK retains the unresolved definition without repeating
calculation. Source or parameter changes invalidate the acknowledgement. Cancel
discards it. No fabricated valid material is published.

## Windows verification

- Generated ordinary-Body fixture: 36 boundary/endpoint/midpoint combinations
  passed creation, independent sector-volume equations, repeated 65/115-degree
  edits, native cold regeneration, reference identity and Undo/Redo.
- Isolated copy of the user's saved document: the same 36 combinations passed.
  The original file was not modified. Its SHA-256 is
  `ea5d31522fcf7342b76709c3a399d843110220beb887f902a1d8a5970be9fc5f`.
- Both fixtures passed four create/edit and reference-side failure variants,
  including private first OK, cached second OK, source/parameter invalidation,
  Cancel, unresolved save/reopen, Undo/Redo and reference repair. These cases
  report unresolved placement; they do not independently establish coverage of
  every possible profile-preparation exception.
- The actual Bend GUI contract passed in 15.93 seconds, including mouse selection
  of the vertical side, both endpoint/midpoint choices, successful OK, failure
  confirmation and repair. The resulting side Bend was visually inspected.

Evidence: `build/bend-side-generated.log`, `build/bend-side-user-final.log`,
`build/bend-gui-check.log`, and
`build/cpp-windows-release/bend-arc-ui-contract/bend-side-success.png`.

The three changed validation messages are translated in all five catalogues.
Final catalogue/UI gates and the affected broader Sheet regression matrix remain
release checks. Linux execution has not been verified.
