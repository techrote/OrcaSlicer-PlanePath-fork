#!/usr/bin/env python3
"""Matched native perforated-web coupon. Nominal geometric sampling, not printability.

Uses the previously committed stepped-coupon helpers for STL triangulation,
exact 3MF triangle verification, rigid transforms, role-aware relative-E
parsing and nominal capsule rasterization. This fixture adds three true
through-holes and two thin connecting webs, not an orientation sweep.
"""
import argparse
import collections
import hashlib
import json
import math
import pathlib

import measure_stepped_coupon as shared

HOLES = (
    {(x,y) for x in range(2,6) for y in range(2,6)},
    {(x,y) for x in range(7,11) for y in range(2,6)},
    {(x,y) for x in range(3,10) for y in range(7,11)},
)
CELLS = {(x,y) for x in range(13) for y in range(13)} - set.union(*HOLES)
WEBS = (
    {(6,y) for y in range(2,6)},  # 2x8 mm between lower holes
    {(x,6) for x in range(3,10)}, # 14x2 mm between upper/lower holes
)
ROLES = ("Top surface", "Inner wall", "Outer wall", "Gap infill")
WIDTH_KEYS = ("top_surface_line_width","inner_wall_line_width",
              "outer_wall_line_width","line_width")


def cell(x,y):
    return math.floor((x+13)/2), math.floor((y+13)/2)


def sample_segment(a,b):
    n=max(1,math.ceil(math.dist(a,b)/0.025))
    for i in range(n+1):
        t=i/n
        yield (a[0]+t*(b[0]-a[0]), a[1]+t*(b[1]-a[1]))


def control():
    assert len(CELLS)==109
    assert all(not (h&CELLS) for h in HOLES)
    assert all(w <= CELLS for w in WEBS)
    # Endpoints are in material; midpoint samples must see through-hole.
    a,b=(-10,-5),(0,-5)
    assert cell(*a) in CELLS and cell(*b) in CELLS
    assert any(cell(*p) in HOLES[0] for p in sample_segment(a,b))


def mask(cells,step):
    return {(i,j) for i in range(round(26/step))
            for j in range(round(26/step))
            if cell(-13+(i+.5)*step,-13+(j+.5)*step) in cells}


def measure(project,gcode,step):
    # Restrict reused fixture functions to the explicit new mask; no source edit.
    shared.CELLS=CELLS
    transform,cfg=shared.project(project)
    shared.require(cfg.get("detect_narrow_internal_solid_infill")=="1",
                   "ordinary narrow-solid handling must be retained")
    layers,moves,motion=shared.parse(gcode)
    z=max(z for z,role in layers if role=="Top surface")
    shared.require(abs(z-2.4)<.02,"final top layer missing")
    actual=mask(CELLS,step); holes=[mask(h,step) for h in HOLES]
    webs=[mask(w,step) for w in WEBS]
    covered={role:shared.footprint(layers[z,role],transform,
                 float(cfg[key])/2,step) for role,key in zip(ROLES,WIDTH_KEYS)}
    union=set.union(*covered.values())
    top=covered["Top surface"]
    outside=collections.Counter()
    samples=0
    for role in ROLES:
        for a,b in layers[z,role]:
            a,b=shared.local(a,transform),shared.local(b,transform)
            for p in sample_segment(a,b):
                samples+=1
                q=cell(*p)
                if q not in CELLS:
                    outside[role]+=1
    def pct(a,b):return round(100*len(a&b)/len(b),5)
    result={
        "project_sha256":hashlib.sha256(project.read_bytes()).hexdigest(),
        "gcode_sha256":hashlib.sha256(gcode.read_bytes()).hexdigest(),
        "pattern":cfg["top_surface_pattern"],
        "script_pin":cfg.get("top_surface_script_pattern"),
        "narrow_substitution":cfg["detect_narrow_internal_solid_infill"],
        "transforms":transform,"z":z,"pitch_mm":step,
        "area_mm2":len(actual)*step**2,
        "nominal_top_coverage_pct":pct(top,actual),
        "nominal_total_coverage_pct":pct(union,actual),
        "nominal_web_total_pct":[pct(union,w) for w in webs],
        "nominal_web_top_pct":[pct(top,w) for w in webs],
        "nominal_swept_hole_mm2":[round(len(union&h)*step**2,4) for h in holes],
        "nominal_swept_outside_mm2":round(len(union-actual)*step**2,4),
        "positive_centerline_samples":samples,
        "centerline_outside_by_role":dict(outside),
        "top_moves":dict(moves[z,"Top surface"]),
        "other_roles":{r:dict(moves[z,r]) for r in ROLES[1:]},
        "top_motion_sha256":hashlib.sha256(
            ("\n".join(motion[z,"Top surface"])+"\n").encode()).hexdigest(),
    }
    return result


def main():
    p=argparse.ArgumentParser(description=__doc__)
    commands=p.add_subparsers(dest="command",required=True)
    g=commands.add_parser("generate");g.add_argument("stl",type=pathlib.Path)
    m=commands.add_parser("measure");m.add_argument("project",type=pathlib.Path)
    m.add_argument("gcode",type=pathlib.Path)
    m.add_argument("--step",type=float,choices=[.1,.2],default=.1)
    a=p.parse_args()
    control()
    if a.command=="generate":
        shared.CELLS=CELLS;shared.generate(a.stl)
    else:
        print(json.dumps(measure(a.project,a.gcode,a.step),indent=2))


if __name__=="__main__":main()
