#!/usr/bin/env python3
"""Fourth exact MTR2 plus native VMAP candidate; navigation remains unavailable."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess

from run_map_batch import BASE, ROOT, NATIVE, PROBE, source_sample
from verify_dry_collision_tile import FOURTH_TILE, verify as verify_raw
from verify_entry_collision import files
from verify_modern_terrain import CANDIDATES, parse, sample
from verify_start_liquid import read_sidecar, world_to_cell
from verify_liquid_query import squares, expected_layers
from verify_object_inventory import tokens, manifest_tiles
from verify_start_candidates import float32
from verify_vmap_mixed import verify as verify_native

KEY = FOURTH_TILE
IDENTITY = (*KEY, 782779, 786440)
XYZ = (*CANDIDATES[KEY], 38.71799850463867)
DEST = BASE / "start-collision-1-39-33-native"
RAW = BASE / "start-collision-1-39-33-raw"
MODERN = BASE / "modern-1-39-33.mterrain"
MODERN_HASH = "47ae9079417f8ae5c7857112e5bfd641a4e1765df5db80ad7f8077523f8843cd"


def parse_result(output, xyz, expected, layers):
    lines = [line for line in output.splitlines() if line.startswith("modern_entry_point_probed=true ")]
    if len(lines) != 1:
        raise ValueError("missing modern native evidence")
    fields = tokens(lines[0])
    if set(fields) != {"modern_entry_point_probed", "map", "tile_x", "tile_y", "world_x", "world_y",
                       "saved_z", "terrain_height", "area", "hole", "liquid_layers", "static_hit",
                       "static_height", "vertical_los", "nav_status", "not_entry_authorization"}:
        raise ValueError("unexpected modern evidence fields")
    if (tuple(int(fields[k]) for k in ("map","tile_x","tile_y")) != KEY
            or tuple(float32(fields[k]) for k in ("world_x","world_y","saved_z")) != tuple(map(float32,xyz))
            or fields["nav_status"] != "unavailable" or fields["not_entry_authorization"] != "true"
            or any(fields[k] not in ("0","1") for k in ("hole","vertical_los","static_hit"))):
        raise ValueError("modern native evidence identity or authorization differs")
    height=float(fields["terrain_height"])
    if (not math.isfinite(height) or abs(height-expected["height"]) > .002
            or abs(height-xyz[2]) > 1 or int(fields["area"]) != expected["area"]
            or bool(int(fields["hole"])) != expected["hole"] or int(fields["liquid_layers"]) != len(layers)):
        raise ValueError("modern native terrain evidence differs")
    static_hit=fields["static_hit"]=="1"
    static_height=float(fields["static_height"]) if static_hit else None
    if (static_hit and (not math.isfinite(static_height) or not xyz[2]-5.001 <= static_height <= xyz[2]+5.001)
            or not static_hit and fields["static_height"]!="none"):
        raise ValueError("modern static ray result differs")
    return dict(tile=KEY,xyz=xyz,terrain_height=height,area=int(fields["area"]),hole=bool(int(fields["hole"])),
                layers=len(layers),static_hit=static_hit,static_height=static_height,
                vertical_los=fields["vertical_los"]=="1",nav_status="unavailable",not_entry_authorization=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client",type=Path,default=Path("C:/wow/World of Warcraft"))
    args=parser.parse_args()
    if DEST.resolve()!=DEST or set(p.name for p in DEST.iterdir()) != {"vmaps",MODERN.name,"assembler.log"}:
        raise ValueError("unexpected modern native directory")
    origin=MODERN.read_bytes()
    if (len(origin)!=205658 or hashlib.sha256(origin).hexdigest()!=MODERN_HASH
            or (DEST/MODERN.name).read_bytes()!=origin):
        raise ValueError("modern terrain identity differs")
    raw=verify_raw(RAW,args.client,KEY)
    if (raw["instances"],raw["models"],raw["triangles_unique_models"])!=(544,162,32825):
        raise ValueError("fourth raw identity differs")
    vmaps=files(DEST/"vmaps",164)
    if (len(vmaps)!=164 or sum(item[0] for item in vmaps.values())!=1405905
            or vmaps.get("001.vmtree")!=(11789,"00c5157d8f9b5342c4c0af81e6a5073de3e2c365d6187a9cdac8c43880e4eb1e")
            or vmaps.get("001_39_33.vmtile")!=(46796,"81ffad204e544ba0c0b9dc67844fcf04868a17747ba7cf5cf80983926a7a27cc")):
        raise ValueError("fourth native VMAP identity differs")
    native=verify_native(RAW,DEST/"vmaps")
    if native["tile"]!=KEY or native["instances"]!=544 or len(native["models"])!=162:
        raise ValueError("fourth native geometry differs")
    cells,_,liquid=parse(origin,IDENTITY)
    if liquid!=read_sidecar(BASE/"layered-1-39-33.mliq2",KEY):
        raise ValueError("fourth liquid payload differs")
    cell,column,row=world_to_cell(*XYZ[:2],*KEY[1:])
    expected=sample(cells,cell,column,row)
    layers=expected_layers(squares(liquid,IDENTITY),cell,column,row)
    manifest=BASE/"map-inventory-71619-v1.tsv"
    if manifest.resolve()!=manifest or manifest.stat().st_size>2*1024**2:
        raise ValueError("unsafe manifest")
    tile=manifest_tiles(manifest.read_bytes(),(KEY,))[KEY]
    result=subprocess.run([str(PROBE),str(args.client),"1349477",*map(str,KEY),*map(str,XYZ[:2])],
                          cwd=ROOT,capture_output=True,text=True,errors="replace",timeout=90)
    if result.returncode not in (0,3) or len(result.stdout)>2*1024**2:
        raise ValueError("source query unavailable")
    source=source_sample(result.stdout,tile)
    if (source["area"]!=expected["area"] or source["hole"]!=expected["hole"]
            or abs(source["height"]-expected["height"])>.05):
        raise ValueError("fourth source sample differs")
    cmd=[str(NATIVE),"--modern-entry-point-1-39-33",str(DEST),*map(str,XYZ)]
    run=subprocess.run(cmd,cwd=ROOT,capture_output=True,text=True,check=True,timeout=60)
    report=parse_result(run.stdout,XYZ,expected,layers)
    for bad in ([*cmd[:3],"0","0","0"], [*cmd[:3],"nan","0","0"],
                [*cmd[:2],str(BASE/"start-collision-1-32-37-native"),*cmd[3:]]):
        denied=subprocess.run(bad,cwd=ROOT,capture_output=True,timeout=15)
        if denied.returncode==0:
            raise ValueError("invalid modern entry accepted")
    if files(DEST/"vmaps",164)!=vmaps or (DEST/MODERN.name).read_bytes()!=origin:
        raise ValueError("native artifact changed")
    print(json.dumps(dict(source=source,**report),sort_keys=True))


if __name__ == "__main__":
    main()
