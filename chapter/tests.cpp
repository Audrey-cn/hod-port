#include "../route/route.hpp"
#include <cassert>
#include <climits>
using namespace native19;
using namespace ch1;
void verifyGuard() {
    using namespace p21::guard;
    constexpr float tolerance = .001f;
    constexpr float mirrorX = 600.f;

    const auto close = [](float a, float b) {
        assert(std::isfinite(a) && std::isfinite(b));
        assert(std::abs(a - b) <= tolerance);
    };

    for (int clip = 0; clip < 7; ++clip) {
        const int length = clips[clip].length;
        assert(length > 0);

        for (int age = 0; age < length; ++age) {
            Soldier left(300.f, 100.f);
            Soldier right(300.f, 100.f);
            Soldier wrapped(300.f, 100.f);
            left.clip = right.clip = wrapped.clip = clip;
            left.age = right.age = age;
            wrapped.age = age + length;
            left.dir = wrapped.dir = 1;
            right.dir = -1;

            left.pose();
            right.pose();
            wrapped.pose();

            for (std::size_t i = 0; i < left.parts.size(); ++i) {
                const auto& a = left.parts[i];
                const auto& b = right.parts[i];
                const auto& c = wrapped.parts[i];

                assert(a.frame >= 0 && a.frame < 22);
                assert(b.frame >= 0 && b.frame < 22);
                assert(c.frame == a.frame);
                assert(a.dir == 1 && b.dir == -1 && c.dir == 1);
                close(a.x + b.x, mirrorX);
                close(a.y, b.y);
                close(a.angle, -b.angle);
                close(a.x, c.x);
                close(a.y, c.y);
                close(a.angle, c.angle);
            }

            for (std::size_t i = 0; i < left.boxes.size(); ++i) {
                const auto& a = left.boxes[i];
                const auto& b = right.boxes[i];
                const auto& c = wrapped.boxes[i];

                assert(std::isfinite(a.w) && a.w > 0.f);
                assert(std::isfinite(a.h) && a.h > 0.f);
                close(a.x + b.x + a.w, mirrorX);
                close(a.y, b.y);
                close(a.w, b.w);
                close(a.h, b.h);
                close(a.x, c.x);
                close(a.y, c.y);
                close(a.w, c.w);
                close(a.h, c.h);
            }
        }
    }
}
int main(){
    verifyGuard();
    p21::Page a;
    a.row=INT_MIN;a.clamp(INT_MAX);assert(a.row==0);
    a.row=INT_MAX;a.clamp(INT_MAX);assert(a.row==999&&a.start(1001)==996);
    a.key(256,INT_MAX);assert(!a.row);
    a.key(512,10);assert(a.row==9&&a.start(10)==8);
    a.key(1u<<19,10);assert(a.row==4);
    a.key(1u<<18,10);assert(a.row==7);
    a.key((1u<<12)|(1u<<14)|1,10);assert(a.row==7&&a.tab==0);
    a.key(1u<<20,10);assert(a.row==8);
    a.key(1u<<17,10);assert(a.row==8);
    assert(a.key(1|8,10)==p21::Page::Intent::Close);
    assert(a.key(1,10)==p21::Page::Intent::Use);
    a.key(128,10);assert(a.tab==1&&a.key(1,10)==p21::Page::Intent::None);
    p21::Pouch b;
    assert(!b.decode("P21/851976=0")&&b.decode("P21/851976=1"));
    for(auto s:{"","P21/851976=01","P21/851976=100","P21/9999999=3","P21/851976=2,851976=1","P21/851976=7,"})
        assert(!b.decode(s)&&b.encode()=="P21/851976=1");
    int h=0,m=100;
    assert(!b.consume(h,m,303,100));h=303;assert(!b.consume(h,m,303,100));
    h=280;assert(b.consume(h,m,303,100)&&h==303&&b.total()==0);
    auto hit=asset("stage00_00_hit.hit2");
    for(bool hard:{false,true}){
        Play p(asset(hard?"stage00_00_set_hard.dat":"stage00_00_set.dat"),hit,hard);
        assert(p.hard==hard&&p.nextHard==hard&&p.guards.size()==(hard?4:0));
        assert(p.walls.list.size()==4&&p.books.size()==4&&p.scale);
        for(auto& d:p.bag.items())assert(b.collect(d.id));
        auto z=p;
        for(int i=0;i<48;i++)advance(z,64,i?64:0);
        assert(z.nearBook());
        advance(z,Interact,0);assert(z.journal&&z.frozen());
        int t=z.ticks;
        assert(!z.retry(unpack(Reset,Reset)));
        z.wake(unpack(128,128));assert(z.page.tab==1);
        z.wake(unpack(128,128));assert(z.page.tab==2);
        z.wake(unpack(1<<12,1<<12));assert(z.page.tab==0);
        for(int i=0;i<120;i++)z.tick({});
        assert(z.ticks==t&&z.journal);
        z.pouch=b;z.hp=180;z.page.row=0;
        z.wake(unpack(1,1));assert(z.hp==220&&z.pouch.total()==4);
        z.wake(unpack(1,0));assert(z.hp==220&&z.pouch.total()==4);
        z.wake(unpack(Interact,Interact));assert(!z.frozen()&&z.ticks==t);
        z.tick({});assert(z.ticks==t+1);
        z.tick(unpack(8,8));assert(z.paused);
        z.wake(unpack(hard?64:128,hard?64:128));assert(z.nextHard!=z.hard);
        z.wake(unpack(8,8));assert(!z.paused&&z.nextHard==z.hard);
        b.decode("P21/");
        // Place a fixture outside each alcove. Only the normal Play input
        // drives the sword, opens collision, collects and advances the item.
        for(auto& w:p.walls.list){
            auto q=p;q.dir=w.index?-1:1;
            q.foot={float(w.index?w.x+w.width()+12:w.x-12),float(w.dropY())};
            q.foot.grounded=true;
            unsigned walk=q.dir==1?128:64;
            for(int i=0;i<55;++i)advance(q,i?walk:2,i?walk:0);
            auto& live=q.walls.list[&w-p.walls.list.data()];
            assert(live.brokenAt==9&&live.taken&&q.pouch.count(w.id)==1);
        }
        for(auto& w:p.walls.list){
            int x=w.dropX(),y=w.dropY();
            assert(p.map.solid(x,y-12)&&p.map.solid(x,y));
            assert(p.walls.strike(w.x+w.width(),w.y,1,3,7)==-1);
            assert(p.walls.strike(x,y-5,1,3,7)>=0);
            p.block(w,false);assert(!p.map.solid(x,y-12)&&p.map.solid(x,y));
            assert(p.walls.strike(x,y-5,1,3,8)<0);
            assert(p.walls.pickup(x,y,12)<0&&p.walls.pickup(x,y,13)>=0&&p.walls.pickup(x,y,14)<0);
            assert(p.pouch.collect(w.id));
        }
        assert(p.pouch.total()==4);
        for(int side:{0,1}){
            auto q=p;
            q.foot={q.scale->x(side)+(side?-12:12),2148,0,5};
            for(int i=0;i<80;++i)advance(q,0,0);
            assert(q.scale->riding()==side&&q.foot.grounded&&q.foot.y==2264);
            advance(q,257,0);
            assert(!q.foot.grounded&&q.scale->riding()==-1&&q.foot.y>2264);
            auto scale=*p.scale;
            topology19::Body body{scale.x(side),2156,0,6};
            scale.step(body,body.x,2150,false);assert(body.grounded&&scale.riding()==side);
            for(int i=0;i<105;i++){
                body.grounded=false;scale.step(body,body.x,body.y,false);
                assert(scale.y(0)+scale.y(1)==4304);
            }
            assert(body.y==2264);
            scale.step(body,body.x,body.y,true);assert(scale.riding()<0);
        }
        for(auto g:p.guards){
            auto x=g.x;
            p21::guard::Rect body{x-26,g.y-36,12,36}, blade{x-100,g.y-160,200,200};
            assert(g.hp==38&&g.tick(p.map,body,blade,1).hit&&g.hp==28);
            assert(g.clip==2&&g.age==1&&g.dir==1);
            assert(!g.tick(p.map,body,blade,1).hit&&g.hp==28);
            assert(g.tick(p.map,body,blade,2).hit&&g.tick(p.map,body,blade,3).hit);
            assert(g.tick(p.map,body,blade,4).killed&&g.hp==0&&!g.tick(p.map,body,blade,5).killed);
        }
        std::cout<<"layout="<<hard<<" guards="<<p.guards.size()<<" book, pouch, switch, scale, walls OK\n";
    }
}
