# World coastline bitmap

From the project root (with the output directory already created):

```sh
python3 -I map/generate.py build/world.bin
```

The generator uses only Python 3's standard library and the adjacent
`coastline.txt`; it does not download anything during a build. The output is
768 raw bytes: six LCD pages of 128 bytes each, top page first and west to east
within each page. Pixel `(x, y)` is bit `y % 8` (bit 0 at the top) of byte
`(y // 8) * 128 + x`; a set bit is a coastline pixel.

## Source and reproduction

Made with [Natural Earth](https://www.naturalearthdata.com/), 1:110m coastline.
Natural Earth data is [public domain](https://www.naturalearthdata.com/about/terms-of-use/).
The upstream GeoJSON is pinned to [v5.1.2, commit `f1890d9f152c896d250a77557a5751a93d494776`](https://github.com/nvkelso/natural-earth-vector/tree/f1890d9f152c896d250a77557a5751a93d494776):

- [Pinned `ne_110m_coastline.geojson`](https://raw.githubusercontent.com/nvkelso/natural-earth-vector/f1890d9f152c896d250a77557a5751a93d494776/geojson/ne_110m_coastline.geojson)
- GeoJSON SHA-256: `851f581ff5ffb844deed8ae1a9ce22e3c4bb3d74fa342cadb5d8e39b41ae7c3c`

To regenerate the vendored `coastline.txt`, download the linked GeoJSON to a
new, empty directory and pass its path from the project root. The script checks
its SHA-256 before parsing it.

```sh
python3 -I map/generate.py --preprocess /path/to/ne_110m_coastline.geojson map/coastline.txt
```

Preprocessing keeps Natural Earth's `Coastline` features only, projecting them
with Plate Carrée: `x = (lon + 180) * 128 / 360`,
`y = (90 - lat) * 48 / 180`. It drops closed outlines less than one pixel
across on both axes and simplifies with a 0.4-pixel Ramer–Douglas–Peucker
tolerance. Vertices are floored to pixels with the east and south extrema
clamped to the last column and row. The text stores one projected polyline
per line as space-separated `x,y` pairs. The generator draws one-pixel
Bresenham segments, keeping the upstream antimeridian splits rather than
joining them across the map.

There are no political borders. Small islands may be omitted, nearby shores
may merge, and high latitudes stretch horizontally in this projection.
