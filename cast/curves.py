"""Compile right-facing melee intervals. The generated lookup owns no pointers."""
from pathlib import Path
from export_actors import check,section
from ambient_data import rectangles

def track(path,seq,shift,flip,embedded):
    boxes=rectangles(section(path.read_bytes(),0x3c))
    end=0
    out=[]
    for k,dt in seq:
        if not dt:continue
        end+=dt
        rects=boxes[k][int(embedded):]
        check(len(rects)<=2,'unknown contact count')
        if not rects:continue
        # Preserve both contacts when the whip bends, using the larger area
        # as the primary rectangle rather than filling their empty corners.
        ordered=sorted(rects,key=lambda r:-r[2]*r[3])
        row=[]
        for x,y,w,h in ordered:
            row.append((-x-w if flip else x)+shift[0])
            row.extend((y+shift[1],w,h))
        if len(row)==4:row.extend((0,0,0,0))
        out.append((end-dt,end,*row))
    check(out and end<120,'attack without a timing window')
    return out

class Curves:
    def __init__(self):
        self.windows=[]
        self.clips=[(0,0,0)]*3
    def add(self,length,steps):
        check(0<length<=90 and steps[-1][1]<=length,'invalid attack length')
        self.clips.append((length,len(self.windows),len(steps)))
        self.windows.extend(steps)
    def write(self,file):
        lines=['inline constexpr Window windows[]={']
        for start,end,*z in self.windows:
            lines.append('{%d,%d,{%d,%d,%d,%d},{%d,%d,%d,%d}},'%(start,end,*z))
        lines+=['};','inline constexpr Clip clips[]={']
        lines+=['{%d,%d,%d},'%row for row in self.clips]
        lines+=['};']
        Path(file).write_text('\n'.join(lines)+'\n',encoding='ascii')
