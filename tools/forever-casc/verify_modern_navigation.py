#!/usr/bin/env python3
"""Verify exact fourth/fifth experimental modern MMAP and bounded Detour candidates."""
import argparse
import hashlib
import json
import math
import struct
import subprocess
from pathlib import Path

from run_map_batch import BASE, ROOT, NATIVE, PROBE, source_sample
from verify_entry_collision import files
from verify_modern_entry_collision import KEY, XYZ, IDENTITY, MODERN, MODERN_HASH, DEST, parse_result, fifth_wmo_results
from verify_dry_collision_tile import FIFTH_TILE
from verify_modern_terrain import CANDIDATES
from verify_modern_terrain import parse, sample
from verify_start_liquid import world_to_cell, read_sidecar
from verify_liquid_query import squares, expected_layers
from verify_object_inventory import manifest_tiles, tokens
from verify_start_candidates import float32

NAV = BASE / "start-collision-1-39-33-modern-mmap"
HASHES = {
    "001.mmap": (28,"81e34d4242f168a4003b1316801870f0f0f49dbc1d5d696ed0b016205373787e"),
    "0013339.mmtile": (1184068,"7434bf72c63c4a55d920f4f5f36fa415aaf49d8bd1fc8e6d669a65e6b8dfa569"),
}
FIFTH_HASHES = {
    "001.mmap": (28,"237fbfc671e692043b28bbbc3dfecc261e42be1a40f2f8ce27430d2e1652dcb7"),
    "0011230.mmtile": (1130660,"1eeecef9f4a770b698a6a51b61b4f65b375fc4a42a052e21437bcb6bbd6e29b7"),
}
STATIC = {"map","tile_x","tile_y","world_x","world_y","saved_z","terrain_height","area","hole",
          "liquid_layers","static_hit","static_height","vertical_los","not_entry_authorization"}
NAV_FIELDS = {"mmap_tiles","polygons","ground","water","nav_found","nearest_world","nav_distance",
              "nav_near_candidate","path_found","path_polygons","path_points","path_end_source","path_end_world"}


def inspect_headers(root, key=KEY):
    params=struct.unpack("<5f2I",(root/f"mmaps/{key[0]:03}.mmap").read_bytes())
    data=(root/f"mmaps/{key[0]:03}{key[2]:02}{key[1]:02}.mmtile").read_bytes()
    hdr=struct.unpack_from("<IIIIB3x f3B1x III ffff",data)
    if (hdr[:5]!=(0x4D4D4150,7,20,len(data)-56,1) or hdr[5:12]!=(60.,2,6,6,2000,80,25)
            or not all(math.isfinite(x) for x in params[:5]) or params[5]!=1
            or any(abs(p-533.3333)>.001 for p in params[3:5])):
        raise ValueError("modern mmap headers differ")
    dt=struct.unpack_from("<9i",data,56)
    if dt[:6]!=(0x444e4156,7,0,0,0,0) or dt[6]<=0 or dt[7]<=0:
        raise ValueError("modern Detour header differs")
    return dict(polygons=dt[6],verts=dt[7],recast=list(hdr[5:]),uses_liquids=True)


def vec(value):
    v=tuple(float(x) for x in value.split(","))
    if len(v)!=3 or not all(map(math.isfinite,v)):
        raise ValueError("invalid native projection")
    return v


