#!/usr/bin/env python3
"""Fixed stepped coupon generator and sampled nominal swept top-layer footprint.
Only rigid in-plane 3MF, absolute XY, relative E, Z-constant I/J arcs.
Not a physical print or calibrated extrusion model.
"""
import argparse, collections, hashlib, json, math, pathlib, re, struct, zipfile
import xml.etree.ElementTree as ET

# Union of 2 mm square grid cells: offset wide flanges joined by a 4 mm neck,
# plus an asymmetric dogleg. Overall 26 x 26 mm, no hole or detached island.
CELLS = {(x,y) for x in range(0,6) for y in range(0,5)}
CELLS |= {(x,y) for x in range(4,6) for y in range(5,10)}
CELLS |= {(x,y) for x in range(4,13) for y in range(10,13)}
CELLS |= {(x,y) for x in range(10,13) for y in range(7,10)}
CELL=2.0; H=2.4
def xyz(i,j,z): return (i*CELL-13,j*CELL-13,z)
def triangles():
    for i,j in sorted(CELLS):
        a,b,c,d=[xyz(x,y,0) for x,y in ((i,j),(i+1,j),(i+1,j+1),(i,j+1))]
        A,B,C,D=[(x,y,H) for x,y,_ in (a,b,c,d)]
        yield a,c,b; yield a,d,c
        yield A,B,C; yield A,C,D
        for neighbor,quad in (((i,j-1),(a,b,B,A)),((i+1,j),(b,c,C,B)),((i,j+1),(c,d,D,C)),((i-1,j),(d,a,A,D))):
            if neighbor not in CELLS:
                p,q,r,s=quad; yield p,q,r; yield p,r,s
def generate(path):
    ts=list(triangles())
    with path.open("wb") as f:
        f.write(b"PlanePath stepped orientation coupon".ljust(80,b"\0")); f.write(struct.pack("<I",len(ts)))
        for a,b,c in ts:
            f.write(struct.pack("<12fH",0,0,0,*a,*b,*c,0))

def require(ok,msg):
    if not ok: raise ValueError(msg)
def transform(element):
    t=list(map(float,element.attrib["transform"].split()))
    require(len(t)==12 and all(abs(t[i])<1e-8 for i in (2,5,6,7)) and abs(t[8]-1)<1e-8 and abs(t[0]*t[4]-t[1]*t[3]-1)<1e-8 and abs(t[0]**2+t[1]**2-1)<1e-8 and abs(t[3]**2+t[4]**2-1)<1e-8 and abs(t[0]*t[3]+t[1]*t[4])<1e-8, "proper rigid in-plane transform expected")
    return t
def project(path):
    with zipfile.ZipFile(path) as z:
        cfg=json.loads(z.read("Metadata/project_settings.config"))
        m=ET.fromstring(z.read("3D/3dmodel.model"))
        it=[e for e in m.iter() if e.tag.endswith("}item")]
        co=[e for e in m.iter() if e.tag.endswith("}component")]
        require(len(it)==len(co)==1,"one coupon required")
        it_t,co_t=transform(it[0]),transform(co[0])
        filename=next(v.lstrip("/") for k,v in co[0].attrib.items() if k.endswith("}path"))
        mesh=ET.fromstring(z.read(filename))
        pts=[tuple(float(e.attrib[k]) for k in "xyz") for e in mesh.iter() if e.tag.endswith("}vertex")]
        expected={(x,y) for tri in triangles() for x,y,_ in tri}
        require({(round(x,4),round(y,4)) for x,y,_ in pts}==expected,"coupon geometry mismatch")
        tri=[tuple(int(e.attrib[k]) for k in ("v1","v2","v3")) for e in mesh.iter() if e.tag.endswith("}triangle")]
        expected_faces=collections.Counter(tuple(sorted((round(x,4),round(y,4),round(z-H/2,4)) for x,y,z in face)) for face in triangles())
        actual_faces=collections.Counter(tuple(sorted(tuple(round(c,4) for c in pts[i]) for i in face)) for face in tri)
        require(actual_faces==expected_faces,"coupon triangle connectivity mismatch")
        require(cfg.get("extruder_offset") in (["0x2"],"0x2"),"expected single tool offset 0,2 mm")
        return [it_t,co_t],cfg
