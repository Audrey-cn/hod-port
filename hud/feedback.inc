    void feedback(const Play& p,bool spectating=false){
        auto label=[&](int id,int x,int y,float size=1){
            blit(words,x-256*size,y-36*size,512*size,72*size,0,id*72,512,72);
        };
        if(p.journal){journal(p);return;}
        if(p.cleared){
            box(0,0,1920,1080,{.035,.018,.05,.56});
            Color line{.77,.57,.27,.97};
            box(565,220,790,697,line);
            box(568,223,784,691,{.065,.052,.085,1});
            box(600,350,720,2,line);
            box(600,573,720,2,line);
            label(85+p.stageIndex,960,294);
            auto digits=[&](int x,int y,int n,int count){
                for(int i=count-1;i>=0;--i,n/=10)
                    blit(ui,x+i*30,y-27,40,54,48*(n%10),384,48,64);
            };
            auto duration=[&](int y,int steps){
                digits(988,y,steps/3600,2);
                blit(ui,1049,y-27,32,54,480,384,48,64);
                digits(1074,y,steps/60%60,2);
                box(1144,y+10,5,5,line);
                digits(1154,y,steps%60*100/60,2);
            };
            label(1,780,422);duration(422,p.ticks);
            if(p.best<0)label(39,960,505);else{label(2,780,505);duration(505,p.best?p.best:p.ticks);}
            label(3,735,635);digits(798,635,p.score,3);
            label(4,1050,635);digits(1120,635,p.props.opened,2);
            box(600,678,720,2,line);
            int reward=p.completion.awards[0];
            if(reward>0){
                label(108,791,733);blit(gearText,894,692,370,82,0,0,400,90);
            }else label(109,960,733);
            int x=p.stageIndex<10&&p.seats==1?796:960;
            box(x-135,790,270,84,{.25,.16,.14,1});label(p.seats==1?5:110,x,832);
            if(p.stageIndex<10&&p.seats==1){
                box(989,790,270,84,{.41,.27,.12,1});label(107,1124,832);
            }
            return;
        }
        if(spectating){label(111,960,215);return;}
        if(p.ended()){label(!p.hp?13:14,960,476,1.4f);return;}
        if(p.paused){
            label(37,960,220);
            for(int i=0;i<2;++i){
                bool on=p.nextHard==bool(i);
                box(662+300*i,270,296,86,on?Color{.48,.31,.12,.96}:Color{.08,.06,.09,.95});
                if(on)box(662+300*i,352,296,4,{1,.8,.46,1});
                label(32+i,810+300*i,313);
            }
            return;
        }
        if(p.hard)label(33,1745,143,.84f);
        if(p.fighting()&&p.bossHp()){
            box(645,951,630,97,{.035,.02,.04,.78});label(96+p.stageIndex,960,981);
            box(661,1007,598,23,{.84,.62,.29,.95});
            box(663,1009,594,19,{.16,.08,.10,1});
            box(663,1009,594.f*p.bossHp()/p.bossTotal(),19,{.72,.12,.16,1});
            box(663,1009,594.f*p.bossHp()/p.bossTotal(),4,{1,.48,.33,1});
        }
        int hint=-1;
        if(p.props.nearby>=0){
            const auto& a=p.props.list[p.props.nearby];
            hint=a.kind==stage20::Kind::Mirror?8:a.kind==stage20::Kind::Lever?7:a.type==4?10:6;
        }else if(p.nearBook())hint=36;
        else if(p.defeated())hint=12;
        else if(p.props.hook>=0||p.props.findHook(p.foot)>=0)hint=9;
        if(hint>=0){
            int span=hint==9?460:330;
            box(960-span/2,149,span,64,{.03,.015,.03,.83});
            box(960-span/2,212,span,2,{.93,.68,.3,.9});
            label(hint,960,181);
        }
    }
