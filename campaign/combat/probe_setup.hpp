

void setup(){
    mem.fill(0);out.clear();put(entity,vt);
    for(uint32_t i:{64,352,652,344,388,392,412,448,608,716,720})put(vt+i,i);
    put(entity+696,anim);put(entity+600,anim+500);put(entity+616,anim+1000);
}
void run(void(*func)(PPCContext&,uint8_t*),float dt=1.f/60){
    PPCContext ctx{};
    ctx.r1.u64=0xfe00;ctx.r3.u64=entity;ctx.f1.f64=dt;
    func(ctx,nullptr);
    assert(ctx.r1.u64==0xfe00);
}
uint32_t word(){
    uint32_t n=0; assert(fread(&n,4,1,stdin)==1);return std::byteswap(n);
}
}
