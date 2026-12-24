#!/usr/bin/env python3
"""Read-only independent verification of the exact closure-bound raw tile output."""
import argparse
import collections
import hashlib
import json
import math
import struct
from pathlib import Path

from run_map_batch import BASE
from verify_collision_plan import TILE, THIRD_TILE, GROUP_KEYS, MODEL_KEYS, rows, parse as parse_plan, probe
from verify_object_inventory import manifest_tiles, parse as parse_objects, tokens
from verify_vmap_mixed import read_raw
from verify_vmap_wmo import raw_model
from verify_wmo_closure import closure, indices
from merge_vmap_tile import allocate_ids
from verify_legacy_wmo_liquid import KEY as FIFTH_TILE, parse as parse_liquid
from verify_sixth_wmo_bounds import KEY as SIXTH_TILE, XYZ as SIXTH_XYZ, parse_bounds, probe as probe_sixth, candidates
from verify_sixth_wmo_bounds import internal, local_point


PARENTS = {173791: (113164, 2, 3053, 13), 173792: (113174, 1, 324, 0),
           173794: (113167, 1, 416, 0), 173955: (113172, 1, 480, 0),
           340064: (113169, 2, 1739, 15)}
THIRD_PARENTS = {48527: (110345, 13, 18031, 30), 158740: (113862, 6, 13358, 268)}
FOURTH_TILE = (1, 39, 33)
FOURTH_PARENTS = {
    175999: (110985, 7, 9636, 22), 254174: (107917, 2, 1350, 3),
    255168: (111526, 6, 6219, 0), 274287: (112816, 3, 3912, 15),
    350509: (113100, 2, 2039, 31), 451823: (107922, 1, 228, 37),
    451824: (107915, 1, 28, 0), 451825: (107915, 1, 28, 0), 451835: (107915, 1, 28, 0),
    71542185: (113200, 1, 1302, 0), 71542195: (108183, 1, 382, 0),
}
FIFTH_PARENTS = {138950: (111098, 13, 19629, 32), 163142: (112832, 11, 15247, 149)}
SIXTH_PARENTS = {85944: (110650,5,5408,17), 97833: (106800,2,1104,6),
                 140627: (106695,2,4501,0), 70052623: (111551,12,16344,57),
                 70052625: (106803,6,4154,24)}
CAP = 64 * 1024 * 1024


def tile_spec(tile):
    if tile == TILE:
        return PARENTS, 335, 282, 28, 2
    if tile == THIRD_TILE:
        return THIRD_PARENTS, 744, 685, 298, 1
    if tile == FOURTH_TILE:
        return FOURTH_PARENTS, 585, 425, 108, 1
    if tile == FIFTH_TILE:
        return FIFTH_PARENTS, 544, 434, 181, 1
    if tile == SIXTH_TILE:
        return SIXTH_PARENTS, 647, 370, 104, 1
    raise ValueError("unverified collision tile")


def valid_id(value):
    return type(value) is int and 0 < value < 2**32


def validate_registry(registry, tile=TILE):
    parents, reserved_count, direct_count, embedded_count, _ = tile_spec(tile)
    if set(registry) != {"tile", "reserved", "direct", "embedded"} or tuple(registry["tile"]) != tile:
        raise ValueError("registry tile or fields mismatch")
    reserved = registry["reserved"]
    if (len(reserved) != reserved_count or reserved != sorted(set(reserved))
            or not all(map(valid_id, reserved))
            or not set(parents) <= set(reserved)):
        raise ValueError("registry reserved IDs mismatch")
    direct = {}
    for row in registry["direct"]:
        if (set(row) != {"id", "model"} or not all(map(valid_id, row.values()))
                or row["id"] not in reserved or row["id"] in direct or row["id"] in parents):
            raise ValueError("invalid direct registry record")
        direct[row["id"]] = row["model"]
    embedded = {}
    for row in registry["embedded"]:
        if (set(row) != {"parent", "index", "id", "model"} or row["parent"] not in parents
                or not all(valid_id(row[k]) for k in ("parent", "id", "model"))):
            raise ValueError("invalid embedded registry record")
        key = row["parent"], row["index"]
        if key in embedded or type(row["index"]) is not int or not 0 <= row["index"] < 2048:
            raise ValueError("duplicate/invalid embedded source index")
        embedded[key] = row["id"], row["model"]
    if len(direct) != direct_count or len(embedded) != embedded_count:
        raise ValueError("registry instance count mismatch")
    if collections.Counter(parent for parent, _ in embedded) != {
        parent: fields[3] for parent, fields in parents.items() if fields[3]
    }:
        raise ValueError("embedded parent collision counts differ")
    if {k: v[0] for k, v in embedded.items()} != allocate_ids(set(reserved), embedded):
        raise ValueError("non-deterministic local embedded IDs")
    return direct, embedded


