"""Summarize complete Runtime hand captures. Measures bone transforms, not pixels."""
import argparse
import json
import math
from pathlib import Path


def traces(lines):
    active = {}
    for line in lines:
        try:
            if line.startswith('[JointStart] '):
                header, names = line.strip().split(' columns=time ')
                ident, mod = header.split(' id=',1)[1].split(' mod=',1)
                active[ident] = mod,names.split(),[]
            elif line.startswith('[JointFrame] '):
                _,ident,index,row = line.split()
                _,names,frames = active[ident]
                raw = list(map(float,row.split(',')))
                if len(raw)!=1+7*len(names) or not all(map(math.isfinite,raw)) or int(index)!=len(frames)+1:
                    active.pop(ident)
                    continue
                frames.append(raw)
            elif line.startswith('[JointDone] '):
                mod,names,frames = active.pop(line.strip().split(' id=')[1])
                if len(frames)==300:
                    yield mod,names,frames
        except (ValueError,KeyError,IndexError):
            continue


def dot(a,b):
    return sum(x*y for x,y in zip(a,b))


def rotation_vector(a,b):
    # Shortest relative rotation in the parent frame. q and -q are equivalent.
    x,y,z,w = a
    i,j,k,h = b
    xyz = [w*i-h*x+k*y-j*z,w*j-h*y+i*z-k*x,w*k-h*z+j*x-i*y]
    length = math.sqrt(dot(xyz,xyz))
    scalar = dot(a,b)
    factor = math.degrees(2*math.atan2(length,abs(scalar)))/max(length,1.e-12)
    return [x*math.copysign(factor,scalar) for x in xyz]


def summarize(mod,names,frames):
    stats = {}
    for i,name in enumerate(names):
        j = 1+7*i
        speeds,turns = [],[]
        prev = None
        for frame,(a,b) in enumerate(zip(frames,frames[1:]),2):
            dt = b[0]-a[0]
            q,r = a[j:j+4],b[j:j+4]
            if a[0]-frames[0][0]<.4 or not .001<dt<.12 or any(abs(dot(x,x)-1)>.04 for x in (q,r)):
                prev = None
                continue
            step = rotation_vector(q,r)
            angle = math.sqrt(dot(step,step))
            speeds.append(angle/dt)
            if prev and angle>.3 and prev[1]>.3 and dot(step,prev[0])<-.8*angle*prev[1]:
                turns.append(frame)
            prev = step,angle
        if speeds:
            stats[name] = dict(samples=len(speeds),p95DegSec=round(sorted(speeds)[int(.95*len(speeds))],2),
                               reversals=len(turns),consecutive=[b for a,b in zip(turns,turns[1:]) if b==a+1])
    return dict(mod=mod,joints=stats)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('log',type=Path)
    with cli.parse_args().log.open(encoding='utf8',errors='replace') as f:
        for record in traces(f):
            print(json.dumps(summarize(*record),ensure_ascii=False))
