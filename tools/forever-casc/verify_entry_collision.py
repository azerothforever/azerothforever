#!/usr/bin/env python3
"""Read-only evidence for verified entry candidates, not gameplay authorization."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys

from run_map_batch import BASE, NATIVE, ROOT
from verify_start_candidates import float32
from verify_world_entry_candidates import BATCHES, expected
from verify_dry_collision_tile import verify as verify_raw
from verify_vmap_mixed import verify as verify_native

PILOT = BASE / "mmap-tile-0-32-48"
MMAP_HASHES = {
    "000.mmap": (28, "2a2fe194f90166e7e20f4bcb23a6039f65f3cba5f309b9f9d26f8044d0ec6842"),
    "0004832.mmtile": (1065536, "b01b24da807a16a9c502be314109e34fd5229922c0e9b1c61f88c076b2d3b509"),
}

SECOND = BASE / "start-collision-1-32-37-native"
SECOND_RAW = BASE / "start-collision-1-32-37-raw"
SECOND_TILE = (1, 32, 37)

SECOND_MMAP_HASHES = {
    "001.mmap": (28, "de2b803256f8f47a20793cbb5374c1e8fba0c97f0157d40e02a37239e40256ef"),
    "0013732.mmtile": (482044, "eb70754af78e78923e0eb2a27ee505b7261f0407d40024090ba1f21303d54cfa"),
}


def files(directory, max_count):
    if directory.resolve() != directory or directory.is_symlink() or not directory.is_dir():
        raise ValueError("unsafe verification directory")
    result = {}
    total = 0
    for path in directory.iterdir():
        if len(result) >= max_count or path.resolve() != path or path.is_symlink() or not path.is_file():
            raise ValueError("unexpected verification artifact")
        size = path.stat().st_size
        total += size
        if not 0 < size <= 128 * 1024 * 1024 or total > 512 * 1024 * 1024:
            raise ValueError("verification artifact size exceeds bound")
        with path.open("rb") as stream:
            digest = hashlib.file_digest(stream, "sha256").hexdigest()
        result[path.name] = (size, digest)
    return result


def verify_pilot():
    if PILOT.resolve() != PILOT or PILOT.parent.resolve() != BASE.resolve():
        raise ValueError("unsafe pilot root")
    maps = files(PILOT / "maps", 1)
    original = files(BASE / "maps", 32)
    if maps != {"0004832.map": original["0004832.map"]}:
        raise ValueError("pilot MAPS copy does not match verified original")
    vmaps = files(PILOT / "vmaps", 256)
    if (len(vmaps) != 232 or
            vmaps != files(BASE / "mixed-tile-0-32-48-vmaps", 256)):
        raise ValueError("pilot VMAP copy does not match verified original")
    if files(PILOT / "mmaps", 2) != MMAP_HASHES:
        raise ValueError("pilot MMAP hash mismatch")
    config = PILOT / "mmap-probe.conf"
    if config.resolve() != config or config.stat().st_size > 128 or config.read_text().strip() != '[worldserver]\nDataDir = "."':
        raise ValueError("unexpected pilot configuration")


def verify_second(client):
    maps = files(SECOND / "maps", 1)
    original = files(BASE / "start-maps-1-32-37", 8)
    if (maps != {"0013732.map": original["0013732.map"]}
            or maps["0013732.map"] != (132680, "e43e9141c8944b1f62d30730bd5b25fcaa2945cc5c48c21f97322eae1da911af")):
        raise ValueError("second MAPS copy differs")
    raw = files(SECOND_RAW, 90)
    vmaps = files(SECOND / "vmaps", 90)
    if (sum(size for size, _ in raw.values()) > 64 * 1024**2
            or sum(size for size, _ in vmaps.values()) > 128 * 1024**2
            or len(vmaps) != 90
            or vmaps.get("001.vmtree") != (6409, "0778604273eee606f760b572f9033df155e78c12e6de52f1f0caebf10118c834")
            or vmaps.get("001_32_37.vmtile") != (27102, "9ae07ffcef1ba35cba122e81b436b0eb5d7c65060972a31de1cefe2dbc73abfb")
            or files(SECOND / "mmaps", 2) != SECOND_MMAP_HASHES):
        raise ValueError("second asset count, size or MMAP hash mismatch")
    source = verify_raw(SECOND_RAW, client)
    if (source["instances"], source["models"], source["triangles_unique_models"]) != (315, 88, 9145):
        raise ValueError("second raw identity mismatch")
    native = verify_native(SECOND_RAW, SECOND / "vmaps")
    if native["tile"] != SECOND_TILE or native["instances"] != 315 or len(native["models"]) != 88:
        raise ValueError("second VMAP identity mismatch")
    config = SECOND / "mmap-probe.conf"
    if (config.resolve() != config or config.stat().st_size > 128
            or config.read_text().strip() != '[worldserver]\nDataDir = "."'):
        raise ValueError("unexpected second configuration")


def probe_result(output, point, tile=(0, 32, 48)):
    lines = [line for line in output.splitlines() if line.startswith("entry_point_probed=true ")]
    if len(lines) != 1:
        raise ValueError("missing/duplicate native point result")
    tokens = [token.split("=", 1) for token in lines[0].split()]
    fields = dict(tokens)
    if len(fields) != len(tokens):
        raise ValueError("duplicate native field")
    base_fields = {"entry_point_probed", "map", "tile_x", "tile_y", "world_x", "world_y", "saved_z",
                   "terrain_height", "area", "static_hit", "static_height", "vertical_los", "nav_found",
                   "not_entry_authorization"}
    nav_fields = {"nearest_world", "nav_distance", "nav_near_candidate"}
    if set(fields) != base_fields | (nav_fields if fields.get("nav_found") == "1" else set()):
        raise ValueError("unexpected native point fields")
    x, y, z = map(float32, point["legacy_xyz"])
    if ((fields["map"], fields["tile_x"], fields["tile_y"]) != tuple(map(str, tile)) or
            tuple(float32(fields[key]) for key in ("world_x", "world_y", "saved_z")) != (x, y, z)
            or int(fields["area"]) != point["actual_area"] or fields["not_entry_authorization"] != "true"):
        raise ValueError("entry point identity mismatch")
    terrain = float(fields["terrain_height"])
    if not math.isfinite(terrain) or abs(terrain - point["actual_height"]) >= .05 or abs(terrain - z) > 1:
        raise ValueError("terrain mismatch")
    if any(fields[key] not in ("0", "1") for key in ("static_hit", "vertical_los", "nav_found")):
        raise ValueError("invalid native flags")
    static_hit = fields["static_hit"] == "1"
    static_height = None if not static_hit else float(fields["static_height"])
    if static_hit:
        if not math.isfinite(static_height) or not z - 5.001 <= static_height <= z + 5.001:
            raise ValueError("invalid bounded static height")
    elif fields["static_height"] != "none":
        raise ValueError("static no-hit must have no height")
    nav_found = fields["nav_found"] == "1"
    result = dict(terrain_height=terrain, area=int(fields["area"]), static_hit=static_hit,
                  static_height=static_height, vertical_los=fields["vertical_los"] == "1", nav_found=nav_found)
    if nav_found:
        nearest = tuple(map(float, fields["nearest_world"].split(",")))
        distance = float(fields["nav_distance"])
        if (len(nearest) != 3 or not all(map(math.isfinite, nearest)) or not math.isfinite(distance)
                or abs(math.dist((x, y, z), nearest) - distance) > .01
                or fields["nav_near_candidate"] != str(int(distance <= 5))):
            raise ValueError("native ground projection mismatch")
        result.update(nearest_world=nearest, nav_distance=distance, nav_near_candidate=distance <= 5)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--second-tile", action="store_true")
    args = parser.parse_args()
    verify_pilot()
    if args.second_tile:
        verify_second(args.client)
    cmd = [sys.executable, str(Path(__file__).with_name("verify_start_candidates.py")), "--client", str(args.client)]
    for name in BATCHES:
        cmd.extend(("--batch-name", name))
    proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, check=True, text=True, encoding="utf-8",
                          errors="replace", timeout=240)
    if len(proc.stdout) > 1024 * 1024:
        raise ValueError("source report exceeds bound")
    points = json.loads(proc.stdout)["points"]
    if not 1 <= len(points) <= 32:
        raise ValueError("unexpected source point count")
    tiles = [(PILOT, (0, 32, 48), "--entry-point", "pilot_points")]
    if args.second_tile:
        tiles.append((SECOND, SECOND_TILE, "--entry-point-1-32-37", "second_points"))
    report = {"source_points": len(points), "not_entry_authorization": True}
    for directory, tile, mode, label in tiles:
        results = []
        for point in points:
            if (point.get("map_id"), point.get("tile_x"), point.get("tile_y")) != tile:
                continue
            if expected(point) != "candidate_geometry_match":
                raise ValueError("source/native geometry is not matched")
            run = subprocess.run([str(NATIVE), mode, str(directory), *map(str, point["legacy_xyz"])],
                                 cwd=ROOT, capture_output=True, check=True, text=True, timeout=60)
            results.append(probe_result(run.stdout, point, tile))
            if directory == SECOND:
                wrong = subprocess.run([str(NATIVE), mode, str(PILOT), *map(str, point["legacy_xyz"])],
                                       cwd=ROOT, capture_output=True, timeout=10)
                if wrong.returncode == 0:
                    raise ValueError("wrong tile assets accepted")
        if not results:
            raise ValueError("no verified entry point")
        for coords in (("0", "0", "0"), ("nan", "0", "0")):
            rejected = subprocess.run([str(NATIVE), mode, str(directory), *coords],
                                      cwd=ROOT, capture_output=True, timeout=10)
            if rejected.returncode == 0:
                raise ValueError("out-of-tile or nonfinite point accepted")
        report[label] = results
    report["evidence_unavailable"] = len(points) - sum(len(report[label]) for _, _, _, label in tiles)
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
