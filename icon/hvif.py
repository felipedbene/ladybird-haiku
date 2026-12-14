#!/usr/bin/env python3
"""
Minimal HVIF (Haiku Vector Icon Format) writer + reader.

Byte layout follows Haiku's own implementation exactly:
  src/libs/icon/flat_icon/FlatIconFormat.cpp      write_coord / write_float_24
  src/apps/icon-o-matic/import_export/flat_icon/FlatIconExporter.cpp
  src/libs/icon/flat_icon/FlatIconImporter.cpp    (authoritative reader)

Only the subset this icon needs is implemented: solid-colour styles, paths as
curves or as straight-line polylines, path-source shapes, and the stroke
transformer. Gradients, affine/contour/perspective transformers, LOD scale and
command-encoded paths are deliberately absent.
"""

STYLE_SOLID_COLOR = 1
STYLE_SOLID_COLOR_NO_ALPHA = 3
STYLE_SOLID_GRAY = 4
STYLE_SOLID_GRAY_NO_ALPHA = 5

SHAPE_TYPE_PATH_SOURCE = 10
TRANSFORMER_TYPE_STROKE = 23

PATH_FLAG_CLOSED = 1 << 1
PATH_FLAG_USES_COMMANDS = 1 << 2
PATH_FLAG_NO_CURVES = 1 << 3

SHAPE_FLAG_HAS_TRANSFORMERS = 1 << 4

MAGIC = b"ncif"  # 'ficn' written as a little-endian uint32


# --- coordinates -------------------------------------------------------------

def write_coord(out: bytearray, coord: float) -> None:
    """Mirror of write_coord(). 1 byte when the value is a whole number in
    -32..95, otherwise 2 bytes at 1/102 resolution."""
    coord = max(-128.0, min(192.0, coord))
    if int(coord * 100.0) == int(coord) * 100 and -32.0 <= coord <= 95.0:
        out.append(int(coord + 32.0))
    else:
        value = int((coord + 128.0) * 102.0) | 32768
        out.append((value >> 8) & 0xFF)
        out.append(value & 0xFF)


def read_coord(buf: bytes, pos: int):
    """Mirror of read_coord()."""
    value = buf[pos]
    pos += 1
    if value & 128:
        low = buf[pos]
        pos += 1
        coord_value = ((value & 127) << 8) | low
        return coord_value / 102.0 - 128.0, pos
    return float(value) - 32.0, pos


# --- model -------------------------------------------------------------------

class Style:
    def __init__(self, rgba):
        self.rgba = rgba  # (r, g, b, a)

    def write(self, out: bytearray) -> None:
        r, g, b, a = self.rgba
        gray = r == g == b
        if gray:
            style_type = STYLE_SOLID_GRAY_NO_ALPHA if a == 255 else STYLE_SOLID_GRAY
        else:
            style_type = STYLE_SOLID_COLOR_NO_ALPHA if a == 255 else STYLE_SOLID_COLOR
        out.append(style_type)
        if style_type == STYLE_SOLID_COLOR:
            out += bytes((r, g, b, a))
        elif style_type == STYLE_SOLID_COLOR_NO_ALPHA:
            out += bytes((r, g, b))
        elif style_type == STYLE_SOLID_GRAY:
            out += bytes((r, a))
        else:
            out.append(r)


class Path:
    """points: either [(x, y), ...] for a polyline (no curves), or
    [((x, y), (inx, iny), (outx, outy)), ...] for curves."""

    def __init__(self, points, closed=True, curves=False):
        self.points = points
        self.closed = closed
        self.curves = curves

    def write(self, out: bytearray) -> None:
        flags = PATH_FLAG_CLOSED if self.closed else 0
        if not self.curves:
            flags |= PATH_FLAG_NO_CURVES
        assert len(self.points) <= 255, "a path holds at most 255 points"
        out.append(flags)
        out.append(len(self.points))
        if self.curves:
            for point, pin, pout in self.points:
                for x, y in (point, pin, pout):
                    write_coord(out, x)
                    write_coord(out, y)
        else:
            for x, y in self.points:
                write_coord(out, x)
                write_coord(out, y)


class Stroke:
    """line_join / line_cap use agg's enums: join 0=miter 1=miter_revert
    2=round 3=bevel; cap 0=butt 1=square 2=round."""

    def __init__(self, width, line_join=2, line_cap=2, miter_limit=4):
        assert -128 <= int(width) <= 127, "stroke width is stored as an int8"
        self.width = int(width)
        self.line_join = line_join
        self.line_cap = line_cap
        self.miter_limit = miter_limit

    def write(self, out: bytearray) -> None:
        out.append(TRANSFORMER_TYPE_STROKE)
        out.append((self.width + 128) & 0xFF)
        out.append((self.line_join | (self.line_cap << 4)) & 0xFF)
        out.append(self.miter_limit & 0xFF)


