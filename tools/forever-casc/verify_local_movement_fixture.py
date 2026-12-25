"""Input independently checked real geometry to the isolated native movement state."""
import argparse
from collections import Counter
import json
from pathlib import Path
import subprocess

from run_map_batch import ROOT
from verify_local_navigation_path import collect, summary, SURFACE_COUNTS
from verify_start_candidates import float32

EXE = ROOT / "build-forever-protocol/Release/forever_world_state_test.exe"
EXPECTED = ("move_fixture=true advanced=1 rejections=3 replay_rejected=1 "
            "saved_scope_unchanged=1 old_entities_invalidated=1 stationary=1")


def fixture_payload(point, identity, evidence):
    fixture = point.get("fixture")
    if (not isinstance(fixture, list) or len(fixture) != 22
            or tuple(fixture[i] for i in (0, 5, 6, 7, 8)) != identity
            or tuple(map(float32, fixture[1:4])) != evidence["start"]
            or float32(fixture[4]) != evidence["orientation"]):
        raise ValueError("movement origin fixture differs")
    if (evidence["status"] != "ready_for_state_fixture" or not evidence["static_clear"]
            or evidence["ground_ray"] != "terrain_above" or evidence["path"]["status"] != "complete"):
        raise ValueError("incomplete local movement evidence")
    path = evidence["path"]
    values = [*evidence["end"], evidence["orientation"]]
    for i in range(2):
        for sample in (evidence["source"][i], evidence["native"][i]):
            values.extend((sample["height"], sample["area"], int(sample["hole"])))
    for label in ("start", "end"):
        values.extend((*path[label+"_projection"], path[label+"_distance"], 1))
    values.extend((1, 1, 1, path["path_polygons"], path["path_points"], path["length"]))
    if len(values) != 32:
        raise ValueError("movement fixture field count differs")
    payload = " ".join(map(str, values)) + "\n"
    if not payload.isascii() or len(payload) > 511:
        raise ValueError("movement fixture length exceeds bound")
    return fixture, payload


def evaluate(point, identity, evidence):
    fixture, payload = fixture_payload(point, identity, evidence)
    command = [str(EXE), "--move-fixture", *map(str, fixture)]
    actual = subprocess.run(command, cwd=ROOT, input=payload, text=True, capture_output=True, check=True, timeout=20)
    if actual.stdout != EXPECTED + "\n" or len(actual.stdout) > 512:
        raise ValueError("native local movement fixture differs")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    result = collect(args.client)
    if Counter(identity[:3] for _, identity, _ in result) != SURFACE_COUNTS:
        raise ValueError("unexpected actual local movement coverage")
    checked = Counter()
    for point, identity, evidence in result:
        if evidence["status"] != "ready_for_state_fixture":
            checked[evidence["status"]] += 1
            continue
        evaluate(point, identity, evidence)
        checked["candidate_position_advanced"] += 1
    report = summary(result)
    report.update(native_state=dict(checked), mutated_evidence_rejected=3*checked["candidate_position_advanced"],
                  replays_rejected=checked["candidate_position_advanced"], frozen_saved_scope=checked["candidate_position_advanced"],
                  old_entity_scopes_invalidated=checked["candidate_position_advanced"])
    print(json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
