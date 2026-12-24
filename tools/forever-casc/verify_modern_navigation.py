#!/usr/bin/env python3
"""Verify exact fourth experimental modern MMAP and bounded native Detour candidate."""
import argparse
import hashlib
import json
import math
import struct
import subprocess
from pathlib import Path

from run_map_batch import BASE, ROOT, NATIVE, PROBE, source_sample
from verify_entry_collision import files
from verify_modern_entry_collision import KEY, XYZ, IDENTITY, MODERN, MODERN_HASH, DEST, parse_result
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
STATIC = {"map","tile_x","tile_y","world_x","world_y","saved_z","terrain_height","area","hole",
          "liquid_layers","static_hit","static_height","vertical_los","not_entry_authorization"}
NAV_FIELDS = {"mmap_tiles","polygons","ground","water","nav_found","nearest_world","nav_distance",
              "nav_near_candidate","path_found","path_polygons","path_points","path_end_source","path_end_world"}


def inspect_headers(root):
    params=struct.unpack("<5f2I",(root/"mmaps/001.mmap").read_bytes())
    data=(root/"mmaps/0013339.mmtile").read_bytes()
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


def parse_nav(output, expected, layers, end, polygons):
    lines=[line for line in output.splitlines() if line.startswith("modern_nav_entry_point_probed=true ")]
    if len(lines)!=1:
        raise ValueError("missing modern navigation evidence")
    fields=tokens(lines[0])
    if set(fields)!=STATIC|NAV_FIELDS|{"modern_nav_entry_point_probed"}:
        raise ValueError("unexpected modern navigation evidence fields")
    # Independently validate the static subset using the existing static-only parser.
    static="modern_entry_point_probed=true nav_status=unavailable "+" ".join(f"{k}={fields[k]}" for k in STATIC)
    result=parse_result(static,XYZ,expected,layers)
    count,ground,water=map(int,(fields["polygons"],fields["ground"],fields["water"]))
    if (fields["mmap_tiles"]!="1" or count!=polygons or ground<=0 or water<=0 or ground+water!=count
            or fields["nav_found"]!="1" or fields["nav_near_candidate"]!="1" or fields["path_found"]!="1"):
        raise ValueError("modern navigation geometry or path not verified")
    nearest=vec(fields["nearest_world"])
    dist=float(fields["nav_distance"])
    end_src=vec(fields["path_end_source"])
    end_world=vec(fields["path_end_world"])
    pp,pn=int(fields["path_polygons"]),int(fields["path_points"])
    if (not math.isfinite(dist) or abs(math.dist(nearest,XYZ)-dist)>.01 or not 0<=dist<=5
            or any(abs(a-b)>.002 for a,b in zip(end_src,end)) or math.dist(end_world,end_src)>5
            or not 1<=pp<=256 or not 2<=pn<=256):
        raise ValueError("modern navigation spatial evidence differs")
    return dict(result,nav_status="verified_local",mmap_tiles=1,polygons=count,ground=ground,water=water,
                nearest_world=nearest,nav_distance=dist,path_polygons=pp,path_points=pn,
                path_end_source=end_src,path_end_world=end_world)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client",type=Path,default=Path("C:/wow/World of Warcraft"))
    args=parser.parse_args()
    if NAV.resolve()!=NAV or set(p.name for p in NAV.iterdir())!={"vmaps","mmaps",MODERN.name,
                                                                 "modern-mmaps.yaml","mmap-probe.conf"}:
        raise ValueError("unexpected modern navigation directory")
    original=MODERN.read_bytes()
    if hashlib.sha256(original).hexdigest()!=MODERN_HASH or (NAV/MODERN.name).read_bytes()!=original:
        raise ValueError("modern source copy differs")
    vmaps=files(NAV/"vmaps",164)
    if vmaps!=files(DEST/"vmaps",164) or files(NAV/"mmaps",2)!=HASHES:
        raise ValueError("modern native artifact identity differs")
    headers=inspect_headers(NAV)
    cells,_,liquid=parse(original,IDENTITY)
    if liquid!=read_sidecar(BASE/"layered-1-39-33.mliq2",KEY):
        raise ValueError("modern liquid differs")
    covered=squares(liquid,IDENTITY)
    cell,col,row=world_to_cell(*XYZ[:2],*KEY[1:])
    expected=sample(cells,cell,col,row)
    layers=expected_layers(covered,cell,col,row)
    endx,endy=float32(XYZ[0]+4),float32(XYZ[1]+3)
    endcell,endcol,endrow=world_to_cell(endx,endy,*KEY[1:])
    end_sample=sample(cells,endcell,endcol,endrow)
    if end_sample["hole"] or expected_layers(covered,endcell,endcol,endrow):
        raise ValueError("bounded target terrain unavailable")
    end=(endx,endy,end_sample["height"])
    tile=manifest_tiles((BASE/"map-inventory-71619-v1.tsv").read_bytes(),(KEY,))[KEY]
    src=[]
    for test in (XYZ,end):
        run=subprocess.run([str(PROBE),str(args.client),"1349477",*map(str,KEY),*map(str,test[:2])],
                           cwd=ROOT,capture_output=True,text=True,errors="replace",timeout=90)
        if run.returncode not in (0,3) or len(run.stdout)>2*1024**2:
            raise ValueError("source terrain query failed")
        src.append(source_sample(run.stdout,tile))
    for source,want in zip(src,(expected,end_sample)):
        if source["area"]!=want["area"] or source["hole"]!=want["hole"] or abs(source["height"]-want["height"])>.05:
            raise ValueError("source terrain differs")
    cmd=[str(NATIVE),"--modern-nav-entry-point-1-39-33",str(NAV),*map(str,XYZ)]
    actual=subprocess.run(cmd,cwd=ROOT,capture_output=True,text=True,check=True,timeout=60)
    report=parse_nav(actual.stdout,expected,layers,end,headers["polygons"])
    for bad in ([*cmd[:3],"nan","0","0"],[*cmd[:3],"0","0","0"],
                [*cmd[:2],str(DEST),*cmd[3:]],
                [str(NATIVE),"--modern-entry-point-1-39-33",str(NAV),*cmd[3:]]):
        denied=subprocess.run(bad,cwd=ROOT,capture_output=True,timeout=15)
        if denied.returncode==0:
            raise ValueError("invalid modern navigation candidate accepted")
    if files(NAV/"mmaps",2)!=HASHES or files(NAV/"vmaps",164)!=vmaps or (NAV/MODERN.name).read_bytes()!=original:
        raise ValueError("experimental artifact changed")
    print(json.dumps(dict(report,headers=headers,source=src),sort_keys=True))


if __name__=="__main__":
    main()
