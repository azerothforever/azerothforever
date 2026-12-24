"""Convert bounded, verified local 71619 MAPS batches (not VMAP/MMAP)."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import time

from plan_map_batch import MIB, RESERVE_BYTES, TILE_ALLOWANCE, parse_tile, plan
from verify_map import inspect
from verify_map_inventory import verify

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / "build-forever-casc" / "verification"
PROBE = ROOT / "build-forever-casc" / "Release" / "forever_casc_probe.exe"
NATIVE = ROOT / "build-forever-native" / "bin" / "Release" / "forever_runtime_probe.exe"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def key(tile):
    return tuple(tile[n] for n in ("map_id", "tile_x", "tile_y"))


def coordinates(tile):
    # Interior point, not a grid/cell edge; round to same float32 read by C++.
    def coord(i):
        return struct.unpack("<f", struct.pack("<f", (32 - i - 64.25 / 128) * 533.33333))[0]
    return coord(tile["tile_y"]), coord(tile["tile_x"])


def source_sample(output, tile):
    def tokens(prefix):
        matches = [line for line in output.splitlines() if line.startswith(prefix)]
        if len(matches) != 1:
            raise ValueError(f"missing or duplicate source evidence: {prefix}")
        return dict(re.findall(r"([A-Za-z][A-Za-z0-9_]*)=([^ ]+)", matches[0]))

    metadata = tokens("mapId=")
    for name, expected in (("mapId", tile["map_id"]), ("tileX", tile["tile_x"]),
                           ("tileY", tile["tile_y"]), ("wdtFileDataId", tile["wdt_id"]),
                           ("rootAdt", tile["root_adt"])):
        if int(metadata[name]) != expected:
            raise ValueError(f"source inventory mismatch: {name}")
    terrain = tokens("terrain_validated=true")
    if int(terrain["MCNK"]) != 256 or int(terrain["heightSamples"]) != 37120:
        raise ValueError("source terrain is incomplete")
    sample = tokens("sample_height=")
    height, area, hole = float(sample["sample_height"]), int(sample["areaId"]), sample["terrain_hole"]
    if not math.isfinite(height) or not 0 <= area <= 65535 or hole not in ("0", "1"):
        raise ValueError("invalid source terrain sample")
    return {"height": height, "area": area, "hole": hole == "1"}


def check_sample(result, sample):
    if (not math.isfinite(sample["height"]) or type(sample["area"]) is not int or
        type(sample["hole"]) is not bool or abs(result["sample_height"] - sample["height"]) >= 0.05 or
        result["sample_area"] != sample["area"] or result["sample_hole"] != sample["hole"]):
        raise ValueError("independent MAPS inspection differs from source ADT")


def publish(temp, destination):
    # Same NTFS volume; hard-link creation fails if destination already exists.
    os.link(temp, destination)
    temp.unlink()


def write_record(path, record):
    temp = path.with_name(path.name + ".pending")
    with temp.open("x", encoding="utf-8") as stream:
        json.dump(record, stream, indent=2, allow_nan=False)
        stream.flush()
        os.fsync(stream.fileno())
    publish(temp, path)


def native_sample(output):
    rows = [line for line in output.splitlines() if line.startswith("native_map_only=true")]
    if len(rows) != 1:
        raise ValueError("missing or duplicate native sample")
    match = re.fullmatch(r"native_map_only=true height=([^ ]+) area=([0-9]+)", rows[0])
    if not match:
        raise ValueError("invalid native sample")
    height, area = float(match[1]), int(match[2])
    if not math.isfinite(height) or not 0 <= area <= 65535:
        raise ValueError("invalid native height or area")
    # GridTerrainData.h sentinel, checked by the native --map-only probe.
    return {"height": height, "area": area, "hole": height == -100000.0}


def run_native(path, tile, sample, point=None):
    x, y = coordinates(tile) if point is None else point
    proc = subprocess.run([str(NATIVE), "--map-only", str(path), str(x), str(y), str(sample["height"]),
                           str(sample["area"]), str(int(sample["hole"]))], cwd=ROOT,
                          capture_output=True, text=True, errors="replace", timeout=30)
    if proc.returncode or "native_map_only=true" not in proc.stdout:
        raise ValueError(f"native terrain check failed: {proc.stderr[:200]}")
    return native_sample(proc.stdout)


def recover(directory, content, manifest_hash):
    indexed = {}
    for line in content.decode("utf-8").splitlines()[2:-1]:
        kind, mid, wdt, x, y, root, *_rest, status = line.split("\t")
        if kind == "tile" and status == "root_reference":
            mid, wdt, x, y, root = map(int, (mid, wdt, x, y, root))
            name = f"{mid:03d}{y:02d}{x:02d}.map"
            indexed[name] = {"map_id": mid, "tile_x": x, "tile_y": y, "wdt_id": wdt,
                             "root_adt": root, "output_name": name}
    done = set()
    for record_path in directory.glob("*.map.json"):
        if record_path.is_symlink() or record_path.stat().st_size > 16 * 1024:
            raise ValueError("invalid ledger record")
        record = json.loads(record_path.read_text(encoding="utf-8"))
        name = record_path.name[:-5]
        tile = indexed.get(name)
        artifact = directory / name
        if (not tile or record["tile"] != tile or record["manifest_sha256"] != manifest_hash or
            record["build"] != 71619 or record["status"] != "verified" or artifact.is_symlink() or
            not 0 < record["bytes"] == artifact.stat().st_size <= TILE_ALLOWANCE or
            record["sha256"] != digest(artifact.read_bytes())):
            raise ValueError(f"invalid ledger or artifact: {name}")
        x, y = coordinates(tile)
        check_sample(inspect(artifact, tile["tile_x"], tile["tile_y"], x, y), record["source_sample"])
        done.add(key(tile))
    for artifact in directory.glob("*.map"):
        if artifact.name not in indexed or key(indexed[artifact.name]) not in done:
            raise ValueError(f"unregistered artifact; preserve and inspect: {artifact.name}")
    if any(directory.glob("*.pending")):
        raise ValueError("interrupted record; preserve and inspect pending files")
    return done


def convert(directory, tile, manifest_hash, client):
    name = tile["output_name"]
    temp = directory / ("pending-" + name)
    destination = directory / name
    if temp.exists() or destination.exists():
        raise ValueError("output or pending artifact already exists")
    if shutil.disk_usage(directory).free < RESERVE_BYTES + TILE_ALLOWANCE:
        raise ValueError("free space would cross safety reserve")
    x, y = coordinates(tile)
    cmd = [str(PROBE), str(client), "1349477", str(tile["map_id"]), str(tile["tile_x"]),
           str(tile["tile_y"]), str(x), str(y), "--map-output", str(temp)]
    result = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", timeout=90)
    if result.returncode not in (0, 3) or not temp.is_file():
        raise ValueError(f"source conversion failed (exit {result.returncode}): {result.stderr[-240:]}")
    source = source_sample(result.stdout, tile)
    if not 0 < temp.stat().st_size <= TILE_ALLOWANCE or shutil.disk_usage(directory).free < RESERVE_BYTES:
        raise ValueError("artifact exceeds capacity allowance")
    checked = inspect(temp, tile["tile_x"], tile["tile_y"], x, y)
    check_sample(checked, source)
    run_native(temp, tile, source)
    record = {"build": 71619, "manifest_sha256": manifest_hash, "tile": tile, "status": "verified",
              "source_sample": source, "bytes": checked["bytes"], "sha256": digest(temp.read_bytes())}
    publish(temp, destination)
    write_record(directory / (name + ".json"), record)
    return record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("batch_name")
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--map-id", type=int)
    parser.add_argument("--tile", type=parse_tile, action="append")
    parser.add_argument("--max-tiles", type=int, default=4)
    parser.add_argument("--budget-mib", type=int, default=8)
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,63}", args.batch_name):
        raise ValueError("invalid batch directory name")
    manifest = args.manifest.resolve(strict=True)
    base = BASE.resolve(strict=True)
    if manifest.parent != base or manifest.stat().st_size > 2 * MIB:
        raise ValueError("manifest must be the local bounded verification inventory")
    content = manifest.read_bytes()
    verify(content)
    manifest_hash = digest(content)
    directory = base / args.batch_name
    directory.mkdir(exist_ok=True)
    if directory.resolve() != directory:
        raise ValueError("batch directory cannot redirect elsewhere")
    lock = directory / ".active"
    lock.mkdir()  # exclusive runner; stale lock requires explicit inspection
    try:
        done = recover(directory, content, manifest_hash)
        requested = set(args.tile) if args.tile else None
        if requested is not None and len(requested) != len(args.tile):
            raise ValueError("duplicate explicit tile")
        selected = plan(content, args.map_id, args.max_tiles, args.budget_mib, done,
                        shutil.disk_usage(directory).free, requested)
        for tile in selected:
            try:
                record = convert(directory, tile, manifest_hash, args.client)
                print(json.dumps(record), flush=True)
            except (OSError, ValueError, KeyError, subprocess.TimeoutExpired) as exc:
                # Preserve any pending artifact; never silently classify it as complete.
                name = f"failed-{tile['output_name']}-{time.time_ns()}.json"
                write_record(directory / name, {"build": 71619, "manifest_sha256": manifest_hash,
                    "tile": tile, "status": "failed", "reason": str(exc)})
                print(f"failed: {tile['output_name']}: {exc}", flush=True)
                return 1
        print(f"previously_verified={len(done)} newly_verified={len(selected)}", flush=True)
        return 0
    finally:
        lock.rmdir()


if __name__ == "__main__":
    raise SystemExit(main())
