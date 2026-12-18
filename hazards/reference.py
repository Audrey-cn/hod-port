"""Local-only harness for comparing native device state to recompiled TU2 code."""
import os,hashlib,struct,subprocess as sp,sys,re,tempfile
from pathlib import Path
from gate_verify import here,sdk,source,reader
def oracle(names):
    names=set(names.split());found={}
    for f in source.glob("*_recomp.*.cpp"):
        for n,t in re.findall(r'DEFINE_REX_FUNC\((\w+)\) (\{.*?\n\})', f.read_text(),re.S):
            if n in names:
                assert n not in found
                found[n]='DEFINE_REX_FUNC('+n+') '+t
    assert set(found)==names,names-set(found)
    return '\n'.join('DEFINE_REX_FUNC('+n+');' for n in sorted(found))+'\n'+'\n'.join(found[k] for k in sorted(found))
def params(src):
    xex=(Path(src)/'../default.xex').read_bytes()
    assert hashlib.sha256(xex).hexdigest()=='0d625b8143e6f25aca7fa483fbd4b649cd01bcd446bb26b78a0ee25b46e66dd8'
    def read(off,n):
        data=sp.run([reader,str(off),str(n//4)],input=xex,capture_output=True,check=True).stdout
        assert len(data)==n
        return data
    return read(0,0x1f9600),read(0x360000,0x60000)
def values(data,text,constants):
    result=b''
    for pc,addr,dst,expected in constants:
        if pc:
            op=struct.unpack_from('>I',text,pc-0x360000)[0]
            assert op>>26==48 or op>>26==14,hex(pc)
        fmt='f' if isinstance(expected,float) else 'i'
        if isinstance(expected,tuple):fmt='f'*len(expected) if isinstance(expected[0],float)else 'i'*len(expected)
        vals=expected if isinstance(expected,tuple) else (expected,)
        raw=struct.pack('>'+fmt,*vals)
        assert data[addr:addr+len(raw)]==raw,hex(addr)
        result+=struct.pack('>II',dst,len(raw))+raw
    return result+bytes(8)
def verify(template,names,fixtures,extra=()):
    if not __debug__:raise RuntimeError('enable assertions')
    shared=(here/'gate_verify.cpp.in').read_text().split('IGNORE(82250AD8)')[0].replace('#include "mechanisms.hpp"','#include <rex/ppc/intrinsics.h>\n#include "mechanisms.hpp"')
    shared=shared.replace('assert(v==0);c.r3.u64=0;', 'assert(v<=1);c.r3.u64=v;')
    code=shared+(here/'vectors.inc').read_text()+(here/template).read_text().replace('/* FUNCTIONS */',oracle(names))
    temp=here/'private';temp.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=temp) as tmp:
        test=Path(tmp)/'verify'
        sp.run(['clang++','-std=c++23','-O2','-ffp-contract=off','-Wno-asm-operand-widths','-I'+str(sdk/'include'),'-I'+str(sdk/'thirdparty/simde'),'-I'+str(here),'-x','c++','-',*extra,'-o',test],input=code.encode(),check=True)
        sp.run([test],input=fixtures,check=True)
