// Included in Renderer. One premultiplied RGBA texture loaded by tex("hud19",true).
void status(const Play& p) {
    // An additional half texel on both axes matches the original gauge sampling.
    blit(hud,47.5f,-.5f,496,192,0,0,496,192,{.92f,.90f,.87f});
    blit(faces,63.5f,-.5f,144,144,144*(p.gear.hero%4),144*(p.gear.hero/4),144,144,{.93f,.92f,.91f});
    blit(hud,47.5f,-.5f,176,128,152,200,176,128);
    int hp=p.skeletonHp?p.skeletonHp:std::clamp(p.hp,0,303), mp=p.skeletonHp?0:std::clamp(p.mp,0,100);
    blit(hud,288,64,208.f*hp/(p.skeletonHp?100:303),12,2,360,4,12);
    blit(hud,288,85,208.f*mp/100,12,18,360,4,12);
    auto value=[&](int n, float top) {
        for(int i=2;i>=0;--i,n/=10){
            int d=n%10;
            blit(hud,212.75f+22.5f*i,top,24,36,336+16*(d%8),200+24*(d/8),16,24);
        }
    };
    value(hp,40.5f);
    value(mp,75.f);

    const int rem=std::max(0,1800*60-p.ticks);
    const int mm=rem/3600, ss=rem/60%60, cs=rem%60*100/60;
    blit(hud,1648,32,200,68,512,80,200,68);
    auto timeDigit=[&](int x,int d,bool small=false){
        const int h=small?32:48;
        blit(hud,x,small?65:53,32,h,512+(d%5)*32,(small?256:160)+(d/5)*h,32,h);
    };
    timeDigit(1655,mm/10);
    timeDigit(1686,mm%10);
    blit(hud,1713,69,13,32,672,288,13,32);
    timeDigit(1725,ss/10);
    timeDigit(1755,ss%10);
    blit(hud,1781,69,13,32,672,256,13,32);
    timeDigit(1788,cs/10,true);
    timeDigit(1810,cs%10,true);
    if(p.paused||!p.hp||!rem){
        box(0,0,1920,1080,{.03,.02,.04,.58});
        if(p.paused)blit(ui,705,415,510,84,0,454,340,56);
        box(830,580,260,112,{.37,.28,.16,.78});
        blit(ui,810,594,300,84,340,454,200,56);
    }
}