def liquid_fingerprint(group):
    """Rebuild the exact MLIQ representable bytes from parsed raw LIQU."""
    info = group[6]
    x, y = info["dimensions"]
    native = group[5]
    data = struct.pack("<4I", x+1, y+1, x, y) + native[8:20] + struct.pack("<H", info["material"]) + native[24:]
    value = 14695981039346656037
    for byte in data:
        value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return value


def verify_fifth_liquids(groups, source, hashes):
    expected = source["groups"]
    if len(groups) != 13 or set(hashes) != set(expected):
        raise ValueError("fifth WMO wet group identity mismatch")
    for gid, group in enumerate(groups, 111106):
        if gid not in expected:
            if group[5] or group[6]:
                raise ValueError("unexpected fifth raw dry-group liquid")
            continue
        info = group[6]
        e = expected[gid]
        if not info or group[0] != e["group_flags"] or info["type"] != 13 or (
            info["dimensions"], info["heights"], info["wet_tiles"]) != (
                tuple(map(int, e["dimensions"].split("x"))), e["heights"], e["wet_tiles"]):
            raise ValueError("fifth raw liquid metadata mismatch")
        flags = group[5][24 + 4*info["heights"]:]
        codes = collections.Counter(flag & 15 for flag in flags)
        high = 0
        for flag in flags:
            high |= flag & 240
        if (",".join(str(codes[i]) for i in range(16)) != e["codes"] or high != e["high_flags"]
                or liquid_fingerprint(group) != hashes[gid]):
            raise ValueError("fifth liquid source flag or height fingerprint mismatch")


