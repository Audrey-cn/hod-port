    // Original SET placement, static surface. The wrapped one-texel gutter
    // lets the existing clamp-to-edge sampler interpolate across tile cuts.
    void viscera(int /*ticks*/){
        // Visible cavity, including connected holes beyond room 16.
        if(!far.id||viewX>=3184||viewY>=1984||viewX+width<=592||viewY+height<=464)return;
        struct Patch {int x,y,w,h,u,v;};
        static constexpr Patch regions[]={
#include "../private/viscera.inc"
        };
        for(const auto& r:regions){
            blit(far,r.x-viewX,r.y-viewY,r.w,r.h,r.u,r.v,r.w,r.h);
        }
    }
#include "legion.inc"
