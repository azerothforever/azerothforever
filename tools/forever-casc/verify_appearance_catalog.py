"""Verify numeric appearance relationships from local 71619 tables, never export assets."""
import argparse
import json
from pathlib import Path
import re
import subprocess

from verify_character_catalog import PROBE, ROOT, IDENTITIES, ids, validate_header

RACE_MODEL = (3490304, "A7E150FE", "A203BC29", 116)
MODEL = (3384313, "49349C6E", "3FAB755", 127)
OPTION = (3384247, "2FB7905B", "DCC2A86E", 1173)
CHOICE = (3450554, "681D0F3D", "9559C358", 10449)
OPTION_PATTERN = r"^appearanceOptionID=(\d+) model=(-?\d+) flags=(\d+) requirement=(-?\d+)$"
CHOICE_PATTERN = r"^appearanceChoiceID=(\d+) option=(\d+) requirement=(-?\d+) visibility=(-?\d+)$"


def read_rows(output, identity, pattern):
    validate_header(output, identity)
    rows = [tuple(map(int, match)) for match in re.findall(pattern, output, re.M)]
    result = {row[0]: row[1:] for row in rows}
    if len(rows) != identity[3] or len(result) != len(rows) or not all(i > 0 for i in result):
        raise ValueError("missing or duplicate appearance catalog IDs")
    return result


def verify_references(races, race_models, models, options, choices):
    if any(not -128 <= sex <= 127 or not 0 <= slots <= 0xFFFFFFFF
           for _, _, sex, slots in race_models.values()):
        raise ValueError("race model metadata outside field bounds")
    if any(not -128 <= sex <= 127 or not 0 <= flags <= 0xFFFFFFFF
           for sex, _, flags in models.values()):
        raise ValueError("model metadata outside field bounds")
    if any(not 0 <= flags <= 0xFFFFFFFF for _, flags, _ in options.values()):
        raise ValueError("option metadata outside field bounds")

    linked_race_models = [row for row in race_models.values() if row[0] in races and row[1] in models]
    linked_options = [row for row in options.values() if row[0] in models]
    linked_choices = [row for row in choices.values() if row[0] in options]
    valid_models = {model for race, model, sex, _ in linked_race_models if models[model][0] == sex}
    return {
        "race_model_links": len(linked_race_models),
        "race_model_unresolved": len(race_models) - len(linked_race_models),
        "race_model_sex_differences": sum(models[model][0] != sex for _, model, sex, _ in linked_race_models),
        "distinct_models_with_matching_sex": len(valid_models),
        "option_model_links": len(linked_options),
        "option_no_model": sum(model <= 0 for model, _, _ in options.values()),
        "option_unresolved_positive_model": sum(model > 0 and model not in models
                                                for model, _, _ in options.values()),
        "choice_option_links": len(linked_choices),
        "choice_unresolved": len(choices) - len(linked_choices),
        "option_nonzero_requirements": sum(req != 0 for _, _, req in options.values()),
        "choice_nonzero_requirements": sum(req != 0 for _, req, _ in choices.values()),
        "choice_nonzero_visibility": sum(vis != 0 for _, _, vis in choices.values()),
        "option_positive_requirements": sum(req > 0 for _, _, req in options.values()),
        "option_negative_requirements": sum(req < 0 for _, _, req in options.values()),
        "choice_positive_requirements": sum(req > 0 for _, req, _ in choices.values()),
        "choice_negative_requirements": sum(req < 0 for _, req, _ in choices.values()),
        "choice_positive_visibility": sum(vis > 0 for _, _, vis in choices.values()),
        "choice_negative_visibility": sum(vis < 0 for _, _, vis in choices.values()),
        "not_appearance_authorization": True,
    }


def verify(race_output, race_model_output, model_output, option_output, choice_output):
    validate_header(race_output, IDENTITIES[0])
    races = ids(race_output, "raceIDs", 58)
    race_models = read_rows(race_model_output, RACE_MODEL,
                            r"^raceModelID=(\d+) race=(-?\d+) model=(-?\d+) sex=(-?\d+) slots=(\d+)$")
    models = read_rows(model_output, MODEL, r"^modelID=(\d+) sex=(-?\d+) display=(-?\d+) flags=(\d+)$")
    options = read_rows(option_output, OPTION, OPTION_PATTERN)
    choices = read_rows(choice_output, CHOICE, CHOICE_PATTERN)
    return verify_references(races, race_models, models, options, choices)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client", type=Path, default=Path("C:/wow/World of Warcraft"))
    args = parser.parse_args()
    outputs = []
    for file_id, *_ in (IDENTITIES[0], RACE_MODEL, MODEL, OPTION, CHOICE):
        result = subprocess.run([str(PROBE), str(args.client), str(file_id)], cwd=ROOT,
                                capture_output=True, text=True, errors="replace", timeout=90)
        if result.returncode or len(result.stdout) > 4 * 1024 * 1024:
            raise ValueError(f"appearance catalog probe failed for {file_id}: {result.stderr[:200]}")
        outputs.append(result.stdout)
    stats = verify(*outputs)
    print(json.dumps(stats, indent=2))
    # Unresolved references remain explicit rather than being silently accepted or reconstructed.
    if stats["race_model_unresolved"] or stats["option_unresolved_positive_model"] or stats["choice_unresolved"]:
        return 3
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
