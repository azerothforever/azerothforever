#!/usr/bin/env python3
"""Read-only sixth candidate WMO AABB evidence, not collision or entry authorization."""
import argparse
import json
import math
from pathlib import Path
import re
import subprocess

from run_map_batch import BASE, ROOT, PROBE, source_sample
from verify_collision_plan import parse as parse_plan, rows, GROUP_KEYS
from verify_object_inventory import manifest_tiles, parse as parse_objects, tokens, one
from verify_start_candidates import float32
from verify_wmo_closure import closure

KEY=(0,28,28)
IDENTITY=(775971,777127,777128,777129)
XYZ=tuple(map(float32,(1676.71,1678.31,121.67)))
PARENTS={85944:110650,97833:106800,140627:106695,70052623:111551,70052625:106803}
PARENT_FIELDS={"sixth_wmo_parent","root","root_id","root_flags","group_count","declared_defs","set",
               "flags","scale","position","rotation","lower","upper"}
GROUP_FIELDS={"sixth_wmo_group","root","parent","group_id","flags","flags2","skipped","has_liquid",
              "vertices","bsp","lower","upper"}


def vec(text):
    values=tuple(float(x) for x in text.split(","))
    if len(values)!=3 or not all(map(math.isfinite,values)):
        raise ValueError("invalid source vector")
    return values


def inside(point, lower, upper):
    if any(lo>hi for lo,hi in zip(lower,upper)):
        raise ValueError("inverted source bounds")
    return all(lo<=v<=hi for v,lo,hi in zip(point,lower,upper))


def internal(xyz):
    mid=float32(32*float32(533.33333))
    return (float32(mid-xyz[0]),float32(mid-xyz[1]),xyz[2])


def local_point(point, position, rotation, scale):
    if not math.isfinite(scale) or scale<=0:
        raise ValueError("invalid WMO scale")
    x,y,z=((a-b)/scale for a,b in zip(point,position))
    pitch,yaw,roll=map(math.radians,rotation)
    # Invert Rz(yaw) Ry(pitch) Rx(roll), matching ModelInstance's ZYX convention.
    x,y=math.cos(yaw)*x+math.sin(yaw)*y,-math.sin(yaw)*x+math.cos(yaw)*y
    x,z=math.cos(pitch)*x-math.sin(pitch)*z,math.sin(pitch)*x+math.cos(pitch)*z
    y,z=math.cos(roll)*y+math.sin(roll)*z,-math.sin(roll)*y+math.cos(roll)*z
    return x,y,z


def parse_bounds(output):
    parent_rows={}
    group_rows={}
    for line in output.splitlines():
        parent=line.startswith("sixth_wmo_parent=")
        if not parent and not line.startswith("sixth_wmo_group="):
            continue
        fields=tokens(line)
        expected=PARENT_FIELDS if parent else GROUP_FIELDS
        if set(fields)!=expected:
            raise ValueError("unexpected WMO evidence fields")
        data={k:(vec(v) if k in {"position","rotation","lower","upper"} else int(v)) for k,v in fields.items()}
        inside((0,0,0),data["lower"],data["upper"])
        key=data["sixth_wmo_parent" if parent else "sixth_wmo_group"]
        target=parent_rows if parent else group_rows
        if key<=0 or key in target:
            raise ValueError("invalid/duplicate WMO source identity")
        target[key]=data
    summary=one(output,"sixth_wmo_bounds_inventory=")
    if (set(summary)!={"sixth_wmo_bounds_inventory","parents","groups","source_bytes","complete_vmap",
                        "not_entry_authorization"} or summary["sixth_wmo_bounds_inventory"]!="1" or
            summary["parents"]!="5" or summary["groups"]!="27" or summary["complete_vmap"]!="false"
            or summary["not_entry_authorization"]!="true" or not 0<int(summary["source_bytes"])<=512*1024**2):
        raise ValueError("WMO bounds inventory summary differs")
    if {p:v["root"] for p,v in parent_rows.items()}!=PARENTS or len(group_rows)!=27:
        raise ValueError("WMO source count/identity differs")
    for p,parent in parent_rows.items():
        if (parent["flags"],parent["scale"])!=(12,1024) or parent["root_id"]<=0 or parent["group_count"]!=sum(
                v["parent"]==p for v in group_rows.values()):
            raise ValueError("WMO parent flags/count differ")
    for row in group_rows.values():
        if (row["parent"] not in parent_rows or PARENTS[row["parent"]]!=row["root"] or row["flags2"] or
                row["skipped"] or row["has_liquid"] or row["vertices"]<=0 or row["bsp"]<=0):
            raise ValueError("unexpected sixth WMO group")
    return parent_rows,group_rows,int(summary["source_bytes"])


