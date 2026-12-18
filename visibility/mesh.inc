    struct Region {int x,y,w,h;};
    std::array<std::vector<Region>,3> ranges;
    void coverage(const Bytes& b){
        std::istringstream src(std::string(b.begin(),b.end()));
        int layer=0;
        Region a{};
        while(src>>layer>>a.x>>a.y>>a.w>>a.h){
            if(layer<0||layer>2||a.x<0||a.y<0||a.w<1||a.h<1||a.w>bg.w||a.h>bg.h||
               a.x>bg.w-a.w||a.y>bg.h-a.h)throw std::runtime_error("bad map extent");
            ranges[layer].push_back(a);
        }
        if(!src.eof()||ranges[1].empty()||ranges[2].empty())
            throw std::runtime_error("incomplete visibility map");
    }
    // Each rectangle is disjoint, using identical world-space coordinates
    // at shared edges. Preserve the original screen-space UV for parallax.
    void scenery(int layer,Tex t,float x,float y,float w,float h,Color tint={}){
#ifdef HOD_COMPARE
        if(reference){full(t,x,y,w,h,tint);return;}
#endif
        // Fractional nearest-neighbour magnification can place a sample
        // exactly on a texel boundary. Retain the one-quad coordinate plane
        // on that display/zoom combination to avoid independent rounding.
        if(layer&&snapX>1.f&&(std::abs(snapX-std::round(snapX))>.0001f||
                             std::abs(snapY-std::round(snapY))>.0001f)){
            full(t,x,y,w,h,tint);return;
        }
        if(layer){
            for(auto& q:ranges[layer])
                blit(t,q.x-viewX,q.y-viewY,q.w,q.h,q.x,q.y,q.w,q.h,tint);
            return;
        }
        const float sx=t.w/w,sy=t.h/h;
        for(auto& q:ranges[0]){
            float l=std::max(q.x-viewX,x),top=std::max(q.y-viewY,y);
            float r=std::min(q.x+q.w-viewX,x+w),bottom=std::min(q.y+q.h-viewY,y+h);
            if(l>=r||top>=bottom)continue;
            blit(t,l,top,r-l,bottom-top,(l-x)*sx,(top-y)*sy,(r-l)*sx,(bottom-top)*sy,tint);
        }
    }
#ifdef HOD_COMPARE
    bool reference=false;
    void compare(const Play& p,int w,int h,int down,uint64_t stick,const Motion& m,int hz,bool option){
        auto capture=[&](bool fullScene){
            reference=fullScene;
            paint(p,w,h,down,stick,m,1.f,hz,option);
            std::vector<unsigned char> pixels(size_t(w)*h*4);
            glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            return pixels;
        };
        auto ref=capture(true),test=capture(false);
        int changed=0,peak=0,large=0;int64_t error=0;
        for(size_t i=0;i<ref.size();i+=4){
            int delta=0;
            for(size_t c=0;c<3;c++){
                int d=std::abs(test[i+c]-int(ref[i+c]));
                delta=std::max(d,delta);error+=d;
            }
            peak=std::max(peak,delta);
            changed+=delta!=0;large+=delta>4;
        }
        LOG("compare pixels=%d zoom=%d tick=%d changed=%d peak=%d over4=%d diff=%lld error=%x",
            w*h,p.zoom,p.ticks,changed,peak,large,(long long)error,glGetError());
    }
#endif
