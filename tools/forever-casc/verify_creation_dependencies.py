"""Cross-check 71619 appearance requirements and partially readable starting loadouts."""
import argparse
import json
from pathlib import Path
import re
import subprocess

from verify_appearance_catalog import CHOICE, CHOICE_PATTERN, OPTION, OPTION_PATTERN, read_rows
from verify_character_catalog import PROBE, ROOT, IDENTITIES, ids, validate_header

REQ = (3450453, "61431A65", "CA154412", 49)
LOADOUT = (1344281, "E00A47FB", "713CE8BB", 123)
ITEM = (1302846, "65C39BA7", "C7A1862", 846)
VIS = (4724136, "792F71F4", "52C27B83", 3)
REQ_PATTERN = (r"^appearanceReqID=(\d+) flags=(\d+) classMask=(\d+) regionMask=(\d+) achievement=(-?\d+)"
               r" quest=(-?\d+) archive=(-?\d+) item=(-?\d+) raceMaskLow=(\d+) raceMaskHigh=(\d+)$")
LOADOUT_PATTERN = (r"^loadoutID=(\d+) class=(-?\d+) purpose=(-?\d+) context=(\d+)"
                   r" unknown=(-?\d+) raceMaskLow=(\d+) raceMaskHigh=(\d+)$")
ITEM_PATTERN = r"^loadoutItemID=(\d+) loadout=(\d+) item=(\d+)$"


def rows_with_coverage(output, identity, pattern, copies=0, unavailable=0):
    _, table, layout, count = identity
    if f"tableHash=0x{table} layoutHash=0x{layout}" not in output:
        raise ValueError("unexpected dependency catalog identity")
    sizes = re.findall(r"^records_declared=(\d+) readable_records=(\d+) unavailable_records=(\d+)"
                       r" encrypted_sections=(\d+) copies=(\d+)\b", output, re.M)
    if sizes != [(str(count), str(count - unavailable), str(unavailable), str(int(bool(unavailable))), str(copies))]:
        raise ValueError("unexpected dependency coverage")
    rows = [tuple(map(int, match.groups())) for match in re.finditer(pattern, output, re.M)]
    result = {row[0]: row[1:] for row in rows}
    if len(rows) != count - unavailable + copies or len(result) != len(rows) or not all(i > 0 for i in result):
        raise ValueError("duplicate or missing dependency rows")
    return result


def verify_dependencies(classes, requirements, visibility, options, choices, loadouts, items):
    def missing(values):
        return {i for i in values if i > 0 and i not in requirements}

    new_loadouts = {i for i, (cls, purpose, _, _, _, _) in loadouts.items() if purpose == 9 and cls in classes}
    unknown_new_classes = {cls for cls, purpose, _, _, _, _ in loadouts.values() if purpose == 9 and cls not in classes}
    unresolved_loadout_ids = {loadout for loadout, _ in items.values() if loadout not in loadouts}
    return {
        "requirements_physical_and_copies": len(requirements),
        "option_condition_missing_ids": sorted(missing(req for _, _, req in options.values())),
        "choice_condition_missing_ids": sorted(missing(req for _, req, _ in choices.values())),
        "visibility_requirements_physical_and_copies": len(visibility),
        "choice_visibility_missing_ids": sorted({vis for _, _, vis in choices.values()
                                                   if vis > 0 and vis not in visibility}),
        "readable_loadouts": len(loadouts),
        "reference_new_character_loadout_candidates": len(new_loadouts),
        "new_character_unknown_class_ids": sorted(unknown_new_classes),
        "items_linked_to_readable_loadout": sum(loadout in loadouts for loadout, _ in items.values()),
        "items_linked_to_candidate_new_loadout": sum(loadout in new_loadouts for loadout, _ in items.values()),
        "items_unresolved_loadout": sum(loadout in unresolved_loadout_ids for loadout, _ in items.values()),
        "unresolved_loadout_ids": sorted(unresolved_loadout_ids),
        "missing_or_encrypted_loadout_not_inferred": True,
        "not_creation_authorization": True,
    }


def verify(class_output, option_output, choice_output, req_output, vis_output, loadout_output, item_output):
    validate_header(class_output, IDENTITIES[1])
    classes = ids(class_output, "classIDs", 9)
    options = read_rows(option_output, OPTION, OPTION_PATTERN)
    choices = read_rows(choice_output, CHOICE, CHOICE_PATTERN)
    requirements = rows_with_coverage(req_output, REQ, REQ_PATTERN, copies=447)
    visibility = rows_with_coverage(vis_output, VIS, r"^appearanceVisReqID=(\d+)$", copies=1)
    loadouts = rows_with_coverage(loadout_output, LOADOUT, LOADOUT_PATTERN, unavailable=9)
    items = rows_with_coverage(item_output, ITEM, ITEM_PATTERN)
    return verify_dependencies(classes, requirements, visibility, options, choices, loadouts, items)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    outputs = []
    for identity in (IDENTITIES[1], OPTION, CHOICE, REQ, VIS, LOADOUT, ITEM):
        result = subprocess.run([str(PROBE), str(args.client), str(identity[0])], cwd=ROOT,
                                capture_output=True, text=True, errors="replace", timeout=90)
        if result.returncode != (3 if identity == LOADOUT else 0) or len(result.stdout) > 4 * 1024 * 1024:
            raise ValueError(f"dependency probe failed for {identity[0]}: {result.stderr[:200]}")
        outputs.append(result.stdout)
    stats = verify(*outputs)
    print(json.dumps(stats, indent=2))
    # Explicit partial data is expected. Unresolved references remain visible, never authorized.
    return 3 if stats["items_unresolved_loadout"] or any(stats[k] for k in
        ("option_condition_missing_ids", "choice_condition_missing_ids", "choice_visibility_missing_ids")) else 0


if __name__ == "__main__":
    raise SystemExit(main())
