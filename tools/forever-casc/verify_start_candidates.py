"""Compare existing legacy start candidates to read-only target terrain, not official spawn rules."""
import argparse
import json
import math
from pathlib import Path
import re
import struct
import subprocess

from run_map_batch import BASE, MIB, PROBE, ROOT, source_sample, digest, recover, check_sample, run_native
from verify_map import inspect
from verify_character_catalog import IDENTITIES, verify, verify_creation
from verify_map_inventory import verify as verify_inventory

LEGACY = ROOT / "data/sql/base/db_world/playercreateinfo.sql"
TILE_SIZE = 533.33333
NUMBER = r"[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?"


def float32(value):
    try:
        result = struct.unpack("<f", struct.pack("<f", float(value)))[0]
    except (OverflowError, ValueError, struct.error) as exc:
        raise ValueError("legacy candidate coordinate outside float32 range") from exc
    if not math.isfinite(result):
        raise ValueError("legacy candidate coordinate must be finite")
    return result


def parse_legacy(sql):
    blocks = re.findall(r"INSERT INTO `playercreateinfo` VALUES\s*(.*?);", sql, re.S)
    if len(blocks) != 1:
        raise ValueError("expected exactly one explicit legacy playercreateinfo INSERT")
    pattern = re.compile(r"\((\d+),(\d+),(\d+),(\d+),(" + NUMBER + r"),(" + NUMBER +
                         r"),(" + NUMBER + r"),(" + NUMBER + r")\)(,?)")
    lines = blocks[0].splitlines()
    rows = {}
    if not 1 <= len(lines) <= 256:
        raise ValueError("legacy candidate count outside bound")
    for i, line in enumerate(lines):
        match = pattern.fullmatch(line.strip())
        if not match or bool(match[9]) != (i < len(lines) - 1):
            raise ValueError("unexpected legacy candidate row")
        race, cls, mid, zone = map(int, match.groups()[:4])
        point = tuple(float32(value) for value in match.groups()[4:8])
        if not (1 <= race <= 127 and 1 <= cls <= 127 and 0 <= mid <= 65535 and 0 < zone <= 0xFFFFFFFF
                and 0 <= point[3] <= 2 * math.pi + 1e-6) or (race, cls) in rows:
            raise ValueError("invalid or duplicate legacy candidate identity")
        rows[(race, cls)] = (mid, zone, *point)
    return rows


def tile_for(point):
    mid, _, x, y, _, _ = point
    tx, ty = math.floor(32 - y / TILE_SIZE), math.floor(32 - x / TILE_SIZE)
    if not 0 <= tx < 64 or not 0 <= ty < 64:
        raise ValueError("world coordinate outside target tile grid")
    return mid, tx, ty


def candidate_points(legacy, target_pairs):
    matched = sorted(set(legacy) & target_pairs)
    points = {}
    for pair in matched:
        points.setdefault(legacy[pair], []).append(pair)
    if len(points) > 32:
        raise ValueError("candidate point count exceeds read-only batch bound")
    return points, sorted(target_pairs - set(legacy)), sorted(set(legacy) - target_pairs)


def root_index(content):
    verify_inventory(content)
    result = {}
    for line in content.decode("utf-8").splitlines()[2:-1]:
        kind, mid, wdt, x, y, root, *_rest, status = line.split("\t")
        if kind == "tile" and status == "root_reference":
            mid, x, y, wdt, root = map(int, (mid, x, y, wdt, root))
            result[(mid, x, y)] = {"map_id": mid, "tile_x": x, "tile_y": y, "wdt_id": wdt, "root_adt": root}
    return result


def compare_point(point, tile, output):
    sample = source_sample(output, tile)
    delta = abs(point[4] - sample["height"])
    return {"actual_height": sample["height"], "actual_area": sample["area"], "hole": sample["hole"],
            "absolute_delta": round(delta, 4), "near_terrain_candidate": not sample["hole"] and delta <= 1.0}


def probe(client, args, timeout=90):
    result = subprocess.run([str(PROBE), str(client), *map(str, args)], cwd=ROOT,
                            capture_output=True, text=True, errors="replace", timeout=timeout)
    if len(result.stdout) > 4 * MIB:
        raise ValueError("source output exceeds bound")
    return result


