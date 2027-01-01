#!/usr/bin/env python3
"""Native washer radial centerline oracle; not physical coverage."""
import argparse, hashlib,json,math,pathlib,zipfile
import xml.etree.ElementTree as ET
from compare_role_seed import project,pick,motion,req
TAU=2*math.pi
INNER,OUTER=9.,22.*math.cos(math.pi/64)
EPS=.02
def radial_range(a,b,cmd,offset,center):
    a=(a[0]-center[0],a[1]-center[1]); b=(b[0]-center[0],b[1]-center[1])
    radii=[math.hypot(*a),math.hypot(*b)]
    if cmd in ('G2','G3'):
        v=dict(offset);req(set(v)=={'I','J'},'expected directed I/J arc')
        c=(a[0]+v['I'],a[1]+v['J']);r=math.hypot(v['I'],v['J'])
        req(r>0 and abs(math.hypot(b[0]-c[0],b[1]-c[1])-r)<.01,'arc radius mismatch')
        s=math.atan2(a[1]-c[1],a[0]-c[0]);e=math.atan2(b[1]-c[1],b[0]-c[0])
        d=1 if cmd=='G3' else -1;sweep=(d*(e-s))%TAU
        if sweep<1e-10:sweep=TAU
        theta=math.atan2(c[1],c[0])
        for t in (theta,theta+math.pi):
            if (d*(t-s))%TAU<=sweep+1e-10:radii.append(math.hypot(c[0]+r*math.cos(t),c[1]+r*math.sin(t)))
    else:
        dx,dy=b[0]-a[0],b[1]-a[1];q=dx*dx+dy*dy
        if q:
            t=max(0.,min(1.,-(a[0]*dx+a[1]*dy)/q))
            radii.append(math.hypot(a[0]+t*dx,a[1]+t*dy))
    return min(radii),max(radii)
def geometry(path):
    cfg,digest=project(path)
    with zipfile.ZipFile(path) as z:
        root=ET.fromstring(z.read('3D/3dmodel.model'))
        comp=[e for e in root.iter() if e.tag.endswith('}component')]
        item=[e for e in root.iter() if e.tag.endswith('}item')]
        req(len(comp)==len(item)==1,'expected one mesh/placement')
        ct,it=[list(map(float,x[0].get('transform').split())) for x in (comp,item)]
        req(ct==[1,0,0,0,1,0,0,0,1,0,0,0],'unexpected component transform')
        req(len(it)==12 and it[2]==it[5]==it[6]==it[7]==0 and it[8]==1,'not planar')
        req(abs(it[0]**2+it[1]**2-1)<1e-7 and abs(it[0]-it[4])<1e-7 and abs(it[1]+it[3])<1e-7,'not rigid')
        name=next(v.lstrip('/') for k,v in comp[0].attrib.items() if k.endswith('}path'))
        m=ET.fromstring(z.read(name));pts=[tuple(float(e.get(k)) for k in 'xyz') for e in m.iter() if e.tag.endswith('}vertex')]
        tris=[tuple(int(e.get(k)) for k in ('v1','v2','v3')) for e in m.iter() if e.tag.endswith('}triangle')]
        req(len(pts)==256 and len(tris)==512,'unexpected annular mesh')
        for radius in (9.,22.):
            for height in (-1.20000005,1.20000005):
                angles=sorted(math.atan2(y,x)%TAU for x,y,h in pts if abs(h-height)<1e-7 and abs(math.hypot(x,y)-radius)<1e-5)
                req(len(angles)==64 and all(abs((angles[(i+1)%64]-angles[i])%TAU-TAU/64)<1e-6 for i in range(64)),'not regular 64-gon')
        req(cfg.get('extruder_offset') in (['0x2'],'0x2'),'unexpected tool offset')
        req(str(cfg['detect_narrow_internal_solid_infill'])=='1','narrow disabled')
        return cfg,digest,(it[9],it[10]-2),it
def inside(r):return r[0]>=INNER-EPS and r[1]<=OUTER+EPS
def selfcheck():
    req(inside(radial_range((12,0),(15,0),'G1',(),(0,0))),'valid line rejected')
    req(not inside(radial_range((-12,0),(12,0),'G1',(),(0,0))),'hole-crossing line accepted')
    a,b=(6,math.sqrt(108)),(6,-math.sqrt(108));offset=(('I',0.),('J',-math.sqrt(108)))
    req(not inside(radial_range(a,b,'G3',offset,(0,0))),'hole-crossing arc accepted')
    req(inside(radial_range(a,b,'G2',offset,(0,0))),'opposite arc rejected')
    req(not inside(radial_range((22,0),(22,1),'G1',(),(0,0))),'exterior accepted')
def run(root):
    selfcheck();records={};raw={};cfgs={};digests={}
    for arm in ('slice','reopen'):
        p=root/arm/'washer.3mf';g=root/arm/'plate_1.gcode'
        cfg,digest,center,placement=geometry(p);stats,raw[arm]=motion(g.read_text(encoding='utf-8'));cfgs[arm]=pick(cfg);digests[arm]=digest
        for role,rows in raw[arm].items():
            radii=[radial_range(row[2:4],row[4:6],row[1],row[6],center) for row in rows]
            violations=sum(not inside(r) for r in radii)
            req(violations==0,role+' radial centerlines outside conservative material domain: '+str(violations))
            stats[role].update(min_radius=min(r[0] for r in radii),max_radius=max(r[1] for r in radii),outside=violations)
        records[arm]={'placement':placement,'commanded_center':center,'mesh_digest':digest,'roles':stats,'hashes':{x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in (p,g)}}
    req(cfgs['slice']==cfgs['reopen'] and digests['slice']==digests['reopen'] and raw['slice']==raw['reopen'],'reopen mismatch')
    return {'status':'PASS','conservative_radial_domain':[INNER,OUTER],'epsilon':EPS,'selfchecks':5,'settings':cfgs['slice'],'arms':records}
if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('root',type=pathlib.Path);args=ap.parse_args()
    print(json.dumps(run(args.root),indent=2,sort_keys=True))
