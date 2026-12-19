"""Run from repo root with python3 -B hazards/gate_verify.py "$SRC".

Host-only check. No generated guest code or game assets enter the APK.
TU2 class identification uses each constructor's parameter layout, ordered
vtable callback offsets and control flow. Base XEX pointers are not TU2 PCs.
For the nine timer/signal tests and two turnFloor callbacks, load the values
from position-matched instructions in the verified base binary. TU2 rdata
itself is unavailable. Compare fixed-step state after every call.

Base update PC -> TU2 function(s)
    bossDoor   8236D348 -> 823805C8 / 82380BB8
    shutterV   823918D8 -> 823A55B0 / 823A5CE0
    shutterH   823A84B8 -> 823BC620 / 823BC700 / 823BCC80
    switch     823940D8 -> 823A7E18
    footSwitch 8237EA18 -> 82392850
    turnFloor  823971F8 -> 823AB2A0; SET reader 82396EA0 -> 823AAF48

This compares the timers, gate directions and movement. Input contact and
the OPD playback-complete bit are fixture signals. switch angle is normalized
and footSwitch is tested both as a held contact and with its shipped word1=0
momentary release sequence.
Texture cropping, collision shape, sound and the original scheduler are
outside the scope of the oracle.
"""
import hashlib,os,re,struct,subprocess as sp,sys,tempfile
from pathlib import Path
here=Path(__file__).resolve().parent
root=here.parent
sdk=Path(os.environ.get("REX_SDK",str(root/"private/tools/rex-sdk")))
source=Path(os.environ.get("REX_GEN",str(root/"private/tools/rex-gen")))/"default"
reader=Path(os.environ.get("STAGE_READER",str(root/"private/tools/stage-test")))
def compile_oracle():
    names=set(("sub_"+s for s in "823A55B0 823A5CE0 82380BB8 823805C8 823BCC80 823BC620 823BC700 823A7E18 82392850 823AAF48 823AB2A0".split()))
    names.update(("__savegprlr_29","__restgprlr_29"))
    parts={}
    for f in source.glob("*_recomp.*.cpp"):
        for n,t in re.findall(r'(DEFINE_REX_FUNC\(\w+\)) (\{.*?\n\})', f.read_text(),re.S):
            name=n.split("(")[1][:-1]
            if name in names:
                assert name not in parts
                parts[name]=n+" "+t
    assert set(parts)==names,names-set(parts)
    return "\n".join(parts[k] for k in sorted(parts))
def fields(src):
    # Base and TU2 use different addresses. Bind by paired instruction offsets
    # in these verified update functions. Check every D-form load before use.
    xex=(Path(src)/'../default.xex').read_bytes()
    assert hashlib.sha256(xex).hexdigest()=='0d625b8143e6f25aca7fa483fbd4b649cd01bcd446bb26b78a0ee25b46e66dd8'
    def read(off,n):
        r=sp.run([reader,str(off),str(n//4)],input=xex,capture_output=True,check=True)
        assert len(r.stdout)==n
        return r.stdout
    rdata=read(0,0x1e0000)
    text=read(0x360000,0x60000)
    result=b''
    for instruction,base_reg,offset,tu2,value in (
        (0x36d398,0x1e0000,-0x75b0,0x821d8f38,2.0),
        (0x36d40c,0x100000,0x2fcc,0x82102fdc,1.0),
        (0x36d3a4,0x102fcc,0xe8,0x821030c4,0.0),
        (0x394168,0x1e0000,-0x7dd8,0x821d8700,5.0),
        (0x394124,0x103828,0x2c8,0x82103b00,10.0),
        (0x396ee8,0x1c0000,0x42ec,0x821c448c,0.15),
        (0x37eaa8,0x1c0000,-0x2200,0x821bde38,-4.0)):
        op=struct.unpack_from(">I",text,instruction-0x360000)[0]
        assert op>>26==48 and op&65535==offset&65535
        field=rdata[base_reg+offset:base_reg+offset+4]
        assert field==struct.pack(">f",value)
        result+=struct.pack(">I",tu2)+field
    sys.path.insert(0,str(here.parent/"actors"))
    from export_actors import sequences,section
    blob=(Path(src)/"gimmick/yuka0/p_yuka0.opd").read_bytes()
    ticks=sum(n for _,n in sequences(section(blob,0x44))[0])
    assert ticks==50
    return result
if __name__=='__main__':
    if not __debug__:raise RuntimeError("enable assertions")
    values=fields(sys.argv[1] if len(sys.argv)>1 else os.environ["SRC"])
    code=(here/"gate_verify.cpp.in").read_text().replace("/* FUNCTIONS */",compile_oracle())
    (here/"private").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=here/"private") as tmp:
        test=Path(tmp)/"verify"
        sp.run(["clang++","-std=c++23","-ffp-contract=off","-O2","-Wno-asm-operand-widths","-I"+str(sdk/"include"),"-I"+str(sdk/"thirdparty/simde"),"-I"+str(here),"-x","c++","-","-o",test],input=code.encode(),check=True)
        sp.run([test],input=values,check=True)
