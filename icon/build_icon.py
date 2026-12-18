#!/usr/bin/env python3
"""
Build the Ladybird application icon as HVIF: a BeOS-era plastic tile with a red
ladybug over a grey wireframe-globe disc (issue #40).

The art direction is the raster mockup on branch icon/beos-90s-proposal
(icon/proposals/ladybird-beos-90s.png). It is redrawn here as vector geometry in
Haiku's 64x64 icon space, using only what hvif.py implements: solid-colour
styles, curve and straight-line paths, path-source shapes, and the stroke
transformer. The mockup's gradients and textures become solid fills.

Small sizes drive the design. At 16x16 one icon unit is a quarter pixel, so the
icon must read from its three big masses alone -- beige tile, grey disc, red bug
with a black head and split -- and every detail smaller than ~4 units (spots,
legs, studs, wireframe) is a bonus at 32 and 64, never something the 16 px icon
depends on. The bug is deliberately large (24 x 28 units) for that reason.

Besides the HVIF, this writes ladybird-beos.svg, an SVG of the same source
geometry for review in any viewer, and the two preview PNGs, which are
rasterised from the DECODED HVIF rather than from the source geometry.
"""
import subprocess

from hvif import Style, Path, Shape, Stroke, encode, decode, to_rdef

KAPPA = 0.5522847498307933     # circle-to-bezier constant


def P(pt, pin=None, pout=None):
    return (pt, pin or pt, pout or pt)


def rounded_rect(x0, y0, x1, y1, r):
    """Rounded rectangle as HVIF curve points: (point, point_in, point_out)."""
    k = r * KAPPA
    return [
        P((x0 + r, y0), (x0 + r - k, y0), None),
        P((x1 - r, y0), None, (x1 - r + k, y0)),
        P((x1, y0 + r), (x1, y0 + r - k), None),
        P((x1, y1 - r), None, (x1, y1 - r + k)),
        P((x1 - r, y1), (x1 - r + k, y1), None),
        P((x0 + r, y1), None, (x0 + r - k, y1)),
        P((x0, y1 - r), (x0, y1 - r + k), None),
        P((x0, y0 + r), None, (x0, y0 + r - k)),
    ]


def ellipse(cx, cy, rx, ry):
    """Ellipse as four curve points, clockwise from the top."""
    kx, ky = rx * KAPPA, ry * KAPPA
    return [
        ((cx, cy - ry), (cx - kx, cy - ry), (cx + kx, cy - ry)),
        ((cx + rx, cy), (cx + rx, cy - ky), (cx + rx, cy + ky)),
        ((cx, cy + ry), (cx + kx, cy + ry), (cx - kx, cy + ry)),
        ((cx - rx, cy), (cx - rx, cy + ky), (cx - rx, cy - ky)),
    ]


def circle(cx, cy, r):
    return ellipse(cx, cy, r, r)


# --- palette (solid fills only) ----------------------------------------------
TILE_RIM = (0x8C, 0x7A, 0x57, 255)     # outer tile edge
TILE = (0xD6, 0xC5, 0x9C, 255)         # outer tile face, beige plastic
PLATE_RIM = (0xA9, 0x96, 0x6D, 255)    # raised inner plate edge
PLATE = (0xE7, 0xDA, 0xB8, 255)        # raised inner plate face
STUD_RIM = (0x8A, 0x6A, 0x00, 255)
STUD = (0xFF, 0xC8, 0x00, 255)         # yellow accent studs
GLOBE_RIM = (0x3A, 0x3E, 0x44, 255)
GLOBE = (0x8E, 0x94, 0x9B, 255)        # grey globe disc
WIRE = (0x5A, 0x5F, 0x66, 255)         # globe wireframe
BLACK = (0x14, 0x14, 0x16, 255)        # bug outline, head, legs, spots
RED = (0xE0, 0x23, 0x1C, 255)          # wing covers
SHINE = (0xFF, 0x86, 0x78, 255)        # highlight on the shell
WHITE = (0xF2, 0xF2, 0xF2, 255)        # head marks, stud glints


