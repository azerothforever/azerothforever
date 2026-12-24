#!/usr/bin/env python3
"""Exact fourth/fifth MTR2 plus native VMAP candidates; navigation remains unavailable."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import struct

from run_map_batch import BASE, ROOT, NATIVE, PROBE, source_sample
from verify_dry_collision_tile import FOURTH_TILE, FIFTH_TILE, verify as verify_raw
from verify_entry_collision import files
from verify_modern_terrain import CANDIDATES, parse, sample
from verify_start_liquid import read_sidecar, world_to_cell
from verify_liquid_query import squares, expected_layers
from verify_object_inventory import tokens, manifest_tiles
from verify_start_candidates import float32
from verify_vmap_mixed import verify as verify_native, read_raw
from verify_vmap_wmo import raw_model

KEY = FOURTH_TILE
IDENTITY = (*KEY, 782779, 786440)
XYZ = (*CANDIDATES[KEY], 38.71799850463867)
DEST = BASE / "start-collision-1-39-33-native"
RAW = BASE / "start-collision-1-39-33-raw"
MODERN = BASE / "modern-1-39-33.mterrain"
MODERN_HASH = "47ae9079417f8ae5c7857112e5bfd641a4e1765df5db80ad7f8077523f8843cd"


def parse_result(output, xyz, expected, layers, key=KEY):
    lines = [line for line in output.splitlines() if line.startswith("modern_entry_point_probed=true ")]
    if len(lines) != 1:
        raise ValueError("missing modern native evidence")
    fields = tokens(lines[0])
    if set(fields) != {"modern_entry_point_probed", "map", "tile_x", "tile_y", "world_x", "world_y",
                       "saved_z", "terrain_height", "area", "hole", "liquid_layers", "static_hit",
                       "static_height", "vertical_los", "nav_status", "not_entry_authorization"}:
        raise ValueError("unexpected modern evidence fields")
    if (tuple(int(fields[k]) for k in ("map","tile_x","tile_y")) != key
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
    return dict(tile=key,xyz=xyz,terrain_height=height,area=int(fields["area"]),hole=bool(int(fields["hole"])),
                layers=len(layers),static_hit=static_hit,static_height=static_height,
                vertical_los=fields["vertical_los"]=="1",nav_status="unavailable",not_entry_authorization=True)


def fifth_wmo_results(output, raw):
    _, placements, _ = read_raw(raw)
    fields, name, _ = placements[138950]
    if name != "FILE0001B1FA.xxx" or fields[-4:] != (0., 65., 0., 1.):
        raise ValueError("fifth WMO placement identity differs")
    _, groups = raw_model(raw/name)
    expected = {}
    for i, group in enumerate(groups):
        if not group[6]:
            continue
        info = group[6]
        x,y,cx,cy,cz,liquid_type = struct.unpack_from("<2I3fI",group[5])
        values = struct.unpack_from(f"<{info['heights']}f",group[5],24)
        flags = group[5][24+4*info["heights"]:]
        wet = next(i for i,f in enumerate(flags) if f&15 != 15)
        dry = next(i for i,f in enumerate(flags) if f&15 == 15)
        col,row = wet%x,wet//x
        h = (values[row*(x+1)+col]+values[(row+1)*(x+1)+col+1])/2
        lx,ly = cx+(col+.5)*(533.333/128),cy+(row+.5)*(533.333/128)
        angle = math.radians(65)
        mid = 32*533.33333
        wx = mid-(fields[3]+math.cos(angle)*lx-math.sin(angle)*ly)
        wy = mid-(fields[4]+math.sin(angle)*lx+math.cos(angle)*ly)
        expected[111106+i] = (group[1],wet,dry,h,wx,wy,fields[5]+h)
    if set(expected) != {111107,111108,111109,111112}:
        raise ValueError("fifth WMO wet groups differ")
    result = {}
    for line in output.splitlines():
        if not line.startswith("fifth_wmo_liquid_group="):
            continue
        r = tokens(line)
        gid=int(r["fifth_wmo_liquid_group"])
        if gid not in expected or gid in result or set(r) != {
            "fifth_wmo_liquid_group","parent","group_id","type","wet_index","dry_index",
            "local_height","world_x","world_y","world_height","dry_rejected"}:
            raise ValueError("unexpected liquid query row")
        group,wet,dry,h,wx,wy,wz=expected[gid]
        if tuple(int(r[k]) for k in ("parent","group_id","type","wet_index","dry_index","dry_rejected")) != (
                138950,group,13,wet,dry,1):
            raise ValueError("native liquid identity differs")
        vals = tuple(float(r[k]) for k in ("local_height","world_x","world_y","world_height"))
        if not all(map(math.isfinite,vals)) or any(abs(a-b)>0.015 for a,b in zip(vals,(h,wx,wy,wz))):
            raise ValueError("native liquid interpolation or placement differs")
        result[gid]=dict(group_id=group,wet_index=wet,dry_index=dry,local_height=vals[0],
                         world_x=vals[1],world_y=vals[2],world_height=vals[3],dry_rejected=True)
    if result.keys()!=expected.keys():
        raise ValueError("missing native liquid query row")
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client",type=Path,default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--fifth-tile",action="store_true")
    args=parser.parse_args()
    key = FIFTH_TILE if args.fifth_tile else KEY
    identity = (*key,782779,784305) if args.fifth_tile else IDENTITY
    xyz = (*CANDIDATES[key],1326.4100341796875) if args.fifth_tile else XYZ
    dest = BASE/"start-collision-1-30-12-native" if args.fifth_tile else DEST
    raw_path = BASE/"start-collision-1-30-12-raw" if args.fifth_tile else RAW
    modern = BASE/"modern-1-30-12.mterrain" if args.fifth_tile else MODERN
    modern_hash = "25fe91c2903ed4538378874a2b8f6992f05d8d33ed9c49701fa1cc94b9a63190" if args.fifth_tile else MODERN_HASH
    modern_bytes = 159623 if args.fifth_tile else 205658
    expected_counts = (617,95,38258) if args.fifth_tile else (544,162,32825)
    count = expected_counts[1]+2
    if dest.resolve()!=dest or set(p.name for p in dest.iterdir()) != {"vmaps",modern.name,"assembler.log"}:
        raise ValueError("unexpected modern native directory")
    origin=modern.read_bytes()
    if (len(origin)!=modern_bytes or hashlib.sha256(origin).hexdigest()!=modern_hash
            or (dest/modern.name).read_bytes()!=origin):
        raise ValueError("modern terrain identity differs")
    raw=verify_raw(raw_path,args.client,key)
    if (raw["instances"],raw["models"],raw["triangles_unique_models"])!=expected_counts:
        raise ValueError("modern raw identity differs")
    vmaps=files(dest/"vmaps",count)
    total,tree,tilefile=(1605041,
        (12549,"34e8f4c34049f487d6634ea5dbdccc321414fd8df5ace030e10c5aa38b8fc822"),
        (53074,"fc1e7dc022bb6aa260ba67572f40354142294ebed5f2973ab914f37cd2761619")) if args.fifth_tile else (
        1405905,(11789,"00c5157d8f9b5342c4c0af81e6a5073de3e2c365d6187a9cdac8c43880e4eb1e"),
        (46796,"81ffad204e544ba0c0b9dc67844fcf04868a17747ba7cf5cf80983926a7a27cc"))
    if (len(vmaps)!=count or sum(item[0] for item in vmaps.values())!=total
            or vmaps.get("001.vmtree")!=tree or vmaps.get(f"001_{key[1]:02}_{key[2]:02}.vmtile")!=tilefile):
        raise ValueError("modern native VMAP identity differs")
    native=verify_native(raw_path,dest/"vmaps")
    if native["tile"]!=key or native["instances"]!=expected_counts[0] or len(native["models"])!=expected_counts[1]:
        raise ValueError("modern native geometry differs")
    cells,_,liquid=parse(origin,identity)
    if liquid!=read_sidecar(BASE/f"layered-1-{key[1]}-{key[2]}.mliq2",key):
        raise ValueError("modern liquid payload differs")
    cell,column,row=world_to_cell(*xyz[:2],*key[1:])
    expected=sample(cells,cell,column,row)
    layers=expected_layers(squares(liquid,identity),cell,column,row)
    manifest=BASE/"map-inventory-71619-v1.tsv"
    if manifest.resolve()!=manifest or manifest.stat().st_size>2*1024**2:
        raise ValueError("unsafe manifest")
    tile=manifest_tiles(manifest.read_bytes(),(key,))[key]
    result=subprocess.run([str(PROBE),str(args.client),"1349477",*map(str,key),*map(str,xyz[:2])],
                          cwd=ROOT,capture_output=True,text=True,errors="replace",timeout=90)
    if result.returncode not in (0,3) or len(result.stdout)>2*1024**2:
        raise ValueError("source query unavailable")
    source=source_sample(result.stdout,tile)
    if (source["area"]!=expected["area"] or source["hole"]!=expected["hole"]
            or abs(source["height"]-expected["height"])>.05):
        raise ValueError("modern source sample differs")
    cmd=[str(NATIVE),f"--modern-entry-point-1-{key[1]}-{key[2]}",str(dest),*map(str,xyz)]
    run=subprocess.run(cmd,cwd=ROOT,capture_output=True,text=True,check=True,timeout=60)
    report=parse_result(run.stdout,xyz,expected,layers,key)
    if args.fifth_tile:
        report["wmo_liquid_queries"]=fifth_wmo_results(run.stdout,raw_path)
        denied=subprocess.run([*cmd[:3],str(xyz[0]+1),str(xyz[1]),str(xyz[2])],cwd=ROOT,capture_output=True,timeout=15)
        if denied.returncode==0:
            raise ValueError("unapproved fifth coordinate accepted")
    for bad in ([*cmd[:3],"0","0","0"], [*cmd[:3],"nan","0","0"],
                [*cmd[:2],str(BASE/"start-collision-1-32-37-native"),*cmd[3:]]):
        denied=subprocess.run(bad,cwd=ROOT,capture_output=True,timeout=15)
        if denied.returncode==0:
            raise ValueError("invalid modern entry accepted")
    if files(dest/"vmaps",count)!=vmaps or (dest/modern.name).read_bytes()!=origin:
        raise ValueError("native artifact changed")
    print(json.dumps(dict(source=source,**report),sort_keys=True))


if __name__ == "__main__":
    main()