def parse_nav(output, expected, layers, end, polygons, key=KEY, xyz=XYZ):
    lines=[line for line in output.splitlines() if line.startswith("modern_nav_entry_point_probed=true ")]
    if len(lines)!=1:
        raise ValueError("missing modern navigation evidence")
    fields=tokens(lines[0])
    if set(fields)!=STATIC|NAV_FIELDS|{"modern_nav_entry_point_probed"}:
        raise ValueError("unexpected modern navigation evidence fields")
    # Independently validate the static subset using the existing static-only parser.
    static="modern_entry_point_probed=true nav_status=unavailable "+" ".join(f"{k}={fields[k]}" for k in STATIC)
    result=parse_result(static,xyz,expected,layers,key)
    count,ground,water=map(int,(fields["polygons"],fields["ground"],fields["water"]))
    if (fields["mmap_tiles"]!="1" or count!=polygons or ground<=0 or water<=0 or ground+water!=count
            or fields["nav_found"]!="1" or fields["nav_near_candidate"]!="1" or fields["path_found"]!="1"):
        raise ValueError("modern navigation geometry or path not verified")
    nearest=vec(fields["nearest_world"])
    dist=float(fields["nav_distance"])
    end_src=vec(fields["path_end_source"])
    end_world=vec(fields["path_end_world"])
    pp,pn=int(fields["path_polygons"]),int(fields["path_points"])
    if (not math.isfinite(dist) or abs(math.dist(nearest,xyz)-dist)>.01 or not 0<=dist<=5
            or any(abs(a-b)>.002 for a,b in zip(end_src,end)) or math.dist(end_world,end_src)>5
            or not 1<=pp<=256 or not 2<=pn<=256):
        raise ValueError("modern navigation spatial evidence differs")
    return dict(result,nav_status="verified_local",mmap_tiles=1,polygons=count,ground=ground,water=water,
                nearest_world=nearest,nav_distance=dist,path_polygons=pp,path_points=pn,
                path_end_source=end_src,path_end_world=end_world)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client",type=Path,default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--fifth-tile",action="store_true")
    args=parser.parse_args()
    key=FIFTH_TILE if args.fifth_tile else KEY
    xyz=(*CANDIDATES[key],1326.4100341796875) if args.fifth_tile else XYZ
    identity=(*key,782779,784305) if args.fifth_tile else IDENTITY
    nav=BASE/"start-collision-1-30-12-modern-mmap" if args.fifth_tile else NAV
    dest=BASE/"start-collision-1-30-12-native" if args.fifth_tile else DEST
    modern=BASE/"modern-1-30-12.mterrain" if args.fifth_tile else MODERN
    modern_hash="25fe91c2903ed4538378874a2b8f6992f05d8d33ed9c49701fa1cc94b9a63190" if args.fifth_tile else MODERN_HASH
    hashes=FIFTH_HASHES if args.fifth_tile else HASHES
    count=97 if args.fifth_tile else 164
    if nav.resolve()!=nav or set(p.name for p in nav.iterdir())!={"vmaps","mmaps",modern.name,
                                                                 "modern-mmaps.yaml","mmap-probe.conf"}:
        raise ValueError("unexpected modern navigation directory")
    original=modern.read_bytes()
    if hashlib.sha256(original).hexdigest()!=modern_hash or (nav/modern.name).read_bytes()!=original:
        raise ValueError("modern source copy differs")
    vmaps=files(nav/"vmaps",count)
    if len(vmaps)!=count or vmaps!=files(dest/"vmaps",count) or files(nav/"mmaps",2)!=hashes:
        raise ValueError("modern native artifact identity differs")
    headers=inspect_headers(nav,key)
    cells,_,liquid=parse(original,identity)
    if liquid!=read_sidecar(BASE/f"layered-1-{key[1]}-{key[2]}.mliq2",key):
        raise ValueError("modern liquid differs")
    covered=squares(liquid,identity)
    cell,col,row=world_to_cell(*xyz[:2],*key[1:])
    expected=sample(cells,cell,col,row)
    layers=expected_layers(covered,cell,col,row)
    endx,endy=float32(xyz[0]+4),float32(xyz[1]+3)
    endcell,endcol,endrow=world_to_cell(endx,endy,*key[1:])
    end_sample=sample(cells,endcell,endcol,endrow)
    if end_sample["hole"] or expected_layers(covered,endcell,endcol,endrow):
        raise ValueError("bounded target terrain unavailable")
    end=(endx,endy,end_sample["height"])
    tile=manifest_tiles((BASE/"map-inventory-71619-v1.tsv").read_bytes(),(key,))[key]
    src=[]
    for test in (xyz,end):
        run=subprocess.run([str(PROBE),str(args.client),"1349477",*map(str,key),*map(str,test[:2])],
                           cwd=ROOT,capture_output=True,text=True,errors="replace",timeout=90)
        if run.returncode not in (0,3) or len(run.stdout)>2*1024**2:
            raise ValueError("source terrain query failed")
        src.append(source_sample(run.stdout,tile))
    for source,want in zip(src,(expected,end_sample)):
        if source["area"]!=want["area"] or source["hole"]!=want["hole"] or abs(source["height"]-want["height"])>.05:
            raise ValueError("source terrain differs")
    cmd=[str(NATIVE),f"--modern-nav-entry-point-1-{key[1]}-{key[2]}",str(nav),*map(str,xyz)]
    actual=subprocess.run(cmd,cwd=ROOT,capture_output=True,text=True,check=True,timeout=60)
    report=parse_nav(actual.stdout,expected,layers,end,headers["polygons"],key,xyz)
    if args.fifth_tile:
        report["wmo_liquid_queries"]=fifth_wmo_results(actual.stdout,BASE/"start-collision-1-30-12-raw")
        if (report["ground"],report["water"],headers["verts"])!=(5610,61,9709):
            raise ValueError("fifth native exact polygon classification differs")
        denied=subprocess.run([*cmd[:3],str(xyz[0]+1),str(xyz[1]),str(xyz[2])],cwd=ROOT,capture_output=True,timeout=15)
        if denied.returncode==0:
            raise ValueError("unapproved fifth coordinate accepted")
    for bad in ([*cmd[:3],"nan","0","0"],[*cmd[:3],"0","0","0"],
                [*cmd[:2],str(dest),*cmd[3:]],
                [str(NATIVE),f"--modern-entry-point-1-{key[1]}-{key[2]}",str(nav),*cmd[3:]]):
        denied=subprocess.run(bad,cwd=ROOT,capture_output=True,timeout=15)
        if denied.returncode==0:
            raise ValueError("invalid modern navigation candidate accepted")
    if files(nav/"mmaps",2)!=hashes or files(nav/"vmaps",count)!=vmaps or (nav/modern.name).read_bytes()!=original:
        raise ValueError("experimental artifact changed")
    print(json.dumps(dict(report,headers=headers,source=src),sort_keys=True))


if __name__=="__main__":
    main()
