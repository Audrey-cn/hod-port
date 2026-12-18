#include "../topology.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <string>
#include <vector>
namespace fs = std::filesystem;
using namespace topology19;
using Buffer = std::vector<std::uint8_t>;

static Buffer read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    assert(in);
    return Buffer(std::istreambuf_iterator<char>(in), {});
}
static void checkStage(const fs::path& dir) {
    unsigned levels=0, sets=0, slots=0, cells=0;
    std::set<std::uint8_t> types;
    for (const auto& file: fs::directory_iterator(dir)) {
        const auto name = file.path().filename().string();
        if (name.ends_with(".hit2")) {
            auto bytes=read(file);
            const Terrain map(bytes);
            assert(map.valid());
            assert(!Terrain(Bytes(bytes).first(bytes.size()-1)).valid());
            const auto offset = bytes.size()-std::size_t(map.width()/16)*(map.height()/16)*2;
            for (int y=0; y<map.height(); y+=16) {
                for(int x=0; x<map.width(); x+=16) {
                    auto index=offset + std::size_t(y/16)*(map.width()/16)*2 + (x/16)*2;
                    auto id=map.room(x,y), t=map.tile(x,y);
                    assert(id==bytes[index] && t==bytes[index+1]);
                    assert(map.room(x+15,y+15)==id && map.tile(x+15,y+15)==t);
                    if(id) {
                        auto b=map.bounds(id);
                        assert(b && x>=b->left && x<b->right && y>=b->top && y<b->bottom);
                    }
                    types.insert(t); ++cells;
                }
            }
            ++levels;
        } else if (name.find("_set")!=std::string::npos && name.ends_with(".dat")) {
            const auto blob=read(file);
            auto starts=spawns(blob);
            assert(!starts.empty());
            assert(spawns(Bytes(blob).first(35)).empty());
            slots+=starts.size(); ++sets;
        }
    }
    assert(levels==6 && sets==14 && types.size()==36);
    std::cout<<"PASS "<<levels<<" maps "<<cells<<" cells "<<types.size()<<" shapes "
             <<sets<<" sets "<<slots<<" spawn slots\n";
}
static void checkChapter(const fs::path& dir) {
    auto data=read(dir/"stage00_00_hit.hit2");
    const Terrain t(data);
    assert(t.valid() && t.width()==4320 && t.height()==2432);
    assert(t.tile(-1,0)==3 && t.tile(4320,0)==3 && t.room(0,-1)==0);
    assert(!t.floor(-1,0,2000) && !t.floor(300,500,499));
    auto bounds=t.bounds(47);
    assert(bounds && bounds->left==240 && bounds->right==1008 && bounds->top==2176 && bounds->bottom==2368);
    assert(t.neighbors(47).size()==1 && t.neighbors(47)[0]==41);
    auto births=spawns(read(dir/"stage00_00_set.dat"));
    assert(births.size()==4);
    for (int i=0;i<4;++i) {
        auto p=births[i];
        assert(p.x==400-i*16 && p.y==2336 && p.right);
        assert(t.floor(p.x,p.y,p.y+32)==2352 && t.room(p.x,p.y)==47);
    }
    for (int x=272; x<1024; ++x) {
        int expected=x<928 ? 2352 : (x<960 ? 3279-x : 2320);
        assert(t.floor(x,2304,2360)==expected);
        assert(!t.solid(x,expected-1) && t.solid(x,expected));
    }
    Body player{400,2336,0,16};
    t.move(player,0,32);
    assert(player.grounded && player.y==2352 && player.vy==0);
    t.move(player,-200,0);
    assert(player.wall && player.x==278 && player.grounded);
    t.move(player,735,1);
    assert(!player.wall && player.x==1013 && player.grounded && player.y==2320);
    assert(t.room(int(player.x),int(player.y)-1)==41);
    t.move(player,0,-256);
    assert(player.ceiling && player.y==2288 && !player.grounded);
    t.move(player,0,256);
    assert(player.grounded && player.y==2320);
    t.move(player,-613,0);
    assert(player.grounded && player.y==2352 && player.x==400 && !player.wall);
    for (int n=0;n<222;++n) t.move(player,2.8125f,0.375f);
    assert(player.x>1024 && !player.wall && !player.grounded);
    t.move(player,32,80);
    assert(player.grounded && player.y==2352);
    assert(t.platform(300,1552) && !t.wall(300,1552));
    assert(t.floor(300,1540,1560)==1552 && !t.floor(300,1540,1560,false));
    player={300,1580};
    t.move(player,0,-40);
    assert(player.y==1540 && !player.ceiling);
    t.move(player,0,40);
    assert(player.grounded && player.y==1552);
    t.move(player,0,5,6,32,true);
    assert(!player.grounded && player.y==1557);
    auto bad=data;
    bad[0]=0; assert(!Terrain(bad).valid());
    bad=data; bad[8]=255; assert(!Terrain(bad).valid());
    bad=data; bad[17]=255; assert(!Terrain(bad).valid());
    bad=data; bad[bad.size()-2]=255; assert(!Terrain(bad).valid());
    std::cout<<"PASS room transition, ramps, wall, head, landing, jump and drop, invalid records\n";
}

int main() {
    assert(std::getenv("STAGE")!=nullptr);
    fs::path stage=std::getenv("STAGE");
    checkStage(stage);
    checkChapter(stage);
}
