#!/usr/bin/env python3
"""Read-only estimates of the 15 exact builtin Lua point-count preflights.

Not a Lua interpreter, registry selection pin, clipping, coverage or print check.
Refuse all changed / unknown pattern bytes instead of guessing their formulas.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path

PINS = {
    "bounded-edge-raster": ("0941a8341352f6615cb124dfb6665d4b3a02d21f", "f708593ffe0566b8190e8198a84bd59888079df0"),
    "chevron-meander": ("aa8e4afd9d79813037ff8b14871dfd6018469d72", "9318ac119703ba1983258fd4d6fc1028327b6973"),
    "chirp-ribbon": ("6b36c4d68e5312675aecff88bc2d7ffda26e9612", "49a63a096e6e7063dbb076ae636c1964d1588c83"),
    "diagonal-zigzag": ("2f381eeaf4f05f61ac3fbbf34f4bfbb29f4739ba", "c99c23cf9deb1c90c95b8eb130b16cfdda346ad1"),
    "edge-bias": ("ce88b4ea8d73bab7c6b8a4350863a3ddb33a2a83", "359a1ab3c8cd8dc1e30005e394736fa974e4298a"),
    "fan-meander": ("f26af4a454da51ef799086e4d7cd601089893da5", "c67dd1f5411708762a1b3b802fcb5d95586f0d7b"),
    "hilbert": ("d0a7d1e340caec016afbd94ea5ca2c3d19d15820", "5d70b7c0a738e81e4979e78e5592a77e7a81541f"),
    "lattice-meander": ("50fe0dc11877c9fef1d9021ad9d04ea903f23617", "09ac43ff3627392d1f9eca0a50cbb51df06ecfec"),
    "layer-braid": ("70353d69826377181918b474519467e9f54b32d0", "91816e18c3a6f520f3b0b7745db695623788dc59"),
    "long-axis-raster": ("fb7317ab31bfd246ba2b22a8a432456ca8bad547", "d8d6dde788851bbc04055f7f8121e64635d43173"),
    "moore": ("9a2f07cba315cd7ab8d0dc8e1419d5cbd1bae0f6", "094e2c0e0772ce8ce60912c641c6f51ca123c60c"),
    "peano": ("11b6886902841602e43a2194e1943fcde4057cd6", "89e18e2bcb5dc6de54bc93bfce93f8d4ac5f5956"),
    "rectangular-spiral": ("294c423f94fb2bce52b9a0dc47c23fdfafec6648", "83c2e68cfd61bf7101a1f5a9c8c312365f5f5b54"),
    "seeded-ribbon": ("22635b5036788db79c519a615073d7f60a911c32", "79b7d0935dcc651bc691293e672907de056322e3"),
    "sine-ribbon": ("2a9dca19d0e4626d42985dce8348825a4eabf75b", "b72c393dec8d66a0f10d373bb925b9c7093bf0c2"),
}
SCRIPT_LIMIT = 100_000
GUI_LIMIT = 50_000
ROOT = Path(__file__).resolve().parents[3] / "resources/planepath/patterns"


def git_blob(data):
    return hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()


def checked_manifest(name, root=ROOT):
    if name not in PINS:
        raise ValueError("unknown builtin pattern")
    directory = root / name
    manifest, source = ((directory / file).read_bytes()
                        for file in ("pattern.json", "main.lua"))
    if (git_blob(manifest), git_blob(source)) != PINS[name]:
        raise ValueError("builtin bytes changed; estimate needs source review")
    return json.loads(manifest)


def unique_object(pairs):
    result = {}
    for k, v in pairs:
        if k in result:
            raise ValueError("duplicate JSON key: " + k)
        result[k] = v
    return result


def parameters(manifest, overrides):
    if not isinstance(overrides, dict):
        raise ValueError("parameter overrides must be a JSON object")
    fields = {p["name"]: p for p in manifest["parameters"]}
    if set(overrides) - set(fields):
        raise ValueError("unknown parameter override")
    result = {}
    for k, field in fields.items():
        value = overrides.get(k, field["default"])
        kind = field["type"]
        if kind == "number":
            valid = (type(value) in (float, int) and math.isfinite(value)
                     and field["min"] <= value <= field["max"])
        elif kind == "integer":
            valid = type(value) is int and field["min"] <= value <= field["max"]
        elif kind == "boolean":
            valid = type(value) is bool
        elif kind == "enum":
            valid = type(value) is str and value in field["values"]
        else:
            raise ValueError("unknown schema type")
        if not valid:
            raise ValueError("invalid parameter: " + k)
        result[k] = value
    return result


def estimate(name, width, height, resolution, overrides=None, *, root=ROOT):
    """Bounds are requested *local grid spans*, not mm. Count is a source
    assertion value, exact or conservative; floating-point ceil thresholds
    can differ at the last bit and host quotas are independent.
    """
    for value, low, high in ((width, 0, 1e6), (height, 0, 1e6),
                              (resolution, 1e-9, 1e6)):
        if type(value) not in (float, int) or not math.isfinite(value) or not low <= value <= high:
            raise ValueError("invalid grid span or resolution for this estimator")
    p = parameters(checked_manifest(name, root), {} if overrides is None else overrides)
    w, h = max(1, width), max(1, height)
    exact = True
    axis = None
    if name in ("hilbert", "moore", "peano"):
        radix = 3 if name == "peano" else 2
        side = radix
        while side < max(width + 1, height + 1):
            side *= radix
        points = side * side + (name == "moore")
    elif name in ("long-axis-raster", "bounded-edge-raster", "lattice-meander"):
        swap = p["axis"] == "y" or (p["axis"] == "auto" and h > w)
        axis = "y" if swap else "x"
        if swap:
            w, h = h, w
        if name == "lattice-meander":
            nx, ny = math.ceil(w) + 1, math.ceil(h) + 1
            if nx % 2 == 0:
                nx += 1
            if ny % 2 == 1:
                ny += 1
            points = nx * ny
        else:
            rows = math.ceil(h * (1 + abs(p["bias"]))) if name == "bounded-edge-raster" else math.ceil(h)
            points = 2 * (rows + 1)
    elif name in ("edge-bias", "fan-meander"):
        axis = "x"
        points = 2 * (math.ceil(h) + 1)
    elif name == "diagonal-zigzag":
        exact = False
        points = 2 * (math.ceil((w + h) / math.sqrt(2)) + 1)
    elif name == "rectangular-spiral":
        exact = False
        points = 4 * math.ceil(min(w, h) / (2 * p["pitch"])) + 6
    elif name == "chevron-meander":
        exact = False
        axis = "x"
        count = math.ceil(2 * w / p["wavelength"]) + 2
        points = (math.ceil(h) + 1) * (count + 2)
    else:
        axis = "x"
        a = p["amplitude"]
        if name == "chirp-ribbon":
            k0, k1 = 2 * math.pi / p["wavelength_start"], 2 * math.pi / p["wavelength_end"]
            curvature = a * (max(k0, k1)**2 + abs((k1 - k0) / w))
        else:
            k = 2 * math.pi / p["wavelength"]
            factor = 0.65 + 0.35 * math.sqrt(2)**2 if name == "seeded-ribbon" else 1
            curvature = a * k * k * factor
        steps = max(1, math.ceil(w * math.sqrt(curvature / (8 * resolution))))
        points = (math.ceil(h) + 1) * (steps + 1)
    if points > SCRIPT_LIMIT:
        gate = "builtin point preflight predicts rejection"
    elif points > GUI_LIMIT and exact:
        gate = "GUI sample point ceiling predicts rejection"
    elif points > GUI_LIMIT:
        gate = "GUI sample upper bound exceeds ceiling; actual count may fit"
    else:
        gate = "within both point ceilings only"
    return {"pattern": name, "local_grid_spans": [width, height],
            "grid_resolution": resolution, "resolved_axis": axis,
            "count_kind": "exact planned count" if exact else "source preflight upper bound",
            "point_budget_value": points, "gate": gate,
            "parameters": p}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pattern", choices=sorted(PINS))
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--sample-mm", type=float, nargs=2, metavar=("WIDTH", "DEPTH"),
                      help="GUI raw sample, 2–80 mm, spacing .45, resolution .02")
    mode.add_argument("--grid", type=float, nargs=2, metavar=("WIDTH", "HEIGHT"),
                      help="local grid spans, already fill-aligned")
    parser.add_argument("--resolution", type=float, help="local grid resolution, grid mode only")
    parser.add_argument("--params", default="{}", help="JSON object of builtin parameter overrides")
    args = parser.parse_args()
    try:
        if args.grid is not None:
            if args.resolution is None:
                raise ValueError("grid mode requires explicit --resolution")
            w, h = args.grid
            res = args.resolution
        else:
            if args.resolution is not None:
                raise ValueError("GUI sample mode has fixed resolution .02")
            mm = args.sample_mm or (24, 18)
            if any(not math.isfinite(x) or not 2 <= x <= 80 for x in mm):
                raise ValueError("GUI sample dimensions must be within 2–80 mm")
            w, h = [x / 0.45 for x in mm]
            res = 0.02
        overrides = json.loads(args.params, object_pairs_hook=unique_object)
        result = estimate(args.pattern, w, h, res, overrides)
        result["input_mode"] = "local grid" if args.grid else "GUI raw sample"
        result["limitation"] = "Arithmetic estimate only; native clipping, coverage, work/memory/instruction gates and floating-point thresholds are not certified."
        print(json.dumps(result, indent=2))
    except (ValueError, OSError, OverflowError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
