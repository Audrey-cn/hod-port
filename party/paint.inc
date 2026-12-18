    void partyWords(int id,float x,float y,float s=1){
        blit(partyText,x-210*s,y-32*s,420*s,64*s,0,64*id,420,64);
    }
    void partyActors(const Play& p,const lan24::LocalView& team,Motion::XY hero){
        for(int i=0;i<team.size();++i){
            auto& l=team.state(i);
            if(l.transition)actor(p,partySheet,9,0,l.graveX,l.graveY,1,{.7f,.78f,.85f,.85f});
        }
        // Keep local silhouette on top even when all six occupy one spawn.
        for(int n=0;n<team.size();++n){
            int i=(team.slot()+1+n)%team.size();
            bool self=i==team.slot();auto& r=team.member(i);
            float x=self?hero.x:r.foot.x,y=self?hero.y:r.foot.y;
            for(const auto& a:r.spells.active)if(a.ttl){
                if(a.family==9){unionVisual(a);continue;}
                if(a.family==10){
                    // Detached p_skl_pl limb, centered at its authored origin.
                    rotated(p,partySheet,10,0,a.x,a.y,a.dir,a.age*.37f*a.dir);
                }else for(int k=0;k<a.pieces();++k)
                    actor(p,skillSheet,a.action(),a.age,a.pieceX(k),a.pieceY(k),a.dir);
            }
            Color tint=self?Color{}:Color{.8f,.97f,1.f,.93f};
            if(!r.hp){if(team.state(i).transition)continue;actor(p,partySheet,r.anim,r.age,x,y-20,r.dir,tint);continue;}
            const auto& sheet=r.gear.hero?(r.gear.hero==p.gear.hero?castSheet:partners.at(r.gear.hero)):
                              (r.anim==116||r.anim==118)?combat:soma;
            if(r.immune&4)tint.a=.48f;
            actor(p,sheet,r.anim,cast22::age(r.gear.hero,r.anim,r.age),x,y,r.dir,tint);
        }
    }
    void partyHud(const Play& p,const lan24::LocalView& team,int down){
        auto num=[&](int i,float x,float y){
            blit(hud,x-8,y-12,16,24,336+16*i,200,16,24);
        };
        int local=team.slot(),k=team.candidate(),row=0;
        bool canSave=false;
        auto& link=team.state(local);
        for(int i=0;i<team.size();++i)if(i!=local){
            auto& r=team.member(i);auto& state=team.state(i);
            float y=156+(row++)*54;
            bool selected=(i==k&&(down&512))||state.request==local||link.partner==i||link.request==i;
            Color color=!r.hp?Color{1,.36,.23,1}:selected?Color{1,.74,.32,1}:Color{.36,.93,.81,1};
            box(65,y,244,50,{.021,.032,.059,.78});
            box(65,y,3,50,color);num(i+1,84,y+25);
            blit(faces,100,y+2,46,46,144*(r.gear.hero%4),144*(r.gear.hero/4),144,144);
            box(150,y+14,147,9,{.12,.14,.15,1});box(150,y+30,147,6,{.12,.14,.15,1});
            box(150,y+14,147.f*(r.hp?std::clamp(r.hp,0,303)/303.f:r.skeletonHp/100.f),9,color);
            box(150,y+30,147.f*std::clamp(r.mp,0,100)/100,6,{.29,.59,1,1});
            if(r.water)box(299,y+11,5,28,{.35,.78,1,1});
            float dx=std::abs(r.foot.x-p.foot.x),dy=std::abs(r.foot.y-p.foot.y);
            if(!r.hp&&!state.transition&&dx<=24&&dy<=8)canSave=true;
            if(dx<12&&dy<12&&!selected)continue;
            float mx=std::clamp((r.foot.x-viewX)*1920/p.viewW,24.f,1896.f);
            float my=std::clamp((r.foot.y-49-viewY)*1080/p.viewH,42.f,1054.f);
            box(mx-13,my-29,26,27,{.04,.04,.08,.75});num(i+1,mx,my-16);
            for(int j=0;j<5;++j)box(mx-10+j*2,my+j*3,20-j*4,3,color);
        }
        if(p.water&&p.hp){box(65,158+54*row,156,40,{.025,.04,.065,.76});partyWords(1,143,178+54*row,.78f);}
        int prompt=-1,id=link.action;
        if(!p.hp||p.cleared)return;
        if(canSave&&p.water)prompt=5;
        else if(link.wait)prompt=4;
        else if(k>=0&&team.state(k).request==local){prompt=3;id=team.state(k).action;}
        else if((down&512)&&k>=0){
            id=dual25::select(p.gear.hero,team.member(k).gear.hero);
            prompt=p.mp>=dual25::cost(id)?2:6;
        }
        if(prompt>=0||link.active){
            box(774,238,372,54,{.03,.04,.08,.87f});
            if(prompt>=0)partyWords(prompt,960,264);
            if(id>=0){
                if(prompt>=0)box(774,292,372,49,{.03,.04,.08,.82f});
                partyWords(7+id,960,prompt>=0?314:264);
            }
        }
    }
