"""Host-only differential: original TU2 last selection sub_822A67D0 vs
encounter/select.hpp LastSelection. Requires logs/scratch/tu2_image.bin."""
from pathlib import Path
import os,re,subprocess,tempfile,sys
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
SDK=Path(os.environ.get("REX_SDK",str(ROOT/"private/tools/rex-sdk")))
GEN=Path(os.environ.get("REX_GEN",str(ROOT/"private/tools/rex-gen")))
IMG=Path(os.environ.get("TU2_IMAGE",str(ROOT/"private/tools/tu2_image.bin")))
def body(symbol):
    srcs=sorted((GEN/"default").glob("harmonyrecomp_recomp.*.cpp"))
    for f in srcs:
        s=f.read_text()
        m=re.search(r'DEFINE_REX_FUNC\('+symbol+r'\) \{(.*?)\n\}',s,re.S)
        if m: return m.group(0)
    raise SystemExit("missing "+symbol)
def main():
    if not IMG.exists(): raise SystemExit(f"missing {IMG}; run logs/xexp_apply.py first")
    code=(HERE/"last_verify.cpp.in").read_text()
    code=code.replace("/* GEO_FUNC */",body("sub_8224EEB8"))
    code=code.replace("/* LAST_FUNC */",body("sub_822A67D0"))
    with tempfile.TemporaryDirectory() as tmp:
        exe=Path(tmp)/"compare"
        cmd=["clang++","-std=c++23","-O1","-ffp-contract=off","-Wno-asm-operand-widths",
             "-I"+str(SDK/"include"),"-I"+str(SDK/"thirdparty/simde"),"-I"+str(HERE),
             "-I"+str(ROOT/"encounter"),'-DTU2_IMAGE="'+str(IMG)+'"',
             "-x","c++","-","-o",str(exe)]
        subprocess.run(cmd,input=code.encode(),check=True)
        subprocess.run([str(exe)],check=True,cwd=str(ROOT))
if __name__=="__main__": main()
