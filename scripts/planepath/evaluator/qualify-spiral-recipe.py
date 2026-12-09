#!/usr/bin/env python3
"""Measure one explicitly authored spiral angle recipe using an unchanged evaluator."""
from __future__ import annotations

import argparse
import importlib.util
import json
import math
import os
from pathlib import Path
import re
import sys
import zipfile

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("packaged_cli", HERE / "qualify-packaged-cli.py")
CORE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(CORE)
PACKAGE_ID = "org.planepath.rectangular-spiral"
CONFIG_MEMBER = "Metadata/project_settings.config"
ANGLE_KEY = "solid_infill_direction"


def config_from_project(path: Path) -> dict:
    with zipfile.ZipFile(path) as archive:
        if len(archive.namelist()) != len(set(archive.namelist())):
            raise ValueError("project contains duplicate ZIP members")
        if archive.getinfo(CONFIG_MEMBER).file_size > 4 * 1024 * 1024:
            raise ValueError("project configuration exceeds fixture bound")
        return json.loads(archive.read(CONFIG_MEMBER))


def numeric(value, label: str) -> float:
    if isinstance(value, bool):
        raise ValueError(label + " is not a numeric setting")
    try:
        number = float(value)
    except (TypeError, ValueError) as error:
        raise ValueError(label + " is not a numeric setting") from error
    if not math.isfinite(number):
        raise ValueError(label + " is not finite")
    return number


def verify_angle_recipe_context(config: dict) -> None:
    CORE.exact(numeric(config.get(ANGLE_KEY), ANGLE_KEY), 45.0, "native default solid direction")
    for key in ("top_layer_direction", "bottom_layer_direction"):
        CORE.exact(numeric(config.get(key), key), -1.0, "inherited " + key)
    CORE.exact(config.get("solid_infill_rotate_template"), "", "empty solid rotation template")
    alignment = config.get("align_infill_direction_to_model")
    if alignment not in (False, 0, "0") or alignment is None:
        raise ValueError("the one-field recipe requires model-relative alignment off")


def derive_project(source: Path, destination: Path) -> dict:
    if source.resolve() == destination.resolve():
        raise ValueError("the original native project must not be overwritten")
    original_sha = CORE.sha256(source)
    config = config_from_project(source)
    verify_angle_recipe_context(config)
    changed = dict(config)
    changed[ANGLE_KEY] = "0" if isinstance(config[ANGLE_KEY], str) else 0
    with zipfile.ZipFile(source) as incoming:
        original_text = incoming.read(CONFIG_MEMBER).decode("utf-8")
        # Replace exactly this scalar token, preserving all other JSON bytes.
        pattern = re.compile(r'(?m)^([ \t]*"solid_infill_direction"[ \t]*:[ \t]*)("(?:[^"\\]|\\.)*"|-?[0-9]+(?:\.[0-9]+)?(?:[eE][+-]?[0-9]+)?)([ \t]*,?[ \t]*\r?$)')
        matches = list(pattern.finditer(original_text))
        if len(matches) != 1:
            raise ValueError("expected one standalone native solid_infill_direction field")
        match = matches[0]
        CORE.exact(json.loads(match.group(2)), config[ANGLE_KEY], "original angle token")
        new_token = json.dumps(changed[ANGLE_KEY], allow_nan=False)
        new_text = original_text[:match.start(2)] + new_token + original_text[match.end(2):]
        CORE.exact(json.loads(new_text), changed, "single-setting derived configuration")
        members = []
        with zipfile.ZipFile(destination, "x") as outgoing:
            for info in incoming.infolist():
                if info.file_size > 16 * 1024 * 1024:
                    raise ValueError("native project member exceeds fixture bound")
                data = incoming.read(info)
                modified = new_text.encode("utf-8") if info.filename == CONFIG_MEMBER else data
                outgoing.writestr(info, modified)
                members.append({"path": info.filename, "bytes": len(data),
                                "unchanged": info.filename != CONFIG_MEMBER})
    with zipfile.ZipFile(source) as before, zipfile.ZipFile(destination) as after:
        CORE.exact(before.namelist(), after.namelist(), "ZIP member order")
        for name in before.namelist():
            if name != CONFIG_MEMBER:
                CORE.exact(before.read(name), after.read(name), "unchanged project member " + name)
    CORE.exact(CORE.sha256(source), original_sha, "unchanged native source project")
    CORE.exact(config_from_project(destination), changed, "derived project settings")
    return {
        "source_project_sha256": original_sha,
        "derived_project_sha256": CORE.sha256(destination),
        "configuration_member": CONFIG_MEMBER,
        "changed_settings": [{"key": ANGLE_KEY, "before": config[ANGLE_KEY], "after": changed[ANGLE_KEY]}],
        "other_member_bytes_unchanged": True,
        "model_and_package_parameters_unchanged": True,
        "zip_members": members,
        "note": "ZIP compression may differ; every other member's decompressed bytes are identical.",
    }


