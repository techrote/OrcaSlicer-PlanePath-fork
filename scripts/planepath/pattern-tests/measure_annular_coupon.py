#!/usr/bin/env python3
"""Read-only nominal swept-footprint witness for the exact annular QA coupon.

Intentional scope: known 64-gon annular, constant layer height, single tool,
relative-E mm G-code, absolute XY, I/J-centred G2/G3. No physical print claim.
"""
import argparse, collections, hashlib, json, math, pathlib, re, zipfile
import xml.etree.ElementTree as ET

ROLES = {"Inner wall", "Outer wall", "Bottom surface", "Internal solid infill", "Top surface"}
LAYERS = {0.2:"Bottom surface", 1.2:"Internal solid infill", 2.4:"Top surface"}
def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def require(ok,msg):
    if not ok: raise ValueError(msg)

def read_coupon(p):
    with zipfile.ZipFile(p) as z:
        cfg=json.loads(z.read("Metadata/project_settings.config"))
        root=ET.fromstring(z.read("3D/3dmodel.model"))
        items=[x for x in root.iter() if x.tag.endswith("}item")]
        require(len(items)==1,"expected one placed object")
        t=list(map(float,items[0].attrib["transform"].split()))
        require(len(t)==12 and abs(t[0]*t[0]+t[1]*t[1]-1)<1e-6 and abs(t[0]*t[3]+t[1]*t[4])<1e-6 and abs(t[0]*t[4]-t[1]*t[3]-1)<1e-6, "expected unscaled planar rotation")
        require(all(t[i]==0 for i in (2,5,6,7)) and t[8]==1,"expected planar coupon")
        vertex_xml=ET.fromstring(z.read("3D/Objects/annular-washer_1.model"))
        verts=[tuple(float(x.attrib[k]) for k in ("x","y","z")) for x in vertex_xml.iter() if x.tag.endswith("}vertex")]
        require(len(verts)==256,"expected known 64-gon mesh")
        for radius in (9,22):
            ring=[(x,y) for x,y,h in verts if h<0 and abs(math.hypot(x,y)-radius)<1e-4]
            require(len(ring)==64,"expected exact-size ring")
            expected=sorted((round(math.cos(2*math.pi*i/64)*radius,5),round(math.sin(2*math.pi*i/64)*radius,5)) for i in range(64))
            require(all(min(math.hypot(x-u,y-v) for u,v in expected)<2e-5 for x,y in ring),"ring vertex mismatch")
        require(cfg.get("extruder_offset") in (["0x2"],"0x2"),"unexpected tool offset")
        cx,cy=t[9],t[10]-2
        angle=math.atan2(t[1],t[0])
        widths={role:float(cfg[key]) for role,key in (("Inner wall","inner_wall_line_width"),("Outer wall","outer_wall_line_width"),("Top surface","top_surface_line_width"),("Bottom surface","line_width"),("Internal solid infill","internal_solid_infill_line_width"))}
        return cx,cy,angle,widths,{k:cfg[k] for k in ("wall_loops","solid_infill_direction","bottom_surface_density","top_surface_density","bottom_surface_script_pattern","internal_solid_infill_script_pattern","top_surface_script_pattern","top_surface_script_params")}

def arcs(a,b,i,j,ccw):
    c=(a[0]+i,a[1]+j); r=math.hypot(i,j)
    require(r>0 and abs(math.hypot(b[0]-c[0],b[1]-c[1])-r)<0.01,"inconsistent arc radius")
    start=math.atan2(a[1]-c[1],a[0]-c[0]); end=math.atan2(b[1]-c[1],b[0]-c[0])
    sweep=(end-start)%(2*math.pi) if ccw else -((start-end)%(2*math.pi))
    if abs(sweep)<1e-12:sweep=2*math.pi if ccw else -2*math.pi
    # chord error <= 0.005 mm
    n=max(1,math.ceil(abs(sweep)/(2*math.acos(max(-1,1-0.005/r)))))
    return [a]+[(c[0]+r*math.cos(start+sweep*k/n),c[1]+r*math.sin(start+sweep*k/n)) for k in range(1,n)]+[b]

def read_gcode(p):
    selected=collections.defaultdict(list)
    arcs_count=collections.Counter(); runs=collections.Counter(); last={}
    x=y=None; layer=None; feature=None; absxy=True; relative_e=False
    for line in p.read_text(encoding="utf-8").splitlines():
        if line.startswith("; CHANGE_LAYER"):
            layer=None;feature=None
        elif line.startswith("; Z_HEIGHT:"):
            layer=float(line.split(":")[1])
        elif line.startswith("; FEATURE:"):
            feature=line.split(":",1)[1].strip()
        body=line.split(";",1)[0].strip()
        if not body:continue
        tokens=body.split(); command=tokens[0]
        if command in ("G90","G91"):absxy=command=="G90";continue
        if command in ("M82","M83"):relative_e=command=="M83";continue
        if command not in ("G0","G1","G2","G3"):continue
        fields={t[0]:float(t[1:]) for t in tokens[1:] if re.fullmatch(r"[XYZEIJF][+-]?(?:\d+\.?\d*|\.\d+)",t)}
        if layer in LAYERS:require(absxy and relative_e,"coupon requires absolute XY and relative E")
        nx=fields.get("X",x); ny=fields.get("Y",y)
        if not absxy:
            nx=x+fields.get("X",0) if x is not None else None
            ny=y+fields.get("Y",0) if y is not None else None
        if layer in LAYERS and feature in ROLES and None not in (x,y,nx,ny) and fields.get("E",0)>0 and (x,y)!=(nx,ny):
            key=(layer,feature)
            if last.get(key)!=(x,y):runs[key]+=1
            last[key]=(nx,ny)
            pts=[(x,y),(nx,ny)]
            if command in ("G2","G3"):
                require("I" in fields and "J" in fields,"expected I/J arc")
                pts=arcs((x,y),(nx,ny),fields["I"],fields["J"],command=="G3")
                arcs_count[key]+=1
            selected[key].extend(zip(pts,pts[1:]))
        x,y=nx,ny
    for layer,role in LAYERS.items():
        require(all((layer,r) in selected for r in ("Outer wall",role)),f"missing coupon role {layer} {role} {list(selected.keys())}")
    return selected,runs,arcs_count

