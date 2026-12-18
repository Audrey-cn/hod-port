"""Build the co-op actor sheet from the supplied player OPD and stage assets."""
from pathlib import Path
import sys
root=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(root),str(root/'actors'),str(root/'map'),str(root/'hud')]
from export_more import Enemy,mirror,write
from export_hud import surface
def export(data,out):
    a=Enemy(data/'opd/player/skl_pl/p_skl_pl.opd')
    clips={k:[(n,mirror(a.render(i))) for i,n in frames if n] for k,frames in enumerate(a.sequences)}
    clips[9]=[(1,(-24,-56,surface(data/'gimmick/cemet00/cemet00_00.dds',(48,56),'A1R5G5B5')))]
    if len(a.frames)!=35 or len(a.sequences)!=9:raise ValueError('unknown player skeleton OPD')
    # Detached arm at its authored pivot for the rotating throw.
    clips[10]=[(1,mirror(a.render(18)))]
    write(out,'party25',clips)
if __name__=='__main__': export(*map(Path,sys.argv[1:]))
