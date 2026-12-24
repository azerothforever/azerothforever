#!/usr/bin/env python3
"""Independently compare exact modern terrain and liquid mesh geometry, not navigation."""
import argparse
import hashlib
import json
import math
import struct
import subprocess

from verify_liquid_layers import HEADER, LAYER
from verify_modern_terrain import parse, DRY_IDENTITY
from verify_start_candidates import float32
from verify_start_liquid import BASE, EXE, read_sidecar

TILES = {
    (1,30,12,782779,784305): (159623,"25fe91c2903ed4538378874a2b8f6992f05d8d33ed9c49701fa1cc94b9a63190"),
    (1,39,33,782779,786440): (205658,"47ae9079417f8ae5c7857112e5bfd641a4e1765df5db80ad7f8077523f8843cd"),
}


def vertex(tx,ty,column,row,height):
    return (float32((32-tx-column/128)*533.33333), float32(height),
            float32((32-ty-row/128)*533.33333))


def summarize(vertices,faces):
    if not vertices:
        raise ValueError("empty mesh")
    encoded=bytearray()
    for v in vertices:
        if not all(map(math.isfinite,v)):
            raise ValueError("nonfinite mesh vertex")
        encoded.extend(struct.pack("<3f",*v))
    for f in faces:
        if min(f)<0 or max(f)>=len(vertices):
            raise ValueError("mesh index outside vertex range")
        a,b,c=(vertices[i] for i in f)
        if (b[2]-a[2])*(c[0]-a[0])-(b[0]-a[0])*(c[2]-a[2])<=0:
            raise ValueError("mesh face winding differs")
        encoded.extend(struct.pack("<3I",*f))
    fingerprint=14695981039346656037
    for byte in encoded:
        fingerprint=((fingerprint^byte)*1099511628211) & (2**64-1)
    return dict(vertices=len(vertices),triangles=len(faces),fingerprint=fingerprint,
                min=[min(a) for a in zip(*vertices)],max=[max(a) for a in zip(*vertices)])


def geometry(data,identity):
    cells,_,liquid=parse(data,identity)
    _,tx,ty,_,_=identity
    vertices,faces=[],[]
    holes=0
    for i,(_,mode,bits,heights) in enumerate(cells):
        x,y=(i%16)*8,(i//16)*8
        start=len(vertices)
        for v,h in enumerate(heights):
            r,c=divmod(v,17)
            column,row=(c,r) if c<=8 else (c-9+.5,r+.5)
            vertices.append(vertex(tx,ty,x+column,y+row,h))
        for r in range(8):
            for c in range(8):
                bit=r*8+c if mode else (r//2)*4+c//2
                if bits & (1<<bit):
                    holes+=1
                    continue
                corner=start+r*17+c
                nw,ne,sw,se,center=(corner+j for j in (0,1,17,18,9))
                faces.extend(((center,ne,nw),(sw,center,nw),(center,se,ne),(sw,se,center)))
    ground=summarize(vertices,faces)
    liquids=[]
    pos=HEADER.size
    while pos<len(liquid):
        cell,index,typ,raw,effective,sound,x,y,w,h,_,_,mask,_,_,_,count=LAYER.unpack_from(liquid,pos)
        pos+=LAYER.size
        heights=struct.unpack_from(f"<{count}f",liquid,pos)
        pos+=count*5
        start_x,start_y=(cell%16)*8+x,(cell//16)*8+y
        stride=w+1
        vertices=[vertex(tx,ty,start_x+c,start_y+r,heights[r*stride+c])
                  for r in range(h+1) for c in range(w+1)]
        faces=[]
        for r in range(h):
            for c in range(w):
                if mask & (1<<((y+r)*8+x+c)):
                    nw=r*stride+c
                    faces.extend(((nw,nw+stride+1,nw+1),(nw,nw+stride,nw+stride+1)))
        liquids.append(dict(source=len(liquids),cell=cell,index=index,type=typ,raw=raw,sound=sound,
                            coverage=mask,mesh=summarize(vertices,faces)))
    return dict(hole_squares=holes,ground=ground,liquids=liquids,nav_status="unavailable")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sixth-tile",action="store_true")
    args=parser.parse_args()
    tiles={DRY_IDENTITY:(152616,"08ab5d581aac6314a202502e7edf6de1cedb8d8d5057278b1225ac1d0a31b562")} if args.sixth_tile else TILES
    result=[]
    for identity,(length,digest) in tiles.items():
        key=identity[:3]
        path=BASE/("modern-%d-%d-%d.mterrain"%key)
        if path.resolve()!=path or path.parent!=BASE.resolve() or path.stat().st_size!=length:
            raise ValueError("unexpected modern mesh input")
        data=path.read_bytes()
        if hashlib.sha256(data).hexdigest()!=digest:
            raise ValueError("modern mesh source hash differs")
        _,_,payload=parse(data,identity)
        sidecar=BASE/("layered-%d-%d-%d.mliq2"%key)
        if identity==DRY_IDENTITY:
            if payload or sidecar.exists():
                raise ValueError("dry modern mesh unexpectedly contains liquid")
        elif read_sidecar(sidecar,key)!=payload:
            raise ValueError("modern mesh source liquid payload differs")
        expected=geometry(data,identity)
        cmd=[str(EXE),"--mesh",str(path),"71619",*map(str,identity)]
        run=subprocess.run(cmd,check=True,capture_output=True,text=True,timeout=60)
        if len(run.stdout)>256*1024:
            raise ValueError("mesh report exceeds bound")
        actual=json.loads(run.stdout)
        if actual!=expected:
            raise ValueError("native and independent modern mesh differ")
        wrong_source=BASE/"modern-1-30-12.mterrain" if identity==DRY_IDENTITY else sidecar
        for denied in ([*cmd[:-1],str(identity[-1]+1)], [*cmd[:2],str(wrong_source),*cmd[3:]]):
            bad=subprocess.run(denied,capture_output=True,timeout=15)
            if bad.returncode==0:
                raise ValueError("wrong mesh source accepted")
        if path.read_bytes()!=data or (sidecar.exists() if identity==DRY_IDENTITY else read_sidecar(sidecar,key)!=payload):
            raise ValueError("mesh source artifact changed")
        if identity==DRY_IDENTITY and (actual["hole_squares"],actual["ground"]["vertices"],
                actual["ground"]["triangles"],actual["ground"]["fingerprint"],actual["liquids"])!=(
                    24,37120,65440,11822410543714083285,[]):
            raise ValueError("dry exact terrain geometry differs")
        result.append(dict(tile=key,ground=actual["ground"],holes=actual["hole_squares"],
                           layers=len(actual["liquids"]),
                           liquid_vertices=sum(l["mesh"]["vertices"] for l in actual["liquids"]),
                           liquid_triangles=sum(l["mesh"]["triangles"] for l in actual["liquids"]),
                           liquid_types=sorted({l["type"] for l in actual["liquids"]}),
                           nav_status=actual["nav_status"]))
    print(json.dumps(dict(tiles=result,not_entry_authorization=True),sort_keys=True))


if __name__=="__main__":
    main()
