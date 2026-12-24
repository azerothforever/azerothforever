#!/usr/bin/env python3
"""Independently verify WMO reference closure, not an export grant."""
import argparse
import collections
import json
from pathlib import Path

from run_map_batch import BASE
from verify_collision_plan import TILE, THIRD_TILE, GROUP_KEYS, parse as parse_plan, rows, probe
from verify_object_inventory import manifest_tiles, parse as parse_objects, tokens
from verify_map_inventory import number


def indices(text, actual):
    if text == "none":
        return set()
    values = [number(v, 2047) for v in text.split(",")]
    if values != sorted(set(values)) or any(v >= actual for v in values):
        raise ValueError("duplicate, unsorted or out-of-range closure index")
    return set(values)


def evidence_rows(output, prefix, fields):
    for line in output.splitlines():
        if line.startswith(prefix + "="):
            row = tokens(line)
            if set(row) != fields:
                raise ValueError("invalid closure fields")
            yield row


def closure(output, objects):
    plan = parse_plan(output, objects)
    roots = {r["collision_plan_root"]: r for r in plan["roots_detail"]}
    parents = {p["collision_plan_parent"]: p for p in plan["parents_detail"]}
    groups = rows(output, "collision_plan_group", GROUP_KEYS)
    sets = collections.defaultdict(dict)
    group_refs = {}
    selections = {}
    for row in evidence_rows(output, "collision_closure_set", {"collision_closure_set", "index", "start", "count"}):
        root, index, start, count = (number(row[key]) for key in ("collision_closure_set", "index", "start", "count"))
        if root not in roots or index >= roots[root]["sets"] or index in sets[root]:
            raise ValueError("invalid or duplicate set identity")
        if start + count > roots[root]["actual_defs"]:
            raise ValueError("set range outside actual definitions")
        sets[root][index] = set(range(start, start + count))
    for row in evidence_rows(output, "collision_closure_group",
                             {"collision_closure_group", "root", "skip", "raw_count", "indices"}):
        group, root, skip, raw = (number(row[key]) for key in ("collision_closure_group", "root", "skip", "raw_count"))
        if group not in groups or group in group_refs or root != groups[group]["root"] or skip != groups[group]["skip"]:
            raise ValueError("invalid or duplicate group identity")
        refs = indices(row["indices"], roots[root]["actual_defs"])
        if raw < len(refs) or bool(raw) != bool(refs):
            raise ValueError("raw reference accounting mismatch")
        group_refs[group] = refs
    for row in evidence_rows(output, "collision_closure_parent", {"collision_closure_parent", "root", "set", "indices"}):
        parent, root, selected_set = (number(row[key]) for key in ("collision_closure_parent", "root", "set"))
        if (parent not in parents or parent in selections or root != parents[parent]["root"]
                or selected_set != parents[parent]["set"]):
            raise ValueError("invalid or duplicate parent identity")
        selected = indices(row["indices"], roots[root]["actual_defs"])
        if len(selected) != parents[parent]["selected"]:
            raise ValueError("selected index count mismatch")
        selections[parent] = selected
    if group_refs.keys() != groups.keys() or selections.keys() != parents.keys():
        raise ValueError("missing closure group/parent")
    result = []
    for rid, root in roots.items():
        actual = set(range(root["actual_defs"]))
        if set(sets[rid]) != set(range(root["sets"])):
            raise ValueError("incomplete root set evidence")
        set_union = set().union(*sets[rid].values())
        all_refs = set().union(*(group_refs[gid] for gid, row in groups.items() if row["root"] == rid))
        retained = set().union(*(group_refs[gid] for gid, row in groups.items() if row["root"] == rid and not row["skip"]))
        if len(retained) != root["retained_refs"]:
            raise ValueError("retained refs do not match plan")
        parent_rows = []
        for pid, parent in parents.items():
            if parent["root"] != rid:
                continue
            expected = retained & (sets[rid][0] | sets[rid][parent["set"]])
            if expected != selections[pid]:
                raise ValueError("independent selected index mismatch")
            parent_rows.append({"parent": pid, "set": parent["set"], "selected": len(expected),
                                "collision": parent["collision"], "blocked": bool(parent["blocked"])})
        verified = actual == set_union == all_refs == retained and not root["blocked_groups"]
        result.append({"root": rid, "declared": root["declared_defs"], "actual": len(actual),
                       "missing_declared": root["declared_defs"] - len(actual), "set_coverage": len(set_union),
                       "all_group_coverage": len(all_refs), "retained_coverage": len(retained),
                       "reference_closure_verified": verified, "parents": parent_rows})
    return {"roots": result, "groups": len(groups), "parents": len(parents), "blocked_parents": plan["blocked_parents"],
            "dry_candidate": bool(plan["dry_candidate"]), "complete_vmap": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--third-tile", action="store_true")
    args = parser.parse_args()
    manifest = BASE / "map-inventory-71619-v1.tsv"
    if manifest.resolve().parent != BASE.resolve() or manifest.stat().st_size > 2 * 1024 * 1024:
        raise ValueError("invalid inventory manifest")
    tile = manifest_tiles(manifest.read_bytes())[THIRD_TILE if args.third_tile else TILE]
    objects = parse_objects(probe(args.client, tile, "--object-inventory"), tile)
    print(json.dumps(closure(probe(args.client, tile, "--collision-plan"), objects), sort_keys=True))


if __name__ == "__main__":
    main()
