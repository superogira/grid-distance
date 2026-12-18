"""Host tests for grid.c. Run with python3 -I tests/test_grid.py [libgrid.so].

With no library argument, build grid.c into a temporary host shared library.
"""

import argparse
import ctypes
import itertools
import math
import os
from pathlib import Path
import random
import shlex
import subprocess
import tempfile


ALPHABETS = (b"ABCDEFGHIJKLMNOPQR", b"0123456789", b"ABCDEFGHIJKLMNOPQRSTUVWX")
UNITS_PER_DEGREE = 48
LAT_SPAN = 180 * UNITS_PER_DEGREE
LON_SPAN = 360 * UNITS_PER_DEGREE
EARTH_RADIUS_M = 6_371_000


class GridPoint(ctypes.Structure):
    _fields_ = [("lat", ctypes.c_int32), ("lon", ctypes.c_int32)]


class GridResult(ctypes.Structure):
    _fields_ = [("metres", ctypes.c_uint32), ("bearing", ctypes.c_int32)]


def load_library(path):
    lib = ctypes.CDLL(str(path.resolve()))
    point_ptr = ctypes.POINTER(GridPoint)
    lib.grid_decode.argtypes = [ctypes.c_char_p, point_ptr]
    lib.grid_decode.restype = ctypes.c_bool
    lib.grid_measure.argtypes = [point_ptr, point_ptr, ctypes.POINTER(GridResult)]
    lib.grid_measure.restype = None
    return lib


