void chapterObjects(const Play& p) {
    for(auto& w:p.walls.list){
        if(w.brokenAt<0) actor(p,wallSheet,w.index,0,w.drawX,w.drawY);
        else if(w.id && !w.taken){
            if((w.id>>16)==13)actor(p,item,w.id&65535,p.ticks,w.dropX(),w.dropY());
            else actor(p,combat,35,p.ticks,w.dropX(),w.dropY()-8);
        }
    }
    if(p.scale && p.scale->x(0)-48<viewX+width && p.scale->x(1)+48>viewX
       && p.scale->pivot()-96<viewY+height
       && std::max(p.scale->y(0),p.scale->y(1))+64>viewY){
        const auto& s=*p.scale;
        float center=(s.x(0)+s.x(1))/2;
        float top=s.pivot();
        for(int side:{0,1}){
            float x=s.x(side), y=s.y(side);
            for(int i=1;i*8<std::abs(x-center);++i)
                actor(p,relics,6+i%2,0,center+(side?1:-1)*i*8,top);
            // OPD action 3 is the hanger, at +73 action 8 is the actual tread.
            for(int i=0;top+8*i<y-72;++i)
                actor(p,relics,4+i%2,0,x,top+i*8);
            actor(p,relics,3,0,x,y-73);
            actor(p,relics,8,0,x,y-73);
        }
        rotated(p,relics,0,0,center,top,1,(s.y(1)-s.y(0))/68.f);
    }
}
void hardActors(const Play& p){
    for(auto& g:p.guards){
        if(!g.hp||g.x<viewX-116||g.x>viewX+width+116||g.y<viewY-120||g.y>viewY+height+120)continue;
        for(auto& v:g.parts)rotated(p,guardSheet,v.frame,0,v.x,v.y,v.dir,v.angle);
    }
}
