"""Bridge independently verified local candidate evidence into the native offline state test."""
from collections import Counter
import subprocess

from run_map_batch import ROOT

EXE = ROOT / "build-forever-protocol/Release/forever_world_state_test.exe"
GROUND = {"terrain_uncertain": 0, "terrain_above": 1, "terrain_below": 2, "terrain_crossing": 3}
HEADER = {"m2_md21": 1, "wmo_v17_prefix": 2, "encrypted_unavailable": 3, "not_found_local": 4}


def display(kind, row, npc, go, catalogs, headers):
    """One unambiguous legacy reference only; never select a model from alternatives."""
    displays, models, objects, _ = catalogs
    ids = [entry for entry in row[1] if entry]
    if len(ids) != 1:
        return 0, 0, 0, "ambiguous_or_missing_template"
    if kind == "creature":
        choices = npc.get(ids[0], {})
        if len(choices) != 1:
            return 0, 0, 0, "ambiguous_or_missing_model"
        ident, = choices.values()
        if ident not in displays:
            return ident, 0, 0, "display_unresolved"
        model, = displays[ident]
        if model not in models:
            return ident, 0, 0, "model_unresolved"
        file, = models[model]
    else:
        template = go.get(ids[0])
        if template is None:
            return 0, 0, 0, "template_unresolved"
        _, ident = template
        if ident not in objects:
            return ident, 0, 0, "display_unresolved"
        file, alt, creature, item = objects[ident]
        if alt != 0 or creature > 0 or item > 0:
            return ident, 0, 0, "alternate_unresolved"
    if file <= 0:
        return ident, 0, 0, "nonpositive_file"
    status = headers[file]
    code = HEADER.get(status, 0)
    if kind == "creature" and code == 2:
        raise ValueError("unexpected creature WMO header")
    return ident, file, code, status


def entity_row(kind, row, static_clear, terrain, display_evidence):
    if kind not in ("creature", "gameobject"):
        raise ValueError("invalid candidate kind")
    ident, file, header, _ = display_evidence
    return (0 if kind == "creature" else 1, row[0], row[2], *row[-1],
            1 if static_clear else 2, GROUND[terrain], ident, file, header)


def expected(row):
    static, ground, header = row[7], row[8], row[11]
    if static == 2 or ground == 3:
        return "obstructed"
    if static == 0 or ground == 0:
        return "unavailable"
    if ground == 2:
        return "below"
    return "candidate_match" if header in (1, 2) else "display_unresolved"


def parse_results(output, rows):
    if len(output) > 16384 or not 0 <= len(rows) <= 512:
        raise ValueError("entity result outside bound")
    lines = output.splitlines()
    if lines != [f"entity_assessments={len(rows)}", *(expected(row) for row in rows)]:
        raise ValueError("native entity assessments differ")
    return Counter(lines[1:])


def evaluate(point, identity, rows):
    fixture = point.get("fixture")
    if (not isinstance(fixture, list) or len(fixture) not in (22, 32)
            or tuple(fixture[i] for i in (0, 5, 6, 7, 8)) != identity
            or tuple(fixture[1:4]) != tuple(point["xyz"]) or fixture[4] != point["orientation"]
            or not 0 <= len(rows) <= 512):
        raise ValueError("offline origin metadata differs")
    command = [str(EXE), "--entities", *map(str, fixture)]
    payload = str(len(rows)) + "\n" + "".join(" ".join(map(str, row)) + "\n" for row in rows)
    run = subprocess.run(command, cwd=ROOT, input=payload, text=True, capture_output=True, check=True, timeout=20)
    return parse_results(run.stdout, rows)
