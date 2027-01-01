#!/usr/bin/env python3
"""Compare native sliced role-specific extrusion after a top-only seed edit.
Use only for isolated, single-tool, absolute-XY/relative-E test projects.
No physical manufacturing or coverage claim."""
import argparse, collections, hashlib, json, pathlib, re, zipfile
import xml.etree.ElementTree as ET

ROLES=("Bottom surface","Internal solid infill","Top surface")
FIELDS=re.compile(r"^[XYZEFIJKR][+-]?(?:\d+\.?\d*|\.\d+)$")
def req(ok,msg):
    if not ok: raise ValueError(msg)
def digest(v): return hashlib.sha256(json.dumps(v,sort_keys=True,separators=(",",":")).encode()).hexdigest()
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()
def project(path):
    with zipfile.ZipFile(path) as z:
        cfg=json.loads(z.read("Metadata/project_settings.config"))
        root=ET.fromstring(z.read("3D/3dmodel.model"))
        geo=[]
        comps=[e for e in root.iter() if e.tag.rsplit('}',1)[-1]=='component']
        req(len(comps)==1,'expected one component')
        mesh_path=next(v.lstrip('/') for k,v in comps[0].attrib.items() if k.endswith('}path'))
        mesh=ET.fromstring(z.read(mesh_path))
        for e in list(root.iter())+list(mesh.iter()):
            tag=e.tag.rsplit("}",1)[-1]
            if tag in ("vertex","triangle","component","item"):
                # UUIDs and project metadata do not affect geometry.
                keys={"vertex":("x","y","z"),"triangle":("v1","v2","v3"),"component":("objectid","transform"),"item":("objectid","transform")}[tag]
                geo.append((tag,{k:e.get(k) for k in keys}))
        req(any(t=="vertex" for t,_ in geo),"no stored mesh")
    return cfg,digest(geo)
def motion(gcode):
    lit={r:[] for r in ROLES}; geom={r:[] for r in ROLES}
    z=x=y=None; absxy=True; related=False; role=None; layers=collections.defaultdict(set); layer=None
    for line in gcode.splitlines():
        if line.startswith("; CHANGE_LAYER"):role=None
        elif line.startswith("; Z_HEIGHT:"):
            layer=float(line.split(":",1)[1].strip())
        elif line.startswith("; FEATURE:"):
            role=line.split(":",1)[1].strip()
        toks=line.split(";",1)[0].strip().split()
        if not toks: continue
        cmd=toks[0]
        if cmd in ("G90","G91"): absxy=(cmd=="G90");continue
        if cmd in ("M82","M83"): related=(cmd=="M83");continue
        f={t[0]:float(t[1:]) for t in toks[1:] if FIELDS.fullmatch(t)}
        if cmd=="G92":
            x,y,z=f.get("X",x),f.get("Y",y),f.get("Z",z)
            continue
        if cmd not in ("G0","G1","G2","G3"): continue
        if absxy:
            nx,ny,nz=f.get("X",x),f.get("Y",y),f.get("Z",z)
        else:
            nx,ny,nz=(v+f.get(k,0) if v is not None else None for k,v in (("X",x),("Y",y),("Z",z)))
        if role in ROLES:
            req(absxy and related, "unexpected movement/extrusion mode")
            lit[role].append(line)
            if f.get("E",0)>0 and ((x,y)!=(nx,ny) or cmd in ("G2","G3")):
                req(None not in (x,y,nx,ny,layer),"unspecified physical coordinate")
                record=(layer,cmd,x,y,nx,ny,tuple((k,f[k]) for k in ("I","J","R") if k in f),f["E"])
                geom[role].append(record)
                layers[role].add(layer)
        x,y,z=nx,ny,nz
    out={}
    for r in ROLES:
        req(geom[r],r+" missing physical extrusion")
        out[r]={"positive_xy_moves":len(geom[r]),"positive_arcs":sum(v[1] in ("G2","G3") for v in geom[r]),
            "layers":sorted(layers[r]),"geometry_sha256":digest(geom[r]),
            "role_motion_commands":len(lit[r]),"role_motion_sha256":hashlib.sha256(("\n".join(lit[r])+"\n").encode()).hexdigest()}
    return out,geom
def pick(cfg):
    result={}
    for key in ("bottom_surface","internal_solid_infill","top_surface"):
        result[key]={"pattern":cfg[key+"_pattern"],"pin":cfg[key+"_script_pattern"],"params":json.loads(cfg[key+"_script_params"])}
        req(result[key]["pattern"]=="scriptedplanepath","role unexpectedly not scripted")
        req(re.fullmatch(r"[^#]+@[^#]+#[0-9a-f]{64}",result[key]["pin"]),"invalid pin")
    return result
def main():
    a=argparse.ArgumentParser(description=__doc__)
    for k in ("a_project","a_gcode","b_project","b_gcode","reopen_project","reopen_gcode"):a.add_argument(k,type=pathlib.Path)
    x=a.parse_args()
    arms={};settings={};geometry={};raw={}
    for k in ("a","b","reopen"):
        p=getattr(x,k+"_project"); g=getattr(x,k+"_gcode")
        cfg,geometry[k]=project(p);settings[k]=pick(cfg)
        stats,raw[k]=motion(g.read_text(encoding="utf-8"))
        arms[k]={"project_sha256":sha(p),"gcode_sha256":sha(g),"project_bytes":p.stat().st_size,"gcode_bytes":g.stat().st_size,
                 "mesh_and_transform_sha256":geometry[k],"roles":stats,
                 "layer_height":cfg["layer_height"],"nozzle_diameter":cfg["nozzle_diameter"],"narrow_internal_solid":cfg["detect_narrow_internal_solid_infill"]}
    req(len(set(geometry.values()))==1,"mesh or placement changed")
    req(settings["b"]==settings["reopen"],"saved/reopened role settings changed")
    seed_a=settings["a"]["top_surface"]["params"]["seed"]
    seed_b=settings["b"]["top_surface"]["params"]["seed"]
    req((seed_a,seed_b)==(1729,1730),"not the exact seed pair")
    unseeded=json.loads(json.dumps(settings["b"]))
    unseeded["top_surface"]["params"]["seed"]=seed_a
    req(unseeded==settings["a"],"another scripted role/pin/parameter changed")
    for role in ("Bottom surface","Internal solid infill"):
        req(raw["a"][role]==raw["b"][role],role+" changed from top-only seed edit")
    req(raw["a"]["Top surface"]!=raw["b"]["Top surface"],"top seed edit had no effect on actual top extrusion")
    for role in ROLES:
        req(raw["b"][role]==raw["reopen"][role],role+" physical extrusion changed on reopen")
    # Independent in-memory control: a single coordinate alteration must alter the signature.
    top=list(raw["b"]["Top surface"]);m=list(top[0]);m[4]=m[4]+0.125;top[0]=tuple(m)
    req(digest(top)!=digest(raw["b"]["Top surface"]),"geometry hash negative control failed")
    print(json.dumps({"status":"PASS","seed_a":seed_a,"seed_b":seed_b,"settings":settings,"arms":arms,
        "in_memory_geometry_change_detected":True},indent=2,sort_keys=True))
if __name__=="__main__":main()

