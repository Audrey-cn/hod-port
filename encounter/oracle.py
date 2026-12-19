"""Offline differential checks of P14 weighting against the production C++ code."""
from pathlib import Path
import ast
import json
import os
import struct
import subprocess
import sys
from io import BytesIO

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,os.environ.get('HOD_TOOLS',str(ROOT/'private/tools')))
import reference as ref
from unicorn import UC_HOOK_CODE
from unicorn.arm64_const import (UC_ARM64_REG_X0,UC_ARM64_REG_X1,UC_ARM64_REG_LR,
    UC_ARM64_REG_SP,UC_ARM64_REG_PC)

def bases():
    module=ast.parse((ROOT/'roster/treasure.py').read_text())
    var,=[node for node in module.body if isinstance(node,ast.Assign)
          and isinstance(node.targets[0],ast.Name) and node.targets[0].id=='BASE']
    return ast.literal_eval(var.value)

BASE=bases()
def runtime(raw):
    return BASE[raw>>16]+(raw&65535)

class Oracle:
    def __init__(self):
        raw=ref.load()
        ref.FRAMES.update({'__savegprlr_28','__restgprlr_28'})
        self.ref=ref.Reference(raw)
        self.m=self.ref.u
        elf=ref.ELFFile(BytesIO(raw))
        sym=elf.get_section_by_name('.dynsym')
        self.entry=sym.get_symbol_by_name('sub_823AA6D8')[0]['st_value']
        start=elf.get_section_by_name('.plt')['sh_addr']+32
        for i,rel in enumerate(elf.get_section_by_name('.rela.plt').iter_relocations()):
            if sym.get_symbol(rel['r_info_sym']).name=='sub_825C08C8':
                addr=start+16*i
                self.m.mem_write(addr,struct.pack('<I',0xd65f03c0))
                self.m.hook_add(UC_HOOK_CODE,self.draw,begin=addr,end=addr)
                break
        else:raise ValueError('missing random service')
        self.m.mem_map(ref.BASE+0x821d4000,4096)
        self.store(0x821d4878,*BASE)

    def draw(self,u,pc,size,data):
        assert u.reg_read(UC_ARM64_REG_X0)==ref.CTX
        bound=struct.unpack('<Q',u.mem_read(ref.CTX+32,8))[0]
        value=self.roll if self.weighted and not self.bounds else self.choice
        self.bounds.append(bound)
        u.mem_write(ref.CTX,struct.pack('<Q',value))

    def store(self,addr,*v):
        self.m.mem_write(ref.BASE+addr,struct.pack('>'+str(len(v))+'I',*v))

    def run(self,pool,bonuses,roll,backups=(0x10006,),choice=0):
        self.roll,self.choice,self.bounds=roll,choice,[]
        self.weighted=bool(pool)
        assert len(pool)+len(backups)<256
        m=self.m
        obj=ref.DATA
        m.mem_write(ref.CTX,bytes(4096))
        m.mem_write(ref.CTX+16,struct.pack('<Q',ref.GSP))
        m.mem_write(ref.CTX,struct.pack('<Q',obj))
        self.store(obj+260,len(pool))
        self.store(obj+268,obj+1024,obj+1024+4*(len(pool)+len(backups)))
        self.store(obj+300,*bonuses)
        rows=[*pool,*[(k,0) for k in backups]]
        self.store(obj+1024,*[obj+2048+i*8 for i in range(len(rows))])
        self.store(obj+2048,*[val for k,w in rows for val in (runtime(k),w*10)])
        for reg,value in ((UC_ARM64_REG_X0,ref.CTX),(UC_ARM64_REG_X1,ref.BASE),
                          (UC_ARM64_REG_LR,ref.STOP),(UC_ARM64_REG_SP,ref.SP)):
            m.reg_write(reg,value)
        m.emu_start(self.entry,ref.STOP,count=100000)
        assert m.reg_read(UC_ARM64_REG_PC)==ref.STOP
        got=struct.unpack('<I',m.mem_read(ref.CTX,4))[0]
        return got,tuple(self.bounds)