def verified_artifacts(batch_names, content):
    paths = {}
    root = BASE.resolve()
    for name in batch_names:
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,63}", name):
            raise ValueError("invalid batch name")
        directory = root / name
        if not directory.is_dir() or directory.resolve() != directory:
            raise ValueError("invalid batch verification directory")
        for mid, x, y in recover(directory, content, digest(content)):
            key = mid, x, y
            if key in paths:
                raise ValueError("duplicate verified artifact across batches")
            paths[key] = directory / f"{mid:03d}{y:02d}{x:02d}.map"
    # Existing known native pilot: do not convert it again. Exact point is independently verified below.
    pilot = root / "maps" / "0004832.map"
    if pilot.is_file() and not pilot.is_symlink() and pilot.resolve() == pilot:
        paths.setdefault((0, 32, 48), pilot)
    return paths


def check_native_point(path, point, tile, source):
    if not 0 < path.stat().st_size <= MIB:
        raise ValueError("MAPS artifact exceeds point verification bound")
    coords = point[2], point[3]
    sample = {"height": source["actual_height"], "area": source["actual_area"], "hole": source["hole"]}
    result = inspect(path, tile["tile_x"], tile["tile_y"], *coords)
    check_sample(result, sample)
    native = run_native(path, tile, sample, coords)
    return {"native_map_height": result["sample_height"], "native_runtime_height": native["height"],
            "native_runtime_area": native["area"], "native_runtime_hole": native["hole"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--batch-name", action="append", default=[])
    args = parser.parse_args()
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve().parent != BASE.resolve() or manifest.stat().st_size > 2 * MIB:
        raise ValueError("expected bounded local WDT inventory")
    content = manifest.read_bytes()
    roots = root_index(content)
    artifacts = verified_artifacts(args.batch_name, content) if args.batch_name else {}
    outputs = []
    for file_id, *_ in IDENTITIES:
        result = probe(args.client, [file_id])
        if result.returncode:
            raise ValueError(f"target character catalog {file_id} unavailable")
        outputs.append(result.stdout)
    races, classes, pairs = verify(*outputs)
    _, _, target = verify_creation(outputs[0], outputs[1], races, classes, pairs)
    points, missing, old_only = candidate_points(parse_legacy(LEGACY.read_text(encoding="utf-8-sig")), target)
    report = []
    for point, combinations in sorted(points.items()):
        row = {"legacy_map": point[0], "legacy_zone": point[1], "legacy_xyz": point[2:5],
               "legacy_orientation": point[5], "candidate_pairs": combinations}
        try:
            tile = roots.get(tile_for(point))
            if not tile:
                raise ValueError("target WDT root unavailable for legacy coordinate")
            row.update(tile)
            result = probe(args.client, [1349477, tile["map_id"], tile["tile_x"], tile["tile_y"],
                                         point[2], point[3]])
            if result.returncode not in (0, 3):
                raise ValueError(f"source sample unavailable (exit {result.returncode})")
            row.update(compare_point(point, tile, result.stdout))
            row["status"] = "source_terrain_compared"
            if args.batch_name:
                artifact = artifacts.get(tile_for(point))
                if not artifact:
                    row["native_status"] = "no_verified_batch_artifact"
                else:
                    try:
                        row.update(check_native_point(artifact, point, tile, row))
                        row["native_status"] = "native_point_verified"
                    except (ValueError, OSError, subprocess.TimeoutExpired) as exc:
                        row.update(native_status="unavailable", native_reason=str(exc))
        except (ValueError, OSError, subprocess.TimeoutExpired) as exc:
            row.update(status="unavailable", reason=str(exc))
        report.append(row)
    print(json.dumps({"target_candidate_pairs": len(target), "matched_legacy_pairs": sum(map(len, points.values())),
                      "missing_candidate_pairs": missing, "legacy_only_pairs": old_only,
                      "unique_points": len(report),
                      "compared_points": sum(row["status"] == "source_terrain_compared" for row in report),
                      "near_terrain_points": sum(row.get("near_terrain_candidate", False) for row in report),
                      "native_verified_points": sum(row.get("native_status") == "native_point_verified"
                                                    for row in report),
                      "not_creation_authorization": True, "points": report}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
