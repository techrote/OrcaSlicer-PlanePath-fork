#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Compare native PlanePath measurements for the same keyed fixture matrix.

Inputs are geometry-metrics.json files produced by the native FFF test. This
compares scalar measurements, not complete centerline sets or path order. Equal
coverage area, length and volume do not prove identical toolpaths. Inputs remain
unchanged; the report records their exact hashes and source commits.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import sys


KEY_FIELDS = ("pattern", "fixture", "requested_angle_radians", "density")
CONTEXT_FIELDS = ("requested_line_width_mm", "layer_height_mm", "region_area_mm2")
GEOMETRY_METRICS = ("coverage_fraction", "path_length_mm", "extrusion_volume_mm3")
FRAGMENT_METRICS = ("fragments", "ordered_fragment_travel_mm")
METRICS = GEOMETRY_METRICS + FRAGMENT_METRICS + (
    "points", "longest_contiguous_fraction", "outside_centerline_mm")
TOLERANCES = {
    "coverage_fraction": 1e-8,
    "path_length_mm": 1e-5,
    "extrusion_volume_mm3": 1e-6,
    "ordered_fragment_travel_mm": 1e-5,
    "fragments": 0,
    "points": 0,
    "longest_contiguous_fraction": 1e-8,
    "outside_centerline_mm": 1e-6,
}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"Duplicate JSON field: {key}")
        result[key] = value
    return result


def finite_number(value, label: str) -> float:
    require(type(value) in (int, float) and math.isfinite(value),
            f"{label} must be a finite number")
    return float(value)


def key_of(row: dict) -> tuple:
    return tuple(row[field] for field in KEY_FIELDS)


def key_object(key: tuple) -> dict:
    return dict(zip(KEY_FIELDS, key))


def read_matrix(path: Path) -> tuple[dict, dict]:
    raw = path.read_bytes()
    data = json.loads(raw.decode("utf-8-sig"), object_pairs_hook=unique_object)
    require(isinstance(data, dict) and data.get("schema") == 1,
            f"{path}: expected native metric schema1")
    require(re.fullmatch(r"[0-9a-f]{40}", data.get("source_commit", "")) is not None,
            f"{path}: expected a complete source commit identity")
    for field in ("method", "travel_definition"):
        require(isinstance(data.get(field), str) and data[field],
                f"{path}: missing measurement definition {field}")
    require(isinstance(data.get("rows"), list) and data["rows"],
            f"{path}: missing native measurement rows")
    indexed = {}
    aliases = {}
    for index, row in enumerate(data["rows"]):
        label = f"{path}: row{index}"
        require(isinstance(row, dict), f"{label}: expected an object")
        row = dict(row)
        # The first native schema1 report labelled the requested width simply
        # line_width_mm. New reports distinguish it from measured flow widths.
        if "line_width_mm" in row:
            require("requested_line_width_mm" not in row or
                    row["requested_line_width_mm"] == row["line_width_mm"],
                    f"{label}: conflicting requested line-width fields")
            row["requested_line_width_mm"] = row["line_width_mm"]
            aliases["line_width_mm"] = "requested_line_width_mm"
        for field in ("pattern", "fixture", "selection"):
            require(isinstance(row.get(field), str) and row[field],
                    f"{label}: missing {field}")
        for field in KEY_FIELDS[2:] + CONTEXT_FIELDS + METRICS:
            value = finite_number(row.get(field), f"{label}.{field}")
            if field != "requested_angle_radians":
                require(value >= 0, f"{label}.{field} must be nonnegative")
        require(0 < row["density"] <= 1, f"{label}: density must be in (0,1]")
        require(all(row[field] > 0 for field in CONTEXT_FIELDS),
                f"{label}: invalid width, height or region area")
        for field in ("fragments", "points"):
            require(type(row[field]) is int and row[field] > 0,
                    f"{label}.{field} must be a positive integer")
        require(type(row.get("geometrically_valid")) is bool,
                f"{label}: missing centerline-validity result")
        for field in ("actual_line_width_mm_range", "actual_mm3_per_mm_range"):
            if field in row:
                values = row[field]
                require(isinstance(values, list) and len(values) == 2,
                        f"{label}.{field} must contain a minimum and maximum")
                low, high = (finite_number(v, f"{label}.{field}") for v in values)
                require(0 < low <= high, f"{label}.{field} is not a positive ordered range")
        key = key_of(row)
        require(key not in indexed, f"{path}: duplicate fixture key {key}")
        indexed[key] = row
    provenance = {
        "path": str(path),
        "sha256": hashlib.sha256(raw).hexdigest(),
        "source_commit": data["source_commit"],
        "method": data.get("method"),
        "travel_definition": data.get("travel_definition"),
        "row_count": len(indexed),
        "legacy_field_aliases_applied": aliases,
    }
    return provenance, indexed


