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
from verify_dry_collision_tile import THIRD_TILE, verify as verify_raw
from verify_vmap_mixed import verify as verify_native

PILOT = BASE / "mmap-tile-0-32-48"
MMAP_HASHES = {
    "000.mmap": (28, "2a2fe194f90166e7e20f4bcb23a6039f65f3cba5f309b9f9d26f8044d0ec6842"),
    "0004832.mmtile": (1065536, "b01b24da807a16a9c502be314109e34fd5229922c0e9b1c61f88c076b2d3b509"),
}

SECOND = BASE / "start-collision-1-32-37-native"
SECOND_RAW = BASE / "start-collision-1-32-37-raw"
SECOND_TILE = (1, 32, 37)
THIRD = BASE / "start-collision-0-31-43-native"
THIRD_RAW = BASE / "start-collision-0-31-43-raw"

SECOND_MMAP_HASHES = {
    "001.mmap": (28, "de2b803256f8f47a20793cbb5374c1e8fba0c97f0157d40e02a37239e40256ef"),
    "0013732.mmtile": (482044, "eb70754af78e78923e0eb2a27ee505b7261f0407d40024090ba1f21303d54cfa"),
}


THIRD_MMAP_HASHES = {
    "000.mmap": (28, "821ce386e91b6a2e4111337f77ec1e70c585caf3f6cf5a869cbc2d30ece799b4"),
    "0004331.mmtile": (923476, "5cd672fe8bdf92f840458d28083a89b96777bb0f02b258df5acd47d2ebfa2397"),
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


def verify_additional(client, tile):
    if tile == SECOND_TILE:
        directory, raw_directory = SECOND, SECOND_RAW
        map_name, map_hash = "0013732.map", (132680, "e43e9141c8944b1f62d30730bd5b25fcaa2945cc5c48c21f97322eae1da911af")
        vmap_hashes = {
            "001.vmtree": (6409, "0778604273eee606f760b572f9033df155e78c12e6de52f1f0caebf10118c834"),
            "001_32_37.vmtile": (27102, "9ae07ffcef1ba35cba122e81b436b0eb5d7c65060972a31de1cefe2dbc73abfb"),
        }
        mmap_hashes, counts = SECOND_MMAP_HASHES, (315, 88, 9145)
    elif tile == THIRD_TILE:
        directory, raw_directory = THIRD, THIRD_RAW
        map_name, map_hash = "0004331.map", (133192, "df8338776a14e319bada7e94b1c2ecb9d8edadc4fe75a9073d649abce1597d12")
        vmap_hashes = {
            "000.vmtree": (20321, "7b020c28d3669f1edc71cfaea66cea9fb289b89cca74c87b6307f8dde5fdb90b"),
            "000_31_43.vmtile": (84722, "9c2162b476be9f19e0cdb2b27bf2630fe2a14604d2f4378ab0ed41fa09967c41"),
        }
        mmap_hashes, counts = THIRD_MMAP_HASHES, (985, 129, 36601)
    else:
        raise ValueError("unverified additional tile")
    maps = files(directory / "maps", 1)
    original = files(BASE / ("start-maps-%d-%d-%d" % tile), 8)
    if maps != {map_name: original[map_name]} or maps.get(map_name) != map_hash:
        raise ValueError("additional MAPS copy differs")
    raw = files(raw_directory, counts[1] + 2)
    vmaps = files(directory / "vmaps", counts[1] + 2)
    if (sum(size for size, _ in raw.values()) > 64 * 1024**2
            or sum(size for size, _ in vmaps.values()) > 128 * 1024**2
            or len(vmaps) != counts[1] + 2
            or any(vmaps.get(name) != digest for name, digest in vmap_hashes.items())
            or files(directory / "mmaps", 2) != mmap_hashes):
        raise ValueError("additional asset count, size or MMAP hash mismatch")
    source = verify_raw(raw_directory, client, tile)
    if (source["instances"], source["models"], source["triangles_unique_models"]) != counts:
        raise ValueError("additional raw identity mismatch")
    native = verify_native(raw_directory, directory / "vmaps")
    if native["tile"] != tile or native["instances"] != counts[0] or len(native["models"]) != counts[1]:
        raise ValueError("additional VMAP identity mismatch")
    config = directory / "mmap-probe.conf"
    if (config.resolve() != config or config.stat().st_size > 128
            or config.read_text().strip() != '[worldserver]\nDataDir = "."'):
        raise ValueError("unexpected additional configuration")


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
    parser.add_argument("--third-tile", action="store_true")
    args = parser.parse_args()
    verify_pilot()
    if args.second_tile:
        verify_additional(args.client, SECOND_TILE)
    if args.third_tile:
        verify_additional(args.client, THIRD_TILE)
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
    if args.third_tile:
        tiles.append((THIRD, THIRD_TILE, "--entry-point-0-31-43", "third_points"))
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
            results.append(dict(probe_result(run.stdout, point, tile), xyz=point["legacy_xyz"],
                                orientation=point["legacy_orientation"]))
            if directory != PILOT:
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
