# Release website manifest verification

Date: 2026-12-07

The clean Windows candidate at `41e28babd7bb28ebdabcee50cec1fb772c03a25a`
passes all 17 Sheet, three FEM, one Sketch toolbar, two Spline and three Gear
release gates. Packaging stops in `copy_public_site` before archive creation
because `www/_source/outputs.json` still identifies pre-conversion native guide
examples. This is a stale inventory, not a new native-model conversion.

Running the established `www/build.py` refreshes 12 native-example digests and
changes none of the 2,217 generated content files. All 12 current digests match
the verified `output_sha256` values in
`build/verification/linked-format-repository-assets-install-v1.json`.
The model bytes are unchanged. The comparison receipt is
`build/release-0701/website-manifest-repair.json`.

The website check also identifies stale capture digests for the five native
`dialogs/{cs,en,de,fr,ru}/surface-from-solid.png` screenshots. The existing
committed images were individually inspected: each shows the localized shared
dialog with complete controls. Only their five SHA-256 values in
`doc/guides/images/capture-manifest.json` change; pixels, capture provenance and
parent-size metadata are preserved. Evidence is recorded in
`build/release-0701/guide-capture-manifest-repair.json`.

`www/check.py` passes: 932 HTML pages, 26,957 local references, all five language
sets and the exact runtime/public file inventory. Logs are
`build/release-0701/website-build.log` and `website-check.log`.

Localization review: no user-visible strings change. Existing Czech, English,
German, French and Russian content and screenshots are retained and checked.
No modeling, persistence, placement, dependency or native-format code changes.
This verifies the manifests; it does not replace final packaged acceptance.
Linux execution remains unverified on this Windows host.
