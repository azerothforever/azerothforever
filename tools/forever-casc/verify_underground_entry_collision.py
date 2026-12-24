#!/usr/bin/env python3
"""Validate the actual sixth underground native WMO floor, ceiling and location."""
import argparse
import json
import math
import subprocess
from pathlib import Path

from run_map_batch import BASE, ROOT, NATIVE, source_sample
from verify_dry_collision_tile import verify as verify_raw
from verify_vmap_mixed import verify as verify_native
from verify_entry_collision import files
from verify_object_inventory import manifest_tiles, tokens
from verify_sixth_wmo_bounds import KEY, XYZ, probe
from verify_start_candidates import float32

DEST=BASE/"start-collision-0-28-28-native"
RAW=BASE/"start-collision-0-28-28-raw"
FIELDS={"underground_entry_point_probed","map","tile_x","tile_y","world_x","world_y","saved_z","instances",
        "parent","root_id","group_id","floor","down_hit","ceiling","location_ground","group_floor",
        "group_ceiling","headroom","vertical_los","nav_status","not_entry_authorization"}


def parse_result(output, projection):
    lines=[line for line in output.splitlines() if line.startswith("underground_entry_point_probed=true ")]
    if len(lines)!=1:
        raise ValueError("missing underground native evidence")
    r=tokens(lines[0])
    if set(r)!=FIELDS or tuple(int(r[k]) for k in ("map","tile_x","tile_y"))!=KEY or tuple(
            float32(r[k]) for k in ("world_x","world_y","saved_z"))!=XYZ:
        raise ValueError("underground candidate identity differs")
    if (r["instances"],r["parent"],r["root_id"],r["group_id"],r["vertical_los"],r["nav_status"],
            r["not_entry_authorization"])!=("479","85944","712","1490","1","unavailable","true"):
        raise ValueError("underground native WMO identity or state differs")
    if projection["source_group"]!=110655 or projection["logical_group"]!=1490:
        raise ValueError("raw source group differs")
    leg=[v[1] for v in projection["heights"]]
    floor,ceiling=min(leg),max(leg)
    numbers={k:float(r[k]) for k in ("floor","down_hit","ceiling","location_ground","group_floor","group_ceiling","headroom")}
    if (not all(map(math.isfinite,numbers.values())) or any(abs(numbers[k]-floor)>.01 for k in
            ("floor","down_hit","location_ground","group_floor")) or any(abs(numbers[k]-ceiling)>.01 for k in
            ("ceiling","group_ceiling")) or abs(numbers["headroom"]-(ceiling-floor))>.02 or numbers["headroom"]<=2
            or abs(numbers["floor"]-XYZ[2])>.01):
        raise ValueError("underground native floor/ceiling versus raw projection differs")
    return dict(tile=KEY,xyz=XYZ,parent=85944,root_id=712,group_id=1490,instances=479,
                **numbers,vertical_los=True,nav_status="unavailable",not_entry_authorization=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client",type=Path,default=Path("C:/wow/World of Warcraft"))
    args=parser.parse_args()
    if DEST.resolve()!=DEST or set(p.name for p in DEST.iterdir())!={"vmaps","assembler.log"}:
        raise ValueError("unexpected underground native directory")
    raw=verify_raw(RAW,args.client,KEY)
    if (raw["instances"],raw["models"],raw["triangles_unique_models"],raw["dir_bin_sha256"],raw["registry_sha256"])!=(
            479,64,34659,"8b9599e4bd207988cfe201d7e1164043b83de4a427171ae6644b617e07d63a43",
            "c6e615c7061d0fb06f5163a9ffcae5e8a3da549045c61a22bf2d60c7b5804af0"):
        raise ValueError("sixth raw identity differs")
    vmaps=files(DEST/"vmaps",66)
    if (len(vmaps)!=66 or sum(v[0] for v in vmaps.values())!=1528587
            or vmaps.get("000.vmtree")!=(9009,"812ab983c32a099358d88a89325f031a6296a81876d643416a5a4d17ad0f9e0e")
            or vmaps.get("000_28_28.vmtile")!=(41206,"4ce7b7ae57245889b75d48806dea030d35bbdc30223e14fd52aa50a50eec0bb8")):
        raise ValueError("sixth native VMAP identity differs")
    native=verify_native(RAW,DEST/"vmaps")
    if native["tile"]!=KEY or native["instances"]!=479 or len(native["models"])!=64:
        raise ValueError("sixth native model/instance coverage differs")
    tile=manifest_tiles((BASE/"map-inventory-71619-v1.tsv").read_bytes(),(KEY,))[KEY]
    surface=source_sample(probe(args.client,tile,"--wmo-candidate-bounds"),tile)
    if surface["area"]!=154 or surface["hole"] or abs(surface["height"]-138.553)>.002:
        raise ValueError("sixth source surface differs")
    cmd=[str(NATIVE),"--underground-entry-point-0-28-28",str(DEST),*map(str,XYZ)]
    run=subprocess.run(cmd,cwd=ROOT,capture_output=True,text=True,check=True,timeout=60)
    result=parse_result(run.stdout,raw["raw_projection"])
    for bad in ([*cmd[:3],"nan","0","0"],[*cmd[:3],str(XYZ[0]+1),str(XYZ[1]),str(XYZ[2])],
                [*cmd[:3],str(XYZ[0]),str(XYZ[1]),str(surface["height"])],
                [*cmd[:2],str(BASE/"start-collision-1-30-12-native"),*cmd[3:]]):
        denied=subprocess.run(bad,cwd=ROOT,capture_output=True,timeout=15)
        if not denied.returncode:
            raise ValueError("incorrect underground candidate/root accepted")
    if files(DEST/"vmaps",66)!=vmaps:
        raise ValueError("underground artifact changed")
    print(json.dumps(dict(result,source_surface=surface,source_surface_delta=surface["height"]-XYZ[2]),sort_keys=True))


if __name__=="__main__":
    main()
