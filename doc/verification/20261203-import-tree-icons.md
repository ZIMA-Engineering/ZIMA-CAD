# Import Tree icons

Imported containers select their STEP, IGES, STL or DXF badge from the source
extension, case-insensitively. Unknown formats retain the generic import icon.
Owned geometry uses a neutral wire-geometry icon. Selection identities, ownership
and Tree hierarchy are unchanged. Standard format abbreviations on the badges
are not localized; this change adds no user-visible prose or translation keys.

The Windows full UI contract suite passed, including nonempty renders at 16,
24 and 32 pixels. The focused `zima_cpp_sketch_reference_icons_contract` passed
the light/dark/light transition with all five new icons, neutral-stroke contrast
and azure format badges. All ten 48-pixel captures were visually inspected in
`build/verification/import-icons`; labels and geometry are legible in both themes.

`IMPORTED_BODY` passed actual imported-container and owned-geometry Tree icon
distinction (`tab-50bcfcb2`). The full Windows `CONSOLE` GUI suite also passed on
2026-12-04 (`tab-48906934`, `build/dxf-tree-icons-gui-checks.log`). After the real
DXF command imports four rectangle edges without material calculation, the test
locates the owned Sketch by persistent identity and compares its parent's badge
with `import-dxf` and its own distinct icon with `geometry`. It repeats those
assertions after a subsequent actual File > Import transaction refreshes the
Tree. The menu import adds a Sketch through the shared transaction, and native
DXF export remains successful. This supplements the generic theme renders above;
it is not a new theme matrix. Linux and packaged-release verification remain
pending.
