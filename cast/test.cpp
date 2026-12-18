#include "cast.hpp"
#include <cassert>
#include <climits>
#include <fstream>
#include <iostream>
#include <map>
#include <string>

int main(int argc,char **argv){
    using namespace cast22;
    assert(argc==2);
    assert(sheet(0)&&!sheet(-1)&&!sheet(count));
    assert(duration(0,118)==29 && age(0,30,64)==64);
    int steps=0,active=0,second=0,frames=0;
    for(int hero=1;hero<count;++hero){
        std::ifstream input(std::string(argv[1])+"/"+sheet(hero)+".txt");
        std::map<int,int> lengths;
        int a,n,x,y,w,h,dx,dy;
        while(input>>a>>n>>x>>y>>w>>h>>dx>>dy){
            assert(n>0&&x>=1&&y>=1&&w>=1&&h>=1);
            lengths[a]+=n;++frames;
        }
        assert(input.eof()&&lengths.size()==12);
        for(int id:{0,1,5,8,9,10,19,20,30}){
            assert(lengths.at(id)>0&&age(hero,id,120)==120&&!duration(hero,id));
        }
        for(int id:{114,116,118}){
            const auto d=duration(hero,id);
            assert(d==lengths.at(id)&&d>=1&&d<=60);
            assert(!blade(hero,id,-1).w&&!blade(hero,id,d).w&&!blade(hero,id,INT_MAX).w);
            assert(age(hero,id,-1)==0&&age(hero,id,INT_MAX)==d-1);
            bool hits=false;
            for(int t=0;t<d;++t){
                ++steps;
                auto a=blade(hero,id,t),b=blade2(hero,id,t);
                if(a.w){
                    assert(a.h>0&&a.w<=160&&a.h<=128);
                    ++active;
                    hits|=a.x+a.w>12;
                }
                if(b.w){assert(a.w&&b.h);++second;}
            }
            assert(hits);
        }
    }
    assert(!blade(INT_MIN,116,1).w&&!blade(count,116,1).w&&!blade(1,115,1).w);
    std::cout<<"heroes="<<count<<" new_actions="<<(count-1)*12<<" atlas_keys="<<frames
             <<" attack_steps="<<steps<<" primary_steps="<<active<<" secondary_steps="<<second<<" PASS\n";
}