def compare(before_path: Path, after_path: Path) -> dict:
    before_source, before = read_matrix(before_path)
    after_source, after = read_matrix(after_path)
    require(before_source["method"] == after_source["method"] and
            before_source["travel_definition"] == after_source["travel_definition"],
            "Measurement method or travel definition differs")
    require(before.keys() == after.keys(),
            "Fixture keys differ: missing after=" +
            repr(sorted(before.keys() - after.keys())) +
            "; new after=" + repr(sorted(after.keys() - before.keys())))
    rows = []
    for key in sorted(before):
        old, new = before[key], after[key]
        for field in CONTEXT_FIELDS:
            require(old[field] == new[field],
                    f"{key}: measurement context differs for {field}")
        delta = {metric: new[metric] - old[metric] for metric in METRICS}
        changed = [metric for metric in METRICS
                   if abs(delta[metric]) > TOLERANCES[metric]]
        rows.append({
            **key_object(key),
            "context": {field: old[field] for field in CONTEXT_FIELDS},
            "selection_before": old["selection"],
            "selection_after": new["selection"],
            "selection_changed": old["selection"] != new["selection"],
            "actual_flow_before": {field: old[field] for field in
                ("actual_line_width_mm_range", "actual_mm3_per_mm_range") if field in old},
            "actual_flow_after": {field: new[field] for field in
                ("actual_line_width_mm_range", "actual_mm3_per_mm_range") if field in new},
            "before": {metric: old[metric] for metric in METRICS},
            "after": {metric: new[metric] for metric in METRICS},
            "delta_after_minus_before": delta,
            "coverage_delta_percentage_points": 100 * delta["coverage_fraction"],
            "metrics_above_tolerance": changed,
            "geometry_metrics_changed": any(m in changed for m in GEOMETRY_METRICS),
            "fragment_metrics_changed": any(m in changed for m in FRAGMENT_METRICS),
            "centerline_valid_before": old["geometrically_valid"],
            "centerline_valid_after": new["geometrically_valid"],
        })
    summaries = []
    for pattern in sorted({row["pattern"] for row in rows}):
        selected = [row for row in rows if row["pattern"] == pattern]
        summaries.append({
            "pattern": pattern,
            "cases": len(selected),
            "selection_changed_cases": sum(row["selection_changed"] for row in selected),
            "geometry_metric_changes": sum(row["geometry_metrics_changed"] for row in selected),
            "fragment_metric_changes": sum(row["fragment_metrics_changed"] for row in selected),
            "maximum_absolute_deltas": {
                metric: max(abs(row["delta_after_minus_before"][metric]) for row in selected)
                for metric in METRICS},
        })
    return {
        "schema": 1,
        "status": "compared",
        "before": before_source,
        "after": after_source,
        "key_fields": list(KEY_FIELDS),
        "absolute_tolerances": TOLERANCES,
        "comparison_scope": "Scalar native measurements; equality does not prove identical centerline sets, swept unions or path order",
        "change_attribution": "No cause is inferred automatically; inspect package pins and source changes",
        "physical_manufacturing_acceptance": False,
        "row_count": len(rows),
        "geometry_metric_changes": sum(row["geometry_metrics_changed"] for row in rows),
        "fragment_metric_changes": sum(row["fragment_metrics_changed"] for row in rows),
        "invalid_centerline_rows_after": sum(not row["centerline_valid_after"] for row in rows),
        "patterns": summaries,
        "rows": rows,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--require-same-geometry-metrics", action="store_true")
    parser.add_argument("--require-same-fragment-metrics", action="store_true")
    args = parser.parse_args()
    try:
        require(args.output.resolve() not in (args.before.resolve(), args.after.resolve()),
                "Report output must not overwrite either input matrix")
        report = compare(args.before, args.after)
        report["comparer_sha256"] = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
        failures = []
        if args.require_same_geometry_metrics and report["geometry_metric_changes"]:
            failures.append("geometry metrics changed")
        if args.require_same_fragment_metrics and report["fragment_metric_changes"]:
            failures.append("fragment metrics changed")
        if report["invalid_centerline_rows_after"]:
            failures.append("after matrix contains invalid centerlines")
        report["requested_gate_failures"] = failures
        if failures:
            report["status"] = "failed"
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n",
                               encoding="utf-8")
        print(json.dumps({field: report[field] for field in (
            "status", "row_count", "geometry_metric_changes", "fragment_metric_changes",
            "invalid_centerline_rows_after", "requested_gate_failures")}))
        return int(bool(failures))
    except (OSError, ValueError, KeyError, TypeError, OverflowError) as error:
        print(f"Native metric comparison failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