def verify_effective_angle(text: str, expected: float) -> None:
    values = []
    for line in text.splitlines():
        match = re.fullmatch(r";\s*solid_infill_direction\s*=\s*(.*)", line)
        if match:
            values.append(numeric(match.group(1), "effective solid direction"))
    if not values or any(value != expected for value in values):
        raise ValueError("G-code does not retain the requested solid_infill_direction")


def prepare(target_path: Path, package: Path, evidence: Path, required_cli: Path, output: Path) -> None:
    output = output.resolve()
    # Reuse every source, Lua, manifest and original-project check from the
    # mandatory gate. This writes only a fresh evidence directory.
    CORE.prepare(target_path, package, evidence, output)
    plan = CORE.read_json(output / "invocation.json")
    target = plan["target"]
    previous_reports = list(required_cli.rglob("packaged-cli-evidence.json"))
    if len(previous_reports) != 1:
        raise ValueError("expected one completed mandatory CLI report")
    previous = CORE.read_json(previous_reports[0])
    CORE.exact(previous.get("status"), "passed", "mandatory packaged CLI status")
    CORE.exact(previous.get("source_commit"), plan["source_commit"], "mandatory CLI source")
    CORE.exact(previous.get("executable_sha256"), plan["executable_sha256"], "same packaged executable")
    CORE.exact(previous.get("evaluator_manifest_sha256"), plan["evaluator_manifest_sha256"],
               "same evaluator manifest")
    CORE.exact(str(previous.get("harness_workflow_run")), str(target["required_cli_run_id"]),
               "mandatory CLI workflow run")
    for key in ("source_run_id", "source_run_attempt", "source_head_sha", "source_merge_sha",
                "source_tree_sha", "portable_artifact_id", "portable_artifact_digest",
                "evidence_artifact_id", "evidence_artifact_digest", "project_recipe"):
        CORE.exact(previous["target"].get(key), target.get(key), "mandatory CLI target " + key)
    previous_cases = {case["pattern"]: case for case in previous["cases"]}
    CORE.exact(set(previous_cases), set(CORE.PATTERNS), "mandatory CLI patterns")
    if any(case.get("status") != "passed" or case.get("exit", {}).get("exit_code") != 0
           for case in previous_cases.values()):
        raise ValueError("mandatory packaged CLI cases did not all pass")

    native = CORE.read_json(evidence / "gcode-metrics.json")
    rows = [row for row in native["rows"] if row.get("pattern") == PACKAGE_ID]
    if len(rows) != 1:
        raise ValueError("expected one native rectangular-spiral project")
    row = rows[0]
    CORE.exact(row.get("native_project_roundtrip"), True, "spiral native roundtrip")
    selection = row["selection"]
    if not re.fullmatch(re.escape(PACKAGE_ID) + r"@1\.0\.1#[0-9a-f]{64}", selection):
        raise ValueError("the recipe requires the exact qualified spiral 1.0.1 package")
    native_original = (evidence / "rectangular-spiral-project.3mf").resolve(strict=True)
    invocation = CORE.project_identity(native_original, plan["source_commit"], selection)
    original = (output / "placed-projects/rectangular-spiral-placed.3mf").resolve()
    placement = CORE.place_native_project(native_original, original)
    CORE.exact(CORE.project_identity(original, plan["source_commit"], selection), invocation,
               "unchanged placed spiral selections and parameters")
    derived = (output / "rectangular-spiral-solid-direction-0.3mf").resolve()
    change = derive_project(original, derived)
    CORE.exact(CORE.project_identity(derived, plan["source_commit"], selection), invocation,
               "unchanged derived package selections and parameters")

    cases = []
    for label, project, angle in (("native-default", original, 45.0),
                                  ("solid-direction-0", derived, 0.0)):
        destination = (output / label).resolve()
        destination.mkdir()
        cases.append({
            "pattern": PACKAGE_ID + "/" + label, "package_id": PACKAGE_ID, "recipe": label,
            "selection": selection, "project": str(project), "project_sha256": CORE.sha256(project),
            "source_native_project": str(native_original),
            "source_native_project_sha256": CORE.sha256(native_original),
            "invocation": invocation, "solid_infill_direction": angle,
            "output": str(destination), "log": str((output / (label + "-cli.log")).resolve()),
        })
    plan["cases"] = cases
    plan["recipe_change"] = change
    plan["shared_placement_recipe"] = placement
    CORE.write_json(output / "spiral-placement-recipe.json", placement)
    plan["required_cli_report_sha256"] = CORE.sha256(previous_reports[0])
    plan["experiment"] = "Single solid_infill_direction setting, native rectangular-spiral fixture"
    plan["scope"] = ("This paired experiment measures complete emitted G-code on this fixture only. "
                     "It does not establish coverage, physical strength or manufacturing acceptance.")
    CORE.write_json(output / "recipe-change.json", change)
    CORE.write_json(output / "invocation.json", plan)


