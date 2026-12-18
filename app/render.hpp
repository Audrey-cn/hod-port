#pragma once
#include "motion.hpp"
#include "../lan/view.hpp"
#include <GLES3/gl3.h>
#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <jni.h>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <sstream>
#include <memory>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"HoD19",__VA_ARGS__)
namespace native19 {
using Bytes=std::vector<uint8_t>;
inline Bytes read(AAssetManager* mgr, const std::string& filename) {
    std::unique_ptr<AAsset,decltype(&AAsset_close)> file(AAssetManager_open(mgr,filename.c_str(),AASSET_MODE_BUFFER),AAsset_close);
    if(!file)throw std::runtime_error("missing asset "+filename);
    Bytes bytes(AAsset_getLength(file.get()));
    if(AAsset_read(file.get(),bytes.data(),bytes.size())!=int(bytes.size()))throw std::runtime_error("short read");
    return bytes;
}
struct Color {float r=1,g=1,b=1,a=1;};
struct Vertex {float x,y,u,v;Color c;};
struct Tex {GLuint id;int w,h;};
struct Frame {int end,x,y,w,h,dx,dy;};
struct Sheet {
    Tex t{};
    std::unordered_map<int,std::vector<Frame>> seq;
    void parse(const Bytes& data){
        std::istringstream src(std::string(data.begin(),data.end()));
        int id,len;Frame f{};
        while(src>>id>>len>>f.x>>f.y>>f.w>>f.h>>f.dx>>f.dy) {
            if(len<1||len>100000 || f.x<0||f.y<0|| f.w<0|| f.h<0||f.x+f.w>t.w||f.y+f.h>t.h)
                throw std::runtime_error("atlas range");
            auto& steps=seq[id];
            f.end=(steps.empty()?0:steps.back().end)+len;
            steps.push_back(f);
        }
        if(seq.empty()||!src.eof())throw std::runtime_error("invalid sequence");
    }
    const Frame* frame(int id,int tick) const {
        auto it=seq.find(id);
        if(it==seq.end()||tick<0)return nullptr;
        auto& s=it->second;tick%=s.back().end;
        return &*std::upper_bound(s.begin(),s.end(),tick,[](int i,auto& a){return i<a.end;});
    }
};
struct Canvas {
    GLuint program{},buffer{},vao{},bound{};
    int width=0,height=0;
    std::vector<Vertex> batch;
    GLuint compile(GLenum type,const char* code){
        GLuint id=glCreateShader(type);
        glShaderSource(id,1,&code,nullptr);glCompileShader(id);
        GLint ok;glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
        if(!ok){char msg[1024];glGetShaderInfoLog(id,sizeof msg,nullptr,msg);throw std::runtime_error(msg);}
        return id;
    }
    Canvas(){
        auto vs=compile(GL_VERTEX_SHADER,R"(#version 300 es
layout(location=0) in vec2 pos;
layout(location=1) in vec2 uv;
layout(location=2) in vec4 tint;
out highp vec2 st;
out lowp vec4 bias;
void main(){gl_Position=vec4(pos*vec2(2.,-2.)+vec2(-1.,1.),0.,1.);st=uv;bias=tint;})");
        auto fs=compile(GL_FRAGMENT_SHADER,R"(#version 300 es
precision mediump float;
uniform sampler2D atlas;
in highp vec2 st;
in lowp vec4 bias;
out vec4 pixel;
void main(){pixel=texture(atlas,st)*bias;})");
        program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);
        GLint good;glGetProgramiv(program,GL_LINK_STATUS,&good);
        if(!good)throw std::runtime_error("link failed");
        glDeleteShader(vs);glDeleteShader(fs);
        glUseProgram(program);glActiveTexture(GL_TEXTURE0);
        glGenVertexArrays(1,&vao);glBindVertexArray(vao);
        glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);
        for(int i=0;i<3;i++){
            glVertexAttribPointer(i,i==2?4:2,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(uintptr_t(i*8)));
            glEnableVertexAttribArray(i);
        }
        glDisable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        glClearColor(0,0,0,1);batch.reserve(1024);
    }
    void flush(){
        if(batch.empty())return;
        glBindTexture(GL_TEXTURE_2D,bound);
        glBufferData(GL_ARRAY_BUFFER,batch.size()*sizeof(Vertex),batch.data(),GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES,0,batch.size());
        batch.clear();
    }
    void viewport(int x,int y,int w,int h,int unitsW,int unitsH) {
        flush(); glViewport(x,y,w,h);width=unitsW;height=unitsH;
    }
    void blit(Tex t,float x,float y,float w,float h,float u,float v,float s,float l,Color c={}){
        if(x>=width||y>=height||x+w<=0||y+h<=0||!w||!h)return;
        if(bound!=t.id){flush();bound=t.id;}
        float r=(x+w)/width,b=(y+h)/height;
        x/=width;y/=height;
        s=(u+s)/t.w;l=(v+l)/t.h;u/=t.w;v/=t.h;
        c.r*=c.a;c.g*=c.a;c.b*=c.a;
        batch.insert(batch.end(),{{x,y,u,v,c},{r,y,s,v,c},{r,b,s,l,c},{x,y,u,v,c},{r,b,s,l,c},{x,b,u,l,c}});
    }
    void full(Tex t,float x,float y,float w,float h,Color c={}){
        blit(t,x,y,w,h,0,0,t.w,t.h,c);
    }
};
struct Renderer:Canvas {
    std::array<int,2> networkHistory{};
    Tex faces{},bg{},fg{},far{},cloud{},ui{},hud{},words{};
    Sheet raidSheet,raidShots;
    Tex gearText{};
    std::array<int,3> displayedGear{-2,-2,-2};
    jmethodID updateGear=nullptr;
    void syncGear(JNIEnv* j,jobject self,const roster22::Loadout& preview,int prize=0){
        std::array<int,3> ids=prize?std::array<int,3>{treasure23::runtime(prize),-3,-3}:
            std::array<int,3>{preview.weaponId(),preview.armorId(),preview.skillId()};
        if(ids==displayedGear)return;
        if(!gearText.id){
            auto cls=j->GetObjectClass(self);
            updateGear=j->GetMethodID(cls,"updateGear","(III)V");
            j->DeleteLocalRef(cls);
            if(!updateGear)throw std::runtime_error("missing equipment labels");
            gearText={0,1200,90};
            glGenTextures(1,&gearText.id);
            textures.push_back(gearText.id);
            glBindTexture(GL_TEXTURE_2D,gearText.id);
            glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,gearText.w,gearText.h);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        }else glBindTexture(GL_TEXTURE_2D,gearText.id);
        j->CallVoidMethod(self,updateGear,ids[0],ids[1],ids[2]);
        if(j->ExceptionCheck()||glGetError()!=GL_NO_ERROR)
            throw std::runtime_error("equipment label upload failed");
        displayedGear=ids;
    }
    Sheet deviceSheet,wallSheet,castSheet,partySheet,skillSheet;
    std::array<Sheet,12> partners;
    Tex partyText{};
    std::vector<GLuint> textures;
    ~Renderer(){
        glDeleteTextures(GLsizei(textures.size()),textures.data());
        glDeleteBuffers(1,&buffer);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);
    }
    Sheet relics,guardSheet,soma,light,book,zombi,combat,floor,mechanisms,bossSheet,item,machineSheet;
    std::unordered_map<std::string,Sheet> others;
    Renderer(JNIEnv* j,jobject self,AAssetManager* mgr,const Play& p,const lan24::LocalView* team=nullptr){
        GLint size;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&size);
        auto& spec=world22::worlds[p.stageIndex];
        if(size<std::max(spec.width,spec.height))throw std::runtime_error("Map exceeds texture limit");
        std::string prefix=p.stageIndex?std::string(spec.key)+"/":"";
        if(!team){
            auto cls=j->GetObjectClass(self);
            auto history=j->GetMethodID(cls,"networkHistory","(ZZ)I");
            for(int d=0;d<2;d++)networkHistory[d]=j->CallIntMethod(self,history,JNI_FALSE,jboolean(d));
            j->DeleteLocalRef(cls);
        }
        auto upload=j->GetMethodID(j->GetObjectClass(self),"upload","(Ljava/lang/String;)[I");
        auto tex=[&](const char* name,bool smooth=false) {
            auto label=j->NewStringUTF(name);
            auto dims=(jintArray)j->CallObjectMethod(self,upload,label);
            if(j->ExceptionCheck()||!dims)throw std::runtime_error(name);
            jint a[3];j->GetIntArrayRegion(dims,0,3,a);j->DeleteLocalRef(dims);j->DeleteLocalRef(label);
            glBindTexture(GL_TEXTURE_2D,a[0]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,smooth?GL_LINEAR:GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            textures.push_back(a[0]);
            return Tex{GLuint(a[0]),a[1],a[2]};
        };
        auto load=[&](Sheet& a,const char* name){
            a.t=tex(name);a.parse(read(mgr,std::string(name)+".txt"));
        };
        if(p.stageIndex==2)far=tex((prefix+"viscera").c_str(),true);
        else if(spec.far)far=tex((prefix+"far").c_str(),true);
        bg=tex((prefix+"bg").c_str());fg=tex((prefix+"fg").c_str());
        if(!p.stageIndex)cloud=tex("cloud00",true);
        load(deviceSheet,"devices23");load(wallSheet,"walls");load(skillSheet,"effects");
        bool needEffects=team!=nullptr;
#ifdef HOD_CAMPAIGN
        needEffects=true;
#endif
        if(needEffects){
            load(unions,"union26");holy=tex("holy26",true);loadCross(read(mgr,"holy26.txt"));
            partyText=tex("partywords",true);
        }
        if(team){
            load(partySheet,"party25");
            for(int i=0;i<team->size();++i){
                int key=team->member(i).gear.hero;
                if(key&&key!=p.gear.hero&&!partners.at(key).t.id)load(partners.at(key),cast22::sheet(key));
            }
        }
        if(p.gear.hero)load(castSheet,cast22::sheet(p.gear.hero));
        for(auto& e:p.field.objects){
            std::string key=world22::species[e.kind].name;
            if(!others.contains(key))load(others[key],("unit_"+key).c_str());
        }
        faces=tex("portraits",true);
        ui=tex("controls",true);hud=tex("hud19",true);
        coverage(read(mgr,prefix+"visibility.txt"));
        words=tex("words",true);
        load(relics,"relics");load(guardSheet,"guard");
        load(machineSheet,"machinery");
        load(item,"item");load(mechanisms,"mechanisms");if(auto* b=raid23::get(p.stageIndex)){
            load(raidSheet,b->sheet);load(raidShots,"raidshot");
        }else load(bossSheet,"boss20");
        load(combat,"combat");load(floor,"moveFloor");load(soma,"soma");load(zombi,"zombi");load(book,"menuSwitch");load(light,"candle");
        for(auto n:{"armc02","axe_am","ya_skl","amala","sf_bor","nirus","eye","honeb","fm68","boosk","minoHD"})
            load(others[n],n);
        LOG("GLES %s, atlas limit %d, native stage ready",glGetString(GL_RENDERER),size);
    }
    float viewX=0,viewY=0,snapX=1,snapY=1;
    bool smooth=false;
    void actor(const Play&,const Sheet& a,int action,int tick,float x,float y,int dir=1,Color c={}){
        if(const auto* f=a.frame(action,tick)){
            float left=(smooth?std::round((x-viewX)*snapX)/snapX:std::round(x)-viewX)+(dir>0?f->dx:-f->dx-f->w);
            float top=(smooth?std::round((y-viewY)*snapY)/snapY:std::round(y)-viewY)+f->dy;
            blit(a.t,left,top,f->w,f->h,f->x+(dir>0?0:f->w),f->y,dir*f->w,f->h,c);
        }
    }
    void box(float x,float y,float w,float h,Color c){blit(ui,x,y,w,h,1,1,1,1,c);}
    #include "../hud/hud.inc"
    #include "../visibility/mesh.inc"
    #include "../raid/viscera.inc"
    #include "../hazards/paint.inc"
    #include "../chapter/paint.inc"
    #include "../hud/journal.inc"
    #include "../hud/feedback.inc"
    #include "../core/menu.inc"
    #include "../party/graphics.inc"
    #include "../party/paint.inc"
