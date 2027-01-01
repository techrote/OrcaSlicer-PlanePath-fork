#!/usr/bin/env python3
"""Compare raw pattern artifacts without executing or modifying their geometry.

A ZIP from planepath_patterns.yml or its extracted root is accepted. The report
keeps raw float64 identity separate from a numerical projection onto Orca's
integer coordinate grid. This is an offline comparison, not native clipping,
extrusion evaluation, or a physical manufacturing acceptance test.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys
import zipfile


SCALE_MM = 1e-6
MAX_SAMPLE_BYTES = 16 * 1024 * 1024


def check(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def sequence_hash(points, integer=False) -> str:
    digest = hashlib.sha256()
    encoding = "<qq" if integer else "<dd"
    for point in points:
        digest.update(struct.pack(encoding, *point))
    return digest.hexdigest()


def read_artifact(path: Path) -> dict:
    samples = {}
    source = {}
    matrix = None

    def accept(name: str, data: bytes) -> None:
        nonlocal source, matrix
        check(len(data) <= MAX_SAMPLE_BYTES, f"{path}: oversized JSON entry {name}")
        item = json.loads(data)
        if Path(name).name == "pattern-source.json":
            check(not source, f"{path}: duplicate build provenance")
            source = item
        elif Path(name).name == "pattern-library-results.json":
            check(matrix is None, f"{path}: duplicate property matrix")
            matrix = item
        elif isinstance(item, dict) and isinstance(item.get("id"), str) and "points" in item:
            identity = item["id"]
            check(identity not in samples, f"{path}: duplicate sample {identity}")
            points = item["points"]
            check(isinstance(points, list) and 2 <= len(points) <= 100000,
                  f"{path}: invalid point count for {identity}")
            for point in points:
                check(isinstance(point, list) and len(point) == 2,
                      f"{path}: invalid point record for {identity}")
                check(all(isinstance(value, (int, float)) and not isinstance(value, bool)
                          and math.isfinite(value) for value in point),
                      f"{path}: non-finite or non-numeric coordinate for {identity}")
            actual_hash = sequence_hash(points)
            check(item.get("metrics", {}).get("sequence_sha256_float64le") == actual_hash,
                  f"{path}: coordinate hash does not match recorded evidence for {identity}")
            check(item.get("metrics", {}).get("point_count") == len(points),
                  f"{path}: point count does not match recorded evidence for {identity}")
            samples[identity] = item

    if path.is_dir():
        for member in sorted(path.rglob("*.json")):
            check(member.stat().st_size <= MAX_SAMPLE_BYTES,
                  f"{path}: oversized JSON entry {member}")
            accept(str(member.relative_to(path)), member.read_bytes())
    else:
        with zipfile.ZipFile(path) as archive:
            for member in archive.infolist():
                if member.is_dir() or not member.filename.endswith(".json"):
                    continue
                check(member.file_size <= MAX_SAMPLE_BYTES,
                      f"{path}: oversized JSON entry {member.filename}")
                accept(member.filename, archive.read(member))
    check(bool(samples), f"{path}: no raw pattern samples")
    if matrix is not None:
        check(matrix.get("status") == "pass", f"{path}: property matrix did not pass")
        check(matrix.get("package_count") == len(samples),
              f"{path}: artifact is missing declared package samples")
        check({entry["id"] for entry in matrix["patterns"]} == set(samples),
              f"{path}: matrix/sample package identities differ")
    return {"path": str(path), "source": source, "samples": samples,
            "matrix_present": matrix is not None}


def snap(points, scale_out: float):
    # Match InfillPolylineOutput::scaled: floor(raw * scale_out + 0.5).
    # Python round() uses a different halfway rule and must not be used here.
    result = []
    for point in points:
        scaled = []
        for value in point:
            output = math.floor(value * scale_out + 0.5)
            check(-(1 << 63) < output < (1 << 63) - 1,
                  "coordinate projection exceeds the bounded int64 output domain")
            scaled.append(output)
        result.append(scaled)
    return result


def compare_sequences(left, right, integer=False) -> dict:
    same_count = len(left) == len(right)
    left_hash = sequence_hash(left, integer)
    right_hash = sequence_hash(right, integer)
    deltas = [abs(a - b) for p, q in zip(left, right) for a, b in zip(p, q)] if same_count else []
    return {
        "reference_points": len(left),
        "candidate_points": len(right),
        "same_point_count": same_count,
        "reference_sequence_sha256": left_hash,
        "candidate_sequence_sha256": right_hash,
        "identical_sequence": same_count and left_hash == right_hash,
        "changed_coordinates_numeric": sum(delta != 0 for delta in deltas) if same_count else None,
        "maximum_coordinate_difference": max(deltas, default=0) if same_count else None,
    }


def compare_artifacts(reference: dict, candidate: dict, scales: list[tuple[str, float]]) -> dict:
    first, second = reference["samples"], candidate["samples"]
    check(set(first) == set(second), "artifacts contain different package sets")
    left_source, right_source = reference["source"], candidate["source"]
    has_provenance = all(source.get("source_commit") and source.get("source_tree")
                         for source in (left_source, right_source))
    if has_provenance:
        check(left_source["source_commit"] == right_source["source_commit"],
              "artifacts were built from different commits")
        check(left_source["source_tree"] == right_source["source_tree"],
              "artifacts were built from different source trees")
        basis = "matching recorded Git commit and tree; checkout byte hashes are reported separately"
    else:
        basis = "matching exact per-package Lua and manifest byte hashes; build provenance unavailable"

    rows = []
    for identity in sorted(first):
        left, right = first[identity], second[identity]
        for field in ("version", "context", "parameters"):
            check(field in left and field in right and left[field] == right[field],
                  f"{identity}: different or missing invocation {field}")
        hashes_equal = all(left.get(field) and left[field] == right.get(field)
                           for field in ("source_sha256", "manifest_sha256"))
        if not has_provenance:
            check(hashes_equal, f"{identity}: package bytes differ without matching build provenance")
        projections = []
        for label, scale_out in scales:
            result = compare_sequences(snap(left["points"], scale_out),
                                       snap(right["points"], scale_out), integer=True)
            result.update({"label": label, "scale_out_native_units_per_grid": scale_out,
                           "grid_step_mm": scale_out * SCALE_MM,
                           "difference_units": "integer Orca coordinate units (1e-6 mm)"})
            projections.append(result)
        rows.append({
            "id": identity, "version": left["version"],
            "context": left["context"], "parameters": left["parameters"],
            "package_bytes_identical": hashes_equal,
            "reference_source_sha256": left.get("source_sha256"),
            "candidate_source_sha256": right.get("source_sha256"),
            "reference_manifest_sha256": left.get("manifest_sha256"),
            "candidate_manifest_sha256": right.get("manifest_sha256"),
            "raw_float64le": compare_sequences(left["points"], right["points"]),
            "integer_grid_projections": projections,
        })
    return {
        "schema": 1,
        "method": "Offline comparison of executed raw coordinate evidence; no script or slicer execution",
        "comparison_basis": basis,
        "reference": {k: reference[k] for k in ("path", "source", "matrix_present")},
        "candidate": {k: candidate[k] for k in ("path", "source", "matrix_present")},
        "package_count": len(rows),
        "identical_package_byte_count": sum(row["package_bytes_identical"] for row in rows),
        "identical_raw_float64_count": sum(row["raw_float64le"]["identical_sequence"] for row in rows),
        "all_requested_integer_projections_identical": (
            all(projection["identical_sequence"] for row in rows
                for projection in row["integer_grid_projections"]) if scales else None),
        "projection_scope": (
            "Only the requested raw samples and scale coefficients are compared. "
            "Native polygon clipping, output ordering, rotation, extrusion and G-code are not evaluated. "
            "Agreement here does not prove agreement for all inputs or rounding boundaries."),
        "reproducibility_contract": (
            "Identical inputs on the same build must repeat exactly. Cross-platform libm results "
            "may differ in low floating-point bits; no universal raw bitwise guarantee is asserted."),
        "physical_manufacturing_acceptance": False,
        "rows": rows,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="Reference artifact ZIP or extracted root")
    parser.add_argument("candidate", type=Path, help="Candidate artifact ZIP or extracted root")
    parser.add_argument("--grid-step-mm", action="append", type=float, default=[],
                        help="Project raw grid coordinates with this mm/grid scale; repeatable")
    parser.add_argument("--scale-out", action="append", type=float, default=[],
                        help="Use an exact native units/grid coefficient; repeatable")
    parser.add_argument("--require-raw-identical", action="store_true")
    parser.add_argument("--require-snapped-identical", action="store_true")
    parser.add_argument("--require-package-bytes-identical", action="store_true")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    scales = [(f"grid-step-mm={step!r}", step / SCALE_MM) for step in args.grid_step_mm]
    scales += [(f"scale-out={scale!r}", scale) for scale in args.scale_out]
    try:
        check(all(math.isfinite(scale) and scale > 0 for _, scale in scales),
              "projection scales must be finite and positive")
        check(not args.require_snapped_identical or bool(scales),
              "--require-snapped-identical needs at least one projection scale")
        report = compare_artifacts(read_artifact(args.reference), read_artifact(args.candidate), scales)
        failed = (
            (args.require_raw_identical and
             report["identical_raw_float64_count"] != report["package_count"]) or
            (args.require_package_bytes_identical and
             report["identical_package_byte_count"] != report["package_count"]) or
            (args.require_snapped_identical and
             not report["all_requested_integer_projections_identical"]))
        report["requested_gate_status"] = "fail" if failed else "pass"
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(json.dumps({key: report[key] for key in (
            "package_count", "identical_package_byte_count", "identical_raw_float64_count",
            "all_requested_integer_projections_identical", "requested_gate_status")}))
        return int(failed)
    except (ValueError, KeyError, TypeError, OSError, zipfile.BadZipFile) as error:
        print(f"Artifact comparison failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
