#!/usr/bin/env python3
"""Validate actual Lua-generated raw paths and retain reviewable examples.

The executable is built from production ScriptRuntime.cpp and exact pinned Lua.
This script does not replace Orca clipping, flow, G-code generation, or physical
qualification. Its continuity and topology checks concern the raw source path.
"""
from __future__ import annotations

import argparse
from collections import defaultdict
import hashlib
import html
import json
import math
from pathlib import Path
import struct
import subprocess
import sys


def check(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def digest_points(points: list[list[float]]) -> str:
    digest = hashlib.sha256()
    for x, y in points:
        digest.update(struct.pack("<dd", x, y))
    return digest.hexdigest()


def cross(a, b, c) -> float:
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def nonadjacent_intersection(a, b, c, d) -> bool:
    # Tests use moderate finite domains. The epsilon only handles roundoff at
    # vertices; any positive-length overlap or transverse crossing is invalid.
    eps = 1e-9
    if max(a[0], b[0]) < min(c[0], d[0]) - eps or max(c[0], d[0]) < min(a[0], b[0]) - eps:
        return False
    if max(a[1], b[1]) < min(c[1], d[1]) - eps or max(c[1], d[1]) < min(a[1], b[1]) - eps:
        return False
    ca, cb, cc, cd = cross(a, b, c), cross(a, b, d), cross(c, d, a), cross(c, d, b)
    if ca * cb < -eps * eps and cc * cd < -eps * eps:
        return True
    for value, p, u, v in ((ca, c, a, b), (cb, d, a, b), (cc, a, c, d), (cd, b, c, d)):
        if abs(value) <= eps and min(u[0], v[0]) - eps <= p[0] <= max(u[0], v[0]) + eps and \
                min(u[1], v[1]) - eps <= p[1] <= max(u[1], v[1]) + eps:
            return True
    return False


def assert_no_adjacent_backtracking(points: list[list[float]]) -> None:
    triples = list(zip(points, points[1:], points[2:]))
    if points[0] == points[-1]:
        triples.append((points[-2], points[0], points[1]))
    for i, (a, b, c) in enumerate(triples):
        forward = (b[0] - a[0], b[1] - a[1])
        onward = (c[0] - b[0], c[1] - b[1])
        dot = forward[0] * onward[0] + forward[1] * onward[1]
        # Exact collinearity catches an actual shared segment; a merely sharp
        # turn is not treated as overlap. These fixtures use moderate domains.
        check(cross(a, b, c) != 0 or dot >= 0,
              f"adjacent raw segments at vertex {i + 1} backtrack")


def assert_simple(points: list[list[float]]) -> None:
    assert_no_adjacent_backtracking(points)
    buckets: dict[tuple[int, int], list[int]] = defaultdict(list)
    compared: set[tuple[int, int]] = set()
    closed = points[0] == points[-1]
    cell = 2.0
    for i, (a, b) in enumerate(zip(points, points[1:])):
        cells = [(x, y)
                 for x in range(math.floor(min(a[0], b[0]) / cell), math.floor(max(a[0], b[0]) / cell) + 1)
                 for y in range(math.floor(min(a[1], b[1]) / cell), math.floor(max(a[1], b[1]) / cell) + 1)]
        for cell_id in cells:
            for j in buckets[cell_id]:
                if i - j <= 1 or (closed and j == 0 and i == len(points) - 2) or (j, i) in compared:
                    continue
                compared.add((j, i))
                check(not nonadjacent_intersection(a, b, points[j], points[j + 1]),
                      f"nonadjacent raw segments {j} and {i} intersect")
            buckets[cell_id].append(i)


def metrics(result: dict) -> dict:
    points = result["points"]
    lengths = [math.dist(a, b) for a, b in zip(points, points[1:])]
    turns = 0
    for a, b, c in zip(points, points[1:], points[2:]):
        if abs(cross(a, b, c)) > 1e-9:
            turns += 1
    return {
        "stage": "raw generator before Orca clipping",
        "point_count": len(points),
        "path_length_grid": sum(lengths),
        "minimum_segment_grid": min(lengths),
        "maximum_segment_grid": max(lengths),
        "endpoint_separation_grid": math.dist(points[0], points[-1]),
        "turn_vertices": turns,
        "bounds_grid": [min(p[0] for p in points), min(p[1] for p in points),
                        max(p[0] for p in points), max(p[1] for p in points)],
        "sequence_sha256_float64le": digest_points(points),
        **{key: result[key] for key in ("instructions", "native_work", "vm_peak_bytes",
                                       "output_peak_bytes", "elapsed_ms")},
    }


def svg_preview(points: list[list[float]], name: str) -> str:
    xs, ys = zip(*points)
    x0, y0, x1, y1 = min(xs), min(ys), max(xs), max(ys)
    width, height = max(x1 - x0, 1), max(y1 - y0, 1)
    pad = max(width, height) * 0.04
    colors = ["#0e7490", "#0284c7", "#2563eb", "#4f46e5", "#7c3aed", "#a855f7", "#db2777", "#e11d48"]
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{x0-pad} {y0-pad} {width+2*pad} {height+2*pad}" role="img">',
           f"<title>{html.escape(name)}: actual raw Lua output</title>",
           '<desc>One source path before native Orca clipping. Green marks the start; orange marks the end.</desc>',
           f'<rect x="{x0-pad}" y="{y0-pad}" width="{width+2*pad}" height="{height+2*pad}" fill="#f8fafc"/>',
           f'<g fill="none" stroke-width="{max(width, height)*0.004}" stroke-linejoin="round" stroke-linecap="round">']
    chunk = max(1, math.ceil((len(points) - 1) / len(colors)))
    for index, start in enumerate(range(0, len(points) - 1, chunk)):
        coords = " ".join(f"{x:.9g},{y:.9g}" for x, y in points[start:min(start + chunk + 1, len(points))])
        out.append(f'<polyline stroke="{colors[index % len(colors)]}" points="{coords}"/>')
    out.append("</g>")
    for point, color in ((points[0], "#16a34a"), (points[-1], "#f97316")):
        out.append(f'<circle cx="{point[0]}" cy="{point[1]}" r="{max(width, height)*0.012}" fill="{color}"/>')
    out.append("</svg>")
    return "\n".join(out)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("executable", type=Path)
    parser.add_argument("patterns", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    invocations = 0
    cases: list[dict] = []
    defaults_evidence: list[dict] = []

    def execute(package, values=None, size=(24.0, 16.0), offset=(0.0, 0.0),
                resolution=0.05, layer=0, point_limit=None):
        nonlocal invocations
        manifest, source_path = package
        params = {p["name"]: p["default"] for p in manifest["parameters"]}
        if values:
            params.update(values)
        x0, y0 = offset
        argv = [str(args.executable), "--generate", str(source_path),
                str(x0), str(y0), str(x0 + size[0]), str(y0 + size[1]),
                str(resolution), manifest.get("domain", "rectangle"), str(layer)]
        for param in sorted(manifest["parameters"], key=lambda p: p["name"]):
            value = params[param["name"]]
            kind = param["type"]
            if kind in ("integer", "number"):
                argv += ["number", param["name"], str(value)]
            elif kind == "boolean":
                argv += ["boolean", param["name"], str(value).lower()]
            else:
                argv += ["enum", param["name"], value]
        if point_limit is not None:
            argv += ["limit", "points", str(point_limit)]
        process = subprocess.run(argv, check=True, capture_output=True, text=True, timeout=30)
        invocations += 1
        check(len(process.stdout) < 16 * 1024 * 1024, "fixture output exceeds test transport bound")
        return json.loads(process.stdout)

    def validate(result, simple=True):
        check(result["ok"], result["diagnostic"])
        points = result["points"]
        check(2 <= len(points) <= 100000, "point count outside bounded path contract")
        check(all(math.isfinite(x) and math.isfinite(y) for x, y in points), "non-finite coordinate")
        check(all(math.dist(a, b) > 1e-10 for a, b in zip(points, points[1:])), "zero-information segment")
        check(result["vm_live_blocks"] == 0, "Lua blocks survived teardown")
        check(result["instructions"] <= 4000000, "instruction accounting exceeds host budget")
        check(result["native_work"] <= 300000, "native-work accounting exceeds host budget")
        check(result["output_peak_bytes"] <= 2 * 1024 * 1024, "output allocation exceeds host budget")
        if simple:
            assert_simple(points)

    def test(name, fn):
        try:
            fn()
            cases.append({"name": name, "status": "pass"})
        except Exception as error:
            cases.append({"name": name, "status": "fail", "reason": str(error)})
            print(f"FAIL {name}: {error}", file=sys.stderr, flush=True)

    packages = []
    for path in sorted(args.patterns.glob("*/pattern.json")):
        manifest = json.loads(path.read_text(encoding="utf-8"))
        check(manifest["entry"] == "main.lua", "unexpected package entry")
        packages.append((manifest, path.parent / "main.lua"))
    check(len(packages) >= 14, "the complete pattern library is missing")
    by_id = {manifest["id"]: (manifest, source) for manifest, source in packages}

    for package in packages:
        manifest, source_path = package
        slug = source_path.parent.name
        for size in ((24, 16), (7, 41), (1.25, 2.75), (0, 0)):
            test(f"{slug}/bounds/{size}", lambda size=size: validate(execute(package, size=size)))

        def repeatability():
            first, second = execute(package), execute(package)
            validate(first)
            check(first["points"] == second["points"], "repeat sequence differs")
            shifted = execute(package, offset=(-7, 11))
            validate(shifted)
            check(len(first["points"]) == len(shifted["points"]), "translation changed count")
            error = max(max(abs(a[0] - (b[0] + 7)), abs(a[1] - (b[1] - 11)))
                        for a, b in zip(first["points"], shifted["points"]))
            check(error < 1e-11, "translation changed local geometry")
            sample = {"id": manifest["id"], "name": manifest["name"], "version": manifest["version"],
                      "source_sha256": hashlib.sha256(source_path.read_bytes()).hexdigest(),
                      "manifest_sha256": hashlib.sha256(source_path.with_name("pattern.json").read_bytes()).hexdigest(),
                      "context": {"min_x": 0, "min_y": 0, "max_x": 24, "max_y": 16,
                                  "resolution": 0.05, "layer_index": 0},
                      "parameters": {p["name"]: p["default"] for p in manifest["parameters"]},
                      "metrics": metrics(first), "points": first["points"]}
            defaults_evidence.append({k: v for k, v in sample.items() if k != "points"})
            (args.output / f"{slug}.json").write_text(json.dumps(sample, indent=2) + "\n", encoding="utf-8")
            (args.output / f"{slug}.svg").write_text(svg_preview(first["points"], manifest["name"]), encoding="utf-8")

        test(f"{slug}/repeat-and-translation", repeatability)
        for param in manifest["parameters"]:
            if param["type"] in ("integer", "number"):
                values = [param["min"], param["max"]]
            elif param["type"] == "boolean":
                values = [not param["default"]]
            else:
                values = [v for v in param["values"] if v != param["default"]]
            for value in values:
                test(f"{slug}/parameter/{param['name']}={value}",
                     lambda name=param["name"], value=value: validate(execute(package, {name: value})))

        def excessive():
            result = execute(package, size=(100000, 100000))
            check(not result["ok"], "excessive domain accepted")
            check(not result["points"], "rejection retained a partial path")
            check(result["vm_live_blocks"] == 0, "rejected invocation leaked Lua blocks")

        test(f"{slug}/excessive-domain-rollback", excessive)

    def adjacent_overlap_regression():
        for points in ([[7, 8], [16, 8], [8, 8]],
                       [[8, 8], [8, 16], [8, 9]],
                       [[17, 8], [8, 8], [16, 8]],
                       [[8, 16], [8, 8], [8, 15]]):
            try:
                assert_simple(points)
            except ValueError as error:
                check("backtrack" in str(error), "wrong adjacent-overlap diagnostic")
            else:
                raise ValueError("adjacent retrace escaped the simplicity check")

    test("geometry/adjacent-backtracking-regression", adjacent_overlap_regression)
    spiral = by_id["org.planepath.rectangular-spiral"]
    for pitch in (0.75, 1.0, 2.0):
        for remnant in (0.0, 0.125, 0.875):
            for vertical in (False, True):
                size = (((16 + remnant) * pitch, 24 * pitch) if vertical else
                        (24 * pitch, (16 + remnant) * pitch))
                if remnant == 0:
                    endpoint = (8 * pitch, 16 * pitch) if vertical else (16 * pitch, 8 * pitch)
                else:
                    endpoint = (8 * pitch, 9 * pitch) if vertical else (8 * pitch, (8 + remnant) * pitch)
                for clockwise in (False, True):
                    expected = (size[0] - endpoint[0], endpoint[1]) if clockwise else endpoint

                    def terminal_strip(size=size, pitch=pitch, remnant=remnant,
                                       clockwise=clockwise, expected=expected):
                        result = execute(spiral, {"pitch": pitch, "clockwise": clockwise}, size=size)
                        validate(result)
                        check(math.dist(result["points"][-1], expected) < 1e-10,
                              "terminal strip was dropped, reversed or extended")
                        if remnant == 0:
                            check(abs(metrics(result)["path_length_grid"] - 424 * pitch) < 1e-9,
                                  "collapsed terminal strip was not traversed exactly once")

                    test(f"rectangular-spiral/terminal-strip/{size}/pitch={pitch}/clockwise={clockwise}",
                         terminal_strip)

    for slug, side, closed in (("hilbert", 32, False), ("peano", 27, False), ("moore", 32, True)):
        package = by_id["org.planepath." + slug]

        def hamiltonian(package=package, side=side, closed=closed):
            result = execute(package)
            validate(result)
            points = result["points"]
            check(len(points) == side * side + int(closed), "incorrect finite-order point count")
            check(len({tuple(p) for p in points}) == side * side, "repeated or missing lattice site")
            check(all(abs(abs(a[0] - b[0]) + abs(a[1] - b[1]) - 1) < 1e-12
                      for a, b in zip(points, points[1:])), "non-unit recursive join")
            check((points[0] == points[-1]) == closed, "unexpected endpoint topology")

        test(f"{slug}/Hamiltonian-cover", hamiltonian)

    for slug in ("sine-ribbon", "chirp-ribbon", "layer-braid", "seeded-ribbon"):
        package = by_id["org.planepath." + slug]

        def resolution(package=package):
            coarse, fine = execute(package), execute(package, resolution=0.005)
            validate(fine)
            check(len(fine["points"]) >= len(coarse["points"]), "finer resolution reduced detail")
            rejected = execute(package, resolution=1e-10)
            check(not rejected["ok"], "overfine request silently accepted")
            check(not rejected["points"], "overfine request retained partial output")

        test(f"{slug}/resolution-and-rejection", resolution)

    for slug, values in (("layer-braid", {}), ("diagonal-zigzag", {"alternate_layers": True}),
                         ("fan-meander", {"alternate_layers": True}), ("seeded-ribbon", {"layer_shift": 0.125})):
        package = by_id["org.planepath." + slug]
        test(f"{slug}/explicit-layer-variation",
             lambda package=package, values=values: check(
                 execute(package, values, layer=0)["points"] != execute(package, values, layer=1)["points"],
                 "explicit layer change did not alter path"))
    seeded = by_id["org.planepath.seeded-ribbon"]
    test("seeded-ribbon/explicit-seed-variation",
         lambda: check(execute(seeded, {"seed": 1})["points"] != execute(seeded, {"seed": 2})["points"],
                       "distinct seed did not alter path"))

    bounded = by_id["org.planepath.bounded-edge-raster"]
    legacy_bias = by_id["org.planepath.edge-bias"]
    long_axis = by_id["org.planepath.long-axis-raster"]

    def bounded_gap_case(size, axis, bias, offset):
        result = execute(bounded, {"axis": axis, "bias": bias},
                         size=size, offset=offset)
        validate(result)
        w, h = (max(1, n) for n in size)
        swap = axis == "y" or (axis == "auto" and h > w)
        along, across = (1, 0) if swap else (0, 1)
        extent_along, extent_across = (h, w) if swap else (w, h)
        rows = math.ceil(extent_across * (1 + abs(bias)))
        points = result["points"]
        check(len(points) == 2 * (rows + 1), "incorrect compensated lane count")
        positions = []
        for i, (a, b) in enumerate(zip(points[::2], points[1::2])):
            check(abs(a[across] - b[across]) < 1e-10, "stroke changed transverse coordinate")
            expected = (offset[along], offset[along] + extent_along)
            if i % 2:
                expected = expected[::-1]
            check(abs(a[along] - expected[0]) < 1e-10 and abs(b[along] - expected[1]) < 1e-10,
                  "stroke axis or alternating endpoint incorrect")
            positions.append(a[across])
        check(positions[0] == offset[across] and
              positions[-1] == offset[across] + extent_across, "edge rows omitted")
        gaps = [b - a for a, b in zip(positions, positions[1:])]
        check(all(0 < g <= 1 + 1e-10 for g in gaps), "raw transverse gap exceeds one grid unit")
        # A zero bias is exactly the original long-axis raster, not merely
        # similar coordinates. No old package pin has been changed.
        if bias == 0:
            reference = execute(long_axis, {"axis": axis}, size=size, offset=offset)
            check(points == reference["points"], "zero-bias path differs from long-axis reference")

    for size in ((24, 16), (7, 41), (12, 12), (1.25, 2.75), (0, 0)):
        for axis in ("auto", "x", "y"):
            for bias in (-0.6, -0.35, 0, 0.35, 0.6):
                test(f"bounded-edge-raster/gap/{size}/{axis}/{bias}",
                     lambda size=size, axis=axis, bias=bias:
                     bounded_gap_case(size, axis, bias, (-7, 11)))

    def fixed_count_contrast():
        before = execute(legacy_bias, {"bias": -0.35}, size=(24, 16))
        after = execute(bounded, {"axis": "x", "bias": -0.35}, size=(24, 16))
        validate(before)
        validate(after)
        a, b = before["points"][::2], after["points"][::2]
        old_gap = max(q[1] - p[1] for p, q in zip(a, a[1:]))
        new_gap = max(q[1] - p[1] for p, q in zip(b, b[1:]))
        check(old_gap > 1 and new_gap <= 1, "expected matched spacing contrast absent")
        check(len(b) > len(a), "compensation must explicitly increase lane count")
        print(f"bounded-edge-raster contrast: {old_gap:.9f} -> {new_gap:.9f} maximum raw gap")
    test("bounded-edge-raster/matched-fixed-count-contrast", fixed_count_contrast)

    def bounded_budget():
        result = execute(bounded, {"axis": "x", "bias": 0.6}, size=(8, 32000))
        check(not result["ok"] and not result["points"], "compensated count preflight must refuse atomically")
        check(result["vm_live_blocks"] == 0, "compensated count rejection leaked Lua blocks")
    test("bounded-edge-raster/compensated-budget-refusal", bounded_budget)

    def point_budget():
        result = execute(by_id["org.planepath.hilbert"], size=(7, 7), point_limit=16)
        check(not result["ok"], "host point quota accepted")
        check(not result["points"], "host point quota retained partial output")
        check(result["vm_live_blocks"] == 0, "host point quota leaked blocks")

    test("hilbert/host-point-budget-rollback", point_budget)
    failures = [case for case in cases if case["status"] == "fail"]
    report = {"schema": 1, "stage": "raw generator before Orca clipping", "status": "fail" if failures else "pass",
              "package_count": len(packages), "case_count": len(cases), "runtime_invocations": invocations,
              "passed": len(cases) - len(failures), "failed": len(failures),
              "physical_acceptance": "not assessed", "cases": cases, "patterns": defaults_evidence}
    (args.output / "pattern-library-results.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    cards = []
    for sample in defaults_evidence:
        slug = sample["id"].removeprefix("org.planepath.")
        m = sample["metrics"]
        cards.append(f'<article><h2>{html.escape(sample["name"])}</h2><img src="{slug}.svg" alt="{html.escape(sample["name"])} raw path">'
                     f'<p>{m["point_count"]:,} points · {m["path_length_grid"]:.2f} grid units · {m["turn_vertices"]:,} turns</p>'
                     f'<a href="{slug}.json">Exact coordinates and source hashes</a></article>')
    gallery = """<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>PlanePath raw pattern laboratory</title><style>
body{margin:0;background:#0f172a;color:#e2e8f0;font:16px system-ui,sans-serif}
main{max-width:1440px;margin:auto;padding:32px}h1{font-size:36px;margin-bottom:8px}
.lead{max-width:900px;line-height:1.6;color:#cbd5e1}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(300px,1fr));gap:20px}
article{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:18px}
h2{font-size:19px;margin:0 0 14px}img{width:100%;height:280px;object-fit:contain;background:#f8fafc;border-radius:6px}
p{line-height:1.5}a{color:#7dd3fc}code{font-family:monospace}
</style><main><h1>PlanePath pattern laboratory</h1>
<p class="lead">Actual deterministic Lua output from the pinned production sandbox. Each example requests a 24 × 16 local-grid rectangle at resolution 0.05. Recursive patterns may cover a larger square. Colour shows traversal progress; green marks the start and orange the end.</p>
<p class="lead">These previews show raw source paths before Orca clips printable regions, holes and perimeters. They do not show final travel, extrusion volume, complete bead coverage, printed strength or manufacturing acceptance. Open the slicing evaluator for those geometric and extrusion comparisons.</p>
<p><a href="pattern-library-results.json">Complete executed property matrix</a></p><section class="grid">"""
    gallery += "\n".join(cards) + "</section></main></html>\n"
    (args.output / "index.html").write_text(gallery, encoding="utf-8")
    print(json.dumps({key: report[key] for key in ("status", "package_count", "case_count",
                                                  "runtime_invocations", "passed", "failed")}), flush=True)
    for sample in defaults_evidence:
        m = sample["metrics"]
        print(f'{sample["id"]}: {m["point_count"]} points, {m["path_length_grid"]:.6f} grid units, '
              f'{m["instructions"]} VM instructions, {m["native_work"]} native work', flush=True)
    return bool(failures)


if __name__ == "__main__":
    raise SystemExit(main())
