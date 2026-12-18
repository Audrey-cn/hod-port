#pragma once
#include "../base/stage.hpp"
#include "../topology/topology.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace ambient19 {
struct Hitbox { int x=0,y=0,w=0,h=0; };
struct Actor {
    std::string name;
    float x=0,y=0;
    int dir=1,action=0,age=0;
    bool visible=false;
    int hp=0,maxHp=0;
    Hitbox hitbox; // local top-left, already oriented to dir (+1 right)
    float spawnX=0,spawnY=0;
    std::uint32_t generation=1;
    std::uint32_t stageIndex=0,member=0,param=0;
    int power=0;
    Hitbox weapon; // local OPD secondary box, active only during a strike
};
struct Shot {
    std::string name;
    float x=0,y=0;
    int dir=1,action=0,age=0;
    bool visible=false;
    Hitbox hitbox;
    float vx=0,vy=0,gravity=0;
    int power=0,remaining=0;
    std::uint32_t owner=0;
    std::uint8_t room=0;
};
struct Contact { bool hit=false; float from=0; int power=0; };
class Enemies {
public:
    explicit Enemies(const stage18::Stage& setup,const topology19::Terrain& map);
    void tick(const topology19::Terrain& map,float x,float y);
    // Test only melee weapons and projectiles. The caller handles body contact.
    Contact contact(float left,float top,float width,float height);
    std::vector<Actor> active;
    std::vector<Shot> shots;
    bool fired=false;
private:
    struct State {
        std::uint16_t kind=0;
        bool supported=false;
        int cooldown=0,dive=0;
        bool spent=false,alternate=false;
    };
    std::vector<State> state_;
};
}
