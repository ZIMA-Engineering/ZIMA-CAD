# Optional bending tables

## Engineering basis

A catalogue row describes a shop-verified combination of technological material
group, sheet thickness, die, punch, inner radius and K factor. It is not a
universal property of a die. Tool selection also depends on the bending method,
material and angle, as described in the
[TRUMPF bending tools manual](https://www.trumpf.com/filestorage/TRUMPF_Master/Products/Services/Bending_tools/Manuals/TRUMPF-bending-tools-manual-EN.pdf).
The [Bystronic tooling catalogue](https://bystronic-mediacenter.picturepark.com/v/F0QFO88g/)
provides air-bending selection tables and approximate radius relationships.
Those approximations are not automatically substituted for measured shop data.

K locates the neutral layer through the thickness. For a circular bend with
inner radius Ri, thickness t and bend angle a in radians, the developed neutral
length is a * (Ri + K*t), and the outer radius is Ri + t. This agrees with the
[SOLIDWORKS K-factor definition](https://help.solidworks.com/2025/english/solidworks/sldworks/c_K_Factor.htm).
The existing ZIMA-CAD sheet calculation remains authoritative; selecting a tool
supplies its existing radius and K inputs.

## Catalogue and ownership

Global Settings > Sheet Metal exposes the catalogue directory, optional use for
new Parts, a technological material group and the table editor. The default
location is `config/lib/01-ZIMA-CAD/01-SHEETMETAL/02-BENDING/bending-tools.json`. The normal
project/global configuration resolution applies to its configured path.

Groups are separate from the physical material database. Factory groups cover
structural steel, stainless steel, aluminium, copper and brass; users may add
their own. Factory thickness lists are conveniences, not manufacturing limits.
No calibrated tools are supplied as fabricated factory data. **Add starter
presets** adds 96 explicitly estimated rows for steel, stainless steel and
aluminum to the editor's private draft. Existing records, names and preferred
tools remain unchanged; repeated insertion is idempotent. Cancel discards the
insertion and OK saves ordinary editable catalogue records. A new tool needs
an authored name and V opening before saving. Rows include manufacturer, punch,
angle interval and a note. One preferred row is permitted per group/thickness.
The editor orders thicknesses numerically and tool rows by V opening and name.

The editor keeps a private draft until its own OK and writes the catalogue
atomically. Cancel discards that draft. A separate editor confirmation saves the
library independently of the surrounding settings dialog. It creates no numbered
configuration backups and performs no geometry calculations.

A Part's selected default and each assigned Bend/Line Bend own a complete native
snapshot: tool identity/name, group, thickness, V, Ri, K, manufacturer, punch,
angle interval and note. Reopening requires no catalogue file. Editing the
catalogue never silently changes existing Parts. Selecting an updated catalogue
row is an explicit operation. Manual mode removes the assignment while retaining
the current numeric radius and K.

## Geometry and interaction

New independent Bends and Line Bends can adopt a matching Part default. Their
Properties picker filters by thickness and angle. Selecting a row sets Ri and K;
the established cyan preview updates without calculating a solid. OK uses the
ordinary validated, undoable modeling operation. Unchanged OK and changes only
to tool metadata reuse existing geometry.

Sheet from Body retains the exact source radius and angle. Its generated Bends
adopt a compatible default only when the recorded radius also matches. An
individual bound Bend can change its matching tool and K without changing the
source geometry. Source regeneration retains the child's assigned tool and K.
An incompatible assignment is reported rather than being applied to different
geometry. Existing reference-loss, rollback and failed-confirmation rules apply.

Drawing annotation sources expose the assigned tool as native text alongside
the bend angle and Ri, including V and an optional punch identifier. The existing
Show/Erase annotation workflow controls insertion into a Drawing. These labels
use native sheet regions and stable feature identities, not display tessellation.

This feature does not calculate press tonnage, machine collisions, springback,
minimum flange length or a CNC program. The row's accepted angle interval is
authored by the shop; no interpolation of unmeasured tool data is performed.

## Starter preset provenance and limits

The published [Wilson Tool air-bending chart, B332F, March 2019](https://wilsontool.com/en-us/resources/air-bending-force-chart)
supplies thickness-dependent V-opening guidelines and a list of metric openings.
The generator takes the first two listed openings at or above the applicable
guideline. These are starting estimates, **not an exhaustive compatibility
matrix or rated tool products**. No force, capacity, flange length or catalog
radius is copied into the native tool definition. The source chart distinguishes
soft and heat-treated aluminum and describes an 88-degree included-angle case;
its guideline does not calibrate our initial 90-degree model bend.

The user-requested workshop defaults are K = 0.44 for structural steel, 0.25
for stainless steel and 0.6 for aluminum; Ri equals the sheet thickness. They
are explicitly not attributed to the manufacturer. The material group alone
does not identify alloy, temper, grain direction or strength. The catalog
contains no automatically preferred starter. Users select, name and calibrate
the actual die/punch combination; all numeric fields remain editable. Starter
notes are translated into the current language when inserted and subsequently
become ordinary user-editable record content. Selected notes are visible in
the Bend tool picker as well as in the library editor.

The [TRUMPF tool overview, page 6](https://www.trumpf.com/filestorage/TRUMPF_Master/Products/Services/01_brochures/TRUMPF-bending-tools-brochure-EN.pdf)
was also reviewed: its recommended force charts distinguish 450 N/mm2 steel
and 700 N/mm2 stainless steel and do not provide calibrated K values. We do
not extrapolate those charts into a claimed universal aluminum compatibility
matrix or present their die-shoulder radius as the resulting inner bend radius.

Reproduce the tracked data with `python tools/generate-bending-starter-presets.py`.
The generator reads committed group labels, never the developer's personal
`bending-tools.json`. `starter-presets.json` is also embedded as an application
resource, making insertion available with a custom catalogue directory. Only
explicit editor OK writes that directory. Native Part snapshots and the
physical-material catalog are unchanged; no document schema changes are made.

## Supplied workshop shortening table (2026-12-01)

The user supplied a photograph containing 33 entries for 90-degree bends and
clarified that `R1` is the punch radius, the second number is the die opening,
and the workshop convention models the inner radius equal to sheet thickness.
The original photograph and row-by-row transcription are preserved in
`config/lib/01-ZIMA-CAD/01-SHEETMETAL/02-BENDING/workshop-source-20261201.{jpg,json}`.
Row 10 (1.5 mm, 1.4301, R1/V8) has an unclear final digit and is excluded from
usable presets. No guessed value is substituted.

`workshop-presets.json` contains the other 32 entries in the existing native
catalogue format. Separate grade-specific Workshop groups keep this source
distinct from generic starter estimates. Tool notes retain the source row,
signed shortening, tool, angle, CAD radius convention and provenance.
No record is automatically preferred; existing catalogue choices are preserved.
The local catalogue includes these entries alongside the existing starter rows.

With outside leg dimensions A and B measured to their virtual sharp intersection,
the adopted signed-shortening convention is `L = A + B + delta`. For 90 degrees:

```
BA = 2 * (Ri + t) + delta
K  = (BA / (pi / 2) - Ri) / t
Ri = t
```

This derives an effective K reproducing the supplied shortening, not a measured
neutral-axis material property. The punch radius remains distinct from modeled
Ri. A different modeled radius requires a newly derived K to retain the same
shortening. Existing fixed-K catalogue records do not implement automatic
radius-independent bend deduction. Records accept only 90 degrees; no angular
or thickness interpolation is introduced. Physical production accuracy has not
been independently verified. See the [SOLIDWORKS explanation of outside-dimension
bend deduction](https://blogs.solidworks.com/products/solidworks/understanding-bend-allowance-options-in-solidworks/).

Reproduce the presets and five-language File Manager reference pages with
`python tools/generate-bending-workshop-presets.py`; use `--check` to verify
generated content. Explicit `--install PATH --language cs` appends missing records
to a catalogue atomically, retaining existing records and preferences. It does
not edit any Part or change the native format. Repeated installation is a no-op.
The reference page is available in File Manager under Sheet metal / Bending tables.
