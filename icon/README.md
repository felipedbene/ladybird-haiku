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
`resource vector_icon array { ... }` block), and the two preview PNGs. Do not
hand-edit the hex in the patch.

## Where the art comes from

Upstream's own logo, `Meta/CMake/freedesktop/org.ladybird.Ladybird.svg`
(vendored here as `ladybird-logo.svg`): a 1024×1024 badge, a rounded square with
the purple Ladybird mark stroked over it. Mapped to Haiku's 64×64 icon space by
dividing by 16, with three deliberate reductions:

| Upstream | Here | Why |
|---|---|---|
| ten near-transparent stacked rounded rects faking a shadow | dropped | at 64 units each contributes well under one pixel of alpha |
| two linear gradients (`#f5f2fb`→`#e9e5f2`, `#e2ddee`→`#d7d1e5`) | their mean as solid fills | a 56-unit-tall gradient is invisible at icon sizes and costs gradient records |
| mark stroked at `34.85/1024` | stroke width `2` | HVIF stores a stroke width as an `int8`; `34.85/16 = 2.18` |

The mark keeps all 90 of its points and stays a stroked path, with the round
join and cap the SVG asks for. Worst-case coordinate error from HVIF's 1/102
quantisation is 0.01 icon units.

Note for anyone following the older instructions that used to sit in the rdef:
upstream's logo no longer colours its inner path through a `class="cls-1"`
`<style>` rule, so the `sed` rewrite those instructions described has nothing to
act on. The mark is a plain `stroke="#6a39db"` path now.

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
asserting on every style, path and transformer, and that no bytes trail. The
previews are rasterised from the *decoded* model, not from the source SVG, so
they show what the bytes actually describe.

## Verification status

Verified here: the icon encodes to 573 bytes, re-reads cleanly through the
mirror of Haiku's importer, and renders as shown in `preview-64.png`.

Not verified here, and needing a DeBeOS arm64 box: that `rc` compiles the rdef,
that `listres` on the built binary reports `BEOS:ICON` of type `VICN`, and that
Deskbar and Tracker draw it at every icon size. `package/build-package.sh`
checks the `listres` condition on every build.
