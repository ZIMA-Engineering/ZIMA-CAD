# Factory surface textures

The original four PNG assets are generated CAD color maps: `spruce.png`,
`oak.png`, `beech.png` and `osb.png`. They were generated on 2026-12-06 using the
built-in imagegen tool, visually inspected, and copied without alteration from
the generated-images directory into this factory library. They are illustrative
surface appearances, not physical material definitions or grade certification.

The wood Appearance presets use a default 300 × 300 mm repeat. The native document
embeds the selected decoded image; this folder is needed to choose a factory
swatch, not to reopen an already textured Part.

## Generation prompts

All prompts used `photorealistic-natural` and requested a square 1024 × 1024
seamless CAD albedo map, a flat orthographic top-down view covering every pixel,
neutral even diffuse illumination, no shadows/highlights/perspective, no plank
or panel joints, no borders, text or watermark, and seamless opposing edges in
both directions. The represented patch is 300 × 300 mm. The generated originals
are retained at their returned resolution; no post-generation image edit was
used. Repeat quality must be inspected in the actual tiled CAD presentation.

Individual subject prompts:

- Spruce: natural pale unfinished spruce wood, straight fine grain running
  vertically, subtle annual growth lines and a few very subtle natural grain
  variations, continuous solid wood surface.
- Oak: natural unfinished European oak wood, warm light brown with subtle long
  vertical grain and fine open pores; continuous wood without joints or knots.
- Beech: natural unfinished European beech wood, pale warm peach beige with
  fine subtle straight vertical grain and tiny characteristic brown ray flecks;
  continuous wood without joints or knots.
- OSB: natural unfinished oriented strand board made of overlapping flattened
  wood flakes with detailed little fibers, pale tan and muted honey chips;
  irregular thin flakes typically 10–60 mm long, varied direction with mild
  vertical preference.

## Carbon and tread-plate surfaces

`carbon.png` was generated on 2026-12-09 with the built-in imagegen tool;
its prompt remains in `industrial-prompts.json`. On 2026-12-10 the user requested
two tread patterns in place of the earlier stylized teardrops. The replacement
`teardrop.png` has alternating individual diagonal lens-shaped marks;
`quintet.png` has alternating horizontal and vertical groups of five bars.
Both were generated with the built-in imagegen tool from the user's visual
references and copied unchanged into this directory. The quintet received an
imagegen cleanup pass before selection. Prompts are recorded in
`tread-prompts-20261210.json`.
The returned originals retain their resolution and real alpha channel.
These are illustrative color textures, not actual
geometric relief, normal maps or certified sheet/laminate specifications.

- Carbon uses a 40 × 40 mm repeat and a satin, nonmetallic preset. Its color
  remains editable through the ordinary appearance color picker.
- Both tread patterns use a 60 × 60 mm repeat. Selecting either factory swatch changes
  the target's texture while retaining its current color, roughness and metallic
  setting. Removing the texture retains these properties as well. A saved custom
  palette copy stores the complete chosen appearance, like other custom swatches.

When a factory PNG has alpha, the palette loader composites it over white once.
White is neutral in the existing shared RGB multiplication used by both the View
and CPU renderer. Thus the clear background leaves the base color unchanged and
the marks modulate it. Body transparency is independent. The native file embeds
the resulting ordinary RGB data and mapping; no new native format is required.
Shading painted into the marks is static and does not change direction with the
lights. A near-black base color naturally gives little contrast with this
color-map approach. Mapping remains the existing explicit planar projection.
Choose XY, XZ or YZ to match the surface in the source Part's coordinates.
For example, a plate with thickness along X needs YZ on its large face; XY
collapses one texture direction to a constant and produces stripes.
Existing native files keep their embedded images; replacing a factory swatch
does not silently replace textures already saved in user documents.
