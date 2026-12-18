#!/usr/bin/env python3
"""Generate the 128x48 world coastline in native LCD page order."""

import argparse
from decimal import Decimal
import hashlib
import json
from pathlib import Path

WIDTH, HEIGHT = 128, 48
SOURCE = Path(__file__).resolve().with_name("coastline.txt")
GEOJSON_SHA256 = "851f581ff5ffb844deed8ae1a9ce22e3c4bb3d74fa342cadb5d8e39b41ae7c3c"

MICRO = 1_000_000
PIXEL = 360 * MICRO  # Fixed-point projection units per pixel.
TOLERANCE = 2 * PIXEL // 5  # Simplification distance: 0.4 pixel.


def project(lon, lat):
    """Plate Carrée, in exact integer units for the source's microdegrees."""
    return ((int(lon * MICRO) + 180 * MICRO) * WIDTH,
            (90 * MICRO - int(lat * MICRO)) * (2 * HEIGHT))


def simplify(points):
    """Ramer–Douglas–Peucker with exact squared point-to-segment distances."""
    keep = {0, len(points) - 1}
    spans = [(0, len(points) - 1)]
    while spans:
        first, last = spans.pop()
        ax, ay = points[first]
        bx, by = points[last]
        dx, dy = bx - ax, by - ay
        length2 = dx * dx + dy * dy
        # Compare distances with a common denominator, even for closed rings.
        scale = length2 or 1
        farthest, limit = None, TOLERANCE * TOLERANCE * scale
        for i in range(first + 1, last):
            px, py = points[i]
            ux, uy = px - ax, py - ay
            dot = ux * dx + uy * dy
            if dot <= 0:
                distance = (ux * ux + uy * uy) * scale
            elif dot >= length2:
                distance = ((px - bx) ** 2 + (py - by) ** 2) * scale
            else:
                distance = (ux * dy - uy * dx) ** 2
            if distance > limit:
                farthest, limit = i, distance
        if farthest is not None:
            keep.add(farthest)
            spans.extend(((first, farthest), (farthest, last)))
    return (points[i] for i in sorted(keep))


def preprocess(raw):
    if hashlib.sha256(raw).hexdigest() != GEOJSON_SHA256:
        raise ValueError("unexpected Natural Earth GeoJSON SHA-256")
    lines = []
    for feature in json.loads(raw, parse_float=Decimal)["features"]:
        if feature["properties"]["featurecla"] != "Coastline":
            continue
        points = [project(lon, lat) for lon, lat in feature["geometry"]["coordinates"]]
        if points[0] == points[-1]:
            xs, ys = zip(*points)
            if max(max(xs) - min(xs), max(ys) - min(ys)) < PIXEL:
                continue  # Omit closed outlines smaller than a pixel on both axes.
        pixels = []
        for x, y in simplify(points):
            # Include extrema at the right and bottom edges in the last pixel.
            point = (min(WIDTH - 1, x // PIXEL), min(HEIGHT - 1, y // PIXEL))
            if not pixels or pixels[-1] != point:
                pixels.append(point)
        lines.append(" ".join(f"{x},{y}" for x, y in pixels))
    return ("\n".join(lines) + "\n").encode("ascii")


def draw_line(bitmap, start, end):
    """Draw an inclusive, single-pixel Bresenham segment."""
    (x, y), (x1, y1) = sorted((start, end))
    dx, dy = x1 - x, -abs(y1 - y)
    sy = 1 if y < y1 else -1
    error = dx + dy
    while True:
        bitmap[(y // 8) * WIDTH + x] |= 1 << (y % 8)
        if (x, y) == (x1, y1):
            return
        twice = 2 * error
        if twice >= dy:
            error += dy
            x += 1
        if twice <= dx:
            error += dx
            y += sy


def bitmap_from_source(text):
    bitmap = bytearray(WIDTH * HEIGHT // 8)
    for line in text.splitlines():
        points = [tuple(map(int, point.split(","))) for point in line.split()]
        if len(points) == 1:
            draw_line(bitmap, points[0], points[0])
        for start, end in zip(points, points[1:]):
            draw_line(bitmap, start, end)
    return bitmap


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="output bitmap path (768 raw bytes)")
    parser.add_argument("--preprocess", type=Path, metavar="GEOJSON",
                        help="regenerate compact coastline text instead of the bitmap")
    args = parser.parse_args()
    if args.preprocess is not None:
        try:
            output = preprocess(args.preprocess.read_bytes())
        except ValueError as exc:
            parser.error(str(exc))
    else:
        output = bitmap_from_source(SOURCE.read_text(encoding="ascii"))
    args.output.write_bytes(output)


if __name__ == "__main__":
    main()
