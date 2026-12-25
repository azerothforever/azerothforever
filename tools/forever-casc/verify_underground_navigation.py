#!/usr/bin/env python3
"""Verify the sixth dry Detour navigation against actual underground WMO collision."""
import argparse
import hashlib
import json
import math
import subprocess
from pathlib import Path

from run_map_batch import BASE, ROOT, NATIVE, source_sample
from verify_dry_collision_tile import verify as verify_raw, vertical_mesh_hits
from verify_entry_collision import files
from verify_modern_navigation import inspect_headers, vec
from verify_modern_terrain import parse, sample, DRY_IDENTITY
from verify_object_inventory import tokens, one, manifest_tiles
from verify_sixth_wmo_bounds import KEY, XYZ, internal, local_point, probe
from verify_start_candidates import float32
from verify_start_liquid import world_to_cell
from verify_underground_entry_collision import parse_result as parse_static, RAW, DEST
from verify_vmap_mixed import read_raw, verify as verify_native
from verify_vmap_wmo import raw_model

NAV=BASE/"start-collision-0-28-28-modern-mmap"
MODERN=BASE/"modern-0-28-28.mterrain"
HASHES={
    "000.mmap": (28,"0e90547d0fec138d3299b9f7b27b085eae0541bb2ea48b5a9e4edb7812984f07"),
    "0002828.mmtile": (1010440,"68af211c4c532865c072a7fed76212e9154505bccc2c2b5eefe6c4e10914a60c"),
}
TARGET=(float32(XYZ[0]-4),float32(XYZ[1]+3))


def target_projection(raw):
    _,placements,_=read_raw(raw)
    fields,name,_=placements[85944]
    if fields[-4:]!=(0.,.5,0.,1.):
        raise ValueError("unexpected underground target WMO transform")
    root,groups=raw_model(raw/name)
    group=next(g for g in groups if g[1]==1490)
    point=local_point(internal((*TARGET,XYZ[2])),fields[3:6],fields[6:9],fields[-1])
    hits=[(i,z+fields[5]) for i,z in vertical_mesh_hits(group,point)]
    if root!=712 or [i for i,_ in hits]!=[1721,2450,2803] or any(
            abs(z-h)>.001 for (_,z),h in zip(hits,(120.718853,132.038927,120.718853))):
        raise ValueError("actual raw underground target projection differs")
    return hits


