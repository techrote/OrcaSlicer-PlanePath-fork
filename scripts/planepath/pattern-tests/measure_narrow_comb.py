#!/usr/bin/env python3
"""Native narrow solid-infill paired coupon; no physical-print claim."""
import argparse, collections, hashlib, json, math, pathlib, zipfile
import measure_stepped_coupon as base
FIXTURES={
    "coarse":(2,[(0,1),(2,4),(5,8),(9,13)]),
    "fine":(.5,[(0,5),(8,14),(18,25),(30,44)]),
    "micro":(.25,[(0,8),(16,25),(33,43),(51,65)]),
    "single":(.25,[(0,6),(14,21),(29,37),(45,57)]),
}
def fixture(name):
    global FINGERS
    base.CELL,FINGERS=FIXTURES[name]
    n=round(26/base.CELL); m=round(6/base.CELL)
    base.CELLS={(x,y) for x in range(n) for y in range(m)}
    base.CELLS|={(x,y) for lo,hi in FINGERS for x in range(lo,hi) for y in range(m,n)}
ROLES={"Top surface","Bottom surface","Internal solid infill","Inner wall","Outer wall","Gap infill","Sparse infill"}
def measure(project,gcode):
    t,cfg=base.project(project)
    x=y=z=None; f=None; absolute=rel=False
    counts=collections.defaultdict(collections.Counter); paths=collections.defaultdict(list)
    for line in gcode.read_text(encoding="utf8").splitlines():
        if line.startswith("; CHANGE_LAYER"): f=None
        elif line.startswith("; Z_HEIGHT:"): z=float(line.split(":",1)[1])
        elif line.startswith("; FEATURE:"): f=line.split(":",1)[1].strip()
        tok=line.split(";",1)[0].split()
        if not tok:continue
        k=tok[0]
        if k in ("G90","G91"):absolute=k=="G90";continue
        if k in ("M82","M83"):rel=k=="M83";continue
        if k not in ("G0","G1","G2","G3"):continue
        p={s[0]:float(s[1:]) for s in tok[1:] if base.FIELDS.fullmatch(s)}
        nx=p.get("X",x) if absolute else (None if x is None else x+p.get("X",0))
        ny=p.get("Y",y) if absolute else (None if y is None else y+p.get("Y",0))
        if z is not None and f in ROLES and None not in (x,y,nx,ny) and (x,y)!=(nx,ny) and p.get("E",0)>0:
            base.require(absolute and rel,"absolute XY, relative E required")
            c=counts[z,f];c["positive_moves"]+=1;c["arcs"]+=k in ("G2","G3")
            paths[z,f].append(" ".join(tok))
            for a,b in base.arc_segments((x,y),(nx,ny),k,p):
                aa,bb=base.local(a,t),base.local(b,t)
                length=math.dist(aa,bb);c["deposit_mm"]+=length
                n=max(1,math.ceil(length/.05))
                for j in range(n):
                    w=(j+.5)/n
                    u,v=(aa[0]+w*(bb[0]-aa[0]),aa[1]+w*(bb[1]-aa[1]))
                    c["samples"]+=1;c["outside"]+=not base.inside(u,v)
                    if v>=-5:
                        for lo,hi in FINGERS:
                            if base.CELL*lo-13<=u<base.CELL*hi-13:c[f"finger_{base.CELL*(hi-lo)}mm_length"]+=length/n
        x,y=nx,ny
    base.require(any(f=="Internal solid infill" for z,f in counts),"internal solid infill missing")
    return {"config":{k:cfg.get(k) for k in ("detect_narrow_internal_solid_infill","internal_solid_infill_pattern","internal_solid_infill_script_pattern","top_shell_layers","bottom_shell_layers","layer_height","sparse_infill_density","wall_loops")},"project_sha":hashlib.sha256(project.read_bytes()).hexdigest(),"gcode_sha":hashlib.sha256(gcode.read_bytes()).hexdigest(),"transform":t,"layers":{f"{z:.2f} {f}":dict(c,sha=hashlib.sha256("\n".join(paths[z,f]).encode()).hexdigest()) for (z,f),c in sorted(counts.items())}}
def main():
    p=argparse.ArgumentParser();s=p.add_subparsers(dest="op",required=True)
    a=s.add_parser("generate");a.add_argument("stl",type=pathlib.Path)
    a=s.add_parser("measure");a.add_argument("project",type=pathlib.Path);a.add_argument("gcode",type=pathlib.Path)
    p.add_argument("--fixture",choices=FIXTURES,default="fine")
    args=p.parse_args();fixture(args.fixture)
    if args.op=="generate":base.generate(args.stl)
    else:print(json.dumps(measure(args.project,args.gcode),indent=2))
if __name__=="__main__":main()





