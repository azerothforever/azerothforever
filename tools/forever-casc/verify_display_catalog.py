#!/usr/bin/env python3
"""Verify local display/model relationships without exporting client assets."""
import argparse
import collections
import json
from pathlib import Path
import re
import subprocess

from verify_appearance_catalog import MODEL, read_rows
from verify_character_catalog import PROBE, ROOT

DISPLAY = (1108759, "BFDAF9F1", "7275F5F6", 14239, 14213, 26, 11, 0)
MODEL_DATA = (1365368, "7F695FA5", "F5449F8", 1175, 1175, 0, 0, 24)
OBJECT = (1266277, "6D100DCB", "16D1DD61", 3262, 3251, 11, 2, 20)
COUNTS = (r"^records_declared=(\d+) readable_records=(\d+) unavailable_records=(\d+) "
          r"encrypted_sections=(\d+) copies=(\d+)\b")


def display_rows(output, identity, label, fields):
    file_id, table, layout, declared, readable, unavailable, encrypted, copies = identity
    if not re.search(rf"^build=71619 fileDataId={file_id} bytes=\d+ format=WDC5$", output, re.M):
        raise ValueError("unexpected build or file identity")
    hashes = re.findall(r"^tableHash=0x([0-9A-F]+) layoutHash=0x([0-9A-F]+)$", output, re.M)
    counts = re.findall(COUNTS, output, re.M)
    if (hashes != [(table, layout)] or counts != [tuple(map(str, identity[3:]))]
            or declared != readable + unavailable):
        raise ValueError("unexpected display catalog identity or coverage")
    pattern = re.compile(rf"{label}=(\d+) source=(\d+)" + "".join(rf" {field}=(-?\d+)" for field in fields))
    rows = {}
    for line in output.splitlines():
        if not line.startswith(label + "="):
            continue
        match = pattern.fullmatch(line)
        if not match:
            raise ValueError("malformed display row")
        key, source, *values = map(int, match.groups())
        if not 0 < key <= 0xFFFFFFFF or not 0 < source <= 0xFFFFFFFF or key in rows:
            raise ValueError("invalid/duplicate display row ID")
        rows[key] = source, tuple(values)
    if len(rows) != readable + copies or sum(key != row[0] for key, row in rows.items()) != copies:
        raise ValueError("display rows do not cover readable records and copies")
    for key, (source, values) in rows.items():
        if source not in rows or rows[source] != (source, values):
            raise ValueError("display copy source differs")
    return {key: row[1] for key, row in rows.items()}


def relationships(displays, models, objects, appearances):
    if any(not 0 <= model <= 0xFFFF for model, in displays.values()):
        raise ValueError("display model ID outside uint16")
    if any(not 0 <= file <= 0xFFFFFFFF for file, in models.values()):
        raise ValueError("model file ID outside uint32")
    if any(not -(1 << 31) <= v < (1 << 31) for row in objects.values() for v in row):
        raise ValueError("game object display value outside int32")
    if any(not -(1 << 31) <= display < (1 << 31) for _, display, _ in appearances.values()):
        raise ValueError("appearance display ID outside int32")

    def link_display(display_id):
        if display_id <= 0:
            return "nonpositive_display"
        if display_id not in displays:
            return "display_unresolved_partial"
        model, = displays[display_id]
        if not model:
            return "zero_model"
        if model not in models:
            return "model_missing_readable_catalog"
        file, = models[model]
        return "positive_model_file" if file else "zero_model_file"

    display_links = collections.Counter(link_display(key) for key in displays)
    appearance_links = collections.Counter(link_display(display) for _, display, _ in appearances.values())
    go_creature_links = collections.Counter(link_display(creature) for _, _, creature, _ in objects.values())
    positive_model_files = {file for file, in models.values() if file > 0}
    direct_objects = {file for file, _, _, _ in objects.values() if file > 0}

    return dict(creature_display_rows=len(displays), creature_model_rows=len(models), gameobject_display_rows=len(objects),
                appearance_rows=len(appearances), display_links=dict(display_links),
                appearance_links=dict(appearance_links), gameobject_creature_links=dict(go_creature_links),
                model_zero_file_rows=sum(file == 0 for file, in models.values()),
                unique_model_file_references=len(positive_model_files),
                unique_gameobject_file_references=len(direct_objects),
                shared_model_file_references=len(positive_model_files & direct_objects),
                gameobject_positive_file_rows=sum(file > 0 for file, _, _, _ in objects.values()),
                gameobject_zero_file_rows=sum(file == 0 for file, _, _, _ in objects.values()),
                gameobject_negative_file_rows=sum(file < 0 for file, _, _, _ in objects.values()),
                gameobject_alternate_values=dict(collections.Counter(alt for _, alt, _, _ in objects.values())),
                gameobject_positive_item_refs=sum(item > 0 for _, _, _, item in objects.values()),
                unverified_display_rows=DISPLAY[5], unverified_gameobject_rows=OBJECT[5],
                model_files_not_opened=True, not_visibility_authorization=True)


def read_catalogs(display_output, model_output, object_output, appearance_output):
    displays = display_rows(display_output, DISPLAY, "creatureDisplayID", ("model",))
    models = display_rows(model_output, MODEL_DATA, "creatureModelID", ("file",))
    objects = display_rows(object_output, OBJECT, "gameObjectDisplayID", ("file", "alternate", "creature", "item"))
    appearances = read_rows(appearance_output, MODEL,
                            r"^modelID=(\d+) sex=(-?\d+) display=(-?\d+) flags=(\d+)$")
    return displays, models, objects, appearances


def verify(*outputs):
    return relationships(*read_catalogs(*outputs))


def load_catalogs(client):
    outputs = []
    for identity in (DISPLAY, MODEL_DATA, OBJECT, MODEL):
        process = subprocess.run([str(PROBE), str(client), str(identity[0])], cwd=ROOT,
                                 capture_output=True, text=True, errors="replace", timeout=120)
        expected_exit = 3 if identity in (DISPLAY, OBJECT) else 0
        if process.returncode != expected_exit or len(process.stdout) > 4 * 1024 * 1024:
            raise ValueError(f"display probe {identity[0]} failed: {process.stderr[:300]}")
        outputs.append(process.stdout)
    return read_catalogs(*outputs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    print(json.dumps(relationships(*load_catalogs(args.client)), sort_keys=True))


if __name__ == "__main__":
    main()
