"""Host-only, private comparison against the three DLC modules. No APK input."""
from pathlib import Path
from hashlib import sha256
import os,re,struct,subprocess,sys,tempfile

HERE=Path(__file__).resolve().parent
SDK=Path(os.environ.get("REX_SDK",str(ROOT/"private/tools/rex-sdk")))
GEN=Path(os.environ.get("REX_GEN",str(ROOT/"private/tools/rex-gen")))
READ=Path(os.environ.get("STAGE_READER",str(ROOT/"private/tools/stage-test")))

def module(root,name,digest,ids,fields):
    raw=(root/(name+'.dll')).read_bytes()
    assert sha256(raw).hexdigest()==digest
    base=struct.unpack_from('>I',raw,52)[0]
    source=''.join(f.read_text() for f in sorted((GEN/Path(name).name.lower()).glob('*_recomp.*.cpp')))
    bodies=[]
    for i in ids.split():
        m=re.findall(r'DEFINE_REX_FUNC\('+i+r'\) \{.*?\n\}',source,re.S)
        assert len(m)==1,i
        bodies.append(m[0])
    values=bytearray()
    for off,count in fields:
        data=subprocess.run([READ,str(off),str(count)],input=raw,stdout=subprocess.PIPE,check=True).stdout
        assert len(data)==4*count
        values+=struct.pack('>II',base+off,len(data))+data
    return '\n'.join(bodies),values

def main(dlc):
    root=dlc/'OriginsstagepackEN/dll'
    helpers=' '.join('__'+mode+tail for mode in ('save','rest') for tail in
                     ('gprlr_25','gprlr_26','gprlr_28','gprlr_29','fpr_19','fpr_25'))
    parts=[module(root,'enemy/DLL_FcDracula','f137c3a576a1c0dd9f7df395cfed574f5f434813b404f1e66dd042c150e0cb41',
                 helpers+' sub_8BF19A60 sub_8BF19B40 sub_8BF15328 sub_8BF13348 '
                 'sub_8BF149B8 sub_8BF14C58 sub_8BF15068 sub_8BF19DB8 sub_8BF15558 '
                 'sub_8BF15020 sub_8BF26368 sub_8BF26390 sub_8BF263B8 sub_8BF125B8 sub_8BF14FA8 sub_8BF13F30 sub_8BF14100 sub_8BF13888 '
                 'sub_8BF10060 sub_8BF10068',
                 [(1472,4),(7440,130),(201032,14),(202004,3),(0x30170,30),(0x304a0,2)]),
           module(root,'shot/dllshotFcDraFire','1bde1178ae15b2677a3962cf07790115d527f86d2da27ab4e0eed2195a34c2a4',
                  'sub_85611AE0 sub_85611C90',[(7356,28),(0x3144c,1)]),
           module(root,'shot/dllshotFcDraMaku','fd91e1fd4fe66f08181cc63824aff5c5a4b7c8c73cc67fb79de37d157ee7b877',
                  'sub_85691AC8 sub_85691C70',[(7356,31),(0x3144c,1)])]
    compare("fc_verify.cpp.in",parts)

def compare(template,parts):
    code=(HERE/template).read_text().replace('/* LOCAL_FUNCTIONS */','\n'.join(p[0] for p in parts))
    fixture=b''.join(p[1] for p in parts)+bytes(8)
    with tempfile.TemporaryDirectory() as tmp:
        test=Path(tmp)/'compare'
        subprocess.run(['clang++','-std=c++23','-O2','-ffp-contract=off','-Wno-asm-operand-widths',
                        '-I'+str(SDK/'include'),'-I'+str(SDK/'thirdparty/simde'),'-I'+str(HERE),'-I'+str(HERE.parents[1]/'encounter'),
                        '-x','c++','-','-o',test],input=code.encode(),check=True)
        subprocess.run([test],input=fixture,check=True)
if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    main(Path(sys.argv[1]))
