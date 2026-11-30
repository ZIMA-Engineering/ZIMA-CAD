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
location is `config/lib/01-SHEETMETAL/02-BENDING/bending-tools.json`. The normal
project/global configuration resolution applies to its configured path.

Groups are separate from the physical material database. Factory groups cover
structural steel, stainless steel, aluminium, copper and brass; users may add
their own. Factory thickness lists are conveniences, not manufacturing limits.
No calibrated tools are supplied as fabricated factory data. A new tool needs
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
