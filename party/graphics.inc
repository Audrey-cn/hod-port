    Sheet unions;
    Tex holy{};
    struct CrossVertex { float x,y,z,u,v; };
    std::vector<CrossVertex> model;
    std::vector<std::array<uint16_t,3>> faces26;
    void loadCross(const Bytes& b){
        std::istringstream s(std::string(b.begin(),b.end()));
        model.resize(537);
        for(auto& v:model)if(!(s>>v.x>>v.y>>v.z>>v.u>>v.v))
            throw std::runtime_error("SP00 vertex");
        uint16_t a=0,c=0,d;
        for(int i=0;i<910;++i){
            if(!(s>>d)||d>=model.size())throw std::runtime_error("SP00 index");
            if(i>1&&a!=c&&c!=d&&a!=d)faces26.push_back({a,c,d});
            a=c;c=d;
        }
        if(faces26.size()!=350)throw std::runtime_error("SP00 strip");
    }
    // Orthographic turn around the supplied mesh's Y axis. The scene uses a
    // 2D alpha pass without a depth attachment, so order opaque facets locally.
    void cross26(float x,float y,float size,float angle){
        x-=viewX;y-=viewY;
        if(x<-size||y<-size||x>width+size||y>height+size)return;
        if(bound!=holy.id){flush();bound=holy.id;}
        std::array<Vertex,537> projected;
        std::array<float,537> depth;
        std::array<std::pair<float,int>,350> order;
        float c=std::cos(angle),s=std::sin(angle),k=size/.614901f;
        for(size_t i=0;i<model.size();++i){
            auto& v=model[i];
            projected[i]={(x+k*(c*v.x+s*v.z))/width,(y+size*.5f-k*v.y)/height,v.u,v.v,{}};
            depth[i]=c*v.z-s*v.x;
        }
        for(size_t i=0;i<order.size();++i){
            auto [a,b,d]=faces26[i];order[i]={depth[a]+depth[b]+depth[d],int(i)};
        }
        std::sort(order.begin(),order.end());
        for(auto& key:order)for(auto i:faces26[key.second])batch.push_back(projected[i]);
    }
    // Independent X/Y scales. Preserve each clipped OPD pivot. Bright layer
    // uses premultiplied additive colour (zero destination attenuation).
    void particle(int id,int age,float x,float y,float angle=0,float sx=1,float sy=1,float intensity=1,bool glow=true){
        auto f=unions.frame(id,age);if(!f)return;
        x-=viewX;y-=viewY;
        const float r=(std::abs(f->dx)+f->w)*std::abs(sx)+(std::abs(f->dy)+f->h)*std::abs(sy);
        if(x<-r||y<-r||x>width+r||y>height+r)return;
        if(bound!=unions.t.id){flush();bound=unions.t.id;}
        float c=std::cos(angle),s=std::sin(angle);
        auto vertex=[&](int u,int v){
            float dx=sx*(f->dx+u),dy=sy*(f->dy+v);
            return Vertex{(x+c*dx-s*dy)/width,(y+s*dx+c*dy)/height,
                float(f->x+u)/unions.t.w,float(f->y+v)/unions.t.h,
                {intensity,intensity,intensity,glow?0.f:intensity}};
        };
        auto tl=vertex(0,0),tr=vertex(f->w,0),br=vertex(f->w,f->h),bl=vertex(0,f->h);
        batch.insert(batch.end(),{tl,tr,br,tl,br,bl});
    }
    // SP02 is a repeating wave surface, not an alpha-edged sprite. Project
    // it over the three independently expanding disks, feathering the rim.
    void waveDisk(const dual25::Part& b){
        const auto* f=unions.frame(200,0);if(!f||!b.rx)return;
        float x=b.x-viewX,y=b.y-viewY,r=b.rx;
        if(x<-r||x>width+r||y<-r||y>height+r)return;
        if(bound!=unions.t.id){flush();bound=unions.t.id;}
        constexpr int n=32;
        using Ring=std::array<Vertex,n>;
        Ring prev,cur;
        float a=b.age*.047f*(b.variant?1:-1),c=std::cos(a),s=std::sin(a);
        for(int k=0;k<=5;k++){
            float q=k*.2f,light=k==5?0.f:k==4?.34f:.21f;
            for(int j=0;j<n;++j){
                float dx=q*std::cos(j*6.2831853f/n),dy=q*std::sin(j*6.2831853f/n);
                cur[j]={(x+dx*r)/width,(y+dy*r)/height,
                        (f->x+64+63*(dx*c-dy*s))/unions.t.w,(f->y+64+63*(dy*c+dx*s))/unions.t.h,
                        {light,light*.36f,light*.26f,0}};
            }
            if(k)for(int j=0;j<n;j++){
                int u=(j+1)%n;
                batch.insert(batch.end(),{prev[j],cur[j],cur[u]});
                if(k>1)batch.insert(batch.end(),{prev[j],cur[u],prev[u]});
            }
            prev=cur;
        }
    }
    void unionVisual(const world22::Spell& a){
        constexpr float q=1.570796327f;
        for(const auto& b:a.parts){
            if(!b.live())continue;
            int i=b.index,t=b.age;
            float x=b.x,y=b.y,w=b.rx*2,h=b.ry*2;
            if(b.kind<0){
                if(a.phase==4||a.phase==5)particle(a.phase*100+2,t,x,y);
                continue;
            }
            switch(a.phase){
            case 0:
                cross26(x,y,std::max(h,b.kind?36.f:122.f),t*.082f+i*q);
                break;
            case 1:{
                if(i==0){
                    particle(100,t,x,y,0,w/24,h/24);
                    particle(101,t,x,y,t*.09f,1.3f,1.3f,.6f);
                    particle(103,t,x,y,-t*.043f,2,2);
                    particle(102,t,x,y+h*.42f,0,1,1,.82f,false);
                }else particle(100,t,x,y,q,h/24,w/24);
                break;}
            case 2:
                waveDisk(b);
                if(!i)particle(201,t,x,y+h*.37f,0,1,1,.87f,false);
                break;
            case 3:{
                float angle=std::atan2(b.vy,std::abs(b.vx))*(b.vx<0?-1:1);
                for(int j=3;j>0;--j)
                    particle(300,t,x-b.vx*j*.46f,y-b.vy*j*.46f,angle,b.vx<0?-1:1,1,.5f/j);
                particle(300,t,x,y,angle,b.vx<0?-1:1,1,1,false);
                particle(300,t,x,y,angle,b.vx<0?-1:1,1,1.8f);
                break;}
            case 4:case 5:{
                int key=a.phase*100;
                float angle=a.phase==4?i*q:(b.kind?(i-2)*.52f+q:q);
                if(b.vx||b.vy)angle=std::atan2(b.vy,b.vx);
                float length=2*std::hypot(x-b.ox,y-b.oy);
                particle(key,t+i,x,y,angle,length/128,1);
                particle(key+4,t,x,y,angle,1,1,.69f);
                particle(key+2,t,x,y,0,1,1,.6f);
                particle(key+12,t,x+length*.5f*std::cos(angle),y+length*.5f*std::sin(angle));
                break;}
            case 6:
                particle(600,std::min(t,72),x,y,0,w/72,h/120,.85f,false);
                particle(600,std::min(t,72),x,y,0,w/72,h/120,.62f);
                for(int j=0;j<5;++j){
                    float a0=j*1.256637f+t*.027f;
                    particle(603+2*j,t,x+std::cos(a0)*42,y+std::sin(a0)*48,-a0);
                }break;
            case 7:
                particle(b.kind?700:704,t,x,y+b.ry,0,1,1,1,false);
                particle(b.kind?700:704,t,x,y+b.ry,0,1,1,.86f);break;
            case 8:{
                float angle=b.vx||b.vy?std::atan2(b.vy,b.vx)+q:0;
                int id=t<5?800:t<b.ttl-15?801:802;
                int frame=id==800?t:id==801?t-5:t+15-b.ttl;
                particle(id,frame,x-std::sin(angle)*b.ry,y+std::cos(angle)*b.ry,angle,.58f,.65f,.95f);
                break;}
            }
        }
    }