FIELDS=re.compile(r"[XYZEIJF][+-]?(?:\d+\.?\d*|\.\d+)")
def arc_segments(a,b,k,fields):
    if k not in ("G2","G3"): return [(a,b)]
    require("I" in fields and "J" in fields,"I/J expected")
    cx=a[0]+fields["I"];cy=a[1]+fields["J"]
    r=math.hypot(a[0]-cx,a[1]-cy)
    require(r>0 and abs(math.hypot(b[0]-cx,b[1]-cy)-r)<0.01,"arc radius mismatch")
    start=math.atan2(a[1]-cy,a[0]-cx);end=math.atan2(b[1]-cy,b[0]-cx);d=1 if k=="G3" else -1
    sweep=(d*(end-start))%(2*math.pi)
    if sweep<1e-12:sweep=2*math.pi
    n=max(1,math.ceil(sweep*r/0.05))
    points=[a]+[(cx+r*math.cos(start+d*sweep*i/n),cy+r*math.sin(start+d*sweep*i/n)) for i in range(1,n)]+[b]
    return list(zip(points,points[1:]))
def parse(path):
    layers=collections.defaultdict(list); moves=collections.defaultdict(collections.Counter); motion=collections.defaultdict(list)
    x=y=None; z=None; f=None; absolute=False; rel_e=False
    for line in path.read_text(encoding="utf8").splitlines():
        if line.startswith("; CHANGE_LAYER"): f=None
        elif line.startswith("; Z_HEIGHT:"): z=float(line.split(":",1)[1])
        elif line.startswith("; FEATURE:"): f=line.split(":",1)[1].strip()
        t=line.split(";",1)[0].split()
        if not t:continue
        k=t[0]
        if k in ("G90","G91"):absolute=k=="G90";continue
        if k in ("M82","M83"):rel_e=k=="M83";continue
        if k not in ("G0","G1","G2","G3"):continue
        p={s[0]:float(s[1:]) for s in t[1:] if FIELDS.fullmatch(s)}
        nx=p.get("X",x) if absolute else (None if x is None else x+p.get("X",0))
        ny=p.get("Y",y) if absolute else (None if y is None else y+p.get("Y",0))
        if z is not None and f in ("Top surface","Inner wall","Outer wall","Gap infill") and None not in (x,y,nx,ny) and (x,y)!=(nx,ny):
            require(absolute and rel_e,"absolute XY/relative E expected")
            motion[z,f].append(line.split(";",1)[0].strip())
            segs=arc_segments((x,y),(nx,ny),k,p)
            length=sum(math.dist(a,b) for a,b in segs)
            if p.get("E",0)>0:
                moves[z,f]["positive_moves"]+=1
                moves[z,f]["positive_arcs"]+=k in ("G2","G3")
                moves[z,f]["deposit_mm"]+=length
                layers[z,f].extend(segs)
            elif f=="Top surface":
                moves[z,f]["nonpositive_xy_mm"]+=length
        x,y=nx,ny
    return layers,moves,motion
def inside(x,y): return (math.floor((x+13)/CELL),math.floor((y+13)/CELL)) in CELLS
def d2(x,y,a,b):
    dx=b[0]-a[0];dy=b[1]-a[1];n=dx*dx+dy*dy
    t=max(0,min(1,((x-a[0])*dx+(y-a[1])*dy)/n)) if n else 0
    return (x-a[0]-dx*t)**2+(y-a[1]-dy*t)**2
def local(point,transforms):
    x,y=point[0],point[1]+2  # G-code nozzle coordinates omit declared tool offset.
    for t in transforms:
        u,v=x-t[9],y-t[10]
        x,y=t[0]*u+t[1]*v,t[3]*u+t[4]*v
    return x,y

def footprint(segments,off,r,step):
    # Samples in fixture coordinates, half-cell grid; bound each swept segment.
    result=set()
    for aa,bb in segments:
        a,b=local(aa,off),local(bb,off)
        for i in range(math.floor((min(a[0],b[0])-r+13)/step)-1,math.ceil((max(a[0],b[0])+r+13)/step)+1):
            x=-13+(i+.5)*step
            for j in range(math.floor((min(a[1],b[1])-r+13)/step)-1,math.ceil((max(a[1],b[1])+r+13)/step)+1):
                y=-13+(j+.5)*step
                if d2(x,y,a,b)<=r*r:result.add((i,j))
    return result
