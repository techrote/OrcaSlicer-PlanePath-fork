#!/usr/bin/env python3
"""Independent native concave-elbow coupon centerline witness (not physical coverage)."""
import argparse, collections, hashlib, json, math, pathlib, re, zipfile
import xml.etree.ElementTree as ET

ROLES = ("Bottom surface", "Internal solid infill", "Top surface")
FIELDS = re.compile(r"[XYZEIJF][+-]?(?:\d+\.?\d*|\.\d+)")
EPS = 0.02
TAU = 2*math.pi
def require(ok, message):
    if not ok:
        raise ValueError(message)
def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
def transform(element):
    t = list(map(float, element.attrib["transform"].split()))
    require(len(t)==12 and t[:9]==[1,0,0,0,1,0,0,0,1], "expected translation-only placement")
    return t[9:]
def read_project(path):
    with zipfile.ZipFile(path) as archive:
        cfg = json.loads(archive.read("Metadata/project_settings.config"))
        root = ET.fromstring(archive.read("3D/3dmodel.model"))
        items = [e for e in root.iter() if e.tag.endswith("}item")]
        components = [e for e in root.iter() if e.tag.endswith("}component")]
        require(len(items)==len(components)==1, "expected one coupon")
        a,b=transform(items[0]),transform(components[0])
        name=next(v.lstrip("/") for k,v in components[0].attrib.items() if k.endswith("}path"))
        mesh=ET.fromstring(archive.read(name))
        pts=[tuple(float(e.attrib[k]) for k in "xyz") for e in mesh.iter() if e.tag.endswith("}vertex")]
        footprint={(-20,-17),(-20,17),(-6,-5),(-6,17),(20,-17),(20,-5)}
        require(set(pts)=={(x,y,z) for x,y in footprint for z in (-1.20000005,1.20000005)}, "unexpected mesh")
        tris=[tuple(int(e.attrib[k]) for k in ("v1","v2","v3")) for e in mesh.iter() if e.tag.endswith("}triangle")]
        top=[tri for tri in tris if all(pts[i][2]>0 for i in tri)]
        area=sum(abs((pts[j][0]-pts[i][0])*(pts[k][1]-pts[i][1])-(pts[j][1]-pts[i][1])*(pts[k][0]-pts[i][0]))/2 for i,j,k in top)
        require(len(tris)==20 and area==788, "unexpected elbow triangulation")
        require(cfg.get("extruder_offset") in (["0x2"],"0x2"), "unexpected tool offset")
        require(cfg["detect_narrow_internal_solid_infill"] in (1,"1"), "ordinary narrow-solid handling not on")
        cx,cy=a[0]+b[0],a[1]+b[1]-2  # detached machine has an explicit [0,2] mm tool offset
        settings={k:cfg[k] for k in ("bottom_surface_pattern","bottom_surface_script_pattern","bottom_surface_script_params",
             "internal_solid_infill_pattern","internal_solid_infill_script_pattern","internal_solid_infill_script_params",
             "top_surface_pattern","top_surface_script_pattern","top_surface_script_params","detect_narrow_internal_solid_infill","extruder_offset")}
        require(all(settings[k]=="scriptedplanepath" for k in ("bottom_surface_pattern","internal_solid_infill_pattern","top_surface_pattern")), "not all three scripted selections")
        return (cx-20,cx-6,cx+20,cy-17,cy-5,cy+17), settings

def out_of_domain(p,b):
    x,y=p; l,nx,r,bot,ny,top=b
    return x<l-EPS or x>r+EPS or y<bot-EPS or y>top+EPS or (x>nx+EPS and y>ny+EPS)

