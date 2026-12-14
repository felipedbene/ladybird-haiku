#!/usr/bin/env python3
"""
Build the Ladybird application icon as HVIF, from upstream's own logo geometry.

Source: Meta/CMake/freedesktop/org.ladybird.Ladybird.svg in the Ladybird tree.
That file is a 1024x1024 app badge: a rounded square (two gradient fills over a
stack of ten near-transparent rounded rects that fake a shadow) with the purple
Ladybird mark stroked over it as a 90-point polyline.

Mapped to Haiku's 64x64 icon space (divide by 16):
  - the ten shadow rects are dropped; at 64px they are below one pixel of alpha
    and HVIF has no business carrying them
  - the two gradients collapse to their mean colour, so the badge is two solid
    rounded rects (rim + face) instead of four stacked gradient paths
  - the mark keeps all 90 points and is stroked, as upstream strokes it
"""
import re
import subprocess
import sys

from hvif import Style, Path, Shape, Stroke, encode, decode, to_rdef

SCALE = 1024.0 / 64.0          # 16: logo space -> icon space
KAPPA = 0.5522847498307933     # circle-to-bezier constant


def rounded_rect(x0, y0, x1, y1, r):
    """Rounded rectangle as HVIF curve points: (point, point_in, point_out)."""
    k = r * KAPPA
    def P(pt, pin=None, pout=None):
        return (pt, pin or pt, pout or pt)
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


def load_mark(svg_path):
    svg = open(svg_path).read()
    m = re.findall(r'<path fill="none" stroke="#6a39db"[^>]*d="([^"]+)"', svg)
    if len(m) != 1:
        sys.exit("expected exactly one stroked mark path, found %d" % len(m))
    pts = [(float(a), float(b))
           for a, b in re.findall(r'[ML]\s*([-\d.]+)[ ,]([-\d.]+)', m[0])]
    return [(x / SCALE, y / SCALE) for x, y in pts]


def main():
    mark = load_mark("ladybird-logo.svg")

    # Badge: logo rim path spans 100..924, face path 110..914, corner radii
    # ~237 and ~226 in logo space.
    rim = rounded_rect(100 / SCALE, 100 / SCALE, 924 / SCALE, 924 / SCALE, 237 / SCALE)
    face = rounded_rect(110 / SCALE, 110 / SCALE, 914 / SCALE, 914 / SCALE, 226 / SCALE)

    styles = [
        Style((0xCF, 0xC9, 0xDF, 255)),  # rim, logo's #cfc9df
        Style((0xEF, 0xEB, 0xF6, 255)),  # face, mean of #f5f2fb..#e9e5f2
        Style((0x6A, 0x39, 0xDB, 255)),  # mark, logo's #6a39db
    ]
    paths = [
        Path(rim, closed=True, curves=True),
        Path(face, closed=True, curves=True),
        Path(mark, closed=True, curves=False),
    ]
    # Upstream strokes the mark at 34.85/1024; 34.85/16 = 2.18, and an HVIF
    # stroke width is an int8, so 2. Round join and cap match the SVG's
    # stroke-linejoin="round".
    shapes = [
        Shape(0, [0]),
        Shape(1, [1]),
        Shape(2, [2], transformers=[Stroke(width=2, line_join=2, line_cap=2)]),
    ]

    data = encode(styles, paths, shapes)
    open("Ladybird.hvif", "wb").write(data)

    # Validate: re-read with the mirror of Haiku's own importer. This proves
    # every byte parses and nothing trails.
    back = decode(data)
    assert len(back["styles"]) == 3 and len(back["paths"]) == 3 and len(back["shapes"]) == 3
    assert back["styles"][2] == (0x6A, 0x39, 0xDB, 255)
    assert back["shapes"][2]["transformers"][0] == {
        "type": "stroke", "width": 2, "line_join": 2, "line_cap": 2, "miter_limit": 4}
    assert len(back["paths"][2]["points"]) == 90
    assert back["paths"][0]["curves"] and not back["paths"][2]["curves"]

    # Round-trip coordinate error, which the 1/102 quantisation bounds.
    worst = 0.0
    for got, want in zip(back["paths"][2]["points"], mark):
        worst = max(worst, abs(got[0] - want[0]), abs(got[1] - want[1]))

    open("Ladybird.rdef.fragment", "w").write(to_rdef(data))
    render_preview(back)

    print("HVIF %d bytes, decoded clean" % len(data))
    print("worst coordinate error: %.4f icon units (%.3f px at 64x64)" % (worst, worst))
    print("wrote Ladybird.hvif, Ladybird.rdef.fragment, preview-64.png, preview-16.png")


def render_preview(model):
    """Rebuild an SVG from the DECODED model (not the source art) and rasterise
    it, so the preview shows what the HVIF bytes actually describe."""
    def curve_d(points):
        d = "M %.3f %.3f" % points[0][0]
        for i in range(1, len(points) + 1):
            prev = points[i - 1]
            cur = points[i % len(points)]
            d += " C %.3f %.3f %.3f %.3f %.3f %.3f" % (
                prev[2][0], prev[2][1], cur[1][0], cur[1][1], cur[0][0], cur[0][1])
        return d + " Z"

    def line_d(points):
        return "M " + " L ".join("%.3f %.3f" % p for p in points) + " Z"

    body = []
    for shape in model["shapes"]:
        r, g, b, a = model["styles"][shape["style"]]
        colour = "#%02x%02x%02x" % (r, g, b)
        for pi in shape["paths"]:
            path = model["paths"][pi]
            d = curve_d(path["points"]) if path["curves"] else line_d(path["points"])
            if shape["transformers"]:
                t = shape["transformers"][0]
                body.append('<path d="%s" fill="none" stroke="%s" stroke-width="%d" '
                            'stroke-linejoin="round" stroke-linecap="round"/>'
                            % (d, colour, t["width"]))
            else:
                body.append('<path d="%s" fill="%s"/>' % (d, colour))

    svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" '
           'viewBox="0 0 64 64">\n' + "\n".join(body) + "\n</svg>\n")
    open("preview.svg", "w").write(svg)
    for size in (64, 16):
        subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size),
                        "-o", "preview-%d.png" % size, "preview.svg"], check=True)


if __name__ == "__main__":
    main()
