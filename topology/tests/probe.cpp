#include "../topology.hpp"
#include <array>
#include <iostream>
int main() {
    std::array<std::uint8_t,22> blob = {'*','H','T','*',0,1,0,3,0,0,0,16};
    int t;
    while (std::cin >> t) {
        blob[19] = t;
        topology19::Terrain map(blob);
        for (int x=0; x<16; ++x) {
            for (int y=16; y<32; ++y)
                std::cout << t << ' ' << x << ' ' << y << ' '
                          << map.floorPush(x,y) << ' ' << map.ceilingPush(x,y) << ' '
                          << map.floorPush(x,y,true) << ' '
                          << map.floor(x,16,31).value_or(-1) << ' '
                          << int(map.wall(x,y)) << '\n';
        }
    }
}
