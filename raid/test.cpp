#include "catalog.hpp"
#include <cassert>
#include <climits>
#include <fstream>
#include <iostream>
#include <map>
#include <string>

int main(int argc,char **argv){
    using namespace raid23;
    assert(argc==2);
    assert(!get(-1) && !get(0) && !get(11) && !get(INT_MAX));
    assert(!duration(INT_MIN,INT_MAX) && !duration(2,INT_MIN));
    assert(phaseHp(9,0)==phaseHp(9,1) && phaseHp(9,2)==0);
    assert(phaseHp(5,0)+phaseHp(5,1)+phaseHp(5,2)==get(5)->hp);
    assert(get(5)->hp==3500 && get(4)->hp==1999);
    int motions=0,ticks=0,events=0,frames=0;
    for(int i=1;i<=10;++i){
        const Boss& b=*get(i);
        assert(b.x>0 && b.y>0 && b.power>0 && b.hp>0);
        assert((b.dir==1 || b.dir==-1) && b.forms>0 && b.forms<=3);
        std::ifstream in(std::string(argv[1])+"/"+b.sheet+".txt");
        assert(in.good());
        std::map<int,int> lengths;
        int action,d,x,y,w,h,dx,dy;
        while(in>>action>>d>>x>>y>>w>>h>>dx>>dy){
            assert(d>0 && w>0 && h>0 && x>0 && y>0);
            if(i==7 && action>=1000){
                assert(action<=1125 && d==1);
                continue;
            }
            lengths[action]+=d;
            ++frames;
        }
        if(i==10)for(int pose=100;pose<=113;++pose){
            assert(lengths.at(pose)==duration(i,pose));
            for(int tick=0;tick<duration(i,pose);++tick){
                if(pose!=111)assert((hurt(i,pose,tick).w==0)==(pose==104));
                ++ticks;
            }
            ++motions;
            lengths.erase(pose);
        }
        int actions=3*b.forms+(i==9?4:0);
        assert(in.eof() && int(lengths.size())==actions);
        for(int a=0;a<actions;++a){
            int len=duration(i,a);
            assert(len==lengths.at(a) && len>0 && len<400);
            assert(!hit(i,a,-1).w && !hit(i,a,len).w && !hit(i,a,INT_MAX).w);
            int first=-1;
            for(int j=0;j<len;++j){
                auto u=hurt(i,a,j);
                auto v=hit(i,a,j);
                auto extra=hurt2(i,a,j);
                if(i==2 || i==8)assert(extra.w>0 && extra.h>0 && extra.y+extra.h>=-48);
                assert(u.w>0 && u.h>0 && u.w<=512 && u.h<=512);
                assert(v.w>=0 && v.h>=0 && (v.w>0)==(v.h>0));
                if(v.w && first<0)first=j;
            }
            assert(first==event(i,a) && (first<0)==(i==9?a<=3:a%3==0));
            ++motions;
            ticks+=len;
            events+=first>=0;
        }
        assert(!duration(i,-1) && !duration(i,actions));
        assert(event(i,-1)==-1 && event(i,INT_MAX)==-1);
        assert(!hit(i,INT_MAX,0).h && !hurt(i,-1,0).w);
    }
    std::cout<<"bosses=10 motions="<<motions<<" frames="<<frames<<" ticks="<<ticks<<" events="<<events<<'\n';
}
