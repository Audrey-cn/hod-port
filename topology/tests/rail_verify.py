"""Run from repo root with python3 -B topology/tests/rail_verify.py "$SRC"."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'hazards'))
from reference import *
names='''sub_8239BEB8 sub_8239C2D0 sub_8239CA60 sub_8239C918 sub_82454930
__savegprlr_25 __restgprlr_25 __savegprlr_28 __restgprlr_28'''
constants=[
 (0x37c6ec,0x1030b4,0x821030c4,0.),
 (0x388550,0x1f7e00,0x821f88c0,(.5,)*4),
 (0,0x0e7d20,0x820e7d30,(1.,)*4)]
if __name__=='__main__':
    verify('../topology/tests/rail_verify.cpp.in',names,values(*params(sys.argv[1] if len(sys.argv)>1 else os.environ['SRC']),constants),['base/stage.cpp','topology/topology.cpp','topology/floors.cpp'])