def center(span, subdivisions, index):
    # The mixed-radix digits select a cell in a uniform partition of the axis.
    return (2 * index + 1) * (span // (2 * subdivisions)) - span // 2


def check_decode(decode):
    point = GridPoint()
    out = ctypes.byref(point)
    for locator, expected in (
        (b"AA", (-4080, -8160)),  # 85 S, 170 W
        (b"rR", (4080, 8160)),    # 85 N, 170 E
        (b"Jj00", (24, 48)),      # 0.5 N, 1 E
        (b"aA00Aa", (-4319, -8638)),
        (b"Rr99xX", (4319, 8638)),
        (b"jJ00Xx", (47, 94)),
    ):
        assert decode(locator, out), f"rejected {locator!r}"
        assert (point.lat, point.lon) == expected, (locator, point.lat, point.lon, expected)

    for locator in (None, b"", b"A", b"AA0", b"AA00A", b"AA00AAA", b"AA00AA00",
                    b"AA00AA\n", b" AA", b"AA ", b"A A0", b"AA-1", b"AA 1"):
        assert not decode(locator, out), f"accepted {locator!r}"
    assert not decode(b"AA", None)

    # Exercise every non-NUL byte in every position (including lowercase and
    # non-ASCII), while all other positions contain a valid symbol.
    for sample in (b"AA", b"AA00", b"AA00AA"):
        for col in range(len(sample)):
            alphabet = ALPHABETS[col // 2]
            for byte in range(1, 256):
                locator = sample[:col] + bytes((byte,)) + sample[col + 1:]
                canonical = locator.upper()
                valid = canonical[col] in alphabet
                assert decode(locator, out) == valid, f"unexpected validity: {locator!r}"
                if valid:
                    actual = point.lat, point.lon
                    assert decode(canonical, out)
                    assert (point.lat, point.lon) == actual, f"case changed {locator!r}"

    # Exhaustive canonical decoding at all three precisions: 324 + 32,400 +
    # 18,662,400. Indexing the independent axis partitions avoids reusing the
    # C parser's width/offset formulas for each individual character.
    for precision in (1, 2, 3):
        axis_codes = [bytes(code) for code in itertools.product(*ALPHABETS[:precision])]
        size = len(axis_codes)
        lats = [center(LAT_SPAN, size, idx) for idx in range(size)]
        lons = [center(LON_SPAN, size, idx) for idx in range(size)]
        columns = list(zip(axis_codes, lons))
        locator = bytearray(2 * precision)
        for code, lat in zip(axis_codes, lats):
            locator[1::2] = code
            for lon_code, lon in columns:
                locator[::2] = lon_code
                if not decode(bytes(locator), out) or point.lat != lat or point.lon != lon:
                    raise AssertionError(f"{bytes(locator)!r}: expected {(lat, lon)}, "
                                         f"got {(point.lat, point.lon)} or rejection")
        print(f"Decoded all {size * size:,} canonical {2 * precision}-character locators",
              flush=True)


def round_half_up(value):
    return math.floor(value + 0.5)


def spherical_reference(start, end):
    lat1, lon1 = start
    lat2, lon2 = end
    delta = (lon2 - lon1 + LON_SPAN // 2) % LON_SPAN - LON_SPAN // 2
    if lat1 == lat2 and delta == 0:
        return 0.0, None
    if lat1 == -lat2 and abs(delta) == LON_SPAN // 2:
        return math.pi * EARTH_RADIUS_M, None

    phi1, phi2, lam = (math.radians(x / UNITS_PER_DEGREE) for x in (lat1, lat2, delta))
    # Work in a frame where the start longitude is zero. The norms of the
    # difference and sum of the unit vectors give sin and cos of the half
    # angle, respectively, up to a factor of two. This avoids acos(dot)'s
    # precision loss near both coincidence and antipodes.
    u = (math.cos(phi1), 0.0, math.sin(phi1))
    cos_phi2 = math.cos(phi2)
    v = (cos_phi2 * math.cos(lam), cos_phi2 * math.sin(lam), math.sin(phi2))
    summed = math.hypot(u[0] + v[0], v[1], u[2] + v[2])
    distance = 2 * EARTH_RADIUS_M * math.atan2(math.dist(u, v), summed)
    north = u[0] * v[2] - u[2] * v[0]
    bearing = math.degrees(math.atan2(v[1], north)) % 360
    return distance, bearing


def unit_cell_pairs():
    rng = random.Random(0x4D414944)
    sizes = (18, 180, 4320)

    def point(size, row, col):
        return center(LAT_SPAN, size, row), center(LON_SPAN, size, col)

    def random_point():
        size = rng.choice(sizes)
        return point(size, rng.randrange(size), rng.randrange(size))

    # Exercise mixed precisions and all parts of the sphere.
    for _ in range(100_000):
        yield random_point(), random_point()

    for size in sizes:
        edge = (0, 1, size // 2 - 1, size // 2, size - 2, size - 1)
        points = [point(size, row, col) for row in edge for col in edge]
        yield from itertools.product(points, repeat=2)

        # Coincidence, exact antipodes, and single-cell perturbations of
        # both, on each of the locator lattices. Longitude wraps at ±180°.
        for _ in range(2000):
            row, col = rng.randrange(size), rng.randrange(size)
            r = max(0, min(size - 1, row + rng.choice((-1, 1))))
            c = (col + rng.choice((-1, 1))) % size
            source = point(size, row, col)
            for target_row, target_col in ((row, col), (r, col), (row, c), (r, c)):
                yield source, point(size, target_row, target_col)
                yield source, point(size, size - 1 - target_row, (target_col + size // 2) % size)

    # Finest centers are within 1/48 degree of each pole but never at a pole.
    # Sweep every longitude at equal, opposite and neighboring latitudes.
    # At the extremal latitudes the smallest steps are only a few metres,
    # both near coincidence and near the antipode.
    lats = (4319, 4317, 4315, 4313, 4299, 4269, 4201, 2159, 1)
    lons = range(-LON_SPAN // 2 + 2, LON_SPAN // 2, 4)
    for sign in (1, -1):
        for lat in lats:
            source = sign * lat, sign * 2
            for dest_lat in (lat, -lat, lat - 2, 2 - lat):
                for lon in lons:
                    yield source, (sign * dest_lat, lon)


def check_measure(measure):
    start, end, out = GridPoint(), GridPoint(), GridResult()
    start_ptr, end_ptr, out_ptr = map(ctypes.byref, (start, end, out))

    def actual(a, b):
        start.lat, start.lon = a
        end.lat, end.lon = b
        measure(start_ptr, end_ptr, out_ptr)
        return out.metres, out.bearing

    # JJ -> JK is 10 degrees due north, with a known spherical arc length.
    assert actual((240, 480), (720, 480)) == (1_111_949, 0)
    assert actual((720, 480), (240, 480)) == (1_111_949, 180)

    max_distance = 0.0
    max_bearing = 0.0
    max_rounded_bearing = 0
    undefined = 0
    for count, (a, b) in enumerate(unit_cell_pairs(), 1):
        ref_metres, ref_bearing = spherical_reference(a, b)
        metres, bearing = actual(a, b)
        distance_error = abs(metres - ref_metres)
        assert distance_error <= 1.0, (a, b, metres, ref_metres, distance_error)
        max_distance = max(max_distance, distance_error)
        if ref_bearing is None:
            assert (metres, bearing) == (round_half_up(ref_metres), -1), (a, b, metres, bearing)
            undefined += 1
        else:
            assert 0 <= bearing < 360, (a, b, bearing)
            error = abs((bearing - ref_bearing + 180) % 360 - 180)
            rounded = round_half_up(ref_bearing) % 360
            rounded_error = abs((bearing - rounded + 180) % 360 - 180)
            # Allow up to 0.01° of fixed-point error beyond integer rounding.
            # Near a half-degree boundary this can choose the adjacent integer;
            # compare circularly across 359° -> 0°.
            assert error <= 0.51 and rounded_error <= 1, (a, b, bearing, rounded, ref_bearing)
            max_rounded_bearing = max(max_rounded_bearing, rounded_error)
            max_bearing = max(max_bearing, error)
    print(f"Checked {count:,} measured pairs ({undefined:,} undefined bearings): "
          f"max distance error {max_distance:.6f} m, max bearing error "
          f"{max_bearing:.6f}° ({max_rounded_bearing}° vs. rounded reference)", flush=True)


def run(path):
    lib = load_library(path)
    check_decode(lib.grid_decode)
    check_measure(lib.grid_measure)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", nargs="?", type=Path, help="existing host shared library")
    args = parser.parse_args()
    if args.library is not None:
        run(args.library)
    else:
        source = Path(__file__).resolve().parents[1] / "src" / "grid.c"
        with tempfile.TemporaryDirectory(prefix="grid-test-") as tmpdir:
            library = Path(tmpdir) / "libgrid.so"
            compiler = shlex.split(os.environ.get("CC", "cc"))
            subprocess.run([*compiler, "-std=c99", "-Wall", "-Wextra", "-Werror", "-O2",
                            "-shared", "-fPIC", "-o", str(library), str(source)], check=True)
            run(library)


if __name__ == "__main__":
    main()