def build():
    """Return (styles, paths, shapes) and the parallel SVG description.

    Drawn back to front. Each entry: (colour, [(points, closed, curves)], stroke_width or None).
    """
    layers = []

    def fill(colour, *paths_):
        layers.append((colour, [(p, True, True) for p in paths_], None))

    def lines(colour, width, *segments):
        layers.append((colour, [(seg, False, False) for seg in segments], width))

    # Plastic tile: outer rounded square, then a raised inner plate.
    fill(TILE_RIM, rounded_rect(2, 2, 62, 62, 12))
    fill(TILE, rounded_rect(3, 3, 61, 61, 11))
    fill(PLATE_RIM, rounded_rect(8, 8, 56, 56, 9))
    fill(PLATE, rounded_rect(9, 9, 55, 55, 8))

    # Yellow accent studs, top-right and bottom-left, as in the mockup.
    fill(STUD_RIM, circle(50, 14, 3.2), circle(14, 50, 3.2))
    fill(STUD, circle(50, 14, 2.4), circle(14, 50, 2.4))
    fill(WHITE, circle(49.2, 13.2, 0.8), circle(13.2, 49.2, 0.8))

    # Globe disc with a wireframe: equator, two latitudes, one meridian ellipse.
    fill(GLOBE_RIM, circle(32, 32, 19.5))
    fill(GLOBE, circle(32, 32, 18.3))
    lines(WIRE, 1,
          [(13.9, 32), (50.1, 32)],
          [(16.6, 23), (47.4, 23)],
          [(16.6, 41), (47.4, 41)])
    layers.append((WIRE, [(ellipse(32, 32, 9.5, 18.3), True, True)], 1))

    # Legs and antennae, drawn before the body so the body covers their roots.
    lines(BLACK, 1,
          [(23, 29), (15, 24)], [(21, 36), (13.5, 36)], [(23, 43), (16, 48.5)],
          [(41, 29), (49, 24)], [(43, 36), (50.5, 36)], [(41, 43), (48, 48.5)],
          [(30, 18), (26, 12.5)], [(34, 18), (38, 12.5)])

    # Bug: black outline + head, red wing covers, black split, spots.
    fill(BLACK, ellipse(32, 35.5, 12.8, 14.8), ellipse(32, 20.8, 6.6, 4.8))
    fill(RED, ellipse(32, 35.8, 11.5, 13.3))
    fill(SHINE, ellipse(26.6, 28.4, 2.8, 1.9))
    lines(BLACK, 2, [(32, 22.6), (32, 49.4)])
    fill(BLACK,
         circle(26.4, 32.2, 2.5), circle(37.6, 32.2, 2.5),
         circle(25.4, 41.0, 2.3), circle(38.6, 41.0, 2.3),
         circle(29.2, 46.4, 1.6), circle(34.8, 46.4, 1.6))
    fill(WHITE, circle(29.3, 20.2, 1.1), circle(34.7, 20.2, 1.1))

    styles, style_index = [], {}
    paths, shapes = [], []
    for colour, plist, width in layers:
        if colour not in style_index:
            style_index[colour] = len(styles)
            styles.append(Style(colour))
        first = len(paths)
        for pts, closed, curves in plist:
            paths.append(Path(pts, closed=closed, curves=curves))
        idx = list(range(first, len(paths)))
        tr = [Stroke(width=width, line_join=2, line_cap=2)] if width else []
        shapes.append(Shape(style_index[colour], idx, transformers=tr))
    return styles, paths, shapes, layers


def svg_path(points, closed, curves):
    if curves:
        d = "M %.3f %.3f" % points[0][0]
        n = len(points) if closed else len(points) - 1
        for i in range(1, n + 1):
            prev, cur = points[i - 1], points[i % len(points)]
            d += " C %.3f %.3f %.3f %.3f %.3f %.3f" % (
                prev[2][0], prev[2][1], cur[1][0], cur[1][1], cur[0][0], cur[0][1])
        return d + (" Z" if closed else "")
    return "M " + " L ".join("%.3f %.3f" % p for p in points) + (" Z" if closed else "")


def to_svg(entries):
    body = []
    for colour, plist, width in entries:
        hexc = "#%02x%02x%02x" % colour[:3]
        for pts, closed, curves in plist:
            d = svg_path(pts, closed, curves)
            if width:
                body.append('<path d="%s" fill="none" stroke="%s" stroke-width="%d" '
                            'stroke-linejoin="round" stroke-linecap="round"/>' % (d, hexc, width))
            else:
                body.append('<path d="%s" fill="%s"/>' % (d, hexc))
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" '
            'viewBox="0 0 64 64">\n' + "\n".join(body) + "\n</svg>\n")


def main():
    styles, paths, shapes, layers = build()
    data = encode(styles, paths, shapes)
    open("Ladybird.hvif", "wb").write(data)
    open("ladybird-beos.svg", "w").write(to_svg(layers))

    # Validate: re-read with the mirror of Haiku's own importer. This proves
    # every byte parses and nothing trails, and that the decoded model matches
    # what was built, shape by shape.
    back = decode(data)
    assert len(back["styles"]) == len(styles)
    assert len(back["paths"]) == len(paths)
    assert len(back["shapes"]) == len(shapes)
    for got, (colour, plist, width) in zip(back["shapes"], layers):
        assert back["styles"][got["style"]] == colour, (got, colour)
        assert len(got["paths"]) == len(plist)
        if width:
            assert got["transformers"][0]["type"] == "stroke"
            assert got["transformers"][0]["width"] == width
        else:
            assert not got["transformers"]
    worst = 0.0
    for got, want in zip(back["paths"], paths):
        assert got["curves"] == want.curves
        for g, w in zip(got["points"], want.points):
            gp = g[0] if want.curves else g
            wp = w[0] if want.curves else w
            worst = max(worst, abs(gp[0] - wp[0]), abs(gp[1] - wp[1]))

    open("Ladybird.rdef.fragment", "w").write(to_rdef(data))
    render_preview(back)

    print("HVIF %d bytes, %d styles, %d paths, %d shapes, decoded clean"
          % (len(data), len(styles), len(paths), len(shapes)))
    print("worst coordinate error: %.4f icon units" % worst)
    print("wrote Ladybird.hvif, Ladybird.rdef.fragment, ladybird-beos.svg, "
          "preview-64.png, preview-32.png, preview-16.png")


def render_preview(model):
    """Rebuild an SVG from the DECODED model and rasterise it, so the previews
    show what the HVIF bytes actually describe."""
    entries = []
    for shape in model["shapes"]:
        colour = model["styles"][shape["style"]]
        plist = []
        for pi in shape["paths"]:
            p = model["paths"][pi]
            plist.append((p["points"], p["closed"], p["curves"]))
        width = shape["transformers"][0]["width"] if shape["transformers"] else None
        entries.append((colour, plist, width))
    open("preview.svg", "w").write(to_svg(entries))
    for size in (64, 32, 16):
        subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size),
                        "-o", "preview-%d.png" % size, "preview.svg"], check=True)


if __name__ == "__main__":
    main()