CPP=r"""
#include "encounter/settlement.hpp"
#include <iostream>
#include <cstdint>
int main(){
    int n,a,b;
    reward23::Bonus bonus;
    std::uint32_t first,second;
    while(std::cin>>n>>bonus.gear>>bonus.soul>>bonus.luck>>first>>second>>a>>b){
        loot20::Drop drop;
        drop.tableA=a;drop.tableB=b;
        for(int i=0;i<n;++i){
            loot20::Candidate c;
            if(!(std::cin>>c.id>>c.weight))return 1;
            drop.pool.push_back(c);
            std::cout<<reward23::weight(c,bonus)<<" ";
        }
        std::cout<<reward23::select(drop,first,second,0,bonus)<<"\n";
    }
}
"""
def compile_cpp(dest):
    binary=dest/'weight'
    cmd=[os.environ.get('CXX','clang++'),'-std=c++20','-O1','-Wall','-Wextra','-Werror',
         '-fsanitize=undefined,address','-fno-sanitize-recover=all','-I',str(ROOT),
         '-x','c++','-','-o',str(binary)]
    subprocess.run(cmd,input=CPP,text=True,check=True,cwd=dest)
    return binary

def native(binary,requests):
    lines=[]
    for pool,bonus,first,second,groups in requests:
        values=[len(pool),*bonus,first,second,*groups,*[n for row in pool for n in row]]
        lines.append(' '.join(map(str,values)))
    q=subprocess.run([str(binary)],input='\n'.join(lines)+'\n',text=True,capture_output=True)
    if q.returncode:raise RuntimeError(q.stderr[:2048])
    out=[list(map(int,row.split())) for row in q.stdout.splitlines()]
    assert len(out)==len(lines)
    return out

def infer(oracle,item,bonus):
    # Distinct backup makes the last accepted roll observable even for
    # weights below the unconditional 10000 draw range.
    fallback=0x10004 if item[0]!=0x10004 else 0x10003
    def accepted(roll):
        got,bounds=oracle.run([item],bonus,roll,(fallback,))
        assert got in (runtime(item[0]),runtime(fallback))
        return got==runtime(item[0]),bounds[0]
    _,bound=accepted(0)
    if bound>10000:
        assert accepted(bound-1)[0]
        return bound
    left,right=0,bound
    while left<right:
        mid=(left+right)//2
        if accepted(mid)[0]:left=mid+1
        else:right=mid
    return left

def external(groups):
    # Use the original eligibility masks for the first roster member.
    import re
    text=(ROOT/'roster/private/treasure.inc').read_text()
    rows=text.split('Extra pool[]={',1)[1].split('};',1)[0]
    parsed=[tuple(map(int,r)) for r in re.findall(r'\{(\d+),(\d+),(\d+)\}',rows)]
    return [raw for group in groups for g,mask,raw in parsed if g==group and mask&1]

