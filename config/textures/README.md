# Factory surface textures

The four PNG assets are original generated CAD color maps: `spruce.png`,
`oak.png`, `beech.png` and `osb.png`. They were generated on 2026-12-06 using the
built-in imagegen tool, visually inspected, and copied without alteration from
the generated-images directory into this factory library. They are illustrative
surface appearances, not physical material definitions or grade certification.

The Appearance palette uses a default 300 × 300 mm repeat. The native document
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