def collect(output: Path) -> None:
    CORE.collect(output)
    report = CORE.read_json(output / "packaged-cli-evidence.json")
    by_recipe = {case["recipe"]: case for case in report["cases"]}
    CORE.exact(set(by_recipe), {"native-default", "solid-direction-0"}, "paired spiral recipes")
    angle_errors = []
    for case in report["cases"]:
        try:
            verify_effective_angle(Path(case["gcode"]).read_text(encoding="utf-8-sig"),
                                   case["solid_infill_direction"])
            case["recipe_angle_status"] = "passed"
        except (OSError, ValueError) as error:
            case["recipe_angle_status"] = "failed"
            case["recipe_angle_error"] = str(error)
            angle_errors.append(case["recipe"] + ": " + str(error))
    if angle_errors:
        report["status"] = "failed"
        CORE.write_json(output / "spiral-recipe-evidence.json", report)
        raise ValueError("; ".join(angle_errors))
    baseline = by_recipe["native-default"]["metrics"]
    aligned = by_recipe["solid-direction-0"]["metrics"]
    reduction = baseline["travel_xy_mm"] - aligned["travel_xy_mm"]
    report["comparison"] = {
        "travel_reduction_mm": reduction,
        "travel_reduction_percent": 100 * reduction / baseline["travel_xy_mm"]
                                    if baseline["travel_xy_mm"] > 0 else None,
        "extruding_xy_change_mm": aligned["extruding_xy_mm"] - baseline["extruding_xy_mm"],
        "forward_filament_change_mm": aligned["forward_filament_mm"] - baseline["forward_filament_mm"],
        "retracted_filament_change_mm": aligned["retracted_filament_mm"] - baseline["retracted_filament_mm"],
        "observed_lower_travel": reduction > 0,
        "coverage_measured": False,
        "physical_manufacturing_acceptance": False,
    }
    CORE.write_json(output / "spiral-recipe-evidence.json", report)
    print(json.dumps(report["comparison"], sort_keys=True))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="operation", required=True)
    prep = sub.add_parser("prepare")
    for name in ("target", "package", "evidence", "required-cli", "output"):
        prep.add_argument("--" + name, type=Path, required=True)
    coll = sub.add_parser("collect")
    coll.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.operation == "prepare":
            prepare(args.target, args.package, args.evidence, args.required_cli, args.output)
        else:
            collect(args.output)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        print("Spiral recipe experiment failed: " + str(error), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
