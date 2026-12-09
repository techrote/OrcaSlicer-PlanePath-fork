#!/usr/bin/env python3
"""Qualify an already built evaluator against native projects from the same source.

This harness never rebuilds the application. It preserves the original native
projects and records explicit placed copies for on-bed CLI export. The prepare
phase verifies identity and records the exact inputs; collect requires successful
CLI exits and accounts for the new linear G-code. Physical acceptance is not
inferred from this check.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET
import zipfile

SHA40 = re.compile(r"^[0-9a-f]{40}$")
SHA64 = re.compile(r"^[0-9a-f]{64}$")
PATTERNS = ("org.planepath.hilbert", "org.planepath.seeded-ribbon")


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def read_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write_json(path: Path, value) -> None:
    path.write_text(json.dumps(value, indent=2, sort_keys=True, allow_nan=False) + "\n",
                    encoding="utf-8")


def exact(value, expected, label: str) -> None:
    if value != expected:
        raise ValueError(f"{label} mismatch: expected {expected!r}, found {value!r}")


def place_native_project(source: Path, destination: Path) -> dict:
    """Place the known single-instance origin fixture; preserve every setting and mesh byte."""
    if source.resolve() == destination.resolve():
        raise ValueError("placement must preserve the original native project")
    original_sha = sha256(source)
    member = "3D/3dmodel.model"
    with zipfile.ZipFile(source) as archive:
        if len(archive.namelist()) != len(set(archive.namelist())):
            raise ValueError("native project has duplicate ZIP entries")
        if archive.getinfo(member).file_size > 16 * 1024 * 1024:
            raise ValueError("native model XML exceeds fixture bound")
        original = archive.read(member)
        text = original.decode("utf-8")
        model = ET.fromstring(original)
        exact(model.attrib.get("unit"), "millimeter", "native model units")
        ns = "{http://schemas.microsoft.com/3dmanufacturing/core/2015/02}"
        items = model.findall(ns + "build/" + ns + "item")
        if len(items) != 1:
            raise ValueError("placement recipe requires one native build instance")
        before_text = items[0].attrib.get("transform", "")
        before = [float(token) for token in before_text.split()]
        exact(before, [1., 0., 0., 0., 1., 0., 0., 0., 1., 0., 0., 0.],
              "unrotated native origin instance")
        item_matches = list(re.finditer(r"<item\b[^>]*>", text))
        if len(item_matches) != 1:
            raise ValueError("expected one directly editable native build item")
        item = item_matches[0]
        attr = re.search(r'\btransform="([^"]*)"', item.group())
        if attr is None or attr.group(1) != before_text:
            raise ValueError("native build transform is not explicitly represented")
        tokens = before_text.split()
        tokens[9], tokens[10] = "20", "20"
        after_text = " ".join(tokens)
        start, end = item.start() + attr.start(1), item.start() + attr.end(1)
        modified = (text[:start] + after_text + text[end:]).encode("utf-8")
        with zipfile.ZipFile(destination, "x") as output:
            for info in archive.infolist():
                if info.file_size > 16 * 1024 * 1024:
                    raise ValueError("native project member exceeds fixture bound")
                data = modified if info.filename == member else archive.read(info)
                output.writestr(info, data)
    with zipfile.ZipFile(source) as before_zip, zipfile.ZipFile(destination) as after_zip:
        exact(before_zip.namelist(), after_zip.namelist(), "placed project ZIP members")
        for name in before_zip.namelist():
            if name != member:
                exact(before_zip.read(name), after_zip.read(name), "unchanged project member " + name)
        exact(after_zip.read(member), modified, "one-transform placed model XML")
    exact(sha256(source), original_sha, "unchanged native origin project")
    return {
        "source_project_sha256": original_sha, "placed_project_sha256": sha256(destination),
        "changed_member": member, "build_instance": 0, "translation_mm": [20.0, 20.0, 0.0],
        "before_transform": before, "after_transform": [float(token) for token in tokens],
        "mesh_orientation_settings_and_package_parameters_unchanged": True,
        "reason": ("The native origin fixture's unchanged default skirt reaches -2.204mm. "
                   "This explicit instance translation places the same fixture inside its configured bed."),
        "note": "Only the build transform token changes; other XML/member bytes are preserved. ZIP compression may differ.",
    }


def project_identity(path: Path, source_commit: str, selection: str) -> dict:
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        if len(names) != len(set(names)):
            raise ValueError("native project has duplicate ZIP entries")
        config_name = "Metadata/project_settings.config"
        config_info = archive.getinfo(config_name)
        if config_info.file_size > 4 * 1024 * 1024:
            raise ValueError("native project configuration exceeds fixture bound")
        config = json.loads(archive.read(config_name))
        metadata = {}
        for info in archive.infolist():
            if not info.filename.endswith(".model"):
                continue
            if info.file_size > 16 * 1024 * 1024:
                raise ValueError("native model XML exceeds fixture bound")
            model = ET.fromstring(archive.read(info))
            for node in model.iter():
                if node.tag.rsplit("}", 1)[-1] == "metadata":
                    metadata.setdefault(node.attrib.get("name", ""), []).append(node.text or "")
        exact(metadata.get("planepath_source_commit"), [source_commit],
              "native project source")
        invocation = {}
        for prefix in ("top_surface", "bottom_surface", "internal_solid_infill"):
            pattern_key = prefix + "_pattern"
            selection_key = prefix + "_script_pattern"
            params_key = prefix + "_script_params"
            exact(config.get(pattern_key), "scriptedplanepath", pattern_key)
            exact(config.get(selection_key), selection, selection_key)
            params = config.get(params_key)
            if not isinstance(params, str) or not isinstance(json.loads(params), dict):
                raise ValueError(f"{params_key} is not a serialized parameter object")
            invocation[prefix] = {"selection": selection, "parameters": json.loads(params)}
        return invocation


def verify_gcode_invocation(text: str, invocation: dict) -> None:
    values = {}
    for line in text.splitlines():
        match = re.fullmatch(r";\s*(\w+)\s*=\s*(.*)", line)
        if match and match.group(1).endswith(("_pattern", "_script_params")):
            key, value = match.groups()
            if key in values and values[key] != value:
                raise ValueError(f"conflicting G-code configuration field: {key}")
            values[key] = value
    for prefix, expected in invocation.items():
        exact(values.get(prefix + "_pattern"), "scriptedplanepath",
              "G-code " + prefix + "_pattern")
        exact(values.get(prefix + "_script_pattern"), expected["selection"],
              "G-code package selection")
        encoded = values.get(prefix + "_script_params")
        if encoded is None:
            raise ValueError("G-code omits the effective scripted parameters")
        # ConfigOptionString serializes CR, LF, backslash and quotes as C escapes.
        params = json.loads(json.loads('"' + encoded + '"'))
        exact(params, expected["parameters"], "G-code effective scripted parameters")


def gcode_metrics(text: str) -> dict:
    absolute_xyz = absolute_e = True
    known_x = known_y = False
    x = y = z = e = 0.0
    extruding_xy = travel_xy = forward_e = retracted_e = 0.0
    moves = positive_extruding_moves = unknown_origin = homing = 0
    for line_number, line in enumerate(text.splitlines(), 1):
        body = line.split(";", 1)[0].strip()
        if not body:
            continue
        tokens = body.split()
        command = tokens[0].upper()
        if command in ("G20", "G2", "G02", "G3", "G03"):
            raise ValueError(f"unsupported units or arc motion at line {line_number}: {command}")
        if command in ("G90", "G91"):
            absolute_xyz = command == "G90"
            continue
        if command in ("M82", "M83"):
            absolute_e = command == "M82"
            continue
        if command in ("G28", "G29", "G30"):
            known_x = known_y = False
            homing += 1
            continue
        if command == "M200":
            raise ValueError("volumetric extrusion mode is outside this fixture contract")
        if command.startswith("T") and command != "T0":
            raise ValueError("multiple tools are outside this fixture contract")
        if command not in ("G0", "G00", "G1", "G01", "G92"):
            continue
        fields = {}
        for token in tokens[1:]:
            key = token[:1].upper()
            if key not in "XYZEF":
                raise ValueError(f"unsupported linear-motion field at line {line_number}: {token}")
            if key in fields:
                raise ValueError(f"duplicate motion field at line {line_number}: {key}")
            value = float(token[1:])
            if not math.isfinite(value):
                raise ValueError(f"non-finite motion field at line {line_number}")
            fields[key] = value
        if command == "G92":
            if "X" in fields:
                x, known_x = fields["X"], True
            if "Y" in fields:
                y, known_y = fields["Y"], True
            if "Z" in fields:
                z = fields["Z"]
            if "E" in fields:
                e = fields["E"]
            continue
        nx = fields["X"] + (0.0 if absolute_xyz else x) if "X" in fields else x
        ny = fields["Y"] + (0.0 if absolute_xyz else y) if "Y" in fields else y
        nz = fields["Z"] + (0.0 if absolute_xyz else z) if "Z" in fields else z
        ne = fields["E"] + (0.0 if absolute_e else e) if "E" in fields else e
        next_known_x = known_x or (absolute_xyz and "X" in fields)
        next_known_y = known_y or (absolute_xyz and "Y" in fields)
        distance, de = math.hypot(nx - x, ny - y), ne - e
        if not all(math.isfinite(value) for value in (nx, ny, nz, ne, distance, de)):
            raise ValueError(f"non-finite accumulated motion at line {line_number}")
        if de > 1e-8:
            forward_e += de
        elif de < -1e-8:
            retracted_e -= de
        if known_x and known_y and next_known_x and next_known_y:
            if de > 1e-8:
                extruding_xy += distance
                positive_extruding_moves += int(distance > 1e-8)
            else:
                travel_xy += distance
        elif "X" in fields or "Y" in fields:
            unknown_origin += 1
        x, y, z, e = nx, ny, nz, ne
        known_x, known_y = next_known_x, next_known_y
        moves += 1
    if not all(math.isfinite(value) for value in (extruding_xy, travel_xy, forward_e, retracted_e)):
        raise ValueError("non-finite accumulated G-code metrics")
    return {
        "linear_moves": moves,
        "positive_extruding_xy_moves": positive_extruding_moves,
        "extruding_xy_mm": extruding_xy,
        "travel_xy_mm": travel_xy,
        "forward_filament_mm": forward_e,
        "retracted_filament_mm": retracted_e,
        "unknown_origin_segments": unknown_origin,
        "homing_or_probe_commands": homing,
        "unhandled_arc_moves": 0,
        "method": "Single-tool millimetre linear G-code; unknown-origin and firmware homing motion excluded",
    }


def prepare(target_path: Path, package: Path, evidence: Path, output: Path) -> None:
    target = read_json(target_path)
    exact(target.get("project_recipe"), {"build_instance_translation_mm": [20, 20, 0]},
          "explicit placed-project recipe")
    package, evidence = package.resolve(strict=True), evidence.resolve(strict=True)
    # The launcher changes cwd to the package; every invocation path must be absolute.
    output = output.resolve()
    expected = target["source_merge_sha"]
    if not SHA40.fullmatch(expected) or not SHA40.fullmatch(target["source_tree_sha"]):
        raise ValueError("target source commit/tree must be complete SHA-1 identities")
    manifest_path = package / "PLANEPATH-EVALUATOR.json"
    manifest = read_json(manifest_path)
    exact(manifest.get("schema"), 1, "evaluator manifest schema")
    exact(manifest.get("repository"), target["repository"], "evaluator repository")
    exact(manifest.get("source_commit"), expected, "evaluator source")
    exact(manifest.get("source_tree"), target["source_tree_sha"], "evaluator source tree")
    exact(str(manifest.get("workflow_run")), str(target["source_run_id"]), "evaluator workflow")
    exact(str(manifest.get("workflow_attempt")), str(target["source_run_attempt"]), "evaluator attempt")
    exact(manifest.get("architecture"), "x64", "evaluator architecture")
    exact(manifest.get("entrypoint"), "000-PlanePath.bat", "evaluator launcher")
    exact(manifest.get("lua_profile", {}).get("revision"), target["lua_revision"], "Lua profile")
    exact(manifest["lua_profile"].get("static_archive_sha256"),
          target["lua_static_archive_sha256"], "linked Lua archive")
    if not SHA64.fullmatch(target["lua_static_archive_sha256"]):
        raise ValueError("target linked Lua archive digest is malformed")
    if (package / "userdata").exists():
        raise ValueError("packaged CLI qualification requires a fresh isolated profile")
    report_path = evidence / "gcode-metrics.json"
    native = read_json(report_path)
    exact(native.get("source_commit"), expected, "native evidence source")
    rows = native.get("rows", [])
    cases = []
    output.mkdir(parents=True, exist_ok=False)
    placed_directory = output / "placed-projects"
    placed_directory.mkdir()
    for pattern in PATTERNS:
        matches = [row for row in rows if row.get("pattern") == pattern]
        if len(matches) != 1:
            raise ValueError(f"expected exactly one native evidence row for {pattern}")
        row = matches[0]
        exact(row.get("native_project_roundtrip"), True, "native project roundtrip")
        slug = pattern.rsplit(".", 1)[-1]
        selection = row["selection"]
        if not re.fullmatch(re.escape(pattern) + r"@[A-Za-z0-9._+-]+#[0-9a-f]{64}", selection):
            raise ValueError("native evidence lacks an exact package/version/content pin")
        native_project = evidence / (slug + "-project.3mf")
        invocation = project_identity(native_project, expected, selection)
        project = placed_directory / (slug + "-placed.3mf")
        placement = place_native_project(native_project, project)
        exact(project_identity(project, expected, selection), invocation,
              "unchanged placed package selections and parameters")
        destination = output / slug
        destination.mkdir()
        cases.append({
            "pattern": pattern, "selection": selection,
            "project": str(project), "project_sha256": sha256(project),
            "source_native_project": str(native_project),
            "source_native_project_sha256": sha256(native_project), "placement_recipe": placement,
            "invocation": invocation, "output": str(destination),
            "log": str(output / (slug + "-cli.log")),
            "native_reference_metrics": row.get("reloaded_project_metrics", {}),
        })
    plan = {
        "schema": 1, "target": target, "source_commit": expected,
        "harness_source_commit": os.environ.get("GITHUB_SHA", "local"),
        "harness_workflow_run": os.environ.get("GITHUB_RUN_ID", "local"),
        "evaluator_manifest_sha256": sha256(manifest_path),
        "executable_sha256": sha256(package / "orca-slicer.exe"),
        "native_evidence_sha256": sha256(report_path),
        "entrypoint": str(package / "000-PlanePath.bat"),
        "physical_manufacturing_acceptance": False, "cases": cases,
    }
    write_json(output / "invocation.json", plan)
    write_json(output / "placement-recipes.json",
               {case["pattern"]: case["placement_recipe"] for case in cases})
    print(f"Verified exact source inputs and explicit placed copies for {len(cases)} CLI slices from {expected}")


def collect(output: Path) -> None:
    plan = read_json(output / "invocation.json")
    exits = read_json(output / "cli-exits.json")
    by_pattern = {item["pattern"]: item for item in exits}
    if len(exits) != len(plan["cases"]) or len(by_pattern) != len(exits):
        raise ValueError("missing or duplicate CLI exit records")
    results = []
    failures = []
    for case in plan["cases"]:
        result = dict(case)
        status = by_pattern.get(case["pattern"])
        result["exit"] = status
        try:
            if status is None or status.get("exit_code") != 0:
                raise ValueError("packaged CLI did not exit successfully")
            exact(sha256(Path(case["project"])), case["project_sha256"], "unchanged qualified project")
            if "source_native_project" in case:
                exact(sha256(Path(case["source_native_project"])), case["source_native_project_sha256"],
                      "unchanged original native project")
            gcode = Path(case["output"]) / "plate_1.gcode"
            if not gcode.is_file() or gcode.stat().st_size == 0:
                raise ValueError("packaged CLI did not produce a new plate_1.gcode")
            text = gcode.read_text(encoding="utf-8-sig")
            verify_gcode_invocation(text, case["invocation"])
            metrics = gcode_metrics(text)
            if metrics["positive_extruding_xy_moves"] == 0 or metrics["forward_filament_mm"] <= 0:
                raise ValueError("packaged CLI output lacks positive linear XY extrusion")
            result["gcode"] = str(gcode)
            result["gcode_sha256"] = sha256(gcode)
            result["metrics"] = metrics
            result["status"] = "passed"
        except (OSError, ValueError) as error:
            result["status"] = "failed"
            result["error"] = str(error)
            failures.append(case["pattern"] + ": " + str(error))
        results.append(result)
    plan["cases"] = results
    plan["status"] = "failed" if failures else "passed"
    write_json(output / "packaged-cli-evidence.json", plan)
    if failures:
        raise ValueError("; ".join(failures))
    print(f"Actual packaged CLI produced valid linear extrusion for {len(results)} pinned native projects")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="operation", required=True)
    preparation = sub.add_parser("prepare")
    for argument in ("target", "package", "evidence", "output"):
        preparation.add_argument("--" + argument, type=Path, required=True)
    collection = sub.add_parser("collect")
    collection.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.operation == "prepare":
            prepare(args.target, args.package, args.evidence, args.output)
        else:
            collect(args.output)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile, ET.ParseError) as error:
        print(f"Packaged CLI qualification failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
