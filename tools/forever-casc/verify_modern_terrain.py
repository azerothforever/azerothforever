#!/usr/bin/env python3
"""Independently read MTR2 and compare bounded local source and native queries."""
import argparse
import hashlib
import json
import math
import struct
import subprocess
from pathlib import Path

from run_map_batch import BASE, ROOT, PROBE, source_sample
from verify_liquid_layers import verify as verify_layers
from verify_liquid_query import expected_layers, squares
from verify_start_candidates import float32, root_index
from verify_start_liquid import EXE, MULTILAYER, read_sidecar, world_to_cell

HEADER = struct.Struct("<4sIIIHHIIIII")
CELL = struct.Struct("<IIQ145f")
DRY_IDENTITY = (0, 28, 28, 775971, 777127)
CANDIDATES = {
    (0, 28, 28): (1676.7099609375, 1678.31005859375),
    (1, 30, 12): (10311.2998046875, 832.4630126953125),
    (1, 39, 33): (-618.5180053710938, -4251.669921875),
}


def parse(data, identity):
    if not HEADER.size + 256 * CELL.size <= len(data) <= 8 * 1024**2:
        raise ValueError("invalid modern terrain size")
    magic, version, build, mid, tx, ty, wdt, root, count, flight_size, liquid_size = HEADER.unpack_from(data)
    if ((magic, version, build) != (b"MTR2", 1, 71619) or (mid, tx, ty, wdt, root) != identity
            or not (tx < 64 and ty < 64 and wdt and root and count == 256 and flight_size in (0, 36))):
        raise ValueError("invalid modern terrain identity")
    pos = HEADER.size + 256 * CELL.size
    if pos + flight_size + liquid_size != len(data):
        raise ValueError("invalid modern terrain payload lengths")
    cells = []
    for i in range(count):
        area, mode, bits, *heights = CELL.unpack_from(data, HEADER.size + i * CELL.size)
        if mode not in (0, 1) or (not mode and bits > 0xFFFF) or not all(map(math.isfinite, heights)):
            raise ValueError("invalid modern terrain cell")
        cells.append((area, mode, bits, heights))
    flight = data[pos:pos + flight_size]
    liquid = data[pos + flight_size:]
    if (tuple(identity) == DRY_IDENTITY) != (liquid_size == 0):
        raise ValueError("modern terrain dry identity or liquid payload differs")
    if liquid:
        verify_layers(liquid, identity)
    return cells, flight, liquid


