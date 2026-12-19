"""Run from repo root with python3 -B hazards/fire_verify.py "$SRC"."""
from reference import *
names='''sub_823901E8 sub_82390590 sub_82390A28 sub_82391448 sub_82390DA0 sub_82390EB0 sub_82583368
__savegprlr_22 __restgprlr_22 __savegprlr_25 __restgprlr_25 __savefpr_25 __restfpr_25 __savegprlr_26 __restgprlr_26'''
constants=[
 (0x37c6d0,0x102fcc,0x82102fdc,1.),
 (0x37c6ec,0x1030b4,0x821030c4,0.),
 (0x37d950,0x1030b8,0x821030c8,-1.),
 (0x37d954,0x1df5f8,0x821dfc30,99999.),
 (0x37d960,0x1df0f0,0x821df710,.015625),
 (0x37d970,0x1d8f78,0x821d9470,300.),
 (0x37d980,0x1c47cc,0x821c497c,.8),
 (0x37d984,0x1bd490,0x821bd4a8,.9),
 (0x37d9b4,0x1d67f4,0x821d6c94,64.),
 (0x37da20,0x103d28,0x82103d38,.2),
 (0x37dab8,0x103af0,0x82103b00,10.),
 (0x37d54c,0x1f8680,0x821f9140,(28.,)*4),
 (0x37d564,0x1f7e80,0x821f8940,(2.,)*4),
 (0,0x0e7d20,0x820e7d30,(1.,)*4),
 (0,0x1d67d4,0x821d6c74,(0,-1,0,1,-1,0,1,0))]
if __name__=='__main__':
    src=Path(sys.argv[1] if len(sys.argv)>1 else os.environ["SRC"])
    data,text=params(src)
    raw=(src/'../default.xex').read_bytes()
    start=sp.run([reader,str(0x8d7448),'1'],input=raw,capture_output=True,check=True).stdout
    assert start==struct.pack('>f',25.6)
    fixtures=struct.pack('>II',0x828f7848,4)+start+values(data,text,constants)
    verify('fire_verify.cpp.in',names,fixtures,["base/stage.cpp","topology/topology.cpp"])
