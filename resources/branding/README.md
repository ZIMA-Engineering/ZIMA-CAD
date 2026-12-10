# ZIMA-CAD branding

This directory is the shared source for the native application and public website.
The upright November 2026 design uses an azure top bar on Z, square terminals on
the large C, and a diagonal lower terminal on the wordmark C parallel to A.

| Asset | Use |
| --- | --- |
| `zc-dark.svg`, `zc-light.svg` | Transparent monogram for dark/light backgrounds |
| `wordmark-dark.svg`, `wordmark-light.svg` | Transparent ZIMA-CAD lettering |
| `lockup-dark.svg`, `lockup-light.svg` | Horizontal ZC + ZIMA-CAD website header |
| `app-icon.svg`, `zc-title.svg` | Square, transparent desktop/title icon canvas |
| `ZC-1.png` | Approved monogram reference supplied by the user |
| `ZIMA-CAD-1.png` | Approved standalone wordmark reference |
| `ZIMA-CAD-01.png` | Approved horizontal lockup reference |
| `ZC_ZIMA-CAD-1.png` | Approved promotional layout with website address |
| `ZIMA-Engineering.svg` | Separate engineering-company artwork |

`tools/generate-branding.py` owns the reusable vector paths and generates all
eight SVG files without relying on an installed font. Run it with `--check` to
verify those outputs. The two A glyphs share one path. Never stretch the emblem
to fill a square: keep its original aspect ratio with transparent padding.

The Windows resource `cpp/app/windows/app-icon.ico` is rendered from
`app-icon.svg` at 16, 24, 32, 48, 64, 128 and 256 pixels. Regenerate it whenever
the emblem changes. It is embedded in the executable and reused by desktop
registration; the existing content-addressed icon refresh updates owned shortcuts.

The native Qt resources embed the monogram variants and vector wordmark. The
wordmark uses the existing palette tinting for the toolbar and empty workspace.
`www/build.py` copies the shared vector artwork into its public output inventory;
do not maintain separate hand-edited website logos. PNG references remain source
artwork and are not shipped as the application's icons or the website header.
