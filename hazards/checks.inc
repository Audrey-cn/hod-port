 // Targeted unit tests below use fixture coordinates. Only route/clear.cpp
 // drives all progression through the real spawn with ordinary inputs.
 {
    using K=stage20::Kind;
    auto p=g;
    auto count=[&](K k){return std::count_if(p.props.list.begin(),p.props.list.end(),[&](auto& o){return o.kind==k;});};
    assert(count(K::Chest)==17&&count(K::Floor)==5&&count(K::Plate)==2&&count(K::Gate)==3);
    assert(count(K::Lever)==4&&count(K::Pendulum)==5&&count(K::Gear)==35);
    assert(p.tower.size()==5);
    for(auto& r:p.tower)assert(p.boss.floorIntact(p.others.active[r.actor].y));
    for(auto& o:p.props.list)if(o.kind==K::Chest){
        p.foot={o.x,o.y};
        int n=p.props.opened;
        p.updateProps({0,0,Interact,0});
        assert(p.props.opened==n);
        p.updateProps({0,0,Interact,Interact});
        if(o.type==4){assert(p.props.opened==n&&!p.cleared);continue;}
        assert(o.start>=0&&p.props.opened==n+1);
        auto mask=p.bag.mask();
        p.updateProps({0,0,Interact,Interact});assert(mask==p.bag.mask()&&p.props.opened==n+1);
    }
    assert(p.props.opened==16);
    for(auto& o:p.props.list)if(o.kind==K::Mirror){
        p.foot={o.x,o.y-4};
        p.updateProps({0,-1,512,512});
        assert(p.foot.x==o.targetX&&p.foot.y==2112);
    }
    for(auto& o:p.props.list)if(o.kind==K::Plate){
        p.foot={o.x,o.y+1};p.foot.grounded=true;
        p.props.gates(p.foot,p.foot.x,10);assert(o.start==10);
    }
    int open=0;
    for(auto& o:p.props.list)if(o.kind==K::Gate&&o.start>=0)++open;
    assert(open==2);
    puts("PASS chest edges, locked final, tower supports, mirror, gates");
 }
