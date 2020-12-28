#!/usr/bin/env python3
"""Render plan and longitudinal profiles directly from authored course data."""

import csv
import math
import pathlib
import shlex
from xml.sax.saxutils import escape

ROOT=pathlib.Path(__file__).resolve().parent.parent
COLORS={"asphalt":"#646f7d","gravel":"#aa6737","dirt":"#743f2a",
       "curb":"#b62530","snow":"#59809f","grass":"#506749"}


def knots(points,closed):
    def at(i):
        return points[i%len(points)] if closed else points[max(0,min(i,len(points)-1))]
    end=len(points) if closed else len(points)-1
    for i in range(end):
        a,b,c,d=[at(k)[0] for k in range(i-1,i+3)]
        count=math.ceil(math.hypot(c[0]-b[0],c[2]-b[2])/4)
        for j in range(count):
            t=j/count
            xyz=tuple(.5*(2*y+(-x+z)*t+(2*x-5*y+4*z-w)*t*t+
                           (-x+3*y-3*z+w)*t*t*t) for x,y,z,w in zip(a,b,c,d))
            yield xyz,at(i)[1]
    yield at(end)


def render(path,notes):
    raw=path.read_text().splitlines()
    fields=shlex.split(raw[0])
    identity,name,closed=fields[2],fields[3],fields[5]=="closed"
    points=[]
    for line in raw[1:]:
        _,x,y,z,_,_,left,right=line.split()
        points.append(((float(x),float(y),float(z)),(left,right)))
    route=list(knots(points,closed))
    length=[0.]
    for a,b in zip(route,route[1:]):
        length.append(length[-1]+math.dist(a[0],b[0]))
    x,y,z=zip(*(entry[0] for entry in route))
    xmin,ymin,zmin=min(x),min(y),min(z)
    scale=min(300/max(1,max(x)-xmin),260/max(1,max(z)-zmin))
    def plan(p):
        return 58+(p[0]-xmin)*scale,332-(p[2]-zmin)*scale
    def altitude(i,yy):
        return 490+i/length[-1]*355,320-(yy-ymin)/max(1,max(y)-ymin)*205
    section_names=notes["sections"].split("|")
    gates=[12+(length[-1]-(0 if closed else 25))*i/6 for i in range(1,7)]
    layers=[
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 920 555" role="img">',
        f'<title>{escape(name)} course, sectors and elevation</title>',
        '<rect width="920" height="555" rx="12" fill="#f7f4eb"/>',
        '<g font-family="Helvetica, sans-serif" fill="#1a2528">',
        f'<text x="40" y="38" font-size="24" font-weight="bold">{escape(name)}</text>',
        '<text x="41" y="66" font-size="14">Plan view · paired strokes indicate left and right surface</text>',
        '<text x="488" y="85" font-size="14">Elevation above local datum</text>',
        '<path d="M490 110 V322 H845" fill="none" stroke="#a9b1ab"/>',
    ]
    for (a,surfaces),(b,_) in zip(route,route[1:]):
        x1,y1=plan(a)
        x2,y2=plan(b)
        d=max(.001,math.hypot(x2-x1,y2-y1))
        nx,ny=(y2-y1)/d*2.6,-(x2-x1)/d*2.6
        for sign,surface in zip((1,-1),surfaces):
            layers.append(f'<path d="M{x1+sign*nx:.2f} {y1+sign*ny:.2f} L{x2+sign*nx:.2f} {y2+sign*ny:.2f}" '
                          f'stroke="{COLORS[surface]}" stroke-width="4" stroke-linecap="round"/>')
    profile=" ".join(f"{x:.1f},{y:.1f}" for x,y in (altitude(s,p[0][1]) for s,p in zip(length,route)))
    layers.append(f'<polyline points="{profile}" fill="none" stroke="#336266" stroke-width="3"/>')
    for i,gate in enumerate(gates):
        target=gate%length[-1] if closed else gate
        point=min(range(len(length)),key=lambda index:abs(length[index]-target))
        px,py=plan(route[point][0])
        qx,_=altitude(min(gate,length[-1]),0)
        layers.extend((
            f'<circle cx="{px:.2f}" cy="{py:.2f}" r="10" fill="#223338" stroke="#f7f4eb"/>',
            f'<text x="{px:.2f}" y="{py+4:.2f}" text-anchor="middle" fill="#fff" font-size="11">{i+1}</text>',
            f'<path d="M{qx:.2f} 110 V322" stroke="#a9b1ab" stroke-dasharray="3 4"/>',
            f'<text x="{qx-4:.2f}" y="339" font-size="11">{i+1}</text>',
            f'<text x="{40+i%3*280}" y="{393+i//3*27}" font-size="14">{i+1}. {escape(section_names[i])}</text>',
        ))
    for i,(surface,color) in enumerate(COLORS.items()):
        layers.append(f'<circle cx="{47+i*128}" cy="452" r="5" fill="{color}"/>')
        layers.append(f'<text x="{59+i*128}" y="457" font-size="13">{surface}</text>')
    layers.extend((
        f'<text x="490" y="105" font-size="12">{max(y):.0f} m</text>',
        f'<text x="450" y="322" font-size="12">{ymin:.0f} m</text>',
        f'<text x="490" y="358" font-size="12">0 m</text><text x="803" y="358" font-size="12">{length[-1]:.0f} m</text>',
        '<text x="40" y="496" width="830" font-size="14">',
    ))
    import textwrap
    for line_i,line in enumerate(textwrap.wrap(notes["insight"],115)):
        layers.append(f'<tspan x="40" dy="{0 if line_i==0 else 21}">{escape(line)}</tspan>')
    layers.append('</text></g></svg>')
    (ROOT/"docs"/"diagrams"/f"course-{identity}.svg").write_text("\n".join(layers)+"\n")


def main():
    with (ROOT/"docs/COURSES.tsv").open() as stream:
        notes={row["id"]:row for row in csv.DictReader(stream,delimiter="\t")}
    for course in sorted((ROOT/"assets/tracks").glob("*.course")):
        identity=shlex.split(course.read_text().splitlines()[0])[2]
        if identity in notes:
            render(course,notes.pop(identity))
    if notes:
        raise ValueError(f"course notes lack source: {', '.join(notes)}")


if __name__=="__main__":
    main()
