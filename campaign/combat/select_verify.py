"""Host-only differential: original TU2 selection bodies vs encounter/select.hpp.
Requires local logs/scratch/tu2_image.bin (rebuild with logs/xexp_apply.py)."""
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
    code=(HERE/"select_verify.cpp.in").read_text()
    code=code.replace("/* ASYU_FUNC */",body("sub_82261F98"))
    code=code.replace("/* PUPPET_FUNC */",body("sub_822AF728"))
    code=code.replace("/* RANGE_FUNC */",body("sub_825C08C8"))
    with tempfile.TemporaryDirectory() as tmp:
        exe=Path(tmp)/"compare"
        cmd=["clang++","-std=c++23","-O1","-ffp-contract=off","-Wno-asm-operand-widths",
             "-I"+str(SDK/"include"),"-I"+str(SDK/"thirdparty/simde"),"-I"+str(HERE),
             "-I"+str(ROOT/"encounter"),'-DTU2_IMAGE="'+str(IMG)+'"',
             "-x","c++","-","-o",str(exe)]
        subprocess.run(cmd,input=code.encode(),check=True)
        subprocess.run([str(exe)],check=True,cwd=str(ROOT))
if __name__=="__main__": main()