def path_samples(a,b,f,command,box):
    # Split the path at every x/y boundary (where domain membership can change).
    # Test endpoints and each open interval midpoint. This catches a notch crossing
    # even if both endpoints lie inside the material; directed arcs use analytic
    # circle/line roots, never a coarse polyline approximation.
    l,nx,r,bot,ny,top=box
    cuts_x=(l-EPS,nx+EPS,r+EPS); cuts_y=(bot-EPS,ny+EPS,top+EPS)
    cuts={0.,1.}
    if command in ("G2","G3"):
        require("I" in f and "J" in f,"expected I/J arc")
        cx,cy=a[0]+f["I"],a[1]+f["J"]; rad=math.hypot(a[0]-cx,a[1]-cy)
        require(rad>0 and abs(math.hypot(b[0]-cx,b[1]-cy)-rad)<0.01,"inconsistent arc radius")
        start=math.atan2(a[1]-cy,a[0]-cx); end=math.atan2(b[1]-cy,b[0]-cx)
        d=1 if command=="G3" else -1
        sweep=(d*(end-start))%TAU
        if sweep<1e-12:sweep=TAU
        def sample(t):return cx+rad*math.cos(start+d*sweep*t),cy+rad*math.sin(start+d*sweep*t)
        roots=[]
        for xx in cuts_x:
            q=(xx-cx)/rad
            if abs(q)<=1:ang=math.acos(q);roots.extend((ang,-ang))
        for yy in cuts_y:
            q=(yy-cy)/rad
            if abs(q)<=1:ang=math.asin(q);roots.extend((ang,math.pi-ang))
        for ang in roots:
            t=((d*(ang-start))%TAU)/sweep
            if 0<t<1:cuts.add(t)
    else:
        def sample(t):return a[0]+t*(b[0]-a[0]),a[1]+t*(b[1]-a[1])
        for axis,boundaries in ((0,cuts_x),(1,cuts_y)):
            delta=b[axis]-a[axis]
            if delta:
                for bound in boundaries:
                    t=(bound-a[axis])/delta
                    if 0<t<1:cuts.add(t)
    cuts=sorted(cuts)
    return [a,b]+[sample((u+v)/2) for u,v in zip(cuts,cuts[1:])]

def analyze(gcode, box):
    counters={role:collections.Counter() for role in ROLES}
    commands=collections.defaultdict(list)
    x=y=None; feature=None; absolute=True; rel_e=False
    for line in gcode.splitlines():
        if line.startswith("; CHANGE_LAYER"):feature=None
        elif line.startswith("; FEATURE:"):feature=line.split(":",1)[1].strip()
        toks=line.split(";",1)[0].strip().split()
        if not toks:continue
        cmd=toks[0]
        if cmd in ("G90","G91"):absolute=cmd=="G90";continue
        if cmd in ("M82","M83"):rel_e=cmd=="M83";continue
        if cmd not in ("G0","G1","G2","G3"):continue
        f={t[0]:float(t[1:]) for t in toks[1:] if FIELDS.fullmatch(t)}
        if absolute:nx,ny=f.get("X",x),f.get("Y",y)
        else:nx,ny=(x+f.get("X",0) if x is not None else None),(y+f.get("Y",0) if y is not None else None)
        if feature in ROLES:
            require(absolute and rel_e,"expected absolute XY / relative E")
            commands[feature].append(line)
            if None not in (x,y,nx,ny) and ((x,y)!=(nx,ny) or cmd in ("G2","G3")) and f.get("E",0)>0:
                p=path_samples((x,y),(nx,ny),f,cmd,box)
                counters[feature]["positive_xy_moves"]+=1
                counters[feature]["positive_xy_arcs"]+=cmd in ("G2","G3")
                counters[feature]["outside_domain"]+=any(out_of_domain(q,box) for q in p)
        x,y=nx,ny
    result={}
    for role in ROLES:
        require(counters[role]["positive_xy_moves"]>0,role+" absent")
        require(counters[role]["outside_domain"]==0,role+" path overran the elbow or notch")
        result[role]={k:counters[role][k] for k in ("positive_xy_moves","positive_xy_arcs","outside_domain")}
        result[role]["motion_commands"]=len(commands[role])
        result[role]["motion_sha256"]=hashlib.sha256(("\n".join(commands[role])+"\n").encode()).hexdigest()
    return result
def selfcheck():
    box=(108,122,148,111,123,145)
    a,b=(130,120),(120,130)
    require(not out_of_domain(a,box) and not out_of_domain(b,box),"inside endpoint control")
    require(any(out_of_domain(q,box) for q in path_samples(a,b,{},"G1",box)),"notch-crossing line missed")
    require(any(out_of_domain(q,box) for q in path_samples(a,b,{"I":-10,"J":0},"G3",box)),"notch-crossing arc missed")
    require(not any(out_of_domain(q,box) for q in path_samples((113,114),(140,119),{},"G1",box)),"contained line false failure")
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project",type=pathlib.Path)
    parser.add_argument("gcode",type=pathlib.Path)
    args=parser.parse_args();selfcheck()
    box,settings=read_project(args.project)
    result=analyze(args.gcode.read_text(encoding="utf-8"),box)
    print(json.dumps({"input_sha256":{"project":sha(args.project),"gcode":sha(args.gcode)},"commanded_domain_after_tool_offset":box,"tolerance_mm":EPS,"settings":settings,"roles":result},indent=2,sort_keys=True))
if __name__=="__main__":main()