def main():
    if not __debug__:raise RuntimeError('turn on assertions')
    os.umask(0o077)
    dest=ROOT/'private/oracle23'
    dest.mkdir(mode=0o700,parents=True,exist_ok=True)
    binary=compile_cpp(dest)
    oracle=Oracle()
    bonuses=[(0,0,0),(1,0,0),(2,0,0),(0,1,0),(0,2,0),(1,1,0),
             (1,2,0),(2,1,0),(2,2,0),(0,0,1),(0,0,300),(1,0,13),
             (0,1,97),(2,2,299),(1,2,111),(2,1,300)]
    # These two reserved categories check resolver boundaries only.
    requests=[]
    for kind in range(1,16):
        for pos in sorted({0,BASE[kind+1]-BASE[kind]-1}):
            raw=(kind<<16)|pos
            for weight in (1,3,123,499,999,1000,1001):
                for bonus in bonuses:
                    requests.append(([(raw,weight)],bonus,0,0,(-1,-1)))
    errors=[]
    for fixture,(expected,_) in zip(requests,native(binary,requests)):
        pool,bonus=fixture[:2]
        actual=infer(oracle,pool[0],bonus)
        if actual!=expected:
            errors.append(dict(raw=hex(pool[0][0]),weight=pool[0][1],bonus=bonus,cpp=expected,arm=actual))
    print('weight cases',len(requests),'mismatches',len(errors),errors[:2],flush=True)
    # Input SET ids known to be eligible for hero 0. The reference receives
    # the already filtered pointer table and runtime ids, as in P14.
    sets=[
        [(0x10003,1),(0x20001,1),(0xd0001,1)],
        [(0x10003,400),(0x30000,300),(0x60000,300)],
        [(0x20001,389),(0xd0001,611)],
        [(0x30000,620),(0x60000,570),(0x10003,200)],
        [(0x60000,1001),(0x30000,1000)],
        [(0xd0001,333),(0x20001,333),(0x10003,333)],
    ]
    preliminary=[(rows,bonus,0,0,(-1,-1)) for rows in sets for bonus in bonuses]
    mixed=[]
    backup_rows={}
    for fixture,output in zip(preliminary,native(binary,preliminary)):
        rows,bonus=fixture[:2]
        sums=[0]
        for w in output[:-1]:sums.append(sums[-1]+w)
        bound=max(10000,sums[-1])
        boundaries={p+step for p in [*sums,10000,bound] for step in (-1,0,1)}
        for roll in sorted(x for x in boundaries if 0<=x<bound):
            for groups in [(-1,-1),(0,1)]:
                if groups not in backup_rows:backup_rows[groups]=external(groups)
                pool=backup_rows[groups]
                second=[0,len(pool)-1] if pool and roll>=sums[-1] else [0]
                for index in second:
                    mixed.append((rows,bonus,roll,index,groups))
    mismatch=[]
    fallbacks=0
    expanded=0
    for fixture,result in zip(mixed,native(binary,mixed)):
        rows,bonus,roll,index,groups=fixture
        backups=backup_rows[groups]
        total=sum(result[:-1])
        got,bounds=oracle.run(rows,bonus,roll,backups,index)
        expected=(max(total,10000),)
        if roll>=total and backups:
            expected+=(len(backups),)
            fallbacks+=1
        expanded+=roll>=10000
        if got!=runtime(result[-1]) or bounds!=expected:
            mismatch.append(dict(candidates=rows,bonus=bonus,roll=roll,secondary=index,
                                 groups=groups,arm=got,cpp=runtime(result[-1]),bounds=bounds,expected=expected))
    print('pool draws',len(mixed),'fallback',fallbacks,'roll>=10000',expanded,
          'mismatches',len(mismatch),mismatch[:2],flush=True)
    # With no eligible primary item, the P14 routine consumes no primary
    # draw. Check its hardcoded fallback and both ends of the external pool.
    empty=[]
    for groups in ((-1,-1),(0,1)):
        backups=backup_rows[groups]
        for index in ([0,len(backups)-1] if backups else [0]):
            empty.append(([],(0,0,0),0,index,groups))
    for fixture,(selected,) in zip(empty,native(binary,empty)):
        rows,bonus,roll,index,groups=fixture
        backups=backup_rows[groups]
        got,bounds=oracle.run(rows,bonus,roll,backups,index)
        assert got==runtime(selected) and bounds==((len(backups),) if backups else ())
    print('empty primary fallback',len(empty),'passed')
    exploratory=[([(k,123)],b,0,0,(-1,-1)) for k,b in (
        (0x30001,(3,0,0)),(0x60001,(0,3,0)),(0x30001,(0,0,301)))]
    unusual=[]
    for q,(w,_) in zip(exploratory,native(binary,exploratory)):
        unusual.append(dict(raw=hex(q[0][0][0]),bonus=q[1],cpp=w,arm=infer(oracle,q[0][0],q[1])))
    report=dict(p14=ref.DIGEST,weight_cases=len(requests),category_probes=list(range(1,16)),
        bonus_cases=bonuses,weight_mismatches=errors,draw_cases=len(mixed),fallback_draws=fallbacks,
        expanded_rolls=expanded,empty_primary=len(empty),selection_mismatches=mismatch,extra_range=unusual)
    (dest/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    return int(bool(errors or mismatch))

if __name__=='__main__':
    raise SystemExit(main())
