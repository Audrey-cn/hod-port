simde__m128i vectorLoad(uint32_t p){
    alignas(16) uint8_t data[16];
    for(int i=0;i<16;++i)data[i]=load<uint8_t>(p+i);
    return simde_mm_load_si128(reinterpret_cast<const simde__m128i*>(data));
}
void vectorStore(uint32_t p,simde__m128i n){
    alignas(16) uint8_t data[16];
    simde_mm_store_si128(reinterpret_cast<simde__m128i*>(data),n);
    for(int i=0;i<16;++i)put(p+i,data[i]);
}
#define REX_LOAD_U16 load<uint16_t>
#define REX_STORE_U16 put<uint16_t>
#define REX_LOAD_VECTOR vectorLoad
#define REX_STORE_VECTOR vectorStore
void table(){
    uint32_t words[2];
    while(true){
        assert(fread(words,4,2,stdin)==2);
        auto p=std::byteswap(words[0]),n=std::byteswap(words[1]);
        if(!n)return;
        for(uint32_t i=0;i<n;++i){int c=getchar();assert(c>=0);put<uint8_t>(p+i,c);}
    }
}
void invoke(void(*fn)(PPCContext&,uint8_t*),uint32_t a=obj,uint32_t b=msg,uint32_t c=0,uint32_t d=msg,float dt=1.f/60){
    PPCContext ctx{};ctx.r1.u64=0xfe00;ctx.r3.u64=a;ctx.r4.u64=b;ctx.r5.u64=c;ctx.r6.u64=d;ctx.f1.f64=dt;
    fn(ctx,nullptr);assert(ctx.r1.u64==0xfe00);
}