def vertical_mesh_hits(group,point):
    """Intersections of a vertical infinite line with the retained collision triangles."""
    floats=struct.unpack_from(f"<{(len(group[3])-4)//4}f",group[3],4)
    vertices=list(zip(floats[::3],floats[1::3],floats[2::3]))
    hits=[]
    for i in range(0,len(group[4]),3):
        a,b,c=[vertices[j] for j in group[4][i:i+3]]
        det=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1])
        if abs(det)<1e-10:
            continue
        u=((b[1]-c[1])*(point[0]-c[0])+(c[0]-b[0])*(point[1]-c[1]))/det
        v=((c[1]-a[1])*(point[0]-c[0])+(a[0]-c[0])*(point[1]-c[1]))/det
        if min(u,v,1-u-v)>=-1e-8:
            h=u*a[2]+v*b[2]+(1-u-v)*c[2]
            if not math.isfinite(h):
                raise ValueError("nonfinite source projection")
            hits.append((i//3,h))
    return hits


def sixth_raw_projection(group,parent):
    # This exact parent is unit scale, yaw only. A vertical line stays vertical in source-local coordinates.
    if parent["scale"]!=1024 or parent["rotation"]!=(0.,.5,0.):
        raise ValueError("sixth projection transform differs")
    point=local_point(internal(SIXTH_XYZ),parent["position"],parent["rotation"],parent["scale"]/1024)
    hits=[(i,h+parent["position"][2]) for i,h in vertical_mesh_hits(group,point)]
    if ([i for i,_ in hits]!=[1694,2431,2879] or any(abs(h-w)>.001 for (_,h),w in zip(
            hits,(121.670416348,128.306157695,121.670416348)))):
        raise ValueError("sixth source raw triangle projection differs")
    return dict(source_group=110655,logical_group=1490,heights=hits,not_native_collision=True)


def verify(raw, client, tile=TILE):
    parents, _, direct_count, embedded_count, blocked = tile_spec(tile)
    if raw.resolve() != raw or raw.parent != BASE.resolve() or not raw.is_dir():
        raise ValueError("unsafe raw verification directory")
    total = 0
    for path in raw.iterdir():
        if (path.resolve() != path or not path.is_file() or path.is_symlink()
                or not (path.name in ("dir_bin", "registry.json") or path.suffix == ".xxx")):
            raise ValueError("unexpected raw verification artifact")
        total += path.stat().st_size
        if total > CAP:
            raise ValueError("raw output exceeds bound")
    registry = json.loads((raw / "registry.json").read_text(encoding="utf-8"))
    direct, embedded = validate_registry(registry, tile)
    raw_tile, placements, types = read_raw(raw)
    if raw_tile != tile or len(placements) != direct_count + len(parents) + embedded_count:
        raise ValueError("raw placement tile/count mismatch")
    expected = {uid: (1, model) for uid, model in direct.items()}
    expected.update({uid: (1, model) for uid, model in embedded.values()})
    expected.update({uid: (4, fields[0]) for uid, fields in parents.items()})
    actual = {uid: (value[0][0], int(value[1][4:12], 16)) for uid, value in placements.items()}
    if actual != expected:
        raise ValueError("raw placement registry/model identity mismatch")
    manifest = BASE / "map-inventory-71619-v1.tsv"
    source = manifest_tiles(manifest.read_bytes(), (tile,))[tile]
    objects = parse_objects(probe(client, source, "--object-inventory"), source)
    output = probe(client, source, "--collision-plan")
    plan = parse_plan(output, objects)
    proof = closure(output, objects)
    if plan["blocked_parents"] != blocked or (tile != FIFTH_TILE and
            not all(root["reference_closure_verified"] for root in proof["roots"])):
        raise ValueError("source closure differs")
    if tile == THIRD_TILE:
        if (tuple(source[key] for key in ("wdt_id", "root_adt", "obj0_adt", "obj1_adt"))
                != (775971, 777802, 777803, 777804)):
            raise ValueError("third tile source identity differs")
        roots = {r["root"]: (r["declared"], r["actual"], r["retained_coverage"]) for r in proof["roots"]}
        groups = rows(output, "collision_plan_group", GROUP_KEYS)
        parent_rows = {p["collision_plan_parent"]: (p["root"], p["set"], p["selected"], p["collision"],
                       p["parent_flags"], p["scale"], p["child_flags"]) for p in plan["parents_detail"]}
        if (roots != {110345: (72, 72, 72), 113862: (434, 392, 392)}
                or set(groups) != set(range(110346, 110359)) | set(range(113863, 113869))
                or parent_rows != {48527: (110345, 0, 72, 30, 12, 1024, 0),
                                   158740: (113862, 0, 392, 268, 12, 1024, 0)}):
            raise ValueError("third tile root, group or parent evidence differs")
    if tile == FOURTH_TILE:
        if (tuple(source[k] for k in ("wdt_id", "root_adt", "obj0_adt", "obj1_adt"))
                != (782779, 786440, 786441, 786442)):
            raise ValueError("fourth tile source identity differs")
        roots = {r["root"]: (r["declared"], r["actual"], r["retained_coverage"]) for r in proof["roots"]}
        groups = rows(output, "collision_plan_group", GROUP_KEYS)
        parent_rows = {p["collision_plan_parent"]: (p["root"], p["set"], p["selected"], p["collision"],
                       p["parent_flags"], p["scale"], p["child_flags"]) for p in plan["parents_detail"]}
        if (roots != {110985: (38,26,26), 107917: (3,3,3), 111526: (0,0,0), 112816: (18,18,18),
                      113100: (114,114,114), 107922: (37,37,37), 107915: (0,0,0),
                      113200: (4,4,4), 108183: (0,0,0)}
                or set(groups) != (set(range(110986,110993)) | {107918,107919} | set(range(111527,111533))
                                  | {112817,112818,112819,113101,113102,107923,107916,113201,108184})
                or parent_rows != {175999: (110985,0,26,22,12,1024,0), 254174: (107917,0,3,3,12,1024,0),
                                   255168: (111526,0,0,0,12,1024,0), 274287: (112816,1,18,15,12,1024,0),
                                   350509: (113100,1,41,31,12,1024,0), 451823: (107922,1,37,37,12,1024,0),
                                   451824: (107915,0,0,0,12,1024,0), 451825: (107915,0,0,0,12,1024,0),
                                   451835: (107915,0,0,0,12,1024,0), 71542185: (113200,0,4,0,12,1024,0),
                                   71542195: (108183,0,0,0,12,1024,0)}
                or plan["bytes"] != 4325962):
            raise ValueError("fourth tile root, group or parent evidence differs")
    if tile == FIFTH_TILE:
        roots = {r["root"]: (r["declared"], r["actual"], r["set_coverage"], r["all_group_coverage"],
                            r["retained_coverage"], r["reference_closure_verified"]) for r in proof["roots"]}
        groups = rows(output, "collision_plan_group", GROUP_KEYS)
        parent_rows = {p["collision_plan_parent"]: (p["root"], p["set"], p["selected"], p["collision"],
                       p["parent_flags"], p["scale"], p["child_flags"]) for p in plan["parents_detail"]}
        if (roots != {111098: (451,451,451,451,451,False), 112832: (184,184,184,184,184,True)}
                or set(groups) != set(range(111106,111119)) | set(range(112833,112844))
                or {g for g,r in groups.items() if r["blocked"]} != {111107,111108,111109,111112}
                or parent_rows != {138950: (111098,0,451,32,12,1024,0), 163142: (112832,1,184,149,12,1024,0)}
                or plan["bytes"] != 2856224 or plan["model_union"] != 122):
            raise ValueError("fifth tile exact source closure differs")
        liquid_output = probe(client, source, "--wmo-legacy-liquid-inventory")
        liquid_source = parse_liquid(liquid_output)
        liquid_hashes = {}
        for line in liquid_output.splitlines():
            if line.startswith("legacy_wmo_liquid_hash="):
                r = tokens(line)
                gid, fingerprint = int(r["legacy_wmo_liquid_hash"]), int(r["fingerprint"])
                if gid in liquid_hashes or not 0 <= fingerprint < 2**64:
                    raise ValueError("duplicate/invalid source liquid hash")
                liquid_hashes[gid] = fingerprint
    if tile == SIXTH_TILE:
        if (tuple(source[k] for k in ("wdt_id","root_adt","obj0_adt","obj1_adt"))!=(775971,777127,777128,777129)
                or plan["bytes"]!=2705782 or plan["direct_models"]!=70 or plan["model_union"]!=102
                or plan["selected"]!=276 or plan["selected_collision"]!=104):
            raise ValueError("sixth tile identity or source totals differ")
        roots = {r["root"]: (r["declared"],r["actual"],r["set_coverage"],r["all_group_coverage"],
                            r["retained_coverage"],r["reference_closure_verified"]) for r in proof["roots"]}
        parent_rows = {p["collision_plan_parent"]: (p["root"],p["set"],p["selected"],p["collision"],
                       p["parent_flags"],p["scale"],p["child_flags"],p["blocked"]) for p in plan["parents_detail"]}
        if (roots!={110650:(179,179,179,179,179,True),106800:(85,85,85,85,85,True),
                    106695:(138,118,118,118,118,True),111551:(91,91,91,91,91,True),106803:(105,105,105,105,105,True)}
                or parent_rows!={85944:(110650,0,108,17,12,1024,0,0),97833:(106800,1,19,6,12,1024,0,0),
                                 140627:(106695,0,0,0,12,1024,0,1),70052623:(111551,0,91,57,12,1024,0,0),
                                 70052625:(106803,1,58,24,12,1024,0,0)}):
            raise ValueError("sixth actual source coverage or shortfall differs")
        bounds_parents,bounds_groups,source_bytes=parse_bounds(probe_sixth(client,source,"--wmo-candidate-bounds"))
        containing={c["parent"]:c["local_groups"] for c in candidates(bounds_parents,bounds_groups) if c["inside_parent"]}
        if containing!={85944:[110655]} or source_bytes!=1874150:
            raise ValueError("sixth source containing WMO differs")
        # Raw positions and bounds have the exact same internal axis convention as the source inventory.
        for pid,p in bounds_parents.items():
            fields,name,bounds=placements[pid]
            values=tuple(fields[3:]) + tuple(bounds)
            want=p["position"]+p["rotation"]+(p["scale"]/1024,)+p["lower"]+p["upper"]
            if len(values)!=len(want) or any(abs(a-b)>0.000002 for a,b in zip(values,want)):
                raise ValueError("sixth raw parent transform or bounds differ")
    selected = {}
    for line in output.splitlines():
        if line.startswith("collision_closure_parent="):
            row = tokens(line)
            selected[int(row["collision_closure_parent"])] = indices(row["indices"], 2048)
    if any(index not in selected[parent] for parent, index in embedded):
        raise ValueError("unselected embedded placement")
    model_rows = rows(output, "collision_plan_model", MODEL_KEYS)
    direct_counts = collections.Counter(direct.values())
    embedded_counts = collections.Counter(model for _, model in embedded.values())
    if (dict(direct_counts) != {m: r["direct"] for m, r in model_rows.items() if r["collision"] and r["direct"]}
            or dict(embedded_counts) != {m: r["embedded"] for m, r in model_rows.items() if r["collision"] and r["embedded"]}):
        raise ValueError("raw model source coverage mismatch")
    expected_wmo = {fields[0]: fields[1:3] for fields in parents.values()}
    tris = 0
    projection = None
    for name, flags in types.items():
        root, groups = raw_model(raw / name, m2=flags == 1)
        triangles = sum(len(g[4]) // 3 for g in groups)
        if tile == FIFTH_TILE and flags == 4 and int(name[4:12], 16) == 111098:
            verify_fifth_liquids(groups, liquid_source, liquid_hashes)
        elif any(g[5] or g[6] for g in groups):
            raise ValueError("unexpected raw liquid data")
        if flags == 4 and (len(groups), triangles) != expected_wmo[int(name[4:12], 16)]:
            raise ValueError("WMO raw geometry accounting mismatch")
        if tile == SIXTH_TILE and flags == 4:
            rid=int(name[4:12],16)
            parent=next(p for p in bounds_parents.values() if p["root"]==rid)
            src=[g for gid,g in sorted(bounds_groups.items()) if g["root"]==rid]
            if root!=parent["root_id"] or len(src)!=len(groups):
                raise ValueError("sixth raw logical root or group count differs")
            for group,g in zip(groups,src):
                if (group[0],group[1],(len(group[3])-4)//12,len(group[4])//3)!=(g["flags"],g["group_id"],g["vertices"],g["bsp"]) or any(
                        abs(a-b)>0.000002 for a,b in zip(group[2],g["lower"]+g["upper"])):
                    raise ValueError("sixth raw group identity, geometry or source bounds differ")
                if rid==110650 and g["sixth_wmo_group"]==110655:
                    projection=dict(sixth_raw_projection(group,parent), root_id=parent["root_id"],
                                    parent=next(pid for pid,p in bounds_parents.items() if p is parent))
        tris += triangles
    if tile == FOURTH_TILE:
        shared = [placements[uid] for uid in (451824,451825,451835)]
        if len({entry[1] for entry in shared}) != 1:
            raise ValueError("shared WMO placements not preserved")
    if tile == SIXTH_TILE and projection is None:
        raise ValueError("missing sixth source triangle projection")
    result = {"tile": list(tile), "instances": len(placements), "direct": len(direct), "embedded": len(embedded),
            "wmo": len(parents), "models": len(types), "triangles_unique_models": tris, "bytes": total,
            "dir_bin_sha256": hashlib.sha256((raw / "dir_bin").read_bytes()).hexdigest(),
            "registry_sha256": hashlib.sha256((raw / "registry.json").read_bytes()).hexdigest(),
            "complete_native_vmap": False}
    if projection is not None:
        result["raw_projection"]=projection
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("raw", type=Path)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--third-tile", action="store_true")
    group.add_argument("--fourth-tile", action="store_true")
    group.add_argument("--fifth-tile", action="store_true")
    group.add_argument("--sixth-tile", action="store_true")
    args = parser.parse_args()
    tile = (SIXTH_TILE if args.sixth_tile else FIFTH_TILE if args.fifth_tile else FOURTH_TILE if args.fourth_tile
            else THIRD_TILE if args.third_tile else TILE)
    print(json.dumps(verify(args.raw.absolute(), args.client, tile), sort_keys=True))


if __name__ == "__main__":
    main()
