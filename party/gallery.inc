    // QA-only contact sheet. Advance isolated effects by real game ticks,
    // never write to Play, Coop, user slots or the visual timing of a match.
    std::array<world22::Spells,9> showcase;
    bool prepared=false;
    void gallery(const Play& p,int w,int h){
        int sw=std::min(w,h*16/9),sh=sw*9/16;
        glClear(GL_COLOR_BUFFER_BIT);
        viewport((w-sw)/2,(h-sh)/2,sw,sh,1920,1080);
        viewX=viewY=0;
        for(int i=0;i<9;i++){
            const float x=i%3*640+320,y=i/3*360+162;
            if(!prepared){
                constexpr int at[]={37,54,53,26,85,94,43,110,38};
                int mp=100;
                auto& s=showcase[i];
                if(!dual25::cast(s,i,x-12,y,1))throw std::runtime_error("QA cast");
                for(int t=0;t<dual25::releaseTick+at[i];++t)s.step(p.map,x,y,1,mp);
                if(s.active.size()!=1||s.active[0].parts.empty())throw std::runtime_error("QA emission");
                LOG("sp26 id=%d age=%d components=%zu",i,s.active[0].age,s.active[0].parts.size());
            }
            box(x-318,y-160,636,356,{.032f,.044f,.075f,1});
            // Independent cameras to keep the full span visible inside each
            // cell. Drawing invokes exactly the same production effect pass.
            constexpr int cy[]={30,61,0,0,-20,-11,34,0,-8};
            constexpr int span[]={534,534,520,640,964,816,460,586,480};
            int u=span[i],v=u*9/16;
            viewport((w-sw)/2+i%3*sw/3,(h-sh)/2+(2-i/3)*sh/3,sw/3,sh/3,u,v);
            viewX=x-u*.5f;viewY=y-v*.43f-cy[i];
            unionVisual(showcase[i].active[0]);
            viewport((w-sw)/2,(h-sh)/2,sw,sh,1920,1080);
            viewX=viewY=0;
            partyWords(7+i,x,y+151,1.03f);
        }
        flush();
        if(!prepared)LOG("sp26 rendered gl=%x",glGetError());
        prepared=true;
    }