#ifdef HOD_CAMPAIGN
    #include "../party/gallery.inc"
#endif
    void controls(unsigned down,uint64_t stick){
        if(stick){
            float cx=(stick>>48)&65535,cy=(stick>>32)&65535;
            float dx=int((stick>>16)&65535)-1024,dy=int(stick&65535)-1024;
            float size=std::max(1.f,std::hypot(dx,dy)/88.f);
            blit(ui,cx-136,cy-136,272,272,768,278,224,224);
            blit(ui,cx+dx/size-58,cy+dy/size-58,116,116,768,278,224,224);
        }
        auto button=[&](int n,int x,int y,int size,unsigned bit){
            blit(ui,x-size/2,y-size/2,size,size,n%4*192,n/4*192,192,192,
                 down&bit?Color{.95,.75,.43,1}:Color{});
        };
        button(5,2252,540,152,Skill);
        button(0,2116,932,184,Jump);button(1,1980,799,184,Strike);
        button(2,1967,540,143,Zoom);button(3,2252,799,184,Interact|512);
        blit(ui,2116,178,224,117,768,104,254,115,down&Dash?Color{.95,.75,.43,1}:Color{});
        blit(ui,1228,38,202,94,768,0,254,100);
    }
    void paint(const Play& p,int w,int h,int down,uint64_t stick,const Motion& m,float alpha,int hz,bool option,const lan24::LocalView* team=nullptr){
        glClear(GL_COLOR_BUFFER_BIT);
        int sw=std::min(w,h*16/9),sh=sw*9/16;
        int x=(w-sw)/2,y=(h-sh)/2;
        viewport(x,y,sw,sh,p.viewW,p.viewH);
        auto hero=Motion::blend(m.hero,p.foot.x,p.foot.y,alpha);
        smooth=hz>60&&!p.frozen();snapX=sw/p.viewW;snapY=sh/p.viewH;
        viewX=smooth?std::round(std::clamp(hero.x-width*.5f,0.f,float(bg.w-width))*snapX)/snapX:p.cameraX;
        viewY=smooth?std::round(std::clamp(hero.y-height*.5f-12,0.f,float(bg.h-height))*snapY)/snapY:p.cameraY;
        if(p.stageIndex==2)viscera(p.ticks);
        else if(far.id)scenery(0,far,0,0,width,height);
        float drift=std::fmod((p.ticks+alpha-1.f)*.06f,384.f);
        if(cloud.id)for(int i=-1;i<2;i++)
            scenery(0,cloud,(i*384+drift-128)*width/640,-120*height/360,420*width/640,340*height/360,{1,1,1,.55});
        scenery(1,bg,-viewX,-viewY,bg.w,bg.h);
        size_t index=0;
        for(auto& f:p.floors.items()){
            auto xy=Motion::sample(m.platforms,index++,f.x,f.y,alpha);
            actor(p,floor,f.action,p.ticks,xy.x,xy.y);
        }
        machinery(p);chapterObjects(p);
        for(auto& a:p.lights)if(!a.broken){
            actor(p,light,35,p.ticks,a.x,a.y);
            actor(p,light,34,p.ticks+int(a.x)%7,a.x,a.y);
        }
        for(auto& a:p.books)actor(p,book,6,0,a.x,a.y);
        for(auto& a:p.books){
            for(int id:{7,1,8})actor(p,book,id,p.ticks,a.x,a.y-80);
        }
        index=0;
        for(auto& a:p.mobs){
            auto xy=Motion::sample(m.mobs,index++,a.foot.x,a.foot.y,alpha);
            if(!a.gone)actor(p,zombi,a.action,a.age,xy.x,xy.y,a.dir);
        }
        index=0;
        for(auto& a:p.others.active){
            auto xy=Motion::sample(m.ambient,index++,a.x,a.y,alpha);
            if(!a.visible||a.hp<=0)continue;
            auto f=others.find(a.name);
            if(f!=others.end())actor(p,f->second,a.action,a.age,xy.x,xy.y,a.dir);
        }
        hardActors(p);
        if(p.stageIndex&&!p.raid.dead()){
            const auto& r=p.raid;
            float opacity=(r.state==raid23::State::Dying)?std::max(.05f,1.f-r.age/46.f):
                          (r.flash&2)?.6f:1.f;
            if(!legionActors(p,opacity))actor(p,raidSheet,r.action,r.age,r.x,r.y,r.dir,{opacity,opacity,opacity,opacity});
            if(!r.legion())for(auto& b:r.shots)if(b.life){
                int dir=b.vx>0?1:-1;
                if(raidShots.seq.contains(p.stageIndex))actor(p,raidShots,p.stageIndex,b.age,b.x,b.y,dir);
                else actor(p,combat,12,b.age,b.x,b.y,dir);
            }
        }
        for(const auto& shot:p.others.shots)if(shot.visible){
            auto it=others.find(shot.name);
            if(it!=others.end())actor(p,it->second,shot.action,shot.age,shot.x,shot.y,shot.dir);
        }
        for(auto& e:p.field.objects)if(e.hp>0&&e.x>=viewX-240&&e.x<=viewX+width+240&&e.y>=viewY-160&&e.y<=viewY+height+240)
            actor(p,others.at(world22::species[e.kind].name),0,e.age,e.x,e.y,e.dir);
        if(team)partyActors(p,*team,hero);
        else{
            for(const auto& a:p.spells.active)if(a.ttl)for(int i=0;i<a.pieces();++i)
                actor(p,skillSheet,a.action(),a.age,a.pieceX(i),a.pieceY(i),a.dir);
            actor(p,p.gear.hero?castSheet:(p.anim==116||p.anim==118)?combat:soma,p.anim,cast22::age(p.gear.hero,p.anim,p.age),hero.x,hero.y,p.dir,{1,1,1,(p.immune&4)?.48f:1.f});
        }
        for(auto& h:p.hearts)if(h.age<510||!(h.age&4))actor(p,combat,41,h.age,h.foot.x,h.foot.y-6);
        for(auto& e:p.sparks)actor(p,combat,e.type,e.age,e.x,e.y);
        scenery(2,fg,-viewX,-viewY,fg.w,fg.h);
        viewport(x,y,sw,sh,1920,1080);if(p.paused)campaign(p,hz,option);
        else{
            status(p);
            if(team&&!p.cleared)partyHud(p,*team,down);
            feedback(p,team&&team->living()&&!p.hp&&p.ticks<108000);
        }
        int cw=std::min(w,h*2400/1080),ch=cw*1080/2400;
        viewport((w-cw)/2,(h-ch)/2,cw,ch,2400,1080);if(!p.journal&&!p.paused){
            controls(down,stick);
            if(team&&p.hp&&!p.cleared){
                blit(ui,2162,317,136,136,384,192,192,192,down&Union?Color{.95,.75,.43,1}:Color{});
            }
        }else if(p.paused)blit(ui,1228,38,202,94,768,0,254,100);flush();
    }
};
}
