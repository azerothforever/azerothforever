"""Piecewise-linear local ground evidence for the fixed D4b eye-to-eye segment."""
import hashlib
import math

from run_map_batch import BASE
from verify_entity_surface_evidence import MODERN_HASHES, classify, samples
from verify_map import read_map
from verify_modern_terrain import parse
from verify_start_candidates import float32

MARGIN = .05
GRID = 533.33333


def local(x, y, tx, ty):
    return (32 - x / GRID - ty) * 128, (32 - y / GRID - tx) * 128


def square_height(heights, r, c):
    a, b, d, e, center = heights
    if r + c < 1:
        return a * (1 - r - c) + (b if r > c else d) * abs(r - c) + center * 2 * min(r, c)
    return e * (r + c - 1) + (b if r > c else d) * abs(r - c) + center * 2 * (1 - max(r, c))


def load_grid(identity, paths):
    key = identity[:3]
    modern = key in MODERN_HASHES
    path = BASE / ("modern-%d-%d-%d.mterrain" % key) if modern else paths[key]
    if path.resolve() != path or not 0 < path.stat().st_size <= (8 if modern else 1) * 1024**2:
        raise ValueError("unsafe terrain artifact")
    data = path.read_bytes()
    if modern:
        if hashlib.sha256(data).hexdigest() != MODERN_HASHES[key]:
            raise ValueError("modern terrain hash differs")
        cells, _, _ = parse(data, identity)

        def square(r, c):
            area, mode, bits, h = cells[(r // 8) * 16 + c // 8]
            y, x = r % 8, c % 8
            i = y * 17 + x
            bit = y * 8 + x if mode else y // 2 * 4 + x // 2
            return (h[i], h[i+17], h[i+1], h[i+18], h[i+9]), area, bool(bits & (1 << bit))
    else:
        original, _, _, areas, v9, v8, _, holes = read_map(path)
        if original != data:
            raise ValueError("legacy terrain changed")

        def square(r, c):
            i = r * 129 + c
            cell = r // 8 * 16 + c // 8
            bit = r % 8 // 2 * 4 + c % 8 // 2
            return (v9[i], v9[i+129], v9[i+1], v9[i+130], v8[r*128+c]), areas[cell], bool(holes[cell] & (1 << bit))
    return square, path, hashlib.sha256(data).hexdigest()


def ground(square, r, c):
    if not 0 <= r < 128 or not 0 <= c < 128:
        raise ValueError("point outside tile")
    i, j = int(r), int(c)
    heights, area, hole = square(i, j)
    return dict(height=square_height(heights, r-i, c-j), area=area, hole=hole)


def ray(square, start, end):
    """Inputs are local row/column and eye height; no dynamic geometry."""
    if not all(map(math.isfinite, (*start, *end))) or any(not 0 <= x < 128 for x in (*start[:2], *end[:2])):
        raise ValueError("invalid local ray")
    delta = tuple(b-a for a, b in zip(start, end))

    def at(t):
        return tuple(a + t*d for a, d in zip(start, delta))

    # A line on a cell edge may see two hole/height states; do not choose one.
    if any(abs(d) < 1e-10 and abs(a-round(a)) < 1e-8 for a, d in zip(start[:2], delta[:2])):
        return "terrain_uncertain"
    cuts = {0., 1.}
    for a, d in zip(start[:2], delta[:2]):
        if d:
            cuts.update(t for k in range(1, 128) if 0 < (t := (k-a)/d) < 1)
    minimum, maximum = math.inf, -math.inf
    previous = None
    cuts = sorted(cuts)
    for lo, hi in zip(cuts, cuts[1:]):
        if hi-lo < 1e-10:
            continue
        r, c, _ = at((lo+hi)/2)
        i, j = int(r), int(c)
        heights, _, hole = square(i, j)
        if hole:
            return "terrain_uncertain"
        parts = [lo, hi]
        for offset, slope in ((start[0]-i-start[1]+j, delta[0]-delta[1]),
                              (start[0]-i+start[1]-j-1, delta[0]+delta[1])):
            if slope and lo < (t := -offset/slope) < hi:
                parts.append(t)
        for t in sorted(parts):
            r, c, z = at(t)
            gap = z - square_height(heights, r-i, c-j)
            if not math.isfinite(gap):
                raise ValueError("nonfinite terrain gap")
            if t == lo and previous is not None and abs(gap-previous) > 1e-4:
                return "terrain_uncertain"
            minimum, maximum = min(minimum, gap), max(maximum, gap)
            previous = gap
    if minimum > MARGIN:
        return "terrain_above"
    if maximum < -MARGIN:
        return "terrain_below"
    if minimum < -MARGIN and maximum > MARGIN:
        return "terrain_crossing"
    return "terrain_uncertain"


def world_ray(square, identity, start, end):
    tx, ty = identity[1:3]
    return ray(square, (*local(*start[:2], tx, ty), start[2]+1.5),
               (*local(*end[:2], tx, ty), end[2]+1.5))


def verify_samples(client, identity, square, pairs):
    xy = {p[:2] for pair in pairs for p in pair}
    xy.update(tuple(float32((a+b)/2) for a,b in zip(start[:2], end[:2])) for start,end in pairs)
    points = sorted(xy)
    for i in range(0, len(points), 512):
        chunk = set(points[i:i+512])
        source, native = samples(client, identity, chunk)
        for p in chunk:
            independent = ground(square, *local(*p, *identity[1:3]))
            if classify(source[p]["height"], source[p], native[p], independent, identity[:3] in MODERN_HASHES) == "surface_evidence_mismatch":
                raise ValueError("ray sample terrain evidence mismatch")
    return len(points)