def self_check():
    # 3MF rotates +local X to -bed Y, then tool offset shifts commanded Y by -2.
    t=[0,-1,0,1,0,0,0,0,1,128,128,0]
    ident=[1,0,0,0,1,0,0,0,1,0,0,H/2]
    require(local((130,123),[t,ident])==(3,2),"rigid transform/tool offset control")
    require(inside(-4,0) and not inside(4,0),"neck versus missing notch control")
    s=arc_segments((0,1),(0,-1),"G2",{"I":0,"J":-1})
    require(max(x for ab in s for x,y in ab)>.99 and min(x for ab in s for x,y in ab)>=-1e-12,"directed arc control")
    require(d2(0,2,(-1,0),(1,0))==4,"capsule distance control")

def measure(p,g,step):
    off,cfg=project(p);layers,moves,motion=parse(g)
    zs=sorted(z for z,f in layers if f=="Top surface")
    require(zs and abs(zs[-1]-H)<.02,"missing final top layer")
    z=zs[-1]
    widths={f:float(cfg[k]) for f,k in (("Top surface","top_surface_line_width"),("Inner wall","inner_wall_line_width"),("Outer wall","outer_wall_line_width"),("Gap infill","line_width"))}
    actual={(i,j) for i in range(round(26/step)) for j in range(round(26/step)) if inside(-13+(i+.5)*step,-13+(j+.5)*step)}
    core={(i,j) for i,j in actual if 4<=(-13+(i+.5)*step+13)/2<6 and 5<=(-13+(j+.5)*step+13)/2<10}
    top=footprint(layers[z,"Top surface"],off,widths["Top surface"]/2,step)
    total=set(top)
    for f in ("Inner wall","Outer wall","Gap infill"):
        total|=footprint(layers[z,f],off,widths[f]/2,step)
    samples=0;outside=0
    for a,b in layers[z,"Top surface"]:
        for i in range(max(1,math.ceil(math.dist(a,b)/.05))+1):
            t=i/max(1,math.ceil(math.dist(a,b)/.05))
            x,y=local((a[0]+t*(b[0]-a[0]),a[1]+t*(b[1]-a[1])),off)
            samples+=1;outside+=not inside(x,y)
    return {"project":hashlib.sha256(p.read_bytes()).hexdigest(),"gcode":hashlib.sha256(g.read_bytes()).hexdigest(),"angle":cfg.get("top_layer_direction"),"solid_angle":cfg.get("solid_infill_direction"),"sparse_angle":cfg["infill_direction"],"pin":cfg["top_surface_script_pattern"],"transforms":off,"final_z":z,"step_mm":step,"sampled_area_mm2":len(actual)*step**2,"nominal_top_coverage_pct":100*len(top&actual)/len(actual),"nominal_total_coverage_pct":100*len(total&actual)/len(actual),"nominal_neck_total_pct":100*len(total&core)/len(core),"nominal_swept_outside_mm2":len(total-actual)*step**2,"top_centerline_samples":samples,"top_centerline_outside_samples":outside,"top_motion_sha256":hashlib.sha256("\n".join(motion[z,"Top surface"]).encode()).hexdigest(),"top_moves":dict(moves[z,"Top surface"])}
def main():
    p=argparse.ArgumentParser(description=__doc__);sub=p.add_subparsers(dest="action",required=True)
    a=sub.add_parser("generate");a.add_argument("stl",type=pathlib.Path)
    a=sub.add_parser("measure");a.add_argument("project",type=pathlib.Path);a.add_argument("gcode",type=pathlib.Path);a.add_argument("--step",type=float,default=.1)
    args=p.parse_args()
    self_check()
    if args.action=="generate":generate(args.stl)
    else:
        require(args.step in (.1,.2),"supported sampling pitch .1 or .2 mm")
        print(json.dumps(measure(args.project,args.gcode,args.step),indent=2))
if __name__=="__main__":main()