def sample(cells, cell, column, row):
    if (type(cell) is not int or not 0 <= cell < 256 or not math.isfinite(column) or not math.isfinite(row)
            or not 0 <= column < 8 or not 0 <= row < 8):
        raise ValueError("invalid modern terrain query")
    area, mode, bits, h = cells[cell]
    x, y = math.floor(column), math.floor(row)
    u, v = column - x, row - y
    nw, ne, sw, se, center = h[y*17+x], h[y*17+x+1], h[(y+1)*17+x], h[(y+1)*17+x+1], h[y*17+x+9]
    if u+v < 1:
        corners = (nw, sw, center) if v > u else (nw, ne, center)
        weights = (1-u-v, abs(v-u), 2*min(u,v))
    else:
        corners = (se, sw, center) if v > u else (se, ne, center)
        weights = (u+v-1, abs(v-u), 2*(1-max(u,v)))
    bit = y*8+x if mode else (y//2)*4+x//2
    return dict(height=math.fsum(a*b for a,b in zip(corners,weights)), area=area, hole=bool(bits & (1 << bit)))


def compare(client, tile, path, identity, cells, covered, x, y):
    cell, column, row = world_to_cell(x, y, *identity[1:3])
    expected = sample(cells, cell, column, row)
    layers = expected_layers(covered, cell, column, row)
    req = [str(EXE), "--modern", str(path), "71619", *map(str, identity), str(cell), str(column), str(row)]
    actual = json.loads(subprocess.check_output(req, cwd=ROOT, text=True, timeout=30))
    if set(actual) != {"terrain", "layers"} or set(actual["terrain"]) != {"height", "area", "hole"}:
        raise ValueError("invalid modern native query response")
    native = actual["terrain"]
    if (abs(native["height"] - expected["height"]) > .002 or native["area"] != expected["area"]
            or bool(native["hole"]) != expected["hole"] or len(actual["layers"]) != len(layers)):
        raise ValueError("native terrain or liquid coverage differs")
    for got, want in zip(actual["layers"], layers):
        if (not math.isclose(got["candidate_height"], want["candidate_height"], rel_tol=1e-12, abs_tol=1e-9)
                or {k:v for k,v in got.items() if k != "candidate_height"}
                != {k:v for k,v in want.items() if k != "candidate_height"}):
            raise ValueError("native modern liquid geometry differs")
    cmd = [str(PROBE), str(client), "1349477", *map(str,identity[:3]), str(x), str(y)]
    run = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace", timeout=90)
    if run.returncode not in (0,3) or len(run.stdout) > 2 * 1024**2:
        raise ValueError("source query unavailable")
    source = source_sample(run.stdout,tile)
    if (abs(source["height"] - expected["height"]) > .05 or source["area"] != expected["area"]
            or source["hole"] != expected["hole"]):
        raise ValueError("modern terrain differs from source ADT query")
    return dict(x=x,y=y,cell=cell,column=column,row=row,terrain=native,source=source,
                layers=len(layers),types=[layer["type"] for layer in layers])


def verify_dry(client,roots):
    identity=DRY_IDENTITY
    key=identity[:3]
    tile=roots[key]
    if (tile["wdt_id"],tile["root_adt"])!=identity[3:]:
        raise ValueError("dry terrain source identity differs")
    path=BASE/"modern-0-28-28.mterrain"
    if path.resolve()!=path or path.parent!=BASE.resolve() or not path.is_file() or path.stat().st_size>8*1024**2:
        raise ValueError("unsafe dry modern terrain path")
    data=path.read_bytes()
    if len(data)!=152616 or hashlib.sha256(data).hexdigest()!="08ab5d581aac6314a202502e7edf6de1cedb8d8d5057278b1225ac1d0a31b562":
        raise ValueError("dry source file identity differs")
    cells,flight,liquid=parse(data,identity)
    if flight or liquid or (BASE/"layered-0-28-28.mliq2").exists():
        raise ValueError("unexpected dry liquid artifact")
    hole_cells=[(i,bits) for i,(_,mode,bits,_) in enumerate(cells) if mode and bits]
    if hole_cells!=[(40,211934100062208),(41,217020518514229248),(238,50528256)] or any(
            bits for _,mode,bits,_ in cells if not mode):
        raise ValueError("dry high-resolution hole cells differ")
    start=compare(client,tile,path,identity,cells,{},*CANDIDATES[key])
    if start["source"]["area"]!=154 or start["layers"] or start["source"]["hole"] or abs(start["source"]["height"]-138.553)>.002:
        raise ValueError("dry source surface differs")
    holes=[]
    for i,bits in hole_cells:
        bit=(bits & -bits).bit_length()-1
        x=float32((32-key[2]-(i//16*8+bit//8+.75)/128)*533.33333)
        y=float32((32-key[1]-(i%16*8+bit%8+.25)/128)*533.33333)
        r=compare(client,tile,path,identity,cells,{},x,y)
        if not r["terrain"]["hole"] or r["layers"]:
            raise ValueError("dry source high resolution hole differs")
        holes.append(dict(cell=i,mask=bits,query=r))
    prefix=[str(EXE),"--modern",str(path),"71619",*map(str,identity)]
    for bad in ([*prefix,"256","0","0"],[*prefix,"0","nan","0"],[*prefix[:-1],"777128","0","0","0"],
                [str(EXE),str(path),"71619",*map(str,identity),"0","0","0"]):
        refused=subprocess.run(bad,cwd=ROOT,capture_output=True,timeout=15)
        if refused.returncode==0:
            raise ValueError("invalid dry native modern query accepted")
    if path.read_bytes()!=data:
        raise ValueError("dry verification artifact changed")
    return dict(tile=key,bytes=len(data),sha256=hashlib.sha256(data).hexdigest(),cells=len(cells),
                heights=sum(len(c[3]) for c in cells),flight_bytes=len(flight),liquid_bytes=0,high_hole_cells=len(hole_cells),
                hole_squares=sum(bits.bit_count() for _,bits in hole_cells),start=start,holes=holes,
                not_entry_authorization=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--client",type=Path,default=Path("C:/wow/World of Warcraft"))
    parser.add_argument("--sixth-tile",action="store_true")
    args=parser.parse_args()
    manifest=BASE/"map-inventory-71619-v1.tsv"
    if manifest.resolve()!=manifest or manifest.stat().st_size>2*1024**2:
        raise ValueError("unsafe terrain manifest")
    roots=root_index(manifest.read_bytes())
    if args.sixth_tile:
        print(json.dumps(verify_dry(args.client,roots),sort_keys=True))
        return
    results=[]
    for key in sorted(MULTILAYER):
        tile=roots[key]
        identity=(*key,tile["wdt_id"],tile["root_adt"])
        path=BASE/("modern-%d-%d-%d.mterrain"%key)
        sidecar=BASE/("layered-%d-%d-%d.mliq2"%key)
        if path.resolve()!=path or path.parent!=BASE.resolve() or not path.is_file() or path.stat().st_size>8*1024**2:
            raise ValueError("unsafe modern terrain path")
        data=path.read_bytes()
        cells,flight,liquid=parse(data,identity)
        old=read_sidecar(sidecar,key)
        if liquid!=old:
            raise ValueError("modern liquid payload differs from original exact MLQ2")
        covered=squares(liquid,identity)
        start=compare(args.client,tile,path,identity,cells,covered,*CANDIDATES[key])
        wet_cell,wet_col,wet_row=max(covered,key=lambda p:len(covered[p]))
        # Pick a genuine covered source square with asymmetric fractional coordinates.
        x=float32((32-key[2]-(wet_cell//16*8+wet_row+.75)/128)*533.33333)
        y=float32((32-key[1]-(wet_cell%16*8+wet_col+.25)/128)*533.33333)
        wet=compare(args.client,tile,path,identity,cells,covered,x,y)
        if wet["layers"]!=len(covered[wet_cell,wet_col,wet_row]) or not wet["layers"] or start["layers"]:
            raise ValueError("modern coverage evidence differs")
        extra=[]
        other=next((point for point, layers in covered.items()
                    if set(layer["type"] for layer in layers) - set(wet["types"])), None)
        if other is not None:
            i,c,r=other
            ox=float32((32-key[2]-(i//16*8+r+.75)/128)*533.33333)
            oy=float32((32-key[1]-(i%16*8+c+.25)/128)*533.33333)
            result=compare(args.client,tile,path,identity,cells,covered,ox,oy)
            if not set(result["types"]) - set(wet["types"]):
                raise ValueError("modern distinct liquid type unavailable")
            extra.append(dict(kind="distinct_liquid_type",query=result))
        hole=next(((i,bits) for i,(_,mode,bits,_) in enumerate(cells) if mode and bits),None)
        if hole is not None:
            i,bits=hole
            bit=(bits & -bits).bit_length()-1
            ox=float32((32-key[2]-(i//16*8+bit//8+.75)/128)*533.33333)
            oy=float32((32-key[1]-(i%16*8+bit%8+.25)/128)*533.33333)
            result=compare(args.client,tile,path,identity,cells,covered,ox,oy)
            if not result["terrain"]["hole"]:
                raise ValueError("modern high-resolution hole unavailable")
            extra.append(dict(kind="high_resolution_hole",query=result))
        prefix=[str(EXE), "--modern", str(path), "71619", *map(str,identity)]
        negatives = [
            [*prefix, "256", "0", "0"],
            [*prefix, "0", "nan", "0"],
            [*prefix, "0", "8", "0"],
            [*prefix[:-1], str(identity[-1]+1), "0", "0", "0"],
            [str(EXE), str(path), "71619", *map(str,identity), "0", "0", "0"],
        ]
        for bad in negatives:
            refused=subprocess.run(bad,cwd=ROOT,capture_output=True,timeout=15)
            if refused.returncode==0:
                raise ValueError("invalid native modern query accepted")
        if read_sidecar(sidecar,key)!=old or path.read_bytes()!=data:
            raise ValueError("verification artifact changed")
        results.append(dict(tile=key,bytes=len(data),sha256=hashlib.sha256(data).hexdigest(),
                            cells=len(cells),heights=sum(len(c[3]) for c in cells),flight_bytes=len(flight),
                            liquid_bytes=len(liquid),liquid_sha256=hashlib.sha256(liquid).hexdigest(),
                            high_hole_cells=sum(bool(c[1] and c[2]) for c in cells),
                            low_hole_cells=sum(bool(not c[1] and c[2]) for c in cells),start=start,wet=wet,extra=extra))
    print(json.dumps(dict(tiles=results,not_entry_authorization=True),sort_keys=True))


if __name__ == "__main__":
    main()
