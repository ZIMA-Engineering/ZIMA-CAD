# Workshop bending data

The user supplied a photograph on 2026-12-01 and confirmed that R1 denotes the
punch radius, V the die opening, and the CAD convention was Ri = sheet thickness.
The photo and all 33 source rows are retained. The final digit in row 10 is
uncertain, so this row has no numeric shortening and no generated tool.

The other 32 rows become ordinary native catalogue records in three separate
grade-specific Workshop groups. Each note retains the signed shortening and
provenance. An effective K is derived at Ri = t, with the original 90-degree
range retained exactly. The source does not establish a universal material K,
physical bend radius or accuracy on another press. No modeling algorithm,
placement contract or native document schema was changed.

The explicit local installation appended 32 records to the user's existing 96
starter records, giving 128. Existing rows, group definitions and preferred
choices were compared unchanged. Repeated merge is a no-op; source-generated
files pass `tools/generate-bending-workshop-presets.py --check`.

Windows Release verification passed:

- All 32 records parsed and round-tripped through the native catalogue code.
- Every record created a real native Bend, survived Undo/Redo and native
  save/reopen, then regenerated cold with a native Unbend operation.
- Developed length was recovered independently from integrated BRep volume
  divided by strip width and thickness. Subtracting twice the outside setback
  reproduced each original signed shortening within 1e-6 mm.
- The pre-existing Bend, Line Bend, drawing-note, source-conversion and
  persistence contracts also passed in the same native test executable.
- The actual editor loaded all grade groups and 2 mm tool variants in all five
  languages and both themes. Unchanged OK preserved every full-precision field.
- The generator checks the original photo's SHA-256, all row identities, exclusion
  of the unclear value, K bounds, equation reconstruction and language coverage.

The editor test ran with `QT_QPA_PLATFORM=offscreen` at the user's request to open
no windows. Native tests completed in approximately 4.3 s and the UI contract in
approximately 1.9 s. Logs are `build/verification/workshop-{build,native-tests,ui-tests}.log`.
The offscreen rendering initially had no usable font. Repeating the same matrix
with `QT_QPA_FONTDIR=C:/Windows/Fonts` passed in 2.25 s; the Czech dark screenshot
was then visually inspected with readable labels and the expected 2 mm ALMG3 row.
This changes only the test environment, not application fonts or rendering.
The runtime DLL deployment reported a locked Qt6Core.dll in the running user
application; its SHA-256 matched the SDK DLL exactly and the build exited zero.

Five localized reference pages are available under the existing File Manager
Sheet metal source, Bending tables directory. They show the original table,
effective K values, the excluded row and the photo link. No new application UI
strings are introduced; catalogue group labels and generated pages cover cs,
en, de, fr and ru. Record notes are authored content; local installation uses cs.

Linux and independent production measurements were not run. Radius-independent
deduction is not newly implemented: changing modeled Ri requires a newly derived
K, and the ordinary catalogue matching rules remain in force.
