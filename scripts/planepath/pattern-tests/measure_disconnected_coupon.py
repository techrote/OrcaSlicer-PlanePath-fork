#!/usr/bin/env python3
"""Verify the bundled two-islands coupon's real sliced solid-fill G-code.

Scope: exact two rectangular islands, translation-only 3MF transforms, one
extruder, absolute XY, relative E and I/J arcs. This is a tool-centreline
witness, not deposited-width coverage or manufacturing qualification.
"""
import argparse, collections, hashlib, json, math, pathlib, re, zipfile
import xml.etree.ElementTree as ET

ROLES = ("Bottom surface", "Internal solid infill", "Top surface")
FIELDS = re.compile(r"[XYZEIJF][+-]?(?:\d+\.?\d*|\.\d+)")

def require(ok, message):
    if not ok:
        raise ValueError(message)

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def transform(element):
    t = list(map(float, element.attrib["transform"].split()))
    require(len(t) == 12 and t[:9] == [1,0,0,0,1,0,0,0,1], "expected translation-only coupon")
    return t[9:]

def read_project(path):
    with zipfile.ZipFile(path) as archive:
        cfg = json.loads(archive.read("Metadata/project_settings.config"))
        root = ET.fromstring(archive.read("3D/3dmodel.model"))
        items = [e for e in root.iter() if e.tag.endswith("}item")]
        components = [e for e in root.iter() if e.tag.endswith("}component")]
        require(len(items) == len(components) == 1, "expected one placed coupon")
        a, b = transform(items[0]), transform(components[0])
        name = next(v.lstrip("/") for k,v in components[0].attrib.items() if k.endswith("}path"))
        mesh = ET.fromstring(archive.read(name))
        pts = [tuple(float(e.attrib[k]) for k in "xyz") for e in mesh.iter() if e.tag.endswith("}vertex")]
        require(set(pts) == {(x,y,z) for x in (-22,-4,4,22) for y in (-11,11) for z in (-1.20000005,1.20000005)}, "unexpected island fixture vertices")
        triangles = [tuple(int(e.attrib[k]) for k in ("v1","v2","v3")) for e in mesh.iter() if e.tag.endswith("}triangle")]
        require(len(triangles)==24 and all(len({pts[i][0]<0 for i in tri})==1 for tri in triangles), "expected distinct islands without cross-links")
        require(cfg.get("extruder_offset") in (["0x2"],"0x2"), "unexpected tool offset")
        center = a[0]+b[0]
        return (center-22,center-4,center+4,center+22), {k:cfg[k] for k in (
            "bottom_surface_pattern", "bottom_surface_script_pattern", "bottom_surface_script_params",
            "internal_solid_infill_pattern", "internal_solid_infill_script_pattern", "internal_solid_infill_script_params",
            "top_surface_pattern", "top_surface_script_pattern", "top_surface_script_params")}

def x_bounds(a,b,fields,command):
    lo,hi = sorted((a[0],b[0]))
    if command not in ("G2","G3"):
        return lo,hi
    require("I" in fields and "J" in fields, "expected I/J arc")
    cx,cy=a[0]+fields["I"],a[1]+fields["J"]
    r=math.hypot(a[0]-cx,a[1]-cy)
    require(r>0 and abs(math.hypot(b[0]-cx,b[1]-cy)-r)<0.01, "inconsistent arc radius")
    start,end=math.atan2(a[1]-cy,a[0]-cx),math.atan2(b[1]-cy,b[0]-cx)
    direction=1 if command=="G3" else -1
    sweep=(direction*(end-start))%(2*math.pi)
    if sweep<1e-12:
        sweep=2*math.pi
    for angle,x in ((0,cx+r),(math.pi,cx-r)):
        if (direction*(angle-start))%(2*math.pi)<=sweep+1e-12:
            lo,hi=min(lo,x),max(hi,x)
    return lo,hi

def analyze(gcode, bounds):
    left,gap_left,gap_right,right=bounds
    out={role:collections.Counter() for role in ROLES}
    commands=collections.defaultdict(list)
    extrema={role:[math.inf,-math.inf] for role in ROLES}
    x=y=None; feature=None; absolute=True; relative_e=False
    for line in gcode.read_text(encoding="utf-8").splitlines():
        if line.startswith("; CHANGE_LAYER"):
            feature=None
        elif line.startswith("; FEATURE:"):
            feature=line.split(":",1)[1].strip()
        tokens=line.split(";",1)[0].strip().split()
        if not tokens:continue
        command=tokens[0]
        if command in ("G90","G91"):absolute=command=="G90";continue
        if command in ("M82","M83"):relative_e=command=="M83";continue
        if command not in ("G0","G1","G2","G3"):continue
        fields={t[0]:float(t[1:]) for t in tokens[1:] if FIELDS.fullmatch(t)}
        if absolute:
            nx,ny=fields.get("X",x),fields.get("Y",y)
        else:
            nx=x+fields.get("X",0) if x is not None else None
            ny=y+fields.get("Y",0) if y is not None else None
        if feature in ROLES:
            require(absolute and relative_e,"coupon requires absolute XY and relative E")
            commands[feature].append(line)
            if None not in (x,y,nx,ny) and (x,y)!=(nx,ny):
                a,b=(x,y),(nx,ny)
                if fields.get("E",0)>0:
                    lo,hi=x_bounds(a,b,fields,command)
                    out[feature]["positive_xy_moves"]+=1
                    out[feature]["positive_xy_arcs"]+=command in ("G2","G3")
                    out[feature]["gap_intrusions"]+=hi>gap_left+0.01 and lo<gap_right-0.01
                    out[feature]["outside_x_moves"]+=lo<left-0.01 or hi>right+0.01
                    extrema[feature]=[min(extrema[feature][0],lo),max(extrema[feature][1],hi)]
                elif min(x,nx)<gap_left and max(x,nx)>gap_right:
                    out[feature]["nonpositive_gap_transitions"]+=1
        x,y=nx,ny
    for role in ROLES:
        require(out[role]["positive_xy_moves"]>0,role+" absent")
        require(out[role]["gap_intrusions"]==0 and out[role]["outside_x_moves"]==0,role+" crossed the coupon boundaries")
        out[role]["role_motion_commands"]=len(commands[role])
    return {role:{**{k:out[role][k] for k in ("positive_xy_moves","positive_xy_arcs","gap_intrusions","outside_x_moves","nonpositive_gap_transitions","role_motion_commands")},"x_extrema":extrema[role],"motion_sha256":hashlib.sha256("\n".join(commands[role]).encode()).hexdigest()} for role in ROLES}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("project",type=pathlib.Path);p.add_argument("gcode",type=pathlib.Path)
    args=p.parse_args()
    require(x_bounds((-1,0),(1,0),{},"G1")==(-1,1),"line crossing control")
    require(x_bounds((0,1),(0,-1),{"I":0,"J":-1},"G2")== (0,1),"arc interior extrema control")
    require(x_bounds((0,1),(0,-1),{"I":0,"J":-1},"G3")== (-1,0),"arc opposite direction control")
    bounds,settings=read_project(args.project)
    print(json.dumps({"input_sha256":{"project":sha(args.project),"gcode":sha(args.gcode)},"island_x_bounds":bounds,"settings":settings,"roles":analyze(args.gcode,bounds)},indent=2,sort_keys=True))

if __name__=="__main__":main()