def parse_navigation(output,source_projection,target_hits,polygons,surface):
    result=parse_static(output,source_projection)
    t=one(output,"underground_target_probed=")
    if set(t)!={"underground_target_probed","world_x","world_y","floor","ceiling","parent","root_id","group_id","vertical_los"}:
        raise ValueError("unexpected underground target fields")
    if (t["underground_target_probed"]!="true" or tuple(float32(t[k]) for k in ("world_x","world_y"))!=TARGET
            or (t["parent"],t["root_id"],t["group_id"],t["vertical_los"])!=("85944","712","1490","1")):
        raise ValueError("underground target geometry differs")
    target_floor,target_ceiling=float(t["floor"]),float(t["ceiling"])
    if (not all(map(math.isfinite,(target_floor,target_ceiling))) or
            abs(target_floor-min(z for _,z in target_hits))>.01 or abs(target_ceiling-max(z for _,z in target_hits))>.01):
        raise ValueError("underground target actual floor/ceiling differs")
    surf=one(output,"underground_mtr2_surface=")
    if (set(surf)!={"underground_mtr2_surface","area","hole","liquid_layers"} or
            not math.isfinite(float(surf["underground_mtr2_surface"])) or
            abs(float(surf["underground_mtr2_surface"])-surface)>.002 or
            (surf["area"],surf["hole"],surf["liquid_layers"])!=("154","0","0")):
        raise ValueError("underground source MTR2 surface differs")
    n=one(output,"underground_nav_probed=")
    if set(n)!={"underground_nav_probed","map","tile_x","tile_y","mmap_tiles","polygons","ground","water",
                "start_found","target_found","near_floor","start_world","target_world","start_distance",
                "target_distance","path_found","path_polygons","path_points","not_entry_authorization"}:
        raise ValueError("unexpected underground Detour evidence fields")
    if ((n["underground_nav_probed"],n["map"],n["tile_x"],n["tile_y"],n["mmap_tiles"],n["water"],
            n["start_found"],n["target_found"],n["near_floor"],n["path_found"],n["not_entry_authorization"])
            !=("true","0","28","28","1","0","1","1","1","1","true") or
            int(n["polygons"])!=polygons or int(n["ground"])!=polygons):
        raise ValueError("underground dry navigation or route differs")
    start,end=vec(n["start_world"]),vec(n["target_world"])
    sd,ed=float(n["start_distance"]),float(n["target_distance"])
    pp,pn=int(n["path_polygons"]),int(n["path_points"])
    for projected, floor, xy, distance in ((start,result["floor"],XYZ[:2],sd),(end,target_floor,TARGET,ed)):
        if (not math.isfinite(distance) or not 0<=distance<=2 or abs(projected[2]-floor)>1.5 or
                abs(math.dist(projected,(*xy,floor))-distance)>.01):
            raise ValueError("underground projected position is not on the local floor")
    if not 1<=pp<=256 or not 2<=pn<=256:
        raise ValueError("underground path counts differ")
    return dict(result,nav_status="verified_local",mmap_tiles=1,polygons=polygons,ground=polygons,water=0,
                source_surface=surface,native_surface=float(surf["underground_mtr2_surface"]),target_floor=target_floor,target_ceiling=target_ceiling,
                target_xy=TARGET,target_raw_floor=min(z for _,z in target_hits),
                target_raw_ceiling=max(z for _,z in target_hits),target_vertical_los=True,
                start_world=start,target_world=end,start_distance=sd,target_distance=ed,
                path_polygons=pp,path_points=pn)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client",type=Path,default=Path("C:/wow/World of Warcraft"))
    args=parser.parse_args()
    if NAV.resolve()!=NAV or set(p.name for p in NAV.iterdir())!={"vmaps","mmaps",MODERN.name,
                                                                "modern-mmaps.yaml","mmap-probe.conf"}:
        raise ValueError("unexpected underground MMAP root")
    data=MODERN.read_bytes()
    if len(data)!=152616 or hashlib.sha256(data).hexdigest()!="08ab5d581aac6314a202502e7edf6de1cedb8d8d5057278b1225ac1d0a31b562" or (NAV/MODERN.name).read_bytes()!=data:
        raise ValueError("underground dry MTR2 identity differs")
    cells,flight,liquid=parse(data,DRY_IDENTITY)
    if flight or liquid:
        raise ValueError("underground dry MTR2 unexpectedly wet")
    cell,col,row=world_to_cell(*XYZ[:2],*KEY[1:])
    surface=sample(cells,cell,col,row)
    if surface["area"]!=154 or surface["hole"]:
        raise ValueError("underground source terrain sample differs")
    vmaps=files(NAV/"vmaps",66)
    if (len(vmaps)!=66 or vmaps!=files(DEST/"vmaps",66) or
            vmaps.get("000.vmtree")!=(9009,"812ab983c32a099358d88a89325f031a6296a81876d643416a5a4d17ad0f9e0e") or
            vmaps.get("000_28_28.vmtile")!=(41206,"4ce7b7ae57245889b75d48806dea030d35bbdc30223e14fd52aa50a50eec0bb8") or
            files(NAV/"mmaps",2)!=HASHES):
        raise ValueError("underground MMAP/VMAP source copy differs")
    header=inspect_headers(NAV,KEY)
    if header["polygons"]!=4938 or header["verts"]!=8138:
        raise ValueError("underground Detour mesh header differs")
    raw=verify_raw(RAW,args.client,KEY)
    native=verify_native(RAW,NAV/"vmaps")
    if (raw["instances"],raw["models"],native["instances"],len(native["models"]))!=(479,64,479,64):
        raise ValueError("underground actual native coverage differs")
    tile=manifest_tiles((BASE/"map-inventory-71619-v1.tsv").read_bytes(),(KEY,))[KEY]
    src=source_sample(probe(args.client,tile,"--wmo-candidate-bounds"),tile)
    if src["area"]!=surface["area"] or src["hole"]!=surface["hole"] or abs(src["height"]-surface["height"])>.05:
        raise ValueError("underground source terrain differs from MTR2")
    cmd=[str(NATIVE),"--underground-nav-entry-point-0-28-28",str(NAV),*map(str,XYZ)]
    actual=subprocess.run(cmd,cwd=ROOT,capture_output=True,text=True,check=True,timeout=60)
    result=parse_navigation(actual.stdout,raw["raw_projection"],target_projection(RAW),header["polygons"],surface["height"])
    for bad in ([*cmd[:3],"nan","0","0"],[*cmd[:3],str(XYZ[0]),str(XYZ[1]),str(surface["height"])],
                [*cmd[:3],str(TARGET[0]),str(TARGET[1]),str(XYZ[2])],[*cmd[:2],str(DEST),*cmd[3:]],
                [str(NATIVE),"--underground-entry-point-0-28-28",str(NAV),*cmd[3:]]):
        denied=subprocess.run(bad,cwd=ROOT,capture_output=True,timeout=15)
        if denied.returncode==0:
            raise ValueError("unverified underground navigation input accepted")
    if files(NAV/"vmaps",66)!=vmaps or files(NAV/"mmaps",2)!=HASHES or (NAV/MODERN.name).read_bytes()!=data:
        raise ValueError("underground navigation input/output changed")
    print(json.dumps(dict(result,headers=header,source=src,raw_projection=raw["raw_projection"]),sort_keys=True))


if __name__=="__main__":
    main()