class Shape:
    def __init__(self, style_index, path_indices, transformers=()):
        self.style_index = style_index
        self.path_indices = list(path_indices)
        self.transformers = list(transformers)

    def write(self, out: bytearray) -> None:
        out.append(SHAPE_TYPE_PATH_SOURCE)
        out.append(self.style_index)
        out.append(len(self.path_indices))
        out += bytes(self.path_indices)
        flags = SHAPE_FLAG_HAS_TRANSFORMERS if self.transformers else 0
        out.append(flags)
        if self.transformers:
            out.append(len(self.transformers))
            for t in self.transformers:
                t.write(out)


def encode(styles, paths, shapes) -> bytes:
    out = bytearray(MAGIC)
    assert len(styles) <= 255 and len(paths) <= 255 and len(shapes) <= 255
    out.append(len(styles))
    for s in styles:
        s.write(out)
    out.append(len(paths))
    for p in paths:
        p.write(out)
    out.append(len(shapes))
    for s in shapes:
        s.write(out)
    return bytes(out)


# --- reader (mirrors FlatIconImporter, used to validate what we wrote) --------

def decode(buf: bytes) -> dict:
    if buf[:4] != MAGIC:
        raise ValueError("bad magic %r" % buf[:4])
    pos = 4
    styles = []
    count = buf[pos]; pos += 1
    for _ in range(count):
        t = buf[pos]; pos += 1
        if t == STYLE_SOLID_COLOR:
            styles.append(tuple(buf[pos:pos + 4])); pos += 4
        elif t == STYLE_SOLID_COLOR_NO_ALPHA:
            r, g, b = buf[pos:pos + 3]; pos += 3
            styles.append((r, g, b, 255))
        elif t == STYLE_SOLID_GRAY:
            g, a = buf[pos:pos + 2]; pos += 2
            styles.append((g, g, g, a))
        elif t == STYLE_SOLID_GRAY_NO_ALPHA:
            g = buf[pos]; pos += 1
            styles.append((g, g, g, 255))
        else:
            raise ValueError("unsupported style type %d" % t)

    paths = []
    count = buf[pos]; pos += 1
    for _ in range(count):
        flags = buf[pos]; pos += 1
        n = buf[pos]; pos += 1
        if flags & PATH_FLAG_USES_COMMANDS:
            raise ValueError("command-encoded paths not supported here")
        pts = []
        for _ in range(n):
            if flags & PATH_FLAG_NO_CURVES:
                x, pos = read_coord(buf, pos)
                y, pos = read_coord(buf, pos)
                pts.append((x, y))
            else:
                triple = []
                for _ in range(3):
                    x, pos = read_coord(buf, pos)
                    y, pos = read_coord(buf, pos)
                    triple.append((x, y))
                pts.append(tuple(triple))
        paths.append({"closed": bool(flags & PATH_FLAG_CLOSED),
                      "curves": not (flags & PATH_FLAG_NO_CURVES),
                      "points": pts})

    shapes = []
    count = buf[pos]; pos += 1
    for _ in range(count):
        shape_type = buf[pos]; pos += 1
        if shape_type != SHAPE_TYPE_PATH_SOURCE:
            raise ValueError("unsupported shape type %d" % shape_type)
        style_index = buf[pos]; pos += 1
        n = buf[pos]; pos += 1
        path_indices = list(buf[pos:pos + n]); pos += n
        flags = buf[pos]; pos += 1
        transformers = []
        if flags & SHAPE_FLAG_HAS_TRANSFORMERS:
            tn = buf[pos]; pos += 1
            for _ in range(tn):
                t = buf[pos]; pos += 1
                if t != TRANSFORMER_TYPE_STROKE:
                    raise ValueError("unsupported transformer %d" % t)
                width = buf[pos] - 128; pos += 1
                opts = buf[pos]; pos += 1
                miter = buf[pos]; pos += 1
                transformers.append({"type": "stroke", "width": width,
                                     "line_join": opts & 0x0F,
                                     "line_cap": (opts >> 4) & 0x0F,
                                     "miter_limit": miter})
        shapes.append({"style": style_index, "paths": path_indices,
                       "transformers": transformers})

    if pos != len(buf):
        raise ValueError("trailing bytes: parsed %d of %d" % (pos, len(buf)))
    return {"styles": styles, "paths": paths, "shapes": shapes}


def to_rdef(data: bytes, per_line: int = 32) -> str:
    """Format as Icon-O-Matic's "Export > HVIF RDef" does."""
    lines = []
    for i in range(0, len(data), per_line):
        chunk = data[i:i + per_line]
        lines.append('\t$"%s"' % "".join("%02X" % b for b in chunk))
    return "resource vector_icon array {\n" + "\n".join(lines) + "\n};\n"
