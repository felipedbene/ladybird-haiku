# The Ladybird application icon (HVIF)

`Ladybird.hvif` is the application icon that `UI/Haiku/Ladybird.rdef` carries as
`resource vector_icon`. The rdef lives inside `../ladybird-haiku-ui.patch`, so the
hex in that patch is the authoritative copy; this directory is what produces it.

## Regenerating

```
cd icon && python3 build_icon.py
python3 ../icon/patch_rdef.py ../ladybird-haiku-ui.patch Ladybird.rdef.fragment
```

`build_icon.py` writes `Ladybird.hvif`, `Ladybird.rdef.fragment` (the
`resource vector_icon array { ... }` block), `ladybird-beos.svg` (the source
geometry as an SVG, for review), and the previews `preview-64.png`,
`preview-32.png` and `preview-16.png`. `patch_rdef.py` replaces the icon block at
the end of the rdef, whether it is a previously generated icon or the original
placeholder comment, and fixes the hunk's line count. Do not hand-edit the hex in
the patch.

## The design

Issue #40: a BeOS-era beige plastic tile with yellow accent studs, a grey
wireframe-globe disc, and a red ladybug over it. The art direction is the raster
mockup on branch `icon/beos-90s-proposal` (`icon/proposals/ladybird-beos-90s.png`);
it is redrawn as vector geometry directly in Haiku's 64×64 icon space in
`build_icon.py`, back to front:

| Layer | Geometry | Colour |
|---|---|---|
| tile | rounded square 2..62, r 12, face inset by 1 | `#8c7a57` rim, `#d6c59c` face |
| raised plate | rounded square 8..56, r 9, face inset by 1 | `#a9966d` rim, `#e7dab8` face |
| studs | circles r 3.2 / 2.4 at (50,14) and (14,50), with a glint | `#8a6a00`, `#ffc800` |
| globe | circle r 19.5 / 18.3 at the centre; equator, two latitudes, one meridian, stroke 1 | `#3a3e44`, `#8e949b`, `#5a5f66` |
| legs, antennae | six legs and two antennae, stroke 1 | `#141416` |
| bug | black outline ellipse 25.6×29.6 and head; red wing covers 23×26.6; split line stroke 2; six spots; shell highlight; two head marks | `#141416`, `#e0231c`, `#ff8678`, `#f2f2f2` |

Small sizes drive the layout. At 16×16 one icon unit is a quarter pixel, so the
icon has to read from its three large masses alone (beige tile, grey disc, red
bug with a black head and split). Spots, legs, studs and the wireframe are under
about four units and only matter at 32 and 64. The mockup's gradients and
textures become solid fills, which is all `hvif.py` writes.

## The format

`hvif.py` is a small HVIF writer and reader. Its byte layout follows Haiku's own
implementation, and the three files below are the reference to check it against:

- `src/libs/icon/flat_icon/FlatIconFormat.cpp` — `write_coord`, `write_float_24`
- `src/apps/icon-o-matic/import_export/flat_icon/FlatIconExporter.cpp` — section order
- `src/libs/icon/flat_icon/FlatIconImporter.cpp` — the authoritative reader

It implements only what this icon needs: solid-colour styles, curve and
straight-line paths, path-source shapes, and the stroke transformer. Gradients,
the affine/contour/perspective transformers, LOD scale and command-encoded paths
are not implemented and will raise rather than emit something wrong.

`build_icon.py` validates its own output by decoding it with that reader and
asserting, shape by shape, that the style colour, path count and stroke width
match what was built, and that no bytes trail. The previews are rasterised from
the *decoded* model, not from the source geometry, so they show what the bytes
actually describe.

## Verification status

Verified here: 1495 bytes, 13 styles, 37 paths, 18 shapes; re-reads cleanly
through the mirror of Haiku's importer; worst coordinate error 0.008 icon units.

Checked on every package build by `package/build-package.sh`: `listres` reports
`BEOS:ICON` on the binary, and after `mimeset` the icon and signature are also
present as attributes (which is what Tracker and the Deskbar menu read). How it
looks in Deskbar and Tracker at each size needs a DeBeOS box.
