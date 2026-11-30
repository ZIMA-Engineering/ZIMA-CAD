# Start-template paths outside the installation

Packaged New Document GUI verification of 2026113003 exposed a Windows path
failure: a custom start Part existed, but its path contained enough parent
components to exceed the normal Windows path limit before normalization.
The raw test path had 260 characters; its normalized spelling had 157.
Direct native Open succeeded because its I/O boundary normalized the path,
while New Part reported that the start document did not exist.

The shared template resolver now normalizes the joined path before checking
existence, and uses the established native file I/O path adapter for that
check. It returns the normalized portable path. Part, Assembly and Drawing
use this same resolver. No settings, model format or placement contract changes.

Native regression coverage exercises relative and absolute paths containing
32 parent-directory pairs, all three start-document kinds, absent templates
and unchanged factory template bytes. That target passed in 10.65 seconds.
The rebuilt Windows GUI passed creation/editing of custom templates in mm
(50.30 seconds) and inches (53.53 seconds), each across all five languages.
These checks exercise the first editable context and ordinary command
availability. Packaged execution remains a separate release gate.
No new user-visible text is introduced.

Build 2026113003 was retained as an unpublished draft. Its successful archive,
signature and native factory checks are not a claim that its New Document GUI
passed. No immutable source tag is moved. Linux execution is not claimed.