def candidates(parent_rows,group_rows):
    point=internal(XYZ)
    result=[]
    for pid,p in sorted(parent_rows.items()):
        local=local_point(point,p["position"],p["rotation"],p["scale"]/1024)
        contained=inside(point,p["lower"],p["upper"])
        groups=[gid for gid,g in sorted(group_rows.items()) if g["parent"]==pid and inside(local,g["lower"],g["upper"])]
        result.append(dict(parent=pid,root=p["root"],inside_parent=contained,local_point=local,
                           local_groups=groups,bounds=[p["lower"],p["upper"]]))
    return result


def probe(client,tile,mode):
    # The general batch probe deliberately samples the tile center, not this actual saved candidate.
    p=subprocess.run([str(PROBE),str(client),"1349477",*map(str,KEY),*map(str,XYZ[:2]),mode],
                     cwd=ROOT,capture_output=True,text=True,errors="replace",timeout=180)
    if p.returncode not in (0,3) or len(p.stdout)>2*1024**2:
        raise ValueError(f"sixth source probe failed: {p.stderr[:500]}")
    source_sample(p.stdout,tile)
    return p.stdout


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client",type=Path,default=Path("C:/wow/World of Warcraft"))
    args=parser.parse_args()
    sql=(ROOT/"data/sql/base/db_world/playercreateinfo.sql").read_text(encoding="utf-8")
    legacy=re.findall(r"^\(5,(\d+),0,85,([^,]+),([^,]+),([^,]+),[^)]+\),?$",sql,re.M)
    # The original SQL ends each row with a comma; tolerate none, not changed coordinates.
    if {int(r[0]) for r in legacy}!={1,4,5,8,9} or len(legacy)!=5 or any(
            tuple(map(float32,r[1:]))!=XYZ for r in legacy):
        raise ValueError("legacy race5 SQL evidence differs")
    tile=manifest_tiles((BASE/"map-inventory-71619-v1.tsv").read_bytes(),(KEY,))[KEY]
    if tuple(tile[k] for k in ("wdt_id","root_adt","obj0_adt","obj1_adt"))!=IDENTITY:
        raise ValueError("sixth source identity differs")
    objects=parse_objects(probe(args.client,tile,"--object-inventory"),tile)
    plan_output=probe(args.client,tile,"--collision-plan")
    plan=parse_plan(plan_output,objects)
    proof=closure(plan_output,objects)
    source=source_sample(plan_output,tile)
    if (source["area"]!=154 or source["hole"] or abs(source["height"]-138.553)>.002 or
            (plan["bytes"],plan["direct"],plan["direct_collision"],plan["selected"],
             plan["selected_collision"],plan["model_union"],plan["blocked_parents"])!=(2705782,642,370,276,104,102,1)):
        raise ValueError("sixth source height/collision plan differs")
    parent_rows,group_rows,size=parse_bounds(probe(args.client,tile,"--wmo-candidate-bounds"))
    parent_plan={r["collision_plan_parent"]:r for r in plan["parents_detail"]}
    root_plan={r["collision_plan_root"]:r for r in plan["roots_detail"]}
    seen=rows(plan_output,"collision_plan_group",GROUP_KEYS)
    if set(seen)!=set(group_rows):
        raise ValueError("sixth model group coverage differs")
    for pid,p in parent_rows.items():
        pl,root=parent_plan[pid],root_plan[p["root"]]
        if ((p["root"],p["set"],p["flags"],p["scale"])!=(pl["root"],pl["set"],pl["parent_flags"],pl["scale"])
                or (p["group_count"],p["declared_defs"])!=(root["groups"],root["declared_defs"])
                or p["root_flags"]!=objects["roots"][p["root"]]["root_flags"]):
            raise ValueError("sixth WMO parent/root source differs")
    for gid,g in group_rows.items():
        r=seen[gid]
        if tuple(g[k] for k in ("root","flags","flags2","has_liquid","bsp"))!=tuple(
                r[k] for k in ("root","flags","flags2","has_liquid","bsp")) or g["skipped"]!=r["skip"]:
            raise ValueError("sixth WMO group plan differs")
    result=candidates(parent_rows,group_rows)
    if (size!=1874150 or {r["parent"]:r["local_groups"] for r in result if r["inside_parent"]}!={85944:[110655]}
            or any(r["local_groups"] for r in result if not r["inside_parent"])
            or not all(r["reference_closure_verified"] for r in proof["roots"])
            or {r["root"]:r["missing_declared"] for r in proof["roots"] if r["missing_declared"]}!={106695:20}):
        raise ValueError("sixth exact WMO bounds or actual reference coverage differs")
    print(json.dumps(dict(xyz=XYZ,internal=internal(XYZ),source=source,source_height_delta=source["height"]-XYZ[2],
                          source_bytes=size,candidates=result,closure=proof,
                          complete_vmap=False,not_entry_authorization=True),sort_keys=True))


if __name__=="__main__":
    main()