def stamp(mask,n,step,origin,a,b,width):
    ax,ay=a;bx,by=b;r=width/2; r2=r*r
    dx=bx-ax;dy=by-ay;den=dx*dx+dy*dy
    ox,oy=origin
    if den==0:return
    ilo=max(0,math.ceil((min(ax,bx)-r-ox)/step-.5));ihi=min(n-1,math.floor((max(ax,bx)+r-ox)/step-.5))
    jlo=max(0,math.ceil((min(ay,by)-r-oy)/step-.5));jhi=min(n-1,math.floor((max(ay,by)+r-oy)/step-.5))
    for j in range(jlo,jhi+1):
        yy=oy+(j+.5)*step
        for i in range(ilo,ihi+1):
            if mask[j*n+i]:continue
            xx=ox+(i+.5)*step
            t=max(0,min(1,((xx-ax)*dx+(yy-ay)*dy)/den))
            if (xx-ax-t*dx)**2+(yy-ay-t*dy)**2<=r2:mask[j*n+i]=1

def measure(model, paths,step):
    cx,cy,angle,widths,_=model
    n=round(46/step); origin=(cx-23,cy-23)
    regions=bytearray(n*n)
    a0=math.pi/64; period=2*a0
    # Signed nearest supporting-plane distance inside each concentric regular polygon.
    # Use separately labelled 1 mm inset as a stable model core, NOT host fill boundary.
    c9=9*math.cos(a0); c22=22*math.cos(a0)
    counts=collections.Counter()
    for j in range(n):
        y=origin[1]+(j+.5)*step-cy
        for i in range(n):
            x=origin[0]+(i+.5)*step-cx
            d=math.hypot(x,y)*math.cos((math.atan2(y,x)-angle)%period-a0)
            code=3 if d<c9 else 4 if d>c22 else 2 if c9+1<=d<=c22-1 else 1
            regions[j*n+i]=code;counts[code]+=1
    result={}
    for layer,role in LAYERS.items():
        fill=bytearray(n*n); walls=bytearray(n*n)
        for feature in (role,"Inner wall","Outer wall"):
            for a,b in paths.get((layer,feature),[]):
                stamp(fill if feature==role else walls,n,step,origin,a,b,0.5 if layer==0.2 else widths[feature])
        stats=collections.Counter()
        for area,f,w in zip(regions,fill,walls):
            if area in (1,2):
                stats["total"]+=bool(f or w)
                if area==2:stats["core_fill"]+=bool(f);stats["core_all"]+=bool(f or w)
            if area==3:stats["hole_fill"]+=bool(f);stats["hole_any"]+=bool(f or w)
            if area==4:stats["outside_fill"]+=bool(f)
        result[str(layer)]={"role":role,"nominal_whole_pct":round(100*stats["total"]/(counts[1]+counts[2]),3),"core_fill_pct":round(100*stats["core_fill"]/counts[2],3),"core_all_pct":round(100*stats["core_all"]/counts[2],3),"nominal_hole_fill_mm2":round(stats["hole_fill"]*step**2,4),"nominal_hole_any_mm2":round(stats["hole_any"]*step**2,4),"nominal_outside_fill_mm2":round(stats["outside_fill"]*step**2,4)}
    return result

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project",type=pathlib.Path);parser.add_argument("gcode",type=pathlib.Path)
    args=parser.parse_args()
    test=bytearray(100);stamp(test,10,1,(0,0),(1.5,5.5),(8.5,5.5),0.8)
    require(sum(test)==8,"nominal raster negative control")
    q=arcs((1,0),(0,1),-1,0,True)
    require(q[0]==(1,0) and q[-1]==(0,1) and all(math.hypot(*p)>0.99999 for p in q),"arc control")
    model=read_coupon(args.project);paths,runs,arc_counts=read_gcode(args.gcode)
    print(json.dumps({"input_sha256":{"project":sha(args.project),"gcode":sha(args.gcode)},"geometry":{"centre":model[:2],"angle_radians":model[2],"nominal_width_mm":model[3],"first_layer_width_mm":0.5,"settings":model[4]},"linearized_counts":{"%s %s"%k:len(v) for k,v in paths.items()},"discontinuous_role_runs":{"%s %s"%k:v for k,v in runs.items()},"positive_xy_arc_commands":{"%s %s"%k:v for k,v in arc_counts.items()},"grid_0.10":measure(model,paths,0.10),"grid_0.05":measure(model,paths,0.05)},indent=2,sort_keys=True))
if __name__=="__main__":main()
